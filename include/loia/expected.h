#pragma once

#include "loia/optional.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

template <class E>
class Unexpected {
    static_assert(!is_reference_v<E>, "loia::Unexpected cannot hold a reference type");
    static_assert(!is_void_v<E>, "loia::Unexpected void must be unqualified void");
    static_assert(!is_never_v<E>, "loia::Unexpected cannot hold Never");
    static_assert(NothrowMoveOrImmovable<E>, "loia::Unexpected forbids throwing destructors and throwing move operations");

public:
    using error_type = E;

    constexpr Unexpected(const Unexpected &) = default;
    constexpr Unexpected(Unexpected &&) = default;
    constexpr Unexpected &operator=(const Unexpected &) = default;
    constexpr Unexpected &operator=(Unexpected &&) = default;

    template <class Err = E>
        requires(!SameAs<remove_cvref_t<Err>, Unexpected> && !SameAs<remove_cvref_t<Err>, InPlaceT> && is_constructible_v<E, Err>)
    constexpr explicit Unexpected(Err &&err) noexcept(is_nothrow_constructible_v<E, Err>) : err_(loia::forward<Err>(err)) {}

    template <class... Args>
        requires(is_constructible_v<E, Args...>)
    constexpr explicit Unexpected(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : err_(loia::forward<Args>(args)...) {}

    template <class Self>
    [[nodiscard]] constexpr detail::like_t<Self, E> error(this Self &&self) noexcept {
        return detail::forward_like<Self>(detail::as_base<Unexpected>(self).err_);
    }

    constexpr void swap(Unexpected &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(err_, other.err_))) {
        detail::adl_swap_impl::adl_swap(err_, other.err_);
    }

private:
    E err_;
};

template <>
class Unexpected<void> {
public:
    using error_type = void;

    constexpr Unexpected() noexcept = default;

    constexpr explicit Unexpected(InPlaceT) noexcept {}

    constexpr Unexpected(Void) noexcept {}

    constexpr Unexpected(const Unexpected &) noexcept = default;
    constexpr Unexpected(Unexpected &&) noexcept = default;
    constexpr Unexpected &operator=(const Unexpected &) noexcept = default;
    constexpr Unexpected &operator=(Unexpected &&) noexcept = default;
    constexpr ~Unexpected() = default;

    constexpr void error() const noexcept {}

    constexpr void swap(Unexpected &) noexcept {}
};

template <class E1, class E2>
    requires((is_void_v<E1> && is_void_v<E2>) || (!is_void_v<E1> && !is_void_v<E2> && NothrowEqComparable<E1, E2>) )
[[nodiscard]] constexpr bool operator==(const Unexpected<E1> &lhs, const Unexpected<E2> &rhs) noexcept {
    if constexpr (is_void_v<E1>) {
        return true;
    } else {
        return static_cast<bool>(lhs.error() == rhs.error());
    }
}

template <class E>
Unexpected(E) -> Unexpected<E>;

template <class E>
constexpr void swap(Unexpected<E> &lhs, Unexpected<E> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

struct OkTag {
    explicit constexpr OkTag() = default;
};

template <ObjectType T>
class Ok {
    static_assert(NothrowMoveOrImmovable<T>, "loia::Ok forbids throwing destructors and throwing move operations");

public:
    using value_type = T;

    constexpr Ok(const Ok &) = default;
    constexpr Ok(Ok &&) = default;
    constexpr Ok &operator=(const Ok &) = default;
    constexpr Ok &operator=(Ok &&) = default;

    template <class U = T>
        requires(!SameAs<remove_cvref_t<U>, Ok> && !SameAs<remove_cvref_t<U>, InPlaceT> && is_constructible_v<T, U>)
    constexpr explicit Ok(U &&val) noexcept(is_nothrow_constructible_v<T, U>) : val_(loia::forward<U>(val)) {}

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr explicit Ok(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) : val_(loia::forward<Args>(args)...) {}

    template <class Self>
    [[nodiscard]] constexpr detail::like_t<Self, T> value(this Self &&self) noexcept {
        return detail::forward_like<Self>(detail::as_base<Ok>(self).val_);
    }

    constexpr void swap(Ok &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(val_, other.val_))) {
        detail::adl_swap_impl::adl_swap(val_, other.val_);
    }

private:
    T val_;
};

template <ObjectType T1, ObjectType T2>
    requires(NothrowEqComparable<T1, T2>)
[[nodiscard]] constexpr bool operator==(const Ok<T1> &lhs, const Ok<T2> &rhs) noexcept {
    return static_cast<bool>(lhs.value() == rhs.value());
}

template <ObjectType T>
Ok(T) -> Ok<T>;

