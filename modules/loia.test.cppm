export module loia.test;

export import loia.core;
export import loia.text;

export namespace loia::test {

enum class Tag : u32 {
    None = 0,
    Serial = 1u << 0,
    Slow = 1u << 1,
    Skip = 1u << 2,
};

inline constexpr Tag Serial = Tag::Serial;
inline constexpr Tag Slow = Tag::Slow;
inline constexpr Tag Skip = Tag::Skip;

[[nodiscard]] constexpr Tag operator|(Tag a, Tag b) noexcept { return static_cast<Tag>(static_cast<u32>(a) | static_cast<u32>(b)); }

[[nodiscard]] constexpr Tag operator&(Tag a, Tag b) noexcept { return static_cast<Tag>(static_cast<u32>(a) & static_cast<u32>(b)); }

[[nodiscard]] constexpr bool has_tag(Tag flags, Tag flag) noexcept { return (static_cast<u32>(flags) & static_cast<u32>(flag)) != 0; }

struct TestCase {
    StrView name;
    StrView file;
    i32 line = 0;
    Tag tags = Tag::None;
    void (*fn)() = nullptr;
    TestCase *next = nullptr;
};

struct RunOptions {
    u32 jobs = 0; // 0 = auto
    u32 repeat = 1;
    u32 slowest = 0;
    u32 shard_index = 0;
    u32 shard_total = 0;
    u64 shuffle_seed = 0;
    bool shuffle = false;
    bool fail_fast = false;
    bool verbose = false;
    bool list_only = false;
    bool include_skipped = false;
    bool quiet = false;
    i8 color = -1; // -1 = auto, 0 = never, 1 = always
};

struct RunSummary {
    usize total = 0;
    usize passed = 0;
    usize failed = 0;
    usize skipped = 0;
    usize assertions = 0;
    i64 elapsed_ns = 0;
    String captured_output{};
};

// Runs all globally registered tests using CLI arguments (returns process exit code: 0 = pass, 1 = fail, 2 = CLI error).
int run_all(int argc, char **argv) noexcept;

// Programmatically executes an explicit list of TestCases (useful for custom runners and self-testing).
[[nodiscard]] RunSummary run_cases(Span<const TestCase> cases, const RunOptions &opts = {}, bool capture_output = false) noexcept;

// Returns true if the currently executing test/subcase has recorded at least one failure.
[[nodiscard]] bool current_failed() noexcept;

namespace macro_rt {

inline constexpr u32 abi_version = 1;

template <class T>
inline constexpr bool always_false_v = false;

void register_test(TestCase *tc) noexcept;
void record_pass() noexcept;

[[nodiscard]] constexpr SourceLocation legacy_location(const char *file, i32 line) noexcept {
    return {file, "", line > 0 ? static_cast<u32>(line) : 0};
}

void record_failure(SourceLocation loc, StrView expr, StrView expanded, StrView msg, bool fatal) noexcept;
void record_skip(SourceLocation loc, StrView reason) noexcept;
void record_failure(const char *file, i32 line, StrView expr, StrView expanded, StrView msg, bool fatal) noexcept;
void record_skip(const char *file, i32 line, StrView reason) noexcept;

enum class DeathAction : u8 {
    ParentRun,
    ChildExecute,
    ChildSkip,
};

[[nodiscard]] DeathAction death_begin(const char *file, i32 line, u32 &out_occ) noexcept;
[[noreturn]] void death_child_survived() noexcept;
void death_run_parent(SourceLocation loc, u32 occ, StrView expr, StrView expected_substr, StrView msg, void (*fn)(const void *),
                      const void *fn_ctx) noexcept;
void death_run_parent(const char *file, i32 line, u32 occ, StrView expr, StrView expected_substr, StrView msg, void (*fn)(const void *),
                      const void *fn_ctx) noexcept;

struct InfoNode {
    InfoNode *prev = nullptr;
    void (*format)(const void *ctx, StrBuf &out) = nullptr;
    const void *ctx = nullptr;
};

void push_info(InfoNode *node) noexcept;
void pop_info(InfoNode *node) noexcept;

[[nodiscard]] bool subcase_enter(const char *file, i32 line, StrView name) noexcept;
void subcase_exit() noexcept;

struct SubcaseGuard {
    bool entered = false;

    inline SubcaseGuard(const char *file, i32 line, StrView name) noexcept : entered(subcase_enter(file, line, name)) {}

    inline ~SubcaseGuard() noexcept {
        if (entered) subcase_exit();
    }

