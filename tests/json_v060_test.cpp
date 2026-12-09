#include <charconv>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <loia/json.h>
#include <loia/json_reflect.h>
#include <loia/test.h>
#include <loia/vec.h>

namespace {

// Exact-size heap allocation with NO trailing NUL byte so ASan traps any 1-byte or SIMD over-read past end.
struct HeapSlice {
    std::unique_ptr<char[]> buf;
    loia::usize len = 0;

    explicit HeapSlice(std::string_view sv) : buf(sv.empty() ? nullptr : std::make_unique<char[]>(sv.size())), len(sv.size()) {
        if (!sv.empty()) {
            std::memcpy(buf.get(), sv.data(), sv.size());
        }
    }

    [[nodiscard]] loia::StrView view() const noexcept { return loia::StrView(buf.get(), len); }
};

[[nodiscard]] inline loia::u64 bits_of(double d) noexcept { return __builtin_bit_cast(loia::u64, d); }

[[nodiscard]] inline loia::StrView to_base_sv(std::string_view sv) noexcept { return loia::StrView(sv.data(), sv.size()); }

[[nodiscard]] inline std::string_view to_std_sv(loia::StrView sv) noexcept { return std::string_view(sv.data(), sv.size()); }

struct StrOnly {
    loia::String v{};

    bool operator==(const StrOnly &) const = default;
};

struct I64Only {
    loia::i64 v = 0;

    bool operator==(const I64Only &) const = default;
};

struct U64Only {
    loia::u64 v = 0;

    bool operator==(const U64Only &) const = default;
};

struct F64Only {
    loia::f64 v = 0.0;

    bool operator==(const F64Only &) const = default;
};

struct VecI32Doc {
    loia::Vec<loia::i32> arr{};

    bool operator==(const VecI32Doc &) const = default;
};

struct VecI64Doc {
    loia::Vec<loia::i64> arr{};

    bool operator==(const VecI64Doc &) const = default;
};

struct VecU64Doc {
    loia::Vec<loia::u64> arr{};

    bool operator==(const VecU64Doc &) const = default;
};

struct VecF64Doc {
    loia::Vec<loia::f64> arr{};

    bool operator==(const VecF64Doc &) const = default;
};

// MNX-like 10-struct schema for full byte-for-byte writer / reflect / DOM parity.
struct MnxPitch {
    loia::String step{};
    int octave = 4;
    loia::Optional<int> alter{};

    bool operator==(const MnxPitch &) const = default;
};

struct MnxMarkings {
    bool staccato = false;
    bool accent = false;
    bool tenuto = false;
    loia::Optional<loia::String> dynamic{};

    bool operator==(const MnxMarkings &) const = default;
};

struct MnxNote {
    loia::String id{};
    MnxPitch pitch{};
    loia::Optional<int> staff{};
    loia::Optional<bool> tied{};
    loia::Optional<MnxMarkings> markings{};

    bool operator==(const MnxNote &) const = default;
};

struct MnxDuration {
    loia::String base{};
    int dots = 0;
    double ratio = 1.0;

    bool operator==(const MnxDuration &) const = default;
};

struct MnxEvent {
    loia::String id{};
    MnxDuration duration{};
    loia::Vec<MnxNote> notes{};
    loia::Optional<int> staff{};
    loia::Optional<loia::String> voice{};

    bool operator==(const MnxEvent &) const = default;
};

struct MnxSequence {
    loia::String voice{};
    int staff = 1;
    loia::Vec<MnxEvent> content{};

    bool operator==(const MnxSequence &) const = default;
};

struct MnxMeasure {
    int number = 1;
    loia::Optional<loia::String> barline{};
    loia::Vec<MnxSequence> sequences{};

    bool operator==(const MnxMeasure &) const = default;
};

struct MnxPart {
    loia::String id{};
    loia::String name{};
    loia::Vec<MnxMeasure> measures{};

    bool operator==(const MnxPart &) const = default;
};

struct MnxGlobalInfo {
    loia::String title{};
    int version = 1;
    double tempo = 120.0;

    bool operator==(const MnxGlobalInfo &) const = default;
};

struct MnxScore {
    MnxGlobalInfo global{};
    loia::Vec<MnxPart> parts{};

