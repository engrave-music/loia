#pragma once

#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

template <class... Ts>
class Tuple;

template <class T>
struct TupleSize;

template <class... Ts>
struct TupleSize<Tuple<Ts...>> : integral_constant<usize, sizeof...(Ts)> {};

template <class T>
struct TupleSize<const T> : TupleSize<T> {};

template <class T>
struct TupleSize<volatile T> : TupleSize<T> {};

template <class T>
struct TupleSize<const volatile T> : TupleSize<T> {};

template <class T>
inline constexpr usize tuple_size_v = TupleSize<T>::value;

template <usize I, class T>
struct TupleElement;

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
struct TupleElement<I, Tuple<Ts...>> {
    using type = __type_pack_element<I, Ts...>;
};

template <usize I, class T>
struct TupleElement<I, const T> {
    using type = const typename TupleElement<I, T>::type;
};

template <usize I, class T>
struct TupleElement<I, volatile T> {
    using type = volatile typename TupleElement<I, T>::type;
};

template <usize I, class T>
struct TupleElement<I, const volatile T> {
    using type = const volatile typename TupleElement<I, T>::type;
};

template <usize I, class T>
using tuple_element_t = typename TupleElement<I, T>::type;

namespace detail {

template <class T>
inline constexpr bool is_tuple_v = false;

template <class... Ts>
inline constexpr bool is_tuple_v<Tuple<Ts...>> = true;

template <class T>
void test_implicit_default_init(const T &);

template <class T>
inline constexpr bool is_implicitly_default_constructible_v = requires { test_implicit_default_init<T>({}); };

template <class T, class... Ts>
inline constexpr usize tuple_type_count_v = (usize{0} + ... + (is_same_v<T, Ts> ? usize{1} : usize{0}));

template <class T, class... Ts>
consteval usize tuple_find_type_index() {
    constexpr bool matches[] = {is_same_v<T, Ts>..., false};
    for (usize i = 0; i < sizeof...(Ts); ++i) {
        if (matches[i]) return i;
    }
    return ~usize{0};
}

template <class TargetTuple, class SourceTupleRef, class T0>
consteval bool tuple_single_converting_allowed() {
    return !is_convertible_v<SourceTupleRef, T0> && !is_constructible_v<T0, SourceTupleRef>;
}

struct TupleDirectTag {};

template <usize I, class T, bool UseEbo = (__is_empty(T) && !__is_final(T) && !is_reference_v<T> && !is_volatile_v<T>),
          bool IsRef = is_reference_v<T>>
struct TupleLeaf {
    constexpr TupleLeaf() noexcept(is_nothrow_default_constructible_v<T>)
        requires(is_default_constructible_v<T>)
        : value_() {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, TupleLeaf> && is_constructible_v<T, U>)
    constexpr explicit TupleLeaf(TupleDirectTag, U &&val) noexcept(is_nothrow_constructible_v<T, U>) : value_(loia::forward<U>(val)) {}

    constexpr TupleLeaf(const TupleLeaf &) = default;
    constexpr TupleLeaf(TupleLeaf &&) = default;
    constexpr TupleLeaf &operator=(const TupleLeaf &) = default;
    constexpr TupleLeaf &operator=(TupleLeaf &&) = default;

    [[nodiscard]] constexpr T &get() noexcept { return value_; }

    [[nodiscard]] constexpr const T &get_const() const noexcept { return value_; }

    [[no_unique_address]] T value_;
};

template <usize I, class T>
struct TupleLeaf<I, T, true, false> : private remove_const_t<T> {
    using Base = remove_const_t<T>;

    constexpr TupleLeaf() noexcept(is_nothrow_default_constructible_v<T>)
        requires(is_default_constructible_v<T>)
        : Base() {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, TupleLeaf> && is_constructible_v<Base, U>)
    constexpr explicit TupleLeaf(TupleDirectTag, U &&val) noexcept(is_nothrow_constructible_v<Base, U>) : Base(loia::forward<U>(val)) {}

    constexpr TupleLeaf(const TupleLeaf &) = default;
    constexpr TupleLeaf(TupleLeaf &&) = default;
    constexpr TupleLeaf &operator=(const TupleLeaf &) = default;
    constexpr TupleLeaf &operator=(TupleLeaf &&) = default;

