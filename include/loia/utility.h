#pragma once

#include "loia/traits.h"

namespace loia::detail {

struct PlacementTag {};

} // namespace loia::detail

// Tagged placement new/delete (standard user-defined placement allocation
// functions; never displaces global ::operator new(size_t, void*) from <new>).
inline void *operator new(loia::usize, void *p, loia::detail::PlacementTag) noexcept { return p; }

inline void operator delete(void *, void *, loia::detail::PlacementTag) noexcept {}

namespace loia {

template <class T>
[[nodiscard]] constexpr T *addressof(T &arg) noexcept {
    return __builtin_addressof(arg);
}

template <class T>
const T *addressof(const T &&) = delete;

template <class T>
[[nodiscard]] constexpr T *launder(T *p) noexcept {
    return __builtin_launder(p);
}

template <class T>
[[nodiscard]] constexpr const T &as_const(T &t) noexcept {
    return t;
}

template <class T>
void as_const(const T &&) = delete;

template <class T>
[[nodiscard]] constexpr remove_reference_t<T> &&move(T &&t) noexcept {
    return static_cast<remove_reference_t<T> &&>(t);
}

template <class T>
[[nodiscard]] constexpr T &&forward(remove_reference_t<T> &t) noexcept {
    return static_cast<T &&>(t);
}

template <class T>
[[nodiscard]] constexpr T &&forward(remove_reference_t<T> &&t) noexcept {
    static_assert(!is_lvalue_reference_v<T>, "cannot forward an rvalue as an lvalue");
    return static_cast<T &&>(t);
}

template <class T, class U = T>
[[nodiscard]] constexpr T exchange(T &obj, U &&new_val) noexcept(is_nothrow_move_constructible_v<T> && is_nothrow_assignable_v<T &, U>) {
    T old = loia::move(obj);
    obj = loia::forward<U>(new_val);
    return old;
}

template <class To, class From>
    requires(sizeof(To) == sizeof(From) && is_trivially_copyable_v<To> && is_trivially_copyable_v<From>)
[[nodiscard]] constexpr To bit_cast(const From &from) noexcept {
    return __builtin_bit_cast(To, from);
}

template <class T>
    requires(is_move_constructible_v<T> && is_move_assignable_v<T>)
constexpr void swap(T &a, T &b) noexcept(is_nothrow_move_constructible_v<T> && is_nothrow_move_assignable_v<T>) {
    T tmp = loia::move(a);
    a = loia::move(b);
    b = loia::move(tmp);
}

template <class T, usize N>
    requires requires(T &a, T &b) { loia::swap(a, b); }
constexpr void swap(T (&a)[N], T (&b)[N]) noexcept(noexcept(loia::swap(a[0], b[0]))) {
    for (usize i = 0; i < N; ++i) {
        loia::swap(a[i], b[i]);
    }
}

namespace detail::adl_swap_impl {

template <class T>
void swap(T &, T &) = delete;

template <class T>
concept HasAdlSwap = requires(T &a, T &b) { swap(a, b); };

template <class T>
    requires(HasAdlSwap<T>)
constexpr void adl_swap(T &a, T &b) noexcept(noexcept(swap(a, b))) {
    swap(a, b);
}

template <class T>
    requires(!HasAdlSwap<T> && requires(T &a, T &b) { loia::swap(a, b); })
constexpr void adl_swap(T &a, T &b) noexcept(noexcept(loia::swap(a, b))) {
    loia::swap(a, b);
}

} // namespace detail::adl_swap_impl

namespace detail {

template <class Iter>
struct IterTraits {
    using value_type = typename Iter::value_type;
    using difference_type = typename Iter::difference_type;
    using pointer = typename Iter::pointer;
    using reference = typename Iter::reference;
};

template <class T>
struct IterTraits<T *> {
    using value_type = remove_cv_t<T>;
    using difference_type = isize;
    using pointer = T *;
    using reference = T &;
};

} // namespace detail

template <class Iter>
class ReverseIterator {
    template <class>
    friend class ReverseIterator;

    using Traits = detail::IterTraits<Iter>;

public:
    using iterator_type = Iter;
    using value_type = typename Traits::value_type;
    using difference_type = typename Traits::difference_type;
    using pointer = typename Traits::pointer;
    using reference = typename Traits::reference;

    constexpr ReverseIterator() = default;

    explicit constexpr ReverseIterator(Iter it) noexcept(is_nothrow_move_constructible_v<Iter>) : current_(loia::move(it)) {}

