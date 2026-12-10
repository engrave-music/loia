#pragma once

#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

struct NullOptT {
    struct Tag {
        explicit constexpr Tag() = default;
    };

    explicit constexpr NullOptT(Tag) noexcept {}
};

using nullopt_t = NullOptT;

inline constexpr NullOptT nullopt{NullOptT::Tag{}};

template <class T>
class Optional;

template <>
class Optional<void>;

template <class T, class E>
class Expected;

namespace detail {

template <class T>
inline constexpr bool is_optional_v = false;

template <class T>
inline constexpr bool is_optional_v<Optional<T>> = true;

template <class F, class... Args>
concept OptionalAndThenFn = Invocable<F, Args...> && is_optional_v<remove_cvref_t<invoke_result_t<F, Args...>>>;

template <class F, class Opt>
concept OptionalOrElseFn = Invocable<F> && SameAs<remove_cvref_t<invoke_result_t<F>>, Opt>;

template <class F, class... Args>
concept OptionalTransformFn =
    Invocable<F, Args...> && !is_rvalue_reference_v<invoke_result_t<F, Args...>> &&
    !SameAs<remove_cv_t<invoke_result_t<F, Args...>>, NullOptT> && !SameAs<remove_cv_t<invoke_result_t<F, Args...>>, InPlaceT>;

template <class T>
struct OptionalExpectedParts {
    static constexpr bool is_expected = false;
};

template <class U, class E>
struct OptionalExpectedParts<Expected<U, E>> {
    static constexpr bool is_expected = true;
    using val_t = U;
    using err_t = E;
};

struct OptionalTransformTag {};

template <class Self>
inline constexpr bool is_rvalue_self_v = !is_lvalue_reference_v<Self> && !is_const_v<remove_reference_t<Self>>;

template <class Self, class U>
using like_t = conditional_t<is_lvalue_reference_v<Self>, conditional_t<is_const_v<remove_reference_t<Self>>, const U &, U &>,
                             conditional_t<is_const_v<remove_reference_t<Self>>, const U &&, U &&>>;

template <class Self, class U>
[[nodiscard]] constexpr like_t<Self, remove_reference_t<U>> forward_like(U &&x) noexcept {
    return static_cast<like_t<Self, remove_reference_t<U>>>(x);
}

template <class Base, class Self>
[[nodiscard]] constexpr like_t<Self, Base> as_base(Self &&self) noexcept {
    return static_cast<like_t<Self, Base>>(self);
}

template <class Self, class U>
using move_or_cref_t = conditional_t<is_rvalue_self_v<Self>, U &&, const U &>;

template <class Self, class U>
[[nodiscard]] constexpr move_or_cref_t<Self, remove_reference_t<U>> move_or_cref(U &&x) noexcept {
    return static_cast<move_or_cref_t<Self, remove_reference_t<U>>>(x);
}

template <class Self, class U>
using inspect_ref_t = conditional_t<is_lvalue_reference_v<Self> && !is_const_v<remove_reference_t<Self>>, U &, const U &>;

// Empty-base storage for stateless non-final empty T: allows [[no_unique_address]] to
// overlap storage_ with engaged_, yielding sizeof(Optional<Empty>) == 1.
template <class T, bool UseEmptyOpt = (is_stateless_empty_v<T> && !is_final_v<T>)>
struct OptionalStorage;

template <class T>
struct OptionalStorage<T, true> : remove_const_t<T> {
    constexpr OptionalStorage() noexcept = default;

