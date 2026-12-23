export module loia.core:vocab;

import :lang;
import :num;

// === optional ===
#if defined(_MSC_VER) && !defined(__MINGW32__)
#define LOIA_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define LOIA_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

export namespace loia {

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

    LOIA_NO_UNIQUE_ADDRESS Storage storage_{};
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

// === checked arithmetic ===
export namespace loia {

namespace detail {

template <class T>
concept CheckedInteger = Integral<T> && !SameAs<T, bool> && SameAs<T, remove_cv_t<T>>;

template <class R, class A, class B>
concept CheckedOperands = CheckedInteger<A> && CheckedInteger<B> && (CheckedInteger<R> || (SameAs<R, void> && SameAs<A, B>));

template <class R, class A>
using CheckedResult = conditional_t<SameAs<R, void>, A, R>;

} // namespace detail

// Deduce only for like operands. An explicit destination never converts either input.
template <class R = void, class A, class B>
    requires detail::CheckedOperands<R, A, B>
[[nodiscard]] constexpr auto checked_add(A a, B b) noexcept -> Optional<detail::CheckedResult<R, A>> {
    detail::CheckedResult<R, A> result;
    if (__builtin_add_overflow(a, b, &result)) return nullopt;
    return result;
}

template <class R = void, class A, class B>
    requires detail::CheckedOperands<R, A, B>
[[nodiscard]] constexpr auto checked_sub(A a, B b) noexcept -> Optional<detail::CheckedResult<R, A>> {
    detail::CheckedResult<R, A> result;
    if (__builtin_sub_overflow(a, b, &result)) return nullopt;
    return result;
}

template <class R = void, class A, class B>
    requires detail::CheckedOperands<R, A, B>
[[nodiscard]] constexpr auto checked_mul(A a, B b) noexcept -> Optional<detail::CheckedResult<R, A>> {
    detail::CheckedResult<R, A> result;
    if (__builtin_mul_overflow(a, b, &result)) return nullopt;
    return result;
}

} // namespace loia

// === span ===
export namespace loia {

inline constexpr usize dynamic_extent = static_cast<usize>(-1);

template <class T, usize Extent = dynamic_extent>
class Span;

template <class T, usize N>
struct Array;

namespace detail {

template <class T>
inline constexpr bool is_span_v = false;

template <class T, usize E>
inline constexpr bool is_span_v<Span<T, E>> = true;

template <class T>
inline constexpr bool is_span_loia_array_v = false;

template <class T, usize N>
inline constexpr bool is_span_loia_array_v<Array<T, N>> = true;

template <class From, class To>
concept SpanQualificationConvertible = is_convertible_v<From (*)[], To (*)[]>;

template <class R, class T>
concept ContiguousRangeFor =
    !is_span_v<remove_cvref_t<R>> && !is_span_loia_array_v<remove_cvref_t<R>> && !is_array_v<remove_cvref_t<R>> && requires(R &&r) {
        { r.data() };
        requires is_pointer_v<decltype(r.data())>;
        requires SpanQualificationConvertible<remove_pointer_t<decltype(r.data())>, T>;
        { r.size() } -> Integral;
    };

// Owning containers expose .clear() (Vec, SmallVec, String, std::vector, std::string) or
// .fill() (std::array); non-owning views (StrView, std::string_view, std::span) have neither.
template <class R>
concept OwningContiguousRange = requires(remove_cvref_t<R> &r) { r.clear(); } || requires(remove_cvref_t<R> &r) { r.fill(*r.data()); };

template <class T, usize Extent>
struct SpanStorage {
    T *data_ = nullptr;
    static constexpr usize size_ = Extent;

    constexpr SpanStorage() noexcept = default;

    constexpr SpanStorage(T *ptr, usize) noexcept : data_(ptr) {}
};

template <class T>
struct SpanStorage<T, dynamic_extent> {
    T *data_ = nullptr;
    usize size_ = 0;

    constexpr SpanStorage() noexcept = default;

    constexpr SpanStorage(T *ptr, usize count) noexcept : data_(ptr), size_(count) {}
};

} // namespace detail

template <class T, usize Extent>
class Span {
public:
    using element_type = T;
    using value_type = remove_cv_t<T>;
    using size_type = usize;
    using difference_type = isize;
    using pointer = T *;
    using const_pointer = const T *;
    using reference = T &;
    using const_reference = const T &;
    using iterator = T *;

    static constexpr usize extent = Extent;

    constexpr Span() noexcept
        requires(Extent == dynamic_extent || Extent == 0)
    = default;

    constexpr Span(const Span &) noexcept = default;
    constexpr Span &operator=(const Span &) noexcept = default;

    constexpr explicit(Extent != dynamic_extent) Span(T *ptr, usize count) noexcept : storage_(ptr, count) {
        if constexpr (Extent != dynamic_extent) {
            detail::debug_assert(count == Extent);
        }
    }

    constexpr explicit(Extent != dynamic_extent) Span(T *first, T *last) noexcept : storage_(first, static_cast<usize>(last - first)) {
        detail::debug_assert(first <= last);
        if constexpr (Extent != dynamic_extent) {
            detail::debug_assert(static_cast<usize>(last - first) == Extent);
        }
    }

