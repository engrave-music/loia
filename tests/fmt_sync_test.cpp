#include <string>
#include <string_view>

#include <loia/macros/test.h>

import loia;
import loia.test;

namespace {

struct Point2D {
    int x = 0;
    int y = 0;
};

struct CStrRef {
    const char *ptr = nullptr;
};

struct MoveOnlyState {
    int value = 0;

    explicit MoveOnlyState(int v) noexcept : value(v) {}

    MoveOnlyState(const MoveOnlyState &) = delete;
    MoveOnlyState &operator=(const MoveOnlyState &) = delete;

    MoveOnlyState(MoveOnlyState &&other) noexcept : value(loia::exchange(other.value, -1)) {}

    MoveOnlyState &operator=(MoveOnlyState &&other) noexcept {
        value = loia::exchange(other.value, -1);
        return *this;
    }
};

struct ImmobileState {
    int a = 0;
    int b = 0;

    ImmobileState(int x, int y) noexcept : a(x), b(y) {}

    ImmobileState(const ImmobileState &) = delete;
    ImmobileState &operator=(const ImmobileState &) = delete;
    ImmobileState(ImmobileState &&) = delete;
    ImmobileState &operator=(ImmobileState &&) = delete;
};

} // namespace

template <>
struct loia::Formatter<Point2D> {
    static void format(loia::StrBuf &out, const Point2D &pt, const loia::FormatSpec &spec) {
        if (spec.alt) {
            loia::format_to(out, "Point({}, {})", pt.x, pt.y);
        } else {
            loia::format_to(out, "({}, {})", pt.x, pt.y);
        }
    }
};

template <>
struct loia::Formatter<CStrRef> {
    static void format(loia::StrBuf &out, const CStrRef &s, const loia::FormatSpec &) { out.append(loia::StrView(s.ptr)); }
};

