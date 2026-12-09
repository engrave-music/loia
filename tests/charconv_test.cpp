#include <charconv>

#include <cfenv>
#include <cfloat>
#include <cmath>

#include <loia/charconv.h>
#include <loia/fmt.h>
#include <loia/limits.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/utility.h>
#include <loia/vec.h>

namespace {

// Exact-size non-NUL-terminated heap buffer to catch any 1-byte over-read/over-write under ASan.
struct HeapSlice {
    loia::Vec<char> data;
    loia::usize size = 0;

    explicit HeapSlice(loia::StrView sv) : data(sv.data(), sv.data() + sv.size()), size(sv.size()) {}

    explicit HeapSlice(loia::usize n) : data(n), size(n) {}

    [[nodiscard]] loia::StrView view() const noexcept { return loia::StrView(data.data(), size); }

    [[nodiscard]] loia::Span<char> span() noexcept { return loia::Span<char>(data.data(), size); }
};

loia::u64 bits_of(loia::f64 d) noexcept { return __builtin_bit_cast(loia::u64, d); }

loia::u32 bits_of(loia::f32 f) noexcept { return __builtin_bit_cast(loia::u32, f); }

loia::u64 splitmix64(loia::u64 &state) noexcept {
    state += 0x9E3779B97F4A7C15ULL;
    loia::u64 z = state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// Independent elementary base-10 big integer for computing exact dyadic decimal strings k * 2^e.
loia::String decimal_mul_pow(loia::u64 factor, int base_mult, int count) {
    loia::Vec<int> digits;
    if (factor == 0) return "0";
    while (factor > 0) {
        digits.push_back(static_cast<int>(factor % 10));
        factor /= 10;
    }
    for (int i = 0; i < count; ++i) {
        int carry = 0;
        for (int &d : digits) {
            const int v = d * base_mult + carry;
            d = v % 10;
            carry = v / 10;
        }
        while (carry > 0) {
            digits.push_back(carry % 10);
            carry /= 10;
        }
    }
    loia::String s;
    s.reserve(digits.size());
    for (loia::usize i = digits.size(); i > 0; --i) {
        s.push_back(static_cast<char>('0' + digits[i - 1]));
    }
    return s;
}

// Computes the exact decimal expansion of factor * 2^exp2 as "<digits>e<exp10>".
loia::String exact_dyadic_decimal(loia::u64 factor, int exp2) {
    if (exp2 >= 0) {
        return decimal_mul_pow(factor, 2, exp2);
    }
    return decimal_mul_pow(factor, 5, -exp2) + "e" + loia::format("{}", exp2);
}

// --- Compile-time concept checks ---

struct DummyStruct {};

static_assert(loia::CharconvInt<loia::i8>);
static_assert(loia::CharconvInt<loia::i16>);
static_assert(loia::CharconvInt<loia::i32>);
static_assert(loia::CharconvInt<loia::i64>);
static_assert(loia::CharconvInt<loia::u8>);
static_assert(loia::CharconvInt<loia::u16>);
static_assert(loia::CharconvInt<loia::u32>);
static_assert(loia::CharconvInt<loia::u64>);
static_assert(loia::CharconvInt<short>);
static_assert(loia::CharconvInt<int>);
static_assert(loia::CharconvInt<long>);
static_assert(loia::CharconvInt<long long>);
static_assert(loia::CharconvInt<unsigned short>);
static_assert(loia::CharconvInt<unsigned int>);
static_assert(loia::CharconvInt<unsigned long>);
static_assert(loia::CharconvInt<unsigned long long>);
static_assert(loia::CharconvInt<const loia::i32>);
static_assert(loia::CharconvInt<volatile loia::u16>);

static_assert(!loia::CharconvInt<bool>);
static_assert(!loia::CharconvInt<char>);
static_assert(!loia::CharconvInt<char8_t>);
static_assert(!loia::CharconvInt<char16_t>);
static_assert(!loia::CharconvInt<char32_t>);
static_assert(!loia::CharconvInt<wchar_t>);
static_assert(!loia::CharconvInt<loia::f32>);
static_assert(!loia::CharconvInt<loia::f64>);
static_assert(!loia::CharconvInt<void *>);
static_assert(!loia::CharconvInt<int *>);
static_assert(!loia::CharconvInt<DummyStruct>);
__extension__ static_assert(!loia::CharconvInt<__int128>);
__extension__ static_assert(!loia::CharconvInt<unsigned __int128>);

static_assert(loia::CharconvFloat<loia::f32>);
static_assert(loia::CharconvFloat<loia::f64>);
static_assert(loia::CharconvFloat<const loia::f32>);
static_assert(loia::CharconvFloat<volatile loia::f64>);
static_assert(!loia::CharconvFloat<loia::i32>);
static_assert(!loia::CharconvFloat<bool>);
static_assert(!loia::CharconvFloat<DummyStruct>);

static_assert(loia::CharconvNumber<loia::i32>);
static_assert(loia::CharconvNumber<loia::u64>);
static_assert(loia::CharconvNumber<loia::f32>);
static_assert(loia::CharconvNumber<loia::f64>);
static_assert(!loia::CharconvNumber<bool>);
static_assert(!loia::CharconvNumber<char>);
static_assert(!loia::CharconvNumber<void *>);

// --- Integer parsing & formatting helpers ---

template <class T>
void check_int_type_edges() {
    constexpr T kMin = loia::Limits<T>::min();
    constexpr T kMax = loia::Limits<T>::max();

    const int radices[] = {2, 8, 10, 16, 36};
    char std_buf[128];

    auto check_val = [&](T val) {
        for (int radix : radices) {
            const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), val, radix);
            REQUIRE(stc.ec == std::errc{});
            const loia::StrView expected(std_buf, static_cast<loia::usize>(stc.ptr - std_buf));

            // Direct buffer formatting.
            char out_buf[loia::kMaxBinChars];
            const auto got = loia::to_chars(loia::Span<char>(out_buf), val, radix);
            REQUIRE(got.has_value(), "radix={}", radix);
            CHECK(*got == loia::StrView(expected.data(), expected.size()));

            // Exact-size heap buffer & 1-byte-too-small buffer under ASan.
            HeapSlice exact_buf(expected.size());
            const auto exact_got = loia::to_chars(exact_buf.span(), val, radix);
            REQUIRE(exact_got.has_value());
            CHECK(*exact_got == loia::StrView(expected.data(), expected.size()));

            HeapSlice short_buf(expected.size() - 1);
            CHECK(!loia::to_chars(short_buf.span(), val, radix).has_value());

            // append_chars parity.
            loia::StrBuf sb;
            loia::append_chars(sb, val, radix);
            CHECK(sb.view() == loia::StrView(expected.data(), expected.size()));

            // Whole-slice parse from exact-size non-NUL heap slice.
            HeapSlice in_slice(expected);
            const auto parsed = loia::from_chars<T>(in_slice.view(), radix);
            REQUIRE(parsed.has_value(), "str={} radix={}", expected, radix);
            CHECK(*parsed == val);

            // Uppercase input parity for radix > 10.
            if (radix > 10) {
                loia::String upper(expected);
                for (char &c : upper) {
                    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
                }
                HeapSlice upper_slice(upper);
                const auto parsed_upper = loia::from_chars<T>(upper_slice.view(), radix);
                REQUIRE(parsed_upper.has_value(), "str={} radix={}", upper, radix);
                CHECK(*parsed_upper == val);
            }

            // Leading zeros parity.
            loia::String padded;
            if (!expected.empty() && expected[0] == '-') {
                padded = "-000000000000000000000000000000" + loia::String(expected.substr(1));
            } else {
                padded = "000000000000000000000000000000" + loia::String(expected);
            }
            const auto parsed_padded = loia::from_chars<T>(padded, radix);
            REQUIRE(parsed_padded.has_value(), "str={} radix={}", padded, radix);
            CHECK(*parsed_padded == val);

            // Prefix parse with trailing non-digit separator.
            const loia::String with_tail = loia::String(expected) + "!";
            HeapSlice tail_slice(with_tail);
            const auto pfx = loia::from_chars_prefix<T>(tail_slice.view(), radix);
            REQUIRE(pfx.has_value());
            CHECK(pfx->value == val);
            CHECK(pfx->rest == "!");

            // Whole-slice rejects trailing separator.
            const auto whole_bad = loia::from_chars<T>(tail_slice.view(), radix);
            REQUIRE(!whole_bad.has_value());
            CHECK(whole_bad.error() == loia::ParseNumError::Invalid);
        }
    };

    check_val(T{0});
    check_val(T{1});
    check_val(kMin);
    check_val(kMax);
    if constexpr (loia::is_signed_v<T>) {
        check_val(T{-1});
        check_val(static_cast<T>(kMin + 1));
    }
    check_val(static_cast<T>(kMax - 1));

    // Overflow above max and below min.
    const loia::String over_max = (sizeof(T) == 8 && !loia::is_signed_v<T>) ? loia::String("18446744073709551616") :
                                                                              loia::format("{}", static_cast<loia::u64>(kMax) + 1ULL);
    {
        HeapSlice hs(over_max);
        auto res = loia::from_chars<T>(hs.view());
        REQUIRE(!res.has_value(), "{}", over_max);
        CHECK(res.error() == loia::ParseNumError::Overflow);

        // Whole-slice with overflow + trailing junk must return Invalid, while prefix returns Overflow.
        HeapSlice hs_junk(over_max + "xyz");
        auto whole_junk = loia::from_chars<T>(hs_junk.view());
        REQUIRE(!whole_junk.has_value());
        CHECK(whole_junk.error() == loia::ParseNumError::Invalid);

        auto pfx_over = loia::from_chars_prefix<T>(hs_junk.view());
        REQUIRE(!pfx_over.has_value());
        CHECK(pfx_over.error() == loia::ParseNumError::Overflow);
    }

    if constexpr (loia::is_signed_v<T>) {
        const loia::String below_min =
            (sizeof(T) == 8) ? loia::String("-9223372036854775809") : loia::format("{}", static_cast<loia::i64>(kMin) - 1LL);
        HeapSlice hs(below_min);
        auto res = loia::from_chars<T>(hs.view());
        REQUIRE(!res.has_value(), "{}", below_min);
        CHECK(res.error() == loia::ParseNumError::Overflow);

        // Signed "-0" -> 0.
        auto neg_zero = loia::from_chars<T>("-0");
        REQUIRE(neg_zero.has_value());
        CHECK(*neg_zero == T{0});
    } else {
        // Unsigned rejects '-' including "-0".
        for (const char *bad_u : {"-0", "-1", "-128"}) {
            auto res = loia::from_chars<T>(bad_u);
            REQUIRE(!res.has_value());
            CHECK(res.error() == loia::ParseNumError::Invalid);

            auto pfx = loia::from_chars_prefix<T>(bad_u);
            REQUIRE(!pfx.has_value());
            CHECK(pfx.error() == loia::ParseNumError::Invalid);
        }
    }
}