    template <class U, usize N>
        requires((Extent == dynamic_extent || N == Extent) && detail::SpanQualificationConvertible<U, T>)
    constexpr Span([[clang::lifetimebound]] U (&arr)[N]) noexcept : storage_(arr, N) {}

    template <class U, usize N>
        requires((Extent == dynamic_extent || N == Extent) && detail::SpanQualificationConvertible<U, T>)
    constexpr Span(Array<U, N> &arr [[clang::lifetimebound]]) noexcept : storage_(arr.data(), N) {}

    template <class U, usize N>
        requires((Extent == dynamic_extent || N == Extent) && detail::SpanQualificationConvertible<const U, T>)
    constexpr Span(const Array<U, N> &arr [[clang::lifetimebound]]) noexcept : storage_(arr.data(), N) {}

    template <class U, usize E>
        requires((Extent == dynamic_extent || E == Extent || E == dynamic_extent) && detail::SpanQualificationConvertible<U, T>)
    constexpr explicit(Extent != dynamic_extent && E == dynamic_extent) Span(const Span<U, E> &other) noexcept
        : storage_(other.data(), other.size()) {
        if constexpr (Extent != dynamic_extent && E == dynamic_extent) {
            detail::debug_assert(other.size() == Extent);
        }
    }

    template <class R>
        requires(detail::ContiguousRangeFor<R, T> && detail::OwningContiguousRange<R> && (is_const_v<T> || is_lvalue_reference_v<R>) )
    constexpr explicit(Extent != dynamic_extent) Span(R &&r [[clang::lifetimebound]]) noexcept
        : storage_(r.data(), static_cast<usize>(r.size())) {
        if constexpr (Extent != dynamic_extent) {
            if constexpr (is_signed_v<remove_cvref_t<decltype(r.size())>>) {
                detail::debug_assert(r.size() >= 0 && static_cast<usize>(r.size()) == Extent);
            } else {
                detail::debug_assert(static_cast<usize>(r.size()) == Extent);
            }
        }
    }

    template <class R>
        requires(detail::ContiguousRangeFor<R, T> && !detail::OwningContiguousRange<R> && (is_const_v<T> || is_lvalue_reference_v<R>) )
    constexpr explicit(Extent != dynamic_extent) Span(R &&r) noexcept : storage_(r.data(), static_cast<usize>(r.size())) {
        if constexpr (Extent != dynamic_extent) {
            if constexpr (is_signed_v<remove_cvref_t<decltype(r.size())>>) {
                detail::debug_assert(r.size() >= 0 && static_cast<usize>(r.size()) == Extent);
            } else {
                detail::debug_assert(static_cast<usize>(r.size()) == Extent);
            }
        }
    }

    [[nodiscard]] constexpr T *data() const noexcept { return storage_.data_; }

    [[nodiscard]] constexpr usize size() const noexcept { return storage_.size_; }

    [[nodiscard]] constexpr usize size_bytes() const noexcept { return storage_.size_ * sizeof(T); }

    [[nodiscard]] constexpr bool empty() const noexcept { return storage_.size_ == 0; }

    [[nodiscard]] constexpr T *begin() const noexcept { return storage_.data_; }

    [[nodiscard]] constexpr T *end() const noexcept { return storage_.data_ + storage_.size_; }

    [[nodiscard]] constexpr T &front() const noexcept
        requires(Extent == dynamic_extent || Extent > 0)
    {
        if constexpr (Extent == dynamic_extent) {
            detail::debug_assert(storage_.size_ > 0);
        }
        return storage_.data_[0];
    }

    [[nodiscard]] constexpr T &back() const noexcept
        requires(Extent == dynamic_extent || Extent > 0)
    {
        if constexpr (Extent == dynamic_extent) {
            detail::debug_assert(storage_.size_ > 0);
        }
        return storage_.data_[storage_.size_ - 1];
    }

    [[nodiscard]] constexpr T &operator[](usize i) const noexcept {
        if constexpr (Extent == 0) {
            detail::debug_assert(false);
        } else {
            detail::debug_assert(i < storage_.size_);
        }
        return storage_.data_[i];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) const noexcept {
        if constexpr (Extent == 0) {
            return nullopt;
        } else {
            if (i >= storage_.size_) return nullopt;
            return storage_.data_[i];
        }
    }

    template <usize Count>
        requires(Extent == dynamic_extent || Count <= Extent)
    [[nodiscard]] constexpr Span<T, Count> first() const noexcept {
        if constexpr (Extent == dynamic_extent && Count > 0) {
            detail::debug_assert(Count <= storage_.size_);
        }
        return Span<T, Count>(storage_.data_, Count);
    }

    [[nodiscard]] constexpr Span<T> first(usize count) const noexcept {
        detail::debug_assert(count <= storage_.size_);
        return Span<T>(storage_.data_, count);
    }

    template <usize Count>
        requires(Extent == dynamic_extent || Count <= Extent)
    [[nodiscard]] constexpr Span<T, Count> last() const noexcept {
        if constexpr (Extent == dynamic_extent && Count > 0) {
            detail::debug_assert(Count <= storage_.size_);
        }
        return Span<T, Count>(storage_.data_ + (storage_.size_ - Count), Count);
    }