template <ObjectType T>
constexpr void swap(Ok<T> &lhs, Ok<T> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

[[nodiscard]] constexpr OkTag ok() noexcept { return OkTag{}; }

template <class T>
    requires(ObjectType<decay_t<T>> && is_constructible_v<decay_t<T>, T>)
[[nodiscard]] constexpr Ok<decay_t<T>> ok(T &&v) noexcept(is_nothrow_constructible_v<decay_t<T>, T>) {
    return Ok<decay_t<T>>(loia::forward<T>(v));
}

[[nodiscard]] constexpr Unexpected<void> err() noexcept { return Unexpected<void>{}; }

template <class E>
    requires(!is_void_v<decay_t<E>> && !is_never_v<decay_t<E>> && is_constructible_v<decay_t<E>, E>)
[[nodiscard]] constexpr Unexpected<decay_t<E>> err(E &&e) noexcept(is_nothrow_constructible_v<decay_t<E>, E>) {
    return Unexpected<decay_t<E>>(loia::forward<E>(e));
}

namespace detail {

template <class T>
inline constexpr bool is_unexpected_v = false;

template <class E>
inline constexpr bool is_unexpected_v<Unexpected<E>> = true;

template <class T>
inline constexpr bool is_ok_v = false;

template <ObjectType T>
inline constexpr bool is_ok_v<Ok<T>> = true;

template <class T>
inline constexpr bool is_expected_v = false;

template <class T, class E>
inline constexpr bool is_expected_v<Expected<T, E>> = true;

template <class Exp, class T>
inline constexpr bool is_expected_of_t_v = false;

template <class T, class E>
inline constexpr bool is_expected_of_t_v<Expected<T, E>, T> = true;

template <class Exp, class E>
inline constexpr bool is_expected_with_err_v = false;

template <class T, class E>
inline constexpr bool is_expected_with_err_v<Expected<T, E>, E> = true;

template <class F, class E, class... Args>
concept ExpectedAndThenFn = Invocable<F, Args...> && is_expected_v<remove_cvref_t<invoke_result_t<F, Args...>>> &&
                            (is_never_v<E> || is_expected_with_err_v<remove_cvref_t<invoke_result_t<F, Args...>>, E>);

template <class F, class... Args>
concept ExpectedTransformFn =
    Invocable<F, Args...> && !is_rvalue_reference_v<invoke_result_t<F, Args...>> &&
    !SameAs<remove_cv_t<invoke_result_t<F, Args...>>, InPlaceT> && !SameAs<remove_cv_t<invoke_result_t<F, Args...>>, UnexpectT> &&
    !SameAs<remove_cv_t<invoke_result_t<F, Args...>>, OkTag> && !is_ok_v<remove_cv_t<invoke_result_t<F, Args...>>> &&
    !is_unexpected_v<remove_cv_t<invoke_result_t<F, Args...>>>;

template <class F, class T, class E, class ErrRef>
concept ExpectedOrElseFn =
    !is_never_v<E> && ((is_void_v<E> && Invocable<F> && is_expected_of_t_v<remove_cvref_t<invoke_result_t<F>>, T>) ||
                       (!is_void_v<E> && Invocable<F, ErrRef> && is_expected_of_t_v<remove_cvref_t<invoke_result_t<F, ErrRef>>, T>) );

template <class F, class E, class ErrRef>
concept ExpectedTransformErrorFn =
    !is_never_v<E> && ((is_void_v<E> && Invocable<F> && !is_reference_v<invoke_result_t<F>>) ||
                       (!is_void_v<E> && Invocable<F, ErrRef> && !is_reference_v<invoke_result_t<F, ErrRef>>) );

template <class T>
struct ExpectedOptionalParts {
    static constexpr bool is_optional = false;
};

template <class U>
struct ExpectedOptionalParts<Optional<U>> {
    static constexpr bool is_optional = true;
    using inner_t = U;
};

struct ExpectedUninitTag {};

struct ExpectedTransformValTag {};

struct ExpectedTransformErrTag {};

template <class Self, class E, bool VoidOrNever = (is_void_v<E> || is_never_v<E>)>
struct err_like {
    using type = like_t<Self, E>;
};

template <class Self, class E>
struct err_like<Self, E, true> {
    using type = void;
};

template <class Self, class E>
using err_like_t = typename err_like<Self, E>::type;

template <class Self, class E, bool VoidOrNever = (is_void_v<E> || is_never_v<E>)>
struct err_move_or_cref {
    using type = move_or_cref_t<Self, E>;
};

template <class Self, class E>
struct err_move_or_cref<Self, E, true> {
    using type = void;
};

template <class Self, class E>
using err_move_or_cref_t = typename err_move_or_cref<Self, E>::type;

// Per-error-type traits unifying object errors, void, and Never.
template <class E>
struct ExpectedErrTraits {
    using err_opt_t = Optional<E>;
    using err_opt_ref_t = Optional<E &>;
    using err_opt_cref_t = Optional<const E &>;

    static constexpr bool is_void_err = false;
    static constexpr bool is_never_err = false;
    static constexpr bool is_empty_err = is_stateless_empty_v<E> && !is_final_v<E>;

    static constexpr bool copy_constructible = is_copy_constructible_v<E>;
    static constexpr bool trivial_copy_constructible = is_trivially_copy_constructible_v<E>;
    static constexpr bool nothrow_copy_constructible = is_nothrow_copy_constructible_v<E>;

    static constexpr bool move_constructible = is_move_constructible_v<E>;
    static constexpr bool trivial_move_constructible = is_trivially_move_constructible_v<E>;
    static constexpr bool nothrow_move_constructible = is_nothrow_move_constructible_v<E>;

    static constexpr bool copy_assignable = is_copy_assignable_v<E>;
    static constexpr bool trivial_copy_assignable = is_trivially_copy_assignable_v<E>;
    static constexpr bool nothrow_copy_assignable = is_nothrow_copy_assignable_v<E>;

    static constexpr bool move_assignable = is_move_assignable_v<E>;
    static constexpr bool trivial_move_assignable = is_trivially_move_assignable_v<E>;
    static constexpr bool nothrow_move_assignable = is_nothrow_move_assignable_v<E>;

    static constexpr bool trivial_destructible = is_trivially_destructible_v<E>;
    static constexpr bool trivially_relocatable = is_trivially_relocatable_v<E>;

    static constexpr bool swappable = move_constructible && requires(E &a, E &b) { detail::adl_swap_impl::adl_swap(a, b); };
    static constexpr bool nothrow_swappable =
        nothrow_move_constructible && noexcept(detail::adl_swap_impl::adl_swap(loia::declval<E &>(), loia::declval<E &>()));

    template <class... Args>
    static constexpr bool constructible_from = is_constructible_v<E, Args...>;
    template <class... Args>
    static constexpr bool nothrow_constructible_from = is_nothrow_constructible_v<E, Args...>;
};

struct ExpectedTrivialErrBase {
    using err_opt_t = Optional<void>;
    using err_opt_ref_t = Optional<void>;
    using err_opt_cref_t = Optional<void>;

    static constexpr bool is_empty_err = true;
    static constexpr bool copy_constructible = true;
    static constexpr bool trivial_copy_constructible = true;
    static constexpr bool nothrow_copy_constructible = true;
    static constexpr bool move_constructible = true;
    static constexpr bool trivial_move_constructible = true;
    static constexpr bool nothrow_move_constructible = true;
    static constexpr bool copy_assignable = true;
    static constexpr bool trivial_copy_assignable = true;
    static constexpr bool nothrow_copy_assignable = true;
    static constexpr bool move_assignable = true;
    static constexpr bool trivial_move_assignable = true;
    static constexpr bool nothrow_move_assignable = true;
    static constexpr bool trivial_destructible = true;
    static constexpr bool trivially_relocatable = true;
    static constexpr bool swappable = true;
    static constexpr bool nothrow_swappable = true;
};

template <>
struct ExpectedErrTraits<void> : ExpectedTrivialErrBase {
    static constexpr bool is_void_err = true;
    static constexpr bool is_never_err = false;

    template <class... Args>
    static constexpr bool constructible_from = (sizeof...(Args) == 0);
    template <class... Args>
    static constexpr bool nothrow_constructible_from = (sizeof...(Args) == 0);
};

template <class E>
    requires(is_never_v<E>)
struct ExpectedErrTraits<E> : ExpectedTrivialErrBase {
    static constexpr bool is_void_err = false;
    static constexpr bool is_never_err = true;

    template <class... Args>
    static constexpr bool constructible_from = false;
    template <class... Args>
    static constexpr bool nothrow_constructible_from = false;
};

template <class G, class E, bool IsMove>
consteval bool expected_err_constructible() {
    if constexpr (is_never_v<G> || (is_void_v<G> && is_void_v<E>) ) {
        return true;
    } else if constexpr (is_never_v<E> || is_void_v<G> || is_void_v<E>) {
        return false;
    } else if constexpr (IsMove) {
        return is_constructible_v<E, G>;
    } else {
        return is_constructible_v<E, const G &>;
    }
}

template <class G, class E, bool IsMove>
consteval bool expected_err_convertible() {
    if constexpr (is_never_v<G> || (is_void_v<G> && is_void_v<E>) ) {
        return true;
    } else if constexpr (is_never_v<E> || is_void_v<G> || is_void_v<E>) {
        return false;
    } else if constexpr (IsMove) {
        return is_convertible_v<G, E>;
    } else {
        return is_convertible_v<const G &, E>;
    }
}

template <class G, class E, bool IsMove>
consteval bool expected_err_nothrow() {
    if constexpr (is_never_v<G> || (is_void_v<G> && is_void_v<E>) ) {
        return true;
    } else if constexpr (is_never_v<E> || is_void_v<G> || is_void_v<E>) {
        return false;
    } else if constexpr (IsMove) {
        return is_nothrow_constructible_v<E, G>;
    } else {
        return is_nothrow_constructible_v<E, const G &>;
    }
}

template <class T, class Exp>
inline constexpr bool expected_value_not_constructible_from_v =
    !is_constructible_v<T, Exp &> && !is_constructible_v<T, Exp> && !is_constructible_v<T, const Exp &> &&
    !is_constructible_v<T, const Exp> && !is_convertible_v<Exp &, T> && !is_convertible_v<Exp, T> && !is_convertible_v<const Exp &, T> &&
    !is_convertible_v<const Exp, T>;

template <class F, class E, bool IsConst>
consteval bool expected_inspect_err_invocable() {
    if constexpr (is_never_v<E>) {
        return true;
    } else if constexpr (is_void_v<E>) {
        return is_invocable_v<F>;
    } else if constexpr (IsConst) {
        return is_invocable_v<F, const E &>;
    } else {
        return is_invocable_v<F, E &>;
    }
}

template <class U, class Saved, class... Args>
constexpr void construct_empty_in_place(U &ref, Saved &guard_var, Args &&...args) noexcept(is_nothrow_constructible_v<U, Args...>) {
    if constexpr (sizeof...(Args) > 0) {
        if consteval {
            ref = remove_const_t<U>(loia::forward<Args>(args)...);
        } else {
            const Saved saved = guard_var;
            auto restore = loia::make_defer([&]() noexcept { guard_var = saved; });
            loia::construct_at(loia::addressof(ref), loia::forward<Args>(args)...);
            restore.dismiss();
            guard_var = saved;
        }
    }
}

// Empty-base helpers for zero-overhead empty-error / empty-pair storage.
template <class E>
struct ExpectedEmptyErrBase : remove_const_t<E> {
    constexpr ExpectedEmptyErrBase() noexcept = default;

    template <class... Args>
    constexpr explicit ExpectedEmptyErrBase(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : remove_const_t<E>(loia::forward<Args>(args)...) {}

    template <class F, class... Args>
    constexpr explicit ExpectedEmptyErrBase(ExpectedTransformErrTag, F &&f, Args &&...args)
        : remove_const_t<E>(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    constexpr E &err_ref() & noexcept { return static_cast<E &>(*this); }

    constexpr const E &err_ref() const & noexcept { return static_cast<const E &>(*this); }
};

template <class T, class E, bool SameEmpty = SameAs<remove_const_t<T>, remove_const_t<E>>>
struct ExpectedEmptyPairBase;

template <class T, class E>
struct ExpectedEmptyPairBase<T, E, true> : remove_const_t<T> {
    constexpr ExpectedEmptyPairBase() noexcept = default;

    template <class... Args>
    constexpr explicit ExpectedEmptyPairBase(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : remove_const_t<T>(loia::forward<Args>(args)...) {}

    template <class... Args>
    constexpr explicit ExpectedEmptyPairBase(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : remove_const_t<T>(loia::forward<Args>(args)...) {}

    template <class F, class... Args>
    constexpr explicit ExpectedEmptyPairBase(ExpectedTransformValTag, F &&f, Args &&...args)
        : remove_const_t<T>(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    template <class F, class... Args>
    constexpr explicit ExpectedEmptyPairBase(ExpectedTransformErrTag, F &&f, Args &&...args)
        : remove_const_t<T>(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    constexpr T &val_ref() & noexcept { return static_cast<T &>(*this); }

    constexpr const T &val_ref() const & noexcept { return static_cast<const T &>(*this); }

    constexpr E &err_ref() & noexcept { return static_cast<E &>(*this); }

    constexpr const E &err_ref() const & noexcept { return static_cast<const E &>(*this); }
};

template <class T, class E>
struct
#if defined(_MSC_VER)
    __declspec(empty_bases)
#endif
    ExpectedEmptyPairBase<T, E, false> : remove_const_t<T>,
                                         remove_const_t<E> {
    constexpr ExpectedEmptyPairBase() noexcept = default;

    template <class... Args>
    constexpr explicit ExpectedEmptyPairBase(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : remove_const_t<T>(loia::forward<Args>(args)...) {}

    template <class... Args>
    constexpr explicit ExpectedEmptyPairBase(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : remove_const_t<E>(loia::forward<Args>(args)...) {}

    template <class F, class... Args>
    constexpr explicit ExpectedEmptyPairBase(ExpectedTransformValTag, F &&f, Args &&...args)
        : remove_const_t<T>(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    template <class F, class... Args>
    constexpr explicit ExpectedEmptyPairBase(ExpectedTransformErrTag, F &&f, Args &&...args)
        : remove_const_t<E>(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    constexpr T &val_ref() & noexcept { return static_cast<T &>(*this); }

    constexpr const T &val_ref() const & noexcept { return static_cast<const T &>(*this); }

    constexpr E &err_ref() & noexcept { return static_cast<E &>(*this); }

    constexpr const E &err_ref() const & noexcept { return static_cast<const E &>(*this); }
};

// Storage modes for Expected<T, E> (object T).
enum class ExpectedValMode : u8 { NeverErr, VoidErr, BothEmpty, General };

template <class T, class E>
consteval ExpectedValMode select_expected_val_mode() {
    if constexpr (is_never_v<E>) {
        return ExpectedValMode::NeverErr;
    } else if constexpr (is_void_v<E>) {
        return ExpectedValMode::VoidErr;
    } else if constexpr (is_stateless_empty_v<T> && !is_final_v<T> && is_stateless_empty_v<E> && !is_final_v<E> &&
                         (SameAs<remove_const_t<T>, remove_const_t<E>> ||
                          (!is_base_of_v<remove_const_t<T>, remove_const_t<E>> && !is_base_of_v<remove_const_t<E>, remove_const_t<T>>) )) {
        return ExpectedValMode::BothEmpty;
    } else {
        return ExpectedValMode::General;
    }
}

template <class T, class E, ExpectedValMode Mode = select_expected_val_mode<T, E>()>
struct ExpectedValStorage;

// Infallible Expected<T, Never>: sizeof == sizeof(T), no bool tag.
template <class T, class E>
struct ExpectedValStorage<T, E, ExpectedValMode::NeverErr> {
    union {
        char uninit_;
        T val_;
    };

    constexpr explicit ExpectedValStorage(ExpectedUninitTag) noexcept : uninit_(0) {}

    template <class... Args>
    constexpr explicit ExpectedValStorage(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : val_(loia::forward<Args>(args)...) {}

    template <class F, class... Args>
    constexpr explicit ExpectedValStorage(ExpectedTransformValTag, F &&f, Args &&...args)
        : val_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    constexpr ExpectedValStorage(const ExpectedValStorage &)
        requires(is_trivially_copy_constructible_v<T>)
    = default;
    constexpr ExpectedValStorage(ExpectedValStorage &&)
        requires(is_trivially_move_constructible_v<T>)
    = default;
    constexpr ExpectedValStorage &operator=(const ExpectedValStorage &)
        requires(is_trivially_copy_assignable_v<T>)
    = default;
    constexpr ExpectedValStorage &operator=(ExpectedValStorage &&)
        requires(is_trivially_move_assignable_v<T>)
    = default;

    constexpr ~ExpectedValStorage()
        requires(is_trivially_destructible_v<T>)
    = default;

    constexpr ~ExpectedValStorage() {}

    [[nodiscard]] static constexpr bool has_val() noexcept { return true; }

    constexpr void set_has_val(bool) noexcept {}

    [[nodiscard]] constexpr T &val_ref() & noexcept { return val_; }

    [[nodiscard]] constexpr const T &val_ref() const & noexcept { return val_; }

    template <class... Args>
    constexpr void construct_val(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<T> && is_trivially_move_assignable_v<T>) {
                *this = ExpectedValStorage(in_place, loia::forward<Args>(args)...);
                return;
            }
        }
        loia::construct_at(loia::addressof(val_), loia::forward<Args>(args)...);
    }

    constexpr void destroy_val() noexcept { loia::destroy_at(loia::addressof(val_)); }

    constexpr void destroy_active() noexcept { destroy_val(); }
};

// Expected<T, void>: uses OptionalStorage<T>, so sizeof(Expected<Empty, void>) == 1.
template <class T, class E>
struct ExpectedValStorage<T, E, ExpectedValMode::VoidErr> {
    static constexpr bool kEmptyVal = is_stateless_empty_v<T> && !is_final_v<T>;
    using Inner = OptionalStorage<T, kEmptyVal>;

#if defined(_MSC_VER)
    [[msvc::no_unique_address]] Inner inner_{};
#else
    [[no_unique_address]] Inner inner_{};
#endif
    bool has_val_ = false;

    constexpr explicit ExpectedValStorage(ExpectedUninitTag, bool hv = false) noexcept : inner_(), has_val_(hv) {}

    template <class... Args>
    constexpr explicit ExpectedValStorage(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : inner_(in_place, loia::forward<Args>(args)...), has_val_(true) {}

    constexpr explicit ExpectedValStorage(UnexpectT) noexcept : inner_(), has_val_(false) {}

    template <class F, class... Args>
    constexpr explicit ExpectedValStorage(ExpectedTransformValTag, F &&f, Args &&...args)
        : inner_(OptionalTransformTag{}, loia::forward<F>(f), loia::forward<Args>(args)...), has_val_(true) {}

    constexpr ExpectedValStorage(const ExpectedValStorage &)
        requires(is_trivially_copy_constructible_v<T>)
    = default;
    constexpr ExpectedValStorage(ExpectedValStorage &&)
        requires(is_trivially_move_constructible_v<T>)
    = default;
    constexpr ExpectedValStorage &operator=(const ExpectedValStorage &)
        requires(is_trivially_copy_assignable_v<T>)
    = default;
    constexpr ExpectedValStorage &operator=(ExpectedValStorage &&)
        requires(is_trivially_move_assignable_v<T>)
    = default;

    constexpr ~ExpectedValStorage()
        requires(is_trivially_destructible_v<T>)
    = default;

    constexpr ~ExpectedValStorage() {}

    [[nodiscard]] constexpr bool has_val() const noexcept { return has_val_; }

    constexpr void set_has_val(bool hv) noexcept { has_val_ = hv; }

    [[nodiscard]] constexpr T &val_ref() & noexcept { return inner_.ref(); }

    [[nodiscard]] constexpr const T &val_ref() const & noexcept { return inner_.ref(); }

    template <class... Args>
    constexpr void construct_val(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if constexpr (kEmptyVal) {
            if constexpr (sizeof...(Args) > 0) {
                if consteval {
                    inner_.ref() = remove_const_t<T>(loia::forward<Args>(args)...);
                } else {
                    auto restore = loia::make_defer([&]() noexcept { has_val_ = false; });
                    loia::construct_at(loia::addressof(inner_.ref()), loia::forward<Args>(args)...);
                    restore.dismiss();
                }
            }
        } else {
            if consteval {
                if constexpr (is_trivially_destructible_v<T> && is_trivially_move_assignable_v<T>) {
                    inner_ = Inner(in_place, loia::forward<Args>(args)...);
                    return;
                }
            }
            loia::construct_at(loia::addressof(inner_.value_), loia::forward<Args>(args)...);
        }
    }

    constexpr void construct_err() noexcept {}

    constexpr void destroy_val() noexcept {
        if constexpr (!kEmptyVal) {
            loia::destroy_at(loia::addressof(inner_.value_));
        }
    }

    constexpr void destroy_err() noexcept {}

    constexpr void destroy_active() noexcept {
        if (has_val_) {
            destroy_val();
        }
    }
};

// Expected<EmptyOk, EmptyErr>: sizeof == 1.
template <class T, class E>
struct ExpectedValStorage<T, E, ExpectedValMode::BothEmpty> {
#if defined(_MSC_VER)
    [[msvc::no_unique_address]] ExpectedEmptyPairBase<T, E> pair_{};
#else
    [[no_unique_address]] ExpectedEmptyPairBase<T, E> pair_{};
#endif
    bool has_val_ = false;

    constexpr explicit ExpectedValStorage(ExpectedUninitTag, bool hv = false) noexcept : pair_{}, has_val_(hv) {}

    template <class... Args>
    constexpr explicit ExpectedValStorage(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : pair_(in_place, loia::forward<Args>(args)...), has_val_(true) {}

    template <class... Args>
    constexpr explicit ExpectedValStorage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : pair_(unexpect, loia::forward<Args>(args)...), has_val_(false) {}

    template <class F, class... Args>
    constexpr explicit ExpectedValStorage(ExpectedTransformValTag tag, F &&f, Args &&...args)
        : pair_(tag, loia::forward<F>(f), loia::forward<Args>(args)...), has_val_(true) {}

    template <class F, class... Args>
    constexpr explicit ExpectedValStorage(ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : pair_(tag, loia::forward<F>(f), loia::forward<Args>(args)...), has_val_(false) {}

    constexpr ExpectedValStorage(const ExpectedValStorage &) = default;
    constexpr ExpectedValStorage(ExpectedValStorage &&) = default;
    constexpr ExpectedValStorage &operator=(const ExpectedValStorage &) = default;
    constexpr ExpectedValStorage &operator=(ExpectedValStorage &&) = default;
    constexpr ~ExpectedValStorage() = default;

    [[nodiscard]] constexpr bool has_val() const noexcept { return has_val_; }

    constexpr void set_has_val(bool hv) noexcept { has_val_ = hv; }

    [[nodiscard]] constexpr T &val_ref() & noexcept { return pair_.val_ref(); }

    [[nodiscard]] constexpr const T &val_ref() const & noexcept { return pair_.val_ref(); }

    [[nodiscard]] constexpr E &err_ref() & noexcept { return pair_.err_ref(); }

    [[nodiscard]] constexpr const E &err_ref() const & noexcept { return pair_.err_ref(); }

    template <class... Args>
    constexpr void construct_val(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        construct_empty_in_place(pair_.val_ref(), has_val_, loia::forward<Args>(args)...);
    }

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        construct_empty_in_place(pair_.err_ref(), has_val_, loia::forward<Args>(args)...);
    }

    constexpr void destroy_val() noexcept {}

    constexpr void destroy_err() noexcept {}

    constexpr void destroy_active() noexcept {}
};

// General Expected<T, E>.
template <class T, class E>
struct ExpectedValStorage<T, E, ExpectedValMode::General> {
    union Raw {
        char uninit_;
        T val_;
        E err_;

        constexpr explicit Raw(ExpectedUninitTag) noexcept : uninit_(0) {}

        template <class... Args>
        constexpr explicit Raw(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
            : val_(loia::forward<Args>(args)...) {}

        template <class... Args>
        constexpr explicit Raw(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
            : err_(loia::forward<Args>(args)...) {}

        template <class F, class... Args>
        constexpr explicit Raw(ExpectedTransformValTag, F &&f, Args &&...args)
            : val_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

        template <class F, class... Args>
        constexpr explicit Raw(ExpectedTransformErrTag, F &&f, Args &&...args)
            : err_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

        constexpr Raw(const Raw &)
            requires(is_trivially_copy_constructible_v<T> && is_trivially_copy_constructible_v<E>)
        = default;
        constexpr Raw(Raw &&)
            requires(is_trivially_move_constructible_v<T> && is_trivially_move_constructible_v<E>)
        = default;
        constexpr Raw &operator=(const Raw &)
            requires(is_trivially_copy_assignable_v<T> && is_trivially_copy_assignable_v<E>)
        = default;
        constexpr Raw &operator=(Raw &&)
            requires(is_trivially_move_assignable_v<T> && is_trivially_move_assignable_v<E>)
        = default;

        constexpr ~Raw()
            requires(is_trivially_destructible_v<T> && is_trivially_destructible_v<E>)
        = default;

        constexpr ~Raw() {}
    };

    Raw raw_;
    bool has_val_;

    constexpr explicit ExpectedValStorage(ExpectedUninitTag, bool hv = false) noexcept : raw_(ExpectedUninitTag{}), has_val_(hv) {}

    template <class... Args>
    constexpr explicit ExpectedValStorage(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : raw_(in_place, loia::forward<Args>(args)...), has_val_(true) {}

    template <class... Args>
    constexpr explicit ExpectedValStorage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : raw_(unexpect, loia::forward<Args>(args)...), has_val_(false) {}

    template <class F, class... Args>
    constexpr explicit ExpectedValStorage(ExpectedTransformValTag tag, F &&f, Args &&...args)
        : raw_(tag, loia::forward<F>(f), loia::forward<Args>(args)...), has_val_(true) {}

    template <class F, class... Args>
    constexpr explicit ExpectedValStorage(ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : raw_(tag, loia::forward<F>(f), loia::forward<Args>(args)...), has_val_(false) {}

    constexpr ExpectedValStorage(const ExpectedValStorage &)
        requires(is_trivially_copy_constructible_v<T> && is_trivially_copy_constructible_v<E>)
    = default;
    constexpr ExpectedValStorage(ExpectedValStorage &&)
        requires(is_trivially_move_constructible_v<T> && is_trivially_move_constructible_v<E>)
    = default;
    constexpr ExpectedValStorage &operator=(const ExpectedValStorage &)
        requires(is_trivially_copy_assignable_v<T> && is_trivially_copy_assignable_v<E>)
    = default;
    constexpr ExpectedValStorage &operator=(ExpectedValStorage &&)
        requires(is_trivially_move_assignable_v<T> && is_trivially_move_assignable_v<E>)
    = default;

    constexpr ~ExpectedValStorage()
        requires(is_trivially_destructible_v<T> && is_trivially_destructible_v<E>)
    = default;

    constexpr ~ExpectedValStorage() {}

    [[nodiscard]] constexpr bool has_val() const noexcept { return has_val_; }

    constexpr void set_has_val(bool hv) noexcept { has_val_ = hv; }

    [[nodiscard]] constexpr T &val_ref() & noexcept { return raw_.val_; }

    [[nodiscard]] constexpr const T &val_ref() const & noexcept { return raw_.val_; }

    [[nodiscard]] constexpr E &err_ref() & noexcept { return raw_.err_; }

    [[nodiscard]] constexpr const E &err_ref() const & noexcept { return raw_.err_; }

    template <class... Args>
    constexpr void construct_val(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<T> && is_trivially_destructible_v<E> && is_trivially_move_assignable_v<T> &&
                          is_trivially_move_assignable_v<E>) {
                raw_ = Raw(in_place, loia::forward<Args>(args)...);
                return;
            } else if constexpr (is_trivially_default_constructible_v<T> && is_trivially_move_assignable_v<T>) {
                raw_.val_ = T(loia::forward<Args>(args)...);
                return;
            }
        }
        loia::construct_at(loia::addressof(raw_.val_), loia::forward<Args>(args)...);
    }

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<T> && is_trivially_destructible_v<E> && is_trivially_move_assignable_v<T> &&
                          is_trivially_move_assignable_v<E>) {
                raw_ = Raw(unexpect, loia::forward<Args>(args)...);
                return;
            } else if constexpr (is_trivially_default_constructible_v<E> && is_trivially_move_assignable_v<E>) {
                raw_.err_ = E(loia::forward<Args>(args)...);
                return;
            }
        }
        loia::construct_at(loia::addressof(raw_.err_), loia::forward<Args>(args)...);
    }

    constexpr void destroy_val() noexcept { loia::destroy_at(loia::addressof(raw_.val_)); }

    constexpr void destroy_err() noexcept { loia::destroy_at(loia::addressof(raw_.err_)); }

    constexpr void destroy_active() noexcept {
        if (has_val_) {
            destroy_val();
        } else {
            destroy_err();
        }
    }
};

// Storage modes for Expected<void, E> and Expected<T &, E>.
enum class ExpectedErrMode : u8 { NeverErr, VoidErr, EmptyErr, General };

template <class E>
consteval ExpectedErrMode select_expected_err_mode() {
    if constexpr (is_never_v<E>) {
        return ExpectedErrMode::NeverErr;
    } else if constexpr (is_void_v<E>) {
        return ExpectedErrMode::VoidErr;
    } else if constexpr (is_stateless_empty_v<E> && !is_final_v<E>) {
        return ExpectedErrMode::EmptyErr;
    } else {
        return ExpectedErrMode::General;
    }
}

template <class E, ExpectedErrMode Mode = select_expected_err_mode<E>()>
struct ExpectedVoidStorage;

template <class E>
struct ExpectedVoidStorage<E, ExpectedErrMode::NeverErr> {
    constexpr ExpectedVoidStorage() noexcept = default;

    constexpr explicit ExpectedVoidStorage(ExpectedUninitTag, bool = true) noexcept {}

    [[nodiscard]] static constexpr bool has_val() noexcept { return true; }

    constexpr void set_has_val(bool) noexcept {}

    constexpr void destroy_err() noexcept {}
};

template <class E>
struct ExpectedVoidStorage<E, ExpectedErrMode::VoidErr> {
    bool has_val_ = true;

    constexpr ExpectedVoidStorage() noexcept = default;

    constexpr explicit ExpectedVoidStorage(ExpectedUninitTag, bool hv) noexcept : has_val_(hv) {}

    constexpr explicit ExpectedVoidStorage(UnexpectT) noexcept : has_val_(false) {}

    [[nodiscard]] constexpr bool has_val() const noexcept { return has_val_; }

    constexpr void set_has_val(bool hv) noexcept { has_val_ = hv; }

    constexpr void construct_err() noexcept {}

    constexpr void destroy_err() noexcept {}
};

template <class E>
struct ExpectedVoidStorage<E, ExpectedErrMode::EmptyErr> {
#if defined(_MSC_VER)
    [[msvc::no_unique_address]] ExpectedEmptyErrBase<E> err_{};
#else
    [[no_unique_address]] ExpectedEmptyErrBase<E> err_{};
#endif
    bool has_val_ = true;

    constexpr ExpectedVoidStorage() noexcept = default;

    constexpr explicit ExpectedVoidStorage(ExpectedUninitTag, bool hv) noexcept : err_{}, has_val_(hv) {}

    template <class... Args>
    constexpr explicit ExpectedVoidStorage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : err_(unexpect, loia::forward<Args>(args)...), has_val_(false) {}

    template <class F, class... Args>
    constexpr explicit ExpectedVoidStorage(ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : err_(tag, loia::forward<F>(f), loia::forward<Args>(args)...), has_val_(false) {}

    [[nodiscard]] constexpr bool has_val() const noexcept { return has_val_; }

    constexpr void set_has_val(bool hv) noexcept { has_val_ = hv; }

    [[nodiscard]] constexpr E &err_ref() & noexcept { return err_.err_ref(); }

    [[nodiscard]] constexpr const E &err_ref() const & noexcept { return err_.err_ref(); }

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        construct_empty_in_place(err_.err_ref(), has_val_, loia::forward<Args>(args)...);
    }

    constexpr void destroy_err() noexcept {}
};

template <class E>
struct ExpectedVoidStorage<E, ExpectedErrMode::General> {
    union Raw {
        char dummy_;
        E err_;

        constexpr Raw() noexcept : dummy_(0) {}

        template <class... Args>
        constexpr explicit Raw(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
            : err_(loia::forward<Args>(args)...) {}

        template <class F, class... Args>
        constexpr explicit Raw(ExpectedTransformErrTag, F &&f, Args &&...args)
            : err_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

        constexpr Raw(const Raw &)
            requires(is_trivially_copy_constructible_v<E>)
        = default;
        constexpr Raw(Raw &&)
            requires(is_trivially_move_constructible_v<E>)
        = default;
        constexpr Raw &operator=(const Raw &)
            requires(is_trivially_copy_assignable_v<E>)
        = default;
        constexpr Raw &operator=(Raw &&)
            requires(is_trivially_move_assignable_v<E>)
        = default;

        constexpr ~Raw()
            requires(is_trivially_destructible_v<E>)
        = default;

        constexpr ~Raw() {}
    };

    Raw raw_;
    bool has_val_;

    constexpr ExpectedVoidStorage() noexcept : raw_(), has_val_(true) {}

    constexpr explicit ExpectedVoidStorage(ExpectedUninitTag, bool hv) noexcept : raw_(), has_val_(hv) {}

    template <class... Args>
    constexpr explicit ExpectedVoidStorage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : raw_(unexpect, loia::forward<Args>(args)...), has_val_(false) {}

    template <class F, class... Args>
    constexpr explicit ExpectedVoidStorage(ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : raw_(tag, loia::forward<F>(f), loia::forward<Args>(args)...), has_val_(false) {}

    constexpr ExpectedVoidStorage(const ExpectedVoidStorage &)
        requires(is_trivially_copy_constructible_v<E>)
    = default;
    constexpr ExpectedVoidStorage(ExpectedVoidStorage &&)
        requires(is_trivially_move_constructible_v<E>)
    = default;
    constexpr ExpectedVoidStorage &operator=(const ExpectedVoidStorage &)
        requires(is_trivially_copy_assignable_v<E>)
    = default;
    constexpr ExpectedVoidStorage &operator=(ExpectedVoidStorage &&)
        requires(is_trivially_move_assignable_v<E>)
    = default;

    constexpr ~ExpectedVoidStorage()
        requires(is_trivially_destructible_v<E>)
    = default;

    constexpr ~ExpectedVoidStorage() {}

    [[nodiscard]] constexpr bool has_val() const noexcept { return has_val_; }

    constexpr void set_has_val(bool hv) noexcept { has_val_ = hv; }

    [[nodiscard]] constexpr E &err_ref() & noexcept { return raw_.err_; }

    [[nodiscard]] constexpr const E &err_ref() const & noexcept { return raw_.err_; }

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<E> && is_trivially_move_assignable_v<E>) {
                raw_ = Raw(unexpect, loia::forward<Args>(args)...);
                return;
            }
        }
        loia::construct_at(loia::addressof(raw_.err_), loia::forward<Args>(args)...);
    }

    constexpr void destroy_err() noexcept {
        if (!has_val_) {
            loia::destroy_at(loia::addressof(raw_.err_));
        }
    }
};

// Storage for Expected<T &, E>: pointer-niche (sizeof == sizeof(T *)) for Never, void, and empty E.
template <class T, class E, ExpectedErrMode Mode = select_expected_err_mode<E>()>
struct ExpectedRefStorage;

template <class T, class E>
struct ExpectedRefStorage<T, E, ExpectedErrMode::NeverErr> {
    T *ptr_ = nullptr;

    constexpr explicit ExpectedRefStorage(ExpectedUninitTag, bool = true) noexcept {}

    constexpr explicit ExpectedRefStorage(InPlaceT, T *ptr) noexcept : ptr_(ptr) {}

    [[nodiscard]] static constexpr bool has_val() noexcept { return true; }

    constexpr void set_has_val(bool) noexcept {}

    [[nodiscard]] constexpr T *ptr() const noexcept { return ptr_; }

    constexpr void set_ptr(T *p) noexcept { ptr_ = p; }

    constexpr void destroy_err() noexcept {}
};

template <class T, class E>
struct ExpectedRefStorage<T, E, ExpectedErrMode::VoidErr> {
    T *ptr_ = nullptr;

    constexpr explicit ExpectedRefStorage(ExpectedUninitTag, bool = false) noexcept {}

    constexpr explicit ExpectedRefStorage(InPlaceT, T *ptr) noexcept : ptr_(ptr) {}

    constexpr explicit ExpectedRefStorage(UnexpectT) noexcept : ptr_(nullptr) {}

    [[nodiscard]] constexpr bool has_val() const noexcept { return ptr_ != nullptr; }

    constexpr void set_has_val(bool hv) noexcept {
        if (!hv) ptr_ = nullptr;
    }

    [[nodiscard]] constexpr T *ptr() const noexcept { return ptr_; }

    constexpr void set_ptr(T *p) noexcept { ptr_ = p; }

    constexpr void construct_err() noexcept { ptr_ = nullptr; }

    constexpr void destroy_err() noexcept {}
};

template <class T, class E>
struct ExpectedRefStorage<T, E, ExpectedErrMode::EmptyErr> {
    T *ptr_ = nullptr;
#if defined(_MSC_VER)
    [[msvc::no_unique_address]] ExpectedEmptyErrBase<E> err_{};
#else
    [[no_unique_address]] ExpectedEmptyErrBase<E> err_{};
#endif

    constexpr explicit ExpectedRefStorage(ExpectedUninitTag, bool = false) noexcept {}

    constexpr explicit ExpectedRefStorage(InPlaceT, T *ptr) noexcept : ptr_(ptr) {}

    template <class... Args>
    constexpr explicit ExpectedRefStorage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : ptr_(nullptr), err_(unexpect, loia::forward<Args>(args)...) {}

    template <class F, class... Args>
    constexpr explicit ExpectedRefStorage(ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : ptr_(nullptr), err_(tag, loia::forward<F>(f), loia::forward<Args>(args)...) {}

    [[nodiscard]] constexpr bool has_val() const noexcept { return ptr_ != nullptr; }

    constexpr void set_has_val(bool hv) noexcept {
        if (!hv) ptr_ = nullptr;
    }

    [[nodiscard]] constexpr T *ptr() const noexcept { return ptr_; }

    constexpr void set_ptr(T *p) noexcept { ptr_ = p; }

    [[nodiscard]] constexpr E &err_ref() & noexcept { return err_.err_ref(); }

    [[nodiscard]] constexpr const E &err_ref() const & noexcept { return err_.err_ref(); }

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        construct_empty_in_place(err_.err_ref(), ptr_, loia::forward<Args>(args)...);
        ptr_ = nullptr;
    }

    constexpr void destroy_err() noexcept {}
};

template <class T, class E>
struct ExpectedRefStorage<T, E, ExpectedErrMode::General> {
    union Raw {
        char uninit_;
        T *ptr_;
        E err_;

        constexpr explicit Raw(ExpectedUninitTag) noexcept : uninit_(0) {}

        constexpr explicit Raw(InPlaceT, T *ptr) noexcept : ptr_(ptr) {}

        template <class... Args>
        constexpr explicit Raw(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
            : err_(loia::forward<Args>(args)...) {}

        template <class F, class... Args>
        constexpr explicit Raw(ExpectedTransformErrTag, F &&f, Args &&...args)
            : err_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

        constexpr Raw(const Raw &)
            requires(is_trivially_copy_constructible_v<E>)
        = default;
        constexpr Raw(Raw &&)
            requires(is_trivially_move_constructible_v<E>)
        = default;
        constexpr Raw &operator=(const Raw &)
            requires(is_trivially_copy_assignable_v<E>)
        = default;
        constexpr Raw &operator=(Raw &&)
            requires(is_trivially_move_assignable_v<E>)
        = default;

        constexpr ~Raw()
            requires(is_trivially_destructible_v<E>)
        = default;

        constexpr ~Raw() {}
    };

    Raw raw_;
    bool has_val_;

    constexpr explicit ExpectedRefStorage(ExpectedUninitTag, bool hv = false) noexcept : raw_(ExpectedUninitTag{}), has_val_(hv) {}

    constexpr explicit ExpectedRefStorage(InPlaceT, T *ptr) noexcept : raw_(in_place, ptr), has_val_(true) {}

    template <class... Args>
    constexpr explicit ExpectedRefStorage(UnexpectT, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : raw_(unexpect, loia::forward<Args>(args)...), has_val_(false) {}

    template <class F, class... Args>
    constexpr explicit ExpectedRefStorage(ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : raw_(tag, loia::forward<F>(f), loia::forward<Args>(args)...), has_val_(false) {}

    constexpr ExpectedRefStorage(const ExpectedRefStorage &)
        requires(is_trivially_copy_constructible_v<E>)
    = default;
    constexpr ExpectedRefStorage(ExpectedRefStorage &&)
        requires(is_trivially_move_constructible_v<E>)
    = default;
    constexpr ExpectedRefStorage &operator=(const ExpectedRefStorage &)
        requires(is_trivially_copy_assignable_v<E>)
    = default;
    constexpr ExpectedRefStorage &operator=(ExpectedRefStorage &&)
        requires(is_trivially_move_assignable_v<E>)
    = default;

    constexpr ~ExpectedRefStorage()
        requires(is_trivially_destructible_v<E>)
    = default;

    constexpr ~ExpectedRefStorage() {}

    [[nodiscard]] constexpr bool has_val() const noexcept { return has_val_; }

    constexpr void set_has_val(bool hv) noexcept { has_val_ = hv; }

    [[nodiscard]] constexpr T *ptr() const noexcept { return raw_.ptr_; }

    [[nodiscard]] constexpr E &err_ref() & noexcept { return raw_.err_; }

    [[nodiscard]] constexpr const E &err_ref() const & noexcept { return raw_.err_; }

    constexpr void set_ptr(T *ptr) noexcept {
        if consteval {
            if constexpr (is_trivially_destructible_v<E> && is_trivially_move_assignable_v<E>) {
                raw_ = Raw(in_place, ptr);
                return;
            }
        }
        raw_.ptr_ = ptr;
    }

    template <class... Args>
    constexpr void construct_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        if consteval {
            if constexpr (is_trivially_destructible_v<E> && is_trivially_move_assignable_v<E>) {
                raw_ = Raw(unexpect, loia::forward<Args>(args)...);
                return;
            } else if constexpr (is_trivially_default_constructible_v<E> && is_trivially_move_assignable_v<E>) {
                raw_.err_ = E(loia::forward<Args>(args)...);
                return;
            }
        }
        loia::construct_at(loia::addressof(raw_.err_), loia::forward<Args>(args)...);
    }

    constexpr void destroy_err() noexcept {
        if (!has_val_) {
            loia::destroy_at(loia::addressof(raw_.err_));
        }
    }
};

} // namespace detail

template <class T, class E>
class [[nodiscard]] Expected {
    static_assert(!is_reference_v<T>, "loia::Expected value type cannot be an rvalue reference");
    static_assert(!SameAs<remove_cv_t<T>, InPlaceT>, "loia::Expected value type cannot be InPlaceT");
    static_assert(!SameAs<remove_cv_t<T>, UnexpectT>, "loia::Expected value type cannot be UnexpectT");
    static_assert(!SameAs<remove_cv_t<T>, OkTag>, "loia::Expected value type cannot be OkTag");
    static_assert(!detail::is_ok_v<remove_cv_t<T>>, "loia::Expected value type cannot be Ok");
    static_assert(!detail::is_unexpected_v<remove_cv_t<T>>, "loia::Expected value type cannot be Unexpected");
    static_assert(!is_reference_v<E>, "loia::Expected error type cannot be a reference");
    static_assert(!is_void_v<E> || SameAs<E, void>, "loia::Expected void error must be unqualified void");
    static_assert(NothrowMoveOrImmovable<T>, "loia::Expected forbids throwing destructors and throwing move operations for value type");
    static_assert(is_void_v<E> || is_never_v<E> || NothrowMoveOrImmovable<E>,
                  "loia::Expected forbids throwing destructors and throwing move operations for error type");

    template <class T2, class E2>
    friend class Expected;

    using ErrTraits = detail::ExpectedErrTraits<E>;
    using Storage = detail::ExpectedValStorage<T, E>;

    static constexpr bool kCanCopyCtor = is_copy_constructible_v<T> && ErrTraits::copy_constructible;
    static constexpr bool kTrivialCopyCtor = kCanCopyCtor && is_trivially_copy_constructible_v<T> && ErrTraits::trivial_copy_constructible;
    static constexpr bool kCanMoveCtor = is_move_constructible_v<T> && ErrTraits::move_constructible;
    static constexpr bool kTrivialMoveCtor = kCanMoveCtor && is_trivially_move_constructible_v<T> && ErrTraits::trivial_move_constructible;
    static constexpr bool kTrivialDtor = is_trivially_destructible_v<T> && ErrTraits::trivial_destructible;

    static constexpr bool kCanCopyAssign = is_copy_constructible_v<T> && is_copy_assignable_v<T> && ErrTraits::copy_constructible &&
                                           ErrTraits::copy_assignable && (is_move_constructible_v<T> || ErrTraits::move_constructible);

    static constexpr bool kTrivialCopyAssign = kCanCopyAssign && kTrivialDtor && is_trivially_copy_constructible_v<T> &&
                                               is_trivially_copy_assignable_v<T> && ErrTraits::trivial_copy_constructible &&
                                               ErrTraits::trivial_copy_assignable;

    static constexpr bool kCanMoveAssign =
        is_move_constructible_v<T> && is_move_assignable_v<T> && ErrTraits::move_constructible && ErrTraits::move_assignable;

    static constexpr bool kTrivialMoveAssign = kCanMoveAssign && kTrivialDtor && is_trivially_move_constructible_v<T> &&
                                               is_trivially_move_assignable_v<T> && ErrTraits::trivial_move_constructible &&
                                               ErrTraits::trivial_move_assignable;

public:
    using value_type = T;
    using error_type = E;
    using unexpected_type = Unexpected<E>;

    Expected() = delete;

    constexpr Expected(const Expected &)
        requires(kTrivialCopyCtor)
    = default;

    constexpr Expected(const Expected &other) noexcept(is_nothrow_copy_constructible_v<T> && ErrTraits::nothrow_copy_constructible)
        requires(kCanCopyCtor && !kTrivialCopyCtor)
        : storage_(detail::ExpectedUninitTag{}) {
        if (other.storage_.has_val()) {
            storage_.construct_val(other.storage_.val_ref());
            storage_.set_has_val(true);
        } else if constexpr (!ErrTraits::is_never_err) {
            if constexpr (ErrTraits::is_void_err) {
                storage_.construct_err();
            } else {
                storage_.construct_err(other.storage_.err_ref());
            }
            storage_.set_has_val(false);
        }
    }

    Expected(const Expected &)
        requires(!kCanCopyCtor)
    = delete;

    constexpr Expected(Expected &&)
        requires(kTrivialMoveCtor)
    = default;

    constexpr Expected(Expected &&other) noexcept
        requires(kCanMoveCtor && !kTrivialMoveCtor)
        : storage_(detail::ExpectedUninitTag{}) {
        if (other.storage_.has_val()) {
            storage_.construct_val(loia::move(other.storage_.val_ref()));
            storage_.set_has_val(true);
        } else if constexpr (!ErrTraits::is_never_err) {
            if constexpr (ErrTraits::is_void_err) {
                storage_.construct_err();
            } else {
                storage_.construct_err(loia::move(other.storage_.err_ref()));
            }
            storage_.set_has_val(false);
        }
    }

    Expected(Expected &&)
        requires(!kCanMoveCtor)
    = delete;

    // Converting constructors (enables Expected<T, Never> -> Expected<T, E>, ErrorSet widening, etc.).
    template <class U, class G>
        requires((!SameAs<U, T> || !SameAs<G, E>) && !is_void_v<U> && !is_reference_v<U> &&
                 (!SameAs<remove_cv_t<T>, bool> || SameAs<remove_cv_t<U>, bool>) && is_constructible_v<T, const U &> &&
                 detail::expected_err_constructible<G, E, false>() &&
                 (SameAs<remove_cv_t<T>, bool> || detail::expected_value_not_constructible_from_v<T, Expected<U, G>>) )
    constexpr explicit(!is_convertible_v<const U &, T> || !detail::expected_err_convertible<G, E, false>())
        Expected(const Expected<U, G> &other) noexcept(is_nothrow_constructible_v<T, const U &> &&
                                                       detail::expected_err_nothrow<G, E, false>())
        : storage_(detail::ExpectedUninitTag{}) {
        if (other.has_value()) {
            storage_.construct_val(other.storage_.val_ref());
            storage_.set_has_val(true);
        } else if constexpr (!is_never_v<G> && !ErrTraits::is_never_err) {
            if constexpr (ErrTraits::is_void_err) {
                storage_.construct_err();
            } else {
                storage_.construct_err(other.storage_.err_ref());
            }
            storage_.set_has_val(false);
        }
    }

    template <class U, class G>
        requires((!SameAs<U, T> || !SameAs<G, E>) && !is_void_v<U> && !is_reference_v<U> &&
                 (!SameAs<remove_cv_t<T>, bool> || SameAs<remove_cv_t<U>, bool>) && is_constructible_v<T, U> &&
                 detail::expected_err_constructible<G, E, true>() &&
                 (SameAs<remove_cv_t<T>, bool> || detail::expected_value_not_constructible_from_v<T, Expected<U, G>>) )
    constexpr explicit(!is_convertible_v<U, T> || !detail::expected_err_convertible<G, E, true>())
        Expected(Expected<U, G> &&other) noexcept(is_nothrow_constructible_v<T, U> && detail::expected_err_nothrow<G, E, true>())
        : storage_(detail::ExpectedUninitTag{}) {
        if (other.has_value()) {
            storage_.construct_val(loia::move(other.storage_.val_ref()));
            storage_.set_has_val(true);
        } else if constexpr (!is_never_v<G> && !ErrTraits::is_never_err) {
            if constexpr (ErrTraits::is_void_err) {
                storage_.construct_err();
            } else {
                storage_.construct_err(loia::move(other.storage_.err_ref()));
            }
            storage_.set_has_val(false);
        }
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr explicit Expected(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : storage_(in_place, loia::forward<Args>(args)...) {}

    template <class... Args>
        requires(ErrTraits::template constructible_from<Args...>)
    constexpr explicit Expected(UnexpectT, Args &&...args) noexcept(ErrTraits::template nothrow_constructible_from<Args...>)
        : storage_(unexpect, loia::forward<Args>(args)...) {}

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, const G &>)
    constexpr explicit(!is_convertible_v<const G &, E>) Expected(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &>)
        : storage_(unexpect, u.error()) {}

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, G>)
    constexpr explicit(!is_convertible_v<G, E>) Expected(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G>)
        : storage_(unexpect, loia::move(u.error())) {}

    constexpr Expected(Unexpected<void>) noexcept
        requires(ErrTraits::is_void_err)
        : storage_(unexpect) {}

    template <ObjectType U>
        requires(is_constructible_v<T, const U &>)
    constexpr explicit(!is_convertible_v<const U &, T>) Expected(const Ok<U> &o) noexcept(is_nothrow_constructible_v<T, const U &>)
        : storage_(in_place, o.value()) {}

    template <ObjectType U>
        requires(is_constructible_v<T, U>)
    constexpr explicit(!is_convertible_v<U, T>) Expected(Ok<U> &&o) noexcept(is_nothrow_constructible_v<T, U>)
        : storage_(in_place, loia::move(o.value())) {}

    template <class U = remove_cv_t<T>>
        requires(!SameAs<remove_cvref_t<U>, Expected> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, UnexpectT> &&
                 !SameAs<remove_cvref_t<U>, OkTag> && !detail::is_ok_v<remove_cvref_t<U>> && !detail::is_unexpected_v<remove_cvref_t<U>> &&
                 !(SameAs<remove_cv_t<T>, bool> && detail::is_expected_v<remove_cvref_t<U>>) && is_constructible_v<T, U>)
    constexpr explicit(!is_convertible_v<U, T>) Expected(U &&val) noexcept(is_nothrow_constructible_v<T, U>)
        : storage_(in_place, loia::forward<U>(val)) {}

    constexpr ~Expected()
        requires(kTrivialDtor)
    = default;

    constexpr ~Expected() { storage_.destroy_active(); }

    constexpr Expected &operator=(const Expected &)
        requires(kTrivialCopyAssign)
    = default;

    constexpr Expected &operator=(const Expected &other) noexcept(is_nothrow_copy_constructible_v<T> && is_nothrow_copy_assignable_v<T> &&
                                                                  ErrTraits::nothrow_copy_constructible &&
                                                                  ErrTraits::nothrow_copy_assignable)
        requires(kCanCopyAssign && !kTrivialCopyAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if constexpr (ErrTraits::is_never_err) {
            storage_.val_ref() = other.storage_.val_ref();
        } else if (storage_.has_val() && other.storage_.has_val()) {
            storage_.val_ref() = other.storage_.val_ref();
        } else if (storage_.has_val()) {
            if constexpr (ErrTraits::is_void_err) {
                storage_.destroy_val();
                storage_.set_has_val(false);
            } else {
                reinit_err(other.storage_.err_ref());
            }
        } else if (other.storage_.has_val()) {
            reinit_val(other.storage_.val_ref());
        } else if constexpr (!ErrTraits::is_void_err) {
            storage_.err_ref() = other.storage_.err_ref();
        }
        return *this;
    }

    Expected &operator=(const Expected &)
        requires(!kCanCopyAssign)
    = delete;

    constexpr Expected &operator=(Expected &&)
        requires(kTrivialMoveAssign)
    = default;

    constexpr Expected &operator=(Expected &&other) noexcept
        requires(kCanMoveAssign && !kTrivialMoveAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if constexpr (ErrTraits::is_never_err) {
            storage_.val_ref() = loia::move(other.storage_.val_ref());
        } else if (storage_.has_val() && other.storage_.has_val()) {
            storage_.val_ref() = loia::move(other.storage_.val_ref());
        } else if (storage_.has_val()) {
            if constexpr (ErrTraits::is_void_err) {
                storage_.destroy_val();
                storage_.set_has_val(false);
            } else {
                reinit_err(loia::move(other.storage_.err_ref()));
            }
        } else if (other.storage_.has_val()) {
            reinit_val(loia::move(other.storage_.val_ref()));
        } else if constexpr (!ErrTraits::is_void_err) {
            storage_.err_ref() = loia::move(other.storage_.err_ref());
        }
        return *this;
    }

    Expected &operator=(Expected &&)
        requires(!kCanMoveAssign)
    = delete;

    template <class U = remove_cv_t<T>>
        requires(!SameAs<remove_cvref_t<U>, Expected> && !SameAs<remove_cvref_t<U>, OkTag> && !detail::is_ok_v<remove_cvref_t<U>> &&
                 !detail::is_unexpected_v<remove_cvref_t<U>> && is_constructible_v<T, U> && is_assignable_v<T &, U> &&
                 is_move_constructible_v<T>)
    constexpr Expected &operator=(U &&val) noexcept(is_nothrow_constructible_v<T, U> && is_nothrow_assignable_v<T &, U>) {
        if (storage_.has_val()) {
            storage_.val_ref() = loia::forward<U>(val);
        } else if constexpr (!ErrTraits::is_never_err) {
            // Stage tmp before destroying error so aliased arguments like `x = x.error()` remain alive.
            T tmp(loia::forward<U>(val));
            storage_.destroy_err();
            storage_.construct_val(loia::move(tmp));
            storage_.set_has_val(true);
        }
        return *this;
    }

    template <ObjectType U>
        requires(is_constructible_v<T, const U &> && is_assignable_v<T &, const U &> &&
                 (is_nothrow_constructible_v<T, const U &> || is_move_constructible_v<T> || ErrTraits::move_constructible))
    constexpr Expected &operator=(const Ok<U> &o) noexcept(is_nothrow_constructible_v<T, const U &> &&
                                                           is_nothrow_assignable_v<T &, const U &>) {
        if (storage_.has_val()) {
            storage_.val_ref() = o.value();
        } else if constexpr (!ErrTraits::is_never_err) {
            reinit_val(o.value());
        }
        return *this;
    }

    template <ObjectType U>
        requires(is_constructible_v<T, U> && is_assignable_v<T &, U> &&
                 (is_nothrow_constructible_v<T, U> || is_move_constructible_v<T> || ErrTraits::move_constructible))
    constexpr Expected &operator=(Ok<U> &&o) noexcept(is_nothrow_constructible_v<T, U> && is_nothrow_assignable_v<T &, U>) {
        if (storage_.has_val()) {
            storage_.val_ref() = loia::move(o.value());
        } else if constexpr (!ErrTraits::is_never_err) {
            reinit_val(loia::move(o.value()));
        }
        return *this;
    }

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, const G &> &&
                 is_assignable_v<E &, const G &> &&
                 (is_nothrow_constructible_v<E, const G &> || is_move_constructible_v<E> || is_move_constructible_v<T>) )
    constexpr Expected &operator=(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &> &&
                                                                   is_nothrow_assignable_v<E &, const G &>) {
        if (storage_.has_val()) {
            reinit_err(u.error());
        } else {
            storage_.err_ref() = u.error();
        }
        return *this;
    }

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, G> &&
                 is_assignable_v<E &, G> && (is_nothrow_constructible_v<E, G> || is_move_constructible_v<E> || is_move_constructible_v<T>) )
    constexpr Expected &operator=(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G> && is_nothrow_assignable_v<E &, G>) {
        if (storage_.has_val()) {
            reinit_err(loia::move(u.error()));
        } else {
            storage_.err_ref() = loia::move(u.error());
        }
        return *this;
    }

    constexpr Expected &operator=(Unexpected<void>) noexcept
        requires(ErrTraits::is_void_err)
    {
        if (storage_.has_val()) {
            storage_.destroy_val();
            storage_.set_has_val(false);
        }
        return *this;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...> && (is_nothrow_constructible_v<T, Args...> || is_move_constructible_v<T>) )
    constexpr T &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if constexpr (is_nothrow_constructible_v<T, Args...>) {
            storage_.destroy_active();
            storage_.construct_val(loia::forward<Args>(args)...);
            storage_.set_has_val(true);
        } else {
            T tmp(loia::forward<Args>(args)...);
            storage_.destroy_active();
            storage_.construct_val(loia::move(tmp));
            storage_.set_has_val(true);
        }
        return storage_.val_ref();
    }

    constexpr void swap(Expected &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(loia::declval<T &>(), loia::declval<T &>())) &&
                                                  ErrTraits::nothrow_swappable)
        requires(is_move_constructible_v<T> && ErrTraits::move_constructible &&
                 requires(T &a, T &b) { detail::adl_swap_impl::adl_swap(a, b); } && ErrTraits::swappable)
    {
        if (this == loia::addressof(other)) return;
        if constexpr (ErrTraits::is_never_err) {
            detail::adl_swap_impl::adl_swap(storage_.val_ref(), other.storage_.val_ref());
        } else if constexpr (ErrTraits::is_void_err) {
            if (storage_.has_val() && other.storage_.has_val()) {
                detail::adl_swap_impl::adl_swap(storage_.val_ref(), other.storage_.val_ref());
            } else if (storage_.has_val()) {
                other.storage_.construct_val(loia::move(storage_.val_ref()));
                other.storage_.set_has_val(true);
                storage_.destroy_val();
                storage_.set_has_val(false);
            } else if (other.storage_.has_val()) {
                other.swap(*this);
            }
        } else if constexpr (detail::select_expected_val_mode<T, E>() == detail::ExpectedValMode::BothEmpty) {
            if (storage_.has_val() && other.storage_.has_val()) {
                detail::adl_swap_impl::adl_swap(storage_.val_ref(), other.storage_.val_ref());
            } else if (!storage_.has_val() && !other.storage_.has_val()) {
                detail::adl_swap_impl::adl_swap(storage_.err_ref(), other.storage_.err_ref());
            } else {
                loia::swap(storage_.has_val_, other.storage_.has_val_);
            }
        } else if (storage_.has_val() && other.storage_.has_val()) {
            detail::adl_swap_impl::adl_swap(storage_.val_ref(), other.storage_.val_ref());
        } else if (!storage_.has_val() && !other.storage_.has_val()) {
            detail::adl_swap_impl::adl_swap(storage_.err_ref(), other.storage_.err_ref());
        } else if (storage_.has_val()) {
            E tmp(loia::move(other.storage_.err_ref()));
            other.storage_.destroy_err();
            other.storage_.construct_val(loia::move(storage_.val_ref()));
            storage_.destroy_val();
            storage_.construct_err(loia::move(tmp));
            storage_.set_has_val(false);
            other.storage_.set_has_val(true);
        } else {
            other.swap(*this);
        }
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return storage_.has_val(); }

    [[nodiscard]] constexpr bool is_ok() const noexcept { return storage_.has_val(); }

    [[nodiscard]] constexpr bool is_err() const noexcept { return !storage_.has_val(); }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return storage_.has_val();
    }

    [[nodiscard]] constexpr T *operator->() noexcept {
        detail::debug_assert(storage_.has_val());
        return loia::addressof(storage_.val_ref());
    }

    [[nodiscard]] constexpr const T *operator->() const noexcept {
        detail::debug_assert(storage_.has_val());
        return loia::addressof(storage_.val_ref());
    }

    template <class Self>
    [[nodiscard]] constexpr detail::like_t<Self, T> operator*(this Self &&self) noexcept {
        detail::debug_assert(detail::as_base<Expected>(self).storage_.has_val());
        return detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref());
    }

    template <class Self>
    [[nodiscard]] constexpr detail::like_t<Self, T> value(this Self &&self) noexcept {
        if constexpr (!ErrTraits::is_never_err) {
            if (!detail::as_base<Expected>(self).storage_.has_val()) __builtin_trap();
        }
        return detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref());
    }

    constexpr void error() const noexcept
        requires(ErrTraits::is_void_err)
    {
        if (storage_.has_val()) __builtin_trap();
    }

    template <class Self>
    [[nodiscard]] constexpr detail::err_like_t<Self, E> error(this Self &&self) noexcept
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err)
    {
        if (detail::as_base<Expected>(self).storage_.has_val()) __builtin_trap();
        return detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref());
    }

    template <class U, class Self>
        requires((detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>) && is_convertible_v<U &&, T>)
    [[nodiscard]] constexpr T value_or(this Self &&self, U &&default_val) {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.val_ref()) :
                   static_cast<T>(loia::forward<U>(default_val));
    }

    template <class F, class Self>
        requires((detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>) &&
                 ((!ErrTraits::is_void_err && !ErrTraits::is_never_err && Invocable<F, detail::err_move_or_cref_t<Self, E>> &&
                   is_convertible_v<invoke_result_t<F, detail::err_move_or_cref_t<Self, E>>, T>) ||
                  ((ErrTraits::is_void_err || ErrTraits::is_never_err || !Invocable<F, detail::err_move_or_cref_t<Self, E>>) &&
                   Invocable<F> && is_convertible_v<invoke_result_t<F>, T>) ))
    [[nodiscard]] constexpr T value_or_else(this Self &&self, F &&f) {
        if (detail::as_base<Expected>(self).storage_.has_val()) {
            return detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.val_ref());
        }
        if constexpr (!ErrTraits::is_void_err && !ErrTraits::is_never_err && Invocable<F, detail::err_move_or_cref_t<Self, E>>) {
            return static_cast<T>(
                loia::invoke(loia::forward<F>(f), detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref())));
        } else {
            return static_cast<T>(loia::invoke(loia::forward<F>(f)));
        }
    }

    template <class Self>
    [[nodiscard]] constexpr Optional<T> ok(this Self &&self) noexcept(detail::is_rvalue_self_v<Self> || is_nothrow_copy_constructible_v<T>)
        requires(detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>)
    {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   Optional<T>(in_place, detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.val_ref())) :
                   nullopt;
    }

    [[nodiscard]] constexpr Optional<T &> ok_ref() & noexcept [[clang::lifetimebound]] {
        return storage_.has_val() ? Optional<T &>(storage_.val_ref()) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const T &> ok_ref() const & noexcept [[clang::lifetimebound]] {
        return storage_.has_val() ? Optional<const T &>(storage_.val_ref()) : nullopt;
    }

    Optional<T &> ok_ref() && = delete;
    Optional<const T &> ok_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const T &> ok_cref() const & noexcept [[clang::lifetimebound]] {
        return storage_.has_val() ? Optional<const T &>(storage_.val_ref()) : nullopt;
    }

    Optional<const T &> ok_cref() const && = delete;

    template <class G = E, class Self>
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? is_move_constructible_v<E> : is_copy_constructible_v<E>) && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(this Self &&self, G &&default_err) {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   static_cast<E>(loia::forward<G>(default_err)) :
                   detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref());
    }

    template <class F, class Self>
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? is_move_constructible_v<E> : is_copy_constructible_v<E>) &&
                 ((Invocable<F, detail::move_or_cref_t<Self, T>> &&
                   is_convertible_v<invoke_result_t<F, detail::move_or_cref_t<Self, T>>, E>) ||
                  (!Invocable<F, detail::move_or_cref_t<Self, T>> && Invocable<F> && is_convertible_v<invoke_result_t<F>, E>) ))
    [[nodiscard]] constexpr E error_or_else(this Self &&self, F &&f) {
        if (!detail::as_base<Expected>(self).storage_.has_val()) {
            return detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref());
        }
        if constexpr (Invocable<F, detail::move_or_cref_t<Self, T>>) {
            return static_cast<E>(
                loia::invoke(loia::forward<F>(f), detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.val_ref())));
        } else {
            return static_cast<E>(loia::invoke(loia::forward<F>(f)));
        }
    }

    [[nodiscard]] constexpr Optional<void> err() const noexcept
        requires(ErrTraits::is_void_err)
    {
        return storage_.has_val() ? nullopt : Optional<void>(in_place);
    }

    template <class Self>
    [[nodiscard]] constexpr typename ErrTraits::err_opt_t err(this Self &&self) noexcept(detail::is_rvalue_self_v<Self> ?
                                                                                             ErrTraits::nothrow_move_constructible :
                                                                                             ErrTraits::nothrow_copy_constructible)
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? ErrTraits::move_constructible : ErrTraits::copy_constructible))
    {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   nullopt :
                   Optional<E>(in_place, detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
    }

    [[nodiscard]] constexpr typename ErrTraits::err_opt_ref_t err_ref() & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<E &>(storage_.err_ref());
        }

    [[nodiscard]] constexpr typename ErrTraits::err_opt_cref_t err_ref() const & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<const E &>(storage_.err_ref());
        }

    typename ErrTraits::err_opt_ref_t err_ref() && = delete;
    typename ErrTraits::err_opt_cref_t err_ref() const && = delete;

    [[nodiscard]] constexpr typename ErrTraits::err_opt_cref_t err_cref() const & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<const E &>(storage_.err_ref());
        }

    typename ErrTraits::err_opt_cref_t err_cref() const && = delete;

    // Monadic operations.

    template <class F, class Self>
        requires detail::ExpectedAndThenFn<F, E, detail::like_t<Self, T>>
    [[nodiscard]] constexpr auto and_then(this Self &&self, F &&f) {
        using Result = remove_cvref_t<invoke_result_t<F, detail::like_t<Self, T>>>;
        if constexpr (ErrTraits::is_never_err) {
            return loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref()));
        } else if constexpr (ErrTraits::is_void_err) {
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref())) :
                       Result(unexpect);
        } else {
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref())) :
                       Result(unexpect, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
        }
    }

    template <class F, class Self>
        requires detail::ExpectedTransformFn<F, detail::like_t<Self, T>>
    [[nodiscard]] constexpr auto transform(this Self &&self, F &&f) {
        using U = remove_cv_t<invoke_result_t<F, detail::like_t<Self, T>>>;
        if constexpr (!ErrTraits::is_never_err) {
            if (!detail::as_base<Expected>(self).storage_.has_val()) {
                if constexpr (ErrTraits::is_void_err) {
                    return Expected<U, E>(unexpect);
                } else {
                    return Expected<U, E>(unexpect, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
                }
            }
        }
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref()));
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, loia::forward<F>(f),
                                  detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref()));
        }
    }

    template <class F, class Self>
        requires detail::ExpectedOrElseFn<F, T, E, detail::err_like_t<Self, E>>
    [[nodiscard]] constexpr auto or_else(this Self &&self, F &&f) {
        if constexpr (ErrTraits::is_void_err) {
            using Result = remove_cvref_t<invoke_result_t<F>>;
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       Result(in_place, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref())) :
                       loia::invoke(loia::forward<F>(f));
        } else {
            using Result = remove_cvref_t<invoke_result_t<F, detail::err_like_t<Self, E>>>;
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       Result(in_place, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref())) :
                       loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
        }
    }

    template <class F, class Self>
        requires detail::ExpectedTransformErrorFn<F, E, detail::err_like_t<Self, E>>
    [[nodiscard]] constexpr auto transform_error(this Self &&self, F &&f) {
        if constexpr (ErrTraits::is_void_err) {
            using G = remove_cv_t<invoke_result_t<F>>;
            if (detail::as_base<Expected>(self).storage_.has_val())
                return Expected<T, G>(in_place, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref()));
            if constexpr (is_void_v<G>) {
                loia::invoke(loia::forward<F>(f));
                return Expected<T, void>(unexpect);
            } else {
                return Expected<T, G>(detail::ExpectedTransformErrTag{}, loia::forward<F>(f));
            }
        } else {
            using G = remove_cv_t<invoke_result_t<F, detail::err_like_t<Self, E>>>;
            if (detail::as_base<Expected>(self).storage_.has_val())
                return Expected<T, G>(in_place, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.val_ref()));
            if constexpr (is_void_v<G>) {
                loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
                return Expected<T, void>(unexpect);
            } else {
                return Expected<T, G>(detail::ExpectedTransformErrTag{}, loia::forward<F>(f),
                                      detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
            }
        }
    }

    template <class F, class Self>
        requires(Invocable<F, detail::inspect_ref_t<Self, T>>)
    constexpr Self &&inspect(this Self &&self, F &&f) {
        if (detail::as_base<Expected>(self).storage_.has_val()) {
            loia::invoke(loia::forward<F>(f),
                         static_cast<detail::inspect_ref_t<Self, T>>(detail::as_base<Expected>(self).storage_.val_ref()));
        }
        return loia::forward<Self>(self);
    }

    template <class F, class Self>
        requires(detail::expected_inspect_err_invocable<F, E, !(is_lvalue_reference_v<Self> && !is_const_v<remove_reference_t<Self>>)>())
    constexpr Self &&inspect_error(this Self &&self, F &&f) {
        if constexpr (!ErrTraits::is_never_err) {
            if (!detail::as_base<Expected>(self).storage_.has_val()) {
                if constexpr (ErrTraits::is_void_err) {
                    loia::invoke(loia::forward<F>(f));
                } else {
                    loia::invoke(loia::forward<F>(f),
                                 static_cast<detail::inspect_ref_t<Self, E>>(detail::as_base<Expected>(self).storage_.err_ref()));
                }
            }
        }
        return loia::forward<Self>(self);
    }

    template <class Self>
    [[nodiscard]] constexpr auto flatten(this Self &&self)
        requires(
            detail::OptionalExpectedParts<T>::is_expected &&
            (ErrTraits::is_never_err ||
             detail::expected_err_constructible<typename detail::OptionalExpectedParts<T>::err_t, E, detail::is_rvalue_self_v<Self>>()))
    {
        using InnerVal = typename detail::OptionalExpectedParts<T>::val_t;
        using InnerErr = typename detail::OptionalExpectedParts<T>::err_t;
        using OutErr = conditional_t<ErrTraits::is_never_err, InnerErr, E>;
        using Out = Expected<InnerVal, OutErr>;
        if (detail::as_base<Expected>(self).storage_.has_val()) {
            return Out(detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.val_ref()));
        }
        if constexpr (ErrTraits::is_never_err) {
            loia::unreachable();
        } else if constexpr (ErrTraits::is_void_err) {
            return Out(unexpect);
        } else {
            return Out(unexpect, detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
        }
    }

    template <class Self>
    [[nodiscard]] constexpr auto transpose(this Self &&self)
        requires(detail::ExpectedOptionalParts<T>::is_optional)
    {
        using Inner = typename detail::ExpectedOptionalParts<T>::inner_t;
        using OutExp = Expected<Inner, E>;
        using OutOpt = Optional<OutExp>;
        if (!detail::as_base<Expected>(self).storage_.has_val()) {
            if constexpr (ErrTraits::is_never_err) {
                loia::unreachable();
            } else if constexpr (ErrTraits::is_void_err) {
                return OutOpt(in_place, unexpect);
            } else {
                return OutOpt(in_place, unexpect, detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
            }
        }
        if (!detail::as_base<Expected>(self).storage_.val_ref().has_value()) {
            return OutOpt(nullopt);
        }
        if constexpr (is_void_v<Inner>) {
            return OutOpt(in_place);
        } else if constexpr (is_lvalue_reference_v<Inner> || !detail::is_rvalue_self_v<Self>) {
            return OutOpt(in_place, in_place, *detail::as_base<Expected>(self).storage_.val_ref());
        } else {
            return OutOpt(in_place, in_place, loia::move(*detail::as_base<Expected>(self).storage_.val_ref()));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Expected(detail::ExpectedTransformValTag tag, F &&f, Args &&...args)
        : storage_(tag, loia::forward<F>(f), loia::forward<Args>(args)...) {}

    template <class F, class... Args>
    constexpr explicit Expected(detail::ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : storage_(tag, loia::forward<F>(f), loia::forward<Args>(args)...) {}

    template <class... Args>
    constexpr void reinit_val(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if constexpr (ErrTraits::is_void_err || is_nothrow_constructible_v<T, Args...>) {
            storage_.destroy_err();
            storage_.construct_val(loia::forward<Args>(args)...);
            storage_.set_has_val(true);
        } else if constexpr (is_nothrow_move_constructible_v<T>) {
            T tmp(loia::forward<Args>(args)...);
            storage_.destroy_err();
            storage_.construct_val(loia::move(tmp));
            storage_.set_has_val(true);
        } else {
            E old_err(loia::move(storage_.err_ref()));
            storage_.destroy_err();
            auto restore = loia::make_defer([&]() noexcept { storage_.construct_err(loia::move(old_err)); });
            storage_.construct_val(loia::forward<Args>(args)...);
            restore.dismiss();
            storage_.set_has_val(true);
        }
    }

    template <class... Args>
    constexpr void reinit_err(Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>) {
        if constexpr (is_nothrow_constructible_v<E, Args...>) {
            storage_.destroy_val();
            storage_.construct_err(loia::forward<Args>(args)...);
            storage_.set_has_val(false);
        } else if constexpr (is_nothrow_move_constructible_v<E>) {
            E tmp(loia::forward<Args>(args)...);
            storage_.destroy_val();
            storage_.construct_err(loia::move(tmp));
            storage_.set_has_val(false);
        } else {
            T old_val(loia::move(storage_.val_ref()));
            storage_.destroy_val();
            auto restore = loia::make_defer([&]() noexcept { storage_.construct_val(loia::move(old_val)); });
            storage_.construct_err(loia::forward<Args>(args)...);
            restore.dismiss();
            storage_.set_has_val(false);
        }
    }

    Storage storage_;
};

template <class E>
class [[nodiscard]] Expected<void, E> {
    static_assert(!is_reference_v<E>, "loia::Expected error type cannot be a reference");
    static_assert(!is_void_v<E> || SameAs<E, void>, "loia::Expected void error must be unqualified void");
    static_assert(is_void_v<E> || is_never_v<E> || NothrowMoveOrImmovable<E>,
                  "loia::Expected forbids throwing destructors and throwing move operations for error type");

    template <class T2, class E2>
    friend class Expected;

    using ErrTraits = detail::ExpectedErrTraits<E>;
    using Storage = detail::ExpectedVoidStorage<E>;

    static constexpr bool kCanCopyCtor = ErrTraits::copy_constructible;
    static constexpr bool kTrivialCopyCtor = kCanCopyCtor && ErrTraits::trivial_copy_constructible;
    static constexpr bool kCanMoveCtor = ErrTraits::move_constructible;
    static constexpr bool kTrivialMoveCtor = kCanMoveCtor && ErrTraits::trivial_move_constructible;
    static constexpr bool kTrivialDtor = ErrTraits::trivial_destructible;
    static constexpr bool kCanCopyAssign = ErrTraits::copy_constructible && ErrTraits::copy_assignable;
    static constexpr bool kTrivialCopyAssign =
        kCanCopyAssign && kTrivialDtor && ErrTraits::trivial_copy_constructible && ErrTraits::trivial_copy_assignable;
    static constexpr bool kCanMoveAssign = ErrTraits::move_constructible && ErrTraits::move_assignable;
    static constexpr bool kTrivialMoveAssign =
        kCanMoveAssign && kTrivialDtor && ErrTraits::trivial_move_constructible && ErrTraits::trivial_move_assignable;

public:
    using value_type = void;
    using error_type = E;
    using unexpected_type = Unexpected<E>;

    constexpr Expected() noexcept : storage_() {}

    constexpr Expected(OkTag) noexcept : storage_() {}

    constexpr explicit Expected(InPlaceT) noexcept : storage_() {}

    constexpr Expected(const Expected &)
        requires(kTrivialCopyCtor)
    = default;

    constexpr Expected(const Expected &other) noexcept(ErrTraits::nothrow_copy_constructible)
        requires(kCanCopyCtor && !kTrivialCopyCtor)
        : storage_(detail::ExpectedUninitTag{}, other.storage_.has_val()) {
        if (!other.storage_.has_val()) {
            storage_.construct_err(other.storage_.err_ref());
        }
    }

    Expected(const Expected &)
        requires(!kCanCopyCtor)
    = delete;

    constexpr Expected(Expected &&)
        requires(kTrivialMoveCtor)
    = default;

    constexpr Expected(Expected &&other) noexcept
        requires(kCanMoveCtor && !kTrivialMoveCtor)
        : storage_(detail::ExpectedUninitTag{}, other.storage_.has_val()) {
        if (!other.storage_.has_val()) {
            storage_.construct_err(loia::move(other.storage_.err_ref()));
        }
    }

    Expected(Expected &&)
        requires(!kCanMoveCtor)
    = delete;

    template <class G>
        requires(!SameAs<G, E> && detail::expected_err_constructible<G, E, false>())
    constexpr explicit(!detail::expected_err_convertible<G, E, false>())
        Expected(const Expected<void, G> &other) noexcept(detail::expected_err_nothrow<G, E, false>())
        : storage_(detail::ExpectedUninitTag{}, other.has_value()) {
        if (!other.has_value()) {
            if constexpr (!is_never_v<G> && !ErrTraits::is_never_err) {
                if constexpr (ErrTraits::is_void_err) {
                    storage_.construct_err();
                } else {
                    storage_.construct_err(other.storage_.err_ref());
                }
            }
        }
    }

    template <class G>
        requires(!SameAs<G, E> && detail::expected_err_constructible<G, E, true>())
    constexpr explicit(!detail::expected_err_convertible<G, E, true>())
        Expected(Expected<void, G> &&other) noexcept(detail::expected_err_nothrow<G, E, true>())
        : storage_(detail::ExpectedUninitTag{}, other.has_value()) {
        if (!other.has_value()) {
            if constexpr (!is_never_v<G> && !ErrTraits::is_never_err) {
                if constexpr (ErrTraits::is_void_err) {
                    storage_.construct_err();
                } else {
                    storage_.construct_err(loia::move(other.storage_.err_ref()));
                }
            }
        }
    }

    template <class... Args>
        requires(ErrTraits::template constructible_from<Args...>)
    constexpr explicit Expected(UnexpectT, Args &&...args) noexcept(ErrTraits::template nothrow_constructible_from<Args...>)
        : storage_(unexpect, loia::forward<Args>(args)...) {}

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, const G &>)
    constexpr explicit(!is_convertible_v<const G &, E>) Expected(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &>)
        : storage_(unexpect, u.error()) {}

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, G>)
    constexpr explicit(!is_convertible_v<G, E>) Expected(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G>)
        : storage_(unexpect, loia::move(u.error())) {}

    constexpr Expected(Unexpected<void>) noexcept
        requires(ErrTraits::is_void_err)
        : storage_(unexpect) {}

    constexpr ~Expected()
        requires(kTrivialDtor)
    = default;

    constexpr ~Expected() { storage_.destroy_err(); }

    constexpr Expected &operator=(const Expected &)
        requires(kTrivialCopyAssign)
    = default;

    constexpr Expected &operator=(const Expected &other) noexcept(ErrTraits::nothrow_copy_constructible &&
                                                                  ErrTraits::nothrow_copy_assignable)
        requires(kCanCopyAssign && !kTrivialCopyAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if (storage_.has_val() && other.storage_.has_val()) return *this;
        if (storage_.has_val()) {
            storage_.construct_err(other.storage_.err_ref());
            storage_.set_has_val(false);
        } else if (other.storage_.has_val()) {
            storage_.destroy_err();
            storage_.set_has_val(true);
        } else {
            storage_.err_ref() = other.storage_.err_ref();
        }
        return *this;
    }

    Expected &operator=(const Expected &)
        requires(!kCanCopyAssign)
    = delete;

    constexpr Expected &operator=(Expected &&)
        requires(kTrivialMoveAssign)
    = default;

    constexpr Expected &operator=(Expected &&other) noexcept
        requires(kCanMoveAssign && !kTrivialMoveAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if (storage_.has_val() && other.storage_.has_val()) return *this;
        if (storage_.has_val()) {
            storage_.construct_err(loia::move(other.storage_.err_ref()));
            storage_.set_has_val(false);
        } else if (other.storage_.has_val()) {
            storage_.destroy_err();
            storage_.set_has_val(true);
        } else {
            storage_.err_ref() = loia::move(other.storage_.err_ref());
        }
        return *this;
    }

    Expected &operator=(Expected &&)
        requires(!kCanMoveAssign)
    = delete;

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, const G &> &&
                 is_assignable_v<E &, const G &>)
    constexpr Expected &operator=(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &> &&
                                                                   is_nothrow_assignable_v<E &, const G &>) {
        if (storage_.has_val()) {
            storage_.construct_err(u.error());
            storage_.set_has_val(false);
        } else {
            storage_.err_ref() = u.error();
        }
        return *this;
    }

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, G> &&
                 is_assignable_v<E &, G>)
    constexpr Expected &operator=(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G> && is_nothrow_assignable_v<E &, G>) {
        if (storage_.has_val()) {
            storage_.construct_err(loia::move(u.error()));
            storage_.set_has_val(false);
        } else {
            storage_.err_ref() = loia::move(u.error());
        }
        return *this;
    }

    constexpr Expected &operator=(Unexpected<void>) noexcept
        requires(ErrTraits::is_void_err)
    {
        storage_.set_has_val(false);
        return *this;
    }

    constexpr Expected &operator=(OkTag) noexcept {
        emplace();
        return *this;
    }

    constexpr void emplace() noexcept {
        storage_.destroy_err();
        storage_.set_has_val(true);
    }

    constexpr void swap(Expected &other) noexcept(ErrTraits::nothrow_swappable)
        requires(ErrTraits::move_constructible && ErrTraits::swappable)
    {
        if (this == loia::addressof(other)) return;
        if constexpr (ErrTraits::is_never_err) {
            return;
        } else if constexpr (ErrTraits::is_void_err) {
            loia::swap(storage_.has_val_, other.storage_.has_val_);
        } else if constexpr (ErrTraits::is_empty_err) {
            if (!storage_.has_val() && !other.storage_.has_val()) {
                detail::adl_swap_impl::adl_swap(storage_.err_ref(), other.storage_.err_ref());
            } else {
                loia::swap(storage_.has_val_, other.storage_.has_val_);
            }
        } else if (storage_.has_val() && other.storage_.has_val()) {
            return;
        } else if (!storage_.has_val() && !other.storage_.has_val()) {
            detail::adl_swap_impl::adl_swap(storage_.err_ref(), other.storage_.err_ref());
        } else if (storage_.has_val()) {
            storage_.construct_err(loia::move(other.storage_.err_ref()));
            other.storage_.destroy_err();
            storage_.set_has_val(false);
            other.storage_.set_has_val(true);
        } else {
            other.swap(*this);
        }
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return storage_.has_val(); }

    [[nodiscard]] constexpr bool is_ok() const noexcept { return storage_.has_val(); }

    [[nodiscard]] constexpr bool is_err() const noexcept { return !storage_.has_val(); }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return storage_.has_val(); }

    constexpr void operator*() const noexcept { detail::debug_assert(storage_.has_val()); }

    constexpr void value() const noexcept {
        if constexpr (!ErrTraits::is_never_err) {
            if (!storage_.has_val()) __builtin_trap();
        }
    }

    constexpr void error() const noexcept
        requires(ErrTraits::is_void_err)
    {
        if (storage_.has_val()) __builtin_trap();
    }

    template <class Self>
    [[nodiscard]] constexpr detail::err_like_t<Self, E> error(this Self &&self) noexcept
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err)
    {
        if (detail::as_base<Expected>(self).storage_.has_val()) __builtin_trap();
        return detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref());
    }

    [[nodiscard]] constexpr Optional<void> ok() const noexcept { return storage_.has_val() ? Optional<void>(in_place) : nullopt; }

    template <class G = E, class Self>
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? is_move_constructible_v<E> : is_copy_constructible_v<E>) && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(this Self &&self, G &&default_err) {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   static_cast<E>(loia::forward<G>(default_err)) :
                   detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref());
    }

    template <class F, class Self>
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? is_move_constructible_v<E> : is_copy_constructible_v<E>) && Invocable<F> &&
                 is_convertible_v<invoke_result_t<F>, E>)
    [[nodiscard]] constexpr E error_or_else(this Self &&self, F &&f) {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   static_cast<E>(loia::invoke(loia::forward<F>(f))) :
                   detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref());
    }

    [[nodiscard]] constexpr Optional<void> err() const noexcept
        requires(ErrTraits::is_void_err)
    {
        return storage_.has_val() ? nullopt : Optional<void>(in_place);
    }

    template <class Self>
    [[nodiscard]] constexpr typename ErrTraits::err_opt_t err(this Self &&self) noexcept(detail::is_rvalue_self_v<Self> ?
                                                                                             ErrTraits::nothrow_move_constructible :
                                                                                             ErrTraits::nothrow_copy_constructible)
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? ErrTraits::move_constructible : ErrTraits::copy_constructible))
    {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   nullopt :
                   Optional<E>(in_place, detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
    }

    [[nodiscard]] constexpr typename ErrTraits::err_opt_ref_t err_ref() & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<E &>(storage_.err_ref());
        }

    [[nodiscard]] constexpr typename ErrTraits::err_opt_cref_t err_ref() const & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<const E &>(storage_.err_ref());
        }

    typename ErrTraits::err_opt_ref_t err_ref() && = delete;
    typename ErrTraits::err_opt_cref_t err_ref() const && = delete;

    [[nodiscard]] constexpr typename ErrTraits::err_opt_cref_t err_cref() const & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<const E &>(storage_.err_ref());
        }

    typename ErrTraits::err_opt_cref_t err_cref() const && = delete;

    // Monadic operations.

    template <class F, class Self>
        requires detail::ExpectedAndThenFn<F, E>
    [[nodiscard]] constexpr auto and_then(this Self &&self, F &&f) {
        using Result = remove_cvref_t<invoke_result_t<F>>;
        if constexpr (ErrTraits::is_never_err) {
            return loia::invoke(loia::forward<F>(f));
        } else if constexpr (ErrTraits::is_void_err) {
            return detail::as_base<Expected>(self).storage_.has_val() ? loia::invoke(loia::forward<F>(f)) : Result(unexpect);
        } else {
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       loia::invoke(loia::forward<F>(f)) :
                       Result(unexpect, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
        }
    }

    template <class F, class Self>
        requires detail::ExpectedTransformFn<F>
    [[nodiscard]] constexpr auto transform(this Self &&self, F &&f) {
        using U = remove_cv_t<invoke_result_t<F>>;
        if constexpr (!ErrTraits::is_never_err) {
            if (!detail::as_base<Expected>(self).storage_.has_val()) {
                if constexpr (ErrTraits::is_void_err) {
                    return Expected<U, E>(unexpect);
                } else {
                    return Expected<U, E>(unexpect, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
                }
            }
        }
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, loia::forward<F>(f));
        }
    }

    template <class F, class Self>
        requires detail::ExpectedOrElseFn<F, void, E, detail::err_like_t<Self, E>>
    [[nodiscard]] constexpr auto or_else(this Self &&self, F &&f) {
        if constexpr (ErrTraits::is_void_err) {
            using Result = remove_cvref_t<invoke_result_t<F>>;
            return detail::as_base<Expected>(self).storage_.has_val() ? Result{} : loia::invoke(loia::forward<F>(f));
        } else {
            using Result = remove_cvref_t<invoke_result_t<F, detail::err_like_t<Self, E>>>;
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       Result{} :
                       loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
        }
    }

    template <class F, class Self>
        requires detail::ExpectedTransformErrorFn<F, E, detail::err_like_t<Self, E>>
    [[nodiscard]] constexpr auto transform_error(this Self &&self, F &&f) {
        if constexpr (ErrTraits::is_void_err) {
            using G = remove_cv_t<invoke_result_t<F>>;
            if (detail::as_base<Expected>(self).storage_.has_val()) return Expected<void, G>{};
            if constexpr (is_void_v<G>) {
                loia::invoke(loia::forward<F>(f));
                return Expected<void, void>(unexpect);
            } else {
                return Expected<void, G>(detail::ExpectedTransformErrTag{}, loia::forward<F>(f));
            }
        } else {
            using G = remove_cv_t<invoke_result_t<F, detail::err_like_t<Self, E>>>;
            if (detail::as_base<Expected>(self).storage_.has_val()) return Expected<void, G>{};
            if constexpr (is_void_v<G>) {
                loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
                return Expected<void, void>(unexpect);
            } else {
                return Expected<void, G>(detail::ExpectedTransformErrTag{}, loia::forward<F>(f),
                                         detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
            }
        }
    }

    template <class F, class Self>
        requires(Invocable<F>)
    constexpr Self &&inspect(this Self &&self, F &&f) {
        if (detail::as_base<Expected>(self).storage_.has_val()) {
            loia::invoke(loia::forward<F>(f));
        }
        return loia::forward<Self>(self);
    }

    template <class F, class Self>
        requires(detail::expected_inspect_err_invocable<F, E, !(is_lvalue_reference_v<Self> && !is_const_v<remove_reference_t<Self>>)>())
    constexpr Self &&inspect_error(this Self &&self, F &&f) {
        if constexpr (!ErrTraits::is_never_err) {
            if (!detail::as_base<Expected>(self).storage_.has_val()) {
                if constexpr (ErrTraits::is_void_err) {
                    loia::invoke(loia::forward<F>(f));
                } else {
                    loia::invoke(loia::forward<F>(f),
                                 static_cast<detail::inspect_ref_t<Self, E>>(detail::as_base<Expected>(self).storage_.err_ref()));
                }
            }
        }
        return loia::forward<Self>(self);
    }

private:
    template <class F, class... Args>
    constexpr explicit Expected(detail::ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : storage_(tag, loia::forward<F>(f), loia::forward<Args>(args)...) {}

    Storage storage_;
};

template <class T, class E>
class [[nodiscard]] Expected<T &, E> {
    static_assert(!is_void_v<T>, "loia::Expected reference type cannot be void");
    static_assert(!is_reference_v<E>, "loia::Expected error type cannot be a reference");
    static_assert(!is_void_v<E> || SameAs<E, void>, "loia::Expected void error must be unqualified void");
    static_assert(is_void_v<E> || is_never_v<E> || NothrowMoveOrImmovable<E>,
                  "loia::Expected forbids throwing destructors and throwing move operations for error type");

    template <class T2, class E2>
    friend class Expected;

    using ErrTraits = detail::ExpectedErrTraits<E>;
    using Storage = detail::ExpectedRefStorage<T, E>;

    static constexpr bool kCanCopyCtor = ErrTraits::copy_constructible;
    static constexpr bool kTrivialCopyCtor = kCanCopyCtor && ErrTraits::trivial_copy_constructible;
    static constexpr bool kCanMoveCtor = ErrTraits::move_constructible;
    static constexpr bool kTrivialMoveCtor = kCanMoveCtor && ErrTraits::trivial_move_constructible;
    static constexpr bool kTrivialDtor = ErrTraits::trivial_destructible;
    static constexpr bool kCanCopyAssign = ErrTraits::copy_constructible && ErrTraits::copy_assignable;
    static constexpr bool kTrivialCopyAssign =
        kCanCopyAssign && kTrivialDtor && ErrTraits::trivial_copy_constructible && ErrTraits::trivial_copy_assignable;
    static constexpr bool kCanMoveAssign = ErrTraits::move_constructible && ErrTraits::move_assignable;
    static constexpr bool kTrivialMoveAssign =
        kCanMoveAssign && kTrivialDtor && ErrTraits::trivial_move_constructible && ErrTraits::trivial_move_assignable;

public:
    using value_type = remove_cv_t<T>;
    using error_type = E;
    using unexpected_type = Unexpected<E>;

    Expected() = delete;

    constexpr Expected(const Expected &)
        requires(kTrivialCopyCtor)
    = default;

    constexpr Expected(const Expected &other) noexcept(ErrTraits::nothrow_copy_constructible)
        requires(kCanCopyCtor && !kTrivialCopyCtor)
        : storage_(detail::ExpectedUninitTag{}, other.storage_.has_val()) {
        if (other.storage_.has_val()) {
            storage_.set_ptr(other.storage_.ptr());
        } else {
            storage_.construct_err(other.storage_.err_ref());
        }
    }

    Expected(const Expected &)
        requires(!kCanCopyCtor)
    = delete;

    constexpr Expected(Expected &&)
        requires(kTrivialMoveCtor)
    = default;

    constexpr Expected(Expected &&other) noexcept
        requires(kCanMoveCtor && !kTrivialMoveCtor)
        : storage_(detail::ExpectedUninitTag{}, other.storage_.has_val()) {
        if (other.storage_.has_val()) {
            storage_.set_ptr(other.storage_.ptr());
        } else {
            storage_.construct_err(loia::move(other.storage_.err_ref()));
        }
    }

    Expected(Expected &&)
        requires(!kCanMoveCtor)
    = delete;

    template <class U, class G>
        requires((!SameAs<U, T> || !SameAs<G, E>) && is_convertible_v<U *, T *> && detail::expected_err_constructible<G, E, false>())
    constexpr explicit(!detail::expected_err_convertible<G, E, false>())
        Expected(const Expected<U &, G> &other) noexcept(detail::expected_err_nothrow<G, E, false>())
        : storage_(detail::ExpectedUninitTag{}, other.has_value()) {
        if (other.has_value()) {
            storage_.set_ptr(other.storage_.ptr());
            storage_.set_has_val(true);
        } else if constexpr (!is_never_v<G> && !ErrTraits::is_never_err) {
            if constexpr (ErrTraits::is_void_err) {
                storage_.construct_err();
            } else {
                storage_.construct_err(other.storage_.err_ref());
            }
            storage_.set_has_val(false);
        }
    }

    template <class U, class G>
        requires((!SameAs<U, T> || !SameAs<G, E>) && is_convertible_v<U *, T *> && detail::expected_err_constructible<G, E, true>())
    constexpr explicit(!detail::expected_err_convertible<G, E, true>())
        Expected(Expected<U &, G> &&other) noexcept(detail::expected_err_nothrow<G, E, true>())
        : storage_(detail::ExpectedUninitTag{}, other.has_value()) {
        if (other.has_value()) {
            storage_.set_ptr(other.storage_.ptr());
            storage_.set_has_val(true);
        } else if constexpr (!is_never_v<G> && !ErrTraits::is_never_err) {
            if constexpr (ErrTraits::is_void_err) {
                storage_.construct_err();
            } else {
                storage_.construct_err(loia::move(other.storage_.err_ref()));
            }
            storage_.set_has_val(false);
        }
    }

    template <class U>
        requires(is_lvalue_reference_v<U> && is_convertible_v<U, T &> && !reference_converts_from_temporary_v<T &, U>)
    constexpr explicit Expected(InPlaceT, U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>())))
        : storage_(in_place, loia::addressof(static_cast<T &>(loia::forward<U>(u)))) {}

    template <class U>
        requires(!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>)
    Expected(InPlaceT, U &&) = delete;

    template <class... Args>
        requires(ErrTraits::template constructible_from<Args...>)
    constexpr explicit Expected(UnexpectT, Args &&...args) noexcept(ErrTraits::template nothrow_constructible_from<Args...>)
        : storage_(unexpect, loia::forward<Args>(args)...) {}

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, const G &>)
    constexpr explicit(!is_convertible_v<const G &, E>) Expected(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &>)
        : storage_(unexpect, u.error()) {}

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, G>)
    constexpr explicit(!is_convertible_v<G, E>) Expected(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G>)
        : storage_(unexpect, loia::move(u.error())) {}

    constexpr Expected(Unexpected<void>) noexcept
        requires(ErrTraits::is_void_err)
        : storage_(unexpect) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Expected> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, UnexpectT> &&
                 !SameAs<remove_cvref_t<U>, OkTag> && !detail::is_ok_v<remove_cvref_t<U>> && !detail::is_unexpected_v<remove_cvref_t<U>> &&
                 !detail::is_expected_v<remove_cvref_t<U>> && is_lvalue_reference_v<U> && is_convertible_v<U, T &> &&
                 !reference_converts_from_temporary_v<T &, U>)
    constexpr Expected(U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>())))
        : storage_(in_place, loia::addressof(static_cast<T &>(loia::forward<U>(u)))) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Expected> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, UnexpectT> &&
                 !SameAs<remove_cvref_t<U>, OkTag> && !detail::is_ok_v<remove_cvref_t<U>> && !detail::is_unexpected_v<remove_cvref_t<U>> &&
                 !detail::is_expected_v<remove_cvref_t<U>> && (!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>) )
    Expected(U &&) = delete;

    constexpr ~Expected()
        requires(kTrivialDtor)
    = default;

    constexpr ~Expected() { storage_.destroy_err(); }

    constexpr Expected &operator=(const Expected &)
        requires(kTrivialCopyAssign)
    = default;

    constexpr Expected &operator=(const Expected &other) noexcept(ErrTraits::nothrow_copy_constructible &&
                                                                  ErrTraits::nothrow_copy_assignable)
        requires(kCanCopyAssign && !kTrivialCopyAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if (storage_.has_val() && other.storage_.has_val()) {
            storage_.set_ptr(other.storage_.ptr());
        } else if (storage_.has_val()) {
            T *saved = storage_.ptr();
            auto restore = loia::make_defer([&]() noexcept { storage_.set_ptr(saved); });
            storage_.construct_err(other.storage_.err_ref());
            restore.dismiss();
            storage_.set_has_val(false);
        } else if (other.storage_.has_val()) {
            storage_.destroy_err();
            storage_.set_ptr(other.storage_.ptr());
            storage_.set_has_val(true);
        } else {
            storage_.err_ref() = other.storage_.err_ref();
        }
        return *this;
    }

    Expected &operator=(const Expected &)
        requires(!kCanCopyAssign)
    = delete;

    constexpr Expected &operator=(Expected &&)
        requires(kTrivialMoveAssign)
    = default;

    constexpr Expected &operator=(Expected &&other) noexcept
        requires(kCanMoveAssign && !kTrivialMoveAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if (storage_.has_val() && other.storage_.has_val()) {
            storage_.set_ptr(other.storage_.ptr());
        } else if (storage_.has_val()) {
            storage_.construct_err(loia::move(other.storage_.err_ref()));
            storage_.set_has_val(false);
        } else if (other.storage_.has_val()) {
            storage_.destroy_err();
            storage_.set_ptr(other.storage_.ptr());
            storage_.set_has_val(true);
        } else {
            storage_.err_ref() = loia::move(other.storage_.err_ref());
        }
        return *this;
    }

    Expected &operator=(Expected &&)
        requires(!kCanMoveAssign)
    = delete;

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, const G &> &&
                 is_assignable_v<E &, const G &>)
    constexpr Expected &operator=(const Unexpected<G> &u) noexcept(is_nothrow_constructible_v<E, const G &> &&
                                                                   is_nothrow_assignable_v<E &, const G &>) {
        if constexpr (ErrTraits::is_empty_err) {
            if (storage_.has_val()) {
                storage_.construct_err(u.error());
            } else {
                storage_.err_ref() = u.error();
            }
        } else if (storage_.has_val()) {
            T *saved = storage_.ptr();
            auto restore = loia::make_defer([&]() noexcept { storage_.set_ptr(saved); });
            storage_.construct_err(u.error());
            restore.dismiss();
            storage_.set_has_val(false);
        } else {
            storage_.err_ref() = u.error();
        }
        return *this;
    }

    template <class G>
        requires(!is_void_v<G> && !ErrTraits::is_void_err && !ErrTraits::is_never_err && is_constructible_v<E, G> &&
                 is_assignable_v<E &, G>)
    constexpr Expected &operator=(Unexpected<G> &&u) noexcept(is_nothrow_constructible_v<E, G> && is_nothrow_assignable_v<E &, G>) {
        if constexpr (ErrTraits::is_empty_err) {
            if (storage_.has_val()) {
                storage_.construct_err(loia::move(u.error()));
            } else {
                storage_.err_ref() = loia::move(u.error());
            }
        } else if (storage_.has_val()) {
            T *saved = storage_.ptr();
            auto restore = loia::make_defer([&]() noexcept { storage_.set_ptr(saved); });
            storage_.construct_err(loia::move(u.error()));
            restore.dismiss();
            storage_.set_has_val(false);
        } else {
            storage_.err_ref() = loia::move(u.error());
        }
        return *this;
    }

    constexpr Expected &operator=(Unexpected<void>) noexcept
        requires(ErrTraits::is_void_err)
    {
        storage_.set_has_val(false);
        return *this;
    }

    template <class U>
        requires(is_lvalue_reference_v<U> && is_convertible_v<U, T &> && !reference_converts_from_temporary_v<T &, U>)
    constexpr T &emplace(U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>()))) {
        T &ref = static_cast<T &>(loia::forward<U>(u));
        storage_.destroy_err();
        storage_.set_ptr(loia::addressof(ref));
        storage_.set_has_val(true);
        return *storage_.ptr();
    }

    template <class U>
        requires(!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>)
    T &emplace(U &&) = delete;

    constexpr void swap(Expected &other) noexcept(ErrTraits::nothrow_swappable)
        requires(ErrTraits::move_constructible && ErrTraits::swappable)
    {
        if (this == loia::addressof(other)) return;
        if constexpr (ErrTraits::is_never_err || ErrTraits::is_void_err) {
            loia::swap(storage_.ptr_, other.storage_.ptr_);
        } else if constexpr (ErrTraits::is_empty_err) {
            if (!storage_.has_val() && !other.storage_.has_val()) {
                detail::adl_swap_impl::adl_swap(storage_.err_ref(), other.storage_.err_ref());
            } else {
                loia::swap(storage_.ptr_, other.storage_.ptr_);
            }
        } else if (storage_.has_val() && other.storage_.has_val()) {
            T *a = storage_.ptr();
            storage_.set_ptr(other.storage_.ptr());
            other.storage_.set_ptr(a);
        } else if (!storage_.has_val() && !other.storage_.has_val()) {
            detail::adl_swap_impl::adl_swap(storage_.err_ref(), other.storage_.err_ref());
        } else if (storage_.has_val()) {
            T *saved = storage_.ptr();
            storage_.construct_err(loia::move(other.storage_.err_ref()));
            other.storage_.destroy_err();
            other.storage_.set_ptr(saved);
            storage_.set_has_val(false);
            other.storage_.set_has_val(true);
        } else {
            other.swap(*this);
        }
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return storage_.has_val(); }

    [[nodiscard]] constexpr bool is_ok() const noexcept { return storage_.has_val(); }

    [[nodiscard]] constexpr bool is_err() const noexcept { return !storage_.has_val(); }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return storage_.has_val();
    }

    [[nodiscard]] constexpr T *operator->() const noexcept {
        detail::debug_assert(storage_.has_val());
        return storage_.ptr();
    }

    [[nodiscard]] constexpr T &operator*() const noexcept {
        detail::debug_assert(storage_.has_val());
        return *storage_.ptr();
    }

    [[nodiscard]] constexpr T &value() const noexcept {
        if constexpr (!ErrTraits::is_never_err) {
            if (!storage_.has_val()) __builtin_trap();
        }
        return *storage_.ptr();
    }

    constexpr void error() const noexcept
        requires(ErrTraits::is_void_err)
    {
        if (storage_.has_val()) __builtin_trap();
    }

    template <class Self>
    [[nodiscard]] constexpr detail::err_like_t<Self, E> error(this Self &&self) noexcept
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err)
    {
        if (detail::as_base<Expected>(self).storage_.has_val()) __builtin_trap();
        return detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref());
    }

    template <class U = remove_cv_t<T>>
        requires(is_constructible_v<remove_cv_t<T>, T &> && is_convertible_v<U &&, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or(U &&default_val) const {
        return storage_.has_val() ? static_cast<remove_cv_t<T>>(*storage_.ptr()) :
                                    static_cast<remove_cv_t<T>>(loia::forward<U>(default_val));
    }

    template <class F, class Self>
        requires(is_constructible_v<remove_cv_t<T>, T &> &&
                 ((!ErrTraits::is_void_err && !ErrTraits::is_never_err && Invocable<F, detail::err_move_or_cref_t<Self, E>> &&
                   is_convertible_v<invoke_result_t<F, detail::err_move_or_cref_t<Self, E>>, remove_cv_t<T>>) ||
                  ((ErrTraits::is_void_err || ErrTraits::is_never_err || !Invocable<F, detail::err_move_or_cref_t<Self, E>>) &&
                   Invocable<F> && is_convertible_v<invoke_result_t<F>, remove_cv_t<T>>) ))
    [[nodiscard]] constexpr remove_cv_t<T> value_or_else(this Self &&self, F &&f) {
        if (detail::as_base<Expected>(self).storage_.has_val()) {
            return static_cast<remove_cv_t<T>>(*detail::as_base<Expected>(self).storage_.ptr());
        }
        if constexpr (!ErrTraits::is_void_err && !ErrTraits::is_never_err && Invocable<F, detail::err_move_or_cref_t<Self, E>>) {
            return static_cast<remove_cv_t<T>>(
                loia::invoke(loia::forward<F>(f), detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref())));
        } else {
            return static_cast<remove_cv_t<T>>(loia::invoke(loia::forward<F>(f)));
        }
    }

    [[nodiscard]] constexpr Optional<T &> ok() const noexcept { return storage_.has_val() ? Optional<T &>(*storage_.ptr()) : nullopt; }

    template <class Self>
    [[nodiscard]] constexpr Expected<remove_cv_t<T>, E> copied(this Self &&self) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, T &> &&
                                                                                          (detail::is_rvalue_self_v<Self> ?
                                                                                               ErrTraits::nothrow_move_constructible :
                                                                                               ErrTraits::nothrow_copy_constructible))
        requires(is_constructible_v<remove_cv_t<T>, T &> &&
                 (detail::is_rvalue_self_v<Self> ? ErrTraits::move_constructible : ErrTraits::copy_constructible))
    {
        if (detail::as_base<Expected>(self).storage_.has_val()) {
            return Expected<remove_cv_t<T>, E>(in_place, *detail::as_base<Expected>(self).storage_.ptr());
        }
        if constexpr (ErrTraits::is_never_err) {
            loia::unreachable();
        } else if constexpr (ErrTraits::is_void_err) {
            return Expected<remove_cv_t<T>, E>(unexpect);
        } else {
            return Expected<remove_cv_t<T>, E>(unexpect, detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
        }
    }

    template <class G = E, class Self>
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? is_move_constructible_v<E> : is_copy_constructible_v<E>) && is_convertible_v<G &&, E>)
    [[nodiscard]] constexpr E error_or(this Self &&self, G &&default_err) {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   static_cast<E>(loia::forward<G>(default_err)) :
                   detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref());
    }

    template <class F, class Self>
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? is_move_constructible_v<E> : is_copy_constructible_v<E>) &&
                 ((Invocable<F, T &> && is_convertible_v<invoke_result_t<F, T &>, E>) ||
                  (!Invocable<F, T &> && Invocable<F> && is_convertible_v<invoke_result_t<F>, E>) ))
    [[nodiscard]] constexpr E error_or_else(this Self &&self, F &&f) {
        if (!detail::as_base<Expected>(self).storage_.has_val()) {
            return detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref());
        }
        if constexpr (Invocable<F, T &>) {
            return static_cast<E>(loia::invoke(loia::forward<F>(f), *detail::as_base<Expected>(self).storage_.ptr()));
        } else {
            return static_cast<E>(loia::invoke(loia::forward<F>(f)));
        }
    }

    [[nodiscard]] constexpr Optional<void> err() const noexcept
        requires(ErrTraits::is_void_err)
    {
        return storage_.has_val() ? nullopt : Optional<void>(in_place);
    }

    template <class Self>
    [[nodiscard]] constexpr typename ErrTraits::err_opt_t err(this Self &&self) noexcept(detail::is_rvalue_self_v<Self> ?
                                                                                             ErrTraits::nothrow_move_constructible :
                                                                                             ErrTraits::nothrow_copy_constructible)
        requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err &&
                 (detail::is_rvalue_self_v<Self> ? ErrTraits::move_constructible : ErrTraits::copy_constructible))
    {
        return detail::as_base<Expected>(self).storage_.has_val() ?
                   nullopt :
                   Optional<E>(in_place, detail::move_or_cref<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
    }

    [[nodiscard]] constexpr typename ErrTraits::err_opt_ref_t err_ref() & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<E &>(storage_.err_ref());
        }

    [[nodiscard]] constexpr typename ErrTraits::err_opt_cref_t err_ref() const & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<const E &>(storage_.err_ref());
        }

    typename ErrTraits::err_opt_ref_t err_ref() && = delete;
    typename ErrTraits::err_opt_cref_t err_ref() const && = delete;

    [[nodiscard]] constexpr typename ErrTraits::err_opt_cref_t err_cref() const & noexcept
        [[clang::lifetimebound]] requires(!ErrTraits::is_void_err && !ErrTraits::is_never_err) {
            return storage_.has_val() ? nullopt : Optional<const E &>(storage_.err_ref());
        }

    typename ErrTraits::err_opt_cref_t err_cref() const && = delete;

    // Monadic operations.

    template <class F, class Self>
        requires detail::ExpectedAndThenFn<F, E, T &>
    [[nodiscard]] constexpr auto and_then(this Self &&self, F &&f) {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        if constexpr (ErrTraits::is_never_err) {
            return loia::invoke(loia::forward<F>(f), *detail::as_base<Expected>(self).storage_.ptr());
        } else if constexpr (ErrTraits::is_void_err) {
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       loia::invoke(loia::forward<F>(f), *detail::as_base<Expected>(self).storage_.ptr()) :
                       Result(unexpect);
        } else {
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       loia::invoke(loia::forward<F>(f), *detail::as_base<Expected>(self).storage_.ptr()) :
                       Result(unexpect, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
        }
    }

    template <class F, class Self>
        requires detail::ExpectedTransformFn<F, T &>
    [[nodiscard]] constexpr auto transform(this Self &&self, F &&f) {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if constexpr (!ErrTraits::is_never_err) {
            if (!detail::as_base<Expected>(self).storage_.has_val()) {
                if constexpr (ErrTraits::is_void_err) {
                    return Expected<U, E>(unexpect);
                } else {
                    return Expected<U, E>(unexpect, detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
                }
            }
        }
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), *detail::as_base<Expected>(self).storage_.ptr());
            return Expected<void, E>{};
        } else {
            return Expected<U, E>(detail::ExpectedTransformValTag{}, loia::forward<F>(f), *detail::as_base<Expected>(self).storage_.ptr());
        }
    }

    template <class F, class Self>
        requires detail::ExpectedOrElseFn<F, T &, E, detail::err_like_t<Self, E>>
    [[nodiscard]] constexpr auto or_else(this Self &&self, F &&f) {
        if constexpr (ErrTraits::is_void_err) {
            using Result = remove_cvref_t<invoke_result_t<F>>;
            return detail::as_base<Expected>(self).storage_.has_val() ? Result(*detail::as_base<Expected>(self).storage_.ptr()) :
                                                                        loia::invoke(loia::forward<F>(f));
        } else {
            using Result = remove_cvref_t<invoke_result_t<F, detail::err_like_t<Self, E>>>;
            return detail::as_base<Expected>(self).storage_.has_val() ?
                       Result(*detail::as_base<Expected>(self).storage_.ptr()) :
                       loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
        }
    }

    template <class F, class Self>
        requires detail::ExpectedTransformErrorFn<F, E, detail::err_like_t<Self, E>>
    [[nodiscard]] constexpr auto transform_error(this Self &&self, F &&f) {
        if constexpr (ErrTraits::is_void_err) {
            using G = remove_cv_t<invoke_result_t<F>>;
            if (detail::as_base<Expected>(self).storage_.has_val())
                return Expected<T &, G>(*detail::as_base<Expected>(self).storage_.ptr());
            if constexpr (is_void_v<G>) {
                loia::invoke(loia::forward<F>(f));
                return Expected<T &, void>(unexpect);
            } else {
                return Expected<T &, G>(detail::ExpectedTransformErrTag{}, loia::forward<F>(f));
            }
        } else {
            using G = remove_cv_t<invoke_result_t<F, detail::err_like_t<Self, E>>>;
            if (detail::as_base<Expected>(self).storage_.has_val())
                return Expected<T &, G>(*detail::as_base<Expected>(self).storage_.ptr());
            if constexpr (is_void_v<G>) {
                loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
                return Expected<T &, void>(unexpect);
            } else {
                return Expected<T &, G>(detail::ExpectedTransformErrTag{}, loia::forward<F>(f),
                                        detail::forward_like<Self>(detail::as_base<Expected>(self).storage_.err_ref()));
            }
        }
    }

    template <class F, class Self>
        requires(Invocable<F, T &>)
    constexpr Self &&inspect(this Self &&self, F &&f) {
        if (detail::as_base<Expected>(self).storage_.has_val()) {
            loia::invoke(loia::forward<F>(f), *detail::as_base<Expected>(self).storage_.ptr());
        }
        return loia::forward<Self>(self);
    }

    template <class F, class Self>
        requires(detail::expected_inspect_err_invocable<F, E, !(is_lvalue_reference_v<Self> && !is_const_v<remove_reference_t<Self>>)>())
    constexpr Self &&inspect_error(this Self &&self, F &&f) {
        if constexpr (!ErrTraits::is_never_err) {
            if (!detail::as_base<Expected>(self).storage_.has_val()) {
                if constexpr (ErrTraits::is_void_err) {
                    loia::invoke(loia::forward<F>(f));
                } else {
                    loia::invoke(loia::forward<F>(f),
                                 static_cast<detail::inspect_ref_t<Self, E>>(detail::as_base<Expected>(self).storage_.err_ref()));
                }
            }
        }
        return loia::forward<Self>(self);
    }

