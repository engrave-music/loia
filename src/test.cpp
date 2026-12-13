module;

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <stdio.h>
#include <stdlib.h>

#include <io.h>
#include <windows.h>
#else
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <signal.h>
#include <stdlib.h>

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/prctl.h>
#endif
#endif

module loia.test;

import loia.core;
import loia.text;
import loia.containers.seq;
import loia.sys;

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define LOIA_TEST_UNDER_SANITIZER 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define LOIA_TEST_UNDER_SANITIZER 1
#endif
#endif

namespace loia::test {

namespace {

struct Registry {
    Atomic<TestCase *> head{nullptr};
};

Registry &global_registry() noexcept {
    static Registry reg;
    return reg;
}

struct SubcaseId {
    const char *file = nullptr;
    i32 line = 0;
    String name{};

    bool operator==(const SubcaseId &o) const noexcept { return file == o.file && line == o.line && name == o.name; }
};

struct FailureEntry {
    String location;
    String callers;
    String subcase_path;
    String expr;
    String expanded;
    String msg;
    Vec<String> infos;
    bool fatal = false;
};

struct ExecContext {
    StrView test_name{};
    Vec<SubcaseId> active_subcases;
    Vec<Vec<SubcaseId>> completed_paths;
    detail::InfoNode *info_head = nullptr;
    CallSiteGuard *caller = nullptr;
    Vec<FailureEntry> failures;
    usize assertions = 0;
    u32 death_occ = 0;
    bool entered_new_leaf = false;
    bool has_unvisited_sibling = false;
    bool pass_aborted = false;
    bool pass_aborted_leaf_handled = false;
    bool skipped = false;
    String skip_reason{};
    String skip_location{};
};

thread_local ExecContext *t_ctx = nullptr;
thread_local const char *t_crash_name_ptr = nullptr;
thread_local usize t_crash_name_len = 0;

struct ContextScope {
    ExecContext *prev_ctx;
    const char *prev_name_ptr;
    usize prev_name_len;

    explicit ContextScope(ExecContext *ctx) noexcept : prev_ctx(t_ctx), prev_name_ptr(t_crash_name_ptr), prev_name_len(t_crash_name_len) {
        t_ctx = ctx;
        t_crash_name_ptr = ctx->test_name.data();
        t_crash_name_len = ctx->test_name.size();
    }

    ~ContextScope() noexcept {
        t_ctx = prev_ctx;
        t_crash_name_ptr = prev_name_ptr;
        t_crash_name_len = prev_name_len;
    }
};

bool path_equals(const Vec<SubcaseId> &a, const Vec<SubcaseId> &b) noexcept {
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i) {
        if (!(a[i] == b[i])) return false;
    }
    return true;
}

bool path_is_completed(const Vec<Vec<SubcaseId>> &completed, const Vec<SubcaseId> &candidate) noexcept {
    for (const auto &p : completed) {
        if (path_equals(p, candidate)) return true;
    }
    return false;
}

String join_subcase_path(const Vec<SubcaseId> &stack) noexcept {
    StrBuf out;
    for (usize i = 0; i < stack.size(); ++i) {
        if (i > 0) out.append(StrView(" > "));
        out.append(stack[i].name.view());
    }
    return out.take();
}

void append_hex_byte(StrBuf &out, u8 b) noexcept {
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back(kHex[(b >> 4) & 0xFu]);
    out.push_back(kHex[b & 0xFu]);
}

void append_escaped_char_body(StrBuf &out, char c) noexcept {
    switch (c) {
        case '\n': out.append(StrView("\\n")); break;
        case '\r': out.append(StrView("\\r")); break;
        case '\t': out.append(StrView("\\t")); break;
        case '\\': out.append(StrView("\\\\")); break;
        case '\"': out.append(StrView("\\\"")); break;
        case '\0': out.append(StrView("\\0")); break;
        default: {
            const u8 u = static_cast<u8>(c);
            if (u >= 0x20u && u <= 0x7Eu) {
                out.push_back(c);
            } else {
                out.append(StrView("\\x"));
                append_hex_byte(out, u);
            }
            break;
        }
    }
}

bool glob_match(StrView pattern, StrView text) noexcept {
    usize pi = 0;
    usize ti = 0;
    usize star_p = static_cast<usize>(-1);
    usize star_t = 0;
    while (ti < text.size()) {
        if (pi < pattern.size() && (pattern[pi] == '?' || pattern[pi] == text[ti])) {
            ++pi;
            ++ti;
        } else if (pi < pattern.size() && pattern[pi] == '*') {
            star_p = pi++;
            star_t = ti;
        } else if (star_p != static_cast<usize>(-1)) {
            pi = star_p + 1;
            ti = ++star_t;
        } else {
            return false;
        }
    }
    while (pi < pattern.size() && pattern[pi] == '*') ++pi;
    return pi == pattern.size();
}

bool detect_color(i8 color_pref) noexcept {
    if (color_pref == 0) return false;
    if (color_pref > 0) return true;
    if (env::has(StrView("NO_COLOR"))) return false;
#if defined(_WIN32)
    if (!_isatty(_fileno(stdout))) return false;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h == nullptr || h == INVALID_HANDLE_VALUE) return false;
    DWORD mode = 0;
    if (!GetConsoleMode(h, &mode)) return false;
    if ((mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING) == 0) {
        SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    return true;
#else
    return ::isatty(STDOUT_FILENO) != 0;
#endif
}

struct Palette {
    StrView reset{};
    StrView bold{};
    StrView dim{};
    StrView red{};
    StrView green{};
    StrView yellow{};
    StrView cyan{};