    SubcaseGuard(const SubcaseGuard &) = delete;
    SubcaseGuard &operator=(const SubcaseGuard &) = delete;

    [[nodiscard]] inline explicit operator bool() const noexcept { return entered; }
};

template <class Fn>
struct LazyInfoGuard {
    Fn fn;
    InfoNode node;

    static void invoke(const void *ctx, StrBuf &out) { (*static_cast<const Fn *>(ctx))(out); }

    explicit LazyInfoGuard(Fn &&f) noexcept : fn(loia::move(f)), node{nullptr, &invoke, &fn} { push_info(&node); }

    ~LazyInfoGuard() noexcept { pop_info(&node); }

    LazyInfoGuard(const LazyInfoGuard &) = delete;
    LazyInfoGuard &operator=(const LazyInfoGuard &) = delete;
};

struct TestRegistrar {
    TestCase tc;

    TestRegistrar(StrView name, StrView file, i32 line, Tag tags, void (*fn)()) noexcept : tc{name, file, line, tags, fn, nullptr} {
        register_test(&tc);
    }
};

// Standard integer trait excluding bool and character types (for safe mixed-sign comparison).
template <class T>
inline constexpr bool is_std_int_v =
    Integral<T> && !SameAs<remove_cv_t<T>, bool> && !SameAs<remove_cv_t<T>, char> && !SameAs<remove_cv_t<T>, char8_t> &&
    !SameAs<remove_cv_t<T>, char16_t> && !SameAs<remove_cv_t<T>, char32_t> && !SameAs<remove_cv_t<T>, wchar_t>;

template <class L, class R>
inline constexpr bool is_mixed_sign_int_v = is_std_int_v<remove_cvref_t<L>> && is_std_int_v<remove_cvref_t<R>> &&
                                            (is_signed_v<remove_cvref_t<L>> != is_signed_v<remove_cvref_t<R>>);

template <class L, class R>
[[nodiscard]] constexpr bool safe_eq(const L &l, const R &r) {
    if constexpr (is_mixed_sign_int_v<L, R>) {
        if constexpr (is_signed_v<remove_cvref_t<L>>) {
            return l >= 0 && static_cast<u64>(l) == static_cast<u64>(r);
        } else {
            return r >= 0 && static_cast<u64>(l) == static_cast<u64>(r);
        }
    } else {
        return static_cast<bool>(l == r);
    }
}

template <class L, class R>
[[nodiscard]] constexpr bool safe_ne(const L &l, const R &r) {
    if constexpr (is_mixed_sign_int_v<L, R>) {
        return !safe_eq(l, r);
    } else {
        return static_cast<bool>(l != r);
    }
}

template <class L, class R>
[[nodiscard]] constexpr bool safe_lt(const L &l, const R &r) {
    if constexpr (is_mixed_sign_int_v<L, R>) {
        if constexpr (is_signed_v<remove_cvref_t<L>>) {
            return l < 0 || static_cast<u64>(l) < static_cast<u64>(r);
        } else {
            return r > 0 && static_cast<u64>(l) < static_cast<u64>(r);
        }
    } else {
        return static_cast<bool>(l < r);
    }
}

template <class L, class R>
[[nodiscard]] constexpr bool safe_le(const L &l, const R &r) {
    if constexpr (is_mixed_sign_int_v<L, R>) {
        return !safe_lt(r, l);
    } else {
        return static_cast<bool>(l <= r);
    }
}

template <class L, class R>
[[nodiscard]] constexpr bool safe_gt(const L &l, const R &r) {
    if constexpr (is_mixed_sign_int_v<L, R>) {
        return safe_lt(r, l);
    } else {
        return static_cast<bool>(l > r);
    }
}

template <class L, class R>
[[nodiscard]] constexpr bool safe_ge(const L &l, const R &r) {
    if constexpr (is_mixed_sign_int_v<L, R>) {
        return !safe_lt(l, r);
    } else {
        return static_cast<bool>(l >= r);
    }
}

// Value formatting helpers for failure diagnostics (never called on passing assertions).
void format_escaped_str(StrBuf &out, StrView s) noexcept;
void format_escaped_char(StrBuf &out, char c) noexcept;

template <class T>
concept HasNonVoidDeref = requires(const T &x) {
    *x;
    requires !is_void_v<decltype(*x)>;
};

template <class T>
concept HasValueAndError = requires(const T &x) {
    { x.has_value() } -> SameAs<bool>;
    x.error();
};

template <class T>
concept HasValueOnly = !HasValueAndError<T> && requires(const T &x) {
    { x.has_value() } -> SameAs<bool>;
};

template <class T>
concept IsStrLike = SameAs<T, StrView> || SameAs<T, String> || SameAs<T, const char *> || SameAs<T, char *> ||
                    (is_bounded_array_v<T> && SameAs<remove_cv_t<remove_extent_t<T>>, char>);

template <class T>
concept IsPrintableRange = !IsStrLike<T> && !loia::detail::HasCustomFormatter<T> && requires(const T &x) {
    x.begin();
    x.end();
    x.size();
};

template <class T>
void format_value(StrBuf &out, const T &val) {
    using U = remove_cvref_t<T>;
    if constexpr (loia::detail::HasCustomFormatter<U>) {
        loia::format_to(out, "{}", val);
    } else if constexpr (SameAs<U, bool>) {
        out.append(val ? StrView("true") : StrView("false"));
    } else if constexpr (SameAs<U, char>) {
        format_escaped_char(out, val);
    } else if constexpr (SameAs<U, nullptr_t>) {
        out.append(StrView("nullptr"));
    } else if constexpr (SameAs<U, const char *> || SameAs<U, char *>) {
        if (val == nullptr) {
            out.append(StrView("nullptr"));
        } else {
            format_escaped_str(out, StrView(val));
        }
    } else if constexpr (is_bounded_array_v<U> && SameAs<remove_cv_t<remove_extent_t<U>>, char>) {
        format_escaped_str(out, StrView(val));
    } else if constexpr (SameAs<U, StrView>) {
        format_escaped_str(out, val);
    } else if constexpr (SameAs<U, String>) {
        format_escaped_str(out, val.view());
    } else if constexpr (Integral<U>) {
        if constexpr (is_signed_v<U>) {
            loia::format_to(out, "{}", static_cast<i64>(val));
        } else {
            loia::format_to(out, "{}", static_cast<u64>(val));
        }
    } else if constexpr (FloatingPoint<U>) {
        loia::format_to(out, "{}", static_cast<f64>(val));
    } else if constexpr (is_pointer_v<U>) {
        if (val == nullptr) {
            out.append(StrView("nullptr"));
        } else {
            loia::format_to(out, "{:p}", static_cast<const void *>(val));
        }
    } else if constexpr (is_enum_v<U>) {
        out.append(StrView("enum("));
        format_value(out, static_cast<__underlying_type(U)>(val));
        out.push_back(')');
    } else if constexpr (HasValueAndError<U>) {
        if (val.has_value()) {
            if constexpr (HasNonVoidDeref<U>) {
                out.append(StrView("Ok("));
                format_value(out, *val);
                out.push_back(')');
            } else {
                out.append(StrView("Ok()"));
            }
        } else {
            out.append(StrView("Err("));
            if constexpr (!is_void_v<decltype(val.error())>) {
                format_value(out, val.error());
            }
            out.push_back(')');
        }
    } else if constexpr (HasValueOnly<U>) {
        if (val.has_value()) {
            if constexpr (HasNonVoidDeref<U>) {
                out.append(StrView("Some("));
                format_value(out, *val);
                out.push_back(')');
            } else {
                out.append(StrView("Some()"));
            }
        } else {
            out.append(StrView("nullopt"));
        }
    } else if constexpr (IsPrintableRange<U>) {
        out.push_back('[');
        usize idx = 0;
        constexpr usize kMaxItems = 16;
        for (const auto &elem : val) {
            if (idx > 0) out.append(StrView(", "));
            if (idx == kMaxItems) {
                loia::format_to(out, "... ({} total)", static_cast<u64>(val.size()));
                break;
            }
            format_value(out, elem);
            ++idx;
        }
        out.push_back(']');
    } else if constexpr (is_convertible_v<const U &, StrView>) {
        format_escaped_str(out, static_cast<StrView>(val));
    } else {
        out.append(StrView("<unformattable>"));
    }
}

template <class L, class R>
struct BinaryExpr {
    const L &lhs;
    const R &rhs;
    const char *op;
    bool ok;