TEST("CharconvIntTest/AllTypesEdgesRadicesAndAsanBounds") {
    check_int_type_edges<loia::i8>();
    check_int_type_edges<loia::i16>();
    check_int_type_edges<loia::i32>();
    check_int_type_edges<loia::i64>();
    check_int_type_edges<loia::u8>();
    check_int_type_edges<loia::u16>();
    check_int_type_edges<loia::u32>();
    check_int_type_edges<loia::u64>();
}

TEST("CharconvIntTest/InvalidSyntaxAndRadices") {
    for (int bad_radix : {-10, -1, 0, 1, 37, 100}) {
        auto pi = loia::from_chars<loia::i32>("10", bad_radix);
        REQUIRE(!pi.has_value());
        CHECK(pi.error() == loia::ParseNumError::Invalid);

        auto pu = loia::from_chars<loia::u64>("10", bad_radix);
        REQUIRE(!pu.has_value());
        CHECK(pu.error() == loia::ParseNumError::Invalid);

        auto pfx = loia::from_chars_prefix<loia::i32>("10", bad_radix);
        REQUIRE(!pfx.has_value());
        CHECK(pfx.error() == loia::ParseNumError::Invalid);

        char buf[64];
        CHECK(!loia::to_chars(loia::Span<char>(buf), loia::i32{10}, bad_radix).has_value());
        CHECK(!loia::to_chars(loia::Span<char>(buf), loia::u64{10}, bad_radix).has_value());
    }

    for (const char *bad : {"", "-", "+", "+0", "+42", " 42", "42 ", "\t1", "0x10", "abc", "--1"}) {
        HeapSlice hs(bad);
        auto res = loia::from_chars<loia::i32>(hs.view());
        REQUIRE(!res.has_value(), "input={}", bad);
        CHECK(res.error() == loia::ParseNumError::Invalid);
    }

    // Empty/null buffer for to_chars must fail cleanly without touching nullptr.
    CHECK(!loia::to_chars(loia::Span<char>(), loia::i32{0}).has_value());
    CHECK(!loia::to_chars(loia::Span<char>(), loia::u64{0}).has_value());

    // Prefix on "0x10" in base 10 stops at 'x'.
    auto pfx = loia::from_chars_prefix<loia::u32>("0x10", 10);
    REQUIRE(pfx.has_value());
    CHECK(pfx->value == 0u);
    CHECK(pfx->rest == "x10");

    // Huge digit overflow with trailing junk vs without.
    auto huge_whole = loia::from_chars<loia::i32>("99999999999999999999999999999abc");
    REQUIRE(!huge_whole.has_value());
    CHECK(huge_whole.error() == loia::ParseNumError::Invalid);

    auto huge_pfx = loia::from_chars_prefix<loia::i32>("99999999999999999999999999999abc");
    REQUIRE(!huge_pfx.has_value());
    CHECK(huge_pfx.error() == loia::ParseNumError::Overflow);

    // Negative out-of-range for narrow signed type returns Overflow.
    auto neg_over = loia::from_chars<loia::i32>("-999999999999");
    REQUIRE(!neg_over.has_value());
    CHECK(neg_over.error() == loia::ParseNumError::Overflow);

    // Every radix 2..36 round-trip parity vs std::to_chars / std::from_chars.
    char std_buf[128];
    char out_buf[loia::kMaxBinChars];
    for (int radix = 2; radix <= 36; ++radix) {
        for (loia::i64 v : {loia::i64{0}, loia::i64{1}, loia::i64{-1}, loia::i64{radix}, -loia::i64{radix}, loia::i64{123456789},
                            loia::Limits<loia::i64>::min(), loia::Limits<loia::i64>::max()}) {
            const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), v, radix);
            REQUIRE(stc.ec == std::errc{});
            const loia::StrView expected(std_buf, static_cast<loia::usize>(stc.ptr - std_buf));
            const auto got = loia::to_chars(loia::Span<char>(out_buf), v, radix);
            REQUIRE(got.has_value());
            CHECK(*got == expected);
            const auto parsed = loia::from_chars<loia::i64>(*got, radix);
            REQUIRE(parsed.has_value());
            CHECK(*parsed == v);
        }
    }
}

// --- Floating-point parsing tests ---

template <class Float>
void check_parse_matches_std(loia::StrView sv) {
    HeapSlice hs(sv);
    Float std_val{};
    const auto sfc = std::from_chars(sv.data(), sv.data() + sv.size(), std_val, std::chars_format::general);
    const auto got = loia::from_chars<Float>(hs.view());

    if (sfc.ec == std::errc{} && sfc.ptr == sv.data() + sv.size()) {
        REQUIRE(got.has_value(), "input={} err={}", sv, static_cast<int>(got.error()));
        CHECK(bits_of(*got) == bits_of(std_val), "input={}", sv);
    } else if (sfc.ec == std::errc::result_out_of_range && sfc.ptr == sv.data() + sv.size()) {
        REQUIRE(!got.has_value(), "expected range error for input={}", sv);
        CHECK((got.error() == loia::ParseNumError::Overflow || got.error() == loia::ParseNumError::Underflow), "input={}", sv);
    } else {
        REQUIRE(!got.has_value(), "expected Invalid for input={}", sv);
        CHECK(got.error() == loia::ParseNumError::Invalid, "input={}", sv);
    }
}

TEST("CharconvFloatParseTest/SyntaxEdgeCasesAndPrefix") {
    for (const char *bad :
         {"",    "-",   "+",     "+1",  "+0.0", " 1.0", "1.0 ", "\n1", ".",    "-.",       ".e5",       "-.e5",  "1e",
          "1e+", "1e-", "1.2.3", "nan", "NaN",  "-nan", "inf",  "Inf", "-inf", "Infinity", "-Infinity", "0x1p0", "1e+abc"}) {
        HeapSlice hs(bad);
        auto r64 = loia::from_chars<loia::f64>(hs.view());
        REQUIRE(!r64.has_value(), "f64 bad={}", bad);
        CHECK(r64.error() == loia::ParseNumError::Invalid, "f64 bad={}", bad);

        auto r32 = loia::from_chars<loia::f32>(hs.view());
        REQUIRE(!r32.has_value(), "f32 bad={}", bad);
        CHECK(r32.error() == loia::ParseNumError::Invalid, "f32 bad={}", bad);
    }

    // Valid general-format decimal/scientific edge forms.
    for (const char *good : {"0",
                             "-0",
                             "0.0",
                             "-0.0",
                             "000.000",
                             "-000.000",
                             "0e500",
                             "-0e500",
                             "0e-500",
                             "-0e-500",
                             "0e9999999999999999999999",
                             "-0e-9999999999999999999999",
                             "007.5",
                             "-007.5",
                             "1.",
                             "-1.",
                             ".5",
                             "-.5",
                             "1.e2",
                             ".5e-2",
                             "1e+000000000000000000005",
                             "1e-000000000000000000005",
                             "1E+0",
                             "1e-0"}) {
        check_parse_matches_std<loia::f64>(good);
        check_parse_matches_std<loia::f32>(good);
    }

    // Prefix parsing stops cleanly before invalid exponent tails or trailing junk.
    struct PrefixCase {
        const char *input;
        loia::f64 val;
        const char *rest;
    };

    const PrefixCase cases[] = {
        {"1.5e", 1.5, "e"},     {"1.5e+", 1.5, "e+"},       {"1.5e-x", 1.5, "e-x"},   {"1.2.3", 1.2, ".3"},
        {"0x1p0", 0.0, "x1p0"}, {"-0.25rem", -0.25, "rem"}, {"1.e+2px", 100.0, "px"}, {".5em", 0.5, "em"},
    };
    for (const auto &c : cases) {
        HeapSlice hs(c.input);
        auto p64 = loia::from_chars_prefix<loia::f64>(hs.view());
        REQUIRE(p64.has_value(), "{}", c.input);
        CHECK(bits_of(p64->value) == bits_of(c.val), "{}", c.input);
        CHECK(p64->rest == c.rest, "{}", c.input);

        auto p32 = loia::from_chars_prefix<loia::f32>(hs.view());
        REQUIRE(p32.has_value(), "{}", c.input);
        CHECK(bits_of(p32->value) == bits_of(static_cast<loia::f32>(c.val)), "{}", c.input);
        CHECK(p32->rest == c.rest, "{}", c.input);
    }

    // Overflow/Underflow with trailing junk: whole-slice returns Invalid, prefix returns Overflow/Underflow.
    CHECK(loia::from_chars<loia::f64>("1e500abc").error() == loia::ParseNumError::Invalid);
    CHECK(loia::from_chars_prefix<loia::f64>("1e500abc").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars<loia::f64>("1e-500abc").error() == loia::ParseNumError::Invalid);
    CHECK(loia::from_chars_prefix<loia::f64>("1e-500abc").error() == loia::ParseNumError::Underflow);
    CHECK(loia::from_chars<loia::f32>("1e50abc").error() == loia::ParseNumError::Invalid);
    CHECK(loia::from_chars_prefix<loia::f32>("1e50abc").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars<loia::f32>("1e-60abc").error() == loia::ParseNumError::Invalid);
    CHECK(loia::from_chars_prefix<loia::f32>("1e-60abc").error() == loia::ParseNumError::Underflow);
}

