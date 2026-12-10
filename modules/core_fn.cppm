export module loia.core:fn;

import :lang;
import :vocab;

// === fn ===
export namespace loia {

template <auto V>
struct NontypeT {
    explicit constexpr NontypeT() = default;
};

template <auto V>
inline constexpr NontypeT<V> nontype{};

template <class Sig>
struct FnRef;

namespace detail {

template <class T>
inline constexpr bool is_fn_ref_v = false;

template <class S>
inline constexpr bool is_fn_ref_v<FnRef<S>> = true;

template <class T>
inline constexpr bool is_nontype_v = false;

template <auto V>
inline constexpr bool is_nontype_v<NontypeT<V>> = true;

template <class F>
inline constexpr bool is_non_borrowing_fn_ref_target_v =
    is_fn_ref_v<remove_cvref_t<F>> || RefWrapper<F> || is_function_v<remove_reference_t<F>> ||
    (is_pointer_v<decay_t<F>> && is_function_v<remove_pointer_t<decay_t<F>>>);

template <class R, class Sig>
inline constexpr bool is_safe_fn_ref_fallback_v =
    is_convertible_v<R, FnRef<Sig>> && (is_fn_ref_v<remove_cvref_t<R>> || is_lvalue_reference_v<R> ||
                                        (is_pointer_v<remove_cvref_t<R>> && is_function_v<remove_pointer_t<remove_cvref_t<R>>>) );

template <class F>
concept NullableCallable = is_pointer_v<remove_cvref_t<F>> || is_member_pointer_v<remove_cvref_t<F>> ||
                           requires { typename remove_cvref_t<F>::is_nullable_callable; };

template <class R, class F, class... Args>
consteval bool valid_callable_return() {
    if constexpr (is_void_v<R>) {
        return true;
    } else {
        using Result = invoke_result_t<F, Args...>;
        return !reference_converts_from_temporary_v<R, Result>;
    }
}

union FnRefStorage {
    void *obj = nullptr;
    void (*fn)();
};

template <class R, class F, class... Args>
constexpr R invoke_r_or_void(F &&fn, Args &&...args) {
    if constexpr (is_void_v<R>) {
        loia::invoke(loia::forward<F>(fn), loia::forward<Args>(args)...);
    } else {
        return loia::invoke(loia::forward<F>(fn), loia::forward<Args>(args)...);
    }
}

template <class R, bool IsConst, bool IsNoexcept, class... Args>
struct FnRefBase {
    template <class S>
    friend struct loia::FnRef;
    template <class U>
    friend class loia::Optional;

    using InvokeFn = R (*)(FnRefStorage, Args &&...) noexcept(IsNoexcept);

    constexpr R operator()(Args... args) const noexcept(IsNoexcept) {
        loia::detail::debug_assert(invoke_ != nullptr);
        return invoke_(storage_, loia::forward<Args>(args)...);
    }

    constexpr void swap(FnRefBase &other) noexcept {
        loia::swap(storage_, other.storage_);
        loia::swap(invoke_, other.invoke_);
    }

protected:
    struct NicheEmptyTag {};

    FnRefStorage storage_{};
    InvokeFn invoke_ = nullptr;

    constexpr FnRefBase() noexcept = default;

    constexpr explicit FnRefBase(NicheEmptyTag) noexcept : storage_{}, invoke_(nullptr) {}

    template <class F>
    static consteval bool valid_target() {
        using Raw = remove_reference_t<F>;
        using Decayed = decay_t<F>;
        if constexpr (is_fn_ref_v<remove_cvref_t<F>> || is_volatile_v<Raw> || is_member_pointer_v<Decayed>) {
            return false;
        } else if constexpr (RefWrapper<F>) {
            return valid_target<typename remove_cvref_t<F>::type &>();
        } else if constexpr (is_function_v<Raw> || (is_pointer_v<Decayed> && is_function_v<remove_pointer_t<Decayed>>) ) {
            constexpr bool invocable = IsNoexcept ? is_nothrow_invocable_r_v<R, Decayed, Args...> : is_invocable_r_v<R, Decayed, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, Decayed, Args...>();
            }
        } else {
            using Target = conditional_t<IsConst, const remove_const_t<Raw>, Raw>;
            constexpr bool invocable = IsNoexcept ? is_nothrow_invocable_r_v<R, Target &, Args...> : is_invocable_r_v<R, Target &, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, Target &, Args...>();
            }
        }
    }

    template <auto V>
    static consteval bool valid_nontype_unbound() {
        using F = decltype(V);
        if constexpr (is_pointer_v<F> || is_member_pointer_v<F>) {
            if constexpr (V == nullptr) {
                return false;
            }
        }
        constexpr bool invocable = IsNoexcept ? is_nothrow_invocable_r_v<R, F, Args...> : is_invocable_r_v<R, F, Args...>;
        if constexpr (!invocable) {
            return false;
        } else {
            return valid_callable_return<R, F, Args...>();
        }
    }

