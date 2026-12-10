// Differential test comparing loia.xml byte-for-byte against stock pugixml 1.15.

#include <loia/macros/test.h>

import loia.test_xml_diff;
import loia.test;

namespace {

using loia::Span;
using loia::StrBuf;
using loia::String;
using loia::StrView;
using loia::u32;
using loia::u8;
using loia::usize;
using loia::Vec;
using loia::XmlEncoding;
using loia::Xoshiro256;

void check_identical(StrView label, StrView input, const xml_diff::Config &cfg) {
    const String ours = xml_diff::loia_record(input, cfg);
    const String theirs = xml_diff::oracle_record(input, cfg);
    const String diff = xml_diff::first_difference(ours.view(), theirs.view());
    CHECK(diff.empty(), "{}: {}", label, diff);
}

TEST("xml_diff: representative XML documents across parse and format flag matrices") {
    constexpr StrView kSamples[] = {
        R"(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.70">
  <!-- comment with entities &amp; &lt; -->
  <Score>
    <Division>480</Division>
    <Style>
      <spatium>1.74978</spatium>
      <lyricsMinBottomDistance>1.5</lyricsMinBottomDistance>
    </Style>
    <Staff id="1">
      <Measure number="1">
        <voice>
          <Chord><durationType>quarter</durationType><Note><pitch>60</pitch><tpc>14</tpc></Note></Chord>
          <Lyrics><text>café &amp; &#x266A; &#9835;</text></Lyrics>
        </voice>
      </Measure>
    </Staff>
  </Score>
</museScore>)",
        R"(<?xml version="1.0" encoding="UTF-8" standalone="no"?>
<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" "http://www.musicxml.org/dtds/partwise.dtd" [
  <!ENTITY nbsp "&#160;">
]>
<?target some processing instruction?>
<score-partwise version="4.0">
  <part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
  <part id="P1">
    <measure number="1">
      <note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
      <direction><direction-type><words><![CDATA[a < b & c > d]]></words></direction-type></direction>
    </measure>
  </part>
</score-partwise>)",
        R"(<?xml version="1.0" encoding="utf-8"?>
<GPIF>
  <GPVersion>7.5.0</GPVersion>
  <Score>
    <Title><![CDATA[Test & Title]]></Title>
    <SubTitle></SubTitle>
  </Score>
  <Tracks>
    <Track id="0">
      <Name>Steel Guitar</Name>
      <Color>194 89 89</Color>
      <Properties>
        <Property name="CapoFret"><Fret>2</Fret></Property>
        <Property name="Tuning"><Pitches>40 45 50 55 59 64</Pitches></Property>
      </Properties>
    </Track>
  </Tracks>
</GPIF>)",
        "<root a=\"1\t2\r\n3\" b='x &apos; \" &quot; y'>  leading\r\n  and  \r  trailing  <empty/><self></self></root>",
        "<vals i1=\"0\" i2=\"-42\" i3=\"2147483647\" i4=\"-2147483648\" i5=\"0x1a\" i6=\"0XFF\" u1=\"4294967295\" "
        "l1=\"9223372036854775807\" l2=\"-9223372036854775808\" L1=\"18446744073709551615\" "
        "f1=\"0.0\" f2=\"-0.0\" f3=\"3.141592653589793\" f4=\"1e-10\" f5=\"-2.5E+12\" "
        "b1=\"true\" b2=\"false\" b3=\"1\" b4=\"0\" b5=\"Yes\" b6=\"no\" b7=\"\">"
        "<n>-12345</n><d>123.456789</d><b>True</b><e/></vals>",
    };

    constexpr u32 kParseFlags[] = {
        loia::xml_parse::default_flags,
        loia::xml_parse::full,
        loia::xml_parse::minimal,
        loia::xml_parse::default_flags | loia::xml_parse::ws_pcdata,
        loia::xml_parse::default_flags | loia::xml_parse::ws_pcdata_single,
        loia::xml_parse::default_flags | loia::xml_parse::trim_pcdata,
        loia::xml_parse::default_flags | loia::xml_parse::merge_pcdata,
        loia::xml_parse::default_flags | loia::xml_parse::embed_pcdata,
        loia::xml_parse::default_flags | loia::xml_parse::wnorm_attribute,
        loia::xml_parse::full | loia::xml_parse::fragment,
    };

    constexpr u32 kFormatFlags[] = {
        loia::xml_format::default_flags,
        loia::xml_format::raw,
        loia::xml_format::raw | loia::xml_format::no_declaration,
        loia::xml_format::indent | loia::xml_format::indent_attributes | loia::xml_format::no_empty_element_tags,
        loia::xml_format::indent | loia::xml_format::attribute_single_quote | loia::xml_format::no_escapes,
        loia::xml_format::default_flags | loia::xml_format::write_bom | loia::xml_format::skip_control_chars,
    };
    constexpr XmlEncoding kFormatEncs[] = {
        XmlEncoding::Utf8, XmlEncoding::Utf8, XmlEncoding::Utf8, XmlEncoding::Utf8, XmlEncoding::Utf8, XmlEncoding::Utf8,
    };

    for (usize s = 0; s < sizeof(kSamples) / sizeof(kSamples[0]); ++s) {
        for (usize p = 0; p < sizeof(kParseFlags) / sizeof(kParseFlags[0]); ++p) {
            for (int inplace = 0; inplace < 2; ++inplace) {
                xml_diff::Config cfg;
                cfg.parse_flags = kParseFlags[p];
                cfg.in_place = (inplace != 0);
                cfg.values = (s == 4);
                cfg.format_flags = Span<const u32>(kFormatFlags, sizeof(kFormatFlags) / sizeof(kFormatFlags[0]));
                cfg.out_encodings = Span<const XmlEncoding>(kFormatEncs, sizeof(kFormatEncs) / sizeof(kFormatEncs[0]));
                check_identical(loia::format("sample={} pflag={} inplace={}", s, p, inplace).view(), kSamples[s], cfg);
            }
        }
    }
}