    static Palette make(bool enabled) noexcept {
        if (!enabled) return {};
        return {
            StrView("\x1b[0m"),  StrView("\x1b[1m"),  StrView("\x1b[2m"),  StrView("\x1b[31m"),
            StrView("\x1b[32m"), StrView("\x1b[33m"), StrView("\x1b[36m"),
        };
    }
};

#if !defined(LOIA_TEST_UNDER_SANITIZER)
#if defined(_WIN32)
void write_raw_stderr(const char *s, usize n) noexcept {
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE && n > 0) {
        DWORD written = 0;
        WriteFile(h, s, static_cast<DWORD>(n), &written, nullptr);
    }
}

LONG WINAPI crash_exception_filter(EXCEPTION_POINTERS *) noexcept {
    if (t_crash_name_ptr && t_crash_name_len > 0) {
        static constexpr char kPrefix[] = "\n[loia::test] CRASH in test: ";
        static constexpr char kSuffix[] = "\n";
        write_raw_stderr(kPrefix, sizeof(kPrefix) - 1);
        write_raw_stderr(t_crash_name_ptr, t_crash_name_len);
        write_raw_stderr(kSuffix, sizeof(kSuffix) - 1);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

struct CrashHandlerScope {
    LPTOP_LEVEL_EXCEPTION_FILTER prev = nullptr;

    CrashHandlerScope() noexcept : prev(SetUnhandledExceptionFilter(&crash_exception_filter)) {}

    ~CrashHandlerScope() noexcept { SetUnhandledExceptionFilter(prev); }
};
#else
void crash_signal_handler(int sig) noexcept {
    if (t_crash_name_ptr && t_crash_name_len > 0) {
        static constexpr char kPrefix[] = "\n[loia::test] CRASH in test: ";
        static constexpr char kSuffix[] = "\n";
        loia::ignore = ::write(STDERR_FILENO, kPrefix, sizeof(kPrefix) - 1);
        loia::ignore = ::write(STDERR_FILENO, t_crash_name_ptr, t_crash_name_len);
        loia::ignore = ::write(STDERR_FILENO, kSuffix, sizeof(kSuffix) - 1);
    }
    ::raise(sig);
}

struct CrashHandlerScope {
    static constexpr int kSigs[5] = {SIGSEGV, SIGABRT, SIGILL, SIGFPE, SIGBUS};
    struct sigaction prev[5]{};

    CrashHandlerScope() noexcept {
        struct sigaction sa{};
        sa.sa_handler = &crash_signal_handler;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESETHAND;
        for (usize i = 0; i < 5; ++i) {
            ::sigaction(kSigs[i], &sa, &prev[i]);
        }
    }

    ~CrashHandlerScope() noexcept {
        for (usize i = 0; i < 5; ++i) {
            ::sigaction(kSigs[i], &prev[i], nullptr);
        }
    }
};
#endif
#else
struct CrashHandlerScope {};
#endif

struct CaseResult {
    StrView name{};
    StrView file{};
    i32 line = 0;
    bool passed = false;
    bool skipped = false;
    String skip_reason{};
    String skip_location{};
    usize assertions = 0;
    i64 elapsed_ns = 0;
    Vec<FailureEntry> failures;
};

CaseResult run_single_case(const TestCase &tc, bool fail_fast) noexcept {
    CaseResult res;
    res.name = tc.name;
    res.file = tc.file;
    res.line = tc.line;

    ExecContext ctx;
    ctx.test_name = tc.name;

    const TimePoint t0 = SteadyClock::now();
    {
        ContextScope scope(&ctx);
        for (;;) {
            ctx.active_subcases.clear();
            ctx.info_head = nullptr;
            ctx.entered_new_leaf = false;
            ctx.has_unvisited_sibling = false;
            ctx.pass_aborted = false;
            ctx.pass_aborted_leaf_handled = false;

#if defined(__cpp_exceptions)
            try {
                tc.fn();
            } catch (...) {
                macro_rt::record_failure(tc.file.data(), tc.line, StrView("unexpected C++ exception"), StrView(), StrView(), true);
            }
#else
            tc.fn();
#endif

            if (!ctx.has_unvisited_sibling) break;
            if (fail_fast && !ctx.failures.empty()) break;
        }
    }
    res.elapsed_ns = t0.elapsed().as_ns();
    res.assertions = ctx.assertions;
    res.failures = loia::move(ctx.failures);
    res.skipped = ctx.skipped && res.failures.empty();
    res.skip_reason = loia::move(ctx.skip_reason);
    res.skip_location = loia::move(ctx.skip_location);
    res.passed = res.failures.empty() && !res.skipped;
    return res;
}

void format_duration(StrBuf &out, i64 ns) noexcept {
    if (ns < 1'000) {
        loia::format_to(out, "{} ns", ns);
    } else if (ns < 1'000'000) {
        loia::format_to(out, "{:.2f} us", static_cast<f64>(ns) * 1e-3);
    } else if (ns < 1'000'000'000LL) {
        loia::format_to(out, "{:.2f} ms", static_cast<f64>(ns) * 1e-6);
    } else {
        loia::format_to(out, "{:.3f} s", static_cast<f64>(ns) * 1e-9);
    }
}

void format_failures(StrBuf &out, const CaseResult &res, const Palette &pal) noexcept {
    for (const auto &f : res.failures) {
        loia::format_to(out, "{}{}FAIL{} {}", pal.bold, pal.red, pal.reset, res.name);
        if (!f.subcase_path.empty()) {
            loia::format_to(out, " {}[{}]{}", pal.cyan, f.subcase_path, pal.reset);
        }
        loia::format_to(out, "\n  {}{}{}\n", pal.dim, f.location, pal.reset);
        loia::format_to(out, "  {}: {}\n", f.fatal ? "REQUIRE" : "CHECK", f.expr);
        if (!f.expanded.empty()) {
            loia::format_to(out, "  expanded: {}{}{}\n", pal.yellow, f.expanded, pal.reset);
        }
        if (!f.msg.empty()) {
            loia::format_to(out, "  message:  {}\n", f.msg);
        }
        out.append(f.callers.view());
        for (const auto &info : f.infos) {
            loia::format_to(out, "  info:     {}\n", info);
        }
    }
}

void append_tags_str(StrBuf &out, Tag tags) noexcept {
    bool first = true;
    auto emit = [&](StrView name) {
        out.append(first ? StrView(" [") : StrView(", "));
        out.append(name);
        first = false;
    };
    if (has_tag(tags, Tag::Serial)) emit(StrView("serial"));
    if (has_tag(tags, Tag::Slow)) emit(StrView("slow"));
    if (has_tag(tags, Tag::Skip)) emit(StrView("skip"));
    if (!first) out.push_back(']');
}

bool parse_tag_name(StrView name, Tag &out) noexcept {
    if (name == StrView("serial")) {
        out = Tag::Serial;
        return true;
    }
    if (name == StrView("slow")) {
        out = Tag::Slow;
        return true;
    }
    if (name == StrView("skip")) {
        out = Tag::Skip;
        return true;
    }
    return false;
}

bool parse_u64_strict(StrView sv, u64 &out) noexcept {
    if (sv.empty()) return false;
    u64 v = 0;
    for (usize i = 0; i < sv.size(); ++i) {
        const char c = sv[i];
        if (c < '0' || c > '9') return false;
        const u64 d = static_cast<u64>(c - '0');
        if (v > ((~u64{0}) - d) / 10u) return false;
        v = v * 10u + d;
    }
    out = v;
    return true;
}

bool parse_u32_strict(StrView sv, u32 &out) noexcept {
    u64 v = 0;
    if (!parse_u64_strict(sv, v) || v > 0xFFFFFFFFu) return false;
    out = static_cast<u32>(v);
    return true;
}

void print_help(StrBuf &out) noexcept {
    out.append(StrView("loia::test runner options:\n"
                       "  -f, --filter=<glob>      Run tests matching glob (repeatable, * and ?)\n"
                       "  -x, --exclude=<glob>     Exclude tests matching glob (repeatable)\n"
                       "      --tag=<tag>          Only run tests with tag (serial|slow|skip)\n"
                       "      --exclude-tag=<tag>  Exclude tests with tag (serial|slow|skip)\n"
                       "      --include-skipped    Include tests tagged Skip\n"
                       "  -j, --jobs=<N|auto>      Worker threads (default: auto)\n"
                       "      --shard=<idx>/<tot>  Run deterministic shard idx of tot\n"
                       "      --shuffle[=<seed>]   Randomize test order\n"
                       "      --repeat=<N>         Repeat run N times (default: 1)\n"
                       "      --fail-fast          Stop scheduling tests after first failure\n"
                       "      --list               List matching tests and exit\n"
                       "  -v, --verbose            Print each test result and duration\n"
                       "      --slowest=<N>        Print the N slowest tests\n"
                       "      --color=<mode>       auto | always | never\n"
                       "  -q, --quiet              Only print failures\n"
                       "  -h, --help               Show this help\n"));
}

RunSummary execute_filtered_cases(const Vec<TestCase> &cases, const RunOptions &opts, bool capture_output) noexcept {
    RunSummary summary;
    StrBuf out;
    const Palette pal = Palette::make(!capture_output && detect_color(opts.color));

    if (opts.list_only) {
        for (const auto &tc : cases) {
            out.append(tc.name);
            append_tags_str(out, tc.tags);
            out.push_back('\n');
        }
        summary.total = cases.size();
        if (capture_output) {
            summary.captured_output = out.take();
        } else {
            loia::ignore = io::write_stdout(out.view());
        }
        return summary;
    }

    Vec<const TestCase *> parallel_cases;
    Vec<const TestCase *> serial_cases;
    parallel_cases.reserve(cases.size());
    for (const auto &tc : cases) {
        if (has_tag(tc.tags, Tag::Skip) && !opts.include_skipped) {
            ++summary.total;
            ++summary.skipped;
            continue;
        }
        if (has_tag(tc.tags, Tag::Serial)) {
            serial_cases.push_back(&tc);
        } else {
            parallel_cases.push_back(&tc);
        }
    }

    const u32 hw = Thread::hardware_concurrency();
    u32 jobs = opts.jobs == 0 ? (hw == 0 ? 1u : hw) : opts.jobs;
    if (jobs < 1) jobs = 1;
    const u32 worker_count = parallel_cases.size() >= 2 && jobs > 1 ?
                                 (static_cast<usize>(jobs) < parallel_cases.size() ? jobs : static_cast<u32>(parallel_cases.size())) :
                                 1u;

    [[maybe_unused]] CrashHandlerScope crash_scope;
    const TimePoint run_t0 = SteadyClock::now();

    Vec<CaseResult> all_results;
    all_results.reserve(parallel_cases.size() + serial_cases.size());

    const u32 repeats = opts.repeat == 0 ? 1u : opts.repeat;
    bool stopped_early = false;

    if (worker_count > 1 && repeats > 1 && serial_cases.empty()) {
        const usize total_runs = static_cast<usize>(repeats) * parallel_cases.size();
        Vec<CaseResult> par_results;
        par_results.resize(total_runs);
        Atomic<usize> next_idx{0};
        Atomic<bool> any_failed{false};

        auto worker_fn = [&]() noexcept {
            for (;;) {
                if (opts.fail_fast && any_failed.load(MemoryOrder::Relaxed)) break;
                const usize i = next_idx.fetch_add(1, MemoryOrder::Relaxed);
                if (i >= total_runs) break;
                par_results[i] = run_single_case(*parallel_cases[i % parallel_cases.size()], opts.fail_fast);
                if (!par_results[i].failures.empty()) {
                    any_failed.store(true, MemoryOrder::Relaxed);
                }
            }
        };

        Vec<Thread> workers;
        workers.reserve(worker_count);
        for (u32 w = 0; w < worker_count; ++w) {
            workers.emplace_back(worker_fn);
        }
        for (auto &t : workers) t.join();

        all_results.reserve(total_runs);
        for (usize i = 0; i < par_results.size(); ++i) {
            if (par_results[i].name.empty()) continue;
            all_results.push_back(loia::move(par_results[i]));
        }
    } else {
        for (u32 rep = 0; rep < repeats && !stopped_early; ++rep) {
            Vec<CaseResult> par_results;
            par_results.resize(parallel_cases.size());
            Atomic<usize> next_idx{0};
            Atomic<bool> any_failed{false};

            auto worker_fn = [&]() noexcept {
                for (;;) {
                    if (opts.fail_fast && any_failed.load(MemoryOrder::Relaxed)) break;
                    const usize i = next_idx.fetch_add(1, MemoryOrder::Relaxed);
                    if (i >= parallel_cases.size()) break;
                    par_results[i] = run_single_case(*parallel_cases[i], opts.fail_fast);
                    if (!par_results[i].failures.empty()) {
                        any_failed.store(true, MemoryOrder::Relaxed);
                    }
                }
            };

            if (worker_count <= 1) {
                worker_fn();
            } else {
                Vec<Thread> workers;
                workers.reserve(worker_count);
                for (u32 w = 0; w < worker_count; ++w) {
                    workers.emplace_back(worker_fn);
                }
                for (auto &t : workers) t.join();
            }

            for (usize i = 0; i < par_results.size(); ++i) {
                if (par_results[i].name.empty()) continue; // skipped due to --fail-fast
                all_results.push_back(loia::move(par_results[i]));
            }

            if (opts.fail_fast && any_failed.load(MemoryOrder::Relaxed)) {
                stopped_early = true;
                break;
            }

            for (const TestCase *tc : serial_cases) {
                CaseResult r = run_single_case(*tc, opts.fail_fast);
                const bool failed = !r.failures.empty();
                all_results.push_back(loia::move(r));
                if (opts.fail_fast && failed) {
                    stopped_early = true;
                    break;
                }
            }
        }
    }

    summary.elapsed_ns = run_t0.elapsed().as_ns();

    for (const auto &r : all_results) {
        ++summary.total;
        summary.assertions += r.assertions;
        if (!r.failures.empty()) {
            ++summary.failed;
            format_failures(out, r, pal);
        } else if (r.skipped) {
            ++summary.skipped;
            if (opts.verbose) {
                loia::format_to(out, "{}SKIP{} {}", pal.yellow, pal.reset, r.name);
                if (!r.skip_reason.empty()) {
                    loia::format_to(out, " ({})", r.skip_reason);
                }
                if (!r.skip_location.empty()) loia::format_to(out, " at {}", r.skip_location);
                out.push_back('\n');
            }
        } else {
            ++summary.passed;
            if (opts.verbose) {
                loia::format_to(out, "{}PASS{} {} {}(", pal.green, pal.reset, r.name, pal.dim);
                format_duration(out, r.elapsed_ns);
                loia::format_to(out, "){}\n", pal.reset);
            }
        }
    }

    if (opts.slowest > 0 && !all_results.empty()) {
        Vec<usize> order;
        order.reserve(all_results.size());
        for (usize i = 0; i < all_results.size(); ++i) order.push_back(i);
        loia::sort(order.begin(), order.end(),
                   [&](usize a, usize b) noexcept { return all_results[a].elapsed_ns > all_results[b].elapsed_ns; });
        const usize top = static_cast<usize>(opts.slowest) < order.size() ? static_cast<usize>(opts.slowest) : order.size();
        loia::format_to(out, "\n{}Slowest {} test(s):{}\n", pal.bold, static_cast<u64>(top), pal.reset);
        for (usize i = 0; i < top; ++i) {
            const auto &r = all_results[order[i]];
            out.append(StrView("  "));
            format_duration(out, r.elapsed_ns);
            loia::format_to(out, "  {}\n", r.name);
        }
    }

    if (!opts.quiet || summary.failed > 0) {
        const StrView status_color = summary.failed > 0 ? pal.red : pal.green;
        loia::format_to(out, "{}{}[loia::test]{} {} passed, {} failed", pal.bold, status_color, pal.reset, static_cast<u64>(summary.passed),
                        static_cast<u64>(summary.failed));
        if (summary.skipped > 0) {
            loia::format_to(out, ", {} skipped", static_cast<u64>(summary.skipped));
        }
        loia::format_to(out, " ({} assertions) in ", static_cast<u64>(summary.assertions));
        format_duration(out, summary.elapsed_ns);
        if (worker_count > 1) {
            loia::format_to(out, " ({} threads)", worker_count);
        }
        if (opts.shuffle) {
            loia::format_to(out, " [seed={}]", opts.shuffle_seed);
        }
        out.push_back('\n');
    }

    if (capture_output) {
        summary.captured_output = out.take();
    } else if (!out.empty()) {
        loia::ignore = io::write_stdout(out.view());
    }

    return summary;
}

void append_location(StrBuf &out, SourceLocation loc) {
    loia::format_to(out, "{}", loc);
    if (loc.valid() && *loc.function_name()) loia::format_to(out, " ({})", StrView(loc.function_name()));
}

} // namespace

CallSiteGuard::CallSiteGuard(SourceLocation loc) noexcept : loc_(loc) {
    if (t_ctx) prev_ = loia::exchange(t_ctx->caller, this);
}

CallSiteGuard::~CallSiteGuard() noexcept {
    if (t_ctx && t_ctx->caller == this) t_ctx->caller = prev_;
}

namespace macro_rt {

void register_test(TestCase *tc) noexcept {
    auto &head = global_registry().head;
    TestCase *expected = head.load(MemoryOrder::Relaxed);
    do {
        tc->next = expected;
    } while (!head.compare_exchange_weak(expected, tc, MemoryOrder::Release, MemoryOrder::Relaxed));
}

void record_pass() noexcept {
    if (t_ctx) ++t_ctx->assertions;
}

void record_failure(const char *file, i32 line, StrView expr, StrView expanded, StrView msg, bool fatal) noexcept {
    record_failure(legacy_location(file, line), expr, expanded, msg, fatal);
}

void record_failure(SourceLocation loc, StrView expr, StrView expanded, StrView msg, bool fatal) noexcept {
    StrBuf location;
    append_location(location, loc);
    if (!t_ctx) {
        StrBuf buf;
        loia::format_to(buf, "[loia::test] assertion outside test at {}: {} ({})\n", location.view(), expr, expanded);
        loia::ignore = io::write_stderr(buf.view());
        return;
    }
    ++t_ctx->assertions;
    FailureEntry entry;
    entry.location = location.take();
    StrBuf callers;
    for (auto *guard = t_ctx->caller; guard; guard = guard->prev_) {
        if (!guard->loc_.valid()) continue;
        callers.append("  called from ");
        append_location(callers, guard->loc_);
        callers.push_back('\n');
    }
    entry.callers = callers.take();
    entry.subcase_path = join_subcase_path(t_ctx->active_subcases);
    entry.expr = String(expr);
    entry.expanded = String(expanded);
    entry.msg = String(msg);
    entry.fatal = fatal;

    // Collect lazy INFO/CAPTURE chain in outermost-to-innermost order.
    Vec<InfoNode *> nodes;
    for (InfoNode *n = t_ctx->info_head; n != nullptr; n = n->prev) {
        nodes.push_back(n);
    }
    entry.infos.reserve(nodes.size());
    for (usize i = nodes.size(); i > 0; --i) {
        StrBuf ibuf;
        nodes[i - 1]->format(nodes[i - 1]->ctx, ibuf);
        entry.infos.push_back(ibuf.take());
    }
    t_ctx->failures.push_back(loia::move(entry));
    if (fatal) {
        t_ctx->pass_aborted = true;
    }
}

void record_skip(const char *file, i32 line, StrView reason) noexcept { record_skip(legacy_location(file, line), reason); }

void record_skip(SourceLocation loc, StrView reason) noexcept {
    if (!t_ctx) return;
    StrBuf location;
    append_location(location, loc);
    t_ctx->skip_location = location.take();
    t_ctx->skipped = true;
    t_ctx->skip_reason = String(reason);
    t_ctx->pass_aborted = true;
}

void push_info(InfoNode *node) noexcept {
    if (!t_ctx) return;
    node->prev = t_ctx->info_head;
    t_ctx->info_head = node;
}

void pop_info(InfoNode *node) noexcept {
    if (!t_ctx) return;
    t_ctx->info_head = node->prev;
}

bool subcase_enter(const char *file, i32 line, StrView name) noexcept {
    if (!t_ctx) return true;
    Vec<SubcaseId> candidate;
    candidate.reserve(t_ctx->active_subcases.size() + 1);
    for (const auto &s : t_ctx->active_subcases) {
        candidate.push_back(SubcaseId{s.file, s.line, String(s.name.view())});
    }
    candidate.push_back(SubcaseId{file, line, String(name)});

    if (path_is_completed(t_ctx->completed_paths, candidate)) {
        return false;
    }
    if (t_ctx->entered_new_leaf) {
        t_ctx->has_unvisited_sibling = true;
        return false;
    }
    t_ctx->active_subcases.push_back(SubcaseId{file, line, String(name)});
    return true;
}

void subcase_exit() noexcept {
    if (!t_ctx || t_ctx->active_subcases.empty()) return;
    if (t_ctx->pass_aborted && !t_ctx->pass_aborted_leaf_handled) {
        Vec<SubcaseId> finished;
        finished.reserve(t_ctx->active_subcases.size());
        for (const auto &s : t_ctx->active_subcases) {
            finished.push_back(SubcaseId{s.file, s.line, String(s.name.view())});
        }
        t_ctx->completed_paths.push_back(loia::move(finished));
        t_ctx->pass_aborted_leaf_handled = true;
        t_ctx->has_unvisited_sibling = true;
    } else if (!t_ctx->has_unvisited_sibling) {
        Vec<SubcaseId> finished;
        finished.reserve(t_ctx->active_subcases.size());
        for (const auto &s : t_ctx->active_subcases) {
            finished.push_back(SubcaseId{s.file, s.line, String(s.name.view())});
        }
        t_ctx->completed_paths.push_back(loia::move(finished));
    }
    t_ctx->entered_new_leaf = true;
    t_ctx->active_subcases.pop_back();
}

void format_escaped_str(StrBuf &out, StrView s) noexcept {
    out.push_back('"');
    for (usize i = 0; i < s.size(); ++i) {
        append_escaped_char_body(out, s[i]);
    }
    out.push_back('"');
}

#if defined(_WIN32)
struct DeathChildConfig {
    bool active = false;
    String target_name{};
    String target_file{};
    i32 target_line = 0;
    u32 target_occ = 0;
};

DeathChildConfig &death_child_config() noexcept {
    static DeathChildConfig cfg;
    return cfg;
}

Mutex<void> &death_spawn_mutex() noexcept {
    static Mutex<void> mu;
    return mu;
}
#endif

void format_escaped_char(StrBuf &out, char c) noexcept {
    out.push_back('\'');
    if (c == '\'') {
        out.append(StrView("\\'"));
    } else {
        append_escaped_char_body(out, c);
    }
    out.push_back('\'');
}

DeathAction death_begin(const char *file, i32 line, u32 &out_occ) noexcept {
    if (t_ctx) {
        out_occ = ++t_ctx->death_occ;
    } else {
        out_occ = 1;
    }
#if defined(_WIN32)
    const auto &cfg = death_child_config();
    if (cfg.active) {
        if (cfg.target_file.view() == StrView(file) && cfg.target_line == line && cfg.target_occ == out_occ) {
            return DeathAction::ChildExecute;
        }
        return DeathAction::ChildSkip;
    }
#else
    loia::ignore = file;
    loia::ignore = line;
#endif
    return DeathAction::ParentRun;
}

[[noreturn]] void death_child_survived() noexcept { ::_exit(0); }

void death_run_parent(const char *file, i32 line, u32 occ, StrView expr, StrView expected_substr, StrView msg, void (*fn)(const void *),
                      const void *fn_ctx) noexcept {
    death_run_parent(legacy_location(file, line), occ, expr, expected_substr, msg, fn, fn_ctx);
}

void death_run_parent(SourceLocation loc, u32 occ, StrView expr, StrView expected_substr, StrView msg, void (*fn)(const void *),
                      const void *fn_ctx) noexcept {
    bool died = false;
    bool died_by_signal = false;
    u32 death_code = 0;
    String stderr_text;

#if defined(_WIN32)
    loia::ignore = fn;
    loia::ignore = fn_ctx;
    if (!t_ctx) {
        record_failure(loc, expr, StrView("CHECK_DEATH must run inside a TEST"), msg, false);
        return;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        record_failure(loc, expr, StrView("CreatePipe failed for death test"), msg, false);
        return;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    const wchar_t *raw_cmd = GetCommandLineW();
    usize cmd_len = 0;
    while (raw_cmd[cmd_len] != L'\0') ++cmd_len;
    Vec<wchar_t> cmd_buf;
    cmd_buf.resize(cmd_len + 1);
    for (usize i = 0; i <= cmd_len; ++i) cmd_buf[i] = raw_cmd[i];

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;

    PROCESS_INFORMATION pi{};
    BOOL created = FALSE;
    {
        auto lock = death_spawn_mutex().lock();
        StrBuf line_buf;
        loia::format_to(line_buf, "{}", loc.line());
        StrBuf occ_buf;
        loia::format_to(occ_buf, "{}", occ);
        loia::ignore = env::set(StrView("LOIA_TEST_DEATH_TARGET"), t_ctx->test_name);
        loia::ignore = env::set(StrView("LOIA_TEST_DEATH_FILE"), StrView(loc.file_name()));
        loia::ignore = env::set(StrView("LOIA_TEST_DEATH_LINE"), line_buf.view());
        loia::ignore = env::set(StrView("LOIA_TEST_DEATH_OCC"), occ_buf.view());

        created = CreateProcessW(nullptr, cmd_buf.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi);

        loia::ignore = env::unset(StrView("LOIA_TEST_DEATH_TARGET"));
        loia::ignore = env::unset(StrView("LOIA_TEST_DEATH_FILE"));
        loia::ignore = env::unset(StrView("LOIA_TEST_DEATH_LINE"));
        loia::ignore = env::unset(StrView("LOIA_TEST_DEATH_OCC"));
    }

    CloseHandle(write_pipe);
    if (!created) {
        CloseHandle(read_pipe);
        record_failure(loc, expr, StrView("CreateProcessW failed for death test"), msg, false);
        return;
    }

    StrBuf cap;
    char chunk[1024];
    DWORD nread = 0;
    while (ReadFile(read_pipe, chunk, sizeof(chunk), &nread, nullptr) && nread > 0) {
        cap.append(chunk, static_cast<usize>(nread));
    }
    CloseHandle(read_pipe);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 0;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    died = (exit_code != 0);
    death_code = static_cast<u32>(exit_code);
    stderr_text = cap.take();
#else
    loia::ignore = occ;
    int fds[2]{-1, -1};
#if defined(__linux__)
    if (::pipe2(fds, O_CLOEXEC) != 0) {
        record_failure(loc, expr, StrView("pipe2() failed for death test"), msg, false);
        return;
    }
#else
    if (::pipe(fds) != 0) {
        record_failure(loc, expr, StrView("pipe() failed for death test"), msg, false);
        return;
    }
    if (::fcntl(fds[0], F_SETFD, FD_CLOEXEC) != 0 || ::fcntl(fds[1], F_SETFD, FD_CLOEXEC) != 0) {
        ::close(fds[0]);
        ::close(fds[1]);
        record_failure(loc, expr, StrView("fcntl(FD_CLOEXEC) failed for death test"), msg, false);
        return;
    }
#endif
    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(fds[0]);
        ::close(fds[1]);
        record_failure(loc, expr, StrView("fork() failed for death test"), msg, false);
        return;
    }
    if (pid == 0) {
        ::close(fds[0]);
        if (fds[1] != STDERR_FILENO) {
            loia::ignore = ::dup2(fds[1], STDERR_FILENO);
            ::close(fds[1]);
        } else {
            loia::ignore = ::fcntl(STDERR_FILENO, F_SETFD, 0);
        }
        // setrlimit(RLIMIT_CORE, {0, 0}) suppresses file-based core dumps (and covers non-Linux POSIX);
        // Linux prctl(PR_SET_DUMPABLE, 0) also prevents piped core_pattern handlers (e.g. apport / systemd-coredump) from stalling on SIGABRT.
        struct rlimit rl{0, 0};
        loia::ignore = ::setrlimit(RLIMIT_CORE, &rl);
#if defined(__linux__)
        loia::ignore = ::prctl(PR_SET_DUMPABLE, 0UL, 0UL, 0UL, 0UL);
#endif
        // Clear crash-name so the parent doesn't get confused by our own banner, and restore default signals.
        t_crash_name_ptr = nullptr;
        t_crash_name_len = 0;
        static constexpr int kSigs[5] = {SIGSEGV, SIGABRT, SIGILL, SIGFPE, SIGBUS};
        for (int s : kSigs) ::signal(s, SIG_DFL);
        fn(fn_ctx);
        ::_exit(0);
    }
    ::close(fds[1]);
    StrBuf cap;
    char chunk[1024];
    for (;;) {
        const isize n = ::read(fds[0], chunk, sizeof(chunk));
        if (n > 0) {
            cap.append(chunk, static_cast<usize>(n));
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    ::close(fds[0]);

    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (WIFSIGNALED(status)) {
        died = true;
        died_by_signal = true;
        death_code = static_cast<u32>(WTERMSIG(status));
    } else if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
        died = true;
        death_code = static_cast<u32>(WEXITSTATUS(status));
    }
    stderr_text = cap.take();
#endif

    if (died && (expected_substr.empty() || stderr_text.view().contains(expected_substr))) [[likely]] {
        record_pass();
        return;
    }

    StrBuf expanded;
    if (!died) {
        if (!stderr_text.empty()) {
            loia::format_to(expanded, "process exited 0 (did not die); stderr: \"{}\"", stderr_text.view());
        } else {
            expanded.append(StrView("process exited 0 (did not die)"));
        }
    } else if (died_by_signal) {
        loia::format_to(expanded, "died (signal {}), but stderr did not contain \"{}\"; got: \"{}\"", death_code, expected_substr,
                        stderr_text.view());
    } else {
        loia::format_to(expanded, "died (exit {}), but stderr did not contain \"{}\"; got: \"{}\"", death_code, expected_substr,
                        stderr_text.view());
    }
    record_failure(loc, expr, expanded.view(), msg, false);
}

} // namespace macro_rt

bool current_failed() noexcept { return t_ctx != nullptr && !t_ctx->failures.empty(); }

RunSummary run_cases(Span<const TestCase> cases, const RunOptions &opts, bool capture_output) noexcept {
    Vec<TestCase> list;
    list.reserve(cases.size());
    for (const auto &tc : cases) list.push_back(tc);
    return execute_filtered_cases(list, opts, capture_output);
}

int run_all(int argc, char **argv) noexcept {
    RunOptions opts;
    Vec<StrView> includes;
    Vec<StrView> excludes;
    Tag require_tags = Tag::None;
    Tag exclude_tags = Tag::None;

#if defined(_WIN32)
    if (auto dt = env::get(StrView("LOIA_TEST_DEATH_TARGET"))) {
        auto &cfg = macro_rt::death_child_config();
        cfg.active = true;
        cfg.target_name = loia::move(*dt);
        if (auto df = env::get(StrView("LOIA_TEST_DEATH_FILE"))) cfg.target_file = loia::move(*df);
        if (auto dl = env::get(StrView("LOIA_TEST_DEATH_LINE"))) {
            u32 v = 0;
            if (parse_u32_strict(dl->view(), v)) cfg.target_line = static_cast<i32>(v);
        }
        if (auto docc = env::get(StrView("LOIA_TEST_DEATH_OCC"))) {
            u32 v = 0;
            if (parse_u32_strict(docc->view(), v)) cfg.target_occ = v;
        }
        SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);

        Vec<TestCase> target_only;
        for (TestCase *p = global_registry().head.load(MemoryOrder::Acquire); p != nullptr; p = p->next) {
            if (p->name == cfg.target_name.view()) {
                target_only.push_back(*p);
                break;
            }
        }
        opts.jobs = 1;
        opts.quiet = true;
        opts.color = 0;
        opts.include_skipped = true;
        loia::ignore = execute_filtered_cases(target_only, opts, false);
        return 0;
    }
#endif

    // Support Bazel's standard sharding protocol env vars (TEST_SHARD_INDEX / TEST_TOTAL_SHARDS).
    if (auto shard_tot_env = env::get(StrView("TEST_TOTAL_SHARDS"))) {
        u32 tot = 0;
        if (parse_u32_strict(shard_tot_env->view(), tot) && tot > 0) {
            u32 idx = 0;
            if (auto shard_idx_env = env::get(StrView("TEST_SHARD_INDEX"))) {
                if (parse_u32_strict(shard_idx_env->view(), idx) && idx < tot) {
                    opts.shard_total = tot;
                    opts.shard_index = idx;
                }
            }
        }
    }
    if (auto status_file = env::get(StrView("TEST_SHARD_STATUS_FILE"))) {
        if (!status_file->empty()) {
            loia::ignore = fs::File::open(status_file->view(), fs::OpenMode::WriteTruncate);
        }
    }

    auto err_exit = [](StrView msg) noexcept -> int {
        StrBuf b;
        loia::format_to(b, "[loia::test] error: {}\n", msg);
        loia::ignore = io::write_stderr(b.view());
        return 2;
    };

    for (int i = 1; i < argc; ++i) {
        const StrView arg(argv[i]);
        auto take_value = [&](StrView prefix, StrView &val) -> bool {
            if (arg.starts_with(prefix)) {
                val = arg.substr(prefix.size());
                return true;
            }
            return false;
        };

        StrView val;
        if (arg == StrView("-h") || arg == StrView("--help")) {
            StrBuf help;
            print_help(help);
            loia::ignore = io::write_stdout(help.view());
            return 0;
        } else if (arg == StrView("--list")) {
            opts.list_only = true;
        } else if (arg == StrView("-v") || arg == StrView("--verbose")) {
            opts.verbose = true;
        } else if (arg == StrView("-q") || arg == StrView("--quiet")) {
            opts.quiet = true;
        } else if (arg == StrView("--fail-fast")) {
            opts.fail_fast = true;
        } else if (arg == StrView("--include-skipped")) {
            opts.include_skipped = true;
        } else if (arg == StrView("--shuffle")) {
            opts.shuffle = true;
            opts.shuffle_seed = static_cast<u64>(SteadyClock::now().since_epoch().as_ns());
        } else if (take_value(StrView("--shuffle="), val)) {
            opts.shuffle = true;
            if (!parse_u64_strict(val, opts.shuffle_seed)) return err_exit(StrView("invalid --shuffle seed"));
        } else if (take_value(StrView("--filter="), val)) {
            includes.push_back(val);
        } else if ((arg == StrView("-f") || arg == StrView("--filter")) && i + 1 < argc) {
            includes.push_back(StrView(argv[++i]));
        } else if (take_value(StrView("--exclude="), val)) {
            excludes.push_back(val);
        } else if ((arg == StrView("-x") || arg == StrView("--exclude")) && i + 1 < argc) {
            excludes.push_back(StrView(argv[++i]));
        } else if (take_value(StrView("--tag="), val)) {
            Tag t = Tag::None;
            if (!parse_tag_name(val, t)) return err_exit(StrView("unknown tag name"));
            require_tags = require_tags | t;
        } else if (take_value(StrView("--exclude-tag="), val)) {
            Tag t = Tag::None;
            if (!parse_tag_name(val, t)) return err_exit(StrView("unknown tag name"));
            exclude_tags = exclude_tags | t;
        } else if (take_value(StrView("--jobs="), val)) {
            if (val == StrView("auto")) {
                opts.jobs = 0;
            } else if (!parse_u32_strict(val, opts.jobs) || opts.jobs == 0) {
                return err_exit(StrView("invalid --jobs value"));
            }
        } else if ((arg == StrView("-j") || arg == StrView("--jobs")) && i + 1 < argc) {
            const StrView jv(argv[++i]);
            if (jv == StrView("auto")) {
                opts.jobs = 0;
            } else if (!parse_u32_strict(jv, opts.jobs) || opts.jobs == 0) {
                return err_exit(StrView("invalid -j value"));
            }
        } else if (take_value(StrView("--repeat="), val)) {
            if (!parse_u32_strict(val, opts.repeat) || opts.repeat == 0) return err_exit(StrView("invalid --repeat value"));
        } else if (take_value(StrView("--slowest="), val)) {
            if (!parse_u32_strict(val, opts.slowest)) return err_exit(StrView("invalid --slowest value"));
        } else if (take_value(StrView("--shard="), val)) {
            const auto slash = val.find('/');
            if (!slash.has_value()) return err_exit(StrView("expected --shard=<idx>/<total>"));
            u32 idx = 0;
            u32 tot = 0;
            if (!parse_u32_strict(val.substr(0, *slash), idx) || !parse_u32_strict(val.substr(*slash + 1), tot) || tot == 0 || idx >= tot) {
                return err_exit(StrView("invalid --shard range"));
            }
            opts.shard_index = idx;
            opts.shard_total = tot;
        } else if (take_value(StrView("--color="), val)) {
            if (val == StrView("auto")) {
                opts.color = -1;
            } else if (val == StrView("always")) {
                opts.color = 1;
            } else if (val == StrView("never")) {
                opts.color = 0;
            } else {
                return err_exit(StrView("expected --color=auto|always|never"));
            }
        } else {
            return err_exit(StrView("unrecognized option (pass --help)"));
        }
    }

    // Snapshot & deterministically sort registered tests by name.
    Vec<TestCase> all;
    for (TestCase *p = global_registry().head.load(MemoryOrder::Acquire); p != nullptr; p = p->next) {
        all.push_back(*p);
    }
    loia::sort(all.begin(), all.end(), [](const TestCase &a, const TestCase &b) noexcept {
        const i32 cmp = a.name.compare(b.name);
        if (cmp != 0) return cmp < 0;
        const i32 fcmp = a.file.compare(b.file);
        if (fcmp != 0) return fcmp < 0;
        return a.line < b.line;
    });

    // Apply filters and tags.
    Vec<TestCase> selected;
    selected.reserve(all.size());
    for (const auto &tc : all) {
        if (!includes.empty()) {
            bool matched = false;
            for (const auto &pat : includes) {
                if (glob_match(pat, tc.name)) {
                    matched = true;
                    break;
                }
            }
            if (!matched) continue;
        }
        bool excluded = false;
        for (const auto &pat : excludes) {
            if (glob_match(pat, tc.name)) {
                excluded = true;
                break;
            }
        }
        if (excluded) continue;
        if (require_tags != Tag::None && (tc.tags & require_tags) != require_tags) continue;
        if (exclude_tags != Tag::None && (tc.tags & exclude_tags) != Tag::None) continue;
        selected.push_back(tc);
    }

    // Apply deterministic sharding BEFORE optional shuffle.
    if (opts.shard_total > 1) {
        Vec<TestCase> sharded;
        for (usize idx = 0; idx < selected.size(); ++idx) {
            if (static_cast<u32>(idx % opts.shard_total) == opts.shard_index) {
                sharded.push_back(selected[idx]);
            }
        }
        selected = loia::move(sharded);
    }

    if (opts.shuffle && selected.size() > 1) {
        Xoshiro256 rng(opts.shuffle_seed);
        for (usize idx = selected.size() - 1; idx > 0; --idx) {
            const usize j = static_cast<usize>(rng.uniform_u64(static_cast<u64>(idx + 1)));
            loia::swap(selected[idx], selected[j]);
        }
    }

    const RunSummary summary = execute_filtered_cases(selected, opts, false);
    return summary.failed == 0 ? 0 : 1;
}

} // namespace loia::test