    [[nodiscard]] constexpr T &get() noexcept { return static_cast<T &>(*this); }

    [[nodiscard]] constexpr const T &get_const() const noexcept { return static_cast<const T &>(*this); }
};

template <usize I, class T>
struct TupleLeaf<I, T &, false, true> {
    constexpr explicit TupleLeaf(TupleDirectTag, T &ref) noexcept : value_(ref) {}

    constexpr TupleLeaf(const TupleLeaf &) noexcept = default;
    constexpr TupleLeaf(TupleLeaf &&) noexcept = default;

    TupleLeaf &operator=(const TupleLeaf &) = delete;
    TupleLeaf &operator=(TupleLeaf &&) = delete;

    [[nodiscard]] constexpr T &get() noexcept { return value_; }

    [[nodiscard]] constexpr T &get_const() const noexcept { return value_; }

    T &value_;
};

template <usize I, class T>
struct TupleLeaf<I, T &&, false, true> {
    constexpr explicit TupleLeaf(TupleDirectTag, T &&ref) noexcept : value_(static_cast<T &&>(ref)) {}

    TupleLeaf(const TupleLeaf &) = delete;

    constexpr TupleLeaf(TupleLeaf &&other) noexcept : value_(static_cast<T &&>(other.value_)) {}

    TupleLeaf &operator=(const TupleLeaf &) = delete;
    TupleLeaf &operator=(TupleLeaf &&) = delete;

    [[nodiscard]] constexpr T &get() noexcept { return value_; }

    [[nodiscard]] constexpr T &get_const() const noexcept { return value_; }

    T &&value_;
};

template <class Seq, class... Ts>
struct TupleStorage;

template <usize... Is, class... Ts>
struct TupleStorage<IndexSeq<Is...>, Ts...> : TupleLeaf<Is, Ts>... {
    constexpr TupleStorage() noexcept((is_nothrow_default_constructible_v<Ts> && ...))
        requires((is_default_constructible_v<Ts> && ...))
    = default;

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && (is_constructible_v<Ts, Us &&> && ...) &&
                 (!reference_converts_from_temporary_v<Ts, Us &&> && ...))
    constexpr explicit TupleStorage(TupleDirectTag tag, Us &&...args) noexcept((is_nothrow_constructible_v<Ts, Us &&> && ...))
        : TupleLeaf<Is, Ts>(tag, loia::forward<Us>(args))... {}

    constexpr TupleStorage(const TupleStorage &) = default;
    constexpr TupleStorage(TupleStorage &&) = default;
    constexpr TupleStorage &operator=(const TupleStorage &) = default;
    constexpr TupleStorage &operator=(TupleStorage &&) = default;

    template <usize I>
    [[nodiscard]] constexpr auto &leaf() noexcept {
        return static_cast<TupleLeaf<I, __type_pack_element<I, Ts...>> &>(*this);
    }

    template <usize I>
    [[nodiscard]] constexpr const auto &leaf() const noexcept {
        return static_cast<const TupleLeaf<I, __type_pack_element<I, Ts...>> &>(*this);
    }
};

struct TupleAccess {
    template <usize I, class... Ts>
    [[nodiscard]] static constexpr tuple_element_t<I, Tuple<Ts...>> &get_lvalue(Tuple<Ts...> &t) noexcept {
        return t.template leaf<I>().get();
    }

    template <usize I, class... Ts>
    [[nodiscard]] static constexpr const tuple_element_t<I, Tuple<Ts...>> &get_const_lvalue(const Tuple<Ts...> &t) noexcept {
        return t.template leaf<I>().get_const();
    }

    template <usize I, class... Ts>
    [[nodiscard]] static constexpr tuple_element_t<I, Tuple<Ts...>> &&get_rvalue(Tuple<Ts...> &&t) noexcept {
        using Elem = tuple_element_t<I, Tuple<Ts...>>;
        return static_cast<Elem &&>(t.template leaf<I>().get());
    }