TEST("CharconvFloatParseTest/ExactMidpointsOverflowUnderflowAndHardFallbacks") {
    // --- f64 exact boundaries ---
    CHECK(loia::from_chars<loia::f64>("1e309").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars<loia::f64>("-1e309").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars<loia::f64>("1e-400").error() == loia::ParseNumError::Underflow);
    CHECK(loia::from_chars<loia::f64>("-1e-400").error() == loia::ParseNumError::Underflow);
    {
        auto z = loia::from_chars<loia::f64>("0e-400");
        REQUIRE(z.has_value());
        CHECK(bits_of(*z) == bits_of(0.0));
        auto nz = loia::from_chars<loia::f64>("-0e-400");
        REQUIRE(nz.has_value());
        CHECK(bits_of(*nz) == bits_of(-0.0));
    }

    // Exact DBL_MAX overflow midpoint: (2^54 - 1) * 2^970 (rounds to even = +inf -> Overflow).
    const loia::String f64_over_mid = exact_dyadic_decimal((loia::u64{1} << 54) - 1ULL, 970);
    CHECK(loia::from_chars<loia::f64>(f64_over_mid).error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars<loia::f64>("-" + f64_over_mid).error() == loia::ParseNumError::Overflow);
    {
        // Subtract 1 from the last digit (still 309-digit integer) -> strictly below midpoint -> DBL_MAX.
        loia::String below = f64_over_mid;
        below.back() = static_cast<char>(below.back() - 1);
        auto got = loia::from_chars<loia::f64>(below);
        REQUIRE(got.has_value());
        CHECK(bits_of(*got) == bits_of(DBL_MAX));
    }

    // Exact f64 subnormal underflow midpoint: 2^-1075 = 5^1075 * 10^-1075 (752 digits, rounds to even = 0 -> Underflow).
    const loia::String pow5_1075 = decimal_mul_pow(1ULL, 5, 1075);
    REQUIRE(pow5_1075.size() == 752u);
    const loia::String f64_under_mid = pow5_1075 + "e-1075";
    CHECK(loia::from_chars<loia::f64>(f64_under_mid).error() == loia::ParseNumError::Underflow);
    CHECK(loia::from_chars<loia::f64>("-" + f64_under_mid).error() == loia::ParseNumError::Underflow);
    {
        // Strictly above 2^-1075 (append 1000 zeros + '1' past 752nd digit, testing sticky truncated flag) -> DBL_TRUE_MIN.
        const loia::String above =
            "0." + loia::String::repeated('0', 1075 - pow5_1075.size()) + pow5_1075 + loia::String::repeated('0', 1000) + "1";
        auto got = loia::from_chars<loia::f64>(above);
        REQUIRE(got.has_value());
        CHECK(bits_of(*got) == bits_of(DBL_TRUE_MIN));
    }

    // Hardest 768-digit f64 normal/subnormal midpoint: (2^53 - 1) * 2^-1075 (rounds to even = DBL_MIN).
    const loia::String f64_subnorm_norm_digits = decimal_mul_pow((loia::u64{1} << 53) - 1ULL, 5, 1075);
    REQUIRE(f64_subnorm_norm_digits.size() == 768u);
    {
        const loia::String exact_mid = f64_subnorm_norm_digits + "e-1075";
        auto got = loia::from_chars<loia::f64>(exact_mid);
        REQUIRE(got.has_value());
        CHECK(bits_of(*got) == bits_of(DBL_MIN));
        check_parse_matches_std<loia::f64>(exact_mid);

        // Subtract 1 from 768th digit and append 99999999999999999999 -> strictly below midpoint -> largest subnormal!
        loia::String below_digits = f64_subnorm_norm_digits;
        below_digits.back() = static_cast<char>(below_digits.back() - 1);
        const loia::String below_mid = below_digits + "." + loia::String::repeated('9', 100) + "e-1075";
        auto got_below = loia::from_chars<loia::f64>(below_mid);
        REQUIRE(got_below.has_value());
        const loia::f64 max_subnormal = __builtin_bit_cast(loia::f64, (loia::u64{1} << 52) - 1ULL);
        CHECK(bits_of(*got_below) == bits_of(max_subnormal));
        check_parse_matches_std<loia::f64>(below_mid);

        // Append 000...001 at digit 850 (past 768 and 800!) -> strictly above midpoint -> DBL_MIN!
        const loia::String above_mid = f64_subnorm_norm_digits + "." + loia::String::repeated('0', 100) + "1e-1075";
        auto got_above = loia::from_chars<loia::f64>(above_mid);
        REQUIRE(got_above.has_value());
        CHECK(bits_of(*got_above) == bits_of(DBL_MIN));
        check_parse_matches_std<loia::f64>(above_mid);
    }

    // Even-significand tie at 768 digits: (2^53 - 3) * 2^-1075 (between even (2^52-2) and odd (2^52-1)).
    // Exact midpoint rounds DOWN to even (2^52 - 2), while adding a single '1' at digit 10,000 rounds UP to (2^52 - 1)!
    {
        const loia::String tie_even_digits = decimal_mul_pow((loia::u64{1} << 53) - 3ULL, 5, 1075);
        REQUIRE(tie_even_digits.size() == 768u);
        const loia::u64 even_sub_bits = (loia::u64{1} << 52) - 2ULL;
        const loia::u64 odd_sub_bits = (loia::u64{1} << 52) - 1ULL;

        const loia::String exact_tie = tie_even_digits + "e-1075";
        auto got_tie = loia::from_chars<loia::f64>(exact_tie);
        REQUIRE(got_tie.has_value());
        CHECK(bits_of(*got_tie) == even_sub_bits);
        check_parse_matches_std<loia::f64>(exact_tie);

        const loia::String nudged_tie = tie_even_digits + "." + loia::String::repeated('0', 10000) + "1e-1075";
        auto got_nudged = loia::from_chars<loia::f64>(nudged_tie);
        REQUIRE(got_nudged.has_value());
        CHECK(bits_of(*got_nudged) == odd_sub_bits);
        check_parse_matches_std<loia::f64>(nudged_tie);
    }

    // --- f32 exact boundaries ---
    CHECK(loia::from_chars<loia::f32>("1e39").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars<loia::f32>("-1e39").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars<loia::f32>("1e-50").error() == loia::ParseNumError::Underflow);
    CHECK(loia::from_chars<loia::f32>("-1e-50").error() == loia::ParseNumError::Underflow);

    // Exact FLT_MAX overflow midpoint: (2^25 - 1) * 2^103 -> Overflow; -1 -> FLT_MAX.
    const loia::String f32_over_mid = exact_dyadic_decimal((loia::u64{1} << 25) - 1ULL, 103);
    CHECK(loia::from_chars<loia::f32>(f32_over_mid).error() == loia::ParseNumError::Overflow);
    {
        loia::String below = f32_over_mid;
        below.back() = static_cast<char>(below.back() - 1);
        auto got = loia::from_chars<loia::f32>(below);
        REQUIRE(got.has_value());
        CHECK(bits_of(*got) == bits_of(FLT_MAX));
    }

    // Exact f32 underflow midpoint: 2^-150 = 5^150 * 10^-150 (105 digits -> Underflow; +tiny -> FLT_TRUE_MIN).
    const loia::String pow5_150 = decimal_mul_pow(1ULL, 5, 150);
    CHECK(loia::from_chars<loia::f32>(pow5_150 + "e-150").error() == loia::ParseNumError::Underflow);
    {
        const loia::String above = pow5_150 + "." + loia::String::repeated('0', 50) + "1e-150";
        auto got = loia::from_chars<loia::f32>(above);
        REQUIRE(got.has_value());
        CHECK(bits_of(*got) == bits_of(FLT_TRUE_MIN));
    }

    // Exact 113-digit f32 normal/subnormal midpoint: (2^24 - 1) * 2^-150 -> FLT_MIN; slightly below -> max subnormal.
    const loia::String f32_subnorm_norm_digits = decimal_mul_pow((loia::u64{1} << 24) - 1ULL, 5, 150);
    REQUIRE(f32_subnorm_norm_digits.size() == 113u);
    {
        const loia::String exact_mid = f32_subnorm_norm_digits + "e-150";
        auto got = loia::from_chars<loia::f32>(exact_mid);
        REQUIRE(got.has_value());
        CHECK(bits_of(*got) == bits_of(FLT_MIN));
        check_parse_matches_std<loia::f32>(exact_mid);

        loia::String below_digits = f32_subnorm_norm_digits;
        below_digits.back() = static_cast<char>(below_digits.back() - 1);
        const loia::String below_mid = below_digits + ".9999999999e-150";
        auto got_below = loia::from_chars<loia::f32>(below_mid);
        REQUIRE(got_below.has_value());
        CHECK(bits_of(*got_below) == (loia::u32{1} << 23) - 1u);
        check_parse_matches_std<loia::f32>(below_mid);
    }

    // Hard Eisel-Lemire fallback ties with >19 and >50 digits (both f64 and f32).
    const char *hard_inputs[] = {
        "1.00000000000000011102230246251565404236316680908203125",          // 1 + 2^-53 exact tie -> 1.0
        "1.00000000000000011102230246251565404236316680908203125000000001", // > 1 + 2^-53 -> nextafter(1.0, 2.0)
        "1.00000000000000033306690738754696212708950042724609375",          // 1 + 3*2^-53 exact tie (odd) -> 1 + 2^-51
        "1.00000000000000033306690738754696212708950042724609374999999999", // < 1 + 3*2^-53 -> 1 + 2^-52
        "9007199254740992.5",                                               // 2^53 + 0.5 -> 2^53
        "9007199254740992.50000000000000000000000000001",                   // > 2^53 + 0.5 -> 2^53 + 2
        "9007199254740993.0",                                               // 2^53 + 1 (exact tie -> 2^53)
        "9007199254740995.0",                                               // 2^53 + 3 (exact tie -> 2^53 + 4)
        "18014398509481984.0",
        "123456789012345678901234567890123456789012345678901234567890e-60",
        "72057594037927936e-100",
        "2.22507385850720113605740979670913197593481954635164564e-308",
        "2.22507385850720138309023271733240406421921598046233183e-308",
        "1.79769313486231570814527423731704356798070567525844997e+308",
    };
    for (const char *s : hard_inputs) {
        check_parse_matches_std<loia::f64>(s);
        check_parse_matches_std<loia::f32>(s);
    }

    // 1M-zero exponent cancellation tests (non-NUL HeapSlice under ASan).
    {
        loia::String s = "0.";
        s.append_repeated('0', 1000000);
        s += "1e1000000";
        HeapSlice hs(s);
        auto r64 = loia::from_chars<loia::f64>(hs.view());
        REQUIRE(r64.has_value());
        CHECK(bits_of(*r64) == bits_of(0.1));
        auto r32 = loia::from_chars<loia::f32>(hs.view());
        REQUIRE(r32.has_value());
        CHECK(bits_of(*r32) == bits_of(0.1f));
    }
    {
        loia::String s = "-0.";
        s.append_repeated('0', 1000000);
        s += "1e1000000";
        auto r64 = loia::from_chars<loia::f64>(s);
        REQUIRE(r64.has_value());
        CHECK(bits_of(*r64) == bits_of(-0.1));
    }
    {
        loia::String s = "1";
        s.append_repeated('0', 1000000);
        s += "e-1000001";
        auto r64 = loia::from_chars<loia::f64>(s);
        REQUIRE(r64.has_value());
        CHECK(bits_of(*r64) == bits_of(0.1));
    }
    {
        loia::String s = "-0.";
        s.append_repeated('0', 1000000);
        s += "e1000000000";
        auto r64 = loia::from_chars<loia::f64>(s);
        REQUIRE(r64.has_value());
        CHECK(bits_of(*r64) == bits_of(-0.0));
    }
    {
        loia::String s = "0.";
        s.append_repeated('0', 1000000);
        s += "1e1000000000";
        CHECK(loia::from_chars<loia::f64>(s).error() == loia::ParseNumError::Overflow);
        CHECK(loia::from_chars<loia::f32>(s).error() == loia::ParseNumError::Overflow);
    }
    {
        loia::String s = "1";
        s.append_repeated('0', 1000000);
        s += "e-1000000000";
        CHECK(loia::from_chars<loia::f64>(s).error() == loia::ParseNumError::Underflow);
        CHECK(loia::from_chars<loia::f32>(s).error() == loia::ParseNumError::Underflow);
    }
}