    template <auto V, class T>
    static consteval bool valid_nontype_bound() {
        using F = decltype(V);
        using Raw = remove_reference_t<T>;
        if constexpr (is_pointer_v<F> || is_member_pointer_v<F>) {
            if constexpr (V == nullptr) {
                return false;
            }
        }
        if constexpr (is_volatile_v<Raw>) {
            return false;
        } else {
            using Target = conditional_t<IsConst, const remove_const_t<Raw>, Raw>;
            constexpr bool invocable =
                IsNoexcept ? is_nothrow_invocable_r_v<R, F, Target &, Args...> : is_invocable_r_v<R, F, Target &, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, F, Target &, Args...>();
            }
        }
    }

    template <auto V, class T>
    static consteval bool valid_nontype_bound_ptr() {
        using F = decltype(V);
        if constexpr (is_pointer_v<F> || is_member_pointer_v<F>) {
            if constexpr (V == nullptr) {
                return false;
            }
        }
        if constexpr (is_volatile_v<T>) {
            return false;
        } else {
            using Target = conditional_t<IsConst, const remove_const_t<T>, T>;
            constexpr bool invocable =
                IsNoexcept ? is_nothrow_invocable_r_v<R, F, Target *, Args...> : is_invocable_r_v<R, F, Target *, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, F, Target *, Args...>();
            }
        }
    }

    template <class F>
    void bind(F &&fn) noexcept {
        using Raw = remove_reference_t<F>;
        using Decayed = decay_t<F>;

        if constexpr (RefWrapper<F>) {
            bind(fn.get());
        } else if constexpr (is_function_v<Raw>) {
            using FnPtr = Raw *;
            storage_.fn = reinterpret_cast<void (*)()>(&fn);
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(reinterpret_cast<FnPtr>(s.fn), loia::forward<Args>(args)...);
            };
        } else if constexpr (is_pointer_v<Decayed> && is_function_v<remove_pointer_t<Decayed>>) {
            detail::debug_assert(fn != nullptr);
            storage_.fn = reinterpret_cast<void (*)()>(fn);
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(reinterpret_cast<Decayed>(s.fn), loia::forward<Args>(args)...);
            };
        } else {
            if constexpr (NullableCallable<F>) {
                detail::debug_assert(static_cast<bool>(fn));
            }
            using Target = conditional_t<IsConst, const remove_const_t<Raw>, Raw>;
            storage_.obj = const_cast<void *>(static_cast<const void *>(loia::addressof(fn)));
            invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
                return detail::invoke_r_or_void<R>(*static_cast<Target *>(s.obj), loia::forward<Args>(args)...);
            };
        }
    }

    template <auto V>
    constexpr void bind_nontype() noexcept {
        storage_.obj = nullptr;
        invoke_ = [](FnRefStorage, Args &&...args) noexcept(IsNoexcept) -> R {
            return detail::invoke_r_or_void<R>(V, loia::forward<Args>(args)...);
        };
    }

    template <auto V, class T>
    void bind_nontype_obj(T &&obj) noexcept {
        using Target = conditional_t<IsConst, const remove_const_t<remove_reference_t<T>>, remove_reference_t<T>>;
        storage_.obj = const_cast<void *>(static_cast<const void *>(loia::addressof(obj)));
        invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
            return detail::invoke_r_or_void<R>(V, *static_cast<Target *>(s.obj), loia::forward<Args>(args)...);
        };
    }

    template <auto V, class T>
    void bind_nontype_ptr(T *obj) noexcept {
        if constexpr (is_member_pointer_v<decltype(V)>) {
            detail::debug_assert(obj != nullptr);
        }
        using Target = conditional_t<IsConst, const remove_const_t<T>, T>;
        storage_.obj = const_cast<void *>(static_cast<const void *>(obj));
        invoke_ = [](FnRefStorage s, Args &&...args) noexcept(IsNoexcept) -> R {
            return detail::invoke_r_or_void<R>(V, static_cast<Target *>(s.obj), loia::forward<Args>(args)...);
        };
    }
};

} // namespace detail

// Non-null, non-owning, 16-byte, trivially copyable callable view (C++26 std::function_ref semantics).
template <class Sig>
struct FnRef;

template <class R, class... Args>
struct FnRef<R(Args...)> : detail::FnRefBase<R, false, false, Args...> {
    template <class S>
    friend struct FnRef;
    template <class U>
    friend class Optional;

    using Base = detail::FnRefBase<R, false, false, Args...>;
    using Base::operator();
    using Base::swap;