    [[nodiscard]] constexpr Span<T> last(usize count) const noexcept {
        detail::debug_assert(count <= storage_.size_);
        return Span<T>(storage_.data_ + (storage_.size_ - count), count);
    }

    template <usize Offset, usize Count = dynamic_extent>
        requires(Extent == dynamic_extent || (Offset <= Extent && (Count == dynamic_extent || Count <= Extent - Offset)))
    [[nodiscard]] constexpr auto subspan() const noexcept {
        if constexpr (Extent == dynamic_extent) {
            if constexpr (Offset > 0) detail::debug_assert(Offset <= storage_.size_);
            if constexpr (Count == dynamic_extent) {
                return Span<T>(storage_.data_ + Offset, storage_.size_ - Offset);
            } else {
                if constexpr (Count > 0) detail::debug_assert(Count <= storage_.size_ - Offset);
                return Span<T, Count>(storage_.data_ + Offset, Count);
            }
        } else {
            if constexpr (Count == dynamic_extent) {
                return Span<T, Extent - Offset>(storage_.data_ + Offset, Extent - Offset);
            } else {
                return Span<T, Count>(storage_.data_ + Offset, Count);
            }
        }
    }

    [[nodiscard]] constexpr Span<T> subspan(usize offset) const noexcept {
        detail::debug_assert(offset <= storage_.size_);
        return Span<T>(storage_.data_ + offset, storage_.size_ - offset);
    }

    [[nodiscard]] constexpr Span<T> subspan(usize offset, usize count) const noexcept {
        detail::debug_assert(offset <= storage_.size_);
        detail::debug_assert(count <= storage_.size_ - offset);
        return Span<T>(storage_.data_ + offset, count);
    }

    constexpr void swap(Span &other) noexcept {
        loia::swap(storage_.data_, other.storage_.data_);
        if constexpr (Extent == dynamic_extent) {
            loia::swap(storage_.size_, other.storage_.size_);
        }
    }

private:
    detail::SpanStorage<T, Extent> storage_{};
};

template <class T, usize N>
Span(T (&)[N]) -> Span<T, N>;

template <class T, usize N>
Span(Array<T, N> &) -> Span<T, N>;

template <class T, usize N>
Span(const Array<T, N> &) -> Span<const T, N>;

template <class T>
Span(T *, usize) -> Span<T>;

template <class T>
Span(T *, T *) -> Span<T>;

template <class R>
    requires requires(R &&r) {
        { r.data() };
        requires is_pointer_v<decltype(r.data())>;
        { r.size() } -> Integral;
    }
Span(R &&) -> Span<remove_pointer_t<decltype(declval<R &>().data())>>;

template <class T, usize E>
constexpr void swap(Span<T, E> &lhs, Span<T, E> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class T, usize E>
[[nodiscard]] auto as_bytes(Span<T, E> s) noexcept {
    constexpr usize ByteExtent = E == dynamic_extent ? dynamic_extent : E * sizeof(T);
    return Span<const u8, ByteExtent>(reinterpret_cast<const u8 *>(s.data()), s.size_bytes());
}

template <class T, usize E>
    requires(!is_const_v<T>)
[[nodiscard]] auto as_writable_bytes(Span<T, E> s) noexcept {
    constexpr usize ByteExtent = E == dynamic_extent ? dynamic_extent : E * sizeof(T);
    return Span<u8, ByteExtent>(reinterpret_cast<u8 *>(s.data()), s.size_bytes());
}

} // namespace loia

// === array ===
export namespace loia {

template <class T, usize N>
struct Array {
    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    T elems[N];

    [[nodiscard]] constexpr usize size() const noexcept { return N; }

    [[nodiscard]] constexpr bool empty() const noexcept { return false; }

    [[nodiscard]] constexpr T *data() noexcept [[clang::lifetimebound]] { return elems; }

    [[nodiscard]] constexpr const T *data() const noexcept [[clang::lifetimebound]] { return elems; }

    [[nodiscard]] constexpr T *begin() noexcept [[clang::lifetimebound]] { return elems; }

    [[nodiscard]] constexpr const T *begin() const noexcept [[clang::lifetimebound]] { return elems; }

    [[nodiscard]] constexpr T *end() noexcept [[clang::lifetimebound]] { return elems + N; }

    [[nodiscard]] constexpr const T *end() const noexcept [[clang::lifetimebound]] { return elems + N; }

    [[nodiscard]] constexpr T &front() noexcept [[clang::lifetimebound]] { return elems[0]; }

    [[nodiscard]] constexpr const T &front() const noexcept [[clang::lifetimebound]] { return elems[0]; }

    [[nodiscard]] constexpr T &back() noexcept [[clang::lifetimebound]] { return elems[N - 1]; }

    [[nodiscard]] constexpr const T &back() const noexcept [[clang::lifetimebound]] { return elems[N - 1]; }

    [[nodiscard]] constexpr T &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < N);
        return elems[i];
    }