TEST("CharconvFloatParseTest/Float32DoubleRoundingTraps") {
    // Inputs where converting string -> f64 -> static_cast<f32> produces the WRONG f32 (off by 1 ULP),
    // proving loia::from_chars<f32> performs true direct single-rounded IEEE-754 binary32 conversion.
    const auto traps = loia::Vec<loia::String>::of(
        // 1 + 2^-24 + 1e-40: f64 rounds to exact 1 + 2^-24 -> f32 tie-to-even gives 1.0f; true f32 is 1 + 2^-23!
        "1.0000000596046447753906250000000000000001", "-1.0000000596046447753906250000000000000001",
        // 1 + 3*2^-24 - 1e-40: f64 rounds to 1 + 3*2^-24 -> f32 tie-to-even rounds UP; true f32 rounds DOWN!
        "1.0000001788139343261718749999999999999999", "-1.0000001788139343261718749999999999999999",
        // Exact 2^-53 perturbation on f32 midpoints across exponents:
        exact_dyadic_decimal(((loia::u64{1} << 24) + 1ULL) * (loia::u64{1} << 29) + 1ULL, -53), // (1 + 2^-24) + 2^-53
        exact_dyadic_decimal(((loia::u64{1} << 24) + 3ULL) * (loia::u64{1} << 29) - 1ULL, -53), // (1 + 3*2^-24) - 2^-53
        exact_dyadic_decimal(((loia::u64{1} << 24) + 1ULL) * (loia::u64{1} << 29) + 1ULL, -20), // scaled normal
        exact_dyadic_decimal(((loia::u64{1} << 24) + 3ULL) * (loia::u64{1} << 29) - 1ULL, -20),
        exact_dyadic_decimal(((loia::u64{1} << 24) + 1ULL) * (loia::u64{1} << 29) + 1ULL, 30),
        exact_dyadic_decimal(((loia::u64{1} << 24) + 3ULL) * (loia::u64{1} << 29) - 1ULL, 30),
        // Subnormal f32 double-rounding traps: 3 * 2^-150 - 2^-179 (odd subnormal midpoint - epsilon)
        exact_dyadic_decimal(3ULL * (loia::u64{1} << 53) - 1ULL, -203),
        // 5 * 2^-150 + 2^-179 (even subnormal midpoint + epsilon)
        exact_dyadic_decimal(5ULL * (loia::u64{1} << 53) + 1ULL, -203),
        // FLT_MIN - 0.5*subnormal_ulp - tiny: f64 rounds to exact midpoint -> f32 rounds up to FLT_MIN; true f32 is max subnormal!
        exact_dyadic_decimal(((loia::u64{1} << 24) - 1ULL) * (loia::u64{1} << 30) - 1ULL, -180),
        // Tiny perturbation right at 2^-150 + 2^-203: f64 rounds to 2^-150 -> f32 tie-to-even gives 0.0f; true f32 is FLT_TRUE_MIN!
        exact_dyadic_decimal((loia::u64{1} << 53) + 1ULL, -203));

    for (const loia::String &s : traps) {
        loia::f64 d_std = 0.0;
        const auto fc64 = std::from_chars(s.data(), s.data() + s.size(), d_std);
        REQUIRE(fc64.ec == std::errc{}, "{}", s);

        loia::f32 f_std = 0.0f;
        const auto fc32 = std::from_chars(s.data(), s.data() + s.size(), f_std);
        REQUIRE(fc32.ec == std::errc{}, "{}", s);

        // Verify this input genuinely triggers double-rounding error via f64 -> f32!
        const loia::f32 double_rounded = static_cast<loia::f32>(d_std);
        REQUIRE(bits_of(double_rounded) != bits_of(f_std), "test input is not a real double-rounding trap: {}", s);

        // Verify loia::from_chars<f32> gets the TRUE single-rounded IEEE-754 binary32 result!
        HeapSlice hs(s);
        const auto got = loia::from_chars<loia::f32>(hs.view());
        REQUIRE(got.has_value(), "{}", s);
        CHECK(bits_of(*got) == bits_of(f_std), "double-rounding trap failed for: {}", s);
    }
}

TEST("CharconvFloatParseTest/RoundingModeIndependence", loia::test::Serial) {
    const auto inputs = loia::Vec<loia::String>::of(
        "0.1", "-0.1", "0.3", "3.14159265358979323846", "1.7976931348623157e+308", "2.2250738585072014e-308", "5e-324", "1e-323", "1e23",
        "1234567890123456789", "1.00000000000000011102230246251565404236316680908203125",
        "1.0000000000000001110223024625156540423631668090820312500001", "1.0000000596046447753906250000000000000001", "1.17549435e-38",
        "3.40282347e+38", "1.40129846e-45", decimal_mul_pow((loia::u64{1} << 53) - 1ULL, 5, 1075) + "e-1075");

    loia::Vec<loia::u64> ref64;
    loia::Vec<loia::u32> ref32;
    loia::Vec<bool> ok32;
    std::fesetround(FE_TONEAREST);
    for (const loia::String &s : inputs) {
        double d = 0.0;
        REQUIRE(std::from_chars(s.data(), s.data() + s.size(), d).ec == std::errc{}, "{}", s);
        ref64.push_back(bits_of(d));

        float f = 0.0f;
        const auto r32 = std::from_chars(s.data(), s.data() + s.size(), f);
        ok32.push_back(r32.ec == std::errc{});
        ref32.push_back(bits_of(f));
    }

    const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    loia::Defer restore_round([]() noexcept { std::fesetround(FE_TONEAREST); });

    for (int mode : modes) {
        REQUIRE(std::fesetround(mode) == 0);
        for (loia::usize i = 0; i < inputs.size(); ++i) {
            const auto g64 = loia::from_chars<loia::f64>(inputs[i]);
            REQUIRE(g64.has_value(), "mode={} input={}", mode, inputs[i]);
            CHECK(bits_of(*g64) == ref64[i], "mode={} input={}", mode, inputs[i]);

            const auto g32 = loia::from_chars<loia::f32>(inputs[i]);
            if (ok32[i]) {
                REQUIRE(g32.has_value(), "mode={} input={}", mode, inputs[i]);
                CHECK(bits_of(*g32) == ref32[i], "mode={} input={}", mode, inputs[i]);
            } else {
                CHECK(!g32.has_value(), "mode={} input={}", mode, inputs[i]);
            }
        }
    }
}

TEST("CharconvFloatFormatAndRoundTripTest/SpecialValuesAndExactBuffers") {
    char buf[loia::kMaxFloatChars];

    // f64 non-finite values.
    const loia::f64 qnan64 = loia::Limits<loia::f64>::quiet_nan();
    const loia::f64 neg_qnan64 = __builtin_bit_cast(loia::f64, bits_of(qnan64) | (loia::u64{1} << 63));
    const loia::f64 snan64 = __builtin_nans("");
    const loia::f64 inf64 = loia::Limits<loia::f64>::infinity();
    const loia::f64 ninf64 = -inf64;

    CHECK(loia::to_chars(loia::Span<char>(buf), qnan64) == loia::StrView("nan"));
    CHECK(loia::to_chars(loia::Span<char>(buf), neg_qnan64) == loia::StrView("nan"));
    CHECK(loia::to_chars(loia::Span<char>(buf), snan64) == loia::StrView("nan"));
    CHECK(loia::to_chars(loia::Span<char>(buf), inf64) == loia::StrView("inf"));
    CHECK(loia::to_chars(loia::Span<char>(buf), ninf64) == loia::StrView("-inf"));

    // f32 non-finite values.
    const loia::f32 qnan32 = loia::Limits<loia::f32>::quiet_nan();
    const loia::f32 neg_qnan32 = __builtin_bit_cast(loia::f32, bits_of(qnan32) | (loia::u32{1} << 31));
    const loia::f32 snan32 = __builtin_nansf("");
    const loia::f32 inf32 = loia::Limits<loia::f32>::infinity();
    const loia::f32 ninf32 = -inf32;

    CHECK(loia::to_chars(loia::Span<char>(buf), qnan32) == loia::StrView("nan"));
    CHECK(loia::to_chars(loia::Span<char>(buf), neg_qnan32) == loia::StrView("nan"));
    CHECK(loia::to_chars(loia::Span<char>(buf), snan32) == loia::StrView("nan"));
    CHECK(loia::to_chars(loia::Span<char>(buf), inf32) == loia::StrView("inf"));
    CHECK(loia::to_chars(loia::Span<char>(buf), ninf32) == loia::StrView("-inf"));

    // append_chars non-finite + finite.
    loia::StrBuf sb;
    loia::append_chars(sb, qnan64);
    sb.push_back(',');
    loia::append_chars(sb, inf64);
    sb.push_back(',');
    loia::append_chars(sb, ninf64);
    sb.push_back(',');
    loia::append_chars(sb, qnan32);
    sb.push_back(',');
    loia::append_chars(sb, inf32);
    sb.push_back(',');
    loia::append_chars(sb, ninf32);
    sb.push_back(',');
    loia::append_chars(sb, -0.0);
    sb.push_back(',');
    loia::append_chars(sb, -0.0f);
    CHECK(sb.view() == "nan,inf,-inf,nan,inf,-inf,-0,-0");

    // Exact-size heap buffers (len succeeds, len-1 fails, 0/nullptr fails) under ASan.
    auto check_buf_sizes_f64 = [](loia::f64 v, loia::StrView expected) {
        CHECK(!loia::to_chars(loia::Span<char>(), v).has_value());
        HeapSlice exact(expected.size());
        const auto got = loia::to_chars(exact.span(), v);
        REQUIRE(got.has_value(), "{}", loia::StrView(expected.data(), expected.size()));
        CHECK(*got == expected);

        HeapSlice too_small(expected.size() - 1);
        CHECK(!loia::to_chars(too_small.span(), v).has_value());
    };
    auto check_buf_sizes_f32 = [](loia::f32 v, loia::StrView expected) {
        CHECK(!loia::to_chars(loia::Span<char>(), v).has_value());
        HeapSlice exact(expected.size());
        const auto got = loia::to_chars(exact.span(), v);
        REQUIRE(got.has_value(), "{}", loia::StrView(expected.data(), expected.size()));
        CHECK(*got == expected);

        HeapSlice too_small(expected.size() - 1);
        CHECK(!loia::to_chars(too_small.span(), v).has_value());
    };

    check_buf_sizes_f64(0.0, "0");
    check_buf_sizes_f64(-0.0, "-0");
    check_buf_sizes_f64(qnan64, "nan");
    check_buf_sizes_f64(inf64, "inf");
    check_buf_sizes_f64(ninf64, "-inf");
    check_buf_sizes_f64(1e-4, "0.0001");
    check_buf_sizes_f64(1e-5, "1e-05");
    check_buf_sizes_f64(999999.0, "999999");
    check_buf_sizes_f64(1e6, "1e+06");
    check_buf_sizes_f64(-DBL_MAX, "-1.7976931348623157e+308");
    check_buf_sizes_f64(DBL_TRUE_MIN, "5e-324");

    check_buf_sizes_f32(0.0f, "0");
    check_buf_sizes_f32(-0.0f, "-0");
    check_buf_sizes_f32(qnan32, "nan");
    check_buf_sizes_f32(inf32, "inf");
    check_buf_sizes_f32(ninf32, "-inf");
    check_buf_sizes_f32(1e-4f, "0.0001");
    check_buf_sizes_f32(1e-5f, "1e-05");
    check_buf_sizes_f32(999999.0f, "999999");
    check_buf_sizes_f32(1e6f, "1e+06");
    check_buf_sizes_f32(-FLT_MAX, "-3.4028235e+38");
    check_buf_sizes_f32(FLT_TRUE_MIN, "1e-45");
}