    template <class Other>
        requires(!SameAs<Iter, Other> && is_convertible_v<const Other &, Iter>)
    constexpr ReverseIterator(const ReverseIterator<Other> &other) noexcept(is_nothrow_constructible_v<Iter, const Other &>)
        : current_(other.current_) {}

    [[nodiscard]] constexpr Iter base() const noexcept(is_nothrow_copy_constructible_v<Iter>) { return current_; }

    [[nodiscard]] constexpr reference operator*() const noexcept(is_nothrow_copy_constructible_v<Iter> && noexcept(*--declval<Iter &>())) {
        Iter it = current_;
        return *--it;
    }

    [[nodiscard]] constexpr pointer operator->() const
        noexcept(is_nothrow_copy_constructible_v<Iter> && noexcept((--declval<Iter &>()).operator->()))
        requires requires(Iter it) { it.operator->(); }
    {
        Iter it = current_;
        return (--it).operator->();
    }

    [[nodiscard]] constexpr pointer operator->() const noexcept(noexcept(**this))
        requires(!requires(Iter it) { it.operator->(); } && is_lvalue_reference_v<reference>)
    {
        return loia::addressof(**this);
    }

    constexpr ReverseIterator &operator++() noexcept(noexcept(--current_)) {
        --current_;
        return *this;
    }

    constexpr ReverseIterator operator++(int) noexcept(is_nothrow_copy_constructible_v<Iter> && is_nothrow_move_constructible_v<Iter> &&
                                                       noexcept(++*this)) {
        auto old = *this;
        ++*this;
        return old;
    }

    constexpr ReverseIterator &operator--() noexcept(noexcept(++current_)) {
        ++current_;
        return *this;
    }

    constexpr ReverseIterator operator--(int) noexcept(is_nothrow_copy_constructible_v<Iter> && is_nothrow_move_constructible_v<Iter> &&
                                                       noexcept(--*this)) {
        auto old = *this;
        --*this;
        return old;
    }

    constexpr ReverseIterator &operator+=(difference_type n) noexcept(noexcept(current_ -= n))
        requires requires(Iter it) { it -= n; }
    {
        current_ -= n;
        return *this;
    }

    constexpr ReverseIterator &operator-=(difference_type n) noexcept(noexcept(current_ += n))
        requires requires(Iter it) { it += n; }
    {
        current_ += n;
        return *this;
    }

    [[nodiscard]] constexpr ReverseIterator operator+(difference_type n) const noexcept(noexcept(ReverseIterator(current_ - n)))
        requires requires(const Iter &it) { it - n; }
    {
        return ReverseIterator(current_ - n);
    }

    [[nodiscard]] friend constexpr ReverseIterator operator+(difference_type n, const ReverseIterator &it) noexcept(noexcept(it + n))
        requires requires(const Iter &base) { base - n; }
    {
        return it + n;
    }

    [[nodiscard]] constexpr ReverseIterator operator-(difference_type n) const noexcept(noexcept(ReverseIterator(current_ + n)))
        requires requires(const Iter &it) { it + n; }
    {
        return ReverseIterator(current_ + n);
    }

    [[nodiscard]] constexpr reference operator[](difference_type n) const noexcept(noexcept(*(*this + n)))
        requires requires(const Iter &it) { it - n; }
    {
        return *(*this + n);
    }

    template <class Other>
        requires requires(const Iter &a, const Other &b) { b - a; }
    [[nodiscard]] constexpr auto operator-(const ReverseIterator<Other> &other) const noexcept(noexcept(other.current_ - current_)) {
        return other.current_ - current_;
    }

    template <class Other>
        requires NothrowEqComparable<Iter, Other>
    [[nodiscard]] constexpr bool operator==(const ReverseIterator<Other> &other) const noexcept {
        return current_ == other.current_;
    }

    template <class Other>
        requires NothrowEqComparable<Iter, Other>
    [[nodiscard]] constexpr bool operator!=(const ReverseIterator<Other> &other) const noexcept {
        return !(*this == other);
    }

    template <class Other>
        requires NothrowLtComparable<Other, Iter>
    [[nodiscard]] constexpr bool operator<(const ReverseIterator<Other> &other) const noexcept {
        return other.current_ < current_;
    }

    template <class Other>
        requires NothrowLtComparable<Iter, Other>
    [[nodiscard]] constexpr bool operator<=(const ReverseIterator<Other> &other) const noexcept {
        return !(other < *this);
    }