    template <class MsgFn>
    [[nodiscard]] bool check(const char *file, i32 line, StrView expr, bool fatal, MsgFn &&msg_fn) const {
        return check(legacy_location(file, line), expr, fatal, loia::forward<MsgFn>(msg_fn));
    }

    template <class MsgFn>
    [[nodiscard]] bool check(SourceLocation loc, StrView expr, bool fatal, MsgFn &&msg_fn) const {
        if (ok) [[likely]] {
            record_pass();
            return true;
        }
        StrBuf expanded;
        format_value(expanded, lhs);
        expanded.push_back(' ');
        expanded.append(StrView(op));
        expanded.push_back(' ');
        format_value(expanded, rhs);
        StrBuf msg;
        msg_fn(msg);
        record_failure(loc, expr, expanded.view(), msg.view(), fatal);
        return false;
    }

    template <class T>
    BinaryExpr operator&&(const T &) const {
        static_assert(::loia::detail::always_false_v<T>,
                      "Split chained && into separate CHECK/REQUIRE calls or wrap in parens: CHECK((a && b))");
        return *this;
    }

    template <class T>
    BinaryExpr operator||(const T &) const {
        static_assert(::loia::detail::always_false_v<T>,
                      "Split chained || into separate CHECK/REQUIRE calls or wrap in parens: CHECK((a || b))");
        return *this;
    }
};

template <class L>
struct UnaryExpr {
    const L &lhs;