    template <class... Args>
    constexpr explicit OptionalStorage(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : remove_const_t<T>(loia::forward<Args>(args)...) {}

    template <class F, class... Args>
    constexpr explicit OptionalStorage(OptionalTransformTag, F &&f, Args &&...args)
        : remove_const_t<T>(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    constexpr OptionalStorage(const OptionalStorage &) = default;
    constexpr OptionalStorage(OptionalStorage &&) = default;
    constexpr OptionalStorage &operator=(const OptionalStorage &) = default;
    constexpr OptionalStorage &operator=(OptionalStorage &&) = default;
    constexpr ~OptionalStorage() = default;

    [[nodiscard]] constexpr T &ref() & noexcept { return static_cast<T &>(*this); }

    [[nodiscard]] constexpr const T &ref() const & noexcept { return static_cast<const T &>(*this); }
};

template <class T>
struct OptionalStorage<T, false> {
    union {
        char dummy_;
        T value_;
    };

    constexpr OptionalStorage() noexcept : dummy_(0) {}

    template <class... Args>
    constexpr explicit OptionalStorage(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : value_(loia::forward<Args>(args)...) {}

    template <class F, class... Args>
    constexpr explicit OptionalStorage(OptionalTransformTag, F &&f, Args &&...args)
        : value_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    constexpr OptionalStorage(const OptionalStorage &)
        requires(is_trivially_copy_constructible_v<T>)
    = default;
    constexpr OptionalStorage(OptionalStorage &&)
        requires(is_trivially_move_constructible_v<T>)
    = default;
    constexpr OptionalStorage &operator=(const OptionalStorage &)
        requires(is_trivially_copy_assignable_v<T>)
    = default;
    constexpr OptionalStorage &operator=(OptionalStorage &&)
        requires(is_trivially_move_assignable_v<T>)
    = default;

    constexpr ~OptionalStorage()
        requires(is_trivially_destructible_v<T>)
    = default;

    constexpr ~OptionalStorage() {}

    [[nodiscard]] constexpr T &ref() & noexcept { return value_; }

    [[nodiscard]] constexpr const T &ref() const & noexcept { return value_; }
};

} // namespace detail

template <class T>
class Optional {
    static_assert(!is_reference_v<T>, "loia::Optional cannot hold an rvalue reference type");
    static_assert(!is_void_v<T>, "loia::Optional void must be unqualified void");
    static_assert(!SameAs<remove_cv_t<T>, NullOptT>, "loia::Optional cannot hold NullOptT");
    static_assert(!SameAs<remove_cv_t<T>, InPlaceT>, "loia::Optional cannot hold InPlaceT");
    static_assert(NothrowMoveOrImmovable<T>, "loia::Optional forbids throwing destructors and throwing move operations");

    template <class U>
    friend class Optional;
    friend struct RawLayout<Optional<T>>;

    static constexpr bool kHasRawBoolTagLayout = true;

    static constexpr bool kEmptyOpt = detail::is_stateless_empty_v<T> && !is_final_v<T>;
    using Storage = detail::OptionalStorage<T, kEmptyOpt>;

public:
    using value_type = T;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &)
        requires(is_copy_constructible_v<T> && is_trivially_copy_constructible_v<T>)
    = default;

    constexpr Optional(const Optional &other) noexcept(is_nothrow_copy_constructible_v<T>)
        requires(is_copy_constructible_v<T> && !is_trivially_copy_constructible_v<T>)
        : engaged_(false) {
        if (other.engaged_) {
            construct(other.storage_.ref());
        }
    }

    Optional(const Optional &)
        requires(!is_copy_constructible_v<T>)
    = delete;

    constexpr Optional(Optional &&)
        requires(is_move_constructible_v<T> && is_trivially_move_constructible_v<T>)
    = default;

    constexpr Optional(Optional &&other) noexcept
        requires(is_move_constructible_v<T> && !is_trivially_move_constructible_v<T>)
        : engaged_(false) {
        if (other.engaged_) {
            construct(loia::move(other.storage_.ref()));
        }
    }

    Optional(Optional &&)
        requires(!is_move_constructible_v<T>)
    = delete;

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr explicit Optional(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : storage_(in_place, loia::forward<Args>(args)...), engaged_(true) {}

    template <class U = remove_cv_t<T>>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !(SameAs<remove_cv_t<T>, bool> && detail::is_optional_v<remove_cvref_t<U>>) && is_constructible_v<T, U>)
    constexpr explicit(!is_convertible_v<U, T>) Optional(U &&val) noexcept(is_nothrow_constructible_v<T, U>)
        : storage_(in_place, loia::forward<U>(val)), engaged_(true) {}

    constexpr ~Optional()
        requires(is_trivially_destructible_v<T>)
    = default;

    constexpr ~Optional() { reset(); }

    constexpr Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    constexpr Optional &operator=(const Optional &)
        requires(is_copy_constructible_v<T> && is_copy_assignable_v<T> && is_trivially_copy_constructible_v<T> &&
                 is_trivially_copy_assignable_v<T> && is_trivially_destructible_v<T>)
    = default;

    constexpr Optional &operator=(const Optional &other) noexcept(is_nothrow_copy_constructible_v<T> && is_nothrow_copy_assignable_v<T>)
        requires(is_copy_constructible_v<T> && is_copy_assignable_v<T> &&
                 !(is_trivially_copy_constructible_v<T> && is_trivially_copy_assignable_v<T> && is_trivially_destructible_v<T>) )
    {
        if (this == loia::addressof(other)) return *this;
        if (other.engaged_) {
            if (engaged_) {
                storage_.ref() = other.storage_.ref();
            } else {
                construct(other.storage_.ref());
            }
        } else {
            reset();
        }
        return *this;
    }

    Optional &operator=(const Optional &)
        requires(!(is_copy_constructible_v<T> && is_copy_assignable_v<T>) )
    = delete;

    constexpr Optional &operator=(Optional &&)
        requires(is_move_constructible_v<T> && is_move_assignable_v<T> && is_trivially_move_constructible_v<T> &&
                 is_trivially_move_assignable_v<T> && is_trivially_destructible_v<T>)
    = default;

    constexpr Optional &operator=(Optional &&other) noexcept
        requires(is_move_constructible_v<T> && is_move_assignable_v<T> &&
                 !(is_trivially_move_constructible_v<T> && is_trivially_move_assignable_v<T> && is_trivially_destructible_v<T>) )
    {
        if (this == loia::addressof(other)) return *this;
        if (other.engaged_) {
            if (engaged_) {
                storage_.ref() = loia::move(other.storage_.ref());
            } else {
                construct(loia::move(other.storage_.ref()));
            }
        } else {
            reset();
        }
        return *this;
    }

    Optional &operator=(Optional &&)
        requires(!(is_move_constructible_v<T> && is_move_assignable_v<T>) )
    = delete;

    template <class U = remove_cv_t<T>>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !(is_scalar_v<T> && SameAs<T, decay_t<U>>) && is_constructible_v<T, U> && is_assignable_v<T &, U>)
    constexpr Optional &operator=(U &&val) noexcept(is_nothrow_constructible_v<T, U> && is_nothrow_assignable_v<T &, U>) {
        if (engaged_) {
            storage_.ref() = loia::forward<U>(val);
        } else {
            construct(loia::forward<U>(val));
        }
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return engaged_; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return engaged_;
    }