TEST("xml_diff: multi-encoding roundtrips (UTF-8, UTF-16LE/BE, UTF-32LE/BE, Latin-1)") {
    constexpr StrView kSource = "<?xml version=\"1.0\"?><root attr=\"café\">héllo 𝄞</root>";
    auto parsed = loia::parse_xml(kSource, loia::xml_parse::full);
    REQUIRE(parsed.has_value());

    constexpr XmlEncoding kEncodings[] = {
        XmlEncoding::Utf8, XmlEncoding::Utf16Le, XmlEncoding::Utf16Be, XmlEncoding::Utf32Le, XmlEncoding::Utf32Be, XmlEncoding::Latin1,
    };

    constexpr u32 kOutFlags[] = {
        loia::xml_format::default_flags, loia::xml_format::default_flags | loia::xml_format::write_bom,
        loia::xml_format::raw,           loia::xml_format::raw | loia::xml_format::write_bom,
        loia::xml_format::raw,           loia::xml_format::raw,
    };
    constexpr XmlEncoding kOutEncs[] = {
        XmlEncoding::Utf8, XmlEncoding::Utf16Le, XmlEncoding::Utf16Be, XmlEncoding::Utf32Le, XmlEncoding::Utf32Be, XmlEncoding::Latin1,
    };

    for (XmlEncoding enc : kEncodings) {
        for (int with_bom = 0; with_bom < 2; ++with_bom) {
            const u32 save_flags = loia::xml_format::raw | (with_bom ? loia::xml_format::write_bom : 0u);
            const String encoded = parsed->to_string("\t", save_flags, enc);

            xml_diff::Config cfg;
            cfg.parse_flags = loia::xml_parse::full;
            cfg.in_encoding = (enc == XmlEncoding::Latin1) ? XmlEncoding::Latin1 : XmlEncoding::Auto;
            cfg.format_flags = Span<const u32>(kOutFlags, sizeof(kOutFlags) / sizeof(kOutFlags[0]));
            cfg.out_encodings = Span<const XmlEncoding>(kOutEncs, sizeof(kOutEncs) / sizeof(kOutEncs[0]));
            check_identical(loia::format("enc={} bom={}", static_cast<int>(enc), with_bom).view(), encoded.view(), cfg);

            cfg.in_place = true;
            check_identical(loia::format("enc={} bom={} inplace", static_cast<int>(enc), with_bom).view(), encoded.view(), cfg);
        }
    }
}

