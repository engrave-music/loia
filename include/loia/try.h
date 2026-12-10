#pragma once

// Opt-in macro header for ergonomic loia::Expected error propagation and cold-path
// annotations. Intentionally NOT included by <loia/loia.h> so the umbrella header
// remains 100% macro-free and module-ready.

#include "loia/expected.h"
#include "loia/optional.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia::detail {

template <class T>
inline constexpr bool is_expected_ref_v = false;

template <class T, class E>
inline constexpr bool is_expected_ref_v<Expected<T &, E>> = true;

template <class Exp>
consteval bool try_error_nothrow() noexcept {
    using Raw = remove_cvref_t<Exp>;
    if constexpr (!is_expected_v<Raw>) {
        return true;
    } else {
        using E = typename Raw::error_type;
        if constexpr (is_void_v<E> || is_never_v<E>) {
            return true;
        } else {
            return is_nothrow_constructible_v<decay_t<E>, decltype(loia::declval<Exp>().error())>;
        }
    }
}

template <class AssignFn, class Exp>
consteval bool try_assign_nothrow() noexcept {
    using Raw = remove_cvref_t<Exp>;
    if constexpr (!is_expected_v<Raw>) {
        return true;
    } else if constexpr (is_void_v<typename Raw::value_type> || is_never_v<typename Raw::error_type>) {
        return true;
    } else {
        return try_error_nothrow<Exp>() && noexcept(loia::declval<AssignFn>()(*loia::declval<Exp>()));
    }
}

template <class Exp>
consteval bool try_stage_owned_nothrow() noexcept {
    using Raw = remove_cvref_t<Exp>;
    if constexpr (!is_expected_v<Raw>) {
        return true;
    } else if constexpr (is_void_v<typename Raw::value_type> || is_never_v<typename Raw::error_type>) {
        return true;
    } else if constexpr (is_expected_ref_v<Raw>) {
        return is_nothrow_constructible_v<typename Raw::value_type, decltype(*loia::declval<Exp>())> && try_error_nothrow<Exp>();
    } else {
        return is_nothrow_constructible_v<Raw, Exp>;
    }
}

} // namespace loia::detail

