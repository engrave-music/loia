#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <loia/macros/test.h>

import loia;
import loia.test;

namespace {

// Exact-size heap allocation with NO trailing NUL byte so ASan traps any 1-byte or SWAR/SIMD over-read past end.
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

[[nodiscard]] inline std::string_view to_std_sv(loia::StrView sv) noexcept { return std::string_view(sv.data(), sv.size()); }

[[nodiscard]] bool is_zero_copy_in(loia::StrView out, loia::StrView input) noexcept {
    if (!out.data() || !input.data()) return false;
    const loia::uptr lo = reinterpret_cast<loia::uptr>(input.data());
    const loia::uptr hi = lo + input.size();
    const loia::uptr p_lo = reinterpret_cast<loia::uptr>(out.data());
    const loia::uptr p_hi = p_lo + out.size();
    return p_lo >= lo && p_hi <= hi;
}

[[nodiscard]] std::string make_ascii_pattern(loia::usize len, char base_ch = 'a') {
    std::string out(len, base_ch);
    for (loia::usize i = 0; i < len; ++i) {
        out[i] = static_cast<char>('a' + (i % 26));
    }
    return out;
}

// Parity helper: runs read_string and read_string_view on identical HeapSlice inputs and asserts 100% matching state.
void assert_read_string_parity(std::string_view raw, loia::JsonReadOptions opts = {}, bool expect_zero_copy_if_ok = false,
                               bool expect_scratch_alias_if_ok = false) {
    const HeapSlice hs_ref(raw);
    const HeapSlice hs_view(raw);

    loia::JsonReader r_ref(hs_ref.view(), opts);
    loia::JsonReader r_view(hs_view.view(), opts);

    loia::String s_ref("REF_INIT");
    loia::StrView sv_out{};
    loia::String scratch("SENTINEL");

    const bool ok_ref = r_ref.read_string(s_ref);
    const bool ok_view = r_view.read_string_view(sv_out, scratch);

    CHECK(ok_view == ok_ref, "input={}", raw);
    CHECK(r_view.offset() == r_ref.offset(), "input={}", raw);
    CHECK(r_view.has_error() == r_ref.has_error(), "input={}", raw);
    CHECK(r_view.error() == r_ref.error(), "input={}", raw);
    if (ok_ref) {
        CHECK(to_std_sv(sv_out) == to_std_sv(s_ref.view()), "input={}", raw);
        if (expect_zero_copy_if_ok) {
            CHECK(is_zero_copy_in(sv_out, hs_view.view()), "input={}", raw);
            CHECK(to_std_sv(scratch.view()) == "SENTINEL", "scratch modified on unescaped string: {}", raw);
        }
        if (expect_scratch_alias_if_ok) {
            CHECK(sv_out.data() == scratch.data(), "escaped string did not point into scratch: {}", raw);
        }
    }
}

// Parity helper: runs an entire object key/value loop comparing next_object_key_with_offset vs
// next_object_key_view and next_object_key_view_with_offset on exact-size non-NUL HeapSlices.
void assert_object_loop_parity(std::string_view raw, loia::JsonReadOptions opts = {}) {
    const HeapSlice hs_ref(raw);
    const HeapSlice hs_view(raw);
    const HeapSlice hs_view_off(raw);

    loia::JsonReader r_ref(hs_ref.view(), opts);
    loia::JsonReader r_view(hs_view.view(), opts);
    loia::JsonReader r_view_off(hs_view_off.view(), opts);

    const bool b_ref = r_ref.begin_object();
    const bool b_view = r_view.begin_object();
    const bool b_view_off = r_view_off.begin_object();
    REQUIRE(b_view == b_ref, "raw={}", raw);
    REQUIRE(b_view_off == b_ref, "raw={}", raw);
    if (!b_ref) {
        CHECK(r_view.error() == r_ref.error());
        CHECK(r_view_off.error() == r_ref.error());
        CHECK(r_view.offset() == r_ref.offset());
        CHECK(r_view_off.offset() == r_ref.offset());
        return;
    }

    bool f_ref = true;
    bool f_view = true;
    bool f_view_off = true;
    loia::String k_ref;
    loia::StrView k_view{};
    loia::StrView k_view_off{};
    loia::usize ks_ref = 777;
    loia::usize ks_view_off = 777;
    loia::String scratch1("SENTINEL");
    loia::String scratch2("SENTINEL");

    for (int iter = 0; iter < 1024; ++iter) {
        const bool ok_ref = r_ref.next_object_key_with_offset(f_ref, k_ref, ks_ref);
        const bool ok_view = r_view.next_object_key_view(f_view, k_view, scratch1);
        const bool ok_view_off = r_view_off.next_object_key_view_with_offset(f_view_off, k_view_off, ks_view_off, scratch2);

        CHECK(ok_view == ok_ref, "iter={} raw={}", iter, raw);
        CHECK(ok_view_off == ok_ref, "iter={} raw={}", iter, raw);
        CHECK(f_view == f_ref, "iter={} raw={}", iter, raw);
        CHECK(f_view_off == f_ref, "iter={} raw={}", iter, raw);
        CHECK(ks_view_off == ks_ref, "iter={} raw={}", iter, raw);
        CHECK(r_view.offset() == r_ref.offset(), "iter={} raw={}", iter, raw);
        CHECK(r_view_off.offset() == r_ref.offset(), "iter={} raw={}", iter, raw);
        CHECK(r_view.error() == r_ref.error(), "iter={} raw={}", iter, raw);
        CHECK(r_view_off.error() == r_ref.error(), "iter={} raw={}", iter, raw);

        if (!ok_ref) break;

        CHECK(to_std_sv(k_view) == to_std_sv(k_ref.view()), "iter={} raw={}", iter, raw);
        CHECK(to_std_sv(k_view_off) == to_std_sv(k_ref.view()), "iter={} raw={}", iter, raw);

        const bool skip_ref = r_ref.skip_value();
        const bool skip_view = r_view.skip_value();
        const bool skip_view_off = r_view_off.skip_value();
        CHECK(skip_view == skip_ref, "skip iter={} raw={}", iter, raw);
        CHECK(skip_view_off == skip_ref, "skip iter={} raw={}", iter, raw);
        if (!skip_ref) {
            CHECK(r_view.error() == r_ref.error());
            CHECK(r_view_off.error() == r_ref.error());
            CHECK(r_view.offset() == r_ref.offset());
            CHECK(r_view_off.offset() == r_ref.offset());
            break;
        }
    }

    if (!r_ref.has_error()) {
        CHECK(r_view.expect_eof() == r_ref.expect_eof(), "eof raw={}", raw);
        CHECK(r_view_off.expect_eof() == r_ref.expect_eof(), "eof raw={}", raw);
        CHECK(r_view.error() == r_ref.error());
        CHECK(r_view_off.error() == r_ref.error());
    }
}

TEST("JsonV061ReaderViewTest/ReadStringViewZeroCopySweepAsciiAndUtf8") {
    // Length sweep 0..96 across exact-size non-NUL buffers, padded fast-path buffers, and leading whitespace variants.
    const std::vector<std::string> prefixes = {"", " ", "\n", "\t", "   \n\t  "};
    const std::vector<std::string> suffixes = {"", "   ", "                    "};
    const std::string heap_sentinel(80, 'S');

    for (loia::usize len = 0; len <= 96; ++len) {
        const std::string content = make_ascii_pattern(len);
        for (const std::string &pfx : prefixes) {
            for (const std::string &sfx : suffixes) {
                const std::string json = pfx + "\"" + content + "\"" + sfx;
                const HeapSlice hs(json);

                // SSO sentinel scratch.
                {
                    loia::JsonReader r(hs.view());
                    loia::StrView out{};
                    loia::String scratch("SENTINEL");
                    REQUIRE(r.read_string_view(out, scratch), "len={}", len);
                    CHECK(to_std_sv(out) == content, "len={}", len);
                    CHECK(is_zero_copy_in(out, hs.view()), "len={}", len);
                    CHECK(out.data() == hs.view().data() + pfx.size() + 1, "len={}", len);
                    CHECK(to_std_sv(scratch.view()) == "SENTINEL", "len={}", len);
                    CHECK(r.expect_eof(), "len={}", len);
                }

                // Heap-allocated sentinel scratch (verifies fast path does not require is_short(scratch)).
                {
                    loia::JsonReader r(hs.view());
                    loia::StrView out{};
                    loia::String scratch(loia::StrView(heap_sentinel.data(), heap_sentinel.size()));
                    const char *const scratch_ptr = scratch.data();
                    REQUIRE(r.read_string_view(out, scratch), "len={}", len);
                    CHECK(to_std_sv(out) == content, "len={}", len);
                    CHECK(is_zero_copy_in(out, hs.view()), "len={}", len);
                    CHECK(to_std_sv(scratch.view()) == heap_sentinel, "len={}", len);
                    CHECK(scratch.data() == scratch_ptr, "len={}", len);
                }
            }
        }
    }

    // Valid multibyte UTF-8 (2B, 3B, 4B) across prefix offsets 0..33 and lengths up to 96B.
    const std::vector<std::string> utf8_tokens = {
        "\xC3\xA9",         // U+00E9 'é' (2B)
        "\xE2\x82\xAC",     // U+20AC '€' (3B)
        "\xE4\xB8\xAD",     // U+4E2D '中' (3B)
        "\xF0\x9D\x84\x9E", // U+1D11E '𝄞' (4B)
    };
    for (const std::string &tok : utf8_tokens) {
        for (loia::usize pfx_len : {loia::usize{0}, loia::usize{1}, loia::usize{7}, loia::usize{8}, loia::usize{15}, loia::usize{16},
                                    loia::usize{17}, loia::usize{31}, loia::usize{32}, loia::usize{33}, loia::usize{64}}) {
            for (loia::usize tail_len : {loia::usize{0}, loia::usize{1}, loia::usize{15}, loia::usize{20}}) {
                const std::string content = make_ascii_pattern(pfx_len) + tok + make_ascii_pattern(tail_len, 'z');
                for (bool validate : {true, false}) {
                    for (bool pad : {false, true}) {
                        const std::string json = "\"" + content + "\"" + (pad ? std::string(24, ' ') : std::string{});
                        const HeapSlice hs(json);
                        loia::JsonReader r(hs.view(), {.validate_utf8 = validate});
                        loia::StrView out{};
                        loia::String scratch("SENTINEL");
                        REQUIRE(r.read_string_view(out, scratch), "pfx={} tail={} validate={}", pfx_len, tail_len, validate);
                        CHECK(to_std_sv(out) == content);
                        CHECK(is_zero_copy_in(out, hs.view()));
                        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
                        CHECK(r.expect_eof());
                    }
                }
            }
        }
    }
}

TEST("JsonV061ReaderViewTest/NextObjectKeyViewZeroCopySweepAllLengthsAndLayouts") {
    const std::string heap_sentinel(80, 'H');
    for (loia::usize len = 0; len <= 96; ++len) {
        const std::string k1 = make_ascii_pattern(len);
        const std::string k2 = make_ascii_pattern(len > 0 ? len - 1 : 0);

        struct Layout {
            const char *name;
            std::string json;
            loia::usize off1;
            loia::usize off2;
        };

        std::vector<Layout> layouts;
        // 1. Compact exact-size non-NUL.
        {
            std::string j = "{\"" + k1 + "\":1,\"" + k2 + "\":2}";
            const loia::usize o1 = 2;
            const loia::usize o2 = 2 + k1.size() + 5;
            layouts.push_back({"compact", j, o1, o2});
        }
        // 2. Compact with trailing padding (forces interior >= 18 / >= 19 fast path even for k2).
        {
            std::string j = "{\"" + k1 + "\":1,\"" + k2 + "\":2}                    ";
            const loia::usize o1 = 2;
            const loia::usize o2 = 2 + k1.size() + 5;
            layouts.push_back({"compact_padded", j, o1, o2});
        }
        // 3. Single-space JSON.
        {
            std::string j = "{ \"" + k1 + "\": 1, \"" + k2 + "\": 2 }                    ";
            const loia::usize o1 = 3;
            const loia::usize o2 = 3 + k1.size() + 7;
            layouts.push_back({"single_space", j, o1, o2});
        }
        // 4. Single-newline JSON (indent=0 style).
        {
            std::string j = "{\n\"" + k1 + "\":1,\n\"" + k2 + "\":2\n}                    ";
            const loia::usize o1 = 3;
            const loia::usize o2 = 3 + k1.size() + 6;
            layouts.push_back({"single_newline", j, o1, o2});
        }
        // 5. Pretty multi-whitespace + space before colon.
        {
            std::string j = "{\n  \"" + k1 + "\" : 1 ,\n  \"" + k2 + "\" : 2\n}";
            const loia::usize o1 = 5;
            const loia::usize o2 = 5 + k1.size() + 11;
            layouts.push_back({"pretty", j, o1, o2});
        }

        for (const Layout &lay : layouts) {
            const HeapSlice hs(lay.json);

            // next_object_key_view
            {
                loia::JsonReader r(hs.view());
                REQUIRE(r.begin_object(), "{} len={}", lay.name, len);
                bool first = true;
                loia::StrView key{};
                loia::String scratch("SENTINEL");

                REQUIRE(r.next_object_key_view(first, key, scratch), "{} len={}", lay.name, len);
                CHECK(!first);
                CHECK(to_std_sv(key) == k1);
                CHECK(is_zero_copy_in(key, hs.view()));
                CHECK(key.data() == hs.view().data() + lay.off1);
                CHECK(to_std_sv(scratch.view()) == "SENTINEL");
                int v1 = 0;
                REQUIRE((r.read_int(v1) && v1 == 1));

                REQUIRE(r.next_object_key_view(first, key, scratch), "{} len={}", lay.name, len);
                CHECK(!first);
                CHECK(to_std_sv(key) == k2);
                CHECK(is_zero_copy_in(key, hs.view()));
                CHECK(key.data() == hs.view().data() + lay.off2);
                CHECK(to_std_sv(scratch.view()) == "SENTINEL");
                int v2 = 0;
                REQUIRE((r.read_int(v2) && v2 == 2));

                CHECK(!r.next_object_key_view(first, key, scratch));
                CHECK(!r.has_error());
                CHECK(to_std_sv(scratch.view()) == "SENTINEL");
                CHECK(r.expect_eof());
            }

            // next_object_key_view_with_offset (with heap-allocated sentinel scratch)
            {
                loia::JsonReader r(hs.view());
                REQUIRE(r.begin_object(), "{} len={}", lay.name, len);
                bool first = true;
                loia::StrView key{};
                loia::usize key_start = 999;
                loia::String scratch(loia::StrView(heap_sentinel.data(), heap_sentinel.size()));
                const char *const scratch_ptr = scratch.data();

                REQUIRE(r.next_object_key_view_with_offset(first, key, key_start, scratch), "{} len={}", lay.name, len);
                CHECK(to_std_sv(key) == k1);
                CHECK(key_start == lay.off1);
                CHECK(is_zero_copy_in(key, hs.view()));
                CHECK(key.data() == hs.view().data() + key_start);
                CHECK(to_std_sv(scratch.view()) == heap_sentinel);
                CHECK(scratch.data() == scratch_ptr);
                int v1 = 0;
                REQUIRE((r.read_int(v1) && v1 == 1));

                REQUIRE(r.next_object_key_view_with_offset(first, key, key_start, scratch), "{} len={}", lay.name, len);
                CHECK(to_std_sv(key) == k2);
                CHECK(key_start == lay.off2);
                CHECK(is_zero_copy_in(key, hs.view()));
                CHECK(key.data() == hs.view().data() + key_start);
                CHECK(to_std_sv(scratch.view()) == heap_sentinel);
                CHECK(scratch.data() == scratch_ptr);
                int v2 = 0;
                REQUIRE((r.read_int(v2) && v2 == 2));

                CHECK(!r.next_object_key_view_with_offset(first, key, key_start, scratch));
                CHECK(!r.has_error());
                CHECK(key_start == loia::usize{0});
                CHECK(to_std_sv(scratch.view()) == heap_sentinel);
                CHECK(scratch.data() == scratch_ptr);
                CHECK(r.expect_eof());
            }
        }
    }

    // Valid multibyte UTF-8 object keys remain zero-copy with scratch untouched.
    {
        const std::string json = "{\"caf\xC3\xA9\":1,\"\xE2\x82\xAC\xE4\xB8\xAD\xF0\x9D\x84\x9E\":2}";
        const HeapSlice hs(json);
        loia::JsonReader r(hs.view());
        REQUIRE(r.begin_object());
        bool first = true;
        loia::StrView k{};
        loia::usize key_start = 0;
        loia::String scratch("SENTINEL");

        REQUIRE(r.next_object_key_view_with_offset(first, k, key_start, scratch));
        CHECK(to_std_sv(k) == "caf\xC3\xA9");
        CHECK(key_start == loia::usize{2});
        CHECK(is_zero_copy_in(k, hs.view()));
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
        REQUIRE(r.skip_value());

        REQUIRE(r.next_object_key_view_with_offset(first, k, key_start, scratch));
        CHECK(to_std_sv(k) == "\xE2\x82\xAC\xE4\xB8\xAD\xF0\x9D\x84\x9E");
        CHECK(key_start == loia::usize{12});
        CHECK(is_zero_copy_in(k, hs.view()));
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
        REQUIRE(r.skip_value());

        CHECK(!r.next_object_key_view_with_offset(first, k, key_start, scratch));
        CHECK(!r.has_error());
        CHECK(key_start == loia::usize{0});
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
        CHECK(r.expect_eof());
    }

    // Empty objects across whitespace layouts.
    for (std::string_view empty_obj : {"{}", "{ }", "{\n}", "{  \n\t }"}) {
        const HeapSlice hs(empty_obj);
        loia::JsonReader r(hs.view());
        REQUIRE(r.begin_object());
        bool first = true;
        loia::StrView k("PRIOR");
        loia::usize key_start = 123;
        loia::String scratch("SENTINEL");
        CHECK(!r.next_object_key_view_with_offset(first, k, key_start, scratch));
        CHECK(!r.has_error());
        CHECK(!first);
        CHECK(key_start == loia::usize{0});
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
        CHECK(r.expect_eof());
    }
}

TEST("JsonV061ReaderViewTest/EscapedStringsAndMixedObjects") {
    // All standard escapes + \uXXXX + surrogate pairs + embedded NUL.
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"\"\\\"\"", "\""},
        {"\"\\\\\"", "\\"},
        {"\"\\/\"", "/"},
        {"\"\\b\\f\\n\\r\\t\"", "\b\f\n\r\t"},
        {"\"\\u0000\"", std::string(1, '\0')},
        {"\"\\u0041\\u007a\"", "Az"},
        {"\"\\u00e9\\u20AC\"", "\xC3\xA9\xE2\x82\xAC"},
        {"\"\\uD834\\uDD1E\"", "\xF0\x9D\x84\x9E"},
        {"\"\\uD83D\\uDE00\"", "\xF0\x9F\x98\x80"},
        {"\"prefix_0123456789_\\n_suffix\"", "prefix_0123456789_\n_suffix"},
        // > 512B escaped string exercising staging-buffer flush in unescape_string_tail.
        {"\"" + std::string(600, 'a') + "\\n" + std::string(600, 'b') + "\\uD834\\uDD1E\"",
         std::string(600, 'a') + "\n" + std::string(600, 'b') + "\xF0\x9D\x84\x9E"},
    };
    for (const auto &[raw, expected] : cases) {
        assert_read_string_parity(raw, {}, false, true);
        const HeapSlice hs(raw);
        loia::JsonReader r(hs.view());
        loia::StrView out{};
        loia::String scratch("SENTINEL");
        REQUIRE(r.read_string_view(out, scratch), "{}", raw);
        CHECK(to_std_sv(out) == expected);
        CHECK(out.data() == scratch.data());
        CHECK(r.expect_eof());
    }

    // Escapes at every prefix length 0..66 (crossing 8B/16B/32B/64B SWAR/SIMD boundaries).
    for (loia::usize pfx = 0; pfx <= 66; ++pfx) {
        const std::string head = make_ascii_pattern(pfx);
        const std::string raw = "\"" + head + "\\t" + "end\"";
        assert_read_string_parity(raw, {}, false, true);
    }

    // Mixed unescaped + escaped keys in the SAME object reusing ONE shared scratch String.
    {
        const std::string long_esc_body = std::string(600, 'x') + "\\n" + std::string(40, 'y');
        const std::string long_esc_expected = std::string(600, 'x') + "\n" + std::string(40, 'y');
        const std::string json = "{\"plain1\":\"v1\","
                                 "\"esc\\n1\":\"a\\tb\","
                                 "\"plain2_long_unescaped_key_0123456789\":\"plain_long_value_0123456789\","
                                 "\"" +
                                 long_esc_body +
                                 "\":42,"
                                 "\"after_heap_scratch\":\"v_after\","
                                 "\"\\uD834\\uDD1E\":\"\\u0041\","
                                 "\"tail_plain\":\"z\"}";

        assert_object_loop_parity(json);

        const HeapSlice hs(json);
        loia::JsonReader r(hs.view());
        REQUIRE(r.begin_object());
        bool first = true;
        loia::StrView k{};
        loia::StrView v{};
        loia::usize ks = 0;
        loia::String scratch("SENTINEL");

        // 1. plain1 -> zero-copy, scratch untouched.
        REQUIRE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(to_std_sv(k) == "plain1");
        CHECK(is_zero_copy_in(k, hs.view()));
        CHECK(k.data() == hs.view().data() + ks);
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
        REQUIRE(r.read_string_view(v, scratch));
        CHECK(to_std_sv(v) == "v1");
        CHECK(is_zero_copy_in(v, hs.view()));
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");

        // 2. esc\n1 -> points into scratch; value a\tb -> points into scratch.
        REQUIRE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(to_std_sv(k) == "esc\n1");
        CHECK(k.data() == scratch.data());
        CHECK(hs.view()[ks] == 'e');
        REQUIRE(r.read_string_view(v, scratch));
        CHECK(to_std_sv(v) == "a\tb");
        CHECK(v.data() == scratch.data());

        // 3. Long unescaped key & value -> zero-copy, scratch still holds "a\tb".
        REQUIRE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(to_std_sv(k) == "plain2_long_unescaped_key_0123456789");
        CHECK(is_zero_copy_in(k, hs.view()));
        CHECK(k.data() == hs.view().data() + ks);
        CHECK(to_std_sv(scratch.view()) == "a\tb");
        REQUIRE(r.read_string_view(v, scratch));
        CHECK(to_std_sv(v) == "plain_long_value_0123456789");
        CHECK(is_zero_copy_in(v, hs.view()));
        CHECK(to_std_sv(scratch.view()) == "a\tb");

        // 4. Long (>512B) escaped key -> forces heap allocation in scratch.
        REQUIRE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(to_std_sv(k) == long_esc_expected);
        CHECK(k.data() == scratch.data());
        int iv = 0;
        REQUIRE((r.read_int(iv) && iv == 42));
        const char *const heap_ptr = scratch.data();

        // 5. Unescaped key & value AFTER scratch became heap-allocated -> zero-copy, scratch untouched!
        REQUIRE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(to_std_sv(k) == "after_heap_scratch");
        CHECK(is_zero_copy_in(k, hs.view()));
        CHECK(scratch.data() == heap_ptr);
        CHECK(to_std_sv(scratch.view()) == long_esc_expected);
        REQUIRE(r.read_string_view(v, scratch));
        CHECK(to_std_sv(v) == "v_after");
        CHECK(is_zero_copy_in(v, hs.view()));
        CHECK(scratch.data() == heap_ptr);

        // 6. Surrogate-pair escaped key & \u0041 value -> point into scratch.
        REQUIRE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(to_std_sv(k) == "\xF0\x9D\x84\x9E");
        CHECK(k.data() == scratch.data());
        CHECK(hs.view()[ks] == '\\');
        REQUIRE(r.read_string_view(v, scratch));
        CHECK(to_std_sv(v) == "A");
        CHECK(v.data() == scratch.data());

        // 7. Final unescaped key & value near EOF -> zero-copy, scratch still holds "A".
        REQUIRE(r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(to_std_sv(k) == "tail_plain");
        CHECK(is_zero_copy_in(k, hs.view()));
        CHECK(to_std_sv(scratch.view()) == "A");
        REQUIRE(r.read_string_view(v, scratch));
        CHECK(to_std_sv(v) == "z");
        CHECK(is_zero_copy_in(v, hs.view()));
        CHECK(to_std_sv(scratch.view()) == "A");

        CHECK(!r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(!r.has_error());
        CHECK(ks == loia::usize{0});
        CHECK(r.expect_eof());
    }
}

TEST("JsonV061ReaderViewTest/ParityOnInvalidUtf8ControlCharsEscapesAndObjectErrors") {
    // Invalid UTF-8 sequences with validate_utf8 = true (reject) and false (accept zero-copy).
    const std::vector<std::string> bad_utf8_payloads = {
        "\x80",
        "\xC0\xAF",             // overlong '/'
        "\xE0\x80\xAF",         // overlong 3B
        "\xED\xA0\x80",         // UTF-16 high surrogate in raw UTF-8
        "\xF4\x90\x80\x80",     // > U+10FFFF
        "\xC3",                 // truncated 2B
        "\xE2\x82",             // truncated 3B
        "\xF0\x9D\x84",         // truncated 4B
        "0123456789abcdef\xFF", // invalid byte past 16B window
    };
    for (const std::string &bad : bad_utf8_payloads) {
        const std::string str_json = "\"" + bad + "\"";
        const std::string obj_json = "{\"" + bad + "\":1}";

        // validate_utf8 = true: must fail identically; scratch stays untouched on unescaped string!
        assert_read_string_parity(str_json, {.validate_utf8 = true});
        assert_object_loop_parity(obj_json, {.validate_utf8 = true});
        {
            const HeapSlice hs(str_json);
            loia::JsonReader r(hs.view(), {.validate_utf8 = true});
            loia::StrView out{};
            loia::String scratch("SENTINEL");
            CHECK(!r.read_string_view(out, scratch));
            CHECK(r.error().code == loia::JsonErrorCode::InvalidUtf8);
            CHECK(to_std_sv(scratch.view()) == "SENTINEL");
        }

        // validate_utf8 = false: must succeed zero-copy identically; scratch stays untouched!
        assert_read_string_parity(str_json, {.validate_utf8 = false}, true, false);
        assert_object_loop_parity(obj_json, {.validate_utf8 = false});

        // Invalid UTF-8 AFTER an escape sequence.
        const std::string esc_bad = "\"a\\n" + bad + "\"";
        assert_read_string_parity(esc_bad, {.validate_utf8 = true});
        assert_read_string_parity(esc_bad, {.validate_utf8 = false}, false, true);
    }

    // Control characters < 0x20 at every offset 0..40 (both fast-path window and beyond, padded and exact).
    for (int ch = 0; ch < 0x20; ++ch) {
        for (loia::usize pos : {loia::usize{0}, loia::usize{1}, loia::usize{7}, loia::usize{8}, loia::usize{15}, loia::usize{16},
                                loia::usize{31}, loia::usize{32}, loia::usize{40}}) {
            std::string raw = "\"" + make_ascii_pattern(pos) + std::string(1, static_cast<char>(ch)) + "tail\"";
            assert_read_string_parity(raw);
            assert_read_string_parity(raw + "                    ");
            assert_object_loop_parity("{" + raw + ":1}                    ");
        }
    }

    // Invalid escapes and surrogates.
    const std::vector<std::string> bad_escapes = {
        "\"\\a\"",
        "\"\\x20\"",
        "\"\\1\"",
        "\"\\",
        "\"\\u\"",
        "\"\\u123\"",
        "\"\\u123G\"",
        "\"\\uD800\"",
        "\"\\uD800\\n\"",
        "\"\\uD800\\u0041\"",
        "\"\\uD800\\uD800\"",
        "\"\\uD800\\uDC\"",
        "\"\\uDC00\"",
        "\"0123456789abcdef\\q\"",
    };
    for (const std::string &bad : bad_escapes) {
        assert_read_string_parity(bad);
        assert_read_string_parity(bad + "                    ");
        assert_object_loop_parity("{" + bad + ":1}                    ");
    }

    // Non-string tokens and empty/whitespace-only inputs for read_string_view.
    const std::vector<std::string> bad_strings = {
        "", " ", "   \n\t", "123", "null", "true", "{}", "[]", "\x01\"a\"", "\"unterminated", "\"unterminated_0123456789abcdef",
    };
    for (const std::string &bad : bad_strings) {
        assert_read_string_parity(bad);
    }

    // Object syntax errors (missing colon, trailing comma, missing comma, bad key, leading control char, padded & exact).
    const std::vector<std::string> bad_objects = {
        "{",
        "{ ",
        "{   ",
        "{\"a\"",
        "{\"a\" ",
        "{\"a\" 1}",
        "{\"a\"1}",
        "{\"a\"}",
        "{\"a\":1,}",
        "{\"a\":1, }",
        "{\"a\":1,}                    ",
        "{\"a\":1, }                    ",
        "{\"a\":1,",
        "{\"a\":1, ",
        "{\"a\":1 \"b\":2}",
        "{\"a\":1\"b\":2}",
        "{\"a\":1 \"b\":2}                    ",
        "{\"a\":1\"b\":2}                    ",
        "{1:2}",
        "{1:2}                    ",
        "{,}",
        "{,}                    ",
        "{\"a\":1,1:2}                    ",
        "{\x01\"a\":1}                    ",
        "{\"a\":1,\x01\"b\":2}                    ",
        "{\"0123456789abcdef\" 1}",
        "{\"0123456789abcdef\"",
        "{\"esc\\n\" 1}",
        "{\"esc\\n\"",
    };
    for (const std::string &bad : bad_objects) {
        assert_object_loop_parity(bad);
    }
}

TEST("JsonV061ReaderViewTest/TruncationParityAtEveryByteOffset") {
    const std::vector<std::string> docs = {
        "{\"a\":1,\"bc\":\"de\",\"long_key_0123456789\":\"long_val_0123456789\",\"esc\\n\\u0041\":\"\\uD834\\uDD1E\",\"caf\xC3\xA9\":true}",
        "{ \"k1\": \"v1\", \"k2\": \"v\\n2\", \"k3\" : 3 }",
        "{\n  \"alpha\" : \"one\",\n  \"beta_0123456789_long\" : \"two\",\n  \"gamma\\t\" : [1, 2]\n}",
    };

    for (const std::string &doc : docs) {
        for (loia::usize cut = 0; cut <= doc.size(); ++cut) {
            assert_object_loop_parity(doc.substr(0, cut));
        }
    }

    const std::vector<std::string> str_docs = {
        "\"short\"",
        " \"spaced_short\"",
        "\"exact_15_chars_\"",
        "\"exact_16_chars__\"",
        "\"0123456789abcdef\\n\\uD834\\uDD1E\xF0\x9D\x84\x9E_tail\"",
    };
    for (const std::string &doc : str_docs) {
        for (loia::usize cut = 0; cut <= doc.size(); ++cut) {
            assert_read_string_parity(doc.substr(0, cut));
        }
    }
}

TEST("JsonV061ReaderViewTest/ExactInteriorWindowBoundariesAndPreExistingError") {
    // Exercise exact remaining-byte thresholds (15..22 bytes) around 17B / 18B / 19B fast-path guards under ASan.
    for (loia::usize klen = 0; klen <= 18; ++klen) {
        const std::string k = make_ascii_pattern(klen);
        for (loia::usize pad = 0; pad <= 8; ++pad) {
            const std::string sp(pad, ' ');
            assert_read_string_parity("\"" + k + "\"" + sp, {}, true, false);
            assert_read_string_parity(" \"" + k + "\"" + sp, {}, true, false);
            assert_object_loop_parity("{\"" + k + "\":1}" + sp);
            assert_object_loop_parity("{ \"" + k + "\":1}" + sp);
            assert_object_loop_parity("{\"x\":0,\"" + k + "\":1}" + sp);
            assert_object_loop_parity("{\"x\":0, \"" + k + "\":1}" + sp);
        }
    }

    // Default-constructed empty StrView{} (nullptr data, 0 size) must never dereference nullptr.
    {
        loia::JsonReader r(loia::StrView{});
        loia::StrView out{};
        loia::String scratch("SENTINEL");
        CHECK(!r.read_string_view(out, scratch));
        CHECK(r.error().code == loia::JsonErrorCode::UnexpectedEof);
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
    }
    {
        loia::JsonReader r(loia::StrView{});
        bool first = true;
        loia::StrView k{};
        loia::usize ks = 42;
        loia::String scratch("SENTINEL");
        CHECK(!r.next_object_key_view_with_offset(first, k, ks, scratch));
        CHECK(r.error().code == loia::JsonErrorCode::UnexpectedEof);
        CHECK(ks == loia::usize{0});
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
    }

    // Pre-existing error: all three methods immediately return false, preserve error, zero key_start, leave scratch untouched.
    {
        const HeapSlice hs("{\"a\":\"b\"}                    ");
        loia::JsonReader r(hs.view());
        r.fail(loia::JsonErrorCode::ConstraintViolated, 3, "prior");

        loia::StrView out{};
        loia::String scratch("SENTINEL");
        CHECK(!r.read_string_view(out, scratch));
        CHECK(r.error().code == loia::JsonErrorCode::ConstraintViolated);
        CHECK(r.error().offset == loia::usize{3});
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");

        bool first = true;
        CHECK(!r.next_object_key_view(first, out, scratch));
        CHECK(first);
        CHECK(r.error().code == loia::JsonErrorCode::ConstraintViolated);
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");

        loia::usize ks = 99;
        CHECK(!r.next_object_key_view_with_offset(first, out, ks, scratch));
        CHECK(first);
        CHECK(ks == loia::usize{0});
        CHECK(r.error().code == loia::JsonErrorCode::ConstraintViolated);
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
    }

    // Depth tracking: nested objects close properly through fast path and restore depth_ so sibling nesting obeys max_depth.
    {
        const std::string json = "{\"a\":{\"b\":1},\"c\":{\"d\":2}}                    ";
        const HeapSlice hs(json);
        loia::JsonReader r(hs.view(), {.max_depth = 2});
        REQUIRE(r.begin_object());
        bool f1 = true;
        loia::StrView k1{};
        loia::String scratch("SENTINEL");
        int count = 0;
        while (r.next_object_key_view(f1, k1, scratch)) {
            REQUIRE(r.begin_object());
            bool f2 = true;
            loia::StrView k2{};
            REQUIRE(r.next_object_key_view(f2, k2, scratch));
            int v = 0;
            REQUIRE(r.read_int(v));
            CHECK(!r.next_object_key_view(f2, k2, scratch));
            CHECK(!r.has_error());
            ++count;
        }
        CHECK(!r.has_error());
        CHECK(count == 2);
        CHECK(to_std_sv(scratch.view()) == "SENTINEL");
        CHECK(r.expect_eof());
    }
}

} // namespace
