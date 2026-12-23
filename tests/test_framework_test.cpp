// Zero-STL, -fno-exceptions self-test for <loia/test.h>.

#include <loia/macros/test.h>

#include <loia/macros/assert.h>

import loia;
import loia.test;

namespace test_fw {

struct CustomPoint {
    loia::i32 x = 0;
    loia::i32 y = 0;

    bool operator==(const CustomPoint &) const noexcept = default;
};

struct OpaqueThing {
    loia::i32 v = 0;

    bool operator==(const OpaqueThing &) const noexcept = default;
};

enum class Color : loia::u8 { Red = 1, Green = 2, Blue = 3 };

} // namespace test_fw

namespace loia {

template <>
struct Formatter<test_fw::CustomPoint> {
    static void format(StrBuf &out, const test_fw::CustomPoint &p, const FormatSpec &) { loia::format_to(out, "({}, {})", p.x, p.y); }
};

} // namespace loia

// test_framework_test builds with -nostdinc -nostdinc++ -fno-exceptions, so libc/Linux UAPI symbols are declared directly.
extern "C" {

[[noreturn]] void abort() noexcept;

#if !defined(_WIN32)
[[noreturn]] void _exit(int status) noexcept;
#endif

#if defined(__linux__) && defined(__LP64__)
struct loia_test_rlimit {
    unsigned long rlim_cur;
    unsigned long rlim_max;
};

static_assert(sizeof(loia_test_rlimit) == 16);

int prctl(int option, ...);
int getrlimit(int resource, loia_test_rlimit *rlim);
#endif

} // extern "C"

