#pragma once

// Pure-preprocessor companion header for `loia.core` `Expected` propagation macros.
// Contains ONLY macro definitions — zero #include directives and zero C++ declarations.

#define LOIA_DETAIL_TRY_CAT_IMPL(a, b) a##b
#define LOIA_DETAIL_TRY_CAT(a, b) LOIA_DETAIL_TRY_CAT_IMPL(a, b)

#define LOIA_DETAIL_TRY_PROBE(...) ~, 1
#define LOIA_DETAIL_TRY_SECOND(a, b, ...) b
#define LOIA_DETAIL_TRY_IS_PAREN_IMPL(...) LOIA_DETAIL_TRY_SECOND(__VA_ARGS__, 0, ~)
#define LOIA_DETAIL_TRY_IS_PAREN(x) LOIA_DETAIL_TRY_IS_PAREN_IMPL(LOIA_DETAIL_TRY_PROBE x)
#define LOIA_DETAIL_TRY_STRIP(...) __VA_ARGS__
#define LOIA_DETAIL_TRY_UNPAREN_0(x) x
#define LOIA_DETAIL_TRY_UNPAREN_1(x) LOIA_DETAIL_TRY_STRIP x
#define LOIA_DETAIL_TRY_UNPAREN_SEL(flag) LOIA_DETAIL_TRY_CAT(LOIA_DETAIL_TRY_UNPAREN_, flag)
#define LOIA_DETAIL_TRY_UNPAREN(x) LOIA_DETAIL_TRY_UNPAREN_SEL(LOIA_DETAIL_TRY_IS_PAREN(x))(x)

// Statement-form early return on error, discarding the success value (works for T, void, T&).
#define LOIA_TRY(...)                                                                              \
    do {                                                                                           \
        auto _loia_detail_try_err_0x51a7 = ::loia::macro_rt::try_consume_void<false>(__VA_ARGS__); \
        if (_loia_detail_try_err_0x51a7.has_value()) [[unlikely]] {                                \
            return ::loia::move(*_loia_detail_try_err_0x51a7);                                     \
        }                                                                                          \
    } while (false)

// Statement-form early return requiring loia::Expected<void, E>.
#define LOIA_TRY_VOID(...)                                                                        \
    do {                                                                                          \
        auto _loia_detail_try_err_0x51a7 = ::loia::macro_rt::try_consume_void<true>(__VA_ARGS__); \
        if (_loia_detail_try_err_0x51a7.has_value()) [[unlikely]] {                               \
            return ::loia::move(*_loia_detail_try_err_0x51a7);                                    \
        }                                                                                         \
    } while (false)

// Statement-form early return assigning to an existing `dst` only on success, inside the
// operand's original full-expression. Wrap comma-containing `dst` expressions in parentheses.
#define LOIA_TRY_ASSIGN(dst, ...)                                                                            \
    do {                                                                                                     \
        auto _loia_detail_try_err_0x51a7 = ::loia::macro_rt::try_assign_in_expr(                             \
            [&](auto &&_loia_detail_try_val_0x51a7) constexpr {                                              \
                (dst) = ::loia::forward<decltype(_loia_detail_try_val_0x51a7)>(_loia_detail_try_val_0x51a7); \
            },                                                                                               \
            (__VA_ARGS__));                                                                                  \
        if (_loia_detail_try_err_0x51a7.has_value()) [[unlikely]] {                                          \
            return ::loia::move(*_loia_detail_try_err_0x51a7);                                               \
        }                                                                                                    \
    } while (false)

// Statement-form declaration binding an owned value (supports non-default-constructible,
// move-only, and const bindings; materializes Expected<T &, E> by value so temporary owners
// cannot dangle). Wrap comma-containing declarations such as `(auto [a, b])` or
// `(loia::Pair<int, int> p)` in parentheses. Use LOIA_TRY_LET_NAMED(id, decl, ...) when
// expanding multiple declarations on the same line inside a wrapper macro.
#define LOIA_DETAIL_TRY_LET_IMPL(tmp, decl, ...)               \
    auto tmp = ::loia::macro_rt::try_stage_owned(__VA_ARGS__); \
    if (!tmp.has_value()) [[unlikely]] {                       \
        return ::loia::macro_rt::try_error(::loia::move(tmp)); \
    }                                                          \
    LOIA_DETAIL_TRY_UNPAREN(decl) = *::loia::move(tmp)

