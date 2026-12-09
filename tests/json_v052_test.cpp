#include <cfenv>
#include <cfloat>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <loia/json.h>
#include <loia/json_reflect.h>
#include <loia/test.h>
#include <loia/thread.h>
#include <loia/vec.h>

namespace {

// Exact-size heap allocation with NO trailing NUL byte so ASan traps any 1-byte or SIMD/SWAR over-read past end.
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

[[nodiscard]] inline double from_bits(loia::u64 bits) noexcept { return __builtin_bit_cast(double, bits); }

[[nodiscard]] inline loia::u64 splitmix64(loia::u64 &state) noexcept {
    loia::u64 z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

struct StrOnly {
    loia::String v{};
    bool operator==(const StrOnly &) const = default;
};

struct BoolOnly {
    bool v = false;
    bool operator==(const BoolOnly &) const = default;
};

struct I32Only {
    loia::i32 v = 0;
    bool operator==(const I32Only &) const = default;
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

struct ScalarDoc {
    loia::String s{};
    loia::i32 i = 0;
    loia::i64 i64v = 0;
    loia::u64 u64v = 0;
    bool b = false;
    loia::f64 d = 0.0;
    loia::Optional<loia::String> opt_s{};
    loia::Optional<loia::i32> opt_i{};

    bool operator==(const ScalarDoc &) const = default;
};

struct PermissiveDoc {
    loia::String name{};
    loia::i32 count = 7;
    bool flag = false;
    loia::f64 ratio = 1.5;
    loia::u64 big = 9;

    bool operator==(const PermissiveDoc &) const = default;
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

struct VecStringDoc {
    loia::Vec<loia::String> arr{};
    bool operator==(const VecStringDoc &) const = default;
};

struct NestedChild {
    loia::i32 id = 0;
    loia::String tag{};
    loia::f64 score = 0.0;
    bool active = false;

    bool operator==(const NestedChild &) const = default;
};

struct NestedHolderDoc {
    NestedChild child{};
    loia::Optional<NestedChild> opt_child{};
    loia::String label{};

    bool operator==(const NestedHolderDoc &) const = default;
};

struct VecNestedDoc {
    loia::Vec<NestedChild> items{};
    bool operator==(const VecNestedDoc &) const = default;
};

} // namespace

namespace loia {

template <>
struct JsonMeta<PermissiveDoc> {
    static constexpr auto missing = loia::JsonMissingPolicy::Keep;
    static constexpr auto unknown = loia::JsonUnknownPolicy::Skip;
};

} // namespace loia

namespace {

template <class T>
void expect_from_json_truncated_all_offsets(std::string_view valid_json) {
    for (loia::usize cut = 0; cut < valid_json.size(); ++cut) {
        const HeapSlice slice(valid_json.substr(0, cut));
        const auto res = loia::from_json<T>(slice.view());
        CHECK(!res.has_value(), "cut={} of {}", cut, valid_json);
    }
}

void expect_parse_dom_truncated_all_offsets(std::string_view valid_json) {
    for (loia::usize cut = 0; cut < valid_json.size(); ++cut) {
        const HeapSlice slice(valid_json.substr(0, cut));
        const auto res = loia::parse_json(slice.view());
        CHECK(!res.has_value(), "cut={} of {}", cut, valid_json);
    }
}

// --- 1. Exact-size non-NUL heap-buffer boundary tests (ASan over-read traps) ---

TEST("JsonV052BoundaryTest/ExactHeapReflectedScalarsAtSlackThresholds") {
    // Single-field wrappers position the target token immediately before '}' + N trailing spaces,
    // forcing end - cur at value start to sweep across 1..40 (hitting 4,5,6,8,16,17,18,20,21,22,23,24,25,31,32,33).

    // Short & boundary strings (0..35 bytes).
    for (loia::usize slen = 0; slen <= 35; ++slen) {
        std::string payload(slen, 'a');
        for (loia::usize k = 0; k < slen; ++k) {
            payload[k] = static_cast<char>('a' + (k % 26));
        }
        const std::string doc_json = std::string("{\"v\":\"") + payload + "\"}";
        const HeapSlice exact(doc_json);
        const auto decoded = loia::from_json<StrOnly>(exact.view());
        REQUIRE(decoded.has_value(), "slen={}", slen);
        CHECK(decoded->v.view() == loia::StrView(payload.data(), payload.size()));

        // Also with trailing whitespace (0..10 bytes) and truncated prefixes near key/value edges.
        for (loia::usize ws : {loia::usize{1}, loia::usize{2}, loia::usize{8}, loia::usize{17}}) {
            const HeapSlice padded(doc_json + std::string(ws, ' '));
            const auto dec_ws = loia::from_json<StrOnly>(padded.view());
            REQUIRE(dec_ws.has_value(), "slen={} ws={}", slen, ws);
            CHECK(dec_ws->v.view() == loia::StrView(payload.data(), payload.size()));
        }
        if (slen == 0 || slen == 7 || slen == 8 || slen == 14 || slen == 15 || slen == 16 || slen == 17 || slen == 24 || slen == 31 ||
            slen == 32) {
            expect_from_json_truncated_all_offsets<StrOnly>(doc_json);
        }
    }

    // Escaped strings inside StrOnly at exact boundary lengths.
    for (loia::usize prefix_len : {loia::usize{0}, loia::usize{6}, loia::usize{7}, loia::usize{8}, loia::usize{14}, loia::usize{15},
                                   loia::usize{16}, loia::usize{23}, loia::usize{24}, loia::usize{31}, loia::usize{32}}) {
        const std::string doc_json = std::string("{\"v\":\"") + std::string(prefix_len, 'x') + "\\n\\\"\"}";
        const HeapSlice exact(doc_json);
        const auto decoded = loia::from_json<StrOnly>(exact.view());
        REQUIRE(decoded.has_value(), "prefix_len={}", prefix_len);
        CHECK(decoded->v.view() == loia::StrView((std::string(prefix_len, 'x') + "\n\"").data(), prefix_len + 2));
        expect_from_json_truncated_all_offsets<StrOnly>(doc_json);
    }

    // Bool slack boundaries: {"v":true} has end - cur == 5 at 't', {"v":false} has end - cur == 6 at 'f'.
    for (loia::usize ws = 0; ws <= 34; ++ws) {
        const std::string trail(ws, ' ');
        {
            const HeapSlice t_buf(std::string("{\"v\":true}") + trail);
            const auto res = loia::from_json<BoolOnly>(t_buf.view());
            REQUIRE(res.has_value(), "ws={}", ws);
            CHECK(res->v);
        }
        {
            const HeapSlice f_buf(std::string("{\"v\":false}") + trail);
            const auto res = loia::from_json<BoolOnly>(f_buf.view());
            REQUIRE(res.has_value(), "ws={}", ws);
            CHECK(!res->v);
        }
    }
    expect_from_json_truncated_all_offsets<BoolOnly>("{\"v\":true}");
    expect_from_json_truncated_all_offsets<BoolOnly>("{\"v\":false}");

    // Integer slack boundaries: i32, i64 (up to 20 bytes), u64 (up to 20 bytes) with end - cur = 2..36.
    const std::pair<std::string, loia::i32> i32_cases[] = {
        {"0", 0},
        {"-1", -1},
        {"2147483647", std::numeric_limits<loia::i32>::max()},
        {"-2147483648", std::numeric_limits<loia::i32>::min()},
    };
    for (const auto &[lit, val] : i32_cases) {
        for (loia::usize ws = 0; ws <= 26; ++ws) {
            const HeapSlice buf(std::string("{\"v\":") + lit + "}" + std::string(ws, ' '));
            const auto res = loia::from_json<I32Only>(buf.view());
            REQUIRE(res.has_value(), "{} ws={}", lit, ws);
            CHECK(res->v == val);
        }
        expect_from_json_truncated_all_offsets<I32Only>(std::string("{\"v\":") + lit + "}");
    }

    const std::pair<std::string, loia::i64> i64_cases[] = {
        {"0", 0},
        {"99999999", 99999999LL},
        {"100000000", 100000000LL},
        {"9223372036854775807", std::numeric_limits<loia::i64>::max()},
        {"-9223372036854775808", std::numeric_limits<loia::i64>::min()},
    };
    for (const auto &[lit, val] : i64_cases) {
        for (loia::usize ws = 0; ws <= 16; ++ws) {
            const HeapSlice buf(std::string("{\"v\":") + lit + "}" + std::string(ws, ' '));
            const auto res = loia::from_json<I64Only>(buf.view());
            REQUIRE(res.has_value(), "{} ws={}", lit, ws);
            CHECK(res->v == val);
        }
        expect_from_json_truncated_all_offsets<I64Only>(std::string("{\"v\":") + lit + "}");
    }

    const std::pair<std::string, loia::u64> u64_cases[] = {
        {"0", 0ULL},
        {"4294967295", 4294967295ULL},
        {"18446744073709551615", std::numeric_limits<loia::u64>::max()},
    };
    for (const auto &[lit, val] : u64_cases) {
        for (loia::usize ws = 0; ws <= 16; ++ws) {
            const HeapSlice buf(std::string("{\"v\":") + lit + "}" + std::string(ws, ' '));
            const auto res = loia::from_json<U64Only>(buf.view());
            REQUIRE(res.has_value(), "{} ws={}", lit, ws);
            CHECK(res->v == val);
        }
        expect_from_json_truncated_all_offsets<U64Only>(std::string("{\"v\":") + lit + "}");
    }

    // Overflowing >20-digit integer tokens right at exact heap boundaries must fail cleanly without over-read.
    for (std::string_view bad_i64 : {"9223372036854775808", "-9223372036854775809", "18446744073709551616", "1234567890123456789012345"}) {
        for (loia::usize ws : {loia::usize{0}, loia::usize{1}, loia::usize{4}, loia::usize{12}}) {
            const std::string s = std::string("{\"v\":") + std::string(bad_i64) + "}" + std::string(ws, ' ');
            const HeapSlice buf(s);
            CHECK(!loia::from_json<I64Only>(buf.view()).has_value(), "{}", s);
        }
    }
    for (std::string_view bad_u64 : {"-1", "-9223372036854775809", "18446744073709551616", "1234567890123456789012345"}) {
        for (loia::usize ws : {loia::usize{0}, loia::usize{1}, loia::usize{4}, loia::usize{12}}) {
            const std::string s = std::string("{\"v\":") + std::string(bad_u64) + "}" + std::string(ws, ' ');
            const HeapSlice buf(s);
            CHECK(!loia::from_json<U64Only>(buf.view()).has_value(), "{}", s);
        }
    }

    // Multi-part floats sweeping end - cur through 18..36 (including >24-byte floats starting right at slack=24).
    const std::string long_floats[] = {
        "0.1234567890123456789",              // 21 B
        "12345678.9012345678901",             // 22 B
        "12345678.90123456789012",            // 23 B
        "12345678.90123456789012e+1",         // 26 B (>24 B: integer + '.' + >8 frac + exp)
        "0.0000000012345678901234567e-10",    // 31 B
        "12345678901234567890.123456789e+05", // 34 B
        "1.7976931348623157e+308",            // 23 B
        "5e-324",                             // 6 B
    };
    for (const std::string &flit : long_floats) {
        double expected = 0.0;
        const auto fc = std::from_chars(flit.data(), flit.data() + flit.size(), expected);
        REQUIRE(fc.ec == std::errc{});
        for (loia::usize ws = 0; ws <= 12; ++ws) {
            const std::string doc_json = std::string("{\"v\":") + flit + "}" + std::string(ws, ' ');
            const HeapSlice buf(doc_json);
            const auto res = loia::from_json<F64Only>(buf.view());
            REQUIRE(res.has_value(), "{}", doc_json);
            CHECK(bits_of(res->v) == bits_of(expected), "{}", doc_json);
        }
        expect_from_json_truncated_all_offsets<F64Only>(std::string("{\"v\":") + flit + "}");
    }

    // Full multi-field ScalarDoc: present optionals, null optionals, absent optionals, and trailing whitespace.
    {
        const std::string full_json =
            R"({"s":"hello_world_16b","i":-42,"i64v":-9223372036854775808,"u64v":18446744073709551615,"b":true,"d":1.25e-10,"opt_s":"ok","opt_i":99})";
        for (loia::usize ws : {loia::usize{0}, loia::usize{1}, loia::usize{8}, loia::usize{16}, loia::usize{33}}) {
            const HeapSlice buf(full_json + std::string(ws, ' '));
            const auto res = loia::from_json<ScalarDoc>(buf.view());
            REQUIRE(res.has_value(), "ws={}", ws);
            CHECK(res->s.view() == "hello_world_16b");
            CHECK(res->i == -42);
            CHECK(res->i64v == std::numeric_limits<loia::i64>::min());
            CHECK(res->u64v == std::numeric_limits<loia::u64>::max());
            CHECK(res->b);
            CHECK(bits_of(res->d) == bits_of(1.25e-10));
            REQUIRE(res->opt_s.has_value());
            CHECK(res->opt_s->view() == "ok");
            REQUIRE(res->opt_i.has_value());
            CHECK(*res->opt_i == 99);
        }
        expect_from_json_truncated_all_offsets<ScalarDoc>(full_json);

        // Null optionals.
        const std::string null_opts = R"({"s":"ab","i":1,"i64v":2,"u64v":3,"b":false,"d":0.0,"opt_s":null,"opt_i":null})";
        const HeapSlice null_buf(null_opts);
        const auto null_res = loia::from_json<ScalarDoc>(null_buf.view());
        REQUIRE(null_res.has_value());
        CHECK(!null_res->opt_s.has_value());
        CHECK(!null_res->opt_i.has_value());
        expect_from_json_truncated_all_offsets<ScalarDoc>(null_opts);

        // Absent optionals.
        const std::string absent_opts = R"({"s":"","i":0,"i64v":0,"u64v":0,"b":true,"d":-0.0})";
        const HeapSlice absent_buf(absent_opts);
        const auto absent_res = loia::from_json<ScalarDoc>(absent_buf.view());
        REQUIRE(absent_res.has_value());
        CHECK(!absent_res->opt_s.has_value());
        CHECK(!absent_res->opt_i.has_value());
        CHECK(bits_of(absent_res->d) == bits_of(-0.0));
        expect_from_json_truncated_all_offsets<ScalarDoc>(absent_opts);

        // Missing required field must fail with MissingKey.
        const HeapSlice missing_req(R"({"s":"x","i":1,"i64v":2,"u64v":3,"b":true})");
        const auto missing_res = loia::from_json<ScalarDoc>(missing_req.view());
        CHECK(!missing_res.has_value());
        CHECK(missing_res.error().code == loia::JsonErrorCode::MissingKey);

        // Unknown field must fail on ScalarDoc (UnknownKey).
        const HeapSlice unknown_req(R"({"s":"x","i":1,"i64v":2,"u64v":3,"b":true,"d":1.0,"extra":123})");
        const auto unknown_res = loia::from_json<ScalarDoc>(unknown_req.view());
        CHECK(!unknown_res.has_value());
        CHECK(unknown_res.error().code == loia::JsonErrorCode::UnknownKey);
    }

    // PermissiveDoc: missing fields keep defaults, unknown fields skipped cleanly up to exact buffer end.
    {
        const std::string perm_json =
            R"({"unknown_str":"0123456789abcdef0123456789","name":"exact_len_15_bb","unknown_arr":[1,2,{"k":true}],"unknown_num":123.456e-7})";
        const HeapSlice buf(perm_json);
        const auto res = loia::from_json<PermissiveDoc>(buf.view());
        REQUIRE(res.has_value());
        CHECK(res->name.view() == "exact_len_15_bb");
        CHECK(res->count == 7);
        CHECK(!res->flag);
        CHECK(res->ratio == 1.5);
        CHECK(res->big == 9ULL);
        expect_from_json_truncated_all_offsets<PermissiveDoc>(perm_json);

        // Missing all optional/defaultable fields except required? Keep policy makes all fields optional!
        const HeapSlice empty_obj("{}");
        const auto empty_res = loia::from_json<PermissiveDoc>(empty_obj.view());
        REQUIRE(empty_res.has_value());
        CHECK(empty_res->count == 7);
    }

    // Direct JsonReader::read_i64/read_int/read_u64 exact-heap boundary sweep across 1..35 byte digit tokens.
    for (loia::usize dlen = 1; dlen <= 35; ++dlen) {
        const std::string pos(dlen, '9');
        const std::string neg = std::string("-") + std::string(dlen, '9');
        for (const std::string &tok : {pos, neg}) {
            const HeapSlice buf(tok);
            {
                loia::JsonReader r(buf.view());
                loia::i64 v = 0;
                const bool ok = r.read_i64(v);
                if (dlen <= 18) {
                    CHECK((ok && r.expect_eof()), "{}", tok);
                } else {
                    CHECK(!ok, "{}", tok);
                    CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange, "{}", tok);
                }
            }
            {
                loia::JsonReader r(buf.view());
                int v = 0;
                const bool ok = r.read_int(v);
                if (dlen <= 9) {
                    CHECK((ok && r.expect_eof()), "{}", tok);
                } else {
                    CHECK(!ok, "{}", tok);
                    CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange, "{}", tok);
                }
            }
            {
                loia::JsonReader r(buf.view());
                loia::u64 v = 0;
                const bool ok = r.read_u64(v);
                if (tok[0] != '-' && dlen <= 19) {
                    CHECK((ok && r.expect_eof()), "{}", tok);
                } else {
                    CHECK(!ok, "{}", tok);
                    CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange, "{}", tok);
                }
            }
        }
    }

    // Leading-space reflected scalar fields near exact heap EOF.
    {
        CHECK(loia::from_json<BoolOnly>(HeapSlice("{\"v\": true}").view())->v);
        CHECK(!loia::from_json<BoolOnly>(HeapSlice("{\"v\": false}").view())->v);
        CHECK(loia::from_json<StrOnly>(HeapSlice("{\"v\": \"0123456789abcde\"}").view())->v.view() == "0123456789abcde");
        CHECK(loia::from_json<StrOnly>(HeapSlice("{\"v\": \"0123456789abcdef\"}").view())->v.view() == "0123456789abcdef");
        CHECK(loia::from_json<I32Only>(HeapSlice("{\"v\": -2147483648}").view())->v == std::numeric_limits<loia::i32>::min());
        CHECK(loia::from_json<I64Only>(HeapSlice("{\"v\": -9223372036854775808}").view())->v == std::numeric_limits<loia::i64>::min());
        CHECK(bits_of(loia::from_json<F64Only>(HeapSlice("{\"v\": 12345678.90123456e+2}").view())->v) == bits_of(12345678.90123456e+2));
    }

    // Malformed scalar inputs at exact buffer ends.
    for (std::string_view bad : {
             std::string_view(""),
             std::string_view("   "),
             std::string_view("{"),
             std::string_view("{\"v\":}"),
             std::string_view("{\"v\":true,}"),
             std::string_view("{\"v\":tru}"),
             std::string_view("{\"v\":fals}"),
             std::string_view("{\"v\":true} x"),
             std::string_view("{\"v\":01}"),
             std::string_view("{\"v\":-}"),
             std::string_view("{\"v\":1.}"),
             std::string_view("{\"v\":1e}"),
             std::string_view("{\"v\":\"unterminated"),
             std::string_view("{\"v\":\"bad\\x\"}"),
             std::string_view("{\"v\":\"bad\\u123\"}"),
         }) {
        const HeapSlice slice(bad);
        CHECK(!loia::from_json<BoolOnly>(slice.view()).has_value(), "{}", bad);
        CHECK(!loia::from_json<I64Only>(slice.view()).has_value(), "{}", bad);
        CHECK(!loia::from_json<F64Only>(slice.view()).has_value(), "{}", bad);
        CHECK(!loia::from_json<StrOnly>(slice.view()).has_value(), "{}", bad);
    }
}

TEST("JsonV052BoundaryTest/ExactHeapReflectedVecBoundaries") {
    // Test Vec<i32>, Vec<i64>, Vec<u64>, Vec<f64> for lengths 0..40, compact & whitespace-padded,
    // plus boundary values and full-offset truncation traps.

    const loia::i32 i32_vals[] = {
        0, -1, 1, std::numeric_limits<loia::i32>::min(), std::numeric_limits<loia::i32>::max(), 12345678, -99999999,
    };
    const loia::i64 i64_vals[] = {
        0, -1, 1, std::numeric_limits<loia::i64>::min(), std::numeric_limits<loia::i64>::max(), 123456789012345678LL, -987654321098765432LL,
    };
    const loia::u64 u64_vals[] = {
        0ULL, 1ULL, 99999999ULL, 4294967296ULL, std::numeric_limits<loia::u64>::max(), 12345678901234567890ULL,
    };
    const std::pair<std::string, double> f64_vals[] = {
        {"0", 0.0},
        {"-0", -0.0},
        {"5e-324", std::numeric_limits<double>::denorm_min()},
        {"2.225073858507201e-308", 2.225073858507201e-308},
        {"1.7976931348623157e+308", std::numeric_limits<double>::max()},
        {"-1.7976931348623157e+308", -std::numeric_limits<double>::max()},
        {"1e-5", 1e-5},
        {"0.1234567890123456789", 0.1234567890123456789},
        {"1e22", 1e22},
    };

    for (loia::usize len = 0; len <= 40; ++len) {
        // Build compact & spaced {"arr":[...]} JSON for each vector type.
        auto test_vec = [&](auto tag_dummy, const std::string &compact_elems, const std::string &spaced_elems, auto check_fn) {
            (void) tag_dummy;
            using DocT = decltype(tag_dummy);
            const std::string cjson = std::string("{\"arr\":[") + compact_elems + "]}";
            const std::string sjson = std::string(" { \"arr\" : [ ") + spaced_elems + " ] }  ";

            const HeapSlice cbuf(cjson);
            const auto cres = loia::from_json<DocT>(cbuf.view());
            REQUIRE(cres.has_value(), "len={} json={}", len, cjson);
            check_fn(cres->arr);

            const HeapSlice sbuf(sjson);
            const auto sres = loia::from_json<DocT>(sbuf.view());
            REQUIRE(sres.has_value(), "len={} json={}", len, sjson);
            check_fn(sres->arr);

            if (len == 0 || len == 1 || len == 2 || len == 4 || len == 8 || len == 16 || len == 24 || len == 32 || len == 40) {
                expect_from_json_truncated_all_offsets<DocT>(cjson);
            }
        };

        // Vec<i32>
        {
            std::string ce;
            std::string se;
            for (loia::usize k = 0; k < len; ++k) {
                if (k != 0) {
                    ce.push_back(',');
                    se += " , ";
                }
                const std::string num = std::to_string(i32_vals[k % (sizeof(i32_vals) / sizeof(i32_vals[0]))]);
                ce += num;
                se += num;
            }
            test_vec(VecI32Doc{}, ce, se, [&](const loia::Vec<loia::i32> &v) {
                REQUIRE(v.size() == len);
                for (loia::usize k = 0; k < len; ++k) {
                    CHECK(v[k] == i32_vals[k % (sizeof(i32_vals) / sizeof(i32_vals[0]))]);
                }
            });
        }

        // Vec<i64>
        {
            std::string ce;
            std::string se;
            for (loia::usize k = 0; k < len; ++k) {
                if (k != 0) {
                    ce.push_back(',');
                    se += " , ";
                }
                const std::string num = std::to_string(i64_vals[k % (sizeof(i64_vals) / sizeof(i64_vals[0]))]);
                ce += num;
                se += num;
            }
            test_vec(VecI64Doc{}, ce, se, [&](const loia::Vec<loia::i64> &v) {
                REQUIRE(v.size() == len);
                for (loia::usize k = 0; k < len; ++k) {
                    CHECK(v[k] == i64_vals[k % (sizeof(i64_vals) / sizeof(i64_vals[0]))]);
                }
            });
        }

        // Vec<u64>
        {
            std::string ce;
            std::string se;
            for (loia::usize k = 0; k < len; ++k) {
                if (k != 0) {
                    ce.push_back(',');
                    se += " , ";
                }
                const std::string num = std::to_string(u64_vals[k % (sizeof(u64_vals) / sizeof(u64_vals[0]))]);
                ce += num;
                se += num;
            }
            test_vec(VecU64Doc{}, ce, se, [&](const loia::Vec<loia::u64> &v) {
                REQUIRE(v.size() == len);
                for (loia::usize k = 0; k < len; ++k) {
                    CHECK(v[k] == u64_vals[k % (sizeof(u64_vals) / sizeof(u64_vals[0]))]);
                }
            });
        }

        // Vec<f64>
        {
            std::string ce;
            std::string se;
            constexpr loia::usize nf = sizeof(f64_vals) / sizeof(f64_vals[0]);
            for (loia::usize k = 0; k < len; ++k) {
                if (k != 0) {
                    ce.push_back(',');
                    se += " , ";
                }
                ce += f64_vals[k % nf].first;
                se += f64_vals[k % nf].first;
            }
            test_vec(VecF64Doc{}, ce, se, [&](const loia::Vec<loia::f64> &v) {
                REQUIRE(v.size() == len);
                for (loia::usize k = 0; k < len; ++k) {
                    CHECK(bits_of(v[k]) == bits_of(f64_vals[k % nf].second));
                }
            });
        }
    }

    // Malformed arrays in exact heap buffers.
    for (std::string_view bad : {
             std::string_view(R"({"arr":[1,]})"),
             std::string_view(R"({"arr":[,1]})"),
             std::string_view(R"({"arr":[1 2]})"),
             std::string_view(R"({"arr":[1,"x"]})"),
             std::string_view(R"({"arr":[01]})"),
         }) {
        const HeapSlice buf(bad);
        CHECK(!loia::from_json<VecI32Doc>(buf.view()).has_value(), "{}", bad);
        CHECK(!loia::from_json<VecI64Doc>(buf.view()).has_value(), "{}", bad);
        CHECK(!loia::from_json<VecU64Doc>(buf.view()).has_value(), "{}", bad);
        CHECK(!loia::from_json<VecF64Doc>(buf.view()).has_value(), "{}", bad);
    }

    CHECK(!loia::from_json<VecU64Doc>(HeapSlice(R"({"arr":[-1]})").view()).has_value());
    CHECK(!loia::from_json<VecI32Doc>(HeapSlice(R"({"arr":[2147483648]})").view()).has_value());
    CHECK(!loia::from_json<VecI32Doc>(HeapSlice(R"({"arr":[1.5]})").view()).has_value());
    CHECK(!loia::from_json<VecI64Doc>(HeapSlice(R"({"arr":[9223372036854775808]})").view()).has_value());
    CHECK(!loia::from_json<VecF64Doc>(HeapSlice(R"({"arr":[1e400]})").view()).has_value());

    // Vec<loia::String> (VecLoiaString): lengths 0..40 crossing SSO 15/16/17B boundaries, escapes, UTF-8, and truncations.
    for (loia::usize len = 0; len <= 40; ++len) {
        std::string ce;
        std::string se;
        std::vector<std::string> expected;
        expected.reserve(len);
        for (loia::usize k = 0; k < len; ++k) {
            if (k != 0) {
                ce.push_back(',');
                se += " , ";
            }
            std::string raw;
            std::string json_esc;
            if ((k % 7) == 5) {
                raw = "esc\"\nA";
                json_esc = "esc\\\"\\n\\u0041";
            } else if ((k % 7) == 6) {
                raw = "utf8_\xC3\xA9_end";
                json_esc = raw;
            } else {
                const loia::usize slen = (k * 3) % 21; // 0..20 bytes
                raw.assign(slen, static_cast<char>('a' + (k % 26)));
                json_esc = raw;
            }
            expected.push_back(raw);
            ce += "\"" + json_esc + "\"";
            se += "\"" + json_esc + "\"";
        }

        const std::string cjson = std::string("{\"arr\":[") + ce + "]}";
        const std::string sjson = std::string(" { \"arr\" : [ ") + se + " ] }   ";
        for (const std::string &doc_str : {cjson, sjson}) {
            const HeapSlice buf(doc_str);
            const auto res = loia::from_json<VecStringDoc>(buf.view());
            REQUIRE(res.has_value(), "len={}", len);
            REQUIRE(res->arr.size() == len);
            for (loia::usize k = 0; k < len; ++k) {
                CHECK(res->arr[k].view() == loia::StrView(expected[k].data(), expected[k].size()));
            }
        }
        if (len == 0 || len == 1 || len == 2 || len == 4 || len == 8 || len == 16 || len == 24 || len == 32 || len == 40) {
            expect_from_json_truncated_all_offsets<VecStringDoc>(cjson);
        }
    }
    for (std::string_view bad : {
             std::string_view(R"({"arr":["a",]})"),
             std::string_view(R"({"arr":["a",1]})"),
             std::string_view(R"({"arr":["unterminated]})"),
             std::string_view(R"({"arr":["bad\x"]})"),
         }) {
        CHECK(!loia::from_json<VecStringDoc>(HeapSlice(bad).view()).has_value(), "{}", bad);
    }

    // NestedObject & Optional<NestedObject> (NestedHolderDoc) across boundary string lengths and truncations.
    for (loia::usize slen : {loia::usize{0}, loia::usize{7}, loia::usize{15}, loia::usize{16}, loia::usize{17}, loia::usize{25}}) {
        const std::string tag_str(slen, 't');
        const std::string lbl_str(slen, 'L');
        const std::string present_json = std::string(R"({"child":{"id":-7,"tag":")") + tag_str +
                                         R"(","score":1.25,"active":true},"opt_child":{"id":9,"tag":")" + tag_str +
                                         R"(","score":-0.5,"active":false},"label":")" + lbl_str + "\"}";
        for (loia::usize ws : {loia::usize{0}, loia::usize{1}, loia::usize{16}, loia::usize{33}}) {
            const HeapSlice buf(present_json + std::string(ws, ' '));
            const auto res = loia::from_json<NestedHolderDoc>(buf.view());
            REQUIRE(res.has_value(), "slen={} ws={}", slen, ws);
            CHECK(res->child.id == -7);
            CHECK(res->child.tag.view() == loia::StrView(tag_str.data(), tag_str.size()));
            CHECK(bits_of(res->child.score) == bits_of(1.25));
            CHECK(res->child.active);
            REQUIRE(res->opt_child.has_value());
            CHECK(res->opt_child->id == 9);
            CHECK(res->opt_child->tag.view() == loia::StrView(tag_str.data(), tag_str.size()));
            CHECK(!res->opt_child->active);
            CHECK(res->label.view() == loia::StrView(lbl_str.data(), lbl_str.size()));
        }
        expect_from_json_truncated_all_offsets<NestedHolderDoc>(present_json);

        const std::string null_opt_json =
            std::string(R"({"child":{"id":1,"tag":")") + tag_str + R"(","score":0,"active":false},"opt_child":null,"label":"ok"})";
        const auto null_res = loia::from_json<NestedHolderDoc>(HeapSlice(null_opt_json).view());
        REQUIRE(null_res.has_value());
        CHECK(!null_res->opt_child.has_value());
        expect_from_json_truncated_all_offsets<NestedHolderDoc>(null_opt_json);

        const std::string absent_opt_json =
            std::string(R"({"child":{"id":2,"tag":")") + tag_str + R"(","score":2.5,"active":true},"label":"ok"})";
        const auto absent_res = loia::from_json<NestedHolderDoc>(HeapSlice(absent_opt_json).view());
        REQUIRE(absent_res.has_value());
        CHECK(!absent_res->opt_child.has_value());
        expect_from_json_truncated_all_offsets<NestedHolderDoc>(absent_opt_json);
    }
    CHECK(!loia::from_json<NestedHolderDoc>(HeapSlice(R"({"child":{"id":1},"label":"x"})").view()).has_value());
    CHECK(!loia::from_json<NestedHolderDoc>(
               HeapSlice(R"({"child":{"id":1,"tag":"a","score":0,"active":true},"opt_child":{"id":1},"label":"x"})").view())
               .has_value());

    // Vec<NestedObject> (VecNestedDoc) across sizes 0..20, 24, 32, 40, compact & spaced, and truncations.
    for (loia::usize len : {loia::usize{0}, loia::usize{1}, loia::usize{2}, loia::usize{3}, loia::usize{4}, loia::usize{5}, loia::usize{6},
                            loia::usize{7}, loia::usize{8}, loia::usize{15}, loia::usize{16}, loia::usize{17}, loia::usize{20},
                            loia::usize{24}, loia::usize{32}, loia::usize{40}}) {
        std::string ce;
        std::string se;
        for (loia::usize k = 0; k < len; ++k) {
            if (k != 0) {
                ce.push_back(',');
                se += " , ";
            }
            const std::string tag_str((k * 5) % 21, static_cast<char>('a' + (k % 26)));
            const std::string elem = std::string("{\"id\":") + std::to_string(static_cast<int>(k) - 5) + ",\"tag\":\"" + tag_str +
                                     "\",\"score\":1.5,\"active\":" + ((k & 1) ? "true}" : "false}");
            ce += elem;
            se += elem;
        }
        const std::string cjson = std::string("{\"items\":[") + ce + "]}";
        const std::string sjson = std::string(" { \"items\" : [ ") + se + " ] }  ";
        for (const std::string &doc_str : {cjson, sjson}) {
            const HeapSlice buf(doc_str);
            const auto res = loia::from_json<VecNestedDoc>(buf.view());
            REQUIRE(res.has_value(), "len={}", len);
            REQUIRE(res->items.size() == len);
            for (loia::usize k = 0; k < len; ++k) {
                CHECK(res->items[k].id == static_cast<loia::i32>(k) - 5);
                CHECK(res->items[k].active == ((k & 1) != 0));
            }
        }
        if (len <= 4 || len == 8 || len == 16 || len == 24 || len == 40) {
            expect_from_json_truncated_all_offsets<VecNestedDoc>(cjson);
        }
    }
    CHECK(!loia::from_json<VecNestedDoc>(HeapSlice(R"({"items":[{"id":1,"tag":"a","score":0,"active":true},]})").view()).has_value());
    CHECK(!loia::from_json<VecNestedDoc>(HeapSlice(R"({"items":[{"id":1,"tag":"a"}]})").view()).has_value());
}