private:
    template <class F, class... Args>
        requires(Invocable<F, Args...> && is_lvalue_reference_v<invoke_result_t<F, Args...>>)
    constexpr explicit Expected(detail::ExpectedTransformValTag, F &&f, Args &&...args)
        : storage_(in_place, loia::addressof(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...))) {}

    template <class F, class... Args>
    constexpr explicit Expected(detail::ExpectedTransformErrTag tag, F &&f, Args &&...args)
        : storage_(tag, loia::forward<F>(f), loia::forward<Args>(args)...) {}

    Storage storage_;
};

namespace detail {

template <class E1, class E2>
consteval bool expected_errors_eq_comparable() {
    if constexpr (is_never_v<E1> || is_never_v<E2>) {
        return true;
    } else if constexpr (is_void_v<E1> && is_void_v<E2>) {
        return true;
    } else if constexpr (is_void_v<E1> || is_void_v<E2>) {
        return false;
    } else {
        return NothrowEqComparable<E1, E2>;
    }
}

} // namespace detail

template <class T1, class E1, class T2, class E2>
    requires(((is_void_v<T1> && is_void_v<T2>) || (!is_void_v<T1> && !is_void_v<T2> && NothrowEqComparable<T1, T2>) ) &&
             detail::expected_errors_eq_comparable<E1, E2>())