    FnRef() = delete;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef>)
    FnRef &operator=(F &&) = delete;

    // Direct rebind from stricter-qualified FnRef specializations without wrapping.
    constexpr FnRef(const FnRef<R(Args...) const> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    constexpr FnRef(const FnRef<R(Args...) noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    constexpr FnRef(const FnRef<R(Args...) const noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn [[clang::lifetimebound]]) noexcept {
        this->bind(loia::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj [[clang::lifetimebound]]) noexcept {
        this->template bind_nontype_obj<V>(loia::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }

private:
    using NicheEmptyTag = typename Base::NicheEmptyTag;

    constexpr explicit FnRef(NicheEmptyTag tag) noexcept : Base(tag) {}
};

template <class R, class... Args>
struct FnRef<R(Args...) const> : detail::FnRefBase<R, true, false, Args...> {
    template <class S>
    friend struct FnRef;
    template <class U>
    friend class Optional;

    using Base = detail::FnRefBase<R, true, false, Args...>;
    using Base::operator();
    using Base::swap;

    FnRef() = delete;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef>)
    FnRef &operator=(F &&) = delete;

    constexpr FnRef(const FnRef<R(Args...) const noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn [[clang::lifetimebound]]) noexcept {
        this->bind(loia::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj [[clang::lifetimebound]]) noexcept {
        this->template bind_nontype_obj<V>(loia::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }

private:
    using NicheEmptyTag = typename Base::NicheEmptyTag;

    constexpr explicit FnRef(NicheEmptyTag tag) noexcept : Base(tag) {}
};

template <class R, class... Args>
struct FnRef<R(Args...) noexcept> : detail::FnRefBase<R, false, true, Args...> {
    template <class S>
    friend struct FnRef;
    template <class U>
    friend class Optional;

    using Base = detail::FnRefBase<R, false, true, Args...>;
    using Base::operator();
    using Base::swap;

    FnRef() = delete;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef>)
    FnRef &operator=(F &&) = delete;

    constexpr FnRef(const FnRef<R(Args...) const noexcept> &other) noexcept {
        this->storage_ = other.storage_;
        this->invoke_ = other.invoke_;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn [[clang::lifetimebound]]) noexcept {
        this->bind(loia::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj [[clang::lifetimebound]]) noexcept {
        this->template bind_nontype_obj<V>(loia::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }

private:
    using NicheEmptyTag = typename Base::NicheEmptyTag;

    constexpr explicit FnRef(NicheEmptyTag tag) noexcept : Base(tag) {}
};

template <class R, class... Args>
struct FnRef<R(Args...) const noexcept> : detail::FnRefBase<R, true, true, Args...> {
    template <class S>
    friend struct FnRef;
    template <class U>
    friend class Optional;

    using Base = detail::FnRefBase<R, true, true, Args...>;
    using Base::operator();
    using Base::swap;

    FnRef() = delete;
    constexpr FnRef(const FnRef &) noexcept = default;
    constexpr FnRef &operator=(const FnRef &) noexcept = default;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef>)
    FnRef &operator=(F &&) = delete;

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn) noexcept {
        this->bind(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, FnRef> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && Base::template valid_target<F>())
    FnRef(F &&fn [[clang::lifetimebound]]) noexcept {
        this->bind(loia::forward<F>(fn));
    }

    template <auto V>
        requires(Base::template valid_nontype_unbound<V>())
    constexpr FnRef(NontypeT<V>) noexcept {
        this->template bind_nontype<V>();
    }

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && Base::template valid_nontype_bound<V, T>())
    FnRef(NontypeT<V>, T &&obj [[clang::lifetimebound]]) noexcept {
        this->template bind_nontype_obj<V>(loia::forward<T>(obj));
    }

    template <auto V, class T>
        requires(Base::template valid_nontype_bound_ptr<V, T>())
    FnRef(NontypeT<V>, T *obj) noexcept {
        this->template bind_nontype_ptr<V>(obj);
    }

private:
    using NicheEmptyTag = typename Base::NicheEmptyTag;

    constexpr explicit FnRef(NicheEmptyTag tag) noexcept : Base(tag) {}
};

template <class Sig>
constexpr void swap(FnRef<Sig> &lhs, FnRef<Sig> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class Sig>
struct IsTriviallyRelocatable<FnRef<Sig>> : true_type {};

// Niche-optimized Optional<FnRef<Sig>> reusing invoke_ == nullptr (sizeof == 2 * sizeof(void *)).
template <class Sig>
class Optional<FnRef<Sig>> {
    template <class U>
    friend class Optional;

public:
    using value_type = FnRef<Sig>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() = default;

    constexpr Optional(FnRef<Sig> fn) noexcept : fn_(fn) {}

    template <class OtherSig>
        requires(!SameAs<OtherSig, Sig> && is_convertible_v<FnRef<OtherSig>, FnRef<Sig>>)
    constexpr Optional(const Optional<FnRef<OtherSig>> &other) noexcept : fn_(typename FnRef<Sig>::NicheEmptyTag{}) {
        if (other.has_value()) {
            fn_ = FnRef<Sig>(*other);
        }
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, Optional> && !detail::is_optional_v<remove_cvref_t<F>> &&
                 !SameAs<remove_cvref_t<F>, NullOptT> && !SameAs<remove_cvref_t<F>, nullptr_t> && !SameAs<remove_cvref_t<F>, InPlaceT> &&
                 !detail::is_nontype_v<remove_cvref_t<F>> && !SameAs<remove_cvref_t<F>, FnRef<Sig>> &&
                 detail::is_non_borrowing_fn_ref_target_v<F> && is_constructible_v<FnRef<Sig>, F>)
    constexpr Optional(F &&fn) noexcept : fn_(loia::forward<F>(fn)) {}

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, Optional> && !detail::is_optional_v<remove_cvref_t<F>> &&
                 !SameAs<remove_cvref_t<F>, NullOptT> && !SameAs<remove_cvref_t<F>, nullptr_t> && !SameAs<remove_cvref_t<F>, InPlaceT> &&
                 !detail::is_nontype_v<remove_cvref_t<F>> && !SameAs<remove_cvref_t<F>, FnRef<Sig>> &&
                 !detail::is_non_borrowing_fn_ref_target_v<F> && is_constructible_v<FnRef<Sig>, F>)
    Optional(F &&fn [[clang::lifetimebound]]) noexcept : fn_(loia::forward<F>(fn)) {}

    template <auto V>
        requires(is_constructible_v<FnRef<Sig>, NontypeT<V>>)
    constexpr Optional(NontypeT<V> tag) noexcept : fn_(tag) {}

    template <auto V, class T>
        requires(!is_pointer_v<remove_cvref_t<T>> && is_constructible_v<FnRef<Sig>, NontypeT<V>, T>)
    Optional(NontypeT<V> tag, T &&obj [[clang::lifetimebound]]) noexcept : fn_(tag, loia::forward<T>(obj)) {}

    template <auto V, class T>
        requires(is_constructible_v<FnRef<Sig>, NontypeT<V>, T *>)
    Optional(NontypeT<V> tag, T *obj) noexcept : fn_(tag, obj) {}

    template <class... Args>
        requires(is_constructible_v<FnRef<Sig>, Args...>)
    constexpr explicit Optional(InPlaceT, Args &&...args) noexcept : fn_(loia::forward<Args>(args)...) {}

    constexpr Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    constexpr Optional &operator=(FnRef<Sig> fn) noexcept {
        fn_ = fn;
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return fn_.invoke_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return fn_.invoke_ != nullptr; }

    [[nodiscard]] constexpr FnRef<Sig> *operator->() noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return loia::addressof(fn_);
    }

    [[nodiscard]] constexpr const FnRef<Sig> *operator->() const noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return loia::addressof(fn_);
    }

    [[nodiscard]] constexpr FnRef<Sig> &operator*() & noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return fn_;
    }

    [[nodiscard]] constexpr const FnRef<Sig> &operator*() const & noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return fn_;
    }

    [[nodiscard]] constexpr FnRef<Sig> &&operator*() && noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return loia::move(fn_);
    }

    [[nodiscard]] constexpr const FnRef<Sig> &&operator*() const && noexcept {
        detail::debug_assert(fn_.invoke_ != nullptr);
        return loia::move(fn_);
    }

    [[nodiscard]] constexpr FnRef<Sig> &value() & noexcept {
        if (fn_.invoke_ == nullptr) __builtin_trap();
        return fn_;
    }

    [[nodiscard]] constexpr const FnRef<Sig> &value() const & noexcept {
        if (fn_.invoke_ == nullptr) __builtin_trap();
        return fn_;
    }

    [[nodiscard]] constexpr FnRef<Sig> &&value() && noexcept {
        if (fn_.invoke_ == nullptr) __builtin_trap();
        return loia::move(fn_);
    }

    [[nodiscard]] constexpr const FnRef<Sig> &&value() const && noexcept {
        if (fn_.invoke_ == nullptr) __builtin_trap();
        return loia::move(fn_);
    }

    template <class U>
        requires(detail::is_safe_fn_ref_fallback_v<U &&, Sig>)
    [[nodiscard]] constexpr FnRef<Sig> value_or(U &&default_val) const {
        return has_value() ? fn_ : static_cast<FnRef<Sig>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && detail::is_safe_fn_ref_fallback_v<invoke_result_t<F>, Sig>)
    [[nodiscard]] constexpr FnRef<Sig> value_or_else(F &&f) const {
        return has_value() ? fn_ : static_cast<FnRef<Sig>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        reset();
        return out;
    }

    template <class... Args>
        requires(is_constructible_v<FnRef<Sig>, Args...>)
    constexpr FnRef<Sig> &emplace(Args &&...args) noexcept {
        fn_ = FnRef<Sig>(loia::forward<Args>(args)...);
        return fn_;
    }

    constexpr void reset() noexcept {
        fn_.storage_.obj = nullptr;
        fn_.invoke_ = nullptr;
    }

    constexpr void swap(Optional &other) noexcept { fn_.swap(other.fn_); }

    [[nodiscard]] constexpr Optional<FnRef<Sig> &> as_ref() & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<FnRef<Sig> &>(fn_) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const FnRef<Sig> &> as_ref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const FnRef<Sig> &>(fn_) : nullopt;
    }

    Optional<FnRef<Sig> &> as_ref() && = delete;
    Optional<const FnRef<Sig> &> as_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const FnRef<Sig> &> as_cref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const FnRef<Sig> &>(fn_) : nullopt;
    }

    Optional<const FnRef<Sig> &> as_cref() const && = delete;

    template <class F>
        requires detail::OptionalAndThenFn<F, FnRef<Sig> &>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, FnRef<Sig> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), fn_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const FnRef<Sig> &>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const FnRef<Sig> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), fn_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, FnRef<Sig> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, FnRef<Sig> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(fn_)) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const FnRef<Sig> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const FnRef<Sig> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(fn_)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, FnRef<Sig> &>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, FnRef<Sig> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), fn_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), fn_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const FnRef<Sig> &>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const FnRef<Sig> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), fn_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), fn_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, FnRef<Sig> &&>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, FnRef<Sig> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(fn_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(fn_));
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const FnRef<Sig> &&>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const FnRef<Sig> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(fn_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(fn_));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) const & {
        return has_value() ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const FnRef<Sig> &> && ConvertibleTo<invoke_result_t<Pred, const FnRef<Sig> &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) const {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), fn_))) {
            return *this;
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, FnRef<Sig> &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), fn_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const FnRef<Sig> &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), fn_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const FnRef<Sig> &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const FnRef<Sig> &>(fn_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const FnRef<Sig> &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const FnRef<Sig> &>(fn_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] constexpr Expected<FnRef<Sig>, decay_t<E>> ok_or(E &&err) const {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<FnRef<Sig>, ErrT>(in_place, fn_);
        return Expected<FnRef<Sig>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) const {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<FnRef<Sig>, ErrT>(in_place, fn_);
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<FnRef<Sig>, ErrT>(unexpect);
        } else {
            return Expected<FnRef<Sig>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : fn_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    FnRef<Sig> fn_{typename FnRef<Sig>::NicheEmptyTag{}};
};

template <class Sig>
struct IsTriviallyRelocatable<Optional<FnRef<Sig>>> : true_type {};

} // namespace loia