    template <class R>
    [[nodiscard]] BinaryExpr<L, R> operator==(const R &rhs) const {
        return {lhs, rhs, "==", safe_eq(lhs, rhs)};
    }

    template <class R>
    [[nodiscard]] BinaryExpr<L, R> operator!=(const R &rhs) const {
        return {lhs, rhs, "!=", safe_ne(lhs, rhs)};
    }

    template <class R>
    [[nodiscard]] BinaryExpr<L, R> operator<(const R &rhs) const {
        return {lhs, rhs, "<", safe_lt(lhs, rhs)};
    }

    template <class R>
    [[nodiscard]] BinaryExpr<L, R> operator<=(const R &rhs) const {
        return {lhs, rhs, "<=", safe_le(lhs, rhs)};
    }

    template <class R>
    [[nodiscard]] BinaryExpr<L, R> operator>(const R &rhs) const {
        return {lhs, rhs, ">", safe_gt(lhs, rhs)};
    }

    template <class R>
    [[nodiscard]] BinaryExpr<L, R> operator>=(const R &rhs) const {
        return {lhs, rhs, ">=", safe_ge(lhs, rhs)};
    }

    template <class R>
    UnaryExpr operator&&(const R &) const {
        static_assert(::loia::detail::always_false_v<R>,
                      "Split chained && into separate CHECK/REQUIRE calls or wrap in parens: CHECK((a && b))");
        return *this;
    }

    template <class R>
    UnaryExpr operator||(const R &) const {
        static_assert(::loia::detail::always_false_v<R>,
                      "Split chained || into separate CHECK/REQUIRE calls or wrap in parens: CHECK((a || b))");
        return *this;
    }

    template <class MsgFn>
    [[nodiscard]] bool check(const char *file, i32 line, StrView expr, bool fatal, MsgFn &&msg_fn) const {
        return check(legacy_location(file, line), expr, fatal, loia::forward<MsgFn>(msg_fn));
    }