    [[nodiscard]] constexpr T *operator->() noexcept {
        detail::debug_assert(engaged_);
        return loia::addressof(storage_.ref());
    }

    [[nodiscard]] constexpr const T *operator->() const noexcept {
        detail::debug_assert(engaged_);
        return loia::addressof(storage_.ref());
    }

    template <class Self>
    [[nodiscard]] constexpr detail::like_t<Self, T> operator*(this Self &&self) noexcept {
        detail::debug_assert(detail::as_base<Optional>(self).engaged_);
        return detail::forward_like<Self>(detail::as_base<Optional>(self).storage_.ref());
    }

    template <class Self>
    [[nodiscard]] constexpr detail::like_t<Self, T> value(this Self &&self) noexcept {
        if (!detail::as_base<Optional>(self).engaged_) __builtin_trap();
        return detail::forward_like<Self>(detail::as_base<Optional>(self).storage_.ref());
    }

    template <class U, class Self>
        requires((detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>) && is_convertible_v<U &&, T>)
    [[nodiscard]] constexpr T value_or(this Self &&self, U &&default_val) {
        return detail::as_base<Optional>(self).engaged_ ? detail::move_or_cref<Self>(detail::as_base<Optional>(self).storage_.ref()) :
                                                          static_cast<T>(loia::forward<U>(default_val));
    }