    template <usize I, class... Ts>
    [[nodiscard]] static constexpr const tuple_element_t<I, Tuple<Ts...>> &&get_const_rvalue(const Tuple<Ts...> &&t) noexcept {
        using Elem = tuple_element_t<I, Tuple<Ts...>>;
        return static_cast<const Elem &&>(t.template leaf<I>().get_const());
    }
};

} // namespace detail

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr tuple_element_t<I, Tuple<Ts...>> &get(Tuple<Ts...> &t) noexcept {
    return detail::TupleAccess::template get_lvalue<I>(t);
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr const tuple_element_t<I, Tuple<Ts...>> &get(const Tuple<Ts...> &t) noexcept {
    return detail::TupleAccess::template get_const_lvalue<I>(t);
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr tuple_element_t<I, Tuple<Ts...>> &&get(Tuple<Ts...> &&t) noexcept {
    return detail::TupleAccess::template get_rvalue<I>(loia::move(t));
}

template <usize I, class... Ts>
    requires(I < sizeof...(Ts))
[[nodiscard]] constexpr const tuple_element_t<I, Tuple<Ts...>> &&get(const Tuple<Ts...> &&t) noexcept {
    return detail::TupleAccess::template get_const_rvalue<I>(loia::move(t));
}

template <class T, class... Ts>
    requires(detail::tuple_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr T &get(Tuple<Ts...> &t) noexcept {
    return loia::get<detail::tuple_find_type_index<T, Ts...>()>(t);
}

template <class T, class... Ts>
    requires(detail::tuple_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr const T &get(const Tuple<Ts...> &t) noexcept {
    return loia::get<detail::tuple_find_type_index<T, Ts...>()>(t);
}

template <class T, class... Ts>
    requires(detail::tuple_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr T &&get(Tuple<Ts...> &&t) noexcept {
    return loia::get<detail::tuple_find_type_index<T, Ts...>()>(loia::move(t));
}

template <class T, class... Ts>
    requires(detail::tuple_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr const T &&get(const Tuple<Ts...> &&t) noexcept {
    return loia::get<detail::tuple_find_type_index<T, Ts...>()>(loia::move(t));
}

template <>
class Tuple<> {
public:
    constexpr Tuple() noexcept = default;
    constexpr Tuple(const Tuple &) noexcept = default;
    constexpr Tuple(Tuple &&) noexcept = default;
    constexpr Tuple &operator=(const Tuple &) noexcept = default;
    constexpr Tuple &operator=(Tuple &&) noexcept = default;

    constexpr void swap(Tuple &) noexcept {}
};

template <class... Ts>
class Tuple : private detail::TupleStorage<MakeIndexSeq<sizeof...(Ts)>, Ts...> {
    using Storage = detail::TupleStorage<MakeIndexSeq<sizeof...(Ts)>, Ts...>;

    friend struct detail::TupleAccess;

    template <class... Us>
    friend class Tuple;

    static constexpr bool kCanCopyCtor = (is_copy_constructible_v<Ts> && ...);
    static constexpr bool kCanMoveCtor = (is_move_constructible_v<Ts> && ...);
    static constexpr bool kCanCopyAssign = (is_copy_assignable_v<Ts> && ...);
    static constexpr bool kTrivialCopyAssign = ((!is_reference_v<Ts> && is_trivially_copy_assignable_v<Ts>) && ...);
    static constexpr bool kCanMoveAssign = (is_assignable_v<Ts &, Ts &&> && ...);
    static constexpr bool kTrivialMoveAssign = ((!is_reference_v<Ts> && is_trivially_move_assignable_v<Ts>) && ...);

public:
    constexpr explicit(!(detail::is_implicitly_default_constructible_v<Ts> && ...))
        Tuple() noexcept((is_nothrow_default_constructible_v<Ts> && ...))
        requires((is_default_constructible_v<Ts> && ...))
    = default;

    constexpr Tuple(const Tuple &)
        requires(kCanCopyCtor)
    = default;

    Tuple(const Tuple &)
        requires(!kCanCopyCtor)
    = delete;

    constexpr Tuple(Tuple &&)
        requires(kCanMoveCtor)
    = default;

    Tuple(Tuple &&)
        requires(!kCanMoveCtor)
    = delete;

    constexpr explicit(!(is_convertible_v<const Ts &, Ts> && ...))
        Tuple(const Ts &...args) noexcept((is_nothrow_constructible_v<Ts, const Ts &> && ...))
        requires(kCanCopyCtor)
        : Storage(detail::TupleDirectTag{}, args...) {}

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !(sizeof...(Ts) == 1 && (SameAs<remove_cvref_t<Us>, Tuple> && ...)) &&
                 (is_constructible_v<Ts, Us &&> && ...) && (!reference_converts_from_temporary_v<Ts, Us &&> && ...))
    constexpr explicit(!(is_convertible_v<Us &&, Ts> && ...)) Tuple(Us &&...args) noexcept((is_nothrow_constructible_v<Ts, Us &&> && ...))
        : Storage(detail::TupleDirectTag{}, loia::forward<Us>(args)...) {}

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !(sizeof...(Ts) == 1 && (SameAs<remove_cvref_t<Us>, Tuple> && ...)) &&
                 (is_constructible_v<Ts, Us &&> && ...) && (reference_converts_from_temporary_v<Ts, Us &&> || ...))
    Tuple(Us &&...) = delete;

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !SameAs<Tuple<Us...>, Tuple> && (is_constructible_v<Ts, Us &> && ...) &&
                 (!reference_converts_from_temporary_v<Ts, Us &> && ...) &&
                 (sizeof...(Ts) != 1 || detail::tuple_single_converting_allowed<Tuple, Tuple<Us...> &, Ts...>()))
    constexpr explicit(!(is_convertible_v<Us &, Ts> && ...))
        Tuple(Tuple<Us...> &other) noexcept((is_nothrow_constructible_v<Ts, Us &> && ...))
        : Tuple(other, MakeIndexSeq<sizeof...(Ts)>{}) {}

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !SameAs<Tuple<Us...>, Tuple> && (is_constructible_v<Ts, Us &> && ...) &&
                 (reference_converts_from_temporary_v<Ts, Us &> || ...) &&
                 (sizeof...(Ts) != 1 || detail::tuple_single_converting_allowed<Tuple, Tuple<Us...> &, Ts...>()))
    Tuple(Tuple<Us...> &) = delete;

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !SameAs<Tuple<Us...>, Tuple> && (is_constructible_v<Ts, const Us &> && ...) &&
                 (!reference_converts_from_temporary_v<Ts, const Us &> && ...) &&
                 (sizeof...(Ts) != 1 || detail::tuple_single_converting_allowed<Tuple, const Tuple<Us...> &, Ts...>()))
    constexpr explicit(!(is_convertible_v<const Us &, Ts> && ...))
        Tuple(const Tuple<Us...> &other) noexcept((is_nothrow_constructible_v<Ts, const Us &> && ...))
        : Tuple(other, MakeIndexSeq<sizeof...(Ts)>{}) {}

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !SameAs<Tuple<Us...>, Tuple> && (is_constructible_v<Ts, const Us &> && ...) &&
                 (reference_converts_from_temporary_v<Ts, const Us &> || ...) &&
                 (sizeof...(Ts) != 1 || detail::tuple_single_converting_allowed<Tuple, const Tuple<Us...> &, Ts...>()))
    Tuple(const Tuple<Us...> &) = delete;

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !SameAs<Tuple<Us...>, Tuple> && (is_constructible_v<Ts, Us &&> && ...) &&
                 (!reference_converts_from_temporary_v<Ts, Us &&> && ...) &&
                 (sizeof...(Ts) != 1 || detail::tuple_single_converting_allowed<Tuple, Tuple<Us...> &&, Ts...>()))
    constexpr explicit(!(is_convertible_v<Us &&, Ts> && ...))
        Tuple(Tuple<Us...> &&other) noexcept((is_nothrow_constructible_v<Ts, Us &&> && ...))
        : Tuple(loia::move(other), MakeIndexSeq<sizeof...(Ts)>{}) {}

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !SameAs<Tuple<Us...>, Tuple> && (is_constructible_v<Ts, Us &&> && ...) &&
                 (reference_converts_from_temporary_v<Ts, Us &&> || ...) &&
                 (sizeof...(Ts) != 1 || detail::tuple_single_converting_allowed<Tuple, Tuple<Us...> &&, Ts...>()))
    Tuple(Tuple<Us...> &&) = delete;

    constexpr Tuple &operator=(const Tuple &)
        requires(kTrivialCopyAssign)
    = default;

    constexpr Tuple &operator=(const Tuple &other) noexcept((is_nothrow_copy_assignable_v<Ts> && ...))
        requires(kCanCopyAssign && !kTrivialCopyAssign)
    {
        assign_from(other, MakeIndexSeq<sizeof...(Ts)>{});
        return *this;
    }

    Tuple &operator=(const Tuple &)
        requires(!kCanCopyAssign)
    = delete;

    constexpr Tuple &operator=(Tuple &&)
        requires(kTrivialMoveAssign)
    = default;

    constexpr Tuple &operator=(Tuple &&other) noexcept((is_nothrow_assignable_v<Ts &, Ts &&> && ...))
        requires(kCanMoveAssign && !kTrivialMoveAssign)
    {
        move_assign_from(loia::move(other), MakeIndexSeq<sizeof...(Ts)>{});
        return *this;
    }

    Tuple &operator=(Tuple &&)
        requires(!kCanMoveAssign)
    = delete;

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !SameAs<Tuple<Us...>, Tuple> && (is_assignable_v<Ts &, const Us &> && ...))
    constexpr Tuple &operator=(const Tuple<Us...> &other) noexcept((is_nothrow_assignable_v<Ts &, const Us &> && ...)) {
        assign_from(other, MakeIndexSeq<sizeof...(Ts)>{});
        return *this;
    }

    template <class... Us>
        requires(sizeof...(Us) == sizeof...(Ts) && !SameAs<Tuple<Us...>, Tuple> && (is_assignable_v<Ts &, Us &&> && ...))
    constexpr Tuple &operator=(Tuple<Us...> &&other) noexcept((is_nothrow_assignable_v<Ts &, Us &&> && ...)) {
        move_assign_from(loia::move(other), MakeIndexSeq<sizeof...(Ts)>{});
        return *this;
    }

    constexpr void swap(Tuple &other) noexcept((noexcept(detail::adl_swap_impl::adl_swap(loia::declval<Ts &>(), loia::declval<Ts &>())) &&
                                                ...))
        requires((requires(Ts &a, Ts &b) { detail::adl_swap_impl::adl_swap(a, b); } && ...))
    {
        swap_impl(other, MakeIndexSeq<sizeof...(Ts)>{});
    }