[[nodiscard]] constexpr bool operator==(const Expected<T1, E1> &lhs, const Expected<T2, E2> &rhs) noexcept {
    if (lhs.has_value() != rhs.has_value()) return false;
    if (lhs.has_value()) {
        if constexpr (is_void_v<T1>) {
            return true;
        } else {
            return static_cast<bool>(static_cast<const remove_reference_t<T1> &>(*lhs) ==
                                     static_cast<const remove_reference_t<T2> &>(*rhs));
        }
    }
    if constexpr (is_never_v<E1> || is_never_v<E2>) {
        loia::unreachable();
    } else if constexpr (is_void_v<E1> && is_void_v<E2>) {
        return true;
    } else {
        return static_cast<bool>(lhs.error() == rhs.error());
    }
}

template <class T, class E, class U>
    requires(!is_void_v<T> && !detail::is_expected_v<U> && !detail::is_unexpected_v<U> && !detail::is_ok_v<U> && !SameAs<U, OkTag> &&
             NothrowEqComparable<T, U>)
[[nodiscard]] constexpr bool operator==(const Expected<T, E> &lhs, const U &val) noexcept {
    return lhs.has_value() && static_cast<bool>(static_cast<const remove_reference_t<T> &>(*lhs) == val);
}

template <class U, class T, class E>
    requires(!is_void_v<T> && !detail::is_expected_v<U> && !detail::is_unexpected_v<U> && !detail::is_ok_v<U> && !SameAs<U, OkTag> &&
             NothrowEqComparable<U, T>)
