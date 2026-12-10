// Comprehensive zero-STL unit tests for loia.xml.

#include <loia/macros/test.h>

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;
import loia.xml;
import loia.test;

namespace {

using loia::Expected;
using loia::f32;
using loia::f64;
using loia::i32;
using loia::i64;
using loia::isize;
using loia::Span;
using loia::StrBuf;
using loia::String;
using loia::StrView;
using loia::u16;
using loia::u32;
using loia::u64;
using loia::u8;
using loia::usize;
using loia::Vec;
using loia::XmlAttribute;
using loia::XmlDocument;
using loia::XmlEncoding;
using loia::XmlError;
using loia::XmlNode;
using loia::XmlNodeType;
using loia::XmlParseStatus;
using loia::XmlStrBufWriter;
using loia::XmlText;
using loia::XmlTreeWalker;
using loia::XmlWriter;

static_assert(loia::TriviallyRelocatable<XmlNode>);
static_assert(loia::TriviallyRelocatable<XmlAttribute>);
static_assert(loia::TriviallyRelocatable<XmlText>);
static_assert(!loia::TriviallyRelocatable<XmlDocument>);
static_assert(loia::NothrowMoveOrImmovable<XmlDocument>);
static_assert(loia::NothrowRelocatable<XmlDocument>);
static_assert(loia::NothrowEqComparable<XmlNode>);
static_assert(loia::NothrowLtComparable<XmlNode>);
static_assert(loia::NothrowEqComparable<XmlAttribute>);
static_assert(loia::NothrowLtComparable<XmlAttribute>);

TEST("xml: basic parsing, document_element, and traversal") {
    constexpr StrView kXml =
        R"(<?xml version="1.0" encoding="UTF-8"?>)"
        R"(<museScore version="4.70">)"
        R"(  <Score id="1" active="true">)"
        R"(    <Division>480</Division>)"
        R"(    <Measure number="1"><voice><Note><pitch>60</pitch></Note><Note><pitch>64</pitch></Note></voice></Measure>)"
        R"(  </Score>)"
        R"(</museScore>)";

    auto parsed = loia::parse_xml(kXml, loia::xml_parse::full);
    REQUIRE(parsed.has_value());
    XmlDocument doc = loia::move(*parsed);

    CHECK(doc.type() == XmlNodeType::Document);
    CHECK(doc.first_child().type() == XmlNodeType::Declaration);
    CHECK(doc.first_child().name() == "xml");
    CHECK(doc.first_child().attribute("version").value() == "1.0");
    CHECK(doc.first_child().attribute("encoding").value() == "UTF-8");

    XmlNode root = doc.document_element();
    REQUIRE(bool(root));
    CHECK(root.name() == "museScore");
    CHECK(root.attribute("version").value() == "4.70");

    XmlNode score = root.child("Score");
    REQUIRE(bool(score));
    CHECK(score.attribute("id").as_int() == 1);
    CHECK(score.attribute("active").as_bool());
    CHECK(score.child_value("Division") == "480");
    CHECK(score.child("Division").text().as_int() == 480);

    XmlNode voice = doc.first_element_by_path("/museScore/Score/Measure/voice");
    REQUIRE(bool(voice));
    CHECK(voice.path() == "/museScore/Score/Measure/voice");

    Vec<i32> pitches;
    for (XmlNode note : voice.children("Note")) {
        pitches.push_back(note.child("pitch").text().as_int());
    }
    REQUIRE(pitches.size() == 2u);
    CHECK(pitches[0] == 60);
    CHECK(pitches[1] == 64);

    // Reverse iteration on named children
    auto range = voice.children("Note");
    auto it = range.end();
    --it;
    CHECK(it->child("pitch").text().as_int() == 64);
    --it;
    CHECK(it->child("pitch").text().as_int() == 60);
    CHECK(it == range.begin());
}

TEST("xml: malformed inputs and exact error offsets") {
    struct Case {
        StrView input;
        XmlParseStatus status;
        usize offset;
    };

    const Case cases[] = {
        {"", XmlParseStatus::NoDocumentElement, 0},
        {"   \n\t ", XmlParseStatus::NoDocumentElement, 6},
        {"<a></b>", XmlParseStatus::EndElementMismatch, 5},
        {"<a><b></a>", XmlParseStatus::EndElementMismatch, 8},
        {"<a><b></b>", XmlParseStatus::EndElementMismatch, 9},
        {"<a attr=1/>", XmlParseStatus::BadAttribute, 8},
        {"<a attr=\"unterminated/>", XmlParseStatus::BadAttribute, 9},
        {"<a attr=\"1\"attr2=\"2\"/>", XmlParseStatus::BadAttribute, 11},
        {"<!-- unclosed", XmlParseStatus::BadComment, 4},
        {"<![CDATA[unclosed", XmlParseStatus::BadCdata, 9},
        {"<?pi unclosed", XmlParseStatus::BadPi, 12},
        {"<!DOCTYPE unclosed", XmlParseStatus::BadDoctype, 17},
        {"<a 123/>", XmlParseStatus::BadStartElement, 3},
        {"<a></a extra>", XmlParseStatus::BadEndElement, 7},
        {"<", XmlParseStatus::UnrecognizedTag, 0},
        {"<!bad>", XmlParseStatus::UnrecognizedTag, 2},
    };

    for (const auto &c : cases) {
        auto res = loia::parse_xml(c.input, loia::xml_parse::full);
        REQUIRE(!res.has_value());
        CHECK(res.error().status == c.status);
        CHECK(res.error().offset == c.offset);
        CHECK(!res.error().message().empty());
        const String formatted = loia::format_xml_error(res.error(), c.input);
        CHECK(!formatted.empty());
    }
}

TEST("xml: CDATA, comments, PI, DOCTYPE, entities, numeric char refs, UTF-8 BOM") {
    String xml_with_bom("\xEF\xBB\xBF", 3);
    xml_with_bom.append("<?xml version=\"1.0\"?>\r\n"
                        "<!DOCTYPE score PUBLIC \"-//Recordare//DTD MusicXML 4.0 Partwise//EN\" [\r\n"
                        "  <!ENTITY custom \"val\">\r\n"
                        "]>\r\n"
                        "<?target instruction data?>\r\n"
                        "<!-- hello\r\nworld -->\r\n"
                        "<root attr=\"a&amp;b&lt;c&gt;d&quot;e&apos;f &#65; &#x42; &#x1F3B5;\">\r\n"
                        "  <text>1 &lt; 2 &amp;&amp; 3 &gt; 0 &quot;hi&quot; &apos;ok&apos; &#65;&#x266F;&#x1D11E;</text>\r\n"
                        "  <raw><![CDATA[line1\r\nline2 &lt;not escaped&gt;]]></raw>\r\n"
                        "</root>");

    auto parsed = loia::parse_xml(xml_with_bom.view(), loia::xml_parse::full);
    REQUIRE(parsed.has_value());
    XmlDocument doc = loia::move(*parsed);

    XmlNode n = doc.first_child();
    REQUIRE(n.type() == XmlNodeType::Declaration);
    CHECK(n.name() == "xml");

    n = n.next_sibling();
    REQUIRE(n.type() == XmlNodeType::Doctype);
    CHECK(n.value().contains("ENTITY custom"));

    n = n.next_sibling();
    REQUIRE(n.type() == XmlNodeType::Pi);
    CHECK(n.name() == "target");
    CHECK(n.value() == "instruction data");

    n = n.next_sibling();
    REQUIRE(n.type() == XmlNodeType::Comment);
    CHECK(n.value() == " hello\nworld ");

    XmlNode root = n.next_sibling();
    REQUIRE(root.type() == XmlNodeType::Element);
    CHECK(root.name() == "root");
    // U+1F3B5 = F0 9F 8E B5 (musical note)
    CHECK(root.attribute("attr").value() == StrView("a&b<c>d\"e'f A B \xF0\x9F\x8E\xB5"));

    // U+266F = E2 99 AF (sharp), U+1D11E = F0 9D 84 9E (G clef)
    CHECK(root.child_value("text") == StrView("1 < 2 && 3 > 0 \"hi\" 'ok' A\xE2\x99\xAF\xF0\x9D\x84\x9E"));

    XmlNode raw_child = root.child("raw").first_child();
    REQUIRE(raw_child.type() == XmlNodeType::Cdata);
    CHECK(raw_child.value() == "line1\nline2 &lt;not escaped&gt;");
}

TEST("xml: parse flag combinations (ws_pcdata, trim, wnorm, embed, merge, fragment)") {
    // ws_pcdata_single
    {
        auto d = loia::parse_xml("<a>   </a>", loia::xml_parse::default_flags | loia::xml_parse::ws_pcdata_single);
        REQUIRE(d.has_value());
        CHECK(d->document_element().child_value() == "   ");

        auto d2 = loia::parse_xml("<a>   <b/>   </a>", loia::xml_parse::default_flags | loia::xml_parse::ws_pcdata_single);
        REQUIRE(d2.has_value());
        CHECK(d2->document_element().first_child().name() == "b");
    }

    // trim_pcdata
    {
        auto d = loia::parse_xml("<a>  hello world \t\n </a>", loia::xml_parse::default_flags | loia::xml_parse::trim_pcdata);
        REQUIRE(d.has_value());
        CHECK(d->document_element().child_value() == "hello world");
    }

    // wnorm_attribute vs wconv_attribute
    {
        constexpr StrView kAttrXml = "<a x=\"  foo\t\r\n  bar  \"/>";
        auto d_wconv = loia::parse_xml(kAttrXml, loia::xml_parse::default_flags);
        REQUIRE(d_wconv.has_value());
        CHECK(d_wconv->document_element().attribute("x").value() == "  foo    bar  ");

        auto d_wnorm = loia::parse_xml(kAttrXml, loia::xml_parse::default_flags | loia::xml_parse::wnorm_attribute);
        REQUIRE(d_wnorm.has_value());
        CHECK(d_wnorm->document_element().attribute("x").value() == "foo bar");
    }

    // embed_pcdata
    {
        auto d = loia::parse_xml("<a>hello</a>", loia::xml_parse::default_flags | loia::xml_parse::embed_pcdata);
        REQUIRE(d.has_value());
        XmlNode a = d->document_element();
        CHECK(a.value() == "hello");
        CHECK(a.child_value() == "hello");
        CHECK(a.first_child().empty());
        CHECK(a.to_string("", loia::xml_format::raw) == "<a>hello</a>");
    }

    // merge_pcdata
    {
        auto d = loia::parse_xml("<a>foo<!-- c -->bar</a>", loia::xml_parse::default_flags | loia::xml_parse::merge_pcdata);
        REQUIRE(d.has_value());
        XmlNode a = d->document_element();
        CHECK(a.first_child() == a.last_child());
        CHECK(a.child_value() == "foobar");
    }

    // fragment (empty and bare text)
    {
        auto d_empty = loia::parse_xml("", loia::xml_parse::default_flags | loia::xml_parse::fragment);
        REQUIRE(d_empty.has_value());
        CHECK(d_empty->first_child().empty());

        auto d_text = loia::parse_xml("bare text", loia::xml_parse::default_flags | loia::xml_parse::fragment);
        REQUIRE(d_text.has_value());
        CHECK(d_text->first_child().type() == XmlNodeType::Pcdata);
        CHECK(d_text->first_child().value() == "bare text");
    }
}

TEST("xml: encodings (UTF-16LE, UTF-16BE, UTF-32LE, UTF-32BE, Latin-1) parse and serialize") {
    // UTF-16LE with BOM: "<a/>" + U+00E9 ('é') + U+1D11E (surrogate pair D834 DD1E)
    {
        const u16 u16le[] = {0xFEFFu, '<', 'a', '>', 0x00E9u, 0xD834u, 0xDD1Eu, '<', '/', 'a', '>'};
        Span<const u8> bytes(reinterpret_cast<const u8 *>(u16le), sizeof(u16le));
        XmlDocument doc;
        auto enc = doc.load(bytes);
        REQUIRE(enc.has_value());
        CHECK(*enc == XmlEncoding::Utf16Le);
        CHECK(doc.document_element().child_value() == StrView("\xC3\xA9\xF0\x9D\x84\x9E"));
    }

    // UTF-16BE with BOM
    {
        const u8 u16be[] = {0xFE, 0xFF, 0x00, '<', 0x00, 'x', 0x00, '>', 0x00, 0xE9, 0x00, '<', 0x00, '/', 0x00, 'x', 0x00, '>'};
        XmlDocument doc;
        auto enc = doc.load(Span<const u8>(u16be, sizeof(u16be)));
        REQUIRE(enc.has_value());
        CHECK(*enc == XmlEncoding::Utf16Be);
        CHECK(doc.document_element().child_value() == StrView("\xC3\xA9"));
    }

    // UTF-32LE with BOM
    {
        const u32 u32le[] = {0x0000FEFFu, '<', 'z', '>', 0x1D11Eu, '<', '/', 'z', '>'};
        XmlDocument doc;
        auto enc = doc.load(Span<const u8>(reinterpret_cast<const u8 *>(u32le), sizeof(u32le)));
        REQUIRE(enc.has_value());
        CHECK(*enc == XmlEncoding::Utf32Le);
        CHECK(doc.document_element().child_value() == StrView("\xF0\x9D\x84\x9E"));
    }

    // Latin-1 via declaration autodetection
    {
        const char latin1[] = "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?><t>caf\xE9</t>";
        XmlDocument doc;
        auto enc = doc.load(StrView(latin1, sizeof(latin1) - 1));
        REQUIRE(enc.has_value());
        CHECK(*enc == XmlEncoding::Latin1);
        CHECK(doc.document_element().child_value() == StrView("caf\xC3\xA9"));

        // Serialize back to Latin-1 with XML declaration
        Vec<u8> out;
        doc.save([&](Span<const u8> chunk) { out.append_range(chunk); }, "", loia::xml_format::raw, XmlEncoding::Latin1);
        StrView out_sv(reinterpret_cast<const char *>(out.data()), out.size());
        CHECK(out_sv == StrView("<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?><t>caf\xE9</t>"));
    }

    // UTF-16LE output serialization with BOM
    {
        auto parsed = loia::parse_xml("<a>ok</a>");
        REQUIRE(parsed.has_value());
        Vec<u8> out;
        parsed->save([&](Span<const u8> chunk) { out.append_range(chunk); }, "",
                     loia::xml_format::raw | loia::xml_format::no_declaration | loia::xml_format::write_bom, XmlEncoding::Utf16Le);
        REQUIRE(out.size() == 2u * 10u); // BOM + "<a>ok</a>" = 10 UTF-16 code units
        CHECK(out[0] == 0xFFu);
        CHECK(out[1] == 0xFEu);
        CHECK(out[2] == '<');
        CHECK(out[3] == 0);
    }
}

TEST("xml: in-situ parsing vs copy parsing and offset_debug") {
    constexpr StrView kSource = "<root><child id=\"42\">hello</child></root>";
    Vec<char> mutable_buf;
    mutable_buf.append_range(Span<const char>(kSource.data(), kSource.size()));

    auto parsed_insitu = loia::parse_xml_in_place(Span<char>(mutable_buf.data(), mutable_buf.size()));
    REQUIRE(parsed_insitu.has_value());
    XmlDocument doc = loia::move(*parsed_insitu);

    XmlNode root = doc.document_element();
    CHECK(root.name() == "root");
    // Zero-copy view points directly inside mutable_buf!
    CHECK(root.name_cstr() >= mutable_buf.data());
    CHECK(root.name_cstr() < mutable_buf.data() + mutable_buf.size());
    CHECK(root.offset_debug() == 1);
    CHECK(root.child("child").offset_debug() == 7);
    CHECK(root.child("child").first_child().offset_debug() == 21);

    // Copy parsing does not depend on source lifetime
    XmlDocument copied_doc;
    {
        String temp(kSource);
        auto res = copied_doc.load(temp.view());
        REQUIRE(res.has_value());
        temp[1] = 'X'; // mutate source after load
    }
    CHECK(copied_doc.document_element().name() == "root");
    CHECK(copied_doc.document_element().offset_debug() == 1);
}

TEST("xml: DOM mutation, copy, move, remove, append_buffer, typed values") {
    XmlDocument doc;
    XmlNode decl = doc.append_child(XmlNodeType::Declaration);
    decl.append_attribute("version") = "1.0";

    XmlNode root = doc.append_child("Score");
    root.append_attribute("i32") = i32(-42);
    root.append_attribute("u32") = u32(4000000000u);
    root.append_attribute("i64") = i64(-9000000000000LL);
    root.append_attribute("u64") = u64(18000000000000000000ULL);
    root.append_attribute("flag") = true;
    root.append_attribute("pi").set_value(3.14159265, 6);
    root.append_attribute("flt").set_value(1.5f, 4);

    CHECK(root.attribute("i32").as_int() == -42);
    CHECK(root.attribute("u32").as_uint() == 4000000000u);
    CHECK(root.attribute("i64").as_i64() == -9000000000000LL);
    CHECK(root.attribute("u64").as_u64() == 18000000000000000000ULL);
    CHECK(root.attribute("flag").as_bool());
    CHECK(root.attribute("flag").value() == "true");
    CHECK(root.attribute("pi").as_double() > 3.1415);
    CHECK(root.attribute("pi").as_double() < 3.1417);
    CHECK(root.attribute("flt").as_float() == 1.5f);

    // Attribute hint lookup
    XmlAttribute hint;
    CHECK(root.attribute("i32", hint).as_int() == -42);
    CHECK(root.attribute("u32", hint).as_uint() == 4000000000u);
    CHECK(root.attribute("i32", hint).as_int() == -42); // wrap-around

    // Child ordering: prepend, insert_after, insert_before, move, copy, remove
    XmlNode m2 = root.append_child("Measure");
    m2.append_attribute("n") = 2;
    XmlNode m1 = root.prepend_child("Measure");
    m1.append_attribute("n") = 1;
    XmlNode m3 = root.insert_child_after("Measure", m2);
    m3.append_attribute("n") = 3;
    XmlNode m0 = root.insert_child_before("Measure", m1);
    m0.append_attribute("n") = 0;

    m1.text() = "hello & <world>";
    CHECK(m1.text().get() == "hello & <world>");
    CHECK(m1.child_value() == "hello & <world>");

    // Move m3 before m0
    CHECK(bool(root.insert_move_before(m3, m0)));
    CHECK(root.first_child().attribute("n").as_int() == 3);

    // Copy m1 to end
    XmlNode m1_copy = root.append_copy(m1);
    CHECK(m1_copy.attribute("n").as_int() == 1);
    CHECK(m1_copy.child_value() == "hello & <world>");

    // Remove m0
    CHECK(root.remove_child(m0));
    CHECK(root.find_child_by_attribute("Measure", "n", "0").empty());
    CHECK(root.find_child_by_attribute("Measure", "n", "2") == m2);

    // append_buffer into m2
    auto frag = m2.append_buffer("<Note><pitch>72</pitch></Note><Note><pitch>76</pitch></Note>",
                                 loia::xml_parse::default_flags | loia::xml_parse::fragment);
    REQUIRE(frag.has_value());
    CHECK(m2.find_descendants("pitch").size() == 2u);
    CHECK(m2.find_descendant("pitch").text().as_int() == 72);

    // Deep-copy document via reset(proto)
    XmlDocument cloned;
    cloned.reset(doc);
    CHECK(cloned.to_string() == doc.to_string());

    // Move document
    XmlDocument moved = loia::move(cloned);
    CHECK(cloned.document_element().empty());
    CHECK(moved.to_string() == doc.to_string());
}

TEST("xml: serialization formatting flags and escaping") {
    XmlDocument doc;
    XmlNode root = doc.append_child("root");
    root.append_attribute("q") = "a\"b'c&d<e\x01";
    XmlNode empty_el = root.append_child("empty");
    (void) empty_el;
    XmlNode cdata_el = root.append_child("cd");
    cdata_el.append_child(XmlNodeType::Cdata).set_value("foo]]>bar");
    XmlNode comm = root.append_child(XmlNodeType::Comment);
    comm.set_value("a--b-");
    XmlNode pi = root.append_child(XmlNodeType::Pi);
    pi.set_name("target");
    pi.set_value("x?>y");

    // Raw, no declaration
    const String raw = doc.to_string("", loia::xml_format::raw | loia::xml_format::no_declaration);
    CHECK(raw ==
          "<root q=\"a&quot;b'c&amp;d&lt;e&#01;\"><empty/><cd><![CDATA[foo]]]]><![CDATA[>bar]]></cd><!--a- -b- --><?target x? >y?></root>");

    // Single quotes + skip control chars + no empty element tags
    const String sq =
        doc.to_string("", loia::xml_format::raw | loia::xml_format::no_declaration | loia::xml_format::attribute_single_quote |
                              loia::xml_format::skip_control_chars | loia::xml_format::no_empty_element_tags);
    CHECK(
        sq ==
        "<root q='a\"b&apos;c&amp;d&lt;e'><empty></empty><cd><![CDATA[foo]]]]><![CDATA[>bar]]></cd><!--a- -b- --><?target x? >y?></root>");

    // Default indent + declaration
    const String indented = doc.to_string("  ", loia::xml_format::default_flags);
    CHECK(indented.starts_with("<?xml version=\"1.0\"?>\n<root "));

    // XmlStrBufWriter
    StrBuf sb;
    XmlStrBufWriter writer(sb);
    doc.save(writer, "", loia::xml_format::raw | loia::xml_format::no_declaration);
    CHECK(sb.view() == raw.view());
}

TEST("xml: XmlTreeWalker and multi-page large document") {
    // Build a document with >1000 nodes (spanning multiple 32KB pages) and a >16KB string
    XmlDocument doc;
    XmlNode root = doc.append_child("Big");
    String huge = String::repeated('Z', 20000);
    root.append_attribute("big") = huge.view();

    for (i32 i = 0; i < 1200; ++i) {
        XmlNode item = root.append_child("Item");
        item.append_attribute("i") = i;
        item.text() = i * 2;
    }

    struct CountingWalker final : XmlTreeWalker {
        usize count = 0;
        i32 max_depth = -1;

        bool for_each(XmlNode &) override {
            ++count;
            if (depth() > max_depth) max_depth = depth();
            return true;
        }
    } walker;

    CHECK(doc.traverse(walker));
    // Big (1) + 1200 Items + 1200 Pcdata = 2401 nodes
    CHECK(walker.count == 2401u);
    CHECK(walker.max_depth == 2);

    // Roundtrip serialize + reparse
    const String serialized = doc.to_string("", loia::xml_format::raw | loia::xml_format::no_declaration);
    auto reparsed = loia::parse_xml(serialized.view());
    REQUIRE(reparsed.has_value());
    CHECK(reparsed->document_element().attribute("big").value() == huge.view());
    CHECK(reparsed->document_element().find_descendants("Item").size() == 1200u);
    CHECK(reparsed->document_element().last_child().text().as_int() == 2398);

    // Test removing children reclaims pages cleanly (verified under ASan)
    CHECK(doc.document_element().remove_children());
    CHECK(doc.document_element().first_child().empty());
}

} // namespace