TEST("JsonV052BoundaryTest/ExactHeapDomParseAllLengthsAndBoundaries") {
    // 1. Lengths 1..64 bytes hitting cur + K == end and cur + K == end + 1 for K = 4, 5, 6, 8, 16, 17, 18, 20, 21, 22, 23, 24, 25, 31, 32, 33.

    // Strings of exact lengths 0..62 ("..." is 2..64 bytes total).
    for (loia::usize slen = 0; slen <= 62; ++slen) {
        std::string inner(slen, 'a');
        for (loia::usize k = 0; k < slen; ++k) inner[k] = static_cast<char>('A' + (k % 26));
        const std::string doc = std::string("\"") + inner + "\"";
        const HeapSlice buf(doc);
        const auto parsed = loia::parse_json(buf.view());
        REQUIRE(parsed.has_value(), "slen={}", slen);
        REQUIRE(parsed->is_string());
        CHECK(parsed->str_or() == loia::StrView(inner.data(), inner.size()));
    }

    // Dense integers across exact lengths 1..64 (using integer digits + trailing spaces or dense arrays).
    for (loia::usize total_len = 1; total_len <= 64; ++total_len) {
        // Single integer token padded with trailing spaces to exact total_len.
        const std::string num = "1234567890123456789"; // 19 digits (max i64 length)
        if (total_len <= num.size()) {
            const std::string sub = num.substr(0, total_len);
            const HeapSlice buf(sub);
            const auto parsed = loia::parse_json(buf.view());
            REQUIRE(parsed.has_value(), "total_len={}", total_len);
            CHECK((parsed->is_int() || parsed->is_uint()));
        } else {
            const std::string padded = num + std::string(total_len - num.size(), ' ');
            const HeapSlice buf(padded);
            const auto parsed = loia::parse_json(buf.view());
            REQUIRE(parsed.has_value(), "total_len={}", total_len);
            CHECK(parsed->i64_or() == 1234567890123456789LL);
        }

        // Dense float padded to exact total_len (with trailing fractional digits for lengths >= 3).
        if (total_len >= 3) {
            std::string fstr = "1.";
            for (loia::usize k = 2; k < total_len; ++k) {
                fstr.push_back(static_cast<char>('1' + ((k - 2) % 9)));
            }
            const HeapSlice fbuf(fstr);
            const auto fparsed = loia::parse_json(fbuf.view());
            REQUIRE(fparsed.has_value(), "total_len={} fstr={}", total_len, fstr);
            double ref = 0.0;
            REQUIRE(std::from_chars(fstr.data(), fstr.data() + fstr.size(), ref).ec == std::errc{});
            CHECK(bits_of(fparsed->f64_or()) == bits_of(ref));
        }
    }

    // Dense int array, dense float array, mixed array, and nested object up to ~64B, truncated at every byte offset.
    const std::string dom_samples[] = {
        "[1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24]",
        "[0.1,1.25,-3.5e-4,9.876543210987654,1e+20,-5e-324,0.000123456789]",
        R"({"a":1,"b":"0123456789abcdef","c":[true,false,null],"d":{"e":42}})",
        "[\"plain\",\"esc\\\"\\\\\\n\\t\\u0041\",\"\xC3\xA9\xE4\xB8\xAD\xF0\x9D\x84\x9E\"]",
    };
    for (const std::string &sample : dom_samples) {
        const HeapSlice exact(sample);
        const auto parsed = loia::parse_json(exact.view());
        REQUIRE(parsed.has_value(), "{}", sample);
        expect_parse_dom_truncated_all_offsets(sample);
    }

    // >20-digit integer fallback to double in DOM parse at exact heap boundary.
    {
        const std::string big_int = "123456789012345678901234567890";
        const HeapSlice buf(big_int);
        const auto parsed = loia::parse_json(buf.view());
        REQUIRE(parsed.has_value());
        REQUIRE(parsed->is_double());
        double ref = 0.0;
        REQUIRE(std::from_chars(big_int.data(), big_int.data() + big_int.size(), ref).ec == std::errc{});
        CHECK(bits_of(parsed->f64_or()) == bits_of(ref));
        expect_parse_dom_truncated_all_offsets(std::string("[") + big_int + "]");
    }
}