    template <class F, class Self>
        requires((detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>) && Invocable<F> &&
                 is_convertible_v<invoke_result_t<F>, T>)
    [[nodiscard]] constexpr T value_or_else(this Self &&self, F &&f) {
        return detail::as_base<Optional>(self).engaged_ ? detail::move_or_cref<Self>(detail::as_base<Optional>(self).storage_.ref()) :
                                                          static_cast<T>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept
        requires(is_move_constructible_v<T>)
    {
        if (!engaged_) return nullopt;
        Optional out(in_place, loia::move(storage_.ref()));
        reset();
        return out;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr T &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        reset();
        construct(loia::forward<Args>(args)...);
        return storage_.ref();
    }

    constexpr void reset() noexcept {
        if (engaged_) {
            if constexpr (!kEmptyOpt) {
                loia::destroy_at(loia::addressof(storage_.value_));
            }
            engaged_ = false;
        }
    }

    constexpr void swap(Optional &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(loia::declval<T &>(), loia::declval<T &>())))
        requires(is_move_constructible_v<T>)
    {
        if constexpr (kEmptyOpt) {
            if (engaged_ && other.engaged_) {
                detail::adl_swap_impl::adl_swap(storage_.ref(), other.storage_.ref());
            } else {
                loia::swap(engaged_, other.engaged_);
            }
        } else if (engaged_ && other.engaged_) {
            detail::adl_swap_impl::adl_swap(storage_.value_, other.storage_.value_);
        } else if (engaged_) {
            other.construct(loia::move(storage_.value_));
            reset();
        } else if (other.engaged_) {
            construct(loia::move(other.storage_.value_));
            other.reset();
        }
    }

    // Borrowing views.

    [[nodiscard]] constexpr Optional<T &> as_ref() & noexcept [[clang::lifetimebound]] {
        return engaged_ ? Optional<T &>(storage_.ref()) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const T &> as_ref() const & noexcept [[clang::lifetimebound]] {
        return engaged_ ? Optional<const T &>(storage_.ref()) : nullopt;
    }

    Optional<T &> as_ref() && = delete;
    Optional<const T &> as_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const T &> as_cref() const & noexcept [[clang::lifetimebound]] {
        return engaged_ ? Optional<const T &>(storage_.ref()) : nullopt;
    }

    Optional<const T &> as_cref() const && = delete;

    // Monadic operations.

    template <class F, class Self>
        requires detail::OptionalAndThenFn<F, detail::like_t<Self, T>>
    [[nodiscard]] constexpr auto and_then(this Self &&self, F &&f) {
        using Result = remove_cvref_t<invoke_result_t<F, detail::like_t<Self, T>>>;
        return detail::as_base<Optional>(self).engaged_ ?
                   loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Optional>(self).storage_.ref())) :
                   Result{};
    }