// === effect ===
export namespace loia {

enum class UnhandledEffect : u8 {
    Trap,
};

// Reply types for EffectTag: unqualified void or a single nothrow-move-constructible
// Optional-compatible object type (reference replies, const void, Never, InPlaceT, and
// NullOptT are forbidden).
template <class R>
concept ValidEffectReply =
    SameAs<R, void> || (SingleObjectType<R> && !is_never_v<R> && !SameAs<remove_cv_t<R>, InPlaceT> && !SameAs<remove_cv_t<R>, NullOptT> &&
                        NothrowMoveOrImmovable<R> && is_nothrow_move_constructible_v<R> && requires { typename Optional<R>; });

// An EffectTag defines a typed Request -> Reply tail-resumptive effect.
template <class Tag>
concept EffectTag = requires {
    typename Tag::Request;
    typename Tag::Reply;
} && (SameAs<typename Tag::Request, void> || SingleObjectType<typename Tag::Request>) && ValidEffectReply<typename Tag::Reply>;

// TLS state separating the strict LIFO installed-scope stack from the active dispatch
// cursor and active dispatch-frame restore chain. This guarantees:
// 1. Out-of-order destruction (including destroying an outer scope from an inner handler)
//    always panics in both debug and release builds.
// 2. Valid LIFO destruction of an inner-installed scope during outer.perform() updates
//    any saved dispatch cursors so restoration can never dangle.
// 3. A scope installed during a handler that survives the handler's return remains active
//    and splices cleanly above the restored cursor.
struct EffectSlotState {
    void *installed = nullptr;
    void *dispatch = nullptr;
    void *frames = nullptr;
};

// Cross-module TLS customization point. Primary template uses a zero-initialized
// constinit thread_local EffectSlotState for single-image / static-link tags. Cross-DLL
// or hidden-visibility DSO tags may specialize loia::EffectSlot<Tag> to return an
// exported EffectSlotState &.
template <class Tag>
struct EffectSlot {
    static EffectSlotState &state() noexcept {
        static constinit thread_local EffectSlotState slot{};
        return slot;
    }
};

template <EffectTag Tag>
class Outer;

namespace detail {

union EffectCtx {
    void *obj = nullptr;
    void (*fn)();
};

template <class Tag, bool VoidReq = is_void_v<typename Tag::Request>>
struct EffectFnTraits {
    using Request = typename Tag::Request;
    using Reply = typename Tag::Reply;
    using ReqParam = const Request &;
    using InvokeFn = Reply (*)(EffectCtx, const Request &, const Outer<Tag> &) noexcept;
    using FullFnPtr = Reply (*)(const Request &, const Outer<Tag> &) noexcept;
    using SimpleFnPtr = Reply (*)(const Request &) noexcept;
};

template <class Tag>
struct EffectFnTraits<Tag, true> {
    using Request = void;
    using Reply = typename Tag::Reply;
    using ReqParam = Void;
    using InvokeFn = Reply (*)(EffectCtx, const Outer<Tag> &) noexcept;
    using FullFnPtr = Reply (*)(const Outer<Tag> &) noexcept;
    using SimpleFnPtr = Reply (*)() noexcept;
};

template <class Tag>
struct EffectNode {
    using InvokeFn = typename EffectFnTraits<Tag>::InvokeFn;

    EffectNode *prev_installed = nullptr;
    EffectNode *prev_dispatch = nullptr;
    EffectCtx ctx{};
    InvokeFn invoke = nullptr;
    usize dispatch_depth = 0;
};

template <class Tag>
struct EffectDispatchFrame {
    EffectDispatchFrame *prev_frame = nullptr;
    EffectNode<Tag> *saved_dispatch = nullptr;
};

template <class R, class F, class... Args>
consteval bool valid_effect_callable() noexcept {
    if constexpr (!is_nothrow_invocable_r_v<R, F, Args...>) {
        return false;
    } else if constexpr (is_void_v<R>) {
        return true;
    } else {
        return !reference_converts_from_temporary_v<R, invoke_result_t<F, Args...>>;
    }
}

template <class Tag, class F>
consteval bool effect_handler_takes_outer() noexcept {
    using Req = typename Tag::Request;
    using Rep = typename Tag::Reply;
    if constexpr (is_void_v<Req>) {
        return valid_effect_callable<Rep, F, const Outer<Tag> &>();
    } else {
        return valid_effect_callable<Rep, F, const Req &, const Outer<Tag> &>();
    }
}

template <class Tag, class F>
consteval bool effect_handler_no_outer() noexcept {
    using Req = typename Tag::Request;
    using Rep = typename Tag::Reply;
    if constexpr (is_void_v<Req>) {
        return valid_effect_callable<Rep, F>();
    } else {
        return valid_effect_callable<Rep, F, const Req &>();
    }
}

template <class Tag, class F>
concept ValidEffectFunctor =
    !is_pointer_v<remove_cvref_t<F>> && !is_function_v<remove_reference_t<F>> && !is_volatile_v<remove_reference_t<F>> &&
    !is_fn_ref_v<remove_cvref_t<F>> && (effect_handler_takes_outer<Tag, F &>() || effect_handler_no_outer<Tag, F &>());

template <class Tag>
consteval bool has_effect_default() noexcept {
    using Req = typename Tag::Request;
    using Rep = typename Tag::Reply;
    if constexpr (is_void_v<Req>) {
        if constexpr (requires {
                          { Tag::default_handle() } noexcept;
                      }) {
            using Ret = decltype(Tag::default_handle());
            if constexpr (is_void_v<Rep>) {
                return is_void_v<Ret>;
            } else {
                return is_nothrow_convertible_v<Ret, Rep>;
            }
        } else {
            return false;
        }
    } else {
        if constexpr (requires(const Req &req) {
                          { Tag::default_handle(req) } noexcept;
                      }) {
            using Ret = decltype(Tag::default_handle(loia::declval<const Req &>()));
            if constexpr (is_void_v<Rep>) {
                return is_void_v<Ret>;
            } else {
                return is_nothrow_convertible_v<Ret, Rep>;
            }
        } else {
            return false;
        }
    }
}

template <class Tag>
consteval bool has_effect_trap() noexcept {
    if constexpr (requires {
                      { Tag::unhandled } -> ConvertibleTo<UnhandledEffect>;
                  }) {
        return Tag::unhandled == UnhandledEffect::Trap;
    } else {
        return false;
    }
}

template <class Tag>
concept PerformableEffectTag = EffectTag<Tag> && (has_effect_default<Tag>() != has_effect_trap<Tag>());

[[noreturn]] [[gnu::cold, gnu::noinline]] inline void unhandled_effect_trap() noexcept {
    detail::panic_cstr("unhandled effect performed without an active EffectScope");
}

template <class Tag>
inline EffectNode<Tag> *effect_dispatch_head() noexcept {
    return static_cast<EffectNode<Tag> *>(EffectSlot<Tag>::state().dispatch);
}

template <class Tag>
struct EffectDispatchGuard {
    using Node = EffectNode<Tag>;
    using Frame = EffectDispatchFrame<Tag>;