TEST("CharconvFloatFormatAndRoundTripTest/F64ParityAnd50kRandom") {
    char std_buf[64];
    char out_buf[loia::kMaxFloatChars];

    auto verify_f64 = [&](loia::f64 d) {
        const auto got = loia::to_chars(loia::Span<char>(out_buf), d);
        REQUIRE(got.has_value());

        const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), d, std::chars_format::general);
        REQUIRE(stc.ec == std::errc{});
        const loia::StrView expected(std_buf, static_cast<loia::usize>(stc.ptr - std_buf));
        REQUIRE(*got == expected, "f64 bits=0x{:x} got={} expected={}", bits_of(d), loia::StrView(got->data(), got->size()),
                loia::StrView(expected.data(), expected.size()));

        const auto rt = loia::from_chars<loia::f64>(*got);
        REQUIRE(rt.has_value(), "{}", loia::StrView(got->data(), got->size()));
        REQUIRE(bits_of(*rt) == bits_of(d), "{}", loia::StrView(got->data(), got->size()));
    };

    for (loia::f64 d : {
             0.0,
             -0.0,
             1.0,
             -1.0,
             0.5,
             0.25,
             0.1 + 0.2,
             1e-5,
             std::nextafter(1e-4, 0.0),
             1e-4,
             std::nextafter(1e-4, 1.0),
             999999.0,
             999999.5,
             std::nextafter(1e6, 0.0),
             1e6,
             std::nextafter(1e6, 1e7),
             DBL_MIN,
             -DBL_MIN,
             DBL_MAX,
             -DBL_MAX,
             DBL_TRUE_MIN,
             -DBL_TRUE_MIN,
         }) {
        verify_f64(d);
    }

    // All powers of 10 (-323..308) +/- 1 ULP, both signs.
    for (int exp = -323; exp <= 308; ++exp) {
        const loia::String s = "1e" + loia::format("{}", exp);
        double p10 = 0.0;
        REQUIRE(std::from_chars(s.data(), s.data() + s.size(), p10).ec == std::errc{});
        const loia::u64 base_b = bits_of(p10);
        for (int delta = -1; delta <= 1; ++delta) {
            const loia::i64 b = static_cast<loia::i64>(base_b) + delta;
            if (b < 0 || static_cast<loia::u64>(b) >= (loia::u64{0x7FFu} << 52)) continue;
            verify_f64(__builtin_bit_cast(loia::f64, static_cast<loia::u64>(b)));
            verify_f64(__builtin_bit_cast(loia::f64, static_cast<loia::u64>(b) | (loia::u64{1} << 63)));
        }
    }

    // All powers of 2 +/- 2 ULPs, plus subnormal edges.
    for (loia::u64 e = 0; e < 0x7FFu; ++e) {
        const loia::u64 base_b = e << 52;
        for (int delta = -2; delta <= 2; ++delta) {
            const loia::i64 b = static_cast<loia::i64>(base_b) + delta;
            if (b < 0 || static_cast<loia::u64>(b) >= (loia::u64{0x7FFu} << 52)) continue;
            verify_f64(__builtin_bit_cast(loia::f64, static_cast<loia::u64>(b)));
            verify_f64(__builtin_bit_cast(loia::f64, static_cast<loia::u64>(b) | (loia::u64{1} << 63)));
        }
    }
    for (loia::u64 sub = 1; sub <= 128; ++sub) {
        verify_f64(__builtin_bit_cast(loia::f64, sub));
        verify_f64(__builtin_bit_cast(loia::f64, sub | (loia::u64{1} << 63)));
        verify_f64(__builtin_bit_cast(loia::f64, (loia::u64{1} << 52) - sub));
    }

    // 50,000 deterministic random finite f64 round-trips & to_chars parity.
    loia::u64 rng = 0x123456789ABCDEF0ULL;
    for (int i = 0; i < 50000; ++i) {
        loia::u64 bits = splitmix64(rng);
        if (((bits >> 52) & 0x7FFULL) == 0x7FFULL) {
            bits ^= (loia::u64{1} << 52);
        }
        verify_f64(__builtin_bit_cast(loia::f64, bits));
    }
}

TEST("CharconvFloatFormatAndRoundTripTest/F32ParityAnd50kRandom") {
    char std_buf[64];
    char out_buf[loia::kMaxFloatChars];

    auto verify_f32 = [&](loia::f32 f) {
        const auto got = loia::to_chars(loia::Span<char>(out_buf), f);
        REQUIRE(got.has_value());

        const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), f, std::chars_format::general);
        REQUIRE(stc.ec == std::errc{});
        const loia::StrView expected(std_buf, static_cast<loia::usize>(stc.ptr - std_buf));
        REQUIRE(*got == expected, "f32 bits=0x{:x} got={} expected={}", bits_of(f), loia::StrView(got->data(), got->size()),
                loia::StrView(expected.data(), expected.size()));

        const auto rt = loia::from_chars<loia::f32>(*got);
        REQUIRE(rt.has_value(), "{}", loia::StrView(got->data(), got->size()));
        REQUIRE(bits_of(*rt) == bits_of(f), "{}", loia::StrView(got->data(), got->size()));
    };

    for (loia::f32 f : {
             0.0f,
             -0.0f,
             1.0f,
             -1.0f,
             0.5f,
             0.25f,
             0.1f + 0.2f,
             1e-5f,
             std::nextafter(1e-4f, 0.0f),
             1e-4f,
             std::nextafter(1e-4f, 1.0f),
             999999.0f,
             999999.5f,
             std::nextafter(1e6f, 0.0f),
             1e6f,
             std::nextafter(1e6f, 1e7f),
             FLT_MIN,
             -FLT_MIN,
             FLT_MAX,
             -FLT_MAX,
             FLT_TRUE_MIN,
             -FLT_TRUE_MIN,
         }) {
        verify_f32(f);
    }

    // All powers of 10 (-45..38) +/- 2 ULPs, both signs.
    for (int exp = -45; exp <= 38; ++exp) {
        const loia::String s = "1e" + loia::format("{}", exp);
        float p10 = 0.0f;
        REQUIRE(std::from_chars(s.data(), s.data() + s.size(), p10).ec == std::errc{});
        const loia::u32 base_b = bits_of(p10);
        for (int delta = -2; delta <= 2; ++delta) {
            const loia::i64 b = static_cast<loia::i64>(base_b) + delta;
            if (b < 0 || static_cast<loia::u64>(b) >= (loia::u64{0xFFu} << 23)) continue;
            verify_f32(__builtin_bit_cast(loia::f32, static_cast<loia::u32>(b)));
            verify_f32(__builtin_bit_cast(loia::f32, static_cast<loia::u32>(b) | (loia::u32{1} << 31)));
        }
    }

    // All powers of 2 (0..254) +/- 4 ULPs, plus subnormal edges.
    for (loia::u32 e = 0; e < 0xFFu; ++e) {
        const loia::u32 base_b = e << 23;
        for (int delta = -4; delta <= 4; ++delta) {
            const loia::i64 b = static_cast<loia::i64>(base_b) + delta;
            if (b < 0 || static_cast<loia::u64>(b) >= (loia::u64{0xFFu} << 23)) continue;
            verify_f32(__builtin_bit_cast(loia::f32, static_cast<loia::u32>(b)));
            verify_f32(__builtin_bit_cast(loia::f32, static_cast<loia::u32>(b) | (loia::u32{1} << 31)));
        }
    }
    for (loia::u32 sub = 1; sub <= 256; ++sub) {
        verify_f32(__builtin_bit_cast(loia::f32, sub));
        verify_f32(__builtin_bit_cast(loia::f32, sub | (loia::u32{1} << 31)));
        verify_f32(__builtin_bit_cast(loia::f32, (loia::u32{1} << 23) - sub));
    }

    // 50,000 deterministic random finite f32 round-trips & to_chars parity.
    loia::u64 rng = 0xFEDCBA9876543210ULL;
    for (int i = 0; i < 50000; ++i) {
        loia::u32 bits = static_cast<loia::u32>(splitmix64(rng));
        if (((bits >> 23) & 0xFFu) == 0xFFu) {
            bits ^= (loia::u32{1} << 23);
        }
        verify_f32(__builtin_bit_cast(loia::f32, bits));
    }
}

TEST("CharconvFloatParseTest/RandomDecimalStrings50kParity") {
    loia::u64 rng = 0xCAFEBABE13572468ULL;
    for (int i = 0; i < 50000; ++i) {
        const loia::u64 r1 = splitmix64(rng);
        const loia::u64 r2 = splitmix64(rng);
        const bool neg = (r1 & 1ULL) != 0;
        const int num_digits = 1 + static_cast<int>((r1 >> 1) % 24ULL);
        const int dot_pos = static_cast<int>((r1 >> 8) % static_cast<loia::u64>(num_digits + 1));

        loia::String s;
        if (neg) s.push_back('-');
        loia::u64 dsrc = r2;
        for (int j = 0; j < num_digits; ++j) {
            if (j == dot_pos) s.push_back('.');
            if (j == 12) dsrc = splitmix64(rng);
            s.push_back(static_cast<char>('0' + (dsrc % 10ULL)));
            dsrc /= 10ULL;
        }
        if ((r1 & 2ULL) != 0) {
            // Half in f32 range, half in f64 range.
            const int exp_span = (i & 1) ? 90 : 650;
            const int exp_val = static_cast<int>((splitmix64(rng) % static_cast<loia::u64>(exp_span))) - (exp_span / 2);
            s.push_back((r1 & 4ULL) ? 'E' : 'e');
            if (exp_val >= 0 && (r1 & 8ULL) != 0) s.push_back('+');
            s += loia::format("{}", exp_val);
        }
        check_parse_matches_std<loia::f64>(s);
        check_parse_matches_std<loia::f32>(s);
    }
}

TEST("CharconvApiTest/CvQualifiedTypeArgumentsReturnUnqualified") {
    auto a = loia::from_chars<const loia::i32>("42");
    static_assert(loia::SameAs<decltype(a), loia::Expected<loia::i32, loia::ParseNumError>>);
    REQUIRE(a.has_value());
    CHECK(*a == 42);

    auto b = loia::from_chars<volatile loia::u16>("65535");
    static_assert(loia::SameAs<decltype(b), loia::Expected<loia::u16, loia::ParseNumError>>);
    REQUIRE(b.has_value());
    CHECK(*b == 65535u);

    auto c = loia::from_chars_prefix<const loia::f32>("1.5px");
    static_assert(loia::SameAs<decltype(c), loia::Expected<loia::Parsed<loia::f32>, loia::ParseNumError>>);
    REQUIRE(c.has_value());
    CHECK(c->value == 1.5f);
    CHECK(c->rest == "px");

    auto d = loia::from_chars_prefix<volatile loia::f64>("-2.25!");
    static_assert(loia::SameAs<decltype(d), loia::Expected<loia::Parsed<loia::f64>, loia::ParseNumError>>);
    REQUIRE(d.has_value());
    CHECK(d->value == -2.25);
    CHECK(d->rest == "!");
}

// --- Formatted float (Fixed / Scientific / General + precision) differential tests ---