    [[nodiscard]] constexpr const T &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < N);
        return elems[i];
    }

    [[nodiscard]] constexpr Optional<T &> get(usize i) noexcept [[clang::lifetimebound]] {
        if (i >= N) return nullopt;
        return elems[i];
    }

    [[nodiscard]] constexpr Optional<const T &> get(usize i) const noexcept [[clang::lifetimebound]] {
        if (i >= N) return nullopt;
        return elems[i];
    }

    [[nodiscard]] constexpr Span<T, N> span() noexcept [[clang::lifetimebound]] { return Span<T, N>(elems); }

    [[nodiscard]] constexpr Span<const T, N> span() const noexcept [[clang::lifetimebound]] { return Span<const T, N>(elems); }

    [[nodiscard]] constexpr Span<T, N> as_span() noexcept [[clang::lifetimebound]] { return Span<T, N>(elems); }

    [[nodiscard]] constexpr Span<const T, N> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T, N>(elems); }

    constexpr void fill(const T &val) {
        for (usize i = 0; i < N; ++i) {
            elems[i] = val;
        }
    }

    constexpr void swap(Array &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(elems[0], other.elems[0]))) {
        for (usize i = 0; i < N; ++i) {
            detail::adl_swap_impl::adl_swap(elems[i], other.elems[i]);
        }
    }

    friend constexpr bool operator==(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        for (usize i = 0; i < N; ++i) {
            if (!static_cast<bool>(lhs.elems[i] == rhs.elems[i])) return false;
        }
        return true;
    }

    friend constexpr bool operator!=(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowEqComparable<T>)
    {
        return !(lhs == rhs);
    }

    friend constexpr bool operator<(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        for (usize i = 0; i < N; ++i) {
            if (static_cast<bool>(lhs.elems[i] < rhs.elems[i])) return true;
            if (static_cast<bool>(rhs.elems[i] < lhs.elems[i])) return false;
        }
        return false;
    }

    friend constexpr bool operator<=(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return !(rhs < lhs);
    }

    friend constexpr bool operator>(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return rhs < lhs;
    }

    friend constexpr bool operator>=(const Array &lhs, const Array &rhs) noexcept
        requires(NothrowLtComparable<T>)
    {
        return !(lhs < rhs);
    }
};

template <class T>
struct Array<T, 0> {
    using value_type = T;
    using size_type = usize;
    using difference_type = isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    [[nodiscard]] constexpr usize size() const noexcept { return 0; }

    [[nodiscard]] constexpr bool empty() const noexcept { return true; }

    [[nodiscard]] constexpr T *data() noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr const T *data() const noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr T *begin() noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr const T *begin() const noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr T *end() noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr const T *end() const noexcept [[clang::lifetimebound]] { return nullptr; }

    [[nodiscard]] constexpr Optional<T &> get(usize) noexcept [[clang::lifetimebound]] { return nullopt; }

    [[nodiscard]] constexpr Optional<const T &> get(usize) const noexcept [[clang::lifetimebound]] { return nullopt; }

    [[nodiscard]] constexpr Span<T, 0> span() noexcept [[clang::lifetimebound]] { return Span<T, 0>{}; }

    [[nodiscard]] constexpr Span<const T, 0> span() const noexcept [[clang::lifetimebound]] { return Span<const T, 0>{}; }

    [[nodiscard]] constexpr Span<T, 0> as_span() noexcept [[clang::lifetimebound]] { return Span<T, 0>{}; }

    [[nodiscard]] constexpr Span<const T, 0> as_span() const noexcept [[clang::lifetimebound]] { return Span<const T, 0>{}; }

    constexpr void fill(const T &) noexcept {}

    constexpr void swap(Array &) noexcept {}

    friend constexpr bool operator==(const Array &, const Array &) noexcept
        requires(NothrowEqComparable<T>)
    {
        return true;
    }

    friend constexpr bool operator!=(const Array &, const Array &) noexcept
        requires(NothrowEqComparable<T>)
    {
        return false;
    }

    friend constexpr bool operator<(const Array &, const Array &) noexcept
        requires(NothrowLtComparable<T>)
    {
        return false;
    }

    friend constexpr bool operator<=(const Array &, const Array &) noexcept
        requires(NothrowLtComparable<T>)
    {
        return true;
    }

    friend constexpr bool operator>(const Array &, const Array &) noexcept
        requires(NothrowLtComparable<T>)
    {
        return false;
    }

    friend constexpr bool operator>=(const Array &, const Array &) noexcept
        requires(NothrowLtComparable<T>)
    {
        return true;
    }
};

template <class T, class... U>
    requires(SameAs<T, U> && ...)
Array(T, U...) -> Array<T, 1 + sizeof...(U)>;

template <class T, usize N>
constexpr void swap(Array<T, N> &lhs, Array<T, N> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class T, usize N>
struct IsTriviallyRelocatable<Array<T, N>> : bool_constant<is_trivially_relocatable_v<T>> {};

template <class T>
struct IsTriviallyRelocatable<Array<T, 0>> : true_type {};

} // namespace loia

// === str_view ===
export namespace loia {

class StrView {
public:
    using value_type = char;
    using size_type = usize;
    using difference_type = isize;
    using const_iterator = const char *;
    using iterator = const char *;

    constexpr StrView() noexcept = default;
    constexpr StrView(const StrView &) noexcept = default;
    constexpr StrView &operator=(const StrView &) noexcept = default;

    constexpr StrView(nullptr_t) = delete;

    constexpr StrView(const char *s [[clang::lifetimebound]], usize count) noexcept : data_(s), size_(count) {}