// --- 2. read_f64 invariants: rounding modes, SWAR fractional boundaries, clamped exponents ---

TEST("JsonV052FloatReadTest/RoundingModeSwarFractionalAndClampedExponents", loia::test::Serial) {
    const int saved_round = std::fegetround();
    const auto restore_round = loia::make_defer([saved_round]() noexcept { (void) std::fesetround(saved_round); });

    const char *rounding_inputs[] = {
        "0.0",
        "-0.0",
        "0.1",
        "0.2",
        "0.3",
        "-0.1",
        "0.5",
        "1.5",
        "2.5",
        "1e-5",
        "0.0001",
        "999999.5",
        "123.45678901234567",
        "1e22",
        "1e-22",
        "-3.141592653589793",
        "5e-324",
        "2.225073858507201e-308",
        "2.2250738585072014e-308",
        "1.7976931348623157e+308",
        "9007199254740991.5",
        "9007199254740992.5",
        "9007199254740993.5",
    };
    const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};

    for (const char *s : rounding_inputs) {
        REQUIRE(std::fesetround(FE_TONEAREST) == 0);
        const std::string_view sv(s);
        double ref = 0.0;
        REQUIRE(std::from_chars(sv.data(), sv.data() + sv.size(), ref).ec == std::errc{}, "{}", s);
        const loia::u64 ref_bits = bits_of(ref);

        const HeapSlice raw_buf(sv);
        const HeapSlice obj_buf(std::string("{\"v\":") + std::string(sv) + "}");

        for (int mode : modes) {
            REQUIRE(std::fesetround(mode) == 0);

            loia::JsonReader r(raw_buf.view());
            loia::f64 got = 0.0;
            REQUIRE((r.read_f64(got) && r.expect_eof()), "{} mode={}", s, mode);
            CHECK(bits_of(got) == ref_bits, "{} mode={}", s, mode);

            const auto dom = loia::parse_json(raw_buf.view());
            REQUIRE(dom.has_value(), "{} mode={}", s, mode);
            CHECK(bits_of(dom->f64_or()) == ref_bits, "{} mode={}", s, mode);

            const auto refl = loia::from_json<F64Only>(obj_buf.view());
            REQUIRE(refl.has_value(), "{} mode={}", s, mode);
            CHECK(bits_of(refl->v) == ref_bits, "{} mode={}", s, mode);
        }
    }
    (void) std::fesetround(saved_round);

    // Long fractional digits across 8-digit SWAR boundaries (1..36 frac digits) with exact-size heap buffers.
    for (loia::usize frac_len = 1; frac_len <= 36; ++frac_len) {
        std::string frac;
        frac.reserve(frac_len);
        for (loia::usize k = 0; k < frac_len; ++k) {
            frac.push_back(static_cast<char>('1' + (k % 9)));
        }
        const std::string inputs[] = {
            std::string("0.") + frac,
            std::string("12345.") + frac,
            std::string("-0.00000000") + frac,
            std::string("1.") + frac + "e+12",
            std::string("987654321.") + frac + "e-15",
            std::string("0.") + std::string(frac_len, '0') + "123456789",
        };
        for (const std::string &lit : inputs) {
            double ref = 0.0;
            REQUIRE(std::from_chars(lit.data(), lit.data() + lit.size(), ref).ec == std::errc{}, "{}", lit);
            const HeapSlice buf(lit);
            loia::JsonReader r(buf.view());
            loia::f64 got = 0.0;
            REQUIRE((r.read_f64(got) && r.expect_eof()), "{}", lit);
            CHECK(bits_of(got) == bits_of(ref), "{}", lit);

            const HeapSlice obj_buf(std::string("{\"v\":") + lit + "}");
            const auto refl = loia::from_json<F64Only>(obj_buf.view());
            REQUIRE(refl.has_value(), "{}", lit);
            CHECK(bits_of(refl->v) == bits_of(ref), "{}", lit);
        }
    }

    // Multi-part floats hitting exact end - cur slack values 20..35 (valid and truncated).
    for (loia::usize pad_digits = 0; pad_digits <= 16; ++pad_digits) {
        const std::string lit = std::string("12345678.90123456") + std::string(pad_digits, '7') + "e+2";
        double ref = 0.0;
        REQUIRE(std::from_chars(lit.data(), lit.data() + lit.size(), ref).ec == std::errc{}, "{}", lit);
        const HeapSlice buf(lit);
        loia::JsonReader r(buf.view());
        loia::f64 got = 0.0;
        REQUIRE((r.read_f64(got) && r.expect_eof()), "{}", lit);
        CHECK(bits_of(got) == bits_of(ref), "{}", lit);
        expect_from_json_truncated_all_offsets<F64Only>(std::string("{\"v\":") + lit + "}");
    }

    // Cancelling clamped exponents.
    {
        std::string s = "0.";
        s.append(1000000, '0');
        s += "1e1000000";
        const HeapSlice buf(s);
        loia::JsonReader r(buf.view());
        loia::f64 got = 0.0;
        REQUIRE((r.read_f64(got) && r.expect_eof()));
        CHECK(bits_of(got) == bits_of(0.1));
    }
    {
        std::string s = "-0.";
        s.append(1000000, '0');
        s += "1e1000000";
        const HeapSlice buf(s);
        loia::JsonReader r(buf.view());
        loia::f64 got = 0.0;
        REQUIRE((r.read_f64(got) && r.expect_eof()));
        CHECK(bits_of(got) == bits_of(-0.1));
    }
    {
        std::string s = "1";
        s.append(1000000, '0');
        s += "e-1000001";
        const HeapSlice buf(s);
        loia::JsonReader r(buf.view());
        loia::f64 got = 0.0;
        REQUIRE((r.read_f64(got) && r.expect_eof()));
        CHECK(bits_of(got) == bits_of(0.1));
    }
    {
        std::string s = "-0.";
        s.append(1000000, '0');
        s += "e1000000000";
        const HeapSlice buf(s);
        loia::JsonReader r(buf.view());
        loia::f64 got = 0.0;
        REQUIRE((r.read_f64(got) && r.expect_eof()));
        CHECK(bits_of(got) == bits_of(-0.0));
    }
    {
        std::string s = "0.";
        s.append(1000000, '0');
        s += "1e1000000000";
        const HeapSlice buf(s);
        loia::JsonReader r(buf.view());
        loia::f64 got = 0.0;
        CHECK(!r.read_f64(got));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
}