    template <class F, class Self>
        requires detail::OptionalTransformFn<F, detail::like_t<Self, T>>
    [[nodiscard]] constexpr auto transform(this Self &&self, F &&f) {
        using U = remove_cv_t<invoke_result_t<F, detail::like_t<Self, T>>>;
        if (!detail::as_base<Optional>(self).engaged_) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), detail::forward_like<Self>(detail::as_base<Optional>(self).storage_.ref()));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f),
                               detail::forward_like<Self>(detail::as_base<Optional>(self).storage_.ref()));
        }
    }

    template <class F, class Self>
        requires((detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>) &&
                 detail::OptionalOrElseFn<F, Optional>)
    [[nodiscard]] constexpr Optional or_else(this Self &&self, F &&f) {
        return detail::as_base<Optional>(self).engaged_ ? detail::move_or_cref<Self>(detail::as_base<Optional>(self)) :
                                                          loia::invoke(loia::forward<F>(f));
    }

    template <class Pred, class Self>
        requires((detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>) && Invocable<Pred, const T &> &&
                 ConvertibleTo<invoke_result_t<Pred, const T &>, bool>)
    [[nodiscard]] constexpr Optional filter(this Self &&self, Pred &&pred) {
        if (detail::as_base<Optional>(self).engaged_ &&
            static_cast<bool>(
                loia::invoke(loia::forward<Pred>(pred), static_cast<const T &>(detail::as_base<Optional>(self).storage_.ref())))) {
            return detail::move_or_cref<Self>(detail::as_base<Optional>(self));
        }
        return nullopt;
    }

    template <class F, class Self>
        requires(Invocable<F, detail::inspect_ref_t<Self, T>>)
    constexpr Self &&inspect(this Self &&self, F &&f) {
        if (detail::as_base<Optional>(self).engaged_) {
            loia::invoke(loia::forward<F>(f), static_cast<detail::inspect_ref_t<Self, T>>(detail::as_base<Optional>(self).storage_.ref()));
        }
        return loia::forward<Self>(self);
    }

    template <class Self>
    [[nodiscard]] constexpr T flatten(this Self &&self)
        requires(detail::is_optional_v<T> && (detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>) )
    {
        return detail::as_base<Optional>(self).engaged_ ? detail::move_or_cref<Self>(detail::as_base<Optional>(self).storage_.ref()) : T{};
    }

    template <class E, class Self>
        requires(detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>)
    [[nodiscard]] constexpr Expected<T, decay_t<E>> ok_or(this Self &&self, E &&err) {
        using ErrT = decay_t<E>;
        if (detail::as_base<Optional>(self).engaged_)
            return Expected<T, ErrT>(in_place, detail::move_or_cref<Self>(detail::as_base<Optional>(self).storage_.ref()));
        return Expected<T, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F, class Self>
        requires((detail::is_rvalue_self_v<Self> ? is_move_constructible_v<T> : is_copy_constructible_v<T>) && Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(this Self &&self, F &&f) {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (detail::as_base<Optional>(self).engaged_)
            return Expected<T, ErrT>(in_place, detail::move_or_cref<Self>(detail::as_base<Optional>(self).storage_.ref()));
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<T, ErrT>(unexpect);
        } else {
            return Expected<T, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

    template <class Self>
    [[nodiscard]] constexpr auto transpose(this Self &&self)
        requires(detail::OptionalExpectedParts<T>::is_expected)
    {
        using ValT = typename detail::OptionalExpectedParts<T>::val_t;
        using ErrT = typename detail::OptionalExpectedParts<T>::err_t;
        using Out = Expected<Optional<ValT>, ErrT>;
        if (!detail::as_base<Optional>(self).engaged_) return Out(in_place, nullopt);
        if (detail::as_base<Optional>(self).storage_.ref().has_value()) {
            if constexpr (is_void_v<ValT>) {
                return Out(in_place, in_place);
            } else if constexpr (is_lvalue_reference_v<ValT> || !detail::is_rvalue_self_v<Self>) {
                return Out(in_place, in_place, *detail::as_base<Optional>(self).storage_.ref());
            } else {
                return Out(in_place, in_place, loia::move(*detail::as_base<Optional>(self).storage_.ref()));
            }
        }
        if constexpr (is_never_v<ErrT>) {
            loia::unreachable();
        } else if constexpr (is_void_v<ErrT>) {
            return Out(unexpect);
        } else {
            return Out(unexpect, detail::move_or_cref<Self>(detail::as_base<Optional>(self).storage_.ref()).error());
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag tag, F &&f, Args &&...args)
        : storage_(tag, loia::forward<F>(f), loia::forward<Args>(args)...), engaged_(true) {}

    template <class... Args>
    constexpr void construct(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if constexpr (kEmptyOpt) {
            if constexpr (sizeof...(Args) > 0) {
                if consteval {
                    storage_.ref() = remove_const_t<T>(loia::forward<Args>(args)...);
                } else {
                    auto restore = loia::make_defer([&]() noexcept { engaged_ = false; });
                    loia::construct_at(loia::addressof(storage_.ref()), loia::forward<Args>(args)...);
                    restore.dismiss();
                }
            }
            engaged_ = true;
        } else {
            if consteval {
                if constexpr (is_trivially_destructible_v<T> && is_trivially_move_assignable_v<T>) {
                    storage_ = Storage(in_place, loia::forward<Args>(args)...);
                    engaged_ = true;
                    return;
                }
            }
            loia::construct_at(loia::addressof(storage_.value_), loia::forward<Args>(args)...);
            engaged_ = true;
        }
    }

    [[no_unique_address]] Storage storage_{};
    bool engaged_ = false;
};

template <class T>
class Optional<T &> {
    static_assert(!is_void_v<T>, "loia::Optional cannot hold a reference to void");
    static_assert(!SameAs<remove_cv_t<T>, NullOptT>, "loia::Optional cannot hold NullOptT");
    static_assert(!SameAs<remove_cv_t<T>, InPlaceT>, "loia::Optional cannot hold InPlaceT");

    template <class U>
    friend class Optional;

public:
    using value_type = remove_cv_t<T>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() = default;

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Optional(Optional<U &> other) noexcept : ptr_(other.ptr_) {}

    template <class U>
        requires(is_lvalue_reference_v<U> && is_convertible_v<U, T &> && !reference_converts_from_temporary_v<T &, U>)
    constexpr explicit Optional(InPlaceT, U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>())))
        : ptr_(loia::addressof(static_cast<T &>(loia::forward<U>(u)))) {}

    template <class U>
        requires(!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>)
    Optional(InPlaceT, U &&) = delete;

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !detail::is_optional_v<remove_cvref_t<U>> && is_lvalue_reference_v<U> && is_convertible_v<U, T &> &&
                 !reference_converts_from_temporary_v<T &, U>)
    constexpr Optional(U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>())))
        : ptr_(loia::addressof(static_cast<T &>(loia::forward<U>(u)))) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, InPlaceT> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !detail::is_optional_v<remove_cvref_t<U>> && (!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>) )
    Optional(U &&) = delete;

    [[nodiscard]] static constexpr Optional from_ptr(T *ptr) noexcept { return ptr != nullptr ? Optional(*ptr) : nullopt; }

    constexpr Optional &operator=(NullOptT) noexcept {
        ptr_ = nullptr;
        return *this;
    }

    template <class U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Optional &operator=(Optional<U &> other) noexcept {
        ptr_ = other.ptr_;
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return ptr_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return ptr_ != nullptr;
    }

    [[nodiscard]] constexpr T *operator->() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr T &operator*() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return *ptr_;
    }

    [[nodiscard]] constexpr T &value() const noexcept {
        if (ptr_ == nullptr) __builtin_trap();
        return *ptr_;
    }

    template <class U = remove_cv_t<T>>
        requires(is_constructible_v<remove_cv_t<T>, T &> && is_convertible_v<U &&, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or(U &&default_val) const {
        return ptr_ != nullptr ? static_cast<remove_cv_t<T>>(*ptr_) : static_cast<remove_cv_t<T>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(is_constructible_v<remove_cv_t<T>, T &> && Invocable<F> && is_convertible_v<invoke_result_t<F>, remove_cv_t<T>>)
    [[nodiscard]] constexpr remove_cv_t<T> value_or_else(F &&f) const {
        return ptr_ != nullptr ? static_cast<remove_cv_t<T>>(*ptr_) : static_cast<remove_cv_t<T>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional<remove_cv_t<T>> copied() const noexcept(is_nothrow_constructible_v<remove_cv_t<T>, T &>)
        requires(is_constructible_v<remove_cv_t<T>, T &>)
    {
        return ptr_ != nullptr ? Optional<remove_cv_t<T>>(in_place, *ptr_) : nullopt;
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        ptr_ = nullptr;
        return out;
    }

    template <class U>
        requires(is_lvalue_reference_v<U> && is_convertible_v<U, T &> && !reference_converts_from_temporary_v<T &, U>)
    constexpr T &emplace(U &&u [[clang::lifetimebound]]) noexcept(noexcept(static_cast<T &>(loia::declval<U>()))) {
        T &ref = static_cast<T &>(loia::forward<U>(u));
        ptr_ = loia::addressof(ref);
        return *ptr_;
    }

    template <class U>
        requires(!is_lvalue_reference_v<U> || reference_converts_from_temporary_v<T &, U>)
    T &emplace(U &&) = delete;

    constexpr void reset() noexcept { ptr_ = nullptr; }

    constexpr void swap(Optional &other) noexcept { loia::swap(ptr_, other.ptr_); }

    template <class F>
        requires detail::OptionalAndThenFn<F, T &>
    [[nodiscard]] constexpr auto and_then(F &&f) const {
        using Result = remove_cvref_t<invoke_result_t<F, T &>>;
        return ptr_ != nullptr ? loia::invoke(loia::forward<F>(f), *ptr_) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, T &>
    [[nodiscard]] constexpr auto transform(F &&f) const {
        using U = remove_cv_t<invoke_result_t<F, T &>>;
        if (ptr_ == nullptr) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), *ptr_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), *ptr_);
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) const {
        return ptr_ != nullptr ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, T &> && ConvertibleTo<invoke_result_t<Pred, T &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) const {
        if (ptr_ != nullptr && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), *ptr_))) {
            return *this;
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, T &>)
    constexpr Optional inspect(F &&f) const {
        if (ptr_ != nullptr) {
            loia::invoke(loia::forward<F>(f), *ptr_);
        }
        return *this;
    }

    template <class E>
    [[nodiscard]] constexpr Expected<T &, decay_t<E>> ok_or(E &&err) const {
        using ErrT = decay_t<E>;
        if (ptr_ != nullptr) return Expected<T &, ErrT>(*ptr_);
        return Expected<T &, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) const {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (ptr_ != nullptr) return Expected<T &, ErrT>(*ptr_);
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<T &, ErrT>(unexpect);
        } else {
            return Expected<T &, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
        requires(Invocable<F, Args...> && is_lvalue_reference_v<invoke_result_t<F, Args...>>)
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : ptr_(loia::addressof(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...))) {}

    T *ptr_ = nullptr;
};