std::chars_format to_std_fmt(loia::FloatFormat fmt) noexcept {
    switch (fmt) {
        case loia::FloatFormat::Fixed: return std::chars_format::fixed;
        case loia::FloatFormat::Scientific: return std::chars_format::scientific;
        case loia::FloatFormat::General: return std::chars_format::general;
    }
    return std::chars_format::general;
}

template <class Float>
void check_formatted_matches_std(Float val, loia::FloatFormat fmt, int prec, bool check_asan_bounds = false) {
    char std_buf[2048];
    char out_buf[2048];
    const auto stc = std::to_chars(std_buf, std_buf + sizeof(std_buf), val, to_std_fmt(fmt), prec);
    REQUIRE(stc.ec == std::errc{}, "std::to_chars failed, prec={}", prec);
    const loia::StrView expected(std_buf, static_cast<loia::usize>(stc.ptr - std_buf));

    const auto got = loia::to_chars(loia::Span<char>(out_buf), val, fmt, prec);
    REQUIRE(got.has_value(), "prec={} fmt={}", prec, static_cast<int>(fmt));
    REQUIRE(*got == expected, "bits=0x{:x} fmt={} prec={} got={} expected={}", bits_of(val), static_cast<int>(fmt), prec,
            loia::StrView(got->data(), got->size()), loia::StrView(expected.data(), expected.size()));

    if (check_asan_bounds) {
        HeapSlice exact(expected.size());
        const auto eg = loia::to_chars(exact.span(), val, fmt, prec);
        REQUIRE(eg.has_value());
        CHECK(*eg == expected);

        HeapSlice too_small(expected.size() - 1);
        CHECK(!loia::to_chars(too_small.span(), val, fmt, prec).has_value());

        loia::StrBuf sb;
        loia::append_chars(sb, val, fmt, prec);
        CHECK(sb.view() == expected);
    }
}

TEST("CharconvFloatFormattedTest/SpecialValuesNegativePrecisionAndAsanBounds") {
    char buf[64];
    const loia::FloatFormat fmts[] = {loia::FloatFormat::General, loia::FloatFormat::Fixed, loia::FloatFormat::Scientific};

    const loia::f64 qnan64 = loia::Limits<loia::f64>::quiet_nan();
    const loia::f64 neg_qnan64 = __builtin_bit_cast(loia::f64, bits_of(qnan64) | (loia::u64{1} << 63));
    const loia::f64 inf64 = loia::Limits<loia::f64>::infinity();
    const loia::f64 ninf64 = -inf64;

    const loia::f32 qnan32 = loia::Limits<loia::f32>::quiet_nan();
    const loia::f32 inf32 = loia::Limits<loia::f32>::infinity();
    const loia::f32 ninf32 = -inf32;

    for (loia::FloatFormat fmt : fmts) {
        // Negative precision returns nullopt cleanly.
        CHECK(!loia::to_chars(loia::Span<char>(buf), 1.5, fmt, -1).has_value());
        CHECK(!loia::to_chars(loia::Span<char>(buf), 1.5f, fmt, -10).has_value());
        CHECK(!loia::to_chars(loia::Span<char>(), 0.0, fmt, 0).has_value());

        for (int prec : {0, 1, 6}) {
            CHECK(loia::to_chars(loia::Span<char>(buf), qnan64, fmt, prec) == loia::StrView("nan"));
            CHECK(loia::to_chars(loia::Span<char>(buf), neg_qnan64, fmt, prec) == loia::StrView("nan"));
            CHECK(loia::to_chars(loia::Span<char>(buf), inf64, fmt, prec) == loia::StrView("inf"));
            CHECK(loia::to_chars(loia::Span<char>(buf), ninf64, fmt, prec) == loia::StrView("-inf"));
            CHECK(loia::to_chars(loia::Span<char>(buf), qnan32, fmt, prec) == loia::StrView("nan"));
            CHECK(loia::to_chars(loia::Span<char>(buf), inf32, fmt, prec) == loia::StrView("inf"));
            CHECK(loia::to_chars(loia::Span<char>(buf), ninf32, fmt, prec) == loia::StrView("-inf"));

            loia::StrBuf sb;
            loia::append_chars(sb, qnan64, fmt, prec);
            sb.push_back(',');
            loia::append_chars(sb, inf64, fmt, prec);
            sb.push_back(',');
            loia::append_chars(sb, ninf64, fmt, prec);
            CHECK(sb.view() == "nan,inf,-inf");
        }

        // Exact buffer sizing on zeros (positive and negative) across precisions 0..20.
        for (int prec = 0; prec <= 20; ++prec) {
            check_formatted_matches_std<loia::f64>(0.0, fmt, prec, prec <= 4);
            check_formatted_matches_std<loia::f64>(-0.0, fmt, prec, prec <= 4);
            check_formatted_matches_std<loia::f32>(0.0f, fmt, prec, prec <= 4);
            check_formatted_matches_std<loia::f32>(-0.0f, fmt, prec, prec <= 4);
        }
    }
}

TEST("CharconvFloatFormattedTest/HalfToEvenTiesExtremesAndHighPrecision") {
    char buf[64];
    // Independent hand-computed round-half-to-even assertions.
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.5, loia::FloatFormat::Fixed, 0) == loia::StrView("0"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 1.5, loia::FloatFormat::Fixed, 0) == loia::StrView("2"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 2.5, loia::FloatFormat::Fixed, 0) == loia::StrView("2"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 3.5, loia::FloatFormat::Fixed, 0) == loia::StrView("4"));
    CHECK(loia::to_chars(loia::Span<char>(buf), -0.5, loia::FloatFormat::Fixed, 0) == loia::StrView("-0"));
    CHECK(loia::to_chars(loia::Span<char>(buf), -1.5, loia::FloatFormat::Fixed, 0) == loia::StrView("-2"));
    CHECK(loia::to_chars(loia::Span<char>(buf), -2.5, loia::FloatFormat::Fixed, 0) == loia::StrView("-2"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.125, loia::FloatFormat::Fixed, 2) == loia::StrView("0.12"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.375, loia::FloatFormat::Fixed, 2) == loia::StrView("0.38"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.625, loia::FloatFormat::Fixed, 2) == loia::StrView("0.62"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.875, loia::FloatFormat::Fixed, 2) == loia::StrView("0.88"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.25, loia::FloatFormat::Fixed, 1) == loia::StrView("0.2"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.75, loia::FloatFormat::Fixed, 1) == loia::StrView("0.8"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 1.25, loia::FloatFormat::Fixed, 1) == loia::StrView("1.2"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 1.75, loia::FloatFormat::Fixed, 1) == loia::StrView("1.8"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 1.5, loia::FloatFormat::Scientific, 0) == loia::StrView("2e+00"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 2.5, loia::FloatFormat::Scientific, 0) == loia::StrView("2e+00"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 9.5, loia::FloatFormat::Scientific, 0) == loia::StrView("1e+01"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.0001, loia::FloatFormat::General, 4) == loia::StrView("0.0001"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.000099999, loia::FloatFormat::General, 4) == loia::StrView("0.0001"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 0.00009, loia::FloatFormat::General, 4) == loia::StrView("9e-05"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 9999.0, loia::FloatFormat::General, 4) == loia::StrView("9999"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 9999.9, loia::FloatFormat::General, 4) == loia::StrView("1e+04"));
    CHECK(loia::to_chars(loia::Span<char>(buf), 10000.0, loia::FloatFormat::General, 4) == loia::StrView("1e+04"));

    const loia::f64 interesting_f64[] = {
        0.0,
        -0.0,
        0.5,
        1.5,
        2.5,
        3.5,
        -2.5,
        0.125,
        0.25,
        0.375,
        0.625,
        0.75,
        0.0625,
        0.1875,
        0.03125,
        0.00390625,
        1.005,
        1.25,
        9.995,
        99.95,
        999.95,
        9999.95,
        0.0000999999,
        0.0001,
        0.00009,
        1e-4,
        1e-5,
        1e6,
        999999.5,
        0.1,
        0.3,
        1.0 / 3.0,
        3.141592653589793,
        std::nextafter(1.0, 2.0),
        std::nextafter(1.0, 0.0),
        DBL_MIN,
        -DBL_MIN,
        std::nextafter(DBL_MIN, 0.0),
        DBL_MAX,
        -DBL_MAX,
        DBL_TRUE_MIN,
        -DBL_TRUE_MIN,
        __builtin_bit_cast(loia::f64, (loia::u64{1} << 52) - 1ULL),
    };

    const loia::FloatFormat fmts[] = {loia::FloatFormat::Fixed, loia::FloatFormat::Scientific, loia::FloatFormat::General};
    for (loia::f64 v : interesting_f64) {
        for (loia::FloatFormat fmt : fmts) {
            for (int prec = 0; prec <= 20; ++prec) {
                const bool check_bounds = (prec == 0 || prec == 2 || prec == 6 || prec == 20);
                check_formatted_matches_std<loia::f64>(v, fmt, prec, check_bounds);
            }
        }
    }

    // High-precision checks (beyond 128-bit fast path into exact base-10^9 BigDec).
    for (loia::f64 v : {0.1, 1.0 / 3.0, -9.995, DBL_MIN, DBL_MAX, DBL_TRUE_MIN}) {
        for (loia::FloatFormat fmt : fmts) {
            for (int prec : {25, 40, 80, 350}) {
                check_formatted_matches_std<loia::f64>(v, fmt, prec, prec == 80);
            }
        }
    }

    // f32 ties and extremes across prec = 0..20.
    const loia::f32 interesting_f32[] = {
        0.0f,   -0.0f, 0.5f,  1.5f, 2.5f,    0.125f,   0.25f,   1.005f,   1.25f,        9.995f,
        99.95f, 1e-4f, 1e-5f, 1e6f, FLT_MIN, -FLT_MIN, FLT_MAX, -FLT_MAX, FLT_TRUE_MIN, -FLT_TRUE_MIN,
    };
    for (loia::f32 v : interesting_f32) {
        for (loia::FloatFormat fmt : fmts) {
            for (int prec = 0; prec <= 20; ++prec) {
                check_formatted_matches_std<loia::f32>(v, fmt, prec, prec == 0 || prec == 6);
            }
        }
    }
}