// --- 3. Float-to-string parity vs std::to_chars(..., general) ---

TEST("JsonV052FloatWriteTest/ParityWithToCharsGeneralAndRoundTrip") {
    loia::JsonWriter w;
    char std_buf[64];

    auto check_value = [&](double d, bool check_dom_dump) {
        w.clear();
        w.write_f64(d);
        const loia::StrView got = w.view();

        const auto tc = std::to_chars(std_buf, std_buf + sizeof(std_buf), d, std::chars_format::general);
        REQUIRE(tc.ec == std::errc{});
        const loia::StrView expected(std_buf, static_cast<loia::usize>(tc.ptr - std_buf));
        REQUIRE(got == expected, "bits=0x{:x} got={} expected={}", bits_of(d), std::string(got.data(), got.size()),
                std::string(expected.data(), expected.size()));

        // Round-trip via JsonReader::read_f64 (exact bit equality for all finite doubles including -0.0).
        loia::JsonReader r(got);
        loia::f64 r_val = 0.0;
        REQUIRE((r.read_f64(r_val) && r.expect_eof()), "{}", std::string(got.data(), got.size()));
        REQUIRE(bits_of(r_val) == bits_of(d), "{}", std::string(got.data(), got.size()));

        // Round-trip through parse_json (exact bit equality for all finite non-zero doubles).
        const auto dom = loia::parse_json(got);
        REQUIRE(dom.has_value(), "{}", std::string(got.data(), got.size()));
        const loia::Optional<loia::f64> rt = dom->try_f64();
        REQUIRE(rt.has_value());
        if (d != 0.0) {
            REQUIRE(bits_of(*rt) == bits_of(d), "{}", std::string(got.data(), got.size()));
        } else {
            REQUIRE(*rt == 0.0);
        }

        if (check_dom_dump) {
            const loia::String dumped = loia::dump_json(loia::Json(d));
            REQUIRE(dumped.view() == expected);
        }
    };

    // Core extremes & special values.
    for (double d : {
             0.0,
             -0.0,
             DBL_MIN,
             -DBL_MIN,
             DBL_MAX,
             -DBL_MAX,
             std::numeric_limits<double>::denorm_min(),
             -std::numeric_limits<double>::denorm_min(),
             1.0,
             -1.0,
             0.5,
             1.5,
             2.5,
             0.1 + 0.2,
             9007199254740991.0,
             9007199254740992.0,
             9007199254740993.0,
         }) {
        check_value(d, true);
    }

    // Exact sci_exp threshold boundary values.
    const double threshold_vals[] = {
        1e-5,
        std::nextafter(1e-4, 0.0),
        9.999999999999999e-5,
        1e-4,
        std::nextafter(1e-4, 1.0),
        999999.0,
        999999.5,
        999999.9,
        std::nextafter(1e6, 0.0),
        1e6,
        std::nextafter(1e6, 1e7),
        1e15,
        1e16,
    };
    for (double v : threshold_vals) {
        check_value(v, true);
        check_value(-v, true);
    }

    // All powers of 10 from 1e-308 .. 1e308 (positive and negative).
    for (int e = -308; e <= 308; ++e) {
        char lit[32];
        const int n = std::snprintf(lit, sizeof(lit), "1e%d", e);
        REQUIRE(n > 0);
        double d = 0.0;
        const auto fc = std::from_chars(lit, lit + n, d);
        REQUIRE(fc.ec == std::errc{}, "{}", lit);
        check_value(d, true);
        check_value(-d, true);
    }

    // Subnormals and halfway ties around powers of 2.
    for (loia::u64 sub = 1; sub <= 256; ++sub) {
        check_value(from_bits(sub), false);
        check_value(from_bits(sub | (loia::u64{1} << 63)), false);
    }
    for (loia::u64 e = 1; e < 0x7FFu; ++e) {
        const loia::u64 pow2 = e << 52;
        check_value(from_bits(pow2), false);
        check_value(from_bits(pow2 + 1), false);
        check_value(from_bits(pow2 - 1), false);
        check_value(from_bits(pow2 | (loia::u64{1} << 63)), false);
    }

    // 50,000 deterministic SplitMix64 finite double bit patterns.
    loia::u64 state = 0x123456789ABCDEF0ULL;
    loia::usize tested = 0;
    while (tested < 50000) {
        const loia::u64 bits = splitmix64(state);
        if (((bits >> 52) & 0x7FFu) == 0x7FFu) continue;
        check_value(from_bits(bits), tested < 500);
        ++tested;
    }

    // Non-finite doubles serialize as JSON "null".
    for (double nf : {
             std::numeric_limits<double>::quiet_NaN(),
             std::numeric_limits<double>::infinity(),
             -std::numeric_limits<double>::infinity(),
         }) {
        w.clear();
        w.write_f64(nf);
        CHECK(w.view() == "null");
        CHECK(loia::dump_json(loia::Json(nf)) == "null");
    }
}