namespace {

template <class T>
concept HasNanosField = requires(T x) { x.nanos_; };

template <class T>
concept HasValueField = requires(T x) { x.value_; };

template <class T>
concept HasGetMut = requires(T x) { x.get_mut(); };

template <class T>
concept HasUnlock = requires(T x) { x.unlock(); };

template <class G>
concept HasBareCondVarWait = requires(loia::CondVar &cv, G &g) { cv.wait(g); };

template <class T>
concept HasDetach = requires(T &t) { t.detach(); };

static_assert(loia::is_trivially_relocatable_v<loia::StrBuf>);
static_assert(loia::is_trivially_copyable_v<loia::Duration>);
static_assert(!loia::is_constructible_v<loia::Duration, loia::i64>);
static_assert(loia::is_trivially_copyable_v<loia::TimePoint>);
static_assert(loia::is_trivially_copyable_v<loia::SystemTime>);
static_assert(!loia::SameAs<loia::TimePoint, loia::SystemTime>);
static_assert(!loia::is_convertible_v<loia::TimePoint, loia::SystemTime>);
static_assert(!loia::is_convertible_v<loia::SystemTime, loia::TimePoint>);
static_assert(!HasNanosField<loia::Duration>);
static_assert(!HasNanosField<loia::TimePoint>);
static_assert(!HasNanosField<loia::SystemTime>);

static_assert(loia::is_trivially_copyable_v<loia::ThreadId>);
static_assert(!HasValueField<loia::ThreadId>);
static_assert(loia::is_trivially_relocatable_v<loia::StopToken>);
static_assert(loia::is_trivially_relocatable_v<loia::StopSource>);
static_assert(loia::is_trivially_relocatable_v<loia::Thread>);
static_assert(loia::is_trivially_relocatable_v<loia::MutexGuard<int>>);
static_assert(loia::is_trivially_relocatable_v<loia::MutexGuard<void>>);
static_assert(!loia::is_constructible_v<loia::StopToken, loia::detail::StopState *>);
static_assert(!loia::is_constructible_v<loia::StopSource, loia::detail::StopState *>);
static_assert(!loia::is_copy_constructible_v<loia::Mutex<int>>);
static_assert(!loia::is_move_constructible_v<loia::Mutex<int>>);
static_assert(!loia::is_copy_constructible_v<loia::Mutex<void>>);
static_assert(!loia::is_move_constructible_v<loia::Mutex<void>>);
static_assert(!loia::is_copy_constructible_v<loia::MutexGuard<int>>);
static_assert(loia::is_move_constructible_v<loia::MutexGuard<int>>);
static_assert(!loia::is_copy_constructible_v<loia::MutexGuard<void>>);
static_assert(loia::is_move_constructible_v<loia::MutexGuard<void>>);
static_assert(!HasGetMut<const loia::Mutex<int> &>);
static_assert(!HasUnlock<loia::Mutex<int> &>);
static_assert(!HasUnlock<loia::Mutex<void> &>);
static_assert(!HasBareCondVarWait<loia::MutexGuard<int>>);
static_assert(!HasBareCondVarWait<loia::MutexGuard<void>>);
static_assert(!HasDetach<loia::Thread>);

#if defined(_WIN32)
static_assert(sizeof(loia::Mutex<void>) == 8);
static_assert(sizeof(loia::Mutex<>) == 8);
static_assert(sizeof(loia::CondVar) == 16);
#elif defined(__linux__) && defined(__x86_64__)
static_assert(sizeof(loia::Mutex<void>) == 40);
static_assert(sizeof(loia::Mutex<>) == 40);
static_assert(sizeof(loia::CondVar) == 88);
#endif

// Compile-time format spec vs argument type validation checks (positive & negative).
static_assert(loia::detail::is_valid_format_string<>("plain {{}}"));
static_assert(!loia::detail::is_valid_format_string<>("{}"));
static_assert(!loia::detail::is_valid_format_string<int>("no placeholder"));
static_assert(loia::detail::is_valid_format_string<int>("{}"));
static_assert(loia::detail::is_valid_format_string<int>("{:+08d}"));
static_assert(loia::detail::is_valid_format_string<int>("{:#06x}"));
static_assert(loia::detail::is_valid_format_string<loia::u64>("{:#X}"));
static_assert(loia::detail::is_valid_format_string<int>("{:#b}"));
static_assert(loia::detail::is_valid_format_string<int>("{:#B}"));
static_assert(loia::detail::is_valid_format_string<int>("{:#o}"));
static_assert(loia::detail::is_valid_format_string<int>("{:c}"));
static_assert(!loia::detail::is_valid_format_string<int>("{:+c}"));
static_assert(!loia::detail::is_valid_format_string<int>("{:#c}"));
static_assert(!loia::detail::is_valid_format_string<int>("{:04c}"));
static_assert(!loia::detail::is_valid_format_string<int>("{:.2f}"));
static_assert(!loia::detail::is_valid_format_string<int>("{:.2}"));
static_assert(!loia::detail::is_valid_format_string<int>("{:s}"));
static_assert(!loia::detail::is_valid_format_string<int>("{:p}"));

static_assert(loia::detail::is_valid_format_string<float>("{}"));
static_assert(loia::detail::is_valid_format_string<float>("{:.2f}"));
static_assert(!loia::detail::is_valid_format_string<float>("{:d}"));
static_assert(loia::detail::is_valid_format_string<double>("{}"));
static_assert(loia::detail::is_valid_format_string<double>("{:+#010.3f}"));
static_assert(loia::detail::is_valid_format_string<double>("{:.2F}"));
static_assert(loia::detail::is_valid_format_string<double>("{:.2e}"));
static_assert(loia::detail::is_valid_format_string<double>("{:.2E}"));
static_assert(loia::detail::is_valid_format_string<double>("{:.4g}"));
static_assert(loia::detail::is_valid_format_string<double>("{:.4G}"));
static_assert(loia::detail::is_valid_format_string<double>("{:.4}"));
static_assert(!loia::detail::is_valid_format_string<double>("{:d}"));
static_assert(!loia::detail::is_valid_format_string<double>("{:x}"));
static_assert(!loia::detail::is_valid_format_string<double>("{:b}"));
static_assert(!loia::detail::is_valid_format_string<double>("{:o}"));
static_assert(!loia::detail::is_valid_format_string<double>("{:s}"));
static_assert(!loia::detail::is_valid_format_string<double>("{:p}"));
static_assert(!loia::detail::is_valid_format_string<double>("{:c}"));

static_assert(loia::detail::is_valid_format_string<const char *>("{}"));
static_assert(loia::detail::is_valid_format_string<const char *>("{:*^8.4s}"));
static_assert(loia::detail::is_valid_format_string<loia::StrView>("{:.4}"));
static_assert(loia::detail::is_valid_format_string<loia::String>("{:>10s}"));
static_assert(!loia::detail::is_valid_format_string<const char *>("{:+s}"));
static_assert(!loia::detail::is_valid_format_string<const char *>("{:#s}"));
static_assert(!loia::detail::is_valid_format_string<const char *>("{:08s}"));
static_assert(!loia::detail::is_valid_format_string<const char *>("{:d}"));
static_assert(!loia::detail::is_valid_format_string<const char *>("{:x}"));
static_assert(!loia::detail::is_valid_format_string<const char *>("{:p}"));

static_assert(loia::detail::is_valid_format_string<bool>("{}"));
static_assert(loia::detail::is_valid_format_string<bool>("{:>6s}"));
static_assert(!loia::detail::is_valid_format_string<bool>("{:d}"));
static_assert(!loia::detail::is_valid_format_string<bool>("{:x}"));
static_assert(!loia::detail::is_valid_format_string<bool>("{:+}"));
static_assert(!loia::detail::is_valid_format_string<bool>("{:#}"));
static_assert(!loia::detail::is_valid_format_string<bool>("{:04}"));
static_assert(!loia::detail::is_valid_format_string<bool>("{:.2}"));

static_assert(loia::detail::is_valid_format_string<char>("{}"));
static_assert(loia::detail::is_valid_format_string<char>("{:>4c}"));
static_assert(!loia::detail::is_valid_format_string<char>("{:d}"));
static_assert(!loia::detail::is_valid_format_string<char>("{:x}"));
static_assert(!loia::detail::is_valid_format_string<char>("{:+c}"));
static_assert(!loia::detail::is_valid_format_string<char>("{:04c}"));
static_assert(!loia::detail::is_valid_format_string<char>("{:.1c}"));

static_assert(loia::detail::is_valid_format_string<const void *>("{}"));
static_assert(loia::detail::is_valid_format_string<const void *>("{:>12p}"));
static_assert(loia::detail::is_valid_format_string<loia::nullptr_t>("{:p}"));
static_assert(!loia::detail::is_valid_format_string<const void *>("{:x}"));
static_assert(!loia::detail::is_valid_format_string<const void *>("{:+p}"));
static_assert(!loia::detail::is_valid_format_string<const void *>("{:#p}"));
static_assert(!loia::detail::is_valid_format_string<const void *>("{:08p}"));
static_assert(!loia::detail::is_valid_format_string<const void *>("{:.2p}"));

static_assert(loia::detail::is_valid_format_string<Point2D>("{}"));
static_assert(loia::detail::is_valid_format_string<Point2D>("{:#}"));
static_assert(loia::detail::is_valid_format_string<Point2D>("{:#08.2f}"));

// Compile-time duration, TimePoint, and SystemTime arithmetic checks.
constexpr bool constexpr_time_checks() {
    constexpr auto d1 = loia::Duration::ms(250);
    constexpr auto d2 = loia::Duration::us(500'000);
    constexpr auto sum = d1 + d2;
    if (sum.as_ms() != 750 || sum.as_us() != 750'000 || sum.as_ns() != 750'000'000LL) return false;
    if (loia::Duration::ms(2500).as_s() != 2) return false;
    if (loia::Duration::us(1500).as_ms_f64() != 1.5) return false;
    if (loia::Duration::ns(2500).as_us_f64() != 2.5) return false;
    if ((-d1).as_ms() != -250 || (-d1).abs() != d1 || d1.abs() != d1) return false;
    constexpr loia::i64 kMinI64 = static_cast<loia::i64>(loia::u64(1) << 63);
    constexpr loia::i64 kMaxI64 = static_cast<loia::i64>((~loia::u64(0)) >> 1);
    if (loia::Duration::ns(kMinI64).abs().as_ns() != kMaxI64) return false;
    if ((d1 * 4) != loia::Duration::s(1)) return false;
    if ((loia::Duration::s(2) / 4) != loia::Duration::ms(500)) return false;
    if ((loia::Duration::s(2) / loia::Duration::ms(500)) != 4) return false;
    if (loia::Duration::zero().as_ns() != 0) return false;

    constexpr loia::TimePoint t0(1'000'000'000LL);
    constexpr loia::TimePoint t1 = t0 + loia::Duration::ms(500);
    if ((t1 - t0) != loia::Duration::ms(500)) return false;
    if ((t1 - loia::Duration::ms(500)) != t0) return false;
    if (!(t0 < t1) || !(t1 > t0)) return false;

    constexpr loia::SystemTime s0 = loia::SystemTime::from_unix_epoch(loia::Duration::s(1'700'000'000LL));
    constexpr loia::SystemTime s1 = s0 + loia::Duration::ms(250);
    if (s0.since_unix_epoch() != loia::Duration::s(1'700'000'000LL)) return false;
    if ((s1 - s0) != loia::Duration::ms(250)) return false;
    if ((s1 - loia::Duration::ms(250)) != s0) return false;
    if (!(s0 < s1) || !(s1 > s0)) return false;
    loia::SystemTime s2 = s0;
    s2 += loia::Duration::ms(500);
    s2 -= loia::Duration::ms(250);
    if (s2 != s1) return false;
    return true;
}

static_assert(constexpr_time_checks());

struct CivilCase {
    loia::i64 seconds;
    loia::i32 offset;
    loia::CivilDateTime expected;
    loia::StrView text;
};

constexpr CivilCase civil_cases[] = {
    {0, 0, {}, "1970-01-01 00:00:00"},
    {-1, 0, {1969, 12, 31, 23, 59, 59}, "1969-12-31 23:59:59"},
    {-86'400, 0, {1969, 12, 31}, "1969-12-31 00:00:00"},
    {-2'203'891'200, 0, {1900, 3, 1}, "1900-03-01 00:00:00"},
    {951'782'400, 0, {2000, 2, 29}, "2000-02-29 00:00:00"},
    {1'709'164'800, 0, {2024, 2, 29}, "2024-02-29 00:00:00"},
    {4'107'542'400, 0, {2100, 3, 1}, "2100-03-01 00:00:00"},
    {-1, 480, {1970, 1, 1, 7, 59, 59}, "1970-01-01 07:59:59"},
    {0, -300, {1969, 12, 31, 19}, "1969-12-31 19:00:00"},
    {1'709'164'800, 345, {2024, 2, 29, 5, 45}, "2024-02-29 05:45:00"},
};

static_assert([] {
    for (const auto &c : civil_cases) {
        if (loia::civil_from_unix_seconds(c.seconds, c.offset) != c.expected) return false;
        if (loia::SystemTime::from_unix_epoch(loia::Duration::s(c.seconds)).to_civil(c.offset) != c.expected) return false;
    }
    return true;
}());
static_assert(loia::civil_from_unix_seconds(-62'167'219'200) == loia::CivilDateTime{0, 1, 1});
static_assert(loia::SystemTime::from_unix_epoch(loia::Duration::ns(-1)).to_civil() ==
              loia::CivilDateTime{1969, 12, 31, 23, 59, 59, 999'999'999});
static_assert(loia::SystemTime::from_unix_epoch(loia::Duration::ns(loia::min_value<loia::i64>())).to_civil() ==
              loia::CivilDateTime{1677, 9, 21, 0, 12, 43, 145'224'192});

TEST("TimeTest/CivilDateTime") {
    for (const auto &c : civil_cases) {
        const auto time = loia::SystemTime::from_unix_epoch(loia::Duration::s(c.seconds));
        CHECK(time.to_civil(c.offset) == c.expected);
        CHECK(loia::civil_from_unix_seconds(c.seconds, c.offset) == c.expected);
        CHECK(loia::format("{}", time.to_civil(c.offset)) == c.text);
    }
    const auto before = loia::SystemTime{} - loia::Duration::ns(1);
    CHECK((before.to_civil() == loia::CivilDateTime{1969, 12, 31, 23, 59, 59, 999'999'999}));
    CHECK(loia::format("{}", before.to_civil()) == "1969-12-31 23:59:59");
    CHECK((before.to_civil(480) == loia::CivilDateTime{1970, 1, 1, 7, 59, 59, 999'999'999}));
    CHECK((loia::SystemTime{} + loia::Duration::us(123)).to_civil(-300).nanosecond == 123'000);
    CHECK(loia::format("{}", loia::CivilDateTime{7, 2, 3, 4, 5, 6}) == "0007-02-03 04:05:06");
}

TEST("FmtTest/BasicTypesAndEscapes") {
    CHECK(loia::format("plain literal") == "plain literal");
    CHECK(loia::format("{{braces}} = {}", 42) == "{braces} = 42");
    CHECK(loia::format("bool: {} / {:s}", true, false) == "bool: true / false");
    CHECK(loia::format("char: {} / {:c}", 'A', 'Z') == "char: A / Z");
    CHECK(loia::format("int-char: {:c}", 65) == "int-char: A");
    // Negative integer formatted with {:c} preserves cast value (must not negate -65 into 'A').
    const loia::String neg_char = loia::format("{:c}", -65);
    REQUIRE(neg_char.size() == 1u);
    CHECK(neg_char[0] == static_cast<char>(-65));
    CHECK(neg_char[0] != 'A');
    const loia::String neg_one_char = loia::format("{:c}", -1);
    REQUIRE(neg_one_char.size() == 1u);
    CHECK(neg_one_char[0] == static_cast<char>(-1));
    CHECK(loia::format("cstr: {}", "hello") == "cstr: hello");

    const char *cptr = "world";
    CHECK(loia::format("ptr-cstr: {}", cptr) == "ptr-cstr: world");
    CHECK(loia::format("sv: {}", loia::StrView("engrave")) == "sv: engrave");

    loia::String s("owned-string");
    CHECK(loia::format("str: {}", s) == "str: owned-string");

    // Zero-header std::string and std::string_view interop.
    std::string std_s = "std-string";
    std::string_view std_sv = "std-sv";
    CHECK(loia::format("{} + {}", std_s, std_sv) == "std-string + std-sv");

    // Pointer and nullptr.
    CHECK(loia::format("{} {:p}", nullptr, nullptr) == "0x0 0x0");
    const int x = 0;
    loia::String ptr_str = loia::format("{:p}", static_cast<const void *>(&x));
    CHECK(ptr_str.starts_with("0x"));
    CHECK(ptr_str != "0x0");
}

TEST("FmtTest/IntegerBasesBoundsAndPadding") {
    CHECK(loia::format("{:02x}", 5) == "05");
    CHECK(loia::format("{:02x}", 0xab) == "ab");
    CHECK(loia::format("{:X}", 0xdeadbeefu) == "DEADBEEF");
    CHECK(loia::format("{:#x}", 0x2a) == "0x2a");
    CHECK(loia::format("{:#06x}", 0x1a) == "0x001a");
    CHECK(loia::format("{:08b}", 0b10110) == "00010110");
    CHECK(loia::format("{:#b}", 5) == "0b101");
    CHECK(loia::format("{:o}", 64) == "100");
    CHECK(loia::format("{:#o}", 64) == "0100");
    CHECK(loia::format("{:#o}", 0) == "0");
    CHECK(loia::format("{:+d} {: d}", 7, 7) == "+7  7");
    CHECK(loia::format("{:06d}", -42) == "-00042");

    // Extreme 64-bit signed/unsigned values without UB.
    const loia::i64 i64_min = loia::Limits<loia::i64>::min();
    const loia::i64 i64_max = loia::Limits<loia::i64>::max();
    const loia::u64 u64_max = loia::Limits<loia::u64>::max();
    CHECK(loia::format("{}", i64_min) == "-9223372036854775808");
    CHECK(loia::format("{}", i64_max) == "9223372036854775807");
    CHECK(loia::format("{}", u64_max) == "18446744073709551615");
    CHECK(loia::format("{:x}", u64_max) == "ffffffffffffffff");
}

TEST("FmtTest/FloatingPointAndSpecialValues") {
    CHECK(loia::format("{:.3f}", 3.14159265) == "3.142");
    CHECK(loia::format("{:.0f}", 2.0) == "2");
    CHECK(loia::format("{:#.0f}", 2.0) == "2.");
    CHECK(loia::format("{:.2f}", -0.0) == "-0.00");
    CHECK(loia::format("{:.2e}", 1234.5) == "1.23e+03");
    CHECK(loia::format("{:.2E}", 1234.5) == "1.23E+03");
    CHECK(loia::format("{:.4g}", 12.3456) == "12.35");
    CHECK(loia::format("{:.4G}", 123456.0) == "1.235E+05");
    CHECK(loia::format("{:.3}", 12.3456) == "12.3");
    CHECK(loia::format("{:+09.2f}", 3.5) == "+00003.50");
    CHECK(loia::format("{:09.2f}", -3.5) == "-00003.50");
    CHECK(loia::format("{}", 0.5) == "0.5");
    CHECK(loia::format("{:#}", 2.0) == "2.");

    // Alternate-form {:#g} / {:#G} preserves trailing zeros up to precision significant digits.
    CHECK(loia::format("{:#.4g}", 0.0) == "0.000");
    CHECK(loia::format("{:#.4g}", -0.0) == "-0.000");
    CHECK(loia::format("{:#.1g}", 0.0) == "0.");
    CHECK(loia::format("{:#.4g}", 1.5) == "1.500");
    CHECK(loia::format("{:#.4g}", 12.0) == "12.00");
    CHECK(loia::format("{:#.4g}", 100.0) == "100.0");
    CHECK(loia::format("{:#.4g}", 1200.0) == "1200.");
    CHECK(loia::format("{:#.4g}", 0.5) == "0.5000");
    CHECK(loia::format("{:#.4g}", 0.0001) == "0.0001000");
    CHECK(loia::format("{:#.4g}", 1e10) == "1.000e+10");
    CHECK(loia::format("{:#.4G}", 1e10) == "1.000E+10");
    CHECK(loia::format("{:#.4g}", 1e-5) == "1.000e-05");
    CHECK(loia::format("{:#.4G}", 1e-5) == "1.000E-05");
    CHECK(loia::format("{:#.1g}", 1e10) == "1.e+10");

    // Native f32 shortest round-trip formatting via Zmij f32 (must not print widened f64 noise).
    CHECK(loia::format("{}", 0.1f) == "0.1");
    CHECK(loia::format("{}", -0.0f) == "-0");
    CHECK(loia::format("{:#}", 2.0f) == "2.");
    CHECK(loia::format("{:.2f}", 0.1f) == "0.10");
    CHECK(loia::format("{}", loia::Limits<float>::infinity()) == "inf");
    CHECK(loia::format("{}", -loia::Limits<float>::infinity()) == "-inf");
    CHECK(loia::format("{}", loia::Limits<float>::quiet_nan()) == "nan");

    const double pos_inf = loia::Limits<double>::infinity();
    const double neg_inf = -pos_inf;
    const double nan_val = loia::Limits<double>::quiet_nan();
    CHECK(loia::format("{}", pos_inf) == "inf");
    CHECK(loia::format("{}", neg_inf) == "-inf");
    CHECK(loia::format("{:F}", pos_inf) == "INF");
    CHECK(loia::format("{}", nan_val) == "nan");
    CHECK(loia::format("{:E}", nan_val) == "NAN");
    // Zero-pad must NOT pad NaN/Inf with zeros.
    CHECK(loia::format("{:06f}", pos_inf) == "   inf");
}

TEST("FmtTest/AlignmentPrecisionStrBufAndCustomFormatter") {
    CHECK(loia::format("{:<6}", "hi") == "hi    ");
    CHECK(loia::format("{:>6}", "hi") == "    hi");
    CHECK(loia::format("{:^6}", "hi") == "  hi  ");
    CHECK(loia::format("{:*^7}", "hi") == "**hi***");
    CHECK(loia::format("{:.4s}", "abcdef") == "abcd");
    CHECK(loia::format("{:.4}", "abcdef") == "abcd");

    Point2D pt{3, -7};
    CHECK(loia::format("{}", pt) == "(3, -7)");
    CHECK(loia::format("{:#}", pt) == "Point(3, -7)");

    // StrBuf and format_to(String&) append behavior.
    loia::StrBuf buf;
    buf.append("prefix:");
    loia::format_to(buf, " n={}", 99);
    buf.append_repeated('!', 2);
    CHECK(buf.view() == "prefix: n=99!!");
    CHECK(buf.size() == 14u);
    CHECK(!buf.empty());
    loia::String taken = buf.take();
    CHECK(taken == "prefix: n=99!!");
    CHECK(buf.empty());

    loia::String out("start:");
    loia::format_to(out, " x={:02x}", 0x0f);
    CHECK(out == "start: x=0f");
}

TEST("FmtTest/BoundedSpanFormatTo") {
    // Empty output into null/empty Span succeeds without dereferencing nullptr.
    const auto empty_ok = loia::format_to(loia::Span<char>(), "");
    REQUIRE(empty_ok.has_value());
    CHECK(*empty_ok == "");

    // Non-empty output into empty Span fails cleanly.
    CHECK(!loia::format_to(loia::Span<char>(), "x").has_value());

    // Exact-size heap buffer & 1-byte-too-small buffer under ASan.
    const loia::StrView expected = "n=42 hex=0a f=3.14 pt=Point(1, 2)";
    Point2D pt{1, 2};
    {
        loia::Vec<char> exact(expected.size());
        const auto res =
            loia::format_to(loia::Span<char>(exact.data(), expected.size()), "n={} hex={:02x} f={:.2f} pt={:#}", 42, 0x0a, 3.14159, pt);
        REQUIRE(res.has_value());
        CHECK(*res == expected);
    }
    {
        loia::Vec<char> small(expected.size() - 1);
        const auto res =
            loia::format_to(loia::Span<char>(small.data(), expected.size() - 1), "n={} hex={:02x} f={:.2f} pt={:#}", 42, 0x0a, 3.14159, pt);
        CHECK(!res.has_value());
    }

    // Large precision float overflow fails cleanly without writing out of bounds.
    char tiny[16];
    CHECK(!loia::format_to(loia::Span<char>(tiny), "{:.100f}", 1.5).has_value());

    // Self-aliasing Span<char> where a StrView argument points inside destination buf.
    char alias_buf[32] = "hello";
    const loia::StrView aliased_arg(alias_buf, 5);
    const auto aliased_res = loia::format_to(loia::Span<char>(alias_buf, sizeof(alias_buf)), "[{}:{}]", aliased_arg, aliased_arg);
    REQUIRE(aliased_res.has_value());
    CHECK(*aliased_res == "[hello:hello]");

    // Self-aliasing Span<char> where a Custom formatter reads a C string stored inside destination buf.
    char custom_alias_buf[32] = "payload";
    const CStrRef custom_ref{custom_alias_buf};
    const auto custom_res =
        loia::format_to(loia::Span<char>(custom_alias_buf, sizeof(custom_alias_buf)), "<{}+{}>", custom_ref, custom_ref);
    REQUIRE(custom_res.has_value());
    CHECK(*custom_res == "<payload+payload>");
}

TEST("FmtTest/SelfAliasingFormatTo") {
    // Small SSO String self-aliasing (stays SSO then crosses into heap).
    loia::String sso("hello");
    loia::format_to(sso, "{}", sso);
    CHECK(sso == "hellohello");
    loia::format_to(sso, " prefix {}", sso.view());
    CHECK(sso == "hellohello prefix hellohello");

    // Exact 23-byte SSO boundary self-aliasing (forces SSO -> heap transition).
    loia::String sso23("01234567890123456789012");
    REQUIRE(sso23.size() == 23u);
    loia::format_to(sso23, "{}", sso23);
    CHECK(sso23 == "0123456789012345678901201234567890123456789012");

    // Full heap String filled to exact capacity (next append must reallocate).
    loia::String heap = loia::String::repeated('a', 64);
    heap.shrink_to_fit();
    REQUIRE(heap.size() == heap.capacity());
    loia::format_to(heap, "{}", heap);
    CHECK(heap.size() == 128u);
    CHECK(heap == loia::String::repeated('a', 128));

    heap.shrink_to_fit();
    REQUIRE(heap.size() == heap.capacity());
    loia::String expected_heap = heap;
    expected_heap.append("prefix ");
    expected_heap.append(heap.view());
    loia::format_to(heap, "prefix {}", heap.view());
    CHECK(heap == expected_heap);

    // StrBuf self-aliasing across SSO and heap growth.
    loia::StrBuf buf;
    buf.append("01234567890123456789012");
    loia::format_to(buf, "{}", buf.str());
    CHECK(buf.view() == "0123456789012345678901201234567890123456789012");
    loia::format_to(buf, "|{}", buf.view().substr(0, 5));
    CHECK(buf.view() == "0123456789012345678901201234567890123456789012|01234");
}

TEST("TimeTest/SteadyAndSystemClocks") {
    const loia::Duration d_f64 = loia::Duration::from_seconds_f64(1.25);
    CHECK(d_f64.as_ms() == 1250);
    CHECK_NEAR(d_f64.as_s_f64(), 1.25, 1e-9);

    const loia::TimePoint t0 = loia::SteadyClock::now();
    loia::this_thread::sleep_for(loia::Duration::ms(10));
    const loia::TimePoint t1 = loia::SteadyClock::now();
    CHECK(t1 >= t0);
    CHECK((t1 - t0).as_ms() >= 5);
    CHECK(t0.elapsed().as_ms() >= 5);

    // Unix epoch SystemTime should be after 2020-01-01 (1577836800s).
    const loia::SystemTime wall0 = loia::SystemClock::now();
    CHECK(wall0.since_unix_epoch().as_ns() > 1'577'836'800LL * 1'000'000'000LL);
    const loia::SystemTime wall_plus = wall0 + loia::Duration::s(5);
    CHECK(wall_plus - wall0 == loia::Duration::s(5));
}

TEST("SyncTest/DataOwningMutexAndVoidMutex") {
    struct Counter {
        int count = 0;
        int tag = 0;
    };

    loia::Mutex<Counter> m(10, 20);
    {
        auto guard = m.lock();
        CHECK(guard->count == 10);
        CHECK(guard->tag == 20);
        CHECK(!m.try_lock().has_value());

        // Deep-const access through const guard reference.
        const auto &const_guard = guard;
        static_assert(loia::SameAs<decltype(*const_guard), const Counter &>);
        static_assert(loia::SameAs<decltype(const_guard.get()), const Counter *>);
        CHECK((*const_guard).count == 10);

        guard->count = 42;
        auto moved = loia::move(guard);
        CHECK(moved->count == 42);
        moved.unlock();

        auto relocked = m.try_lock();
        REQUIRE(relocked.has_value());
        CHECK((*relocked)->count == 42);
    }

    // Exclusive non-const get_mut() without locking.
    m.get_mut().tag = 99;
    CHECK(m.get_mut().tag == 99);

    // Move-only payload + into_inner().
    loia::Mutex<MoveOnlyState> move_mtx(77);
    {
        auto g = move_mtx.lock();
        CHECK(g->value == 77);
        g->value = 88;
    }
    MoveOnlyState extracted = loia::move(move_mtx).into_inner();
    CHECK(extracted.value == 88);

    // Immobile payload constructed in-place.
    loia::Mutex<ImmobileState> immobile(3, 4);
    {
        auto g = immobile.lock();
        CHECK(g->a == 3);
        CHECK(g->b == 4);
    }

    // Mutex<void> / Mutex<> for protecting external state.
    loia::Mutex<> raw_m;
    {
        auto g = raw_m.lock();
        CHECK(!raw_m.try_lock().has_value());
        auto g2 = loia::move(g);
        g2.unlock();
        auto tried = raw_m.try_lock();
        REQUIRE(tried.has_value());
    }
    CHECK(raw_m.try_lock().has_value());
}

TEST("SyncTest/CondVarWaitWaitForWaitUntil") {
    struct ReadyState {
        bool ready = false;
        int value = 0;
    };

    loia::Mutex<ReadyState> m;
    loia::CondVar cv;

    // Timeout case with value-taking predicate returning false.
    {
        auto guard = m.lock();
        const bool ok = cv.wait_for(guard, loia::Duration::ms(15), [](const ReadyState &s) { return s.ready; });
        CHECK(!ok);
    }

    // wait_until timeout case with 0-arg predicate.
    {
        auto guard = m.lock();
        const bool ok = cv.wait_until(guard, loia::SteadyClock::now() + loia::Duration::ms(15), [&] { return guard->ready; });
        CHECK(!ok);
    }

    // Wakeup from worker thread.
    loia::Thread producer([&] {
        loia::this_thread::sleep_for(loia::Duration::ms(10));
        {
            auto g = m.lock();
            g->value = 123;
            g->ready = true;
        }
        cv.notify_one();
    });

    {
        auto guard = m.lock();
        const bool ok = cv.wait_for(guard, loia::Duration::s(2), [](const ReadyState &s) { return s.ready; });
        CHECK(ok);
        CHECK(guard->value == 123);
    }
    producer.join();

    // Mutex<void> with CondVar.
    loia::Mutex<void> vm;
    loia::CondVar vcv;
    bool vready = false;
    loia::Thread vprod([&] {
        {
            auto g = vm.lock();
            vready = true;
        }
        vcv.notify_one();
    });
    {
        auto g = vm.lock();
        vcv.wait(g, [&] { return vready; });
    }
    vprod.join();
}

TEST("SyncTest/StopSourceAndCondVarStopWait") {
    // StopSource::none() has no shared state; try_create() allocates a live source.
    loia::StopSource empty_src = loia::StopSource::none();
    CHECK(!empty_src.stop_possible());
    CHECK(!empty_src.stop_requested());
    CHECK(!empty_src.request_stop());
    CHECK(!empty_src.get_token().stop_possible());

    auto opt_src = loia::StopSource::try_create();
    REQUIRE(opt_src.has_value());
    CHECK(opt_src->stop_possible());
    CHECK(!opt_src->stop_requested());
    CHECK(opt_src->request_stop());
    CHECK(opt_src->stop_requested());

    // Live StopSource refcounting and single true transition.
    loia::StopSource src;
    CHECK(src.stop_possible());
    CHECK(!src.stop_requested());
    loia::StopSource src_copy = src;
    CHECK(src == src_copy);
    loia::StopToken tok = src.get_token();
    CHECK(tok.stop_possible());
    CHECK(!tok.stop_requested());
    CHECK(src.request_stop());
    CHECK(!src.request_stop());
    CHECK(!src_copy.request_stop());
    CHECK(src_copy.stop_requested());
    CHECK(tok.stop_requested());

    // Already-stopped token returns immediately from wait / wait_for / wait_until.
    {
        loia::Mutex<bool> m(false);
        loia::CondVar cv;
        auto g = m.lock();
        CHECK(!cv.wait(g, tok, [](const bool &ready) { return ready; }));
        CHECK(!cv.wait_for(g, tok, loia::Duration::s(5), [](const bool &ready) { return ready; }));
        *g = true;
        CHECK(cv.wait(g, tok, [](const bool &ready) { return ready; }));
    }

    // Parked worker woken immediately by StopSource::request_stop() (without setting pred!).
    {
        struct State {
            bool parked = false;
            bool work_ready = false;
        };

        loia::Mutex<State> m;
        loia::CondVar cv;
        loia::StopSource stop_src;
        loia::Atomic<bool> wait_returned_false{false};

        loia::Thread worker([&] {
            auto g = m.lock();
            g->parked = true;
            cv.notify_one();
            const bool res = cv.wait_for(g, stop_src.get_token(), loia::Duration::s(10), [](const State &s) { return s.work_ready; });
            wait_returned_false.store(!res, loia::MemoryOrder::Release);
        });

        {
            auto g = m.lock();
            cv.wait(g, [](const State &s) { return s.parked; });
        }
        const loia::TimePoint before_stop = loia::SteadyClock::now();
        CHECK(stop_src.request_stop());
        worker.join();
        CHECK(wait_returned_false.load(loia::MemoryOrder::Acquire));
        CHECK(before_stop.elapsed().as_ms() < 2000);
    }

    // Parked Thread([](StopToken)) woken automatically by ~Thread().
    {
        struct State {
            bool parked = false;
            bool never_ready = false;
        };

        loia::Mutex<State> m;
        loia::CondVar cv;
        loia::Atomic<bool> exited_via_stop{false};

        {
            loia::Thread worker([&](loia::StopToken st) {
                auto g = m.lock();
                g->parked = true;
                cv.notify_one();
                const bool ok = cv.wait(g, st, [](const State &s) { return s.never_ready; });
                exited_via_stop.store(!ok && st.stop_requested(), loia::MemoryOrder::Release);
            });
            auto g = m.lock();
            cv.wait(g, [](const State &s) { return s.parked; });
            // Scope exit invokes request_stop() -> wakes CondVar::wait -> joins!
        }
        CHECK(exited_via_stop.load(loia::MemoryOrder::Acquire));
    }

    // Regression (Astra #1): calling stop_source.request_stop() WHILE holding the waiter's MutexGuard must NEVER deadlock!
    {
        struct State {
            bool parked = false;
            bool work_ready = false;
        };

        loia::Mutex<State> m;
        loia::CondVar cv;
        loia::StopSource stop_src;
        loia::Atomic<bool> woken{false};

        loia::Thread worker([&] {
            auto g = m.lock();
            g->parked = true;
            cv.notify_one();
            const bool res = cv.wait(g, stop_src.get_token(), [](const State &s) { return s.work_ready; });
            woken.store(!res, loia::MemoryOrder::Release);
        });

        {
            auto g = m.lock();
            cv.wait(g, [](const State &s) { return s.parked; });
            // Call request_stop() WHILE holding the exact MutexGuard that the parked worker waited on!
            CHECK(stop_src.request_stop());
        }
        worker.join();
        CHECK(woken.load(loia::MemoryOrder::Acquire));
    }

    // Regression (Astra #2): replacing/destroying guard->stop_token AND destroying StopSource while worker is parked
    // in cv.wait(guard, guard->stop_token, pred) must NOT UAF because wait retains StopToken by value.
    {
        struct State {
            bool parked = false;
            bool ready = false;
            loia::StopToken stop_token{};
        };

        loia::Mutex<State> m;
        loia::CondVar cv;
        auto stop_src = loia::StopSource::try_create();
        REQUIRE(stop_src.has_value());
        m.get_mut().stop_token = stop_src->get_token();
        loia::Atomic<bool> woken_by_stop{false};

        loia::Thread worker([&] {
            auto g = m.lock();
            g->parked = true;
            cv.notify_one();
            const bool res = cv.wait(g, g->stop_token, [](const State &s) { return s.ready; });
            woken_by_stop.store(!res, loia::MemoryOrder::Release);
        });

        {
            auto g = m.lock();
            cv.wait(g, [](const State &s) { return s.parked; });
            // Overwrite guard->stop_token and request stop + destroy StopSource while worker is parked!
            g->stop_token = loia::StopToken{};
            CHECK(stop_src->request_stop());
            stop_src.reset();
        }
        worker.join();
        CHECK(woken_by_stop.load(loia::MemoryOrder::Acquire));
    }
}

TEST("SyncTest/CondVarStopWaitMultiThreadStress") {
    // Stress-tests concurrent register_waiter / unregister_waiter / request_stop / notify_all
    // (including the in-flight notifying handoff) cleanly under TSan.
    constexpr int kRounds = 120;
    constexpr int kWorkers = 4;

    for (int round = 0; round < kRounds; ++round) {
        struct State {
            int entered = 0;
            bool pred = false;
        };

        loia::Mutex<State> m;
        loia::CondVar cv;
        loia::StopSource stop_src;
        loia::Atomic<int> finished{0};

        loia::Vec<loia::Thread> workers;
        workers.reserve(kWorkers);
        for (int w = 0; w < kWorkers; ++w) {
            workers.emplace_back([&, w] {
                const loia::StopToken st = stop_src.get_token();
                auto g = m.lock();
                ++g->entered;
                const bool ok = ((w & 1) == 0) ? cv.wait(g, st, [](const State &s) { return s.pred; }) :
                                                 cv.wait_for(g, st, loia::Duration::ms(50), [](const State &s) { return s.pred; });
                if (ok) {
                    CHECK(g->pred);
                }
                finished.fetch_add(1, loia::MemoryOrder::Relaxed);
            });
        }

        // Race request_stop() against worker registration and occasional pred flips.
        if (round % 4 == 0) {
            // Immediate stop racing with worker startup & registration.
            (void) stop_src.request_stop();
        } else if (round % 4 == 1) {
            // Yield briefly, then flip pred and request_stop concurrently.
            loia::this_thread::yield();
            {
                auto g = m.lock();
                g->pred = true;
            }
            cv.notify_all();
            (void) stop_src.request_stop();
        } else {
            // Wait until at least half the workers are in/past lock, then stop.
            for (int spin = 0; spin < 200; ++spin) {
                auto g = m.lock();
                if (g->entered >= kWorkers / 2) break;
                g.unlock();
                loia::this_thread::yield();
            }
            (void) stop_src.request_stop();
        }

        workers.clear();
        CHECK(finished.load(loia::MemoryOrder::Relaxed) == kWorkers);
    }
}

TEST("SyncTest/OnceFlagConcurrentSingleRun") {
    loia::OnceFlag flag;
    loia::Atomic<int> run_count{0};
    loia::Atomic<int> observed_value{0};
    int init_value = 0;

    constexpr int kThreads = 8;
    loia::Vec<loia::Thread> workers;
    workers.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i) {
        workers.emplace_back([&] {
            loia::call_once(flag, [&] {
                loia::this_thread::sleep_for(loia::Duration::ms(5));
                init_value = 12345;
                run_count.fetch_add(1, loia::MemoryOrder::Relaxed);
            });
            // All threads must observe the completed initialization.
            if (init_value == 12345) {
                observed_value.fetch_add(1, loia::MemoryOrder::Relaxed);
            }
        });
    }
    workers.clear(); // Auto-joins all threads.

    CHECK(run_count.load() == 1);
    CHECK(observed_value.load() == kThreads);
}

TEST("ThreadTest/AutoJoinStopTokenAndIds") {
    CHECK(loia::Thread::hardware_concurrency() >= 1u);

    // Default-constructed thread is non-joinable.
    loia::Thread empty;
    CHECK(!empty.joinable());
    CHECK(!(static_cast<bool>(empty.id())));
    CHECK(!empty.get_stop_token().stop_possible());

    // Auto-join on scope exit + StopToken cooperative shutdown.
    loia::Atomic<bool> saw_stop{false};
    loia::Atomic<bool> started{false};
    {
        loia::Thread worker([&](loia::StopToken st) {
            started.store(true, loia::MemoryOrder::Release);
            while (!st.stop_requested()) {
                loia::this_thread::yield();
            }
            saw_stop.store(true, loia::MemoryOrder::Release);
        });
        CHECK(worker.joinable());
        CHECK(worker.get_stop_token().stop_possible());
        CHECK(!worker.get_stop_token().stop_requested());
        while (!started.load(loia::MemoryOrder::Acquire)) {
            loia::this_thread::yield();
        }
        // Scope exit triggers request_stop() + join().
    }
    CHECK(saw_stop.load(loia::MemoryOrder::Acquire));

    // ThreadId observed from parent matches this_thread::id() inside child.
    struct IdState {
        loia::ThreadId child_self_id{};
        bool recorded = false;
    };

    loia::Mutex<IdState> id_mtx;
    loia::CondVar id_cv;

    loia::Thread id_thread([&] {
        {
            auto g = id_mtx.lock();
            g->child_self_id = loia::this_thread::id();
            g->recorded = true;
        }
        id_cv.notify_one();
    });
    const loia::ThreadId parent_seen_id = id_thread.id();
    CHECK(static_cast<bool>(parent_seen_id));
    CHECK(parent_seen_id != loia::this_thread::id());

    {
        auto g = id_mtx.lock();
        id_cv.wait(g, [](const IdState &s) { return s.recorded; });
        CHECK(parent_seen_id == g->child_self_id);
    }
    id_thread.join();
    CHECK(!id_thread.joinable());

    // Thread::spawn_detached fire-and-forget factory (synchronized before stack teardown).
    struct DetachedState {
        bool done = false;
        loia::ThreadId tid{};
    };

    loia::Mutex<DetachedState> det_mtx;
    loia::CondVar det_cv;
    REQUIRE(loia::Thread::spawn_detached([&] {
        auto g = det_mtx.lock();
        g->tid = loia::this_thread::id();
        g->done = true;
        det_cv.notify_one();
    }));
    {
        auto g = det_mtx.lock();
        det_cv.wait(g, [](const DetachedState &s) { return s.done; });
        CHECK(static_cast<bool>(g->tid));
        CHECK(g->tid != loia::this_thread::id());
    }
}

TEST("ThreadTest/TrySpawnAndNativeHandle") {
    loia::Thread empty;
    CHECK(empty.native_handle() == 0u);

    // try_spawn with Fn() does not allocate StopState.
    loia::Atomic<int> result{0};
    auto t1 = loia::Thread::try_spawn([&] { result.store(42, loia::MemoryOrder::Release); });
    REQUIRE(t1.has_value());
    CHECK(t1->joinable());
    CHECK(t1->native_handle() != 0u);
    CHECK(!t1->get_stop_token().stop_possible());
    CHECK(!t1->request_stop());
    loia::Thread swapped_t;
    loia::swap(swapped_t, *t1);
    CHECK(!t1->joinable());
    CHECK(swapped_t.joinable());
    swapped_t.join();
    CHECK(!swapped_t.joinable());
    CHECK(swapped_t.native_handle() == 0u);
    CHECK(result.load(loia::MemoryOrder::Acquire) == 42);

    // try_spawn with Fn(StopToken)
    loia::Atomic<bool> started{false};
    loia::Atomic<bool> stopped{false};
    {
        auto t2 = loia::Thread::try_spawn([&](loia::StopToken st) {
            started.store(true, loia::MemoryOrder::Release);
            while (!st.stop_requested()) {
                loia::this_thread::yield();
            }
            stopped.store(true, loia::MemoryOrder::Release);
        });
        REQUIRE(t2.has_value());
        CHECK(t2->joinable());
        CHECK(t2->native_handle() != 0u);
        CHECK(t2->get_stop_token().stop_possible());
        while (!started.load(loia::MemoryOrder::Acquire)) {
            loia::this_thread::yield();
        }
    }
    CHECK(stopped.load(loia::MemoryOrder::Acquire));
}

TEST("ThreadTest/PrefersStopTokenOverloadForDefaultedAndGenericCallables") {
    // Defaulted StopToken parameter must select the StopToken overload in Thread ctor.
    loia::Atomic<bool> ctor_stop_possible{false};
    loia::Atomic<bool> ctor_saw_stop{false};
    loia::Atomic<bool> ctor_started{false};
    {
        loia::Thread t([&](loia::StopToken st = {}) {
            ctor_stop_possible.store(st.stop_possible(), loia::MemoryOrder::Release);
            ctor_started.store(true, loia::MemoryOrder::Release);
            while (!st.stop_requested()) {
                loia::this_thread::yield();
            }
            ctor_saw_stop.store(true, loia::MemoryOrder::Release);
        });
        while (!ctor_started.load(loia::MemoryOrder::Acquire)) {
            loia::this_thread::yield();
        }
        CHECK(ctor_stop_possible.load(loia::MemoryOrder::Acquire));
    }
    CHECK(ctor_saw_stop.load(loia::MemoryOrder::Acquire));

    // Defaulted StopToken parameter in try_spawn.
    loia::Atomic<bool> spawn_stop_possible{false};
    loia::Atomic<bool> spawn_saw_stop{false};
    loia::Atomic<bool> spawn_started{false};
    {
        auto opt_t = loia::Thread::try_spawn([&](loia::StopToken st = {}) {
            spawn_stop_possible.store(st.stop_possible(), loia::MemoryOrder::Release);
            spawn_started.store(true, loia::MemoryOrder::Release);
            while (!st.stop_requested()) {
                loia::this_thread::yield();
            }
            spawn_saw_stop.store(true, loia::MemoryOrder::Release);
        });
        REQUIRE(opt_t.has_value());
        while (!spawn_started.load(loia::MemoryOrder::Acquire)) {
            loia::this_thread::yield();
        }
        CHECK(spawn_stop_possible.load(loia::MemoryOrder::Acquire));
    }
    CHECK(spawn_saw_stop.load(loia::MemoryOrder::Acquire));

    // Variadic generic lambda must receive the StopToken argument.
    loia::Atomic<int> arg_count{-1};
    loia::Atomic<bool> generic_saw_stop{false};
    loia::Atomic<bool> generic_started{false};
    {
        loia::Thread t([&](auto &&...args) {
            arg_count.store(static_cast<int>(sizeof...(args)), loia::MemoryOrder::Release);
            if constexpr (sizeof...(args) == 1) {
                auto check = [&](const loia::StopToken &st) {
                    generic_started.store(true, loia::MemoryOrder::Release);
                    while (!st.stop_requested()) {
                        loia::this_thread::yield();
                    }
                    generic_saw_stop.store(true, loia::MemoryOrder::Release);
                };
                check(args...);
            }
        });
        while (!generic_started.load(loia::MemoryOrder::Acquire)) {
            loia::this_thread::yield();
        }
    }
    CHECK(arg_count.load(loia::MemoryOrder::Acquire) == 1);
    CHECK(generic_saw_stop.load(loia::MemoryOrder::Acquire));
}

} // namespace
