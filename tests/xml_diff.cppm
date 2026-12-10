// Differential harness shared by xml_diff_test and xml_diff_corpus: builds the same canonical
// parse/serialize record with loia.xml and with stock pugixml (tests/xml_pugi_oracle.cpp) so
// callers can require byte-identical results.
export module loia.test_xml_diff;

export import loia.core;
export import loia.text;
export import loia.containers.seq;
export import loia.xml;

export extern "C" {
    typedef void (*xml_oracle_sink)(void *ctx, const char *data, unsigned long long size);

    void xml_oracle_run(const char *data, unsigned long long size, unsigned parse_flags, int in_encoding, int in_place, int values,
                        const unsigned *format_flags, const int *out_encodings, unsigned format_count, const char *indent,
                        xml_oracle_sink sink, void *ctx);

    unsigned long long xml_oracle_parse_count(const char *data, unsigned long long size, unsigned parse_flags);

    unsigned long long xml_oracle_parse_inplace_count(char *data, unsigned long long size, unsigned parse_flags);
}

export namespace xml_diff {

using loia::i64;
using loia::Span;
using loia::StrBuf;
using loia::String;
using loia::StrView;
using loia::u32;
using loia::u64;
using loia::u8;
using loia::usize;
using loia::XmlEncoding;

struct Config {
    u32 parse_flags = loia::xml_parse::default_flags;
    XmlEncoding in_encoding = XmlEncoding::Auto;
    bool in_place = false;
    bool values = false;
    Span<const u32> format_flags{};
    Span<const XmlEncoding> out_encodings{}; // same length as format_flags
    const char *indent = "\t";               // NUL-terminated: also handed to the C oracle
};

namespace impl {

inline void append_num(StrBuf &out, i64 value) { loia::format_to(out, "{}", value); }

inline void append_unum(StrBuf &out, u64 value) { loia::format_to(out, "{}", value); }

inline void append_hex(StrBuf &out, u64 value) {
    char buf[16];
    usize n = 0;
    do {
        const u32 digit = static_cast<u32>(value & 0xFu);
        buf[n++] = static_cast<char>(digit < 10 ? '0' + digit : 'a' + (digit - 10));
        value >>= 4;
    } while (value != 0);
    while (n > 0) out.push_back(buf[--n]);
}

inline void append_counted(StrBuf &out, StrView s) {
    append_unum(out, s.size());
    out.push_back(':');
    out.append(s);
}

template <class Handle>
void append_values(StrBuf &out, const Handle &h) {
    out.append(" i");
    append_num(out, h.as_int());
    out.append(" u");
    append_unum(out, h.as_uint());
    out.append(" l");
    append_num(out, h.as_i64());
    out.append(" L");
    append_unum(out, h.as_u64());
    out.append(" d");
    append_hex(out, loia::bit_cast<u64>(h.as_double()));
    out.append(" f");
    append_hex(out, loia::bit_cast<u32>(h.as_float()));
    out.append(" b");
    out.push_back(h.as_bool() ? '1' : '0');
}

inline void dump_node(StrBuf &out, loia::XmlNode node, i64 depth, bool values) {
    out.push_back('D');
    append_num(out, depth);
    out.append(" t");
    append_num(out, static_cast<i64>(node.type()));
    out.append(" o");
    append_num(out, static_cast<i64>(node.offset_debug()));
    out.append(" n");
    append_counted(out, node.name());
    out.append(" v");
    append_counted(out, node.value());
    if (values && node.text()) append_values(out, node.text());
    out.push_back('\n');
    for (loia::XmlAttribute attr = node.first_attribute(); attr; attr = attr.next_attribute()) {
        out.append(" @n");
        append_counted(out, attr.name());
        out.append(" v");
        append_counted(out, attr.value());
        if (values) append_values(out, attr);
        out.push_back('\n');
    }
    for (loia::XmlNode child = node.first_child(); child; child = child.next_sibling()) dump_node(out, child, depth + 1, values);
}

inline void oracle_sink(void *ctx, const char *data, unsigned long long size) {
    static_cast<String *>(ctx)->append(data, static_cast<usize>(size));
}

} // namespace impl

[[nodiscard]] inline String loia_record(StrView input, const Config &cfg) {
    loia::XmlDocument doc;
    String mutable_copy(input);
    const auto parsed = cfg.in_place ?
                            doc.load_in_place(Span<char>(mutable_copy.data(), mutable_copy.size()), cfg.parse_flags, cfg.in_encoding) :
                            doc.load(input, cfg.parse_flags, cfg.in_encoding);
    const loia::XmlError err = parsed ? loia::XmlError{loia::XmlParseStatus::Ok, 0, *parsed} : parsed.error();

    StrBuf out;
    out.append("status=");
    impl::append_num(out, static_cast<i64>(err.status));
    out.append(" offset=");
    impl::append_num(out, static_cast<i64>(err.offset));
    out.append(" encoding=");
    impl::append_num(out, static_cast<i64>(err.encoding));
    out.push_back('\n');
    impl::dump_node(out, doc, 0, cfg.values);

    for (usize i = 0; i < cfg.format_flags.size(); ++i) {
        StrBuf saved;
        loia::XmlStrBufWriter writer(saved);
        doc.save(writer, cfg.indent, cfg.format_flags[i], cfg.out_encodings[i]);
        out.append("\x01save flags=");
        impl::append_unum(out, cfg.format_flags[i]);
        out.append(" enc=");
        impl::append_num(out, static_cast<i64>(cfg.out_encodings[i]));
        out.append(" size=");
        impl::append_unum(out, saved.size());
        out.push_back('\n');
        out.append(saved.view());
        out.push_back('\n');
    }
    return out.take();
}

[[nodiscard]] inline String oracle_record(StrView input, const Config &cfg) {
    loia::Vec<int> encodings;
    for (XmlEncoding e : cfg.out_encodings) encodings.push_back(static_cast<int>(e));
    String out;
    xml_oracle_run(input.data(), input.size(), cfg.parse_flags, static_cast<int>(cfg.in_encoding), cfg.in_place ? 1 : 0, cfg.values ? 1 : 0,
                   cfg.format_flags.data(), encodings.data(), static_cast<unsigned>(cfg.format_flags.size()), cfg.indent, impl::oracle_sink,
                   &out);
    return out;
}

// Empty when identical; otherwise the first differing line of each record.
[[nodiscard]] inline String first_difference(StrView ours, StrView theirs) {
    usize i = 0;
    const usize n = ours.size() < theirs.size() ? ours.size() : theirs.size();
    while (i < n && ours[i] == theirs[i]) ++i;
    if (i == n && ours.size() == theirs.size()) return {};
    usize line_start = i;
    while (line_start > 0 && ours[line_start - 1] != '\n') --line_start;
    auto line_at = [](StrView s, usize from) {
        usize end = from;
        while (end < s.size() && s[end] != '\n' && end - from < 200) ++end;
        return s.slice(from < s.size() ? from : s.size(), end);
    };
    return loia::format("byte {}:\n  loia: {}\n  pugi: {}", i, line_at(ours, line_start), line_at(theirs, line_start));
}

} // namespace xml_diff