namespace loia::macro_rt {

template <class T>
inline constexpr bool is_expected_v = detail::is_expected_v<T>;

template <class Exp>
[[nodiscard]] constexpr auto try_error(Exp &&e) noexcept(detail::try_error_nothrow<Exp>()) {
    using Raw = remove_cvref_t<Exp>;
    static_assert(is_expected_v<Raw>, "LOIA_TRY* requires a loia::Expected<T, E>");
    using E = typename Raw::error_type;
    static_assert(!is_never_v<E>, "LOIA_TRY* cannot be used on infallible loia::Expected<T, loia::Never>");
    if constexpr (is_void_v<E>) {
        return loia::err();
    } else {
        return loia::err(loia::forward<Exp>(e).error());
    }
}

// Consumes `e` inside its original full-expression, staging ONLY the error state so
// temporary owners (e.g. `Batch{}.get()`) may expire safely and lvalue non-copyable
// `Expected<MoveOnly, E> &` operands work without copying `T`.
template <bool RequireVoidVal, class Exp>
[[nodiscard]] constexpr auto try_consume_void(Exp &&e) noexcept(detail::try_error_nothrow<Exp>()) {
    using Raw = remove_cvref_t<Exp>;
    static_assert(is_expected_v<Raw>, "LOIA_TRY / LOIA_TRY_VOID requires a loia::Expected<T, E>");
    using T = typename Raw::value_type;
    using E = typename Raw::error_type;
    static_assert(!is_never_v<E>, "LOIA_TRY* cannot be used on infallible loia::Expected<T, loia::Never>");
    if constexpr (RequireVoidVal) {
        static_assert(is_void_v<T>, "LOIA_TRY_VOID requires a loia::Expected<void, E>");
    }
    if constexpr (is_void_v<E>) {
        return e.has_value() ? Optional<Unexpected<void>>{} : Optional<Unexpected<void>>(in_place);
    } else {
        using Unexp = Unexpected<decay_t<E>>;
        return e.has_value() ? Optional<Unexp>{} : Optional<Unexp>(in_place, loia::forward<Exp>(e).error());
    }
}

// Executes assignment to `dst` inside the operand's original full-expression so any
// temporary owner (including `TempOwner{}.get_ref_expected()` returning `Expected<T&, E>`)
// remains alive through assignment, and `dst` is never evaluated on error.
template <class AssignFn, class Exp>
[[nodiscard]] constexpr auto try_assign_in_expr(AssignFn &&assign, Exp &&e) noexcept(detail::try_assign_nothrow<AssignFn, Exp>()) {
    using Raw = remove_cvref_t<Exp>;
    static_assert(is_expected_v<Raw>, "LOIA_TRY_ASSIGN requires a loia::Expected<T, E>");
    static_assert(!is_void_v<typename Raw::value_type>, "LOIA_TRY_ASSIGN cannot be used with loia::Expected<void, E>; use LOIA_TRY_VOID");
    using E = typename Raw::error_type;
    static_assert(!is_never_v<E>, "LOIA_TRY* cannot be used on infallible loia::Expected<T, loia::Never>");
    if (e.has_value()) {
        loia::forward<AssignFn>(assign)(*loia::forward<Exp>(e));
        if constexpr (is_void_v<E>) {
            return Optional<Unexpected<void>>{};
        } else {
            return Optional<Unexpected<decay_t<E>>>{};
        }
    }
    if constexpr (is_void_v<E>) {
        return Optional<Unexpected<void>>(in_place);
    } else {
        return Optional<Unexpected<decay_t<E>>>(in_place, loia::forward<Exp>(e).error());
    }
}

// Stages an owned Expected by value inside its original full-expression.
// Materializes `Expected<T &, E>` into `Expected<remove_cv_t<T>, E>` so temporary owners
// returning `Expected<T &, E>` cannot dangle past the semicolon. For zero-copy borrowing
// from durable lvalues or `Expected<NonCopyable &, E>`, use `LOIA_TRY_BORROW`.
template <class Exp>
[[nodiscard]] constexpr auto try_stage_owned(Exp &&e) noexcept(detail::try_stage_owned_nothrow<Exp>()) {
    using Raw = remove_cvref_t<Exp>;
    static_assert(is_expected_v<Raw>, "LOIA_TRY_LET requires a loia::Expected<T, E>");
    static_assert(!is_void_v<typename Raw::value_type>, "LOIA_TRY_LET cannot be used with loia::Expected<void, E>; use LOIA_TRY_VOID");
    using E = typename Raw::error_type;
    static_assert(!is_never_v<E>, "LOIA_TRY* cannot be used on infallible loia::Expected<T, loia::Never>");
    if constexpr (detail::is_expected_ref_v<Raw>) {
        using Val = typename Raw::value_type;
        static_assert(is_constructible_v<Val, decltype(*loia::forward<Exp>(e))>,
                      "LOIA_TRY_LET materializes Expected<T &, E> by value; use LOIA_TRY_BORROW for non-copyable T &");
        if (e.has_value()) {
            return Expected<Val, E>(in_place, *loia::forward<Exp>(e));
        }
        if constexpr (is_void_v<E>) {
            return Expected<Val, void>(unexpect);
        } else {
            return Expected<Val, E>(unexpect, loia::forward<Exp>(e).error());
        }
    } else {
        return Raw(loia::forward<Exp>(e));
    }
}

} // namespace loia::macro_rt

namespace loia::detail {

using macro_rt::try_assign_in_expr;
using macro_rt::try_consume_void;
using macro_rt::try_error;
using macro_rt::try_stage_owned;

} // namespace loia::detail

#include "loia/macros/try.h"