TEST("CharconvFloatFormattedTest/RandomF64AndF32DifferentialParity") {
    const loia::FloatFormat fmts[] = {loia::FloatFormat::Fixed, loia::FloatFormat::Scientific, loia::FloatFormat::General};

    // Powers of 10 across [-323, +308] +/- 1 ULP.
    for (int exp = -323; exp <= 308; ++exp) {
        const loia::String s = "1e" + loia::format("{}", exp);
        double p10 = 0.0;
        REQUIRE(std::from_chars(s.data(), s.data() + s.size(), p10).ec == std::errc{});
        const loia::u64 base_b = bits_of(p10);
        const int prec = (exp < 0 ? -exp : exp) % 21;
        for (int delta = -1; delta <= 1; ++delta) {
            const loia::i64 b = static_cast<loia::i64>(base_b) + delta;
            if (b < 0 || static_cast<loia::u64>(b) >= (loia::u64{0x7FFu} << 52)) continue;
            const loia::f64 v = __builtin_bit_cast(loia::f64, static_cast<loia::u64>(b));
            for (loia::FloatFormat fmt : fmts) {
                check_formatted_matches_std<loia::f64>(v, fmt, prec);
            }
        }
    }

    // 5,000 deterministic pseudo-random finite f64 across the full exponent range [-324, +308]
    // (half full-range random bit patterns, half focused around [-30, +30] binary exponents to heavily stress 128-bit fast path).
    loia::u64 rng = 0x55AA12349876FEDCULL;
    for (int i = 0; i < 5000; ++i) {
        loia::u64 bits = splitmix64(rng);
        if ((i & 1) == 0) {
            if (((bits >> 52) & 0x7FFULL) == 0x7FFULL) {
                bits ^= (loia::u64{1} << 52);
            }
        } else {
            const loia::u64 sign = bits & (loia::u64{1} << 63);
            const loia::u64 exp = static_cast<loia::u64>(1023 - 30 + static_cast<int>((bits >> 52) % 61ULL));
            const loia::u64 mant = bits & ((loia::u64{1} << 52) - 1ULL);
            bits = sign | (exp << 52) | mant;
        }
        const loia::f64 v = __builtin_bit_cast(loia::f64, bits);
        const int prec = static_cast<int>(splitmix64(rng) % 21ULL);
        for (loia::FloatFormat fmt : fmts) {
            check_formatted_matches_std<loia::f64>(v, fmt, prec);
        }
    }

    // 2,000 deterministic pseudo-random finite f32 across [-45, +38].
    for (int i = 0; i < 2000; ++i) {
        loia::u32 bits = static_cast<loia::u32>(splitmix64(rng));
        if (((bits >> 23) & 0xFFu) == 0xFFu) {
            bits ^= (loia::u32{1} << 23);
        }
        const loia::f32 v = __builtin_bit_cast(loia::f32, bits);
        const int prec = static_cast<int>(splitmix64(rng) % 16ULL);
        for (loia::FloatFormat fmt : fmts) {
            check_formatted_matches_std<loia::f32>(v, fmt, prec);
        }
    }
}

// --- C99 hexadecimal floating-point parsing tests ---

template <class Float>
void check_hex_parse_matches_std(loia::StrView sv) {
    HeapSlice hs(sv);
    Float std_val{};
    const auto sfc = std::from_chars(sv.data(), sv.data() + sv.size(), std_val, std::chars_format::hex);
    const auto got = loia::from_chars_hex<Float>(hs.view());

    if (sfc.ec == std::errc{} && sfc.ptr == sv.data() + sv.size()) {
        REQUIRE(got.has_value(), "hex input={} err={}", sv, static_cast<int>(got.error()));
        CHECK(bits_of(*got) == bits_of(std_val), "hex input={}", sv);
    } else if (sfc.ec == std::errc::result_out_of_range && sfc.ptr == sv.data() + sv.size()) {
        REQUIRE(!got.has_value(), "expected range error for hex input={}", sv);
        CHECK((got.error() == loia::ParseNumError::Overflow || got.error() == loia::ParseNumError::Underflow), "hex input={}", sv);
    } else {
        REQUIRE(!got.has_value(), "expected Invalid for hex input={}", sv);
        CHECK(got.error() == loia::ParseNumError::Invalid, "hex input={}", sv);
    }
}

TEST("CharconvHexFloatParseTest/SyntaxEdgeCasesAndPrefix") {
    for (const char *bad :
         {"",    "-",     "+",   "+1",  "+1p0", " 1p0", "1p0 ", "\n1",  ".",        "-.",        ".p0",   "-.p0",  "1p",     "1p+",
          "1p-", "1.2.3", "nan", "NaN", "-nan", "inf",  "Inf",  "-inf", "Infinity", "-Infinity", "0x1p0", "0X1p0", "1p+abc", "g"}) {
        HeapSlice hs(bad);
        auto r64 = loia::from_chars_hex<loia::f64>(hs.view());
        REQUIRE(!r64.has_value(), "f64 bad={}", bad);
        CHECK(r64.error() == loia::ParseNumError::Invalid, "f64 bad={}", bad);

        auto r32 = loia::from_chars_hex<loia::f32>(hs.view());
        REQUIRE(!r32.has_value(), "f32 bad={}", bad);
        CHECK(r32.error() == loia::ParseNumError::Invalid, "f32 bad={}", bad);
    }

    for (const char *good : {"0",
                             "-0",
                             "0.0",
                             "-0.0",
                             "000.000",
                             "-000.000",
                             "0p5000",
                             "-0p5000",
                             "0p-5000",
                             "-0p-5000",
                             "0p9999999999999999999999",
                             "-0.0p-9999999999999999999999",
                             "1",
                             "-1",
                             "a",
                             "A",
                             "ff",
                             "FF",
                             "007.8",
                             "-007.8",
                             "1.",
                             "-1.",
                             ".8",
                             "-.8",
                             ".08",
                             "1.p2",
                             "1.P+2",
                             ".8p-2",
                             "1.8p+000000000000000000005",
                             "1.8p-000000000000000000005",
                             "1P+0",
                             "1p-0",
                             "1a.bcP-3",
                             "1A.BCp+3"}) {
        check_hex_parse_matches_std<loia::f64>(good);
        check_hex_parse_matches_std<loia::f32>(good);
    }

    struct PrefixCase {
        const char *input;
        loia::f64 val;
        const char *rest;
    };

    const PrefixCase cases[] = {
        {"1.8p", 1.5, "p"},       {"1.8p+", 1.5, "p+"},      {"1.8p-x", 1.5, "p-x"}, {"1.2.3", 1.125, ".3"},
        {"0x1p0", 0.0, "x1p0"},   {"-0.4rem", -0.25, "rem"}, {"1.p+2px", 4.0, "px"}, {".8rem", 0.5, "rem"},
        {".8em", 0.5546875, "m"}, {"1.8P-1z", 0.75, "z"},    {"0p+9999g", 0.0, "g"},
    };
    for (const auto &c : cases) {
        HeapSlice hs(c.input);
        auto p64 = loia::from_chars_hex_prefix<loia::f64>(hs.view());
        REQUIRE(p64.has_value(), "{}", c.input);
        CHECK(bits_of(p64->value) == bits_of(c.val), "{}", c.input);
        CHECK(p64->rest == c.rest, "{}", c.input);

        auto p32 = loia::from_chars_hex_prefix<loia::f32>(hs.view());
        REQUIRE(p32.has_value(), "{}", c.input);
        CHECK(bits_of(p32->value) == bits_of(static_cast<loia::f32>(c.val)), "{}", c.input);
        CHECK(p32->rest == c.rest, "{}", c.input);
    }

    // Overflow/Underflow with trailing junk: whole-slice returns Invalid, prefix returns Overflow/Underflow.
    CHECK(loia::from_chars_hex<loia::f64>("1p2000xyz").error() == loia::ParseNumError::Invalid);
    CHECK(loia::from_chars_hex_prefix<loia::f64>("1p2000xyz").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars_hex<loia::f64>("1p-2000xyz").error() == loia::ParseNumError::Invalid);
    CHECK(loia::from_chars_hex_prefix<loia::f64>("1p-2000xyz").error() == loia::ParseNumError::Underflow);
    CHECK(loia::from_chars_hex<loia::f32>("1p200xyz").error() == loia::ParseNumError::Invalid);
    CHECK(loia::from_chars_hex_prefix<loia::f32>("1p200xyz").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars_hex<loia::f32>("1p-200xyz").error() == loia::ParseNumError::Invalid);
    CHECK(loia::from_chars_hex_prefix<loia::f32>("1p-200xyz").error() == loia::ParseNumError::Underflow);

    // Cv-qualified type arguments return unqualified types.
    auto cv64 = loia::from_chars_hex<const loia::f64>("1.8p+1");
    static_assert(loia::SameAs<decltype(cv64), loia::Expected<loia::f64, loia::ParseNumError>>);
    REQUIRE(cv64.has_value());
    CHECK(*cv64 == 3.0);

    auto cv32 = loia::from_chars_hex_prefix<volatile loia::f32>("1.4p+2!");
    static_assert(loia::SameAs<decltype(cv32), loia::Expected<loia::Parsed<loia::f32>, loia::ParseNumError>>);
    REQUIRE(cv32.has_value());
    CHECK(cv32->value == 5.0f);
    CHECK(cv32->rest == "!");
}