    EffectSlotState *st;
    Node *node;
    Node *base_dispatch;
    Frame frame;

    explicit EffectDispatchGuard(Node *n) noexcept
        : st(&EffectSlot<Tag>::state()), node(n), base_dispatch(n->prev_dispatch),
          frame{static_cast<Frame *>(st->frames), static_cast<Node *>(st->dispatch)} {
        ++node->dispatch_depth;
        st->frames = static_cast<void *>(&frame);
        st->dispatch = static_cast<void *>(base_dispatch);
    }

    ~EffectDispatchGuard() noexcept {
        --node->dispatch_depth;
        st->frames = static_cast<void *>(frame.prev_frame);
        auto *cur = static_cast<Node *>(st->dispatch);
        if (cur == base_dispatch) {
            st->dispatch = static_cast<void *>(frame.saved_dispatch);
        } else {
            // One or more scopes installed during dispatch survived this handler's return.
            // Splice the bottom surviving scope onto the saved outer dispatch cursor so
            // surviving scopes stay active now and restore the outer chain when closed.
            while (cur != nullptr && cur->prev_dispatch != base_dispatch) {
                cur = cur->prev_dispatch;
            }
            if (cur != nullptr) {
                cur->prev_dispatch = frame.saved_dispatch;
            }
        }
    }

    EffectDispatchGuard(const EffectDispatchGuard &) = delete;
    EffectDispatchGuard &operator=(const EffectDispatchGuard &) = delete;
};

template <EffectTag Tag>
    requires(is_void_v<typename Tag::Request>)
inline typename Tag::Reply dispatch_effect_node(EffectNode<Tag> *node) noexcept {
    EffectDispatchGuard<Tag> guard(node);
    const Outer<Tag> outer(node->prev_dispatch);
    return node->invoke(node->ctx, outer);
}

template <EffectTag Tag>
    requires(!is_void_v<typename Tag::Request>)
inline typename Tag::Reply dispatch_effect_node(EffectNode<Tag> *node, typename EffectFnTraits<Tag>::ReqParam req) noexcept {
    EffectDispatchGuard<Tag> guard(node);
    const Outer<Tag> outer(node->prev_dispatch);
    return node->invoke(node->ctx, req, outer);
}

template <PerformableEffectTag Tag>
    requires(is_void_v<typename Tag::Request>)
inline typename Tag::Reply fallback_effect() noexcept {
    if constexpr (has_effect_default<Tag>()) {
        return Tag::default_handle();
    } else {
        unhandled_effect_trap();
    }
}

template <PerformableEffectTag Tag>
    requires(!is_void_v<typename Tag::Request>)
inline typename Tag::Reply fallback_effect(typename EffectFnTraits<Tag>::ReqParam req) noexcept {
    if constexpr (has_effect_default<Tag>()) {
        return Tag::default_handle(req);
    } else {
        unhandled_effect_trap();
    }
}

} // namespace detail

// Noncopyable, nonmovable borrowed view of the enclosing handler chain for Tag.
// Passed by `const Outer<Tag> &` to handlers so it cannot be copied and outlive dispatch.
template <EffectTag Tag>
class Outer {
    using Node = detail::EffectNode<Tag>;
    using Traits = detail::EffectFnTraits<Tag>;

public:
    using Request = typename Tag::Request;
    using Reply = typename Tag::Reply;

    Outer() = delete;
    Outer(const Outer &) = delete;
    Outer &operator=(const Outer &) = delete;
    Outer(Outer &&) = delete;
    Outer &operator=(Outer &&) = delete;

    [[nodiscard]] constexpr bool has_handler() const noexcept { return node_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return node_ != nullptr; }

    [[nodiscard]] Optional<Reply> try_perform() const noexcept
        requires(is_void_v<Request>)
    {
        if (node_ == nullptr) return nullopt;
        if constexpr (is_void_v<Reply>) {
            detail::dispatch_effect_node<Tag>(node_);
            return Optional<void>(in_place);
        } else {
            return Optional<Reply>(in_place, detail::dispatch_effect_node<Tag>(node_));
        }
    }

    [[nodiscard]] Optional<Reply> try_perform(typename Traits::ReqParam req) const noexcept
        requires(!is_void_v<Request>)
    {
        if (node_ == nullptr) return nullopt;
        if constexpr (is_void_v<Reply>) {
            detail::dispatch_effect_node<Tag>(node_, req);
            return Optional<void>(in_place);
        } else {
            return Optional<Reply>(in_place, detail::dispatch_effect_node<Tag>(node_, req));
        }
    }

    Reply perform() const noexcept
        requires(is_void_v<Request> && detail::PerformableEffectTag<Tag>)
    {
        if (node_ == nullptr) return detail::fallback_effect<Tag>();
        return detail::dispatch_effect_node<Tag>(node_);
    }

    Reply perform(typename Traits::ReqParam req) const noexcept
        requires(!is_void_v<Request> && detail::PerformableEffectTag<Tag>)
    {
        if (node_ == nullptr) return detail::fallback_effect<Tag>(req);
        return detail::dispatch_effect_node<Tag>(node_, req);
    }

private:
    template <EffectTag T>
        requires(is_void_v<typename T::Request>)
    friend typename T::Reply detail::dispatch_effect_node(detail::EffectNode<T> *) noexcept;

    template <EffectTag T>
        requires(!is_void_v<typename T::Request>)
    friend typename T::Reply detail::dispatch_effect_node(detail::EffectNode<T> *, typename detail::EffectFnTraits<T>::ReqParam) noexcept;