private:
    template <class OtherTuple, usize... Is>
    constexpr explicit Tuple(OtherTuple &&other, IndexSeq<Is...>)
        : Storage(detail::TupleDirectTag{}, loia::get<Is>(loia::forward<OtherTuple>(other))...) {}

    template <class OtherTuple, usize... Is>
    constexpr void assign_from(const OtherTuple &other, IndexSeq<Is...>) {
        ((loia::get<Is>(*this) = loia::get<Is>(other)), ...);
    }

    template <class OtherTuple, usize... Is>
    constexpr void move_assign_from(OtherTuple &&other, IndexSeq<Is...>) {
        ((loia::get<Is>(*this) = loia::get<Is>(loia::move(other))), ...);
    }

    template <usize... Is>
    constexpr void swap_impl(Tuple &other, IndexSeq<Is...>) {
        (detail::adl_swap_impl::adl_swap(loia::get<Is>(*this), loia::get<Is>(other)), ...);
    }
};

template <class... Ts>
Tuple(Ts...) -> Tuple<Ts...>;

template <class... Ts>
    requires requires(Tuple<Ts...> &a, Tuple<Ts...> &b) { a.swap(b); }
constexpr void swap(Tuple<Ts...> &lhs, Tuple<Ts...> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

namespace detail {

template <class... Ts, class... Us, usize... Is>
[[nodiscard]] constexpr bool tuple_equal_impl(const Tuple<Ts...> &lhs, const Tuple<Us...> &rhs, IndexSeq<Is...>) noexcept {
    return (static_cast<bool>(static_cast<const remove_reference_t<__type_pack_element<Is, Ts...>> &>(loia::get<Is>(lhs)) ==
                              static_cast<const remove_reference_t<__type_pack_element<Is, Us...>> &>(loia::get<Is>(rhs))) &&
            ...);
}

template <usize I, class... Ts, class... Us>
[[nodiscard]] constexpr bool tuple_less_impl(const Tuple<Ts...> &lhs, const Tuple<Us...> &rhs) noexcept {
    if constexpr (I == sizeof...(Ts)) {
        return false;
    } else {
        const auto &a = static_cast<const remove_reference_t<__type_pack_element<I, Ts...>> &>(loia::get<I>(lhs));
        const auto &b = static_cast<const remove_reference_t<__type_pack_element<I, Us...>> &>(loia::get<I>(rhs));
        if (static_cast<bool>(a < b)) return true;
        if (static_cast<bool>(b < a)) return false;
        return tuple_less_impl<I + 1>(lhs, rhs);
    }
}

} // namespace detail

template <class... Ts, class... Us>
    requires(sizeof...(Ts) == sizeof...(Us) && (NothrowEqComparable<Ts, Us> && ...))
[[nodiscard]] constexpr bool operator==(const Tuple<Ts...> &lhs, const Tuple<Us...> &rhs) noexcept {
    return detail::tuple_equal_impl(lhs, rhs, MakeIndexSeq<sizeof...(Ts)>{});
}

template <class... Ts, class... Us>
    requires(sizeof...(Ts) == sizeof...(Us) && (NothrowEqComparable<Ts, Us> && ...))
[[nodiscard]] constexpr bool operator!=(const Tuple<Ts...> &lhs, const Tuple<Us...> &rhs) noexcept {
    return !(lhs == rhs);
}

template <class... Ts, class... Us>
    requires(sizeof...(Ts) == sizeof...(Us) && ((NothrowLtComparable<Ts, Us> && NothrowLtComparable<Us, Ts>) && ...))
[[nodiscard]] constexpr bool operator<(const Tuple<Ts...> &lhs, const Tuple<Us...> &rhs) noexcept {
    return detail::tuple_less_impl<0>(lhs, rhs);
}

template <class... Ts, class... Us>
    requires(sizeof...(Ts) == sizeof...(Us) && ((NothrowLtComparable<Ts, Us> && NothrowLtComparable<Us, Ts>) && ...))
[[nodiscard]] constexpr bool operator<=(const Tuple<Ts...> &lhs, const Tuple<Us...> &rhs) noexcept {
    return !(rhs < lhs);
}

template <class... Ts, class... Us>
    requires(sizeof...(Ts) == sizeof...(Us) && ((NothrowLtComparable<Ts, Us> && NothrowLtComparable<Us, Ts>) && ...))
[[nodiscard]] constexpr bool operator>(const Tuple<Ts...> &lhs, const Tuple<Us...> &rhs) noexcept {
    return rhs < lhs;
}

template <class... Ts, class... Us>
    requires(sizeof...(Ts) == sizeof...(Us) && ((NothrowLtComparable<Ts, Us> && NothrowLtComparable<Us, Ts>) && ...))
[[nodiscard]] constexpr bool operator>=(const Tuple<Ts...> &lhs, const Tuple<Us...> &rhs) noexcept {
    return !(lhs < rhs);
}

template <class... Args>
[[nodiscard]] constexpr Tuple<decay_t<Args>...> make_tuple(Args &&...args) noexcept((is_nothrow_constructible_v<decay_t<Args>, Args> &&
                                                                                     ...)) {
    return Tuple<decay_t<Args>...>(loia::forward<Args>(args)...);
}

template <class... Ts>
[[nodiscard]] constexpr Tuple<Ts &...> tie(Ts &...args) noexcept {
    return Tuple<Ts &...>(args...);
}

template <class... Ts>
[[nodiscard]] constexpr Tuple<Ts &&...> forward_as_tuple(Ts &&...args) noexcept {
    return Tuple<Ts &&...>(loia::forward<Ts>(args)...);
}

namespace detail {

struct TupleCatPos {
    usize outer;
    usize inner;
};

template <usize... Sizes>
consteval TupleCatPos tuple_cat_locate(usize flat_idx) {
    constexpr usize sizes[] = {Sizes..., 0};
    usize outer = 0;
    usize rem = flat_idx;
    while (outer < sizeof...(Sizes) && rem >= sizes[outer]) {
        rem -= sizes[outer];
        ++outer;
    }
    return {outer, rem};
}

template <class RefTuple, usize... FlatIs, usize... Sizes>
[[nodiscard]] constexpr auto tuple_cat_impl(RefTuple &&refs, IndexSeq<FlatIs...>, IntegerSeq<usize, Sizes...>) {
    using Result =
        Tuple<tuple_element_t<tuple_cat_locate<Sizes...>(FlatIs).inner,
                              remove_cvref_t<tuple_element_t<tuple_cat_locate<Sizes...>(FlatIs).outer, remove_cvref_t<RefTuple>>>>...>;
    return Result(
        loia::get<tuple_cat_locate<Sizes...>(FlatIs).inner>(loia::get<tuple_cat_locate<Sizes...>(FlatIs).outer>(loia::move(refs)))...);
}

template <class Fn, class TupleLike, usize... Is>
constexpr decltype(auto)
apply_impl(Fn &&fn, TupleLike &&t,
           IndexSeq<Is...>) noexcept(is_nothrow_invocable_v<Fn, decltype(loia::get<Is>(loia::declval<TupleLike>()))...>) {
    return loia::invoke(loia::forward<Fn>(fn), loia::get<Is>(loia::forward<TupleLike>(t))...);
}

template <class T, class TupleLike, usize... Is>
[[nodiscard]] constexpr T
make_from_tuple_impl(TupleLike &&t,
                     IndexSeq<Is...>) noexcept(is_nothrow_constructible_v<T, decltype(loia::get<Is>(loia::declval<TupleLike>()))...>) {
    return T(loia::get<Is>(loia::forward<TupleLike>(t))...);
}

template <class T, class TupleLike, class Seq>
inline constexpr bool can_make_from_tuple_v = false;

template <class T, class TupleLike, usize... Is>
inline constexpr bool can_make_from_tuple_v<T, TupleLike, IndexSeq<Is...>> =
    is_constructible_v<T, decltype(loia::get<Is>(loia::declval<TupleLike>()))...>;

template <class Fn, class TupleLike, class Seq>
inline constexpr bool can_apply_v = false;

template <class Fn, class TupleLike, usize... Is>
inline constexpr bool can_apply_v<Fn, TupleLike, IndexSeq<Is...>> =
    is_invocable_v<Fn, decltype(loia::get<Is>(loia::declval<TupleLike>()))...>;

} // namespace detail

template <class... Tuples>
    requires((detail::is_tuple_v<remove_cvref_t<Tuples>> && ...))
[[nodiscard]] constexpr auto tuple_cat(Tuples &&...tuples) {
    constexpr usize kTotal = (usize{0} + ... + tuple_size_v<remove_cvref_t<Tuples>>);
    if constexpr (kTotal == 0) {
        return Tuple<>{};
    } else {
        return detail::tuple_cat_impl(loia::forward_as_tuple(loia::forward<Tuples>(tuples)...), MakeIndexSeq<kTotal>{},
                                      IntegerSeq<usize, tuple_size_v<remove_cvref_t<Tuples>>...>{});
    }
}

template <class Fn, class TupleLike>
    requires(detail::is_tuple_v<remove_cvref_t<TupleLike>> &&
             detail::can_apply_v<Fn, TupleLike, MakeIndexSeq<tuple_size_v<remove_cvref_t<TupleLike>>>>)
constexpr decltype(auto) apply(Fn &&fn, TupleLike &&t) noexcept(noexcept(
    detail::apply_impl(loia::forward<Fn>(fn), loia::forward<TupleLike>(t), MakeIndexSeq<tuple_size_v<remove_cvref_t<TupleLike>>>{}))) {
    return detail::apply_impl(loia::forward<Fn>(fn), loia::forward<TupleLike>(t), MakeIndexSeq<tuple_size_v<remove_cvref_t<TupleLike>>>{});
}

template <class T, class TupleLike>
    requires(detail::is_tuple_v<remove_cvref_t<TupleLike>> &&
             detail::can_make_from_tuple_v<T, TupleLike, MakeIndexSeq<tuple_size_v<remove_cvref_t<TupleLike>>>>)
[[nodiscard]] constexpr T make_from_tuple(TupleLike &&t) noexcept(
    noexcept(detail::make_from_tuple_impl<T>(loia::forward<TupleLike>(t), MakeIndexSeq<tuple_size_v<remove_cvref_t<TupleLike>>>{}))) {
    return detail::make_from_tuple_impl<T>(loia::forward<TupleLike>(t), MakeIndexSeq<tuple_size_v<remove_cvref_t<TupleLike>>>{});
}

template <class... Ts>
struct IsTriviallyRelocatable<Tuple<Ts...>> : bool_constant<((!is_reference_v<Ts> && is_trivially_relocatable_v<Ts>) && ...)> {};

} // namespace loia