    bool operator==(const MnxScore &) const = default;
};

[[nodiscard]] loia::u64 scalar_parse_u64(std::string_view digits) {
    loia::u64 val = 0;
    for (char c : digits) {
        val = val * 10ULL + static_cast<loia::u64>(c - '0');
    }
    return val;
}

[[nodiscard]] double scalar_parse_f64(std::string_view text) {
    double val = 0.0;
    const auto res = std::from_chars(text.data(), text.data() + text.size(), val);
    CHECK(res.ec == std::errc{}, "from_chars failed on: {}", text);
    CHECK(res.ptr == text.data() + text.size(), "from_chars trailing on: {}", text);
    return val;
}

[[nodiscard]] std::string make_mixed_ws(loia::usize len) {
    static constexpr char kWs[4] = {' ', '\t', '\n', '\r'};
    std::string out(len, ' ');
    for (loia::usize i = 0; i < len; ++i) {
        out[i] = kWs[i & 3u];
    }
    return out;
}

[[nodiscard]] std::string expected_json_escaped(std::string_view raw, bool escape_slash, bool escape_del) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.push_back('"');
    for (unsigned char c : raw) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '/':
                if (escape_slash) {
                    out += "\\/";
                } else {
                    out.push_back('/');
                }
                break;
            case 0x7Fu:
                if (escape_del) {
                    out += "\\u007f";
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
            default:
                if (c < 0x20u) {
                    out += "\\u00";
                    out.push_back(kHex[c >> 4]);
                    out.push_back(kHex[c & 0x0Fu]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

// --- 1. AVX2 & SSE4.2 32-byte / 16-byte exact-size non-NUL heap-buffer boundary sweeps ---

TEST("JsonV060BoundaryTest/SkipWsExactNonNulSweep") {
    // Pure whitespace (spaces and mixed whitespace) of every length 0..96 to EOF.
    for (loia::usize len = 0; len <= 96; ++len) {
        for (bool mixed : {false, true}) {
            const std::string ws = mixed ? make_mixed_ws(len) : std::string(len, ' ');
            const HeapSlice hs(ws);

            loia::JsonReader r(hs.view());
            r.skip_ws();
            CHECK(r.offset() == len, "len={} mixed={}", len, mixed);
            CHECK(r.at_end(), "len={}", len);
            CHECK(r.expect_eof(), "len={}", len);
            CHECK(!r.has_error(), "len={}", len);

            loia::JsonReader r_peek(hs.view());
            CHECK(r_peek.peek() == loia::JsonToken::Eof, "len={}", len);
            CHECK(r_peek.offset() == len, "len={}", len);
        }
    }

    // Leading whitespace of length 0..96 before scalar/container tokens, plus trailing whitespace boundaries.
    const std::pair<std::string_view, loia::JsonToken> targets[] = {
        {"true", loia::JsonToken::Bool},     {"null", loia::JsonToken::Null},        {"12345", loia::JsonToken::Number},
        {"\"ok\"", loia::JsonToken::String}, {"[1,2]", loia::JsonToken::ArrayStart}, {"{}", loia::JsonToken::ObjectStart},
    };
    for (loia::usize lead = 0; lead <= 96; ++lead) {
        const std::string ws = (lead & 1u) ? make_mixed_ws(lead) : std::string(lead, ' ');
        for (const auto &[tok_str, tok_kind] : targets) {
            const HeapSlice hs(ws + std::string(tok_str));
            loia::JsonReader r(hs.view());
            CHECK(r.peek() == tok_kind, "lead={} tok={}", lead, tok_str);
            CHECK(r.offset() == lead, "lead={} tok={}", lead, tok_str);
            CHECK(r.skip_value(), "lead={} tok={}", lead, tok_str);
            CHECK(r.expect_eof(), "lead={} tok={}", lead, tok_str);
        }
    }

    // Trailing whitespace of critical 16B/32B boundary lengths after a short value.
    for (loia::usize trail : {loia::usize{0}, loia::usize{1}, loia::usize{15}, loia::usize{16}, loia::usize{17}, loia::usize{31},
                              loia::usize{32}, loia::usize{33}, loia::usize{47}, loia::usize{48}, loia::usize{49}, loia::usize{63},
                              loia::usize{64}, loia::usize{65}, loia::usize{95}, loia::usize{96}}) {
        const HeapSlice hs(std::string("1") + make_mixed_ws(trail));
        const auto dom = loia::parse_json(hs.view());
        REQUIRE(dom.has_value(), "trail={}", trail);
        CHECK(dom->i64_or() == 1);
    }

    // Non-JSON whitespace control bytes (<= 0x20 but not ' ', '\t', '\n', '\r') must terminate skip_ws at exact offset k.
    for (loia::usize k = 0; k <= 96; ++k) {
        for (char bad_ws : {'\x00', '\x0B', '\x0C', '\x1F'}) {
            std::string buf(97, ' ');
            buf[k] = bad_ws;
            const HeapSlice hs(std::string_view(buf.data(), k + 1));
            loia::JsonReader r(hs.view());
            r.skip_ws();
            CHECK(r.offset() == k, "k={} byte={}", k, static_cast<int>(static_cast<unsigned char>(bad_ws)));
        }
    }

    // Internal container whitespace runs of length 0..96 around '[', ',', ':', ']'.
    for (loia::usize ws_len : {loia::usize{0}, loia::usize{1}, loia::usize{15}, loia::usize{16}, loia::usize{17}, loia::usize{31},
                               loia::usize{32}, loia::usize{33}, loia::usize{47}, loia::usize{48}, loia::usize{49}, loia::usize{63},
                               loia::usize{64}, loia::usize{65}, loia::usize{95}, loia::usize{96}}) {
        const std::string ws = make_mixed_ws(ws_len);
        const std::string doc = ws + "{" + ws + "\"k\"" + ws + ":" + ws + "[" + ws + "1" + ws + "," + ws + "2" + ws + "]" + ws + "}" + ws;
        const HeapSlice hs(doc);
        const auto dom = loia::parse_json(hs.view());
        REQUIRE(dom.has_value(), "ws_len={}", ws_len);
        CHECK((*dom)["k"][0].i64_or() == 1);
        CHECK((*dom)["k"][1].i64_or() == 2);
    }
}

TEST("JsonV060BoundaryTest/ReadStringAndDomExactNonNulSweep") {
    // 1. Unescaped ASCII strings across content lengths 0..96 (buffer lengths 2..98, covering all 16B/32B boundaries).
    for (loia::usize slen = 0; slen <= 96; ++slen) {
        std::string payload(slen, 'a');
        for (loia::usize i = 0; i < slen; ++i) {
            payload[i] = static_cast<char>('A' + (i % 26));
        }
        const std::string quoted = std::string("\"") + payload + "\"";
        const HeapSlice hs(quoted);

        // Fresh SSO destination String.
        {
            loia::JsonReader r(hs.view());
            loia::String out;
            REQUIRE(r.read_string(out), "slen={}", slen);
            CHECK(r.expect_eof(), "slen={}", slen);
            CHECK(to_std_sv(out.view()) == payload);
        }
        // Pre-allocated heap destination String (bypasses is_short fast path).
        {
            loia::JsonReader r(hs.view());
            loia::String out = loia::String::repeated('Z', 40);
            REQUIRE(r.read_string(out), "slen={}", slen);
            CHECK(r.expect_eof(), "slen={}", slen);
            CHECK(to_std_sv(out.view()) == payload);
        }
        // DOM parse_json.
        {
            const auto dom = loia::parse_json(hs.view());
            REQUIRE(dom.has_value(), "slen={}", slen);
            CHECK(to_std_sv(dom->str_or()) == payload);
        }
        // Reflected StrOnly in {"v":"..."}.
        {
            const HeapSlice obj_hs(std::string("{\"v\":") + quoted + "}");
            const auto res = loia::from_json<StrOnly>(obj_hs.view());
            REQUIRE(res.has_value(), "slen={}", slen);
            CHECK(to_std_sv(res->v.view()) == payload);
        }
    }

    // 2. Escapes at offset k for every k in 0..66 across exact boundary lengths.
    struct EscCase {
        std::string_view esc_seq;
        std::string_view decoded;
    };

    const EscCase esc_cases[] = {
        {"\\n", "\n"}, {"\\\"", "\""}, {"\\\\", "\\"}, {"\\/", "/"}, {"\\u0041", "A"}, {"\\uD834\\uDD1E", "\xF0\x9D\x84\x9E"},
    };
    const loia::usize total_targets[] = {16, 17, 31, 32, 33, 47, 48, 49, 63, 64, 65, 80, 96};
    for (loia::usize k = 0; k <= 66; ++k) {
        const std::string prefix(k, 'p');
        for (const auto &ec : esc_cases) {
            // Minimal length: escape right at k followed immediately by closing quote.
            {
                const std::string quoted = std::string("\"") + prefix + std::string(ec.esc_seq) + "\"";
                const std::string expected = prefix + std::string(ec.decoded);
                const HeapSlice hs(quoted);

                loia::JsonReader r(hs.view());
                loia::String s;
                REQUIRE(r.read_string(s), "k={} esc={}", k, ec.esc_seq);
                CHECK(r.expect_eof());
                CHECK(to_std_sv(s.view()) == expected);

                const auto dom = loia::parse_json(hs.view());
                REQUIRE(dom.has_value(), "k={} esc={}", k, ec.esc_seq);
                CHECK(to_std_sv(dom->str_or()) == expected);
            }
            // Padded so raw input hits exact 16B/32B boundaries after the escape.
            if (ec.esc_seq == "\\n" || ec.esc_seq == "\\uD834\\uDD1E") {
                for (loia::usize target : total_targets) {
                    if (target <= k + ec.esc_seq.size() + 2) continue;
                    const loia::usize suffix_len = target - k - ec.esc_seq.size() - 2;
                    const std::string suffix(suffix_len, 's');
                    const std::string quoted = std::string("\"") + prefix + std::string(ec.esc_seq) + suffix + "\"";
                    REQUIRE(quoted.size() == target);
                    const std::string expected = prefix + std::string(ec.decoded) + suffix;
                    const HeapSlice hs(quoted);

                    loia::JsonReader r(hs.view());
                    loia::String s;
                    REQUIRE(r.read_string(s), "k={} target={}", k, target);
                    CHECK(to_std_sv(s.view()) == expected);

                    const auto dom = loia::parse_json(hs.view());
                    REQUIRE(dom.has_value(), "k={} target={}", k, target);
                    CHECK(to_std_sv(dom->str_or()) == expected);
                }
            }
        }
    }

    // 3. Unescaped control character (0x00, 0x01, 0x1F) at every offset k in 0..66.
    for (loia::usize k = 0; k <= 66; ++k) {
        for (char ctl : {'\x00', '\x01', '\x1F'}) {
            for (loia::usize tail_len : {loia::usize{0}, loia::usize{16}, loia::usize{33}}) {
                std::string raw = std::string("\"") + std::string(k, 'a');
                raw.push_back(ctl);
                raw.append(tail_len, 'b');
                raw.push_back('"');
                const HeapSlice hs(raw);

                loia::JsonReader r(hs.view());
                loia::String out;
                CHECK(!r.read_string(out), "k={} tail={}", k, tail_len);
                CHECK(r.error().code == loia::JsonErrorCode::InvalidString);
                CHECK(r.error().offset == 1u + k);

                const auto dom = loia::parse_json(hs.view());
                CHECK(!dom.has_value());
                CHECK(dom.error().code == loia::JsonErrorCode::InvalidString);
            }
        }
    }

    // 4. UTF-8 multibyte (2B, 3B, 4B) crossing 16B & 32B boundaries for offsets k in 0..66.
    const std::string_view utf8_seqs[] = {
        "\xC3\xA9",         // U+00E9 (2 bytes)
        "\xE4\xBA\xA4",     // U+4EA4 (3 bytes)
        "\xF0\x9D\x84\x9E", // U+1D11E (4 bytes, treble clef)
    };
    for (loia::usize k = 0; k <= 66; ++k) {
        for (std::string_view seq : utf8_seqs) {
            for (loia::usize tail : {loia::usize{0}, loia::usize{1}, loia::usize{17}, loia::usize{33}}) {
                const std::string expected = std::string(k, 'a') + std::string(seq) + std::string(tail, 'z');
                const HeapSlice hs(std::string("\"") + expected + "\"");

                loia::JsonReader r(hs.view());
                loia::String s;
                REQUIRE(r.read_string(s), "k={} seq_len={} tail={}", k, seq.size(), tail);
                CHECK(r.expect_eof());
                CHECK(to_std_sv(s.view()) == expected);

                const auto dom = loia::parse_json(hs.view());
                REQUIRE(dom.has_value());
                CHECK(to_std_sv(dom->str_or()) == expected);
            }
        }
    }

    // Pure consecutive multibyte UTF-8 runs (1..30 codepoints, spanning 4..120 bytes).
    for (loia::usize reps = 1; reps <= 30; ++reps) {
        std::string expected;
        for (loia::usize r_idx = 0; r_idx < reps; ++r_idx) {
            expected += utf8_seqs[r_idx % 3];
        }
        const HeapSlice hs(std::string("\"") + expected + "\"");
        loia::JsonReader r(hs.view());
        loia::String s;
        REQUIRE(r.read_string(s), "reps={}", reps);
        CHECK(to_std_sv(s.view()) == expected);
        const auto dom = loia::parse_json(hs.view());
        REQUIRE(dom.has_value(), "reps={}", reps);
        CHECK(to_std_sv(dom->str_or()) == expected);
    }

    // Invalid UTF-8 at offsets 0..66 (validate_utf8=true rejects, validate_utf8=false accepts).
    const std::string_view bad_utf8[] = {
        "\x80",             // lone continuation
        "\xC0\xAF",         // overlong
        "\xED\xA0\x80",     // UTF-16 surrogate
        "\xF4\x90\x80\x80", // > U+10FFFF
        "\xE4\xBA",         // truncated 3-byte before quote
    };
    for (loia::usize k = 0; k <= 66; ++k) {
        for (std::string_view bad : bad_utf8) {
            const std::string expected = std::string(k, 'x') + std::string(bad);
            const HeapSlice hs(std::string("\"") + expected + "\"");

            const auto strict_dom = loia::parse_json(hs.view(), {.validate_utf8 = true});
            CHECK(!strict_dom.has_value(), "k={}", k);
            CHECK(strict_dom.error().code == loia::JsonErrorCode::InvalidUtf8);
            CHECK(strict_dom.error().offset == 1u + k);

            const auto lax_dom = loia::parse_json(hs.view(), {.validate_utf8 = false});
            REQUIRE(lax_dom.has_value(), "k={}", k);
            CHECK(to_std_sv(lax_dom->str_or()) == expected);
        }
    }

    // 5. Unterminated strings of every total buffer length 1..96 (no closing quote, exact HeapSlice).
    for (loia::usize len = 1; len <= 96; ++len) {
        std::string unterminated(len, 'a');
        unterminated[0] = '"';
        const HeapSlice hs_ascii(unterminated);
        loia::JsonReader r1(hs_ascii.view());
        loia::String out;
        CHECK(!r1.read_string(out), "len={}", len);
        CHECK(r1.error().code == loia::JsonErrorCode::UnexpectedEof);
        CHECK(!loia::parse_json(hs_ascii.view()).has_value());

        if (len >= 2) {
            unterminated[len - 1] = '\\';
            const HeapSlice hs_bs(unterminated);
            loia::JsonReader r2(hs_bs.view());
            CHECK(!r2.read_string(out), "len={}", len);
            CHECK(r2.error().code == loia::JsonErrorCode::UnexpectedEof);
        }
    }
}

TEST("JsonV060BoundaryTest/SkipValueExactNonNulSweep") {
    // Strings of lengths 0..96 via standalone skip_value, read_raw_value, and embedded {"skip":...,"keep":42}.
    for (loia::usize slen = 0; slen <= 96; ++slen) {
        const std::string str_json = std::string("\"") + std::string(slen, 's') + "\"";
        {
            const HeapSlice hs(str_json);
            loia::JsonReader r1(hs.view());
            REQUIRE(r1.skip_value(), "slen={}", slen);
            CHECK(r1.expect_eof());

            loia::JsonReader r2(hs.view());
            loia::StrView raw;
            REQUIRE(r2.read_raw_value(raw), "slen={}", slen);
            CHECK(r2.expect_eof());
            CHECK(to_std_sv(raw) == str_json);
        }
        {
            const HeapSlice hs(std::string("{\"skip\":") + str_json + ",\"keep\":42}");
            loia::JsonReader r(hs.view());
            REQUIRE(r.begin_object());
            bool first = true;
            loia::String k;
            int keep_val = 0;
            while (r.next_object_key(first, k)) {
                if (k == "skip") {
                    REQUIRE(r.skip_value(), "slen={}", slen);
                } else if (k == "keep") {
                    REQUIRE(r.read_int(keep_val));
                }
            }
            REQUIRE(!r.has_error());
            CHECK(r.expect_eof());
            CHECK(keep_val == 42);
        }
    }

    // Escapes and multibyte UTF-8 at offset k = 0..66 inside skip_value.
    for (loia::usize k = 0; k <= 66; ++k) {
        const std::string esc_str = std::string("\"") + std::string(k, 'a') + "\\n\\uD834\\uDD1E" + std::string(17, 'b') + "\"";
        const std::string utf_str = std::string("\"") + std::string(k, 'a') + "\xF0\x9D\x84\x9E\xE4\xBA\xA4" + std::string(17, 'b') + "\"";
        for (const std::string &cand : {esc_str, utf_str}) {
            const HeapSlice hs(cand);
            loia::JsonReader r(hs.view());
            REQUIRE(r.skip_value(), "k={}", k);
            CHECK(r.expect_eof());
        }
    }

    // Nested objects/arrays with whitespace runs crossing 16B & 32B boundaries.
    for (loia::usize ws_len :
         {loia::usize{0}, loia::usize{1}, loia::usize{15}, loia::usize{16}, loia::usize{17}, loia::usize{31}, loia::usize{32},
          loia::usize{33}, loia::usize{47}, loia::usize{48}, loia::usize{63}, loia::usize{64}, loia::usize{65}, loia::usize{96}}) {
        const std::string ws = make_mixed_ws(ws_len);
        const std::string nested = ws + "{\"a\":" + ws + "[1,true,null,\"abc\",{\"b\":" + ws + "[]" + ws + "}]" + ws + "}" + ws;
        const HeapSlice hs(nested);
        loia::JsonReader r(hs.view());
        REQUIRE(r.skip_value(), "ws_len={}", ws_len);
        CHECK(r.expect_eof());
    }

    // Numbers (ints & fractional floats) inside skip_value at 15/16/17/21/24/32-byte boundaries.
    for (std::string_view num_lit : {"0", "-12345678", "1234567890123456789", "-98765432.10987654e-12"}) {
        for (loia::usize ws : {loia::usize{0}, loia::usize{1}, loia::usize{15}, loia::usize{16}, loia::usize{17}, loia::usize{21},
                               loia::usize{24}, loia::usize{32}}) {
            const HeapSlice hs(std::string(num_lit) + std::string(ws, ' '));
            loia::JsonReader r(hs.view());
            REQUIRE(r.skip_value(), "num={} ws={}", num_lit, ws);
            CHECK(r.expect_eof());
        }
    }

    // Truncated nested container at every cut offset (ASan over-read trap).
    const std::string complex_doc = "{\"skip\":{\"arr\":[1,2,\"abcdefghijklmnop\",{\"x\":\"\\n\\u0041\"}],\"empty\":{}},\"keep\":42}";
    for (loia::usize cut = 0; cut < complex_doc.size(); ++cut) {
        const HeapSlice hs(std::string_view(complex_doc.data(), cut));
        loia::JsonReader r(hs.view());
        CHECK(!(r.skip_value() && r.expect_eof()), "cut={}", cut);
    }
}

TEST("JsonV060BoundaryTest/NumberParsingBoundaryAndPmaddubsParity") {
    // 1. Exhaustive digit-count (1..19) and digit-pattern (0..9) parity check against scalar reference.
    std::vector<std::string> digit_patterns;
    digit_patterns.reserve(2400);
    for (int d = 1; d <= 19; ++d) {
        for (char c = '1'; c <= '9'; ++c) {
            digit_patterns.push_back(std::string(static_cast<loia::usize>(d), c));
        }
        {
            std::string pow10(static_cast<loia::usize>(d), '0');
            pow10[0] = '1';
            digit_patterns.push_back(pow10);
        }
        {
            std::string asc;
            std::string desc;
            for (int pos = 0; pos < d; ++pos) {
                asc.push_back(static_cast<char>('0' + ((pos + 1) % 10)));
                desc.push_back(static_cast<char>('0' + (9 - (pos % 10))));
            }
            digit_patterns.push_back(asc);
            digit_patterns.push_back(desc);
        }
        // Per-position digit sweep (tests every SIMD lane of 8-digit / 16-digit / 19-digit reduction).
        for (int pos = 0; pos < d; ++pos) {
            for (char c = '0'; c <= '9'; ++c) {
                if (pos == 0 && c == '0' && d > 1) continue;
                std::string s(static_cast<loia::usize>(d), '5');
                if (pos == 0 && c == '0') {
                    s = "0";
                } else {
                    s[static_cast<loia::usize>(pos)] = c;
                }
                digit_patterns.push_back(s);
            }
        }
    }
    // Also add 20-digit u64 max boundary.
    digit_patterns.push_back("18446744073709551615");

    const loia::usize slack_spaces[] = {0, 1, 2, 4, 8, 15, 16, 17, 21, 24, 31, 32, 33};
    for (const std::string &pat : digit_patterns) {
        const loia::u64 expected_u64 = scalar_parse_u64(pat);
        // Standalone exact HeapSlice and critical slack boundaries.
        for (loia::usize ws : {loia::usize{0}, loia::usize{1}, loia::usize{15}, loia::usize{16}, loia::usize{17}, loia::usize{21},
                               loia::usize{24}, loia::usize{32}}) {
            const HeapSlice hs(pat + std::string(ws, ' '));
            loia::JsonReader ru(hs.view());
            loia::u64 got_u = 0;
            REQUIRE(ru.read_u64(got_u), "pat={} ws={}", pat, ws);
            CHECK(got_u == expected_u64, "pat={}", pat);
            CHECK(ru.expect_eof());

            if (expected_u64 <= static_cast<loia::u64>(std::numeric_limits<loia::i64>::max())) {
                const loia::i64 expected_i64 = static_cast<loia::i64>(expected_u64);
                loia::JsonReader ri(hs.view());
                loia::i64 got_i = 0;
                REQUIRE(ri.read_i64(got_i), "pat={} ws={}", pat, ws);
                CHECK(got_i == expected_i64, "pat={}", pat);
                CHECK(ri.expect_eof());

                if (pat != "0") {
                    const HeapSlice neg_hs(std::string("-") + pat + std::string(ws, ' '));
                    loia::JsonReader rneg(neg_hs.view());
                    loia::i64 got_neg = 0;
                    REQUIRE(rneg.read_i64(got_neg), "pat=-{} ws={}", pat, ws);
                    CHECK(got_neg == -expected_i64, "pat=-{}", pat);
                    CHECK(rneg.expect_eof());
                }
            }
            if (expected_u64 <= static_cast<loia::u64>(std::numeric_limits<int>::max())) {
                loia::JsonReader rint(hs.view());
                int got_int = 0;
                REQUIRE(rint.read_int(got_int), "pat={} ws={}", pat, ws);
                CHECK(got_int == static_cast<int>(expected_u64));
                CHECK(rint.expect_eof());
            }
        }
    }

    // INT64_MIN & exact overflow boundaries across critical slacks.
    for (loia::usize ws : slack_spaces) {
        {
            const HeapSlice hs(std::string("-9223372036854775808") + std::string(ws, ' '));
            loia::JsonReader r(hs.view());
            loia::i64 v = 0;
            REQUIRE(r.read_i64(v), "ws={}", ws);
            CHECK(v == std::numeric_limits<loia::i64>::min());
            CHECK(r.expect_eof());
        }
        {
            const HeapSlice hs(std::string("9223372036854775808") + std::string(ws, ' '));
            loia::JsonReader r(hs.view());
            loia::i64 v = 0;
            CHECK(!r.read_i64(v), "ws={}", ws);
            CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
        }
        {
            const HeapSlice hs(std::string("-9223372036854775809") + std::string(ws, ' '));
            loia::JsonReader r(hs.view());
            loia::i64 v = 0;
            CHECK(!r.read_i64(v), "ws={}", ws);
            CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
        }
        {
            const HeapSlice hs(std::string("18446744073709551616") + std::string(ws, ' '));
            loia::JsonReader r(hs.view());
            loia::u64 v = 0;
            CHECK(!r.read_u64(v), "ws={}", ws);
            CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
        }
    }

    // 2. Reflected & DOM boundary sweeps for 1..19-digit ints at exact 15/16/17/21/24/32-byte slack.
    for (int d = 1; d <= 19; ++d) {
        std::string asc;
        for (int pos = 0; pos < d; ++pos) {
            asc.push_back(static_cast<char>('1' + (pos % 9)));
        }
        const loia::u64 expected_u = scalar_parse_u64(asc);
        for (loia::usize ws : slack_spaces) {
            {
                const HeapSlice hs(std::string("{\"v\":") + asc + "}" + std::string(ws, ' '));
                const auto dom = loia::parse_json(hs.view());
                REQUIRE(dom.has_value(), "d={} ws={}", d, ws);
                CHECK(dom->operator[]("v").u64_or() == expected_u);

                const auto u_doc = loia::from_json<U64Only>(hs.view());
                REQUIRE(u_doc.has_value(), "d={} ws={}", d, ws);
                CHECK(u_doc->v == expected_u);
            }
            if (expected_u <= static_cast<loia::u64>(std::numeric_limits<loia::i64>::max())) {
                const loia::i64 expected_i = static_cast<loia::i64>(expected_u);
                const HeapSlice hs_neg(std::string("{\"v\":-") + asc + "}" + std::string(ws, ' '));
                const auto i_doc = loia::from_json<I64Only>(hs_neg.view());
                REQUIRE(i_doc.has_value(), "d={} ws={}", d, ws);
                CHECK(i_doc->v == -expected_i);
            }
        }
    }

    // Vector of 1..19-digit numbers hitting array-tail slack boundaries.
    {
        std::string arr_json = "{\"arr\":[";
        std::vector<loia::u64> expected_vec;
        for (int d = 1; d <= 19; ++d) {
            std::string num_s;
            for (int pos = 0; pos < d; ++pos) {
                num_s.push_back(static_cast<char>('0' + ((pos + d) % 9) + 1));
            }
            if (d > 1) arr_json.push_back(',');
            arr_json += num_s;
            expected_vec.push_back(scalar_parse_u64(num_s));
        }
        arr_json += "]}";
        for (loia::usize ws : slack_spaces) {
            const HeapSlice hs(arr_json + std::string(ws, ' '));
            const auto doc = loia::from_json<VecU64Doc>(hs.view());
            REQUIRE(doc.has_value(), "ws={}", ws);
            REQUIRE(doc->arr.size() == expected_vec.size());
            for (loia::usize i = 0; i < expected_vec.size(); ++i) {
                CHECK(doc->arr[i] == expected_vec[i], "i={}", i);
            }
        }
    }

    // 3. Fractional floats (1..16 int digits + '.' + 1..16 frac digits) at 15/16/17/21/24/32-byte boundaries.
    std::vector<std::string> float_lits = {
        "0.0",
        "-0.0",
        "0.5",
        "-123.456",
        "1.2345678901234567",
        "1234567890123456.5",
        "0.0000000123456789",
        "-98765432.10987654e-12",
        "3.141592653589793e+10",
    };
    for (int idig = 1; idig <= 16; idig += 3) {
        for (int fdig = 1; fdig <= 16; fdig += 3) {
            std::string s;
            for (int k = 0; k < idig; ++k) s.push_back(static_cast<char>('1' + (k % 9)));
            s.push_back('.');
            for (int k = 0; k < fdig; ++k) s.push_back(static_cast<char>('0' + ((k + 3) % 10)));
            float_lits.push_back(s);
            float_lits.push_back("-" + s);
        }
    }
    for (const std::string &lit : float_lits) {
        const double expected = scalar_parse_f64(lit);
        for (loia::usize ws : {loia::usize{0}, loia::usize{1}, loia::usize{15}, loia::usize{16}, loia::usize{17}, loia::usize{21},
                               loia::usize{24}, loia::usize{32}}) {
            {
                const HeapSlice hs(lit + std::string(ws, ' '));
                loia::JsonReader r(hs.view());
                double got = 0.0;
                REQUIRE(r.read_f64(got), "lit={} ws={}", lit, ws);
                CHECK(bits_of(got) == bits_of(expected), "lit={}", lit);
                CHECK(r.expect_eof());
            }
            {
                const HeapSlice hs(std::string("{\"v\":") + lit + "}" + std::string(ws, ' '));
                const auto fdoc = loia::from_json<F64Only>(hs.view());
                REQUIRE(fdoc.has_value(), "lit={} ws={}", lit, ws);
                CHECK(bits_of(fdoc->v) == bits_of(expected), "lit={}", lit);

                const auto dom = loia::parse_json(hs.view());
                REQUIRE(dom.has_value(), "lit={} ws={}", lit, ws);
                CHECK(bits_of(dom->operator[]("v").f64_or()) == bits_of(expected), "lit={}", lit);
            }
        }
    }
}

// --- 2. Imperative JsonWriter comprehensive parity & safety suite ---

TEST("JsonV060WriterTest/SelfAliasingSafety") {
    for (bool use_ext : {false, true}) {
        for (int indent : {-1, 2}) {
            const loia::JsonWriteOptions opts{.indent = indent};

            // A. write_string(w.view()) across SSO (<= 15B) and heap (> 16B) forcing multiple reallocations.
            {
                loia::StrBuf ext;
                loia::JsonWriter w = use_ext ? loia::JsonWriter(ext, opts) : loia::JsonWriter(opts);
                std::string ref_json = "[";
                w.begin_array();

                // Seed with SSO value so w.view() starts <= 15B ("[\"a\"" = 5B or "[\n  \"a\"" = 8B).
                w.write_string("a");
                if (indent >= 0) ref_json += "\n  ";
                ref_json += "\"a\"";
                CHECK(to_std_sv(w.view()) == ref_json);

                for (int iter = 0; iter < 10; ++iter) {
                    const std::string cur_copy(w.view().data(), w.view().size());
                    w.write_string(w.view());
                    if (indent >= 0) {
                        ref_json += ",\n  ";
                    } else {
                        ref_json.push_back(',');
                    }
                    ref_json += expected_json_escaped(cur_copy, false, false);
                    CHECK(to_std_sv(w.view()) == ref_json, "iter={} use_ext={}", iter, use_ext);
                }
                w.end_array();
                if (indent >= 0) ref_json += "\n";
                ref_json.push_back(']');
                CHECK(to_std_sv(w.view()) == ref_json);
                if (use_ext) {
                    CHECK(to_std_sv(ext.view()) == ref_json);
                }
            }

            // B. key(w.view()) across SSO and heap, forcing buffer growth.
            {
                loia::StrBuf ext;
                loia::JsonWriter w = use_ext ? loia::JsonWriter(ext, opts) : loia::JsonWriter(opts);
                loia::JsonWriter ref(opts);
                w.begin_object();
                ref.begin_object();
                for (int step = 0; step < 8; ++step) {
                    const std::string k_copy(w.view().data(), w.view().size());
                    w.key(w.view());
                    ref.key(to_base_sv(k_copy));
                    w.write_int(step);
                    ref.write_int(step);
                    CHECK(w.view() == ref.view(), "step={}", step);
                }
                w.end_object();
                ref.end_object();
                CHECK(w.view() == ref.view());
            }

            // C. write_raw(w.view()) when w.view() is valid JSON (SSO -> heap growth).
            {
                loia::StrBuf ext;
                loia::JsonWriter w = use_ext ? loia::JsonWriter(ext, opts) : loia::JsonWriter(opts);
                loia::JsonWriter ref(opts);
                w.begin_array();
                ref.begin_array();
                w.write_int(1);
                ref.write_int(1);
                w.write_int(2);
                ref.write_int(2);
                w.end_array();
                ref.end_array();
                // Wrap into outer array and feed w.view() slices to write_raw / write_string / key.
                for (loia::usize sub_len : {loia::usize{1}, loia::usize{3}, loia::usize{5}, w.view().size()}) {
                    const std::string slice_copy(w.view().data(), sub_len);
                    loia::StrBuf ext2;
                    loia::JsonWriter w2 = use_ext ? loia::JsonWriter(ext2, opts) : loia::JsonWriter(opts);
                    loia::JsonWriter ref2(opts);
                    w2.begin_array();
                    ref2.begin_array();
                    // Make prefix grow past heap (> 32B) first.
                    w2.write_string("0123456789abcdef0123456789abcdef");
                    ref2.write_string("0123456789abcdef0123456789abcdef");
                    const loia::StrView v = w2.view();
                    const loia::usize off = v.size() >= sub_len ? (v.size() - sub_len) : 0;
                    const loia::StrView sub = v.substr(off, sub_len);
                    const std::string sub_copy(sub.data(), sub.size());
                    w2.write_string(sub);
                    ref2.write_string(to_base_sv(sub_copy));
                    w2.begin_object();
                    ref2.begin_object();
                    const loia::StrView v_obj = w2.view();
                    const loia::StrView key_sub = v_obj.substr(1, v_obj.size() > 20 ? 18 : v_obj.size() - 1);
                    const std::string key_copy(key_sub.data(), key_sub.size());
                    w2.key(key_sub);
                    ref2.key(to_base_sv(key_copy));
                    w2.write_raw("123");
                    ref2.write_raw("123");
                    w2.end_object();
                    ref2.end_object();
                    w2.end_array();
                    ref2.end_array();
                    CHECK(w2.view() == ref2.view());
                }

                // Direct write_raw(w.view()) self-aliasing (with array prefix `[1,2]` -> `[1,2]` inside `[`).
                loia::StrBuf ext3;
                loia::JsonWriter w3 = use_ext ? loia::JsonWriter(ext3, opts) : loia::JsonWriter(opts);
                loia::JsonWriter ref3(opts);
                w3.begin_array();
                ref3.begin_array();
                w3.write_raw("{\"a\":[1,2,3,4,5,6,7,8,9,10]}");
                ref3.write_raw("{\"a\":[1,2,3,4,5,6,7,8,9,10]}");
                for (int r = 0; r < 4; ++r) {
                    const loia::StrView tail = w3.view().substr(1);
                    const std::string tail_copy(tail.data(), tail.size());
                    w3.write_raw(tail);
                    ref3.write_raw(to_base_sv(tail_copy));
                    CHECK(w3.view() == ref3.view());
                }
                w3.end_array();
                ref3.end_array();
                CHECK(w3.view() == ref3.view());
            }
        }
    }
}

TEST("JsonV060WriterTest/ViewInvarianceAndIncrementalOutput") {
    for (int indent : {-1, 0, 2}) {
        for (bool use_ext : {false, true}) {
            loia::StrBuf ext;
            const loia::JsonWriteOptions opts{.indent = indent};
            loia::JsonWriter w = use_ext ? loia::JsonWriter(ext, opts) : loia::JsonWriter(opts);

            auto check_step = [&](std::string_view expected, const char *step_name) {
                const loia::StrView v1 = w.view();
                const loia::StrView v2 = w.view();
                CHECK(to_std_sv(v1) == expected, "step={} indent={} ext={}", step_name, indent, use_ext);
                CHECK(v1 == v2, "step={}", step_name);
                CHECK(v1.data() == v2.data(), "step={}", step_name);
                if (use_ext) {
                    CHECK(ext.view() == v1, "step={}", step_name);
                    CHECK(ext.view().data() == v1.data(), "step={}", step_name);
                }
            };

            const bool compact = (indent < 0);
            const std::string ind1 = indent == 2 ? "  " : "";
            const std::string ind2 = indent == 2 ? "    " : "";
            const std::string nl = compact ? "" : "\n";
            const std::string sp = compact ? "" : " ";

            std::string acc;
            check_step(acc, "init");

            w.begin_object();
            acc += "{";
            check_step(acc, "begin_object");

            w.key("s");
            acc += nl + ind1 + "\"s\":" + sp;
            check_step(acc, "key_s");

            w.write_string("hi");
            acc += "\"hi\"";
            check_step(acc, "write_string");

            w.key("i");
            acc += "," + nl + ind1 + "\"i\":" + sp;
            check_step(acc, "key_i");

            w.write_int(-42);
            acc += "-42";
            check_step(acc, "write_int");

            w.key("i64");
            acc += "," + nl + ind1 + "\"i64\":" + sp;
            check_step(acc, "key_i64");

            w.write_i64(9000000000000000001LL);
            acc += "9000000000000000001";
            check_step(acc, "write_i64");

            w.key("u64");
            acc += "," + nl + ind1 + "\"u64\":" + sp;
            check_step(acc, "key_u64");

            w.write_u64(18446744073709551615ULL);
            acc += "18446744073709551615";
            check_step(acc, "write_u64");

            w.key("f");
            acc += "," + nl + ind1 + "\"f\":" + sp;
            check_step(acc, "key_f");

            w.write_f64(1.5);
            acc += "1.5";
            check_step(acc, "write_f64");

            w.key("b");
            acc += "," + nl + ind1 + "\"b\":" + sp;
            check_step(acc, "key_b");

            w.write_bool(true);
            acc += "true";
            check_step(acc, "write_bool");

            w.key("n");
            acc += "," + nl + ind1 + "\"n\":" + sp;
            check_step(acc, "key_n");

            w.write_null();
            acc += "null";
            check_step(acc, "write_null");

            w.key("arr");
            acc += "," + nl + ind1 + "\"arr\":" + sp;
            check_step(acc, "key_arr");

            w.begin_array();
            acc += "[";
            check_step(acc, "begin_array");

            w.write_bool(false);
            acc += nl + ind2 + "false";
            check_step(acc, "arr_bool");

            w.begin_array();
            acc += "," + nl + ind2 + "[";
            check_step(acc, "arr_empty_begin");

            w.end_array();
            acc += "]";
            check_step(acc, "arr_empty_end");

            w.begin_object();
            acc += "," + nl + ind2 + "{";
            check_step(acc, "obj_empty_begin");

            w.end_object();
            acc += "}";
            check_step(acc, "obj_empty_end");

            w.end_array();
            acc += nl + ind1 + "]";
            check_step(acc, "end_array");

            w.end_object();
            acc += nl + "}";
            check_step(acc, "end_object");

            // Check round-trip & clear/take/move semantics.
            const auto parsed = loia::parse_json(w.view());
            REQUIRE(parsed.has_value());

            if (!use_ext) {
                loia::JsonWriter moved(loia::move(w));
                CHECK(to_std_sv(moved.view()) == acc);
                const loia::String taken = moved.take();
                CHECK(to_std_sv(taken.view()) == acc);
                CHECK(moved.view().empty());
                moved.write_int(7);
                CHECK(to_std_sv(moved.view()) == "7");
                moved.clear();
                CHECK(moved.view().empty());
            } else {
                w.clear();
                CHECK(w.view().empty());
                CHECK(ext.empty());
            }

            // Verify array_scope() and object_scope() RAII wrappers produce identical incremental & final output.
            {
                loia::StrBuf scope_ext;
                loia::JsonWriter ws = use_ext ? loia::JsonWriter(scope_ext, opts) : loia::JsonWriter(opts);
                {
                    auto obj = ws.object_scope();
                    ws.key("arr");
                    {
                        auto arr = ws.array_scope();
                        ws.write_int(1);
                        ws.write_bool(true);
                    }
                    const std::string mid =
                        std::string("{") + nl + ind1 + "\"arr\":" + sp + "[" + nl + ind2 + "1," + nl + ind2 + "true" + nl + ind1 + "]";
                    CHECK(to_std_sv(ws.view()) == mid);
                }
                const std::string fin = std::string("{") + nl + ind1 + "\"arr\":" + sp + "[" + nl + ind2 + "1," + nl + ind2 + "true" + nl +
                                        ind1 + "]" + nl + "}";
                CHECK(to_std_sv(ws.view()) == fin);
            }
        }
    }
}

TEST("JsonV060WriterTest/KeyAndStringFastPathEdgeCases") {
    // 1. Key and string lengths 0..40 crossing 15/16/31/32B boundaries with plain ASCII and embedded specials.
    for (bool esc_slash : {false, true}) {
        for (bool esc_del : {false, true}) {
            for (bool repair : {false, true}) {
                const loia::JsonWriteOptions opts{
                    .indent = -1,
                    .escape_slash = esc_slash,
                    .escape_del = esc_del,
                    .repair_invalid_utf8 = repair,
                };

                // Sweep lengths 0..40 for plain keys & values.
                for (loia::usize len = 0; len <= 40; ++len) {
                    std::string s(len, 'k');
                    for (loia::usize i = 0; i < len; ++i) {
                        s[i] = static_cast<char>('a' + (i % 26));
                    }
                    loia::JsonWriter w(opts);
                    w.begin_object();
                    w.key(to_base_sv(s));
                    w.write_string(to_base_sv(s));
                    w.end_object();
                    const std::string expected = std::string("{\"") + s + "\":\"" + s + "\"}";
                    CHECK(to_std_sv(w.view()) == expected, "len={}", len);
                }

                // Every control byte 0x00..0x1F plus '"', '\\', '/', 0x7F at offsets near 0, 15, 16, 31, 32.
                std::vector<unsigned char> specials;
                for (unsigned int b = 0; b <= 0x1Fu; ++b) {
                    specials.push_back(static_cast<unsigned char>(b));
                }
                specials.push_back('"');
                specials.push_back('\\');
                specials.push_back('/');
                specials.push_back(0x7Fu);

                for (loia::usize pos : {loia::usize{0}, loia::usize{15}, loia::usize{16}, loia::usize{31}, loia::usize{32}}) {
                    for (unsigned char sp_byte : specials) {
                        std::string raw(pos + 8, 'x');
                        raw[pos] = static_cast<char>(sp_byte);

                        loia::JsonWriter w(opts);
                        w.begin_object();
                        w.key(to_base_sv(raw));
                        w.write_string(to_base_sv(raw));
                        w.end_object();

                        const std::string q = expected_json_escaped(raw, esc_slash, esc_del);
                        const std::string expected = std::string("{") + q + ":" + q + "}";
                        CHECK(to_std_sv(w.view()) == expected, "pos={} byte={} esc_slash={} esc_del={}", pos,
                              static_cast<unsigned int>(sp_byte), esc_slash, esc_del);

                        const auto parsed = loia::parse_json(w.view());
                        REQUIRE(parsed.has_value());
                        CHECK(to_std_sv((*parsed)[to_base_sv(raw)].str_or()) == raw);
                    }
                }

                // Valid and invalid UTF-8 sequences at boundary offsets.
                const std::string valid_utf8 =
                    std::string(15, 'a') + "\xC3\xA9" + std::string(14, 'b') + "\xE4\xBA\xA4" + "\xF0\x9D\x84\x9E" + "end";
                {
                    loia::JsonWriter w(opts);
                    w.begin_object();
                    w.key(to_base_sv(valid_utf8));
                    w.write_string(to_base_sv(valid_utf8));
                    w.end_object();
                    const std::string expected = std::string("{\"") + valid_utf8 + "\":\"" + valid_utf8 + "\"}";
                    CHECK(to_std_sv(w.view()) == expected);
                }

                const std::string_view invalid_samples[] = {
                    "\x80", "\xFF", "\xC0\xAF", "\xE0\x80\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80",
                };
                for (std::string_view bad : invalid_samples) {
                    const std::string raw = std::string(15, 'a') + std::string(bad) + std::string(17, 'b');
                    loia::JsonWriter w(opts);
                    w.begin_object();
                    w.key(to_base_sv(raw));
                    w.write_string(to_base_sv(raw));
                    w.end_object();
                    const loia::String repaired = loia::repair_utf8(to_base_sv(raw));
                    const std::string expected_body = repair ? std::string(repaired.data(), repaired.size()) : raw;
                    const std::string expected = std::string("{\"") + expected_body + "\":\"" + expected_body + "\"}";
                    CHECK(to_std_sv(w.view()) == expected, "repair={}", repair);
                }
            }
        }
    }
}

TEST("JsonV060WriterTest/IntegerAndDeepNestingEdgeCases") {
    // 1. Complete -10000..10000 sweep for write_int and write_i64, and 0..10000 for write_u64.
    {
        loia::JsonWriter w;
        w.begin_array();
        std::string expected = "[";
        for (int v = -10000; v <= 10000; ++v) {
            if (v > -10000) expected.push_back(',');
            w.write_int(v);
            expected += std::to_string(v);
        }
        w.end_array();
        expected.push_back(']');
        CHECK(to_std_sv(w.view()) == expected);
    }
    {
        loia::JsonWriter w;
        w.begin_array();
        std::string expected = "[";
        for (loia::i64 v = -10000; v <= 10000; ++v) {
            if (v > -10000) expected.push_back(',');
            w.write_i64(v);
            expected += std::to_string(v);
        }
        w.end_array();
        expected.push_back(']');
        CHECK(to_std_sv(w.view()) == expected);
    }
    {
        loia::JsonWriter w;
        w.begin_array();
        std::string expected = "[";
        for (loia::u64 v = 0; v <= 10000; ++v) {
            if (v > 0) expected.push_back(',');
            w.write_u64(v);
            expected += std::to_string(v);
        }
        w.end_array();
        expected.push_back(']');
        CHECK(to_std_sv(w.view()) == expected);
    }

    // 2. Extreme integer boundaries & special doubles.
    {
        loia::JsonWriter w;
        w.begin_array();
        w.write_int(std::numeric_limits<int>::min());
        w.write_int(std::numeric_limits<int>::max());
        w.write_i64(std::numeric_limits<loia::i64>::min());
        w.write_i64(std::numeric_limits<loia::i64>::max());
        w.write_i64(-100000000LL);
        w.write_i64(-10000000000000000LL);
        w.write_u64(0ULL);
        w.write_u64(99999999ULL);
        w.write_u64(100000000ULL);
        w.write_u64(9999999999999999ULL);
        w.write_u64(10000000000000000ULL);
        w.write_u64(std::numeric_limits<loia::u64>::max());
        w.write_f64(std::numeric_limits<double>::quiet_NaN());
        w.write_f64(std::numeric_limits<double>::infinity());
        w.write_f64(-std::numeric_limits<double>::infinity());
        w.end_array();
        CHECK(to_std_sv(w.view()) == "[-2147483648,2147483647,-9223372036854775808,9223372036854775807,-100000000,-10000000000000000,"
                                     "0,99999999,100000000,9999999999999999,10000000000000000,18446744073709551615,null,null,null]");
    }

    // 3. Deep container nesting (depth = 40 > SmallVec<u8, 32> inline capacity, plus depth = 64).
    for (int depth : {40, 64}) {
        loia::Json dom_leaf("leaf");
        for (int d = depth - 1; d >= 0; --d) {
            if ((d & 1) == 0) {
                loia::JsonObject o;
                o.push_back("n", loia::move(dom_leaf));
                dom_leaf = loia::Json(loia::move(o));
            } else {
                loia::JsonArray a;
                a.push_back(loia::move(dom_leaf));
                dom_leaf = loia::Json(loia::move(a));
            }
        }

        for (int indent : {-1, 0, 2}) {
            const loia::JsonWriteOptions opts{.indent = indent};
            const loia::String dom_str = loia::dump_json(dom_leaf, opts);

            loia::StrBuf ext;
            for (bool use_ext : {false, true}) {
                loia::JsonWriter w = use_ext ? loia::JsonWriter(ext, opts) : loia::JsonWriter(opts);
                for (int d = 0; d < depth; ++d) {
                    if ((d & 1) == 0) {
                        w.begin_object();
                        w.key("n");
                    } else {
                        w.begin_array();
                    }
                }
                w.write_string("leaf");
                for (int d = depth - 1; d >= 0; --d) {
                    if ((d & 1) == 0) {
                        w.end_object();
                    } else {
                        w.end_array();
                    }
                }
                CHECK(w.view() == dom_str.view(), "depth={} indent={} ext={}", depth, indent, use_ext);
                ext.clear();
            }

            const auto reparsed = loia::parse_json(dom_str.view());
            REQUIRE(reparsed.has_value());
            CHECK(*reparsed == dom_leaf);
        }
    }
}

TEST("JsonV060WriterTest/MnxScoreParityWithReflectAndDom") {
    MnxScore sc;
    sc.global.title = "Symphony No. 9 \"Choral\" \xE4\xBA\xA4\xE5\x93\x8D\xE6\x9B\xB2 \\ test";
    sc.global.version = 4;
    sc.global.tempo = 128.5;

    const char *steps[7] = {"C", "D", "E", "F", "G", "A", "B"};
    for (int p = 0; p < 2; ++p) {
        MnxPart part;
        part.id = p == 0 ? "P1" : "P2";
        part.name = p == 0 ? "Violin I" : "Violoncello";
        for (int m = 0; m < 12; ++m) {
            MnxMeasure meas;
            meas.number = m + 1;
            if (m % 4 == 3) meas.barline = loia::String("double");
            MnxSequence seq;
            seq.voice = "v1";
            seq.staff = 1;
            for (int e = 0; e < 3; ++e) {
                MnxEvent ev;
                ev.id = loia::String(std::string("e") + std::to_string(p) + "_" + std::to_string(m) + "_" + std::to_string(e));
                ev.duration.base = (e & 1) ? "eighth" : "quarter";
                ev.duration.dots = (e == 0) ? 1 : 0;
                ev.duration.ratio = 1.25;
                if (e == 2) ev.staff = 2;
                if (e == 1) ev.voice = loia::String("v2");
                for (int n = 0; n < 2; ++n) {
                    MnxNote note;
                    note.id = loia::String(std::string("n") + std::to_string(p) + "_" + std::to_string(m) + "_" + std::to_string(e) + "_" +
                                           std::to_string(n));
                    note.pitch.step = steps[(m + e + n) % 7];
                    note.pitch.octave = 4 + (n & 1);
                    if ((m + e) % 3 == 0) note.pitch.alter = 1;
                    if (n == 1) note.staff = 1;
                    if (n == 1 && (e & 1)) note.tied = true;
                    if (e == 0 && n == 0) {
                        MnxMarkings mk;
                        mk.staccato = true;
                        mk.accent = (m % 2 == 0);
                        mk.tenuto = (m % 3 == 0);
                        mk.dynamic = loia::String("mf");
                        note.markings = mk;
                    }
                    ev.notes.push_back(loia::move(note));
                }
                seq.content.push_back(loia::move(ev));
            }
            meas.sequences.push_back(loia::move(seq));
            part.measures.push_back(loia::move(meas));
        }
        sc.parts.push_back(loia::move(part));
    }

    auto build_dom = [](const MnxScore &s) -> loia::Json {
        loia::JsonObject global_obj;
        global_obj.push_back("title", loia::Json(s.global.title));
        global_obj.push_back("version", loia::Json(s.global.version));
        global_obj.push_back("tempo", loia::Json(s.global.tempo));

        loia::JsonArray parts_arr;
        for (const auto &part : s.parts) {
            loia::JsonArray meas_arr;
            for (const auto &meas : part.measures) {
                loia::JsonArray seq_arr;
                for (const auto &seq : meas.sequences) {
                    loia::JsonArray ev_arr;
                    for (const auto &ev : seq.content) {
                        loia::JsonObject dur_obj;
                        dur_obj.push_back("base", loia::Json(ev.duration.base));
                        dur_obj.push_back("dots", loia::Json(ev.duration.dots));
                        dur_obj.push_back("ratio", loia::Json(ev.duration.ratio));

                        loia::JsonArray notes_arr;
                        for (const auto &note : ev.notes) {
                            loia::JsonObject pitch_obj;
                            pitch_obj.push_back("step", loia::Json(note.pitch.step));
                            pitch_obj.push_back("octave", loia::Json(note.pitch.octave));
                            if (note.pitch.alter) pitch_obj.push_back("alter", loia::Json(*note.pitch.alter));

                            loia::JsonObject note_obj;
                            note_obj.push_back("id", loia::Json(note.id));
                            note_obj.push_back("pitch", loia::Json(loia::move(pitch_obj)));
                            if (note.staff) note_obj.push_back("staff", loia::Json(*note.staff));
                            if (note.tied.has_value()) note_obj.push_back("tied", loia::Json(*note.tied));
                            if (note.markings) {
                                loia::JsonObject mk_obj;
                                mk_obj.push_back("staccato", loia::Json(note.markings->staccato));
                                mk_obj.push_back("accent", loia::Json(note.markings->accent));
                                mk_obj.push_back("tenuto", loia::Json(note.markings->tenuto));
                                if (note.markings->dynamic) mk_obj.push_back("dynamic", loia::Json(*note.markings->dynamic));
                                note_obj.push_back("markings", loia::Json(loia::move(mk_obj)));
                            }
                            notes_arr.push_back(loia::Json(loia::move(note_obj)));
                        }

                        loia::JsonObject ev_obj;
                        ev_obj.push_back("id", loia::Json(ev.id));
                        ev_obj.push_back("duration", loia::Json(loia::move(dur_obj)));
                        ev_obj.push_back("notes", loia::Json(loia::move(notes_arr)));
                        if (ev.staff) ev_obj.push_back("staff", loia::Json(*ev.staff));
                        if (ev.voice) ev_obj.push_back("voice", loia::Json(*ev.voice));
                        ev_arr.push_back(loia::Json(loia::move(ev_obj)));
                    }
                    loia::JsonObject seq_obj;
                    seq_obj.push_back("voice", loia::Json(seq.voice));
                    seq_obj.push_back("staff", loia::Json(seq.staff));
                    seq_obj.push_back("content", loia::Json(loia::move(ev_arr)));
                    seq_arr.push_back(loia::Json(loia::move(seq_obj)));
                }
                loia::JsonObject meas_obj;
                meas_obj.push_back("number", loia::Json(meas.number));
                if (meas.barline) meas_obj.push_back("barline", loia::Json(*meas.barline));
                meas_obj.push_back("sequences", loia::Json(loia::move(seq_arr)));
                meas_arr.push_back(loia::Json(loia::move(meas_obj)));
            }
            loia::JsonObject part_obj;
            part_obj.push_back("id", loia::Json(part.id));
            part_obj.push_back("name", loia::Json(part.name));
            part_obj.push_back("measures", loia::Json(loia::move(meas_arr)));
            parts_arr.push_back(loia::Json(loia::move(part_obj)));
        }

        loia::JsonObject root;
        root.push_back("global", loia::Json(loia::move(global_obj)));
        root.push_back("parts", loia::Json(loia::move(parts_arr)));
        return loia::Json(loia::move(root));
    };

    auto write_imperative = [](loia::JsonWriter &w, const MnxScore &s) {
        w.begin_object();
        w.key("global");
        w.begin_object();
        w.key("title");
        w.write_string(s.global.title.view());
        w.key("version");
        w.write_int(s.global.version);
        w.key("tempo");
        w.write_f64(s.global.tempo);
        w.end_object();

        w.key("parts");
        w.begin_array();
        for (const auto &part : s.parts) {
            w.begin_object();
            w.key("id");
            w.write_string(part.id.view());
            w.key("name");
            w.write_string(part.name.view());
            w.key("measures");
            w.begin_array();
            for (const auto &meas : part.measures) {
                w.begin_object();
                w.key("number");
                w.write_int(meas.number);
                if (meas.barline) {
                    w.key("barline");
                    w.write_string(meas.barline->view());
                }
                w.key("sequences");
                w.begin_array();
                for (const auto &seq : meas.sequences) {
                    w.begin_object();
                    w.key("voice");
                    w.write_string(seq.voice.view());
                    w.key("staff");
                    w.write_int(seq.staff);
                    w.key("content");
                    w.begin_array();
                    for (const auto &ev : seq.content) {
                        w.begin_object();
                        w.key("id");
                        w.write_string(ev.id.view());
                        w.key("duration");
                        w.begin_object();
                        w.key("base");
                        w.write_string(ev.duration.base.view());
                        w.key("dots");
                        w.write_int(ev.duration.dots);
                        w.key("ratio");
                        w.write_f64(ev.duration.ratio);
                        w.end_object();
                        w.key("notes");
                        w.begin_array();
                        for (const auto &note : ev.notes) {
                            w.begin_object();
                            w.key("id");
                            w.write_string(note.id.view());
                            w.key("pitch");
                            w.begin_object();
                            w.key("step");
                            w.write_string(note.pitch.step.view());
                            w.key("octave");
                            w.write_int(note.pitch.octave);
                            if (note.pitch.alter) {
                                w.key("alter");
                                w.write_int(*note.pitch.alter);
                            }
                            w.end_object();
                            if (note.staff) {
                                w.key("staff");
                                w.write_int(*note.staff);
                            }
                            if (note.tied.has_value()) {
                                w.key("tied");
                                w.write_bool(*note.tied);
                            }
                            if (note.markings) {
                                w.key("markings");
                                w.begin_object();
                                w.key("staccato");
                                w.write_bool(note.markings->staccato);
                                w.key("accent");
                                w.write_bool(note.markings->accent);
                                w.key("tenuto");
                                w.write_bool(note.markings->tenuto);
                                if (note.markings->dynamic) {
                                    w.key("dynamic");
                                    w.write_string(note.markings->dynamic->view());
                                }
                                w.end_object();
                            }
                            w.end_object();
                        }
                        w.end_array();
                        if (ev.staff) {
                            w.key("staff");
                            w.write_int(*ev.staff);
                        }
                        if (ev.voice) {
                            w.key("voice");
                            w.write_string(ev.voice->view());
                        }
                        w.end_object();
                    }
                    w.end_array();
                    w.end_object();
                }
                w.end_array();
                w.end_object();
            }
            w.end_array();
            w.end_object();
        }
        w.end_array();
        w.end_object();
    };

    const loia::Json dom = build_dom(sc);
    for (int indent : {-1, 0, 2}) {
        const loia::JsonWriteOptions opts{.indent = indent};
        const loia::String reflect_out = loia::to_json(sc, opts);
        const loia::String dom_out = loia::dump_json(dom, opts);

        loia::JsonWriter w(opts);
        write_imperative(w, sc);
        const loia::String imp_out = w.take();

        CHECK(reflect_out == dom_out, "indent={}", indent);
        CHECK(imp_out == reflect_out, "indent={}", indent);

        const auto round_sc = loia::from_json<MnxScore>(imp_out.view());
        REQUIRE(round_sc.has_value(), "indent={}", indent);
        CHECK(*round_sc == sc);

        const auto round_dom = loia::parse_json(imp_out.view());
        REQUIRE(round_dom.has_value(), "indent={}", indent);
        CHECK(*round_dom == dom);
    }
}

} // namespace
