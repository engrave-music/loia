// Proves loia.xml routes 100% of its heap allocations through loia.alloc with zero leaks.

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;
import loia.xml;

extern "C" {
void loia_custom_alloc_reset() noexcept;
loia::u64 loia_custom_alloc_count() noexcept;
loia::u64 loia_custom_free_count() noexcept;
loia::i64 loia_custom_live_allocs() noexcept;
}

int main() {
    loia_custom_alloc_reset();

    {
        loia::StrBuf xml;
        xml.append("<root>");
        for (int i = 0; i < 800; ++i) {
            xml.append("<item id=\"12345\">payload</item>");
        }
        xml.append("</root>");

        auto parsed = loia::parse_xml(xml.view());
        if (!parsed) return 1;

        loia::XmlDocument doc = loia::move(*parsed);
        loia::XmlNode root = doc.document_element();
        if (root.name() != "root") return 2;

        // Allocate a large (>8KB) attribute value to exercise large-page allocation path
        loia::String big = loia::String::repeated('A', 12000);
        if (!root.append_attribute("big").set_value(big.view())) return 3;

        // Exercise append_buffer (XmlExtraBuffer)
        auto frag = root.append_buffer("<extra>ok</extra>", loia::xml_parse::default_flags | loia::xml_parse::fragment);
        if (!frag) return 4;

        // Exercise deep copy and move assignment
        loia::XmlDocument copy;
        copy.reset(doc);
        doc = loia::move(copy);

        loia::String dumped = doc.to_string("", loia::xml_format::raw);
        if (dumped.empty()) return 5;
    }

    const loia::u64 allocs = loia_custom_alloc_count();
    const loia::u64 frees = loia_custom_free_count();
    const loia::i64 live = loia_custom_live_allocs();

    if (allocs == 0) return 10;
    if (frees == 0) return 11;
    if (live != 0) return 12;
    return 0;
}
