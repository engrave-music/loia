// Differential-test oracle: canonical parse/serialize records produced by stock pugixml 1.15.
// Built as a plain cc_library against @pugixml; loia.xml tests reach it through the C ABI
// declared in tests/xml_diff.cppm and compare byte-for-byte against the same record built
// with loia.xml.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <pugixml.hpp>

namespace {

struct StringWriter final : pugi::xml_writer {
    std::string out;

    void write(const void *data, size_t size) override { out.append(static_cast<const char *>(data), size); }
};

// loia::XmlParseStatus has no FileNotFound, so every later pugixml status shifts down by one.
int status_to_loia(pugi::xml_parse_status status) {
    if (status == pugi::status_ok) return 0;
    if (status == pugi::status_file_not_found) return -1;
    return static_cast<int>(status) - 1;
}

// loia::XmlEncoding has no Wchar, so Latin1 is 8 instead of 9.
int encoding_to_loia(pugi::xml_encoding encoding) { return encoding == pugi::encoding_latin1 ? 8 : static_cast<int>(encoding); }

pugi::xml_encoding encoding_from_loia(int encoding) {
    return encoding == 8 ? pugi::encoding_latin1 : static_cast<pugi::xml_encoding>(encoding);
}

void append_num(std::string &out, long long value) { out += std::to_string(value); }

void append_unum(std::string &out, unsigned long long value) { out += std::to_string(value); }

void append_hex(std::string &out, unsigned long long value) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%llx", value);
    out += buf;
}

void append_counted(std::string &out, const char *s) {
    const size_t n = std::strlen(s);
    append_unum(out, n);
    out += ':';
    out.append(s, n);
}

template <class Handle>
void append_values(std::string &out, const Handle &h) {
    const double d = h.as_double();
    const float f = h.as_float();
    std::uint64_t dbits = 0;
    std::uint32_t fbits = 0;
    std::memcpy(&dbits, &d, sizeof(d));
    std::memcpy(&fbits, &f, sizeof(f));
    out += " i";
    append_num(out, h.as_int());
    out += " u";
    append_unum(out, h.as_uint());
    out += " l";
    append_num(out, h.as_llong());
    out += " L";
    append_unum(out, h.as_ullong());
    out += " d";
    append_hex(out, dbits);
    out += " f";
    append_hex(out, fbits);
    out += " b";
    out += h.as_bool() ? '1' : '0';
}

void dump_node(std::string &out, pugi::xml_node node, int depth, bool values) {
    out += 'D';
    append_num(out, depth);
    out += " t";
    append_num(out, static_cast<int>(node.type()));
    out += " o";
    append_num(out, static_cast<long long>(node.offset_debug()));
    out += " n";
    append_counted(out, node.name());
    out += " v";
    append_counted(out, node.value());
    if (values && node.text()) append_values(out, node.text());
    out += '\n';
    for (pugi::xml_attribute attr = node.first_attribute(); attr; attr = attr.next_attribute()) {
        out += " @n";
        append_counted(out, attr.name());
        out += " v";
        append_counted(out, attr.value());
        if (values) append_values(out, attr);
        out += '\n';
    }
    for (pugi::xml_node child = node.first_child(); child; child = child.next_sibling()) dump_node(out, child, depth + 1, values);
}

} // namespace

extern "C" {

typedef void (*xml_oracle_sink)(void *ctx, const char *data, unsigned long long size);

void xml_oracle_run(const char *data, unsigned long long size, unsigned parse_flags, int in_encoding, int in_place, int values,
                    const unsigned *format_flags, const int *out_encodings, unsigned format_count, const char *indent, xml_oracle_sink sink,
                    void *ctx) {
    pugi::xml_document doc;
    std::string mutable_copy;
    pugi::xml_parse_result result;
    if (in_place) {
        mutable_copy.assign(data, static_cast<size_t>(size));
        result = doc.load_buffer_inplace(mutable_copy.empty() ? nullptr : &mutable_copy[0], mutable_copy.size(), parse_flags,
                                         encoding_from_loia(in_encoding));
    } else {
        result = doc.load_buffer(data, static_cast<size_t>(size), parse_flags, encoding_from_loia(in_encoding));
    }

    std::string out;
    out += "status=";
    append_num(out, status_to_loia(result.status));
    out += " offset=";
    append_num(out, static_cast<long long>(result.offset));
    out += " encoding=";
    append_num(out, encoding_to_loia(result.encoding));
    out += '\n';
    dump_node(out, doc, 0, values != 0);

    for (unsigned i = 0; i < format_count; ++i) {
        StringWriter writer;
        doc.save(writer, indent, format_flags[i], encoding_from_loia(out_encodings[i]));
        out += "\x01save flags=";
        append_unum(out, format_flags[i]);
        out += " enc=";
        append_num(out, out_encodings[i]);
        out += " size=";
        append_unum(out, writer.out.size());
        out += '\n';
        out += writer.out;
        out += '\n';
    }

    sink(ctx, out.data(), out.size());
}

// Throughput probe: parse (copying the input, like loia::XmlDocument::load) and count nodes.
unsigned long long xml_oracle_parse_count(const char *data, unsigned long long size, unsigned parse_flags) {
    pugi::xml_document doc;
    if (!doc.load_buffer(data, static_cast<size_t>(size), parse_flags)) return 0;
    unsigned long long count = 0;
    for (pugi::xml_node n = doc.first_child(); n;) {
        ++count;
        if (n.first_child()) {
            n = n.first_child();
        } else {
            while (n && !n.next_sibling()) n = n.parent();
            if (n) n = n.next_sibling();
        }
    }
    return count;
}

unsigned long long xml_oracle_parse_inplace_count(char *data, unsigned long long size, unsigned parse_flags) {
    pugi::xml_document doc;
    if (!doc.load_buffer_inplace(data, static_cast<size_t>(size), parse_flags)) return 0;
    unsigned long long count = 0;
    for (pugi::xml_node n = doc.first_child(); n;) {
        ++count;
        if (n.first_child()) {
            n = n.first_child();
        } else {
            while (n && !n.next_sibling()) n = n.parent();
            if (n) n = n.next_sibling();
        }
    }
    return count;
}

} // extern "C"