TEST("CharconvHexFloatParseTest/ExactRoundingSubnormalsOverflowUnderflowAndStickyBits", loia::test::Serial) {
    // --- f64 exact boundaries ---
    CHECK(loia::from_chars_hex<loia::f64>("1p1024").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars_hex<loia::f64>("-1p1024").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars_hex<loia::f64>("1.fffffffffffff8p+1023").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars_hex<loia::f64>("-1.fffffffffffff8p+1023").error() == loia::ParseNumError::Overflow);
    {
        auto below = loia::from_chars_hex<loia::f64>("1.fffffffffffff7ffffffffffffffffffffp+1023");
        REQUIRE(below.has_value());
        CHECK(bits_of(*below) == bits_of(DBL_MAX));

        auto neg_below = loia::from_chars_hex<loia::f64>("-1.fffffffffffff7ffffffffffffffffffffp+1023");
        REQUIRE(neg_below.has_value());
        CHECK(bits_of(*neg_below) == bits_of(-DBL_MAX));
    }

    // f64 underflow midpoint: 2^-1075 rounds to even (0 -> Underflow); +sticky -> DBL_TRUE_MIN.
    CHECK(loia::from_chars_hex<loia::f64>("1p-1075").error() == loia::ParseNumError::Underflow);
    CHECK(loia::from_chars_hex<loia::f64>("-1p-1075").error() == loia::ParseNumError::Underflow);
    CHECK(loia::from_chars_hex<loia::f64>("1p-1076").error() == loia::ParseNumError::Underflow);
    {
        // Sticky bit far past 64 bits (20 hex zeros + 1 = bit -84 below MSB).
        auto above = loia::from_chars_hex<loia::f64>("1.000000000000000000001p-1075");
        REQUIRE(above.has_value());
        CHECK(bits_of(*above) == bits_of(DBL_TRUE_MIN));

        auto neg_above = loia::from_chars_hex<loia::f64>("-1.000000000000000000001p-1075");
        REQUIRE(neg_above.has_value());
        CHECK(bits_of(*neg_above) == bits_of(-DBL_TRUE_MIN));

        // Exact DBL_TRUE_MIN.
        auto tmin = loia::from_chars_hex<loia::f64>("1p-1074");
        REQUIRE(tmin.has_value());
        CHECK(bits_of(*tmin) == bits_of(DBL_TRUE_MIN));

        // Subnormal -> normal carry at DBL_MIN midpoint: (2^53 - 1) * 2^-1075 = 1.ffffffffffffe * 2^-1023 + 2^-1075 = 0.fffffffffffff8p-1022.
        auto to_min_norm = loia::from_chars_hex<loia::f64>("0.fffffffffffff8p-1022");
        REQUIRE(to_min_norm.has_value());
        CHECK(bits_of(*to_min_norm) == bits_of(DBL_MIN));

        auto below_min_norm = loia::from_chars_hex<loia::f64>("0.fffffffffffff7ffffffffffffffffffffp-1022");
        REQUIRE(below_min_norm.has_value());
        CHECK(bits_of(*below_min_norm) == (loia::u64{1} << 52) - 1ULL);
    }

    // f64 tie-to-even with sticky bits beyond 53 bits and beyond 64 bits (including split nibble at bit 61/62/63).
    {
        // 1 + 2^-53 exact tie (even LSB 0) -> 1.0; +tiny sticky beyond 64 bits -> nextafter(1.0, 2.0).
        auto even_tie = loia::from_chars_hex<loia::f64>("1.00000000000008p0");
        REQUIRE(even_tie.has_value());
        CHECK(bits_of(*even_tie) == bits_of(1.0));

        auto even_plus_sticky = loia::from_chars_hex<loia::f64>("1.00000000000008000000000000000000001p0");
        REQUIRE(even_plus_sticky.has_value());
        CHECK(bits_of(*even_plus_sticky) == bits_of(std::nextafter(1.0, 2.0)));

        // Split nibble at bit 61..64 (leading digit width 1 -> 1 + 15*4 = 61 bits, 16th frac digit straddles bit 64):
        // '1' (1 bit) + 12*'0' (48 bits) + '0' (4 bits -> 53 bits) + '8' (4 bits -> 57 bits) + '0' (4 bits -> 61 bits) + '1' (bits 62..65, lowest bit dropped into sticky!).
        auto split_nibble_1 = loia::from_chars_hex<loia::f64>("1.0000000000000801p0");
        REQUIRE(split_nibble_1.has_value());
        CHECK(bits_of(*split_nibble_1) == bits_of(std::nextafter(1.0, 2.0)));

        // Leading digit width 2 ('2'): 2 + 15*4 = 62 bits -> straddles by 2 bits.
        auto split_nibble_2 = loia::from_chars_hex<loia::f64>("2.0000000000001001p-1");
        REQUIRE(split_nibble_2.has_value());
        CHECK(bits_of(*split_nibble_2) == bits_of(std::nextafter(1.0, 2.0)));

        // Leading digit width 3 ('4'): 3 + 15*4 = 63 bits -> straddles by 3 bits.
        auto split_nibble_3 = loia::from_chars_hex<loia::f64>("4.0000000000002001p-2");
        REQUIRE(split_nibble_3.has_value());
        CHECK(bits_of(*split_nibble_3) == bits_of(std::nextafter(1.0, 2.0)));

        // 1 + 3*2^-53 exact tie (odd LSB 1) -> rounds up to 1 + 2^-51.
        auto odd_tie = loia::from_chars_hex<loia::f64>("1.00000000000018p0");
        REQUIRE(odd_tie.has_value());
        CHECK(bits_of(*odd_tie) == bits_of(1.0) + 2ULL);
    }

    // --- f32 exact boundaries and direct single-rounding (no f64 double-rounding) ---
    CHECK(loia::from_chars_hex<loia::f32>("1p128").error() == loia::ParseNumError::Overflow);
    CHECK(loia::from_chars_hex<loia::f32>("1.ffffffp+127").error() == loia::ParseNumError::Overflow);
    {
        auto below32 = loia::from_chars_hex<loia::f32>("1.fffffeffffffffffffffffp+127");
        REQUIRE(below32.has_value());
        CHECK(bits_of(*below32) == bits_of(FLT_MAX));
    }
    CHECK(loia::from_chars_hex<loia::f32>("1p-150").error() == loia::ParseNumError::Underflow);
    {
        auto above32 = loia::from_chars_hex<loia::f32>("1.000000000000000000001p-150");
        REQUIRE(above32.has_value());
        CHECK(bits_of(*above32) == bits_of(FLT_TRUE_MIN));

        auto to_flt_min = loia::from_chars_hex<loia::f32>("0.ffffffp-126");
        REQUIRE(to_flt_min.has_value());
        CHECK(bits_of(*to_flt_min) == bits_of(FLT_MIN));

        auto below_flt_min = loia::from_chars_hex<loia::f32>("0.fffffeffffffffffffffffp-126");
        REQUIRE(below_flt_min.has_value());
        CHECK(bits_of(*below_flt_min) == (loia::u32{1} << 23) - 1u);

        // f32 double-rounding trap: 1 + 2^-24 + 2^-80.
        // Converting via f64 rounds to exact 1 + 2^-24, then to f32 tie-to-even = 1.0f (WRONG);
        // direct f32 rounding must give 1 + 2^-23!
        const char *trap = "1.00000100000000000001p0";
        auto f64_mid = loia::from_chars_hex<loia::f64>(trap);
        REQUIRE(f64_mid.has_value());
        CHECK(bits_of(static_cast<loia::f32>(*f64_mid)) == bits_of(1.0f));
        auto f32_direct = loia::from_chars_hex<loia::f32>(trap);
        REQUIRE(f32_direct.has_value());
        CHECK(bits_of(*f32_direct) == bits_of(std::nextafter(1.0f, 2.0f)));
    }

    // Large zero-cancellation tests.
    {
        loia::String s = "1";
        s.append_repeated('0', 100000);
        s += "p-400000";
        HeapSlice hs(s);
        auto r = loia::from_chars_hex<loia::f64>(hs.view());
        REQUIRE(r.has_value());
        CHECK(bits_of(*r) == bits_of(1.0));
    }
    {
        loia::String s = "0.";
        s.append_repeated('0', 100000);
        s += "8p400004";
        HeapSlice hs(s);
        auto r = loia::from_chars_hex<loia::f64>(hs.view());
        REQUIRE(r.has_value());
        CHECK(bits_of(*r) == bits_of(8.0));
    }

    // Rounding-mode independence across all 4 IEEE-754 FPU modes.
    {
        const char *rm_inputs[] = {
            "1.00000000000008p0",       "1.0000000000000800000000000001p0", "1.00000000000018p0",
            "1.00000100000000000001p0", "0.fffffffffffff8p-1022",           "1.921fb54442d18p+1",
            "-1.921fb54442d18p+1",
        };
        const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
        loia::Defer restore_round([]() noexcept { std::fesetround(FE_TONEAREST); });
        loia::Vec<loia::u64> ref64;
        loia::Vec<loia::u32> ref32;
        loia::Vec<bool> ok32;
        std::fesetround(FE_TONEAREST);
        for (const char *inp : rm_inputs) {
            auto r64 = loia::from_chars_hex<loia::f64>(inp);
            REQUIRE(r64.has_value(), "{}", inp);
            ref64.push_back(bits_of(*r64));
            auto r32 = loia::from_chars_hex<loia::f32>(inp);
            ok32.push_back(r32.has_value());
            ref32.push_back(r32.has_value() ? bits_of(*r32) : 0u);
        }
        for (int mode : modes) {
            REQUIRE(std::fesetround(mode) == 0);
            for (loia::usize i = 0; i < sizeof(rm_inputs) / sizeof(rm_inputs[0]); ++i) {
                auto g64 = loia::from_chars_hex<loia::f64>(rm_inputs[i]);
                REQUIRE(g64.has_value());
                CHECK(bits_of(*g64) == ref64[i], "mode={} inp={}", mode, rm_inputs[i]);
                auto g32 = loia::from_chars_hex<loia::f32>(rm_inputs[i]);
                CHECK(g32.has_value() == ok32[i], "mode={} inp={}", mode, rm_inputs[i]);
                if (ok32[i]) {
                    CHECK(bits_of(*g32) == ref32[i], "mode={} inp={}", mode, rm_inputs[i]);
                }
            }
        }
    }
}

TEST("CharconvHexFloatParseTest/RandomHexStringsAndStdToCharsRoundTrip") {
    // Round-trip 10,000 random finite f64 and f32 through std::to_chars(..., hex) -> loia::from_chars_hex.
    char std_buf[64];
    loia::u64 rng = 0x9876543210FEDCBAULL;
    for (int i = 0; i < 10000; ++i) {
        loia::u64 bits64 = splitmix64(rng);
        if (((bits64 >> 52) & 0x7FFULL) == 0x7FFULL) bits64 ^= (loia::u64{1} << 52);
        const loia::f64 v64 = __builtin_bit_cast(loia::f64, bits64);
        const auto tc64 = std::to_chars(std_buf, std_buf + sizeof(std_buf), v64, std::chars_format::hex);
        REQUIRE(tc64.ec == std::errc{});
        const loia::StrView sv64(std_buf, static_cast<loia::usize>(tc64.ptr - std_buf));
        const auto got64 = loia::from_chars_hex<loia::f64>(sv64);
        REQUIRE(got64.has_value(), "{}", loia::StrView(sv64.data(), sv64.size()));
        REQUIRE(bits_of(*got64) == bits64, "{}", loia::StrView(sv64.data(), sv64.size()));

        loia::u32 bits32 = static_cast<loia::u32>(splitmix64(rng));
        if (((bits32 >> 23) & 0xFFu) == 0xFFu) bits32 ^= (loia::u32{1} << 23);
        const loia::f32 v32 = __builtin_bit_cast(loia::f32, bits32);
        const auto tc32 = std::to_chars(std_buf, std_buf + sizeof(std_buf), v32, std::chars_format::hex);
        REQUIRE(tc32.ec == std::errc{});
        const loia::StrView sv32(std_buf, static_cast<loia::usize>(tc32.ptr - std_buf));
        const auto got32 = loia::from_chars_hex<loia::f32>(sv32);
        REQUIRE(got32.has_value(), "{}", loia::StrView(sv32.data(), sv32.size()));
        REQUIRE(bits_of(*got32) == bits32, "{}", loia::StrView(sv32.data(), sv32.size()));
    }

    // 10,000 random hex float strings (including long mantissas > 16 hex digits) vs std::from_chars(..., hex).
    static constexpr char kHexChars[] = "0123456789abcdefABCDEF";
    for (int i = 0; i < 10000; ++i) {
        const loia::u64 r1 = splitmix64(rng);
        const bool neg = (r1 & 1ULL) != 0;
        const int num_digits = 1 + static_cast<int>((r1 >> 1) % 24ULL);
        const int dot_pos = static_cast<int>((r1 >> 8) % static_cast<loia::u64>(num_digits + 1));

        loia::String s;
        if (neg) s.push_back('-');
        for (int j = 0; j < num_digits; ++j) {
            if (j == dot_pos) s.push_back('.');
            s.push_back(kHexChars[splitmix64(rng) % 22ULL]);
        }
        if ((r1 & 2ULL) != 0) {
            const int exp_span = (i & 1) ? 320 : 2200;
            const int exp_val = static_cast<int>((splitmix64(rng) % static_cast<loia::u64>(exp_span))) - (exp_span / 2);
            s.push_back((r1 & 4ULL) ? 'P' : 'p');
            if (exp_val >= 0 && (r1 & 8ULL) != 0) s.push_back('+');
            s += loia::format("{}", exp_val);
        }
        check_hex_parse_matches_std<loia::f64>(s);
        check_hex_parse_matches_std<loia::f32>(s);
    }
}

} // namespace