#define LOIA_TRY_LET_NAMED(id, decl, ...) LOIA_DETAIL_TRY_LET_IMPL(LOIA_DETAIL_TRY_CAT(_loia_detail_try_let_, id), decl, __VA_ARGS__)

#define LOIA_TRY_LET(decl, ...) LOIA_TRY_LET_NAMED(__LINE__, decl, __VA_ARGS__)

// Statement-form zero-copy borrow from a caller-guaranteed durable lvalue Expected<T, E>
// or Expected<T &, E> (e.g. `LOIA_TRY_BORROW(const MoveOnly &x, lval)` or
// `LOIA_TRY_BORROW(NonCopyable &r, get_ref())`). Do NOT pass a temporary owner whose member
// reference expires at the semicolon; use LOIA_TRY_LET or LOIA_TRY_ASSIGN for temporary owners.
#define LOIA_DETAIL_TRY_BORROW_IMPL(tmp, decl, ...)                                                  \
    auto &&tmp = (__VA_ARGS__);                                                                      \
    static_assert(::loia::macro_rt::is_expected_v<::loia::remove_cvref_t<decltype(tmp)>>,            \
                  "LOIA_TRY_BORROW requires a loia::Expected<T, E>");                                \
    static_assert(!::loia::is_void_v<typename ::loia::remove_cvref_t<decltype(tmp)>::value_type>,    \
                  "LOIA_TRY_BORROW cannot be used with loia::Expected<void, E>; use LOIA_TRY_VOID"); \
    static_assert(!::loia::is_never_v<typename ::loia::remove_cvref_t<decltype(tmp)>::error_type>,   \
                  "LOIA_TRY_BORROW cannot be used on infallible loia::Expected<T, loia::Never>");    \
    if (!tmp.has_value()) [[unlikely]] {                                                             \
        return ::loia::macro_rt::try_error(::loia::forward<decltype(tmp)>(tmp));                     \
    }                                                                                                \
    LOIA_DETAIL_TRY_UNPAREN(decl) = *tmp

#define LOIA_TRY_BORROW_NAMED(id, decl, ...) \
    LOIA_DETAIL_TRY_BORROW_IMPL(LOIA_DETAIL_TRY_CAT(_loia_detail_try_borrow_, id), decl, __VA_ARGS__)

#define LOIA_TRY_BORROW(decl, ...) LOIA_TRY_BORROW_NAMED(__LINE__, decl, __VA_ARGS__)

// Clean -fno-exceptions compile-time failure inside consteval / if consteval contexts.
#define LOIA_CONSTEVAL_FAIL(msg) ::loia::consteval_fail(msg)

// Out-of-line cold error helper annotation (never alters calling convention).
#if defined(__has_cpp_attribute)
#if __has_cpp_attribute(gnu::cold) && __has_cpp_attribute(gnu::noinline)
#define LOIA_COLD_ERROR [[gnu::cold, gnu::noinline]]
#elif __has_cpp_attribute(gnu::noinline)
#define LOIA_COLD_ERROR [[gnu::noinline]]
#else
#define LOIA_COLD_ERROR
#endif
#else
#define LOIA_COLD_ERROR
#endif

// Separate internal opt-in calling-convention attribute for private cold-path helpers.
// Do NOT apply to exported ABI boundaries, virtual functions, or generic callbacks.
#if defined(__has_cpp_attribute) && (defined(__x86_64__) || defined(__aarch64__))
#if __has_cpp_attribute(clang::preserve_most)
#define LOIA_PRESERVE_MOST [[clang::preserve_most]]
#else
#define LOIA_PRESERVE_MOST
#endif
#else
#define LOIA_PRESERVE_MOST
#endif