// --- 4. DOM pretty-write, sorting, escape-drain & JsonWriter::view() const tests ---

TEST("JsonV052WriterTest/DomPrettyWriteSortEscapesAndViewConst") {
    // 1. Empty [] and {} across indent = -1, 0, 1, 2, 4.
    for (int ind : {-1, 0, 1, 2, 4}) {
        const loia::JsonWriteOptions opts{.indent = ind};
        CHECK(loia::dump_json(loia::Json(loia::JsonArray{}), opts) == "[]");
        CHECK(loia::dump_json(loia::Json(loia::JsonObject{}), opts) == "{}");

        loia::JsonWriter w(opts);
        w.write_dom(loia::Json(loia::JsonArray{}));
        CHECK(w.view() == "[]");
        w.clear();
        w.write_dom(loia::Json(loia::JsonObject{}));
        CHECK(w.view() == "{}");
    }

    // 2. Pretty-print layout + sort_keys across indent = 0, 1, 2, 4.
    loia::JsonObject inner_obj;
    inner_obj.push_back("z", 1);
    inner_obj.push_back("a", 2);
    inner_obj.push_back("empty_arr", loia::JsonArray{});
    inner_obj.push_back("empty_obj", loia::JsonObject{});

    loia::JsonArray arr;
    arr.push_back(10);
    arr.push_back(loia::Json(inner_obj));

    loia::JsonObject root_obj;
    root_obj.push_back("zeta", "last");
    root_obj.push_back("alpha", loia::Json(arr));
    const loia::Json doc(root_obj);

    for (bool sort_keys : {false, true}) {
        for (int ind : {0, 1, 2, 4}) {
            const loia::JsonWriteOptions opts{.indent = ind, .sort_keys = sort_keys};
            const loia::String out = loia::dump_json(doc, opts);

            loia::JsonWriter w(opts);
            w.write_dom(doc);
            const loia::JsonWriter &cw = w;
            CHECK(cw.view() == out.view());
            CHECK(w.take() == out);

            const auto reparsed = loia::parse_json(out.view());
            REQUIRE(reparsed.has_value(), "indent={} sort={}", ind, sort_keys);
            CHECK(*reparsed == doc);

            if (sort_keys) {
                const loia::Optional<loia::usize> p_alpha = out.view().find("\"alpha\"");
                const loia::Optional<loia::usize> p_zeta = out.view().find("\"zeta\"");
                REQUIRE(p_alpha.has_value());
                REQUIRE(p_zeta.has_value());
                CHECK(*p_alpha < *p_zeta);

                const loia::Optional<loia::usize> p_a = out.view().find("\"a\"");
                const loia::Optional<loia::usize> p_z = out.view().find("\"z\"");
                REQUIRE(p_a.has_value());
                REQUIRE(p_z.has_value());
                CHECK(*p_a < *p_z);
            } else {
                const loia::Optional<loia::usize> p_zeta = out.view().find("\"zeta\"");
                const loia::Optional<loia::usize> p_alpha = out.view().find("\"alpha\"");
                REQUIRE(p_zeta.has_value());
                REQUIRE(p_alpha.has_value());
                CHECK(*p_zeta < *p_alpha);
            }
        }
    }

    // Explicit exact formatting check for indent=0 and indent=2.
    {
        loia::JsonObject simple;
        simple.push_back("b", 1);
        simple.push_back("a", loia::JsonArray{});
        const loia::Json sj(simple);
        CHECK(loia::dump_json(sj, loia::JsonWriteOptions{.indent = 0, .sort_keys = true}) == "{\n\"a\": [],\n\"b\": 1\n}");
        CHECK(loia::dump_json(sj, loia::JsonWriteOptions{.indent = 2, .sort_keys = true}) == "{\n  \"a\": [],\n  \"b\": 1\n}");
    }

    // 3. Escape options: escape_slash, escape_del, repair_invalid_utf8 across alignment offsets 0..33.
    for (loia::usize pad = 0; pad <= 33; ++pad) {
        const std::string prefix(pad, 'p');

        // Slash escaping.
        {
            const std::string s = prefix + "a/b/c";
            const loia::Json j(loia::StrView(s.data(), s.size()));
            const loia::String no_slash = loia::dump_json(j, loia::JsonWriteOptions{.escape_slash = false});
            const loia::String with_slash = loia::dump_json(j, loia::JsonWriteOptions{.escape_slash = true});
            CHECK(no_slash.view() == loia::StrView((std::string("\"") + s + "\"").data(), s.size() + 2));
            CHECK(with_slash.view().find("\\/").has_value());
            const auto rt = loia::parse_json(with_slash.view());
            REQUIRE(rt.has_value());
            CHECK(rt->str_or() == loia::StrView(s.data(), s.size()));
        }

        // DEL (0x7F) escaping.
        {
            const std::string s = prefix + "\x7f" + "end";
            const loia::Json j(loia::StrView(s.data(), s.size()));
            const loia::String raw_del = loia::dump_json(j, loia::JsonWriteOptions{.escape_del = false});
            const loia::String esc_del = loia::dump_json(j, loia::JsonWriteOptions{.escape_del = true});
            CHECK(raw_del.view().find('\x7f').has_value());
            CHECK(!esc_del.view().find('\x7f').has_value());
            CHECK(esc_del.view().find("\\u007f").has_value());
            const auto rt = loia::parse_json(esc_del.view());
            REQUIRE(rt.has_value());
            CHECK(rt->str_or() == loia::StrView(s.data(), s.size()));
        }

        // Invalid UTF-8 repair vs passthrough.
        {
            const std::string s = prefix + "\xFF\x80" + "z";
            const loia::Json j(loia::StrView(s.data(), s.size()));
            const loia::String repaired = loia::dump_json(j, loia::JsonWriteOptions{.repair_invalid_utf8 = true});
            const loia::String raw = loia::dump_json(j, loia::JsonWriteOptions{.repair_invalid_utf8 = false});
            CHECK(loia::is_valid_utf8(repaired.view()));
            CHECK(repaired.view().find("\xEF\xBF\xBD\xEF\xBF\xBD").has_value());
            CHECK(!loia::is_valid_utf8(raw.view()));
            CHECK(raw.view().find('\xFF').has_value());
        }
    }

    // 4. Dense consecutive escapes across 16/32-byte boundaries.
    const std::string dense_esc_raw = std::string("\"\\/\b\f\n\r\t\x01\x1f\x7f") + std::string("\0", 1) + "\"\\/\b\f\n\r\t";
    for (loia::usize lead = 0; lead <= 33; ++lead) {
        const std::string full = std::string(lead, 'a') + dense_esc_raw + std::string(33 - lead, 'z');
        const loia::Json j(loia::StrView(full.data(), full.size()));
        for (bool esc_slash : {false, true}) {
            for (bool esc_del : {false, true}) {
                const loia::JsonWriteOptions opts{.escape_slash = esc_slash, .escape_del = esc_del};
                const loia::String dumped = loia::dump_json(j, opts);
                const auto parsed = loia::parse_json(dumped.view());
                REQUIRE(parsed.has_value(), "lead={}", lead);
                CHECK(parsed->str_or() == loia::StrView(full.data(), full.size()));
            }
        }
    }

    // 5. Deeply nested structure (depth 40 > SmallVec inline 32) across compact & pretty modes.
    {
        loia::Json deep("leaf");
        for (int d = 0; d < 40; ++d) {
            if ((d & 1) == 0) {
                loia::JsonObject o;
                o.push_back("n", loia::move(deep));
                deep = loia::Json(loia::move(o));
            } else {
                loia::JsonArray a;
                a.push_back(loia::move(deep));
                deep = loia::Json(loia::move(a));
            }
        }
        for (int ind : {-1, 0, 2}) {
            const loia::String out = loia::dump_json(deep, loia::JsonWriteOptions{.indent = ind});
            const auto reparsed = loia::parse_json(out.view());
            REQUIRE(reparsed.has_value(), "indent={}", ind);
            CHECK(*reparsed == deep);
        }
    }

    // 6. Large 1 MiB ASCII string & 1 MiB string with periodic escapes.
    {
        constexpr loia::usize kOneMiB = 1024u * 1024u;
        std::string big_ascii(kOneMiB, 'Q');
        for (loia::usize i = 0; i < kOneMiB; i += 97) {
            big_ascii[i] = static_cast<char>('a' + (i % 26));
        }
        const loia::Json big_dom(loia::StrView(big_ascii.data(), big_ascii.size()));
        const loia::String big_out = loia::dump_json(big_dom);
        CHECK(big_out.size() == kOneMiB + 2);
        const auto big_parsed = loia::parse_json(big_out.view());
        REQUIRE(big_parsed.has_value());
        CHECK(big_parsed->str_or() == loia::StrView(big_ascii.data(), big_ascii.size()));

        std::string big_esc = big_ascii;
        for (loia::usize i = 13; i < kOneMiB; i += 257) {
            big_esc[i] = '"';
            if (i + 1 < kOneMiB) big_esc[i + 1] = '\n';
        }
        const loia::Json esc_dom(loia::StrView(big_esc.data(), big_esc.size()));
        const loia::String esc_out = loia::dump_json(esc_dom);
        const auto esc_parsed = loia::parse_json(esc_out.view());
        REQUIRE(esc_parsed.has_value());
        CHECK(esc_parsed->str_or() == loia::StrView(big_esc.data(), big_esc.size()));
    }

    // 7. JsonWriter::view() const invariance across operations & concurrent const reads.
    {
        loia::JsonWriter w(loia::JsonWriteOptions{.indent = 2, .sort_keys = true});
        w.write_dom(doc);
        const loia::JsonWriter &cw = w;
        const loia::StrView v1 = cw.view();
        const loia::StrView v2 = cw.view();
        CHECK(v1 == v2);
        CHECK(v1.data() == v2.data());

        loia::String t1_out;
        loia::String t2_out;
        loia::Thread t1([&]() { t1_out = loia::String(cw.view()); });
        loia::Thread t2([&]() { t2_out = loia::String(cw.view()); });
        t1.join();
        t2.join();
        CHECK(t1_out.view() == v1);
        CHECK(t2_out.view() == v1);

        const loia::String taken = w.take();
        CHECK(taken.view() == t1_out.view());
    }
}