namespace {

using namespace loia;

TEST("core/comparisons_and_mixed_sign") {
    const usize u = 5;
    const i32 neg = -1;
    CHECK(u == 5);
    CHECK(u != 4);
    CHECK(neg < u);
    CHECK(u > neg);
    CHECK(neg <= u);
    CHECK(u >= neg);
    CHECK(neg != ~usize{0});

    CHECK(1 + 2 == 3);
    CHECK((1u << 3) == 8);
    CHECK(1u << 3 == 8);
    CHECK((true && !false));
    CHECK(true);
    CHECK(!false);
}

TEST("core/temporaries_and_move_only") {
    auto make_str = []() { return String("hello"); };
    CHECK(make_str() == StrView("hello"));
    CHECK(make_str() != StrView("world"));

    auto a = make_box<i32>(42);
    auto b = make_box<i32>(42);
    CHECK(a == b);
    CHECK(*a == 42);
}

TEST("core/near_and_float") {
    CHECK_NEAR(1.0, 1.0005, 1e-3);
    REQUIRE_NEAR(-3.5f, -3.50001f, 1e-4f);
}

TEST("core/optional_and_expected") {
    Optional<i32> some_i = 7;
    Optional<i32> none_i = nullopt;
    Optional<bool> some_b = false;
    Optional<bool> none_b = nullopt;

    CHECK_OK(some_i);
    CHECK_ERR(none_i);
    CHECK_OK(some_b);
    CHECK_ERR(none_b);
    REQUIRE_UNWRAP(val_b, some_b);
    CHECK(val_b == false);

    Expected<i32, StrView> ok_res(99);
    Expected<i32, StrView> err_res(unexpect, StrView("boom"));
    Expected<void, i32> ok_void{};
    Expected<void, i32> err_void(unexpect, 404);

    CHECK_OK(ok_res);
    CHECK_ERR(err_res);
    CHECK_OK(ok_void);
    CHECK_ERR(err_void);

    REQUIRE_UNWRAP(unwrapped, ok_res);
    CHECK(unwrapped == 99);
}

static i32 g_subcase_visits = 0;
static Vec<i32> g_subcase_order;

TEST("subcase/nested_isolation", test::Serial) {
    Vec<i32> v;
    v.push_back(1);
    ++g_subcase_visits;

    SUBCASE("branch A") {
        v.push_back(10);
        CHECK(v.size() == 2);

        SUBCASE("leaf A1") {
            v.push_back(100);
            CHECK(v.size() == 3);
            CHECK(v[2] == 100);
            g_subcase_order.push_back(1);
        }
        SUBCASE("leaf A2") {
            v.push_back(200);
            CHECK(v.size() == 3);
            CHECK(v[2] == 200);
            g_subcase_order.push_back(2);
        }
    }

    SUBCASE("branch B") {
        v.push_back(20);
        CHECK(v.size() == 2);
        CHECK(v[1] == 20);
        g_subcase_order.push_back(3);
    }
}

TEST("subcase/verify_nested_count", test::Serial) {
    // Runs after subcase/nested_isolation because tests are sorted lexicographically by name.
    CHECK(g_subcase_visits == 3);
    REQUIRE(g_subcase_order.size() == 3);
    CHECK(g_subcase_order[0] == 1);
    CHECK(g_subcase_order[1] == 2);
    CHECK(g_subcase_order[2] == 3);
}

TEST("info/lazy_not_evaluated_on_pass") {
    i32 evals = 0;
    auto expensive = [&]() -> i32 {
        ++evals;
        return 123;
    };
    for (i32 i = 0; i < 100; ++i) {
        INFO("expensive={} i={}", expensive(), i);
        CAPTURE(i);
        CHECK(i >= 0);
    }
    CHECK(evals == 0);
}

TEST("runner/failure_formatting_and_require_unwind") {
    static i32 inner_dtors = 0;
    static i32 inner_sibling_ran = 0;
    inner_dtors = 0;
    inner_sibling_ran = 0;

    struct DtorProbe {
        ~DtorProbe() noexcept { ++inner_dtors; }
    };

    const test::TestCase cases[] = {
        {StrView("inner/decomposed_and_info"), StrView("synthetic.cpp"), 10, test::Tag::None,
         []() {
             const i32 idx = 7;
             CAPTURE(idx);
             INFO("outer ctx {}", StrView("alpha"));
             const test_fw::CustomPoint p1{1, 2};
             const test_fw::CustomPoint p2{1, 3};
             CHECK(p1 == p2, "point mismatch");

             Vec<i32> v1 = Vec<i32>::of(1, 2, 3);
             Vec<i32> v2 = Vec<i32>::of(1, 9, 3);
             CHECK(v1 == v2);

             Expected<i32, StrView> bad(unexpect, StrView("disk full"));
             CHECK_OK(bad);

             const test_fw::Color c = test_fw::Color::Red;
             CHECK(c == test_fw::Color::Blue);

             const test_fw::OpaqueThing o1{1};
             const test_fw::OpaqueThing o2{2};
             CHECK(o1 == o2);

             CHECK_NEAR(1.0, 2.0, 0.25);
         },
         nullptr},
        {StrView("inner/require_unwind_subcase"), StrView("synthetic.cpp"), 20, test::Tag::None,
         []() {
             DtorProbe probe;
             SUBCASE("aborts") {
                 REQUIRE(1 == 2);
                 FAIL("must not reach");
             }
             SUBCASE("sibling still runs") {
                 ++inner_sibling_ran;
                 CHECK(true);
             }
         },
         nullptr},
        {StrView("inner/skipped_case"), StrView("synthetic.cpp"), 30, test::Tag::None, []() { SKIP("not supported here"); }, nullptr},
        {StrView("inner/tag_skipped"), StrView("synthetic.cpp"), 40, test::Skip, []() { FAIL("should be skipped"); }, nullptr},
    };

    test::RunOptions opts;
    opts.jobs = 1;
    opts.color = 0;
    const test::RunSummary s = test::run_cases(Span<const test::TestCase>(cases), opts, true);

    CHECK(s.failed == 2);
    CHECK(s.skipped == 2);
    CHECK(s.passed == 0);
    CHECK(inner_dtors == 2);
    CHECK(inner_sibling_ran == 1);

    const StrView out = s.captured_output.view();
    CHECK(out.contains(StrView("(1, 2) == (1, 3)")));
    CHECK(out.contains(StrView("point mismatch")));
    CHECK(out.contains(StrView("idx = 7")));
    CHECK(out.contains(StrView("outer ctx alpha")));
    CHECK(out.contains(StrView("[1, 2, 3] == [1, 9, 3]")));
    CHECK(out.contains(StrView("Err(\"disk full\")")));
    CHECK(out.contains(StrView("enum(1) == enum(3)")));
    CHECK(out.contains(StrView("<unformattable> == <unformattable>")));
    CHECK(out.contains(StrView("|1 - 2| = 1 > 0.25")));
    CHECK(out.contains(StrView("[aborts]")));
    CHECK(!out.contains(StrView("must not reach")));
}

TEST("runner/parallel_execution") {
    static Atomic<i32> counter{0};
    counter.store(0, MemoryOrder::Relaxed);

    auto bump = []() {
        counter.fetch_add(1, MemoryOrder::Relaxed);
        CHECK(1 + 1 == 2);
    };
    const test::TestCase cases[] = {
        {StrView("par/0"), StrView("p.cpp"), 1, test::Tag::None, bump, nullptr},
        {StrView("par/1"), StrView("p.cpp"), 2, test::Tag::None, bump, nullptr},
        {StrView("par/2"), StrView("p.cpp"), 3, test::Tag::None, bump, nullptr},
        {StrView("par/3"), StrView("p.cpp"), 4, test::Tag::None, bump, nullptr},
        {StrView("par/4"), StrView("p.cpp"), 5, test::Tag::None, bump, nullptr},
        {StrView("par/5"), StrView("p.cpp"), 6, test::Tag::None, bump, nullptr},
        {StrView("par/6"), StrView("p.cpp"), 7, test::Tag::None, bump, nullptr},
        {StrView("par/7"), StrView("p.cpp"), 8, test::Tag::None, bump, nullptr},
    };
    test::RunOptions opts;
    opts.jobs = 4;
    opts.color = 0;
    const test::RunSummary s = test::run_cases(Span<const test::TestCase>(cases), opts, true);
    CHECK(s.passed == 8);
    CHECK(s.failed == 0);
    CHECK(s.assertions == 8);
    CHECK(counter.load(MemoryOrder::Relaxed) == 8);
}

// Clang attributes function-like macros to the closing parenthesis and
// ordinary calls to the first token of the callee.
constexpr u32 kLeafLine = __LINE__ + 4;

void leaf_helper(SourceLocation loc = SourceLocation::current()) {
    const auto guard = test::call_site(loc);
    CHECK(1 == 2, "leaf failure");
}

constexpr u32 kMiddleLine = __LINE__ + 5;

template <class T>
void middle_helper(T, SourceLocation loc = SourceLocation::current()) {
    const auto guard = test::call_site(loc);
    leaf_helper();
}

constexpr u32 kOuterLine = __LINE__ + 4;

void outer_case() {
    INFO("outer information");
    middle_helper(1);
    test::expect(false, "outside guards");
}

TEST("runner/call_site_chain") {
    const test::TestCase cases[] = {{"nested", __FILE__, __LINE__, test::Tag::None, outer_case}};
    const auto summary = test::run_cases(cases, {.jobs = 1, .color = 0}, true);
    CHECK(summary.failed == 1);
    CHECK(summary.assertions == 2);
    const auto out = summary.captured_output.view();
    const auto location = format("{}:{}:33 (leaf_helper)", __FILE__, kLeafLine);
    const auto callers =
        format("called from {}:{}:5 (middle_helper)\n  called from {}:{}:5 (outer_case)", __FILE__, kMiddleLine, __FILE__, kOuterLine);
    CHECK(out.contains(location), "{}", out);
    CHECK(out.contains(callers), "{}", out);
    CHECK(out.contains("leaf failure"));
    CHECK(out.contains("outer information"));
    const auto second = out.find("outside guards");
    REQUIRE(second.has_value());
    CHECK(!out.substr(*second).contains("called from"));
}

constexpr u32 kExpectLine = __LINE__ + 3;

void failed_expectations() {
    test::expect(false, "bad condition");
    test::expect_eq(test_fw::CustomPoint{2, 3}, test_fw::CustomPoint{4, 5}, "bad points");
    test::expect_eq(-1, ~u32{0}, "mixed signs");
    test::fail("explicit failure");
}

// clang-format off
constexpr u32 kSkipLine = __LINE__ + 2;
void skipped_case() {
    test::skip("unavailable");
}
// clang-format on

TEST("runner/macro_free_helpers") {
    const test::TestCase cases[] = {
        {"failures", __FILE__, __LINE__, test::Tag::None, failed_expectations},
        {"skip", __FILE__, __LINE__, test::Tag::None, skipped_case},
        {"pass", __FILE__, __LINE__, test::Tag::None,
         [] {
             const auto caller = test::call_site();
             if (!test::expect(true) || !test::expect_eq(3, 3u)) test::fail();
         }},
        {"legacy", __FILE__, __LINE__, test::Tag::None,
         [] { test::macro_rt::record_failure("old.cpp", 27, "legacy failure", {}, {}, false); }},
    };
    const auto summary = test::run_cases(cases, {.jobs = 1, .verbose = true, .color = 0}, true);
    CHECK(summary.failed == 2);
    CHECK(summary.skipped == 1);
    CHECK(summary.passed == 1);
    CHECK(summary.assertions == 7);
    const auto out = summary.captured_output.view();
    CHECK(out.contains("bad condition"));
    CHECK(out.contains("bad points"));
    CHECK(out.contains("(2, 3) == (4, 5)"));
    CHECK(out.contains("-1 == 4294967295"));
    CHECK(out.contains("explicit failure"));
    CHECK(out.contains("unavailable"));
    CHECK(out.contains("old.cpp:27"));
    for (u32 i = 0; i < 4; ++i) {
        CHECK(out.contains(format("{}:{}:5 (failed_expectations)", __FILE__, kExpectLine + i)), "{}", out);
    }
    CHECK(out.contains(format("{}:{}:5 (skipped_case)", __FILE__, kSkipLine)), "{}", out);
}

// clang-format off
constexpr u32 kPanicLine = __LINE__ + 2;
void panic_here() {
    loia::panic("caller");
}
constexpr u32 kAbortLine = __LINE__ + 2;
void abort_here() {
    loia::abort("caller");
}
constexpr u32 kCheckLine = __LINE__ + 2;
void check_here() {
    loia::check(false);
}
constexpr u32 kOomLine = __LINE__ + 2;
void oom_here() {
    loia::oom_abort();
}
constexpr u32 kAssertLine = __LINE__ + 2;
void assert_here() {
    LOIA_ASSERT(false);
}
// clang-format on

TEST("death/accurate_caller_locations") {
    loia::check(true);
    CHECK_DEATH(panic_here(), format("loia panic: caller\n  at {}:{}:5 (panic_here)", __FILE__, kPanicLine));
    CHECK_DEATH(abort_here(), format("loia abort: caller\n  at {}:{}:5 (abort_here)", __FILE__, kAbortLine));
    CHECK_DEATH(check_here(), format("loia panic: check failed\n  at {}:{}:5 (check_here)", __FILE__, kCheckLine));
    CHECK_DEATH(oom_here(), format("loia oom: out of memory\n  at {}:{}:5 (oom_here)", __FILE__, kOomLine));
    CHECK_DEATH(assert_here(), format("loia assert failed: {}:{}:22 (assert_here): false", __FILE__, kAssertLine));
    CHECK_DEATH(loia::macro_rt::assert_fail("legacy", "file.cpp", 44), "loia assert failed: file.cpp:44: legacy");
    CHECK_DEATH(loia::panic("trailing newline\n", SourceLocation("file.cpp", "", 23)), "loia panic: trailing newline\n  at file.cpp:23\n");
    CHECK_DEATH(loia::abort(), "loia abort\n");
    CHECK_DEATH(loia::panic(String::repeated('x', 1024), SourceLocation("end.cpp", "", 7)), "xxxx\n  at end.cpp:7\n");
}

[[noreturn]] void abort_with_marker() noexcept {
    loia::ignore = io::write_stderr(StrView("expected sigabrt needle\n"));
    ::abort();
}

#if defined(__linux__) && defined(__LP64__)
void verify_child_coredump_disabled() noexcept {
    constexpr int kPrGetDumpable = 3; // Linux UAPI PR_GET_DUMPABLE
    constexpr int kRlimitCore = 4;    // Linux asm-generic RLIMIT_CORE (x86_64/aarch64/riscv64)
    const int dumpable = ::prctl(kPrGetDumpable, 0UL, 0UL, 0UL, 0UL);
    loia_test_rlimit rl{1, 1};
    const int rl_rc = ::getrlimit(kRlimitCore, &rl);
    if (dumpable == 0 && rl_rc == 0 && rl.rlim_cur == 0 && rl.rlim_max == 0) {
        loia::ignore = io::write_stderr(StrView("coredump_disabled_ok\n"));
        ::_exit(1);
    }
    StrBuf diag;
    loia::format_to(diag, "unexpected child dump state: dumpable={} rl_rc={} cur={} max={}\n", dumpable, rl_rc,
                    static_cast<u64>(rl.rlim_cur), static_cast<u64>(rl.rlim_max));
    loia::ignore = io::write_stderr(diag.view());
    ::_exit(0);
}
#endif

TEST("death/panic_and_trap") {
    static_assert(loia::macro_rt::abi_version == 1);
    static_assert(loia::test::macro_rt::abi_version == 1);
    CHECK_DEATH(loia::panic("expected panic needle"), "expected panic needle");
    CHECK_DEATH(LOIA_ASSERT(false && "expected assert needle"), "loia assert failed:");
    CHECK_DEATH(loia::oom_abort(), "");
    CHECK_DEATH(loia::process::exit(7), "");
}

TEST("death/sigabrt_captures_stderr") { CHECK_DEATH(abort_with_marker(), "expected sigabrt needle"); }

#if defined(__linux__) && defined(__LP64__)
TEST("death/linux_child_disables_coredump") { CHECK_DEATH(verify_child_coredump_disabled(), "coredump_disabled_ok"); }
#endif

#if !defined(_WIN32)
void survive_with_marker() noexcept {
    loia::ignore = io::write_stderr(StrView("alive_diag"));
    ::_exit(0);
}

TEST("death/diagnostic_reports_signal_and_exit_code") {
    const test::TestCase cases[] = {
        {StrView("inner/sigabrt_mismatch"), StrView("synthetic.cpp"), 1, test::Tag::None,
         []() { CHECK_DEATH(abort_with_marker(), "missing_sig_needle"); }, nullptr},
        {StrView("inner/exit_mismatch"), StrView("synthetic.cpp"), 2, test::Tag::None,
         []() { CHECK_DEATH(loia::process::exit(7), "missing_exit_needle"); }, nullptr},
        {StrView("inner/survived_with_stderr"), StrView("synthetic.cpp"), 3, test::Tag::None,
         []() { CHECK_DEATH(survive_with_marker(), "never_matched"); }, nullptr},
        {StrView("inner/survived_quiet"), StrView("synthetic.cpp"), 4, test::Tag::None, []() { CHECK_DEATH(::_exit(0), "never_matched"); },
         nullptr},
    };

    test::RunOptions opts;
    opts.jobs = 1;
    opts.color = 0;
    const test::RunSummary s = test::run_cases(Span<const test::TestCase>(cases), opts, true);
    CHECK(s.failed == 4);
    const StrView out = s.captured_output.view();
    CHECK(out.contains(StrView("died (signal 6), but stderr did not contain \"missing_sig_needle\"")));
    CHECK(out.contains(StrView("died (exit 7), but stderr did not contain \"missing_exit_needle\"")));
    CHECK(out.contains(StrView("process exited 0 (did not die); stderr: \"alive_diag\"")));
    CHECK(out.contains(StrView("process exited 0 (did not die)\n")));
}
#endif

} // namespace