[[nodiscard]] constexpr bool operator==(const U &val, const Expected<T, E> &rhs) noexcept {
    return rhs.has_value() && static_cast<bool>(val == static_cast<const remove_reference_t<T> &>(*rhs));
}

template <class T, class E, ObjectType U>
    requires(!is_void_v<T> && NothrowEqComparable<T, U>)
[[nodiscard]] constexpr bool operator==(const Expected<T, E> &lhs, const Ok<U> &o) noexcept {
    return lhs.has_value() && static_cast<bool>(static_cast<const remove_reference_t<T> &>(*lhs) == o.value());
}

template <ObjectType U, class T, class E>
    requires(!is_void_v<T> && NothrowEqComparable<U, T>)
[[nodiscard]] constexpr bool operator==(const Ok<U> &o, const Expected<T, E> &rhs) noexcept {
    return rhs.has_value() && static_cast<bool>(o.value() == static_cast<const remove_reference_t<T> &>(*rhs));
}

template <class E>
[[nodiscard]] constexpr bool operator==(const Expected<void, E> &lhs, OkTag) noexcept {
    return lhs.has_value();
}

template <class T, class E, class G>
    requires(!is_never_v<E> && ((is_void_v<E> && is_void_v<G>) || (!is_void_v<E> && !is_void_v<G> && NothrowEqComparable<E, G>) ))