    template <class Other>
        requires NothrowLtComparable<Iter, Other>
    [[nodiscard]] constexpr bool operator>(const ReverseIterator<Other> &other) const noexcept {
        return other < *this;
    }

    template <class Other>
        requires NothrowLtComparable<Other, Iter>
    [[nodiscard]] constexpr bool operator>=(const ReverseIterator<Other> &other) const noexcept {
        return !(*this < other);
    }

private:
    Iter current_{};
};

struct InPlaceT {
    explicit constexpr InPlaceT() = default;
};

using in_place_t = InPlaceT;

inline constexpr InPlaceT in_place{};

struct UnexpectT {
    explicit constexpr UnexpectT() = default;
};

using unexpect_t = UnexpectT;

inline constexpr UnexpectT unexpect{};

// Uninhabited bottom type for infallible sum types (e.g. Expected<T, Never>, Variant<T, Never>).
struct Never {
    Never() = delete;
    Never(const Never &) = delete;
    Never(Never &&) = delete;
    Never &operator=(const Never &) = delete;
    Never &operator=(Never &&) = delete;
    ~Never() = delete;
};

template <class T>
inline constexpr bool is_never_v = SameAs<remove_cv_t<T>, Never>;

template <>
struct IsTriviallyRelocatable<Never> : true_type {};

// Unit value passed to visitors when a sum type holds a `void` alternative.
struct Void {
    friend constexpr bool operator==(Void, Void) noexcept { return true; }

    friend constexpr bool operator!=(Void, Void) noexcept { return false; }

    friend constexpr bool operator<(Void, Void) noexcept { return false; }

    friend constexpr bool operator<=(Void, Void) noexcept { return true; }

    friend constexpr bool operator>(Void, Void) noexcept { return false; }

    friend constexpr bool operator>=(Void, Void) noexcept { return true; }
};

inline constexpr Void void_v{};

template <class A, class B>
struct Pair {
    using first_type = A;
    using second_type = B;

    A first;
    B second;

    constexpr void swap(Pair &other) noexcept(noexcept(detail::adl_swap_impl::adl_swap(first, other.first)) &&
                                              noexcept(detail::adl_swap_impl::adl_swap(second, other.second))) {
        detail::adl_swap_impl::adl_swap(first, other.first);
        detail::adl_swap_impl::adl_swap(second, other.second);
    }

    friend constexpr bool operator==(const Pair &lhs, const Pair &rhs) noexcept
        requires(NothrowEqComparable<A> && NothrowEqComparable<B>)
    {
        return static_cast<bool>(static_cast<const remove_reference_t<A> &>(lhs.first) ==
                                 static_cast<const remove_reference_t<A> &>(rhs.first)) &&
               static_cast<bool>(static_cast<const remove_reference_t<B> &>(lhs.second) ==
                                 static_cast<const remove_reference_t<B> &>(rhs.second));
    }

    friend constexpr bool operator<(const Pair &lhs, const Pair &rhs) noexcept
        requires(NothrowLtComparable<A> && NothrowLtComparable<B>)
    {
        const auto &lf = static_cast<const remove_reference_t<A> &>(lhs.first);
        const auto &rf = static_cast<const remove_reference_t<A> &>(rhs.first);
        if (static_cast<bool>(lf < rf)) return true;
        if (static_cast<bool>(rf < lf)) return false;
        return static_cast<bool>(static_cast<const remove_reference_t<B> &>(lhs.second) <
                                 static_cast<const remove_reference_t<B> &>(rhs.second));
    }

    friend constexpr bool operator<=(const Pair &lhs, const Pair &rhs) noexcept
        requires(NothrowLtComparable<A> && NothrowLtComparable<B>)
    {
        return !(rhs < lhs);
    }

    friend constexpr bool operator>(const Pair &lhs, const Pair &rhs) noexcept
        requires(NothrowLtComparable<A> && NothrowLtComparable<B>)
    {
        return rhs < lhs;
    }