template <>
class Optional<void> {
public:
    using value_type = void;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr explicit Optional(InPlaceT) noexcept : engaged_(true) {}

    constexpr Optional(Void) noexcept : engaged_(true) {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() = default;

    constexpr Optional &operator=(NullOptT) noexcept {
        engaged_ = false;
        return *this;
    }

    constexpr Optional &operator=(Void) noexcept {
        engaged_ = true;
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return engaged_; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return engaged_; }

    constexpr void operator*() const noexcept { detail::debug_assert(engaged_); }

    constexpr void value() const noexcept {
        if (!engaged_) __builtin_trap();
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        engaged_ = false;
        return out;
    }

    constexpr void emplace() noexcept { engaged_ = true; }

    constexpr void reset() noexcept { engaged_ = false; }

    constexpr void swap(Optional &other) noexcept { loia::swap(engaged_, other.engaged_); }

    template <class F>
        requires detail::OptionalAndThenFn<F>
    [[nodiscard]] constexpr auto and_then(F &&f) const {
        using Result = remove_cvref_t<invoke_result_t<F>>;
        return engaged_ ? loia::invoke(loia::forward<F>(f)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F>
    [[nodiscard]] constexpr auto transform(F &&f) const {
        using U = remove_cv_t<invoke_result_t<F>>;
        if (!engaged_) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f));
            return Optional<void>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) const {
        return engaged_ ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred> && ConvertibleTo<invoke_result_t<Pred>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) const {
        if (engaged_ && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred)))) {
            return *this;
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F>)
    constexpr Optional inspect(F &&f) const {
        if (engaged_) {
            loia::invoke(loia::forward<F>(f));
        }
        return *this;
    }

    template <class E>
    [[nodiscard]] constexpr Expected<void, decay_t<E>> ok_or(E &&err) const {
        using ErrT = decay_t<E>;
        if (engaged_) return Expected<void, ErrT>{};
        return Expected<void, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) const {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (engaged_) return Expected<void, ErrT>{};
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<void, ErrT>(unexpect);
        } else {
            return Expected<void, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    bool engaged_ = false;
};