[[nodiscard]] constexpr bool operator==(const Expected<T, E> &lhs, const Unexpected<G> &u) noexcept {
    if (lhs.has_value()) return false;
    if constexpr (is_void_v<E>) {
        return true;
    } else {
        return static_cast<bool>(lhs.error() == u.error());
    }
}

template <class G, class T, class E>
    requires(!is_never_v<E> && !is_void_v<E> && !is_void_v<G> && NothrowEqComparable<G, E>)
[[nodiscard]] constexpr bool operator==(const Unexpected<G> &u, const Expected<T, E> &rhs) noexcept {
    return !rhs.has_value() && static_cast<bool>(u.error() == rhs.error());
}

template <class T, class E>
constexpr void swap(Expected<T, E> &lhs, Expected<T, E> &rhs) noexcept(noexcept(lhs.swap(rhs)))
    requires requires { lhs.swap(rhs); }
{
    lhs.swap(rhs);
}

template <class E>
struct IsTriviallyRelocatable<Unexpected<E>> : bool_constant<is_trivially_relocatable_v<E>> {};

template <>
struct IsTriviallyRelocatable<Unexpected<void>> : true_type {};

template <ObjectType T>
struct IsTriviallyRelocatable<Ok<T>> : bool_constant<is_trivially_relocatable_v<T>> {};

template <class T, class E>
struct IsTriviallyRelocatable<Expected<T, E>>
    : bool_constant<is_trivially_relocatable_v<T> && detail::ExpectedErrTraits<E>::trivially_relocatable> {};

template <class E>
struct IsTriviallyRelocatable<Expected<void, E>> : bool_constant<detail::ExpectedErrTraits<E>::trivially_relocatable> {};

template <class T, class E>
struct IsTriviallyRelocatable<Expected<T &, E>> : bool_constant<detail::ExpectedErrTraits<E>::trivially_relocatable> {};

} // namespace loia