TEST("xml_diff: malformed XML status, offset, and partial tree parity") {
    constexpr StrView kMalformed[] = {
        "",
        "   \r\n\t  ",
        "<",
        "<>",
        "<a>",
        "<a></b>",
        "<a><b></a>",
        "<a><b></b>",
        "<a attr=1/>",
        "<a attr=\"unterminated/>",
        "<!-- unterminated comment",
        "<![CDATA[unterminated cdata",
        "<?xml version=\"1.0\" unclosed",
        "<!DOCTYPE root [ <!ELEMENT a (#PCDATA)>",
        "<a></a extra>",
        "<a/>extra",
        "<1bad/>",
        "<?",
        "<!",
        "<!-",
        "<a>text</b><c/>",
        "<a b=\"1\" c='2'>ok<d>",
    };

    constexpr u32 kFmt[] = {loia::xml_format::raw | loia::xml_format::no_declaration};
    constexpr XmlEncoding kEnc[] = {XmlEncoding::Utf8};

    constexpr u32 kMalformedFlags[] = {
        loia::xml_parse::default_flags,
        loia::xml_parse::full,
        loia::xml_parse::default_flags | loia::xml_parse::fragment,
    };

    for (usize i = 0; i < sizeof(kMalformed) / sizeof(kMalformed[0]); ++i) {
        for (u32 flags : kMalformedFlags) {
            xml_diff::Config cfg;
            cfg.parse_flags = flags;
            cfg.format_flags = Span<const u32>(kFmt, 1);
            cfg.out_encodings = Span<const XmlEncoding>(kEnc, 1);
            check_identical(loia::format("malformed[{}] flags={}", i, flags).view(), kMalformed[i], cfg);
        }
    }
}

String gen_random_xml(Xoshiro256 &rng, int depth) {
    static constexpr StrView kTags[] = {"a", "b", "note", "Score", "pitch", "item_1", "x-y", "ns:tag"};
    static constexpr StrView kAttrs[] = {"id", "type", "v", "num", "flag", "xml:lang"};
    static constexpr StrView kTextBits[] = {
        "hello", "123", "-45.67", "true", " &amp; ", " &lt;&gt; ", "&#65;", "&#x1F3B5;", "café", "  \t\r\n  ", "",
    };

    auto pick = [&](usize n) -> usize { return static_cast<usize>(rng.next_u64() % n); };

    StrBuf out;
    if (depth == 0) {
        if ((rng.next_u32() & 1u) != 0) out.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
        if ((rng.next_u32() & 3u) == 0) out.append("<!-- top comment -->\n");
    }

    const StrView tag = kTags[pick(sizeof(kTags) / sizeof(kTags[0]))];
    out.push_back('<');
    out.append(tag);

    const usize nattrs = pick(4);
    for (usize i = 0; i < nattrs; ++i) {
        const char q = (rng.next_u32() & 1u) ? '"' : '\'';
        out.push_back(' ');
        out.append(kAttrs[pick(sizeof(kAttrs) / sizeof(kAttrs[0]))]);
        out.push_back('=');
        out.push_back(q);
        out.append(kTextBits[pick(sizeof(kTextBits) / sizeof(kTextBits[0]))]);
        out.push_back(q);
    }

    if (depth >= 3 || pick(5) == 0) {
        out.append("/>");
        return out.take();
    }

    out.push_back('>');
    const usize nchildren = pick(4);
    for (usize i = 0; i < nchildren; ++i) {
        const usize kind = pick(6);
        if (kind < 3) {
            out.append(gen_random_xml(rng, depth + 1).view());
        } else if (kind == 3) {
            out.append(kTextBits[pick(sizeof(kTextBits) / sizeof(kTextBits[0]))]);
        } else if (kind == 4) {
            out.append("<![CDATA[raw < & > data]]>");
        } else {
            out.append("<!-- c -->");
        }
    }
    out.append("</");
    out.append(tag);
    out.push_back('>');
    return out.take();
}

TEST("xml_diff: seeded fuzz parity over 200 generated and mutated documents") {
    Xoshiro256 rng(0x584D4C5F44494646ULL);
    constexpr u32 kFmt[] = {loia::xml_format::default_flags, loia::xml_format::raw | loia::xml_format::no_declaration};
    constexpr XmlEncoding kEnc[] = {XmlEncoding::Utf8, XmlEncoding::Utf8};

    for (usize i = 0; i < 200; ++i) {
        String doc = gen_random_xml(rng, 0);
        // Mutate every 4th document to exercise parser error paths too.
        if ((i & 3u) == 3u && !doc.empty()) {
            const usize pos = static_cast<usize>(rng.next_u64() % doc.size());
            const u32 op = rng.next_u32() % 3u;
            if (op == 0) {
                doc.resize(pos);
            } else if (op == 1) {
                doc[pos] = '<';
            } else {
                doc[pos] = '"';
            }
        }

        xml_diff::Config cfg;
        cfg.parse_flags = (i & 1u) ? loia::xml_parse::full : loia::xml_parse::default_flags;
        cfg.in_place = ((i & 2u) != 0);
        cfg.values = true;
        cfg.format_flags = Span<const u32>(kFmt, 2);
        cfg.out_encodings = Span<const XmlEncoding>(kEnc, 2);
        check_identical(loia::format("fuzz[{}]", i).view(), doc.view(), cfg);
    }
}

} // namespace