template <class T>
Optional(T) -> Optional<T>;

template <class T, class U>
    requires((is_void_v<T> && is_void_v<U>) || (!is_void_v<T> && !is_void_v<U> && NothrowEqComparable<T, U>) )
[[nodiscard]] constexpr bool operator==(const Optional<T> &lhs, const Optional<U> &rhs) noexcept {
    if (lhs.has_value() != rhs.has_value()) return false;
    if constexpr (is_void_v<T>) {
        return true;
    } else {
        return !lhs.has_value() ||
               static_cast<bool>(static_cast<const remove_reference_t<T> &>(*lhs) == static_cast<const remove_reference_t<U> &>(*rhs));
    }
}

template <class T>
[[nodiscard]] constexpr bool operator==(const Optional<T> &opt, NullOptT) noexcept {
    return !opt.has_value();
}

template <class T, class U>
    requires(!is_void_v<T> && !detail::is_optional_v<U> && !SameAs<U, NullOptT> && NothrowEqComparable<T, U>)
[[nodiscard]] constexpr bool operator==(const Optional<T> &opt, const U &val) noexcept {
    return opt.has_value() && static_cast<bool>(static_cast<const remove_reference_t<T> &>(*opt) == val);
}

template <class T, class U>
    requires(!is_void_v<U> && !detail::is_optional_v<T> && !SameAs<T, NullOptT> && NothrowEqComparable<T, U>)