    constexpr explicit Outer(Node *node) noexcept : node_(node) {}

    Node *node_ = nullptr;
};

template <EffectTag Tag>
[[nodiscard]] inline bool has_handler() noexcept {
    return detail::effect_dispatch_head<Tag>() != nullptr;
}

template <EffectTag Tag>
    requires(is_void_v<typename Tag::Request>)
[[nodiscard]] inline Optional<typename Tag::Reply> try_perform() noexcept {
    detail::EffectNode<Tag> *head = detail::effect_dispatch_head<Tag>();
    if (head == nullptr) return nullopt;
    if constexpr (is_void_v<typename Tag::Reply>) {
        detail::dispatch_effect_node<Tag>(head);
        return Optional<void>(in_place);
    } else {
        return Optional<typename Tag::Reply>(in_place, detail::dispatch_effect_node<Tag>(head));
    }
}

template <EffectTag Tag>
    requires(!is_void_v<typename Tag::Request>)
[[nodiscard]] inline Optional<typename Tag::Reply> try_perform(typename detail::EffectFnTraits<Tag>::ReqParam req) noexcept {
    detail::EffectNode<Tag> *head = detail::effect_dispatch_head<Tag>();
    if (head == nullptr) return nullopt;
    if constexpr (is_void_v<typename Tag::Reply>) {
        detail::dispatch_effect_node<Tag>(head, req);
        return Optional<void>(in_place);
    } else {
        return Optional<typename Tag::Reply>(in_place, detail::dispatch_effect_node<Tag>(head, req));
    }
}

template <detail::PerformableEffectTag Tag>
    requires(is_void_v<typename Tag::Request>)
inline typename Tag::Reply perform() noexcept {
    detail::EffectNode<Tag> *head = detail::effect_dispatch_head<Tag>();
    if (head == nullptr) return detail::fallback_effect<Tag>();
    return detail::dispatch_effect_node<Tag>(head);
}

template <detail::PerformableEffectTag Tag>
    requires(!is_void_v<typename Tag::Request>)
inline typename Tag::Reply perform(typename detail::EffectFnTraits<Tag>::ReqParam req) noexcept {
    detail::EffectNode<Tag> *head = detail::effect_dispatch_head<Tag>();
    if (head == nullptr) return detail::fallback_effect<Tag>(req);
    return detail::dispatch_effect_node<Tag>(head, req);
}

// Noncopyable, nonmovable, thread-affine, LIFO scoped handler for tail-resumptive effects.
// Enforces LIFO and non-reentrant-destruction invariants in both debug and release builds
// via loia::panic(). Stores a non-owning reference to an lvalue callable (rejecting rvalue
// temporaries and FnRef to prevent dangling handlers). Use with_effect<Tag>(lambda, body)
// for inline temporary lambdas.
template <EffectTag Tag>
class [[nodiscard]] EffectScope {
    using Node = detail::EffectNode<Tag>;
    using Traits = detail::EffectFnTraits<Tag>;
    using Request = typename Tag::Request;
    using Reply = typename Tag::Reply;

public:
    using FullFnPtr = typename Traits::FullFnPtr;
    using SimpleFnPtr = typename Traits::SimpleFnPtr;

    EffectScope() = delete;
    EffectScope(const EffectScope &) = delete;
    EffectScope &operator=(const EffectScope &) = delete;
    EffectScope(EffectScope &&) = delete;
    EffectScope &operator=(EffectScope &&) = delete;

    // Lvalue callable handler (mutable or const functor/lambda).
    template <class F>
        requires(!SameAs<remove_cvref_t<F>, EffectScope> && detail::ValidEffectFunctor<Tag, F>)
    explicit EffectScope(F &fn [[clang::lifetimebound]]) noexcept {
        node_.ctx.obj = const_cast<void *>(static_cast<const void *>(loia::addressof(fn)));
        if constexpr (is_void_v<Request>) {
            if constexpr (detail::effect_handler_takes_outer<Tag, F &>()) {
                node_.invoke = [](detail::EffectCtx c, const Outer<Tag> &outer) noexcept -> Reply {
                    return detail::invoke_r_or_void<Reply>(*static_cast<F *>(c.obj), outer);
                };
            } else {
                node_.invoke = [](detail::EffectCtx c, const Outer<Tag> &) noexcept -> Reply {
                    return detail::invoke_r_or_void<Reply>(*static_cast<F *>(c.obj));
                };
            }
        } else {
            if constexpr (detail::effect_handler_takes_outer<Tag, F &>()) {
                node_.invoke = [](detail::EffectCtx c, const Request &req, const Outer<Tag> &outer) noexcept -> Reply {
                    return detail::invoke_r_or_void<Reply>(*static_cast<F *>(c.obj), req, outer);
                };
            } else {
                node_.invoke = [](detail::EffectCtx c, const Request &req, const Outer<Tag> &) noexcept -> Reply {
                    return detail::invoke_r_or_void<Reply>(*static_cast<F *>(c.obj), req);
                };
            }
        }
        push();
    }

    // Non-borrowing static function pointer handlers (with or without const Outer<Tag> &).
    explicit EffectScope(FullFnPtr fn) noexcept {
        if (fn == nullptr) [[unlikely]] {
            detail::panic_cstr("EffectScope constructed with null function pointer");
        }
        node_.ctx.fn = reinterpret_cast<void (*)()>(fn);
        if constexpr (is_void_v<Request>) {
            node_.invoke = [](detail::EffectCtx c, const Outer<Tag> &outer) noexcept -> Reply {
                return reinterpret_cast<FullFnPtr>(c.fn)(outer);
            };
        } else {
            node_.invoke = [](detail::EffectCtx c, const Request &req, const Outer<Tag> &outer) noexcept -> Reply {
                return reinterpret_cast<FullFnPtr>(c.fn)(req, outer);
            };
        }
        push();
    }

    explicit EffectScope(SimpleFnPtr fn) noexcept {
        if (fn == nullptr) [[unlikely]] {
            detail::panic_cstr("EffectScope constructed with null function pointer");
        }
        node_.ctx.fn = reinterpret_cast<void (*)()>(fn);
        if constexpr (is_void_v<Request>) {
            node_.invoke = [](detail::EffectCtx c, const Outer<Tag> &) noexcept -> Reply { return reinterpret_cast<SimpleFnPtr>(c.fn)(); };
        } else {
            node_.invoke = [](detail::EffectCtx c, const Request &req, const Outer<Tag> &) noexcept -> Reply {
                return reinterpret_cast<SimpleFnPtr>(c.fn)(req);
            };
        }
        push();
    }

    // Explicitly reject rvalue functors/lambdas and by-value FnRef to prevent dangling handlers.
    template <class F>
        requires(!SameAs<remove_cvref_t<F>, EffectScope> && !is_pointer_v<remove_cvref_t<F>> && !is_function_v<remove_reference_t<F>>)
    explicit EffectScope(const F &&) = delete;