    constexpr StrView(const char *s [[clang::lifetimebound]]) noexcept : data_(s), size_(s ? cstr_len(s) : 0) {}

    // Zero-header interop with owning string/buffer types (std::string, std::vector<char>, etc.).
    template <class S>
        requires(!SameAs<remove_cvref_t<S>, StrView> && !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> &&
                 requires(const S &s) {
                     requires(SameAs<decltype(s.data()), const char *> || SameAs<decltype(s.data()), char *>);
                     { s.size() } -> Integral;
                 } && detail::OwningContiguousRange<S>)
    constexpr StrView(const S &s [[clang::lifetimebound]]) noexcept : data_(s.data()), size_(static_cast<usize>(s.size())) {}

    // Zero-header interop with non-owning views (std::string_view, Span<char>, etc.).
    template <class S>
        requires(!SameAs<remove_cvref_t<S>, StrView> && !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> &&
                 requires(const S &s) {
                     requires(SameAs<decltype(s.data()), const char *> || SameAs<decltype(s.data()), char *>);
                     { s.size() } -> Integral;
                 } && !detail::OwningContiguousRange<S>)
    constexpr StrView(const S &s) noexcept : data_(s.data()), size_(static_cast<usize>(s.size())) {}

    [[nodiscard]] constexpr const char *data() const noexcept { return data_; }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize length() const noexcept { return size_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr const char *begin() const noexcept { return data_; }

    [[nodiscard]] constexpr const char *end() const noexcept { return data_ + size_; }

    [[nodiscard]] constexpr char front() const noexcept {
        detail::debug_assert(size_ > 0);
        return data_[0];
    }

    [[nodiscard]] constexpr char back() const noexcept {
        detail::debug_assert(size_ > 0);
        return data_[size_ - 1];
    }

    [[nodiscard]] constexpr char operator[](usize i) const noexcept {
        detail::debug_assert(i < size_);
        return data_[i];
    }

    [[nodiscard]] constexpr Optional<char> get(usize i) const noexcept {
        if (i >= size_) return nullopt;
        return data_[i];
    }

    [[nodiscard]] inline Span<const u8> as_bytes() const noexcept { return Span<const u8>(reinterpret_cast<const u8 *>(data_), size_); }

    constexpr void remove_prefix(usize n) noexcept {
        if (n > size_) n = size_;
        data_ += n;
        size_ -= n;
    }

    constexpr void remove_suffix(usize n) noexcept {
        if (n > size_) n = size_;
        size_ -= n;
    }

    [[nodiscard]] constexpr StrView substr(usize pos) const noexcept {
        detail::debug_assert(pos <= size_);
        if (pos >= size_) return StrView(data_ + size_, 0);
        return StrView(data_ + pos, size_ - pos);
    }

    [[nodiscard]] constexpr StrView substr(usize pos, usize count) const noexcept {
        detail::debug_assert(pos <= size_);
        if (pos >= size_) return StrView(data_ + size_, 0);
        const usize avail = size_ - pos;
        return StrView(data_ + pos, count < avail ? count : avail);
    }

    [[nodiscard]] constexpr StrView slice(usize begin, usize end) const noexcept {
        detail::debug_assert(begin <= end && end <= size_);
        return StrView(data_ + begin, end - begin);
    }

    [[nodiscard]] constexpr Optional<StrView> strip_prefix(StrView prefix) const noexcept {
        if (!starts_with(prefix)) return nullopt;
        return StrView(data_ + prefix.size_, size_ - prefix.size_);
    }

    [[nodiscard]] constexpr Optional<StrView> strip_prefix(char c) const noexcept {
        if (!starts_with(c)) return nullopt;
        return StrView(data_ + 1, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<StrView> strip_suffix(StrView suffix) const noexcept {
        if (!ends_with(suffix)) return nullopt;
        return StrView(data_, size_ - suffix.size_);
    }

    [[nodiscard]] constexpr Optional<StrView> strip_suffix(char c) const noexcept {
        if (!ends_with(c)) return nullopt;
        return StrView(data_, size_ - 1);
    }

    [[nodiscard]] constexpr StrView trim_start() const noexcept {
        usize i = 0;
        while (i < size_ && is_ascii_space(data_[i])) ++i;
        return StrView(data_ + i, size_ - i);
    }

    [[nodiscard]] constexpr StrView trim_start(StrView chars) const noexcept { return substr(find_first_not_of(chars).value_or(size_)); }

    [[nodiscard]] constexpr StrView trim_end() const noexcept {
        usize n = size_;
        while (n > 0 && is_ascii_space(data_[n - 1])) --n;
        return StrView(data_, n);
    }

    [[nodiscard]] constexpr StrView trim_end(StrView chars) const noexcept {
        const auto last = find_last_not_of(chars);
        return StrView(data_, last ? *last + 1 : 0);
    }

    [[nodiscard]] constexpr StrView trim() const noexcept { return trim_start().trim_end(); }

    [[nodiscard]] constexpr StrView trim(StrView chars) const noexcept { return trim_start(chars).trim_end(chars); }

    [[nodiscard]] constexpr Optional<Pair<StrView, StrView>> split_once(char delim) const noexcept {
        const Optional<usize> pos = find(delim);
        if (!pos.has_value()) return nullopt;
        const usize i = *pos;
        return Pair<StrView, StrView>{StrView(data_, i), StrView(data_ + i + 1, size_ - i - 1)};
    }

    [[nodiscard]] constexpr Optional<Pair<StrView, StrView>> split_once(StrView delim) const noexcept {
        const Optional<usize> pos = find(delim);
        if (!pos.has_value()) return nullopt;
        const usize i = *pos;
        return Pair<StrView, StrView>{StrView(data_, i), StrView(data_ + i + delim.size_, size_ - i - delim.size_)};
    }

    [[nodiscard]] constexpr Optional<Pair<StrView, StrView>> rsplit_once(char delim) const noexcept {
        const Optional<usize> pos = rfind(delim);
        if (!pos.has_value()) return nullopt;
        const usize i = *pos;
        return Pair<StrView, StrView>{StrView(data_, i), StrView(data_ + i + 1, size_ - i - 1)};
    }

    [[nodiscard]] constexpr Optional<Pair<StrView, StrView>> rsplit_once(StrView delim) const noexcept {
        const Optional<usize> pos = rfind(delim);
        if (!pos.has_value()) return nullopt;
        const usize i = *pos;
        return Pair<StrView, StrView>{StrView(data_, i), StrView(data_ + i + delim.size_, size_ - i - delim.size_)};
    }

    constexpr void swap(StrView &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(size_, other.size_);
    }

    [[nodiscard]] constexpr int compare(StrView other) const noexcept {
        const usize n = size_ < other.size_ ? size_ : other.size_;
        if consteval {
            for (usize i = 0; i < n; ++i) {
                const auto a = static_cast<u8>(data_[i]);
                const auto b = static_cast<u8>(other.data_[i]);
                if (a != b) return a < b ? -1 : 1;
            }
        } else {
            if (n != 0) {
                const int order = __builtin_memcmp(data_, other.data_, n);
                if (order != 0) return order < 0 ? -1 : 1;
            }
        }
        return (size_ > other.size_) - (size_ < other.size_);
    }

    [[nodiscard]] constexpr bool starts_with(StrView prefix) const noexcept {
        if (prefix.size_ > size_) return false;
        return equal_bytes(data_, prefix.data_, prefix.size_);
    }

    [[nodiscard]] constexpr bool starts_with(char c) const noexcept { return size_ > 0 && data_[0] == c; }

    [[nodiscard]] constexpr bool ends_with(StrView suffix) const noexcept {
        if (suffix.size_ > size_) return false;
        return equal_bytes(data_ + (size_ - suffix.size_), suffix.data_, suffix.size_);
    }

    [[nodiscard]] constexpr bool ends_with(char c) const noexcept { return size_ > 0 && data_[size_ - 1] == c; }

    [[nodiscard]] constexpr bool contains(StrView sub) const noexcept { return find(sub).has_value(); }

    [[nodiscard]] constexpr bool contains(char c) const noexcept { return find(c).has_value(); }

    [[nodiscard]] constexpr Optional<usize> find(char c, usize pos = 0) const noexcept {
        if (pos >= size_) return nullopt;
        if consteval {
            for (usize i = pos; i < size_; ++i) {
                if (data_[i] == c) return i;
            }
        } else {
            const auto *hit = static_cast<const char *>(__builtin_memchr(data_ + pos, static_cast<unsigned char>(c), size_ - pos));
            if (hit) return static_cast<usize>(hit - data_);
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find(StrView needle, usize pos = 0) const noexcept {
        if (pos > size_) return nullopt;
        if (needle.size_ == 0) return pos;
        if (needle.size_ > size_ - pos) return nullopt;
        const usize limit = size_ - needle.size_;
        const char first = needle.data_[0];
        if !consteval {
            if (needle.size_ == 1) return find(first, pos);
            const usize tail = needle.size_ - 1;
            while (pos <= limit) {
                const auto *hit = static_cast<const char *>(__builtin_memchr(data_ + pos, static_cast<u8>(first), limit - pos + 1));
                if (!hit) return nullopt;
                const usize i = static_cast<usize>(hit - data_);
                if (hit[tail] == needle.data_[tail] && equal_bytes(hit + 1, needle.data_ + 1, tail - 1)) return i;
                pos = i + 1;
            }
            return nullopt;
        }
        for (usize i = pos; i <= limit; ++i) {
            if (data_[i] == first && equal_bytes(data_ + i + 1, needle.data_ + 1, needle.size_ - 1)) {
                return i;
            }
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> rfind(char c) const noexcept {
        if (size_ == 0) return nullopt;
        return rfind(c, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<usize> rfind(char c, usize pos) const noexcept {
        if (size_ == 0) return nullopt;
        usize i = pos < size_ ? pos : size_ - 1;
        for (;;) {
            if (data_[i] == c) return i;
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> rfind(StrView needle) const noexcept { return rfind(needle, size_); }

    [[nodiscard]] constexpr Optional<usize> rfind(StrView needle, usize pos) const noexcept {
        if (needle.size_ == 0) return pos < size_ ? pos : size_;
        if (needle.size_ > size_) return nullopt;
        const usize max_start = size_ - needle.size_;
        usize i = pos < max_start ? pos : max_start;
        const char first = needle.data_[0];
        for (;;) {
            if (data_[i] == first && equal_bytes(data_ + i + 1, needle.data_ + 1, needle.size_ - 1)) {
                return i;
            }
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_first_of(char c, usize pos = 0) const noexcept { return find(c, pos); }

    [[nodiscard]] constexpr Optional<usize> find_first_of(StrView chars, usize pos = 0) const noexcept {
        if (pos >= size_) return nullopt;
        if (chars.empty()) return nullopt;
        if (chars.size_ == 1) return find_first_of(chars[0], pos);
        const ByteSet set(chars);
        for (usize i = pos; i < size_; ++i) {
            if (set.contains(data_[i])) return i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_last_of(char c) const noexcept { return rfind(c); }

    [[nodiscard]] constexpr Optional<usize> find_last_of(char c, usize pos) const noexcept { return rfind(c, pos); }

    [[nodiscard]] constexpr Optional<usize> find_last_of(StrView chars) const noexcept {
        if (size_ == 0 || chars.size_ == 0) return nullopt;
        return find_last_of(chars, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<usize> find_last_of(StrView chars, usize pos) const noexcept {
        if (size_ == 0) return nullopt;
        if (chars.empty()) return nullopt;
        if (chars.size_ == 1) return find_last_of(chars[0], pos);
        const ByteSet set(chars);
        usize i = pos < size_ ? pos : size_ - 1;
        for (;;) {
            if (set.contains(data_[i])) return i;
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_first_not_of(char c, usize pos = 0) const noexcept {
        for (usize i = pos; i < size_; ++i) {
            if (data_[i] != c) return i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_first_not_of(StrView chars, usize pos = 0) const noexcept {
        if (pos >= size_) return nullopt;
        if (chars.empty()) return pos;
        if (chars.size_ == 1) return find_first_not_of(chars[0], pos);
        const ByteSet set(chars);
        for (usize i = pos; i < size_; ++i) {
            if (!set.contains(data_[i])) return i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_last_not_of(char c) const noexcept {
        if (size_ == 0) return nullopt;
        return find_last_not_of(c, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<usize> find_last_not_of(char c, usize pos) const noexcept {
        if (size_ == 0) return nullopt;
        usize i = pos < size_ ? pos : size_ - 1;
        for (;;) {
            if (data_[i] != c) return i;
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_last_not_of(StrView chars) const noexcept {
        if (size_ == 0) return nullopt;
        return find_last_not_of(chars, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<usize> find_last_not_of(StrView chars, usize pos) const noexcept {
        if (size_ == 0) return nullopt;
        if (chars.empty()) return pos < size_ ? pos : size_ - 1;
        if (chars.size_ == 1) return find_last_not_of(chars[0], pos);
        const ByteSet set(chars);
        usize i = pos < size_ ? pos : size_ - 1;
        for (;;) {
            if (!set.contains(data_[i])) return i;
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr u64 hash() const noexcept {
        u64 h = 14695981039346656037ULL;
        for (usize i = 0; i < size_; ++i) {
            h ^= static_cast<u8>(data_[i]);
            h *= 1099511628211ULL;
        }
        return h;
    }

    friend constexpr bool operator==(StrView lhs, StrView rhs) noexcept {
        return lhs.size_ == rhs.size_ && equal_bytes(lhs.data_, rhs.data_, lhs.size_);
    }

    friend constexpr bool operator!=(StrView lhs, StrView rhs) noexcept { return !(lhs == rhs); }

    friend constexpr bool operator<(StrView lhs, StrView rhs) noexcept { return lhs.compare(rhs) < 0; }

    friend constexpr bool operator<=(StrView lhs, StrView rhs) noexcept { return lhs.compare(rhs) <= 0; }

    friend constexpr bool operator>(StrView lhs, StrView rhs) noexcept { return lhs.compare(rhs) > 0; }

    friend constexpr bool operator>=(StrView lhs, StrView rhs) noexcept { return lhs.compare(rhs) >= 0; }

private:
    struct ByteSet {
        u64 words[4]{};

        constexpr explicit ByteSet(StrView chars) noexcept {
            for (char ch : chars) {
                const u8 b = static_cast<u8>(ch);
                words[b >> 6] |= u64{1} << (b & 63);
            }
        }

        constexpr bool contains(char ch) const noexcept {
            const u8 b = static_cast<u8>(ch);
            return (words[b >> 6] & (u64{1} << (b & 63))) != 0;
        }
    };

    static constexpr bool is_ascii_space(char c) noexcept {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
    }

    static constexpr usize cstr_len(const char *s) noexcept {
        if consteval {
            usize n = 0;
            while (s[n] != '\0') ++n;
            return n;
        } else {
            return __builtin_strlen(s);
        }
    }

    static constexpr bool equal_bytes(const char *a, const char *b, usize n) noexcept {
        if (n == 0) return true;
        if consteval {
            for (usize i = 0; i < n; ++i) {
                if (a[i] != b[i]) return false;
            }
            return true;
        } else {
            return __builtin_memcmp(a, b, n) == 0;
        }
    }

    const char *data_ = nullptr;
    usize size_ = 0;
};

constexpr void swap(StrView &lhs, StrView &rhs) noexcept { lhs.swap(rhs); }

[[nodiscard]] constexpr u64 fnv1a_64(StrView s) noexcept { return s.hash(); }

} // namespace loia

// === bitset ===
export namespace loia {

template <usize N>
struct BitSet {
    constexpr BitSet() noexcept = default;

    [[nodiscard]] static constexpr usize size() noexcept { return N; }

    [[nodiscard]] constexpr bool test(usize i) const noexcept {
        detail::debug_assert(i < N);
        return (words_[i / 64] & (u64{1} << (i % 64))) != 0;
    }

    [[nodiscard]] constexpr bool operator[](usize i) const noexcept { return test(i); }

    constexpr BitSet &set(usize i, bool v = true) noexcept {
        detail::debug_assert(i < N);
        const u64 mask = u64{1} << (i % 64);
        if (v)
            words_[i / 64] |= mask;
        else
            words_[i / 64] &= ~mask;
        return *this;
    }

    constexpr BitSet &set() noexcept {
        for (auto &word : words_) word = ~u64{0};
        words_[kWordCount - 1] = kLastMask;
        return *this;
    }

    constexpr BitSet &reset(usize i) noexcept { return set(i, false); }

    constexpr BitSet &reset() noexcept {
        for (auto &word : words_) word = 0;
        return *this;
    }

    constexpr BitSet &flip(usize i) noexcept {
        detail::debug_assert(i < N);
        words_[i / 64] ^= u64{1} << (i % 64);
        return *this;
    }

    constexpr BitSet &flip() noexcept {
        for (auto &word : words_) word = ~word;
        words_[kWordCount - 1] &= kLastMask;
        return *this;
    }

    [[nodiscard]] constexpr bool all() const noexcept {
        for (usize i = 0; i < kWordCount - 1; ++i) {
            if (words_[i] != ~u64{0}) return false;
        }
        return words_[kWordCount - 1] == kLastMask;
    }

    [[nodiscard]] constexpr bool any() const noexcept {
        for (u64 word : words_) {
            if (word != 0) return true;
        }
        return false;
    }

    [[nodiscard]] constexpr bool none() const noexcept { return !any(); }

    [[nodiscard]] constexpr usize count() const noexcept {
        usize result = 0;
        for (u64 word : words_) result += static_cast<usize>(loia::popcount(word));
        return result;
    }

    [[nodiscard]] constexpr Optional<usize> find_first() const noexcept { return find_from(0); }

    [[nodiscard]] constexpr Optional<usize> find_next(usize pos) const noexcept {
        if (N == 0 || pos >= N - 1) return {};
        return find_from(pos + 1);
    }

    constexpr BitSet &operator&=(const BitSet &other) noexcept {
        for (usize i = 0; i < kWordCount; ++i) words_[i] &= other.words_[i];
        return *this;
    }

    constexpr BitSet &operator|=(const BitSet &other) noexcept {
        for (usize i = 0; i < kWordCount; ++i) words_[i] |= other.words_[i];
        return *this;
    }

    constexpr BitSet &operator^=(const BitSet &other) noexcept {
        for (usize i = 0; i < kWordCount; ++i) words_[i] ^= other.words_[i];
        return *this;
    }

    [[nodiscard]] constexpr BitSet operator~() const noexcept {
        BitSet result = *this;
        result.flip();
        return result;
    }

    [[nodiscard]] friend constexpr BitSet operator&(BitSet lhs, const BitSet &rhs) noexcept {
        lhs &= rhs;
        return lhs;
    }

    [[nodiscard]] friend constexpr BitSet operator|(BitSet lhs, const BitSet &rhs) noexcept {
        lhs |= rhs;
        return lhs;
    }

    [[nodiscard]] friend constexpr BitSet operator^(BitSet lhs, const BitSet &rhs) noexcept {
        lhs ^= rhs;
        return lhs;
    }

    [[nodiscard]] friend constexpr bool operator==(const BitSet &, const BitSet &) noexcept = default;

    [[nodiscard]] friend constexpr bool operator!=(const BitSet &, const BitSet &) noexcept = default;

private:
    static constexpr usize kWordCount = N == 0 ? 1 : 1 + (N - 1) / 64;
    static constexpr u64 kLastMask = N == 0 ? 0 : ~u64{0} >> (63 - (N - 1) % 64);
    u64 words_[kWordCount]{};

    [[nodiscard]] constexpr Optional<usize> find_from(usize pos) const noexcept {
        usize i = pos / 64;
        u64 word = words_[i] & (~u64{0} << (pos % 64));
        while (word == 0) {
            if (++i == kWordCount) return {};
            word = words_[i];
        }
        return 64 * i + static_cast<usize>(loia::countr_zero(word));
    }
};

template <usize N>
struct IsTriviallyRelocatable<BitSet<N>> : true_type {};

} // namespace loia

// === panic ===
export namespace loia {

[[noreturn]] void panic(StrView msg, SourceLocation loc = SourceLocation::current()) noexcept;
[[noreturn]] void abort(StrView msg = {}, SourceLocation loc = SourceLocation::current()) noexcept;

inline void check(bool cond, StrView msg = "check failed", SourceLocation loc = SourceLocation::current()) noexcept {
    if (!cond) [[unlikely]]
        panic(msg, loc);
}

} // namespace loia

#undef LOIA_NO_UNIQUE_ADDRESS