    template <class MsgFn>
    [[nodiscard]] bool check(SourceLocation loc, StrView expr, bool fatal, MsgFn &&msg_fn) const {
        if (static_cast<bool>(lhs)) [[likely]] {
            record_pass();
            return true;
        }
        StrBuf expanded;
        format_value(expanded, lhs);
        StrBuf msg;
        msg_fn(msg);
        record_failure(loc, expr, expanded.view(), msg.view(), fatal);
        return false;
    }
};

struct Decomposer {
    template <class L>
    [[nodiscard]] UnaryExpr<L> operator<=(const L &lhs) const noexcept {
        return {lhs};
    }
};

template <class L, class R, class Eps, class MsgFn>
[[nodiscard]] bool check_near(const L &lhs, const R &rhs, const Eps &eps, SourceLocation loc, StrView expr, bool fatal, MsgFn &&msg_fn) {
    const f64 a = static_cast<f64>(lhs);
    const f64 b = static_cast<f64>(rhs);
    const f64 tol = static_cast<f64>(eps);
    const f64 diff = a >= b ? (a - b) : (b - a);
    const bool ok = (diff <= tol) && !(a != a) && !(b != b) && !(tol != tol);
    if (ok) [[likely]] {
        record_pass();
        return true;
    }
    StrBuf expanded;
    loia::format_to(expanded, "|{} - {}| = {} > {}", a, b, diff, tol);
    StrBuf msg;
    msg_fn(msg);
    record_failure(loc, expr, expanded.view(), msg.view(), fatal);
    return false;
}

template <class L, class R, class Eps, class MsgFn>
[[nodiscard]] bool check_near(const L &lhs, const R &rhs, const Eps &eps, const char *file, i32 line, StrView expr, bool fatal,
                              MsgFn &&msg_fn) {
    return check_near(lhs, rhs, eps, legacy_location(file, line), expr, fatal, loia::forward<MsgFn>(msg_fn));
}

template <class T, class MsgFn>
[[nodiscard]] bool check_ok(const T &val, SourceLocation loc, StrView expr, bool fatal, MsgFn &&msg_fn) {
    if (val.has_value()) [[likely]] {
        record_pass();
        return true;
    }
    StrBuf expanded;
    format_value(expanded, val);
    StrBuf msg;
    msg_fn(msg);
    record_failure(loc, expr, expanded.view(), msg.view(), fatal);
    return false;
}

template <class T, class MsgFn>
[[nodiscard]] bool check_ok(const T &val, const char *file, i32 line, StrView expr, bool fatal, MsgFn &&msg_fn) {
    return check_ok(val, legacy_location(file, line), expr, fatal, loia::forward<MsgFn>(msg_fn));
}

template <class T, class MsgFn>
[[nodiscard]] bool check_err(const T &val, SourceLocation loc, StrView expr, bool fatal, MsgFn &&msg_fn) {
    if (!val.has_value()) [[likely]] {
        record_pass();
        return true;
    }
    StrBuf expanded;
    format_value(expanded, val);
    StrBuf msg;
    msg_fn(msg);
    record_failure(loc, expr, expanded.view(), msg.view(), fatal);
    return false;
}

template <class T, class MsgFn>
[[nodiscard]] bool check_err(const T &val, const char *file, i32 line, StrView expr, bool fatal, MsgFn &&msg_fn) {
    return check_err(val, legacy_location(file, line), expr, fatal, loia::forward<MsgFn>(msg_fn));
}

} // namespace macro_rt

// Intrusive stack nodes stay in the helper's own frame. Diagnostics copy the
// names while the guard is alive, only if an assertion fails.
class CallSiteGuard {
public:
    explicit CallSiteGuard(SourceLocation loc) noexcept;
    ~CallSiteGuard() noexcept;
    CallSiteGuard(const CallSiteGuard &) = delete;
    CallSiteGuard &operator=(const CallSiteGuard &) = delete;

private:
    SourceLocation loc_;
    CallSiteGuard *prev_ = nullptr;

    friend void macro_rt::record_failure(SourceLocation, StrView, StrView, StrView, bool) noexcept;
};

[[nodiscard]] inline CallSiteGuard call_site(SourceLocation loc = SourceLocation::current()) noexcept { return CallSiteGuard(loc); }

inline bool expect(bool cond, StrView msg = {}, SourceLocation loc = SourceLocation::current()) noexcept {
    if (cond) [[likely]] {
        macro_rt::record_pass();
        return true;
    }
    macro_rt::record_failure(loc, "expect", "false", msg, false);
    return false;
}

template <class A, class B>
bool expect_eq(const A &lhs, const B &rhs, StrView msg = {}, SourceLocation loc = SourceLocation::current()) {
    return macro_rt::BinaryExpr<A, B>{lhs, rhs, "==", macro_rt::safe_eq(lhs, rhs)}.check(loc, "expect_eq", false,
                                                                                         [msg](StrBuf &out) { out.append(msg); });
}

inline void fail(StrView msg = {}, SourceLocation loc = SourceLocation::current()) noexcept {
    macro_rt::record_failure(loc, "FAIL", {}, msg, true);
}

inline void skip(StrView reason = {}, SourceLocation loc = SourceLocation::current()) noexcept { macro_rt::record_skip(loc, reason); }

namespace detail {

using macro_rt::always_false_v;
using macro_rt::check_err;
using macro_rt::check_near;
using macro_rt::check_ok;
using macro_rt::death_begin;
using macro_rt::death_child_survived;
using macro_rt::death_run_parent;
using macro_rt::DeathAction;
using macro_rt::Decomposer;
using macro_rt::format_escaped_char;
using macro_rt::format_escaped_str;
using macro_rt::format_value;
using macro_rt::InfoNode;
using macro_rt::LazyInfoGuard;
using macro_rt::pop_info;
using macro_rt::push_info;
using macro_rt::record_failure;
using macro_rt::record_pass;
using macro_rt::record_skip;
using macro_rt::register_test;
using macro_rt::subcase_enter;
using macro_rt::subcase_exit;
using macro_rt::SubcaseGuard;
using macro_rt::TestRegistrar;

} // namespace detail

} // namespace loia::test