[[nodiscard]] constexpr bool operator==(const T &val, const Optional<U> &opt) noexcept {
    return opt.has_value() && static_cast<bool>(val == static_cast<const remove_reference_t<U> &>(*opt));
}

template <class T>
constexpr void swap(Optional<T> &lhs, Optional<T> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class T>
struct IsTriviallyRelocatable<Optional<T>> : bool_constant<is_trivially_relocatable_v<T>> {};

template <class T>
struct IsTriviallyRelocatable<Optional<T &>> : true_type {};

template <>
struct IsTriviallyRelocatable<Optional<void>> : true_type {};

template <class T>
struct RawLayout<Optional<T>> {
    static constexpr bool has_bool_tag = requires { Optional<T>::kHasRawBoolTagLayout; };
    static constexpr bool has_static_offsets = has_bool_tag && __is_standard_layout(Optional<T>);

    static constexpr bool engaged_offset(usize &out_off) noexcept {
        if constexpr (!has_static_offsets) {
            return false;
        } else {
            static_assert(is_same_v<decltype(Optional<T>::engaged_), bool>, "loia::Optional<T>::engaged_ must be bool");
            constexpr usize val_off = __builtin_offsetof(Optional<T>, storage_);
            constexpr usize eng_off = __builtin_offsetof(Optional<T>, engaged_);
            if constexpr (val_off != 0) {
                return false;
            } else {
                out_off = eng_off;
                return true;
            }
        }
    }

    static constexpr bool engaged_offset(const Optional<T> &, usize &out_off) noexcept { return engaged_offset(out_off); }
};

} // namespace loia