    friend constexpr bool operator>=(const Pair &lhs, const Pair &rhs) noexcept
        requires(NothrowLtComparable<A> && NothrowLtComparable<B>)
    {
        return !(lhs < rhs);
    }
};

template <class A, class B>
Pair(A, B) -> Pair<A, B>;

template <class A, class B>
constexpr void swap(Pair<A, B> &lhs, Pair<A, B> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class A, class B>
struct IsTriviallyRelocatable<Pair<A, B>>
    : bool_constant<!is_reference_v<A> && !is_reference_v<B> && is_trivially_relocatable_v<A> && is_trivially_relocatable_v<B>> {};

template <Enum E>
[[nodiscard]] constexpr underlying_type_t<E> to_underlying(E e) noexcept {
    return static_cast<underlying_type_t<E>>(e);
}

template <class F>
class [[nodiscard]] Defer {
public:
    constexpr explicit Defer(F fn) noexcept(is_nothrow_move_constructible_v<F>) : fn_(loia::move(fn)), active_(true) {}

    constexpr Defer(Defer &&other) noexcept(is_nothrow_move_constructible_v<F>)
        : fn_(loia::move(other.fn_)), active_(loia::exchange(other.active_, false)) {}

    Defer(const Defer &) = delete;
    Defer &operator=(const Defer &) = delete;
    Defer &operator=(Defer &&) = delete;

    constexpr ~Defer() {
        if (active_) {
            fn_();
        }
    }

    constexpr void dismiss() noexcept { active_ = false; }

    [[nodiscard]] constexpr bool active() const noexcept { return active_; }

private:
    F fn_;
    bool active_;
};

template <class F>
Defer(F) -> Defer<F>;

template <class F>
[[nodiscard]] constexpr Defer<decay_t<F>> make_defer(F &&fn) noexcept(is_nothrow_constructible_v<decay_t<F>, F>) {
    return Defer<decay_t<F>>(loia::forward<F>(fn));
}

template <class F, class... Args>
    requires(is_invocable_v<F, Args...>)
constexpr invoke_result_t<F, Args...> invoke(F &&f, Args &&...args) noexcept(is_nothrow_invocable_v<F, Args...>) {
    if constexpr (is_member_function_pointer_v<remove_cvref_t<F>>) {
        return []<class PM, class T1, class... Rest>(PM &&pm, T1 &&t1, Rest &&...rest) noexcept(
                   is_nothrow_invocable_v<PM, T1, Rest...>) -> invoke_result_t<PM, T1, Rest...> {
            using C = detail::member_ptr_class_t<PM>;
            if constexpr (is_base_of_v<C, remove_cvref_t<T1>>) {
                return (loia::forward<T1>(t1).*pm)(loia::forward<Rest>(rest)...);
            } else if constexpr (detail::RefWrapper<T1>) {
                return (t1.get().*pm)(loia::forward<Rest>(rest)...);
            } else {
                return ((*loia::forward<T1>(t1)).*pm)(loia::forward<Rest>(rest)...);
            }
        }(loia::forward<F>(f), loia::forward<Args>(args)...);
    } else if constexpr (is_member_object_pointer_v<remove_cvref_t<F>>) {
        return []<class PM, class T1>(PM &&pm, T1 &&t1) noexcept(is_nothrow_invocable_v<PM, T1>) -> invoke_result_t<PM, T1> {
            using C = detail::member_ptr_class_t<PM>;
            if constexpr (is_base_of_v<C, remove_cvref_t<T1>>) {
                return loia::forward<T1>(t1).*pm;
            } else if constexpr (detail::RefWrapper<T1>) {
                return t1.get().*pm;
            } else {
                return (*loia::forward<T1>(t1)).*pm;
            }
        }(loia::forward<F>(f), loia::forward<Args>(args)...);
    } else {
        return loia::forward<F>(f)(loia::forward<Args>(args)...);
    }
}

namespace detail {

struct IgnoreT {
    template <class T>
    constexpr const IgnoreT &operator=(const T &) const noexcept {
        return *this;
    }
};

} // namespace detail

inline constexpr detail::IgnoreT ignore{};

[[noreturn]] inline constexpr void unreachable() noexcept { __builtin_unreachable(); }

// Non-constexpr sink: invoking in a consteval / constant-evaluated context triggers a
// compile-time diagnostic naming `msg`. Traps cleanly if accidentally reached at runtime.
[[noreturn]] inline void consteval_fail([[maybe_unused]] const char *msg) noexcept { __builtin_trap(); }

namespace detail {

[[noreturn]] void panic_cstr(const char *msg) noexcept;

} // namespace detail

template <class T, T... Ns>
struct IntegerSeq {
    using value_type = T;

    [[nodiscard]] static constexpr usize size() noexcept { return sizeof...(Ns); }
};

template <usize... Ns>
using IndexSeq = IntegerSeq<usize, Ns...>;

template <usize N>
using MakeIndexSeq = __make_integer_seq<IntegerSeq, usize, N>;

template <class T, class... Args>
    requires(is_constructible_v<T, Args...>)
constexpr T *construct_at(T *p, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    if consteval {
        if constexpr (is_trivially_default_constructible_v<T> && is_assignable_v<T &, T>) {
            *p = T(loia::forward<Args>(args)...);
            return p;
        }
    }
    return ::new (const_cast<void *>(static_cast<const void *>(p)), detail::PlacementTag{}) T(loia::forward<Args>(args)...);
}

template <class T>
constexpr void destroy_at(T *p) noexcept {
    if constexpr (is_array_v<T>) {
        for (auto &elem : *p) {
            loia::destroy_at(loia::addressof(elem));
        }
    } else if constexpr (!is_trivially_destructible_v<T>) {
        p->~T();
    }
}

inline void mem_copy(void *dst, const void *src, usize bytes) noexcept {
    if (bytes != 0) {
        __builtin_memcpy(dst, src, bytes);
    }
}

inline void mem_move(void *dst, const void *src, usize bytes) noexcept {
    if (bytes != 0) {
        __builtin_memmove(dst, src, bytes);
    }
}

inline void mem_set(void *dst, int val, usize bytes) noexcept {
    if (bytes != 0) {
        __builtin_memset(dst, val, bytes);
    }
}

[[nodiscard]] inline int mem_cmp(const void *a, const void *b, usize bytes) noexcept {
    return bytes == 0 ? 0 : __builtin_memcmp(a, b, bytes);
}

[[nodiscard]] inline const void *mem_chr(const void *p, int ch, usize bytes) noexcept {
    return bytes == 0 ? nullptr : __builtin_memchr(p, ch, bytes);
}

[[nodiscard]] inline void *mem_chr(void *p, int ch, usize bytes) noexcept { return bytes == 0 ? nullptr : __builtin_memchr(p, ch, bytes); }

[[nodiscard]] constexpr usize cstr_len(const char *s) noexcept {
    if consteval {
        usize n = 0;
        while (s[n] != '\0') ++n;
        return n;
    } else {
        return __builtin_strlen(s);
    }
}

template <class T>
constexpr void destroy_n(T *ptr, usize count) noexcept {
    if constexpr (!is_trivially_destructible_v<T>) {
        for (usize i = 0; i < count; ++i) {
            loia::destroy_at(ptr + i);
        }
    }
}

template <Relocatable T>
constexpr T *relocate_at(T *src, T *dst) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
    if (src == dst) return dst;
    if constexpr (TriviallyRelocatable<T>) {
        if !consteval {
            __builtin_memmove(static_cast<void *>(dst), static_cast<const void *>(src), sizeof(T));
            return __builtin_launder(dst);
        }
    }
    T *res = loia::construct_at(dst, loia::move(*src));
    loia::destroy_at(src);
    return res;
}

// Forward-relocates [src, src + count) to [dst, dst + count); safe for non-overlapping or left-shift (dst <= src).
template <Relocatable T>
constexpr T *relocate_n(T *src, usize count, T *dst) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
    if (count == 0) return dst;
    if (src == dst) return dst + count;
    if constexpr (TriviallyRelocatable<T>) {
        if !consteval {
            __builtin_memmove(static_cast<void *>(dst), static_cast<const void *>(src), count * sizeof(T));
            return dst + count;
        }
    }
    for (usize i = 0; i < count; ++i) {
        loia::construct_at(dst + i, loia::move(src[i]));
        loia::destroy_at(src + i);
    }
    return dst + count;
}

// Reverse-relocates [src, src + count) to [dst, dst + count); safe for non-overlapping or right-shift (dst >= src).
template <Relocatable T>
constexpr T *relocate_backward_n(T *src, usize count, T *dst) noexcept(TriviallyRelocatable<T> || is_nothrow_move_constructible_v<T>) {
    if (count == 0) return dst;
    if (src == dst) return dst;
    if constexpr (TriviallyRelocatable<T>) {
        if !consteval {
            __builtin_memmove(static_cast<void *>(dst), static_cast<const void *>(src), count * sizeof(T));
            return dst;
        }
    }
    for (usize i = count; i > 0; --i) {
        const usize idx = i - 1;
        loia::construct_at(dst + idx, loia::move(src[idx]));
        loia::destroy_at(src + idx);
    }
    return dst;
}

namespace detail {

using loia::construct_at;
using loia::destroy_at;

} // namespace detail

} // namespace loia