TEST("JsonV052WriterTest/SkewedDomPreReserveBounded") {
    constexpr loia::usize kCapCeiling = loia::usize{8} << 20;

    // 1. [1 MiB ASCII string, null * 4095]: speculative pre-reserve must not extrapolate 1 MiB * 4096 to 4 GiB.
    {
        constexpr loia::usize kOneMiB = 1024u * 1024u;
        constexpr loia::usize kNulls = 4095u;
        loia::JsonArray arr;
        arr.reserve(1u + kNulls);
        arr.push_back(loia::Json(loia::String(std::string(kOneMiB, 'A').data(), kOneMiB)));
        for (loia::usize i = 0; i < kNulls; ++i) {
            arr.push_back(loia::Json(nullptr));
        }
        const loia::Json doc(loia::move(arr));

        const loia::String compact = loia::dump_json(doc);
        CHECK(compact.capacity() <= kCapCeiling);
        const loia::usize expected_compact_len = 1u + (kOneMiB + 2u) + kNulls * 5u + 1u;
        CHECK(compact.size() == expected_compact_len);
        CHECK(compact.view().starts_with("[\"AAAA"));
        CHECK(compact.view().ends_with(",null,null]"));

        const loia::String pretty = loia::dump_json(doc, loia::JsonWriteOptions{.indent = 2});
        CHECK(pretty.capacity() <= kCapCeiling);
        CHECK(pretty.view().starts_with("[\n  \"AAAA"));
        CHECK(pretty.view().ends_with(",\n  null\n]"));
    }

    // 2. [10k-elem subarray starting with 10 KiB string (+ 9999 nulls), [] * 4095].
    {
        constexpr loia::usize kTenKiB = 10u * 1024u;
        constexpr loia::usize kSubNulls = 9999u;
        constexpr loia::usize kEmptyArrs = 4095u;

        loia::JsonArray sub;
        sub.reserve(1u + kSubNulls);
        sub.push_back(loia::Json(loia::String(std::string(kTenKiB, 'B').data(), kTenKiB)));
        for (loia::usize i = 0; i < kSubNulls; ++i) {
            sub.push_back(loia::Json(nullptr));
        }

        loia::JsonArray outer;
        outer.reserve(1u + kEmptyArrs);
        outer.push_back(loia::Json(loia::move(sub)));
        for (loia::usize i = 0; i < kEmptyArrs; ++i) {
            outer.push_back(loia::Json(loia::JsonArray{}));
        }
        const loia::Json doc(loia::move(outer));

        const loia::String compact = loia::dump_json(doc);
        CHECK(compact.capacity() <= kCapCeiling);
        const loia::usize expected_sub_len = 1u + (kTenKiB + 2u) + kSubNulls * 5u + 1u;
        const loia::usize expected_compact_len = 1u + expected_sub_len + kEmptyArrs * 3u + 1u;
        CHECK(compact.size() == expected_compact_len);
        CHECK(compact.view().starts_with("[[\"BBBB"));
        CHECK(compact.view().ends_with(",[],[]]"));

        const loia::String pretty = loia::dump_json(doc, loia::JsonWriteOptions{.indent = 2});
        CHECK(pretty.capacity() <= kCapCeiling);
        CHECK(pretty.view().starts_with("[\n  [\n    \"BBBB"));
        CHECK(pretty.view().ends_with(",\n  []\n]"));
    }
}

} // namespace