    explicit EffectScope(nullptr_t) = delete;

    ~EffectScope() noexcept {
        EffectSlotState &st = EffectSlot<Tag>::state();
        if (node_.dispatch_depth != 0) [[unlikely]] {
            detail::panic_cstr("EffectScope destroyed while dispatching");
        }
        if (st.installed != static_cast<void *>(loia::addressof(node_))) [[unlikely]] {
            detail::panic_cstr("EffectScope destroyed out of LIFO order");
        }
        st.installed = static_cast<void *>(node_.prev_installed);
        if (st.dispatch == static_cast<void *>(loia::addressof(node_))) {
            st.dispatch = static_cast<void *>(node_.prev_dispatch);
        }
        for (auto *f = static_cast<detail::EffectDispatchFrame<Tag> *>(st.frames); f != nullptr; f = f->prev_frame) {
            if (f->saved_dispatch == loia::addressof(node_)) {
                f->saved_dispatch = node_.prev_dispatch;
            }
        }
    }

private:
    void push() noexcept {
        EffectSlotState &st = EffectSlot<Tag>::state();
        node_.prev_installed = static_cast<Node *>(st.installed);
        node_.prev_dispatch = static_cast<Node *>(st.dispatch);
        st.installed = static_cast<void *>(loia::addressof(node_));
        st.dispatch = static_cast<void *>(loia::addressof(node_));
    }

    Node node_{};
};

// Scoped helper allowing an inline rvalue lambda handler whose lifetime strictly spans `body`.
template <EffectTag Tag, class F, class Body>
    requires(is_constructible_v<EffectScope<Tag>, F &> && Invocable<Body>)
inline invoke_result_t<Body> with_effect(F &&handler, Body &&body) noexcept(is_nothrow_invocable_v<Body>) {
    EffectScope<Tag> scope(handler);
    if constexpr (is_void_v<invoke_result_t<Body>>) {
        loia::invoke(loia::forward<Body>(body));
    } else {
        return loia::invoke(loia::forward<Body>(body));
    }
}

} // namespace loia

// === diag ===
export namespace loia {

// Pure type-kind class-head constraint (completeness-free so pointers like DiagScope<Self> *
// can be named inside Self, per docs/contracts.md).
template <class T>
concept DiagPayloadTypeKind =
    SingleObjectType<T> && !is_never_v<T> && !SameAs<remove_cv_t<T>, InPlaceT> && !SameAs<remove_cv_t<T>, NullOptT>;

// Full diagnostic payload contract (requires complete T): single nothrow-move-constructible
// Optional-compatible object type so replace() always stages safely on the stack.
template <class T>
concept ValidDiagPayload =
    DiagPayloadTypeKind<T> && NothrowMoveOrImmovable<T> && is_nothrow_move_constructible_v<T> && requires { typename Optional<T>; };

// Cross-module TLS customization point for DiagScope<T>. Primary template uses a
// zero-initialized constinit thread_local pointer for single-image / static-link builds.
// Cross-DLL/DSO payloads may specialize loia::DiagSlot<T> to return an exported void *&.
template <class T>
struct DiagSlot {
    static void *&head() noexcept {
        static constinit thread_local void *slot = nullptr;
        return slot;
    }
};

template <DiagPayloadTypeKind T>
class [[nodiscard]] DiagScope;

namespace detail {

template <DiagPayloadTypeKind T>
inline DiagScope<T> *diag_head() noexcept {
    return static_cast<DiagScope<T> *>(DiagSlot<T>::head());
}

template <DiagPayloadTypeKind T>
inline void set_diag_head(DiagScope<T> *scope) noexcept {
    DiagSlot<T>::head() = static_cast<void *>(scope);
}

template <class T, class... Args>
inline bool diag_is_exact_self(const T *slot_ptr, const Args &...args) noexcept {
    if constexpr (sizeof...(Args) == 1) {
        auto check = [slot_ptr](const auto &arg) noexcept {
            if constexpr (SameAs<remove_cvref_t<decltype(arg)>, remove_cv_t<T>>) {
                return static_cast<const void *>(loia::addressof(arg)) == static_cast<const void *>(slot_ptr);
            } else {
                return false;
            }
        };
        return (check(args) || ...);
    } else {
        loia::ignore = slot_ptr;
        return false;
    }
}

} // namespace detail

// Operation-owned, thread-affine, LIFO scoped diagnostic sink holding bounded inline
// Optional<T> storage (zero heap allocation for the slot itself).
//
// Captures the first terminal failure by default (first-failure-wins), isolates nested
// or recovered attempts by shadowing any outer DiagScope<T>, guards against re-entrant
// construction/copy/destruction and self-aliasing replacements, enforces LIFO destruction
// in both debug and release builds via loia::panic(), and supports explicit
// snapshot/take/adopt transfer across async boundaries.
template <DiagPayloadTypeKind T>
class [[nodiscard]] DiagScope {
    static_assert(NothrowMoveOrImmovable<T>, "loia::DiagScope forbids throwing destructors and throwing move operations");
    static_assert(is_nothrow_move_constructible_v<T>, "loia::DiagScope requires a nothrow-move-constructible payload type");

public:
    using value_type = T;

    DiagScope() noexcept : prev_(nullptr), slot_() {
        prev_ = detail::diag_head<T>();
        detail::set_diag_head<T>(this);
    }

    // Construct `slot_` BEFORE reading `diag_head<T>()` so an initial payload move
    // constructor that closes an enclosing DiagScope<T> leaves `prev_` exact.
    explicit DiagScope(Optional<T> initial) noexcept : prev_(nullptr), slot_(loia::move(initial)) {
        prev_ = detail::diag_head<T>();
        detail::set_diag_head<T>(this);
    }

    DiagScope(const DiagScope &) = delete;
    DiagScope &operator=(const DiagScope &) = delete;
    DiagScope(DiagScope &&) = delete;
    DiagScope &operator=(DiagScope &&) = delete;

    ~DiagScope() noexcept {
        if (busy_) [[unlikely]] {
            detail::panic_cstr("DiagScope destroyed while diagnostic operation is in progress");
        }
        if (detail::diag_head<T>() != this) [[unlikely]] {
            detail::panic_cstr("DiagScope destroyed out of LIFO order");
        }
        detail::set_diag_head<T>(prev_);
        busy_ = true;
        slot_.reset();
        busy_ = false;
    }

    [[nodiscard]] bool has_value() const noexcept { return slot_.has_value(); }

    [[nodiscard]] bool is_busy() const noexcept { return busy_; }

    [[nodiscard]] explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return slot_.has_value();
    }

    [[nodiscard]] bool has_outer() const noexcept { return prev_ != nullptr; }

    [[nodiscard]] T *get_if() noexcept [[clang::lifetimebound]] {
        return (!busy_ && slot_.has_value()) ? loia::addressof(*slot_) : nullptr;
    }

    [[nodiscard]] const T *get_if() const noexcept [[clang::lifetimebound]] {
        return (!busy_ && slot_.has_value()) ? loia::addressof(*slot_) : nullptr;
    }

    [[nodiscard]] T &value() & noexcept [[clang::lifetimebound]] { return slot_.value(); }

    [[nodiscard]] const T &value() const & noexcept [[clang::lifetimebound]] { return slot_.value(); }

    void clear() noexcept {
        if (busy_) return;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        slot_.reset();
    }

    void reset() noexcept { clear(); }

    // Moves the captured diagnostic out (emptying this slot) for transfer across async boundaries.
    [[nodiscard]] Optional<T> take() noexcept {
        if (busy_ || !slot_.has_value()) return nullopt;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        return slot_.take();
    }

    // Copies the captured diagnostic without clearing this slot (re-entrancy guarded).
    [[nodiscard]] Optional<T> snapshot() const noexcept(is_nothrow_copy_constructible_v<T>)
        requires(is_copy_constructible_v<T>)
    {
        if (busy_ || !slot_.has_value()) return nullopt;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        return slot_;
    }

    // Adopts an externally captured diagnostic (e.g., on an async continuation thread)
    // using first-failure-wins semantics. Returns true if stored.
    bool adopt(Optional<T> incoming) noexcept {
        if (busy_ || !incoming.has_value() || slot_.has_value()) return false;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        slot_.emplace(loia::move(*incoming));
        return true;
    }

    // Forwards this scope's captured diagnostic to the immediately enclosing DiagScope<T>
    // (respecting first-failure-wins on the outer scope) and clears this slot on transfer.
    bool propagate() noexcept {
        if (busy_ || !slot_.has_value() || prev_ == nullptr || prev_->busy_ || prev_->slot_.has_value()) return false;
        busy_ = true;
        prev_->busy_ = true;
        auto release = loia::make_defer([this]() noexcept {
            prev_->busy_ = false;
            busy_ = false;
        });
        prev_->slot_.emplace(loia::move(*slot_));
        slot_.reset();
        return true;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    bool try_capture(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if (busy_ || slot_.has_value()) return false;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        slot_.emplace(loia::forward<Args>(args)...);
        return true;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    bool replace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if (busy_) return false;
        if (slot_.has_value() && detail::diag_is_exact_self(loia::addressof(*slot_), args...)) {
            return true;
        }
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        // Always stage on the stack before mutating slot_ so arguments borrowing from
        // inside slot_ (e.g. scope.value().msg) remain alive during construction.
        T staged(loia::forward<Args>(args)...);
        slot_.emplace(loia::move(staged));
        return true;
    }

    template <class Fn>
        requires(Invocable<Fn, T &>)
    bool try_amend(Fn &&fn) noexcept(is_nothrow_invocable_v<Fn, T &>) {
        if (busy_ || !slot_.has_value()) return false;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        loia::invoke(loia::forward<Fn>(fn), *slot_);
        return true;
    }

private:
    DiagScope *prev_ = nullptr;
    Optional<T> slot_{};
    mutable bool busy_ = false;
};

template <ValidDiagPayload T>
[[nodiscard]] inline bool has_diag_scope() noexcept {
    return detail::diag_head<T>() != nullptr;
}

template <ValidDiagPayload T>
[[nodiscard]] inline bool has_diag() noexcept {
    const DiagScope<T> *head = detail::diag_head<T>();
    return head != nullptr && !head->is_busy() && head->has_value();
}

// Records a diagnostic into the active DiagScope<T> using first-failure-wins semantics.
// Returns true if captured, false if no scope is active, busy, or already occupied.
template <class U>
    requires(ValidDiagPayload<remove_cvref_t<U>> && is_constructible_v<remove_cvref_t<U>, U>)
inline bool emit_diag(U &&val) noexcept(is_nothrow_constructible_v<remove_cvref_t<U>, U>) {
    using T = remove_cvref_t<U>;
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->try_capture(loia::forward<U>(val));
}

// In-place first-failure-wins diagnostic capture (avoids constructing arguments when inactive/occupied).
template <ValidDiagPayload T, class... Args>
    requires(is_constructible_v<T, Args...>)
inline bool emplace_diag(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->try_capture(loia::forward<Args>(args)...);
}

// Lazily builds and captures T ONLY when an active DiagScope<T> exists, is not busy,
// and is currently empty. Re-fetches the active TLS scope after `make()` runs so
// callbacks that destroy or switch DiagScope<T> cannot cause a stale-pointer write.
template <ValidDiagPayload T, class Fn>
    requires(Invocable<Fn> && is_constructible_v<T, invoke_result_t<Fn>>)
inline bool emit_diag_lazy(Fn &&make) noexcept(is_nothrow_invocable_v<Fn> && is_nothrow_constructible_v<T, invoke_result_t<Fn>>) {
    const DiagScope<T> *probe = detail::diag_head<T>();
    if (probe == nullptr || probe->is_busy() || probe->has_value()) return false;
    T staged(loia::invoke(loia::forward<Fn>(make)));
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->try_capture(loia::move(staged));
}

// Explicitly overwrites any existing diagnostic in the active DiagScope<T> (self-alias safe).
template <class U>
    requires(ValidDiagPayload<remove_cvref_t<U>> && is_constructible_v<remove_cvref_t<U>, U>)
inline bool replace_diag(U &&val) noexcept(is_nothrow_constructible_v<remove_cvref_t<U>, U>) {
    using T = remove_cvref_t<U>;
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->replace(loia::forward<U>(val));
}

// Enriches an already-captured diagnostic in place (no-op if no scope, busy, or empty).
template <ValidDiagPayload T, class Fn>
    requires(Invocable<Fn, T &>)
inline bool amend_diag(Fn &&fn) noexcept(is_nothrow_invocable_v<Fn, T &>) {
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->try_amend(loia::forward<Fn>(fn));
}

// Optional non-terminal warning delivery built on loia::EffectScope.
// Defaults to a no-op when no warning handler is installed.
template <SingleObjectType Warning>
struct DiagWarning {
    using Request = Warning;
    using Reply = void;

    static void default_handle(const Warning &) noexcept {}
};

template <SingleObjectType Warning>
inline void emit_warning(const Warning &warning) noexcept {
    loia::perform<DiagWarning<Warning>>(warning);
}

template <SingleObjectType Warning, class Fn>
    requires(Invocable<Fn> && is_constructible_v<Warning, invoke_result_t<Fn>>)
inline void emit_warning_lazy(Fn &&make) noexcept(is_nothrow_invocable_v<Fn> && is_nothrow_constructible_v<Warning, invoke_result_t<Fn>>) {
    if (loia::has_handler<DiagWarning<Warning>>()) {
        Warning w(loia::invoke(loia::forward<Fn>(make)));
        loia::perform<DiagWarning<Warning>>(w);
    }
}

} // namespace loia
