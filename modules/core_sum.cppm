export module loia.core:sum;

import :lang;
import :vocab;

// === tuple ===
#if defined(_MSC_VER) && !defined(__MINGW32__)
#define LOIA_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define LOIA_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

export namespace loia {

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

    LOIA_NO_UNIQUE_ADDRESS T value_;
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

// === variant ===
export namespace loia {

struct Monostate {
    friend constexpr bool operator==(Monostate, Monostate) noexcept { return true; }

    friend constexpr bool operator!=(Monostate, Monostate) noexcept { return false; }

    friend constexpr bool operator<(Monostate, Monostate) noexcept { return false; }

    friend constexpr bool operator<=(Monostate, Monostate) noexcept { return true; }

    friend constexpr bool operator>(Monostate, Monostate) noexcept { return false; }

    friend constexpr bool operator>=(Monostate, Monostate) noexcept { return true; }
};

template <class T>
struct InPlaceTypeT {
    explicit constexpr InPlaceTypeT() = default;
};

template <class T>
using in_place_type_t = InPlaceTypeT<T>;

template <class T>
inline constexpr InPlaceTypeT<T> in_place_type{};

template <usize I>
struct InPlaceIndexT {
    explicit constexpr InPlaceIndexT() = default;
};

template <usize I>
using in_place_index_t = InPlaceIndexT<I>;

template <usize I>
inline constexpr InPlaceIndexT<I> in_place_index{};

// Compile-time alternative descriptor passed as the second argument to visit_with_index visitors.
// Inherits from integral_constant<usize, I> so both `constexpr usize kI = info;` and `info.index` work.
template <usize I, class T>
struct VariantAlternativeInfo : integral_constant<usize, I> {
    using alternative_type = T;
    static constexpr usize index = I;
};

inline constexpr usize kVariantNpos = ~usize{0};

template <class T>
concept VariantAlternativeType = !is_rvalue_reference_v<T> && !is_array_v<T> && !is_function_v<T> && (!is_void_v<T> || SameAs<T, void>);

template <class... Ts>
concept ValidVariantTypes = sizeof...(Ts) > 0 && sizeof...(Ts) < 65535 && (VariantAlternativeType<Ts> && ...) && ((!is_never_v<Ts>) || ...);

template <class... Ts>
    requires ValidVariantTypes<Ts...>
class Variant;

template <class T>
struct VariantSize;

template <class... Ts>
    requires ValidVariantTypes<Ts...>
struct VariantSize<Variant<Ts...>> : integral_constant<usize, sizeof...(Ts)> {};

template <class T>
struct VariantSize<const T> : VariantSize<T> {};

template <class T>
struct VariantSize<volatile T> : VariantSize<T> {};

template <class T>
struct VariantSize<const volatile T> : VariantSize<T> {};

template <class T>
inline constexpr usize variant_size_v = VariantSize<T>::value;

template <usize I, class T>
struct VariantAlternative;

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts))
struct VariantAlternative<I, Variant<Ts...>> {
    using type = __type_pack_element<I, Ts...>;
};

template <usize I, class T>
struct VariantAlternative<I, const T> {
    using type = const typename VariantAlternative<I, T>::type;
};

template <usize I, class T>
struct VariantAlternative<I, volatile T> {
    using type = volatile typename VariantAlternative<I, T>::type;
};

template <usize I, class T>
struct VariantAlternative<I, const volatile T> {
    using type = const volatile typename VariantAlternative<I, T>::type;
};

template <usize I, class T>
using variant_alternative_t = typename VariantAlternative<I, T>::type;

template <class... Fs>
struct Overloaded : Fs... {
    using Fs::operator()...;
};

template <class... Fs>
Overloaded(Fs...) -> Overloaded<Fs...>;

namespace detail {

template <class T>
inline constexpr bool is_variant_v = false;

template <class... Ts>
    requires ValidVariantTypes<Ts...>
inline constexpr bool is_variant_v<Variant<Ts...>> = true;

template <class T>
inline constexpr bool is_in_place_type_v = false;

template <class T>
inline constexpr bool is_in_place_type_v<InPlaceTypeT<T>> = true;

template <class T>
inline constexpr bool is_in_place_index_v = false;

template <usize I>
inline constexpr bool is_in_place_index_v<InPlaceIndexT<I>> = true;

template <class T, class... Ts>
inline constexpr usize variant_type_count_v = (usize{0} + ... + (is_same_v<T, Ts> ? usize{1} : usize{0}));

template <class T, class... Ts>
consteval usize variant_find_type_index() {
    constexpr bool matches[] = {is_same_v<T, Ts>..., false};
    for (usize i = 0; i < sizeof...(Ts); ++i) {
        if (matches[i]) return i;
    }
    return kVariantNpos;
}

// Placeholder leaf stored in the binary-tree union for uninhabited Never alternatives (never constructed).
struct VariantNeverLeaf {};

template <class U, class Arg>
[[nodiscard]] constexpr U *variant_bind_ref(Arg &&arg) noexcept(noexcept(static_cast<U &>(loia::declval<Arg>()))) {
    return loia::addressof(static_cast<U &>(loia::forward<Arg>(arg)));
}

// Per-alternative traits unifying object types, lvalue references, void, and Never.
template <class T>
struct VariantAltTraits {
    using storage_type = T;
    using lref_type = T &;
    using clref_type = const T &;
    using rref_type = T &&;
    using crref_type = const T &&;
    using ptr_type = T *;
    using cptr_type = const T *;

    static constexpr bool is_live = true;
    static constexpr bool is_void_alt = false;
    static constexpr bool is_ref_alt = false;
    static constexpr bool is_never_alt = false;
    static constexpr bool is_empty_alt = is_stateless_empty_v<T>;

    static constexpr bool default_constructible = is_default_constructible_v<T>;
    static constexpr bool nothrow_default_constructible = is_nothrow_default_constructible_v<T>;

    static constexpr bool copy_constructible = is_copy_constructible_v<T>;
    static constexpr bool trivial_copy_constructible = is_trivially_copy_constructible_v<T>;
    static constexpr bool nothrow_copy_constructible = is_nothrow_copy_constructible_v<T>;

    static constexpr bool move_constructible = is_move_constructible_v<T>;
    static constexpr bool trivial_move_constructible = is_trivially_move_constructible_v<T>;
    static constexpr bool nothrow_move_constructible = is_nothrow_move_constructible_v<T>;

    static constexpr bool copy_assignable = is_copy_assignable_v<T>;
    static constexpr bool trivial_copy_assignable = is_trivially_copy_assignable_v<T>;
    static constexpr bool nothrow_copy_assignable = is_nothrow_copy_assignable_v<T>;

    static constexpr bool move_assignable = is_move_assignable_v<T>;
    static constexpr bool trivial_move_assignable = is_trivially_move_assignable_v<T>;
    static constexpr bool nothrow_move_assignable = is_nothrow_move_assignable_v<T>;

    static constexpr bool trivial_destructible = is_trivially_destructible_v<T>;
    static constexpr bool trivially_relocatable = is_trivially_relocatable_v<T>;

    template <class... Args>
    static constexpr bool constructible_from = is_constructible_v<T, Args...>;

    template <class... Args>
    static constexpr bool nothrow_constructible_from = is_nothrow_constructible_v<T, Args...>;

    template <class U>
    static constexpr bool assignable_from = is_assignable_v<T &, U>;

    template <class U>
    static constexpr bool nothrow_assignable_from = is_nothrow_assignable_v<T &, U>;

    static constexpr bool swappable = move_constructible && requires(T &a, T &b) { detail::adl_swap_impl::adl_swap(a, b); };
    static constexpr bool nothrow_swappable =
        nothrow_move_constructible && noexcept(detail::adl_swap_impl::adl_swap(loia::declval<T &>(), loia::declval<T &>()));

    static constexpr bool nothrow_eq_comparable = NothrowEqComparable<T>;
    static constexpr bool nothrow_lt_comparable = NothrowLtComparable<T>;
};

template <class U>
struct VariantAltTraits<U &> {
    using storage_type = U *;
    using lref_type = U &;
    using clref_type = U &;
    using rref_type = U &;
    using crref_type = U &;
    using ptr_type = U *;
    using cptr_type = U *;

    static constexpr bool is_live = true;
    static constexpr bool is_void_alt = false;
    static constexpr bool is_ref_alt = true;
    static constexpr bool is_never_alt = false;
    static constexpr bool is_empty_alt = false;

    static constexpr bool default_constructible = false;
    static constexpr bool nothrow_default_constructible = false;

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

    template <class... Args>
    static constexpr bool constructible_from = []() consteval {
        if constexpr (sizeof...(Args) != 1) {
            return false;
        } else {
            using Arg = __type_pack_element<0, Args...>;
            return is_lvalue_reference_v<Arg> && is_convertible_v<Arg, U &> && !reference_converts_from_temporary_v<U &, Arg>;
        }
    }();

    template <class... Args>
    static constexpr bool nothrow_constructible_from = []() consteval {
        if constexpr (!constructible_from<Args...>) {
            return false;
        } else {
            using Arg = __type_pack_element<0, Args...>;
            return noexcept(static_cast<U &>(loia::declval<Arg>()));
        }
    }();

    template <class Arg>
    static constexpr bool assignable_from = constructible_from<Arg>;

    template <class Arg>
    static constexpr bool nothrow_assignable_from = nothrow_constructible_from<Arg>;

    static constexpr bool swappable = true;
    static constexpr bool nothrow_swappable = true;

    static constexpr bool nothrow_eq_comparable = NothrowEqComparable<U>;
    static constexpr bool nothrow_lt_comparable = NothrowLtComparable<U>;
};

template <>
struct VariantAltTraits<void> {
    using storage_type = Void;
    using lref_type = void;
    using clref_type = void;
    using rref_type = void;
    using crref_type = void;
    using ptr_type = void;
    using cptr_type = void;

    static constexpr bool is_live = true;
    static constexpr bool is_void_alt = true;
    static constexpr bool is_ref_alt = false;
    static constexpr bool is_never_alt = false;
    static constexpr bool is_empty_alt = true;

    static constexpr bool default_constructible = true;
    static constexpr bool nothrow_default_constructible = true;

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

    template <class... Args>
    static constexpr bool constructible_from = (sizeof...(Args) == 0);

    template <class... Args>
    static constexpr bool nothrow_constructible_from = (sizeof...(Args) == 0);

    template <class Arg>
    static constexpr bool assignable_from = false;

    template <class Arg>
    static constexpr bool nothrow_assignable_from = false;

    static constexpr bool swappable = true;
    static constexpr bool nothrow_swappable = true;

    static constexpr bool nothrow_eq_comparable = true;
    static constexpr bool nothrow_lt_comparable = true;
};

template <class T>
    requires(is_never_v<T>)
struct VariantAltTraits<T> {
    using storage_type = VariantNeverLeaf;
    using lref_type = void;
    using clref_type = void;
    using rref_type = void;
    using crref_type = void;
    using ptr_type = void;
    using cptr_type = void;

    static constexpr bool is_live = false;
    static constexpr bool is_void_alt = false;
    static constexpr bool is_ref_alt = false;
    static constexpr bool is_never_alt = true;
    static constexpr bool is_empty_alt = true;

    static constexpr bool default_constructible = false;
    static constexpr bool nothrow_default_constructible = false;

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

    template <class... Args>
    static constexpr bool constructible_from = false;

    template <class... Args>
    static constexpr bool nothrow_constructible_from = false;

    template <class Arg>
    static constexpr bool assignable_from = false;

    template <class Arg>
    static constexpr bool nothrow_assignable_from = false;

    static constexpr bool swappable = true;
    static constexpr bool nothrow_swappable = true;

    static constexpr bool nothrow_eq_comparable = true;
    static constexpr bool nothrow_lt_comparable = true;
};

template <class T>
struct VariantNarrowingArr {
    T elem[1];
};

template <class Ti, class T>
consteval bool variant_valid_conversion() {
    if constexpr (is_void_v<Ti> || is_never_v<Ti>) {
        return false;
    } else if constexpr (is_lvalue_reference_v<Ti>) {
        return is_lvalue_reference_v<T> && is_convertible_v<T, Ti> && !reference_converts_from_temporary_v<Ti, T>;
    } else {
        return (!is_same_v<remove_cv_t<Ti>, bool> || is_same_v<remove_cvref_t<T>, bool>) &&
            requires(T && t)
        {
            VariantNarrowingArr<Ti>{{loia::forward<T>(t)}};
        };
    }
}

template <class Ti, class T>
concept VariantValidConversion = variant_valid_conversion<Ti, T>();

template <usize I, class Ti, class T>
struct VariantOverloadLeaf {
    static void select();
};

template <usize I, class Ti, class T>
    requires VariantValidConversion<Ti, T>
struct VariantOverloadLeaf<I, Ti, T> {
    static integral_constant<usize, I> select(Ti);
};

template <class Seq, class T, class... Ts>
struct VariantOverloadSet;

template <usize... Is, class T, class... Ts>
struct VariantOverloadSet<IndexSeq<Is...>, T, Ts...> : VariantOverloadLeaf<Is, Ts, T>... {
    using VariantOverloadLeaf<Is, Ts, T>::select...;
};

template <class T, class... Ts>
concept VariantHasBestAlt = requires(T &&t) { VariantOverloadSet<MakeIndexSeq<sizeof...(Ts)>, T, Ts...>::select(loia::forward<T>(t)); };

template <class T, class... Ts>
inline constexpr usize variant_best_alt_v =
    decltype(VariantOverloadSet<MakeIndexSeq<sizeof...(Ts)>, T, Ts...>::select(loia::declval<T>()))::value;

// Direct chunked 32-way switch dispatch with zero function-pointer tables.
// Supports arbitrary alternative counts via O(log(N/32)) binary range splitting.
template <class R, usize Base, usize End, class Fn>
constexpr R visit_index_32(usize idx, Fn &&fn) {
    auto call = [&]<usize Offset>() -> R {
        if constexpr (Base + Offset < End) {
            if constexpr (is_void_v<R>) {
                fn.template operator()<Base + Offset>();
                return;
            } else {
                return fn.template operator()<Base + Offset>();
            }
        } else {
            loia::unreachable();
        }
    };
    switch (idx - Base) {
        case 0: return call.template operator()<0>();
        case 1: return call.template operator()<1>();
        case 2: return call.template operator()<2>();
        case 3: return call.template operator()<3>();
        case 4: return call.template operator()<4>();
        case 5: return call.template operator()<5>();
        case 6: return call.template operator()<6>();
        case 7: return call.template operator()<7>();
        case 8: return call.template operator()<8>();
        case 9: return call.template operator()<9>();
        case 10: return call.template operator()<10>();
        case 11: return call.template operator()<11>();
        case 12: return call.template operator()<12>();
        case 13: return call.template operator()<13>();
        case 14: return call.template operator()<14>();
        case 15: return call.template operator()<15>();
        case 16: return call.template operator()<16>();
        case 17: return call.template operator()<17>();
        case 18: return call.template operator()<18>();
        case 19: return call.template operator()<19>();
        case 20: return call.template operator()<20>();
        case 21: return call.template operator()<21>();
        case 22: return call.template operator()<22>();
        case 23: return call.template operator()<23>();
        case 24: return call.template operator()<24>();
        case 25: return call.template operator()<25>();
        case 26: return call.template operator()<26>();
        case 27: return call.template operator()<27>();
        case 28: return call.template operator()<28>();
        case 29: return call.template operator()<29>();
        case 30: return call.template operator()<30>();
        case 31: return call.template operator()<31>();
        default: loia::unreachable();
    }
}

template <class R, usize Base, usize End, class Fn>
constexpr R visit_index_range(usize idx, Fn &&fn) {
    if constexpr (End - Base <= 32) {
        return visit_index_32<R, Base, End>(idx, loia::forward<Fn>(fn));
    } else {
        constexpr usize kMid = Base + ((End - Base) / 2);
        if (idx < kMid) {
            return visit_index_range<R, Base, kMid>(idx, loia::forward<Fn>(fn));
        }
        return visit_index_range<R, kMid, End>(idx, loia::forward<Fn>(fn));
    }
}

template <class R, usize N, class Fn>
constexpr R visit_index(usize idx, Fn &&fn) {
    return visit_index_range<R, 0, N>(idx, loia::forward<Fn>(fn));
}

// Balanced binary-tree union storage: O(log2 N) depth and O(N log N) template instantiations.

template <bool TrivDtor, class T0>
union VariantTreeSingle {
    static constexpr usize kCount = 1;

    char uninit_;
    T0 val_;

    constexpr VariantTreeSingle() noexcept : uninit_(0) {}

    template <class... Args>
    constexpr explicit VariantTreeSingle(InPlaceIndexT<0>, Args &&...args) noexcept(is_nothrow_constructible_v<T0, Args...>)
        : val_(loia::forward<Args>(args)...) {}

    constexpr VariantTreeSingle(const VariantTreeSingle &) = default;
    constexpr VariantTreeSingle(VariantTreeSingle &&) = default;
    constexpr VariantTreeSingle &operator=(const VariantTreeSingle &) = default;
    constexpr VariantTreeSingle &operator=(VariantTreeSingle &&) = default;

    constexpr ~VariantTreeSingle()
        requires(TrivDtor)
    = default;

    constexpr ~VariantTreeSingle()
        requires(!TrivDtor)
    {}

    template <usize I>
        requires(I == 0)
    [[nodiscard]] constexpr T0 &get() & noexcept {
        return val_;
    }

    template <usize I>
        requires(I == 0)
    [[nodiscard]] constexpr const T0 &get() const & noexcept {
        return val_;
    }

    template <usize I, class... Args>
        requires(I == 0 && is_constructible_v<T0, Args...>)
    constexpr T0 &construct(Args &&...args) noexcept(is_nothrow_constructible_v<T0, Args...>) {
        return *loia::construct_at(loia::addressof(val_), loia::forward<Args>(args)...);
    }

    template <usize I>
        requires(I == 0)
    constexpr void destroy() noexcept {
        if constexpr (!TrivDtor) {
            loia::destroy_at(loia::addressof(val_));
        }
    }
};

template <bool TrivDtor, class T0, class T1>
union VariantTreeLeafPair {
    static constexpr usize kCount = 2;

    char uninit_;
    T0 left_;
    T1 right_;

    constexpr VariantTreeLeafPair() noexcept : uninit_(0) {}

    template <class... Args>
    constexpr explicit VariantTreeLeafPair(InPlaceIndexT<0>, Args &&...args) noexcept(is_nothrow_constructible_v<T0, Args...>)
        : left_(loia::forward<Args>(args)...) {}

    template <class... Args>
    constexpr explicit VariantTreeLeafPair(InPlaceIndexT<1>, Args &&...args) noexcept(is_nothrow_constructible_v<T1, Args...>)
        : right_(loia::forward<Args>(args)...) {}

    constexpr VariantTreeLeafPair(const VariantTreeLeafPair &) = default;
    constexpr VariantTreeLeafPair(VariantTreeLeafPair &&) = default;
    constexpr VariantTreeLeafPair &operator=(const VariantTreeLeafPair &) = default;
    constexpr VariantTreeLeafPair &operator=(VariantTreeLeafPair &&) = default;

    constexpr ~VariantTreeLeafPair()
        requires(TrivDtor)
    = default;

    constexpr ~VariantTreeLeafPair()
        requires(!TrivDtor)
    {}

    template <usize I>
        requires(I < 2)
    [[nodiscard]] constexpr auto &get() & noexcept {
        if constexpr (I == 0) {
            return left_;
        } else {
            return right_;
        }
    }

    template <usize I>
        requires(I < 2)
    [[nodiscard]] constexpr const auto &get() const & noexcept {
        if constexpr (I == 0) {
            return left_;
        } else {
            return right_;
        }
    }

    template <usize I, class... Args>
        requires(I < 2)
    constexpr auto &construct(Args &&...args) noexcept(is_nothrow_constructible_v<conditional_t<I == 0, T0, T1>, Args...>) {
        if constexpr (I == 0) {
            return *loia::construct_at(loia::addressof(left_), loia::forward<Args>(args)...);
        } else {
            return *loia::construct_at(loia::addressof(right_), loia::forward<Args>(args)...);
        }
    }

    template <usize I>
        requires(I < 2)
    constexpr void destroy() noexcept {
        if constexpr (!TrivDtor) {
            if constexpr (I == 0) {
                loia::destroy_at(loia::addressof(left_));
            } else {
                loia::destroy_at(loia::addressof(right_));
            }
        }
    }
};

template <bool TrivDtor, class Left, class Right>
union VariantTreeBranch {
    static constexpr usize kLeftCount = Left::kCount;
    static constexpr usize kCount = Left::kCount + Right::kCount;

    char uninit_;
    Left left_;
    Right right_;

    constexpr VariantTreeBranch() noexcept : uninit_(0) {}

    template <usize I, class... Args>
        requires(I < kLeftCount)
    constexpr explicit VariantTreeBranch(InPlaceIndexT<I>,
                                         Args &&...args) noexcept(is_nothrow_constructible_v<Left, InPlaceIndexT<I>, Args...>)
        : left_(in_place_index<I>, loia::forward<Args>(args)...) {}

    template <usize I, class... Args>
        requires(I >= kLeftCount && I < kCount)
    constexpr explicit VariantTreeBranch(InPlaceIndexT<I>,
                                         Args &&...args) noexcept(is_nothrow_constructible_v<Right, InPlaceIndexT<I - kLeftCount>, Args...>)
        : right_(in_place_index<I - kLeftCount>, loia::forward<Args>(args)...) {}

    constexpr VariantTreeBranch(const VariantTreeBranch &) = default;
    constexpr VariantTreeBranch(VariantTreeBranch &&) = default;
    constexpr VariantTreeBranch &operator=(const VariantTreeBranch &) = default;
    constexpr VariantTreeBranch &operator=(VariantTreeBranch &&) = default;

    constexpr ~VariantTreeBranch()
        requires(TrivDtor)
    = default;

    constexpr ~VariantTreeBranch()
        requires(!TrivDtor)
    {}

    template <usize I>
        requires(I < kCount)
    [[nodiscard]] constexpr auto &get() & noexcept {
        if constexpr (I < kLeftCount) {
            return left_.template get<I>();
        } else {
            return right_.template get<I - kLeftCount>();
        }
    }

    template <usize I>
        requires(I < kCount)
    [[nodiscard]] constexpr const auto &get() const & noexcept {
        if constexpr (I < kLeftCount) {
            return left_.template get<I>();
        } else {
            return right_.template get<I - kLeftCount>();
        }
    }

    template <usize I, class... Args>
        requires(I < kCount)
    constexpr auto &construct(Args &&...args) noexcept((I < kLeftCount) ?
                                                           is_nothrow_constructible_v<Left, InPlaceIndexT<I>, Args...> :
                                                           is_nothrow_constructible_v<Right, InPlaceIndexT<I - kLeftCount>, Args...>) {
        if constexpr (I < kLeftCount) {
            return loia::construct_at(loia::addressof(left_), in_place_index<I>, loia::forward<Args>(args)...)->template get<I>();
        } else {
            return loia::construct_at(loia::addressof(right_), in_place_index<I - kLeftCount>, loia::forward<Args>(args)...)
                ->template get<I - kLeftCount>();
        }
    }

    template <usize I>
        requires(I < kCount)
    constexpr void destroy() noexcept {
        if constexpr (!TrivDtor) {
            if constexpr (I < kLeftCount) {
                left_.template destroy<I>();
                loia::destroy_at(loia::addressof(left_));
            } else {
                right_.template destroy<I - kLeftCount>();
                loia::destroy_at(loia::addressof(right_));
            }
        }
    }
};

template <bool TrivDtor, class... Ts>
struct VariantTreeBuilder;

template <bool TrivDtor, class T0>
struct VariantTreeBuilder<TrivDtor, T0> {
    using type = VariantTreeSingle<TrivDtor, T0>;
};

template <bool TrivDtor, class T0, class T1>
struct VariantTreeBuilder<TrivDtor, T0, T1> {
    using type = VariantTreeLeafPair<TrivDtor, T0, T1>;
};

template <bool TrivDtor, class... Ts>
struct VariantTreeBuilder {
    static constexpr usize kN = sizeof...(Ts);
    static constexpr usize kMid = kN / 2;

    template <usize Offset, usize... Is>
    static auto build_slice(IndexSeq<Is...>) -> VariantTreeBuilder<TrivDtor, __type_pack_element<Offset + Is, Ts...>...>;

    using Left = typename decltype(build_slice<0>(MakeIndexSeq<kMid>{}))::type;
    using Right = typename decltype(build_slice<kMid>(MakeIndexSeq<kN - kMid>{}))::type;
    using type = VariantTreeBranch<TrivDtor, Left, Right>;
};

template <bool TrivDtor, class... Ts>
using VariantTreeT = typename VariantTreeBuilder<TrivDtor, Ts...>::type;

// Deduplicated empty-type bag for Mode::AllEmpty (per-instance storage, zero global state).
template <class... Ts>
struct EmptyTypeList {};

template <class List, class T>
struct EmptyListAppendUnique;

template <class... Us, class T>
struct EmptyListAppendUnique<EmptyTypeList<Us...>, T> {
    using type = conditional_t<(is_same_v<T, Us> || ...), EmptyTypeList<Us...>, EmptyTypeList<Us..., T>>;
};

template <class List, class... Remaining>
struct CollectUniqueEmptyTypes {
    using type = List;
};

template <class List, class Head, class... Tail>
struct CollectUniqueEmptyTypes<List, Head, Tail...> {
    using Next = conditional_t<is_void_v<Head> || is_never_v<Head>, List, typename EmptyListAppendUnique<List, remove_const_t<Head>>::type>;
    using type = typename CollectUniqueEmptyTypes<Next, Tail...>::type;
};

template <class List>
struct EmptyListMeta;

template <class... Us>
struct EmptyListMeta<EmptyTypeList<Us...>> {
    static constexpr usize count = sizeof...(Us);
    static constexpr bool none_final = (!is_final_v<Us> && ...);
};

template <class U>
struct EmptyAltLeaf : U {
    constexpr EmptyAltLeaf() noexcept = default;
};

template <class List>
struct EmptyAltBag;

template <>
struct EmptyAltBag<EmptyTypeList<>> {
    constexpr EmptyAltBag() noexcept = default;
};

template <class U0>
struct EmptyAltBag<EmptyTypeList<U0>> : EmptyAltLeaf<U0> {
    template <class T>
        requires(SameAs<remove_const_t<T>, U0>)
    [[nodiscard]] constexpr T &get_empty() & noexcept {
        return static_cast<remove_const_t<T> &>(static_cast<EmptyAltLeaf<U0> &>(*this));
    }

    template <class T>
        requires(SameAs<remove_const_t<T>, U0>)
    [[nodiscard]] constexpr const T &get_empty() const & noexcept {
        return static_cast<const remove_const_t<T> &>(static_cast<const EmptyAltLeaf<U0> &>(*this));
    }
};

template <class U0, class U1, class... Rest>
struct EmptyAltBag<EmptyTypeList<U0, U1, Rest...>> : EmptyAltLeaf<U0>, EmptyAltLeaf<U1>, EmptyAltLeaf<Rest>... {
    template <class T>
    [[nodiscard]] constexpr T &get_empty() & noexcept {
        return static_cast<remove_const_t<T> &>(static_cast<EmptyAltLeaf<remove_const_t<T>> &>(*this));
    }

    template <class T>
    [[nodiscard]] constexpr const T &get_empty() const & noexcept {
        return static_cast<const remove_const_t<T> &>(static_cast<const EmptyAltLeaf<remove_const_t<T>> &>(*this));
    }
};

enum class VariantStorageMode : u8 {
    SingleLive,
    PtrNiche,
    AllEmpty,
    General,
};

template <class... Ts>
consteval usize variant_live_count() {
    return (usize{0} + ... + (VariantAltTraits<Ts>::is_live ? usize{1} : usize{0}));
}

template <class... Ts>
consteval usize variant_first_live_index() {
    constexpr bool live[] = {VariantAltTraits<Ts>::is_live..., false};
    for (usize i = 0; i < sizeof...(Ts); ++i) {
        if (live[i]) return i;
    }
    return kVariantNpos;
}

template <class... Ts>
consteval usize variant_second_live_index() {
    constexpr bool live[] = {VariantAltTraits<Ts>::is_live..., false};
    bool seen_first = false;
    for (usize i = 0; i < sizeof...(Ts); ++i) {
        if (live[i]) {
            if (seen_first) return i;
            seen_first = true;
        }
    }
    return kVariantNpos;
}

template <class... Ts>
struct VariantLayoutMeta {
    static constexpr usize kSize = sizeof...(Ts);
    static constexpr usize kLiveCount = variant_live_count<Ts...>();
    static constexpr usize kFirstLive = variant_first_live_index<Ts...>();
    static constexpr usize kSecondLive = variant_second_live_index<Ts...>();

    using IndexType = conditional_t<(kSize <= 256), u8, u16>;

    using UniqueEmpties = typename CollectUniqueEmptyTypes<EmptyTypeList<>, Ts...>::type;

    static consteval bool is_ptr_niche_pair() {
        if constexpr (kLiveCount != 2) {
            return false;
        } else {
            using A = __type_pack_element<kFirstLive, Ts...>;
            using B = __type_pack_element<kSecondLive, Ts...>;
            return (VariantAltTraits<A>::is_ref_alt && VariantAltTraits<B>::is_empty_alt) ||
                   (VariantAltTraits<B>::is_ref_alt && VariantAltTraits<A>::is_empty_alt);
        }
    }

    static consteval bool is_all_empty_eligible() {
        if constexpr (kLiveCount < 2) {
            return false;
        } else if constexpr (!(VariantAltTraits<Ts>::is_empty_alt && ...)) {
            return false;
        } else {
            return EmptyListMeta<UniqueEmpties>::none_final;
        }
    }

    static consteval VariantStorageMode select_mode() {
        if constexpr (kLiveCount == 1) {
            return VariantStorageMode::SingleLive;
        } else if constexpr (is_ptr_niche_pair()) {
            return VariantStorageMode::PtrNiche;
        } else if constexpr (is_all_empty_eligible()) {
            return VariantStorageMode::AllEmpty;
        } else {
            return VariantStorageMode::General;
        }
    }

    static constexpr VariantStorageMode kMode = select_mode();
};

template <VariantStorageMode Mode, class... Ts>
struct VariantStorage;

// Mode 1: Single live alternative (e.g. Variant<T>, Variant<T, Never>, Variant<Never, T>).
// Zero discriminant overhead: sizeof(Variant<T, Never>) == sizeof(T).
template <class... Ts>
struct VariantStorage<VariantStorageMode::SingleLive, Ts...> {
    using Meta = VariantLayoutMeta<Ts...>;
    static constexpr usize kOnlyIdx = Meta::kFirstLive;
    using TOnly = __type_pack_element<kOnlyIdx, Ts...>;
    using Traits = VariantAltTraits<TOnly>;
    using LeafT = typename Traits::storage_type;

    static constexpr bool kTrivialDtor = Traits::trivial_destructible;
    static constexpr bool kTrivialMoveAssign = Traits::move_constructible && Traits::move_assignable &&
                                               Traits::trivial_move_constructible && Traits::trivial_move_assignable && kTrivialDtor;

    union Slot {
        char uninit_;
        LeafT val_;

        constexpr Slot() noexcept : uninit_(0) {}

        template <class... Args>
        constexpr explicit Slot(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<LeafT, Args...>)
            : val_(loia::forward<Args>(args)...) {}

        constexpr Slot(const Slot &) = default;
        constexpr Slot(Slot &&) = default;
        constexpr Slot &operator=(const Slot &) = default;
        constexpr Slot &operator=(Slot &&) = default;

        constexpr ~Slot()
            requires(kTrivialDtor)
        = default;

        constexpr ~Slot()
            requires(!kTrivialDtor)
        {}
    };

    Slot slot_;

    constexpr VariantStorage() noexcept : slot_() {}

    template <usize I, class... Args>
        requires(I == kOnlyIdx)
    constexpr explicit VariantStorage(InPlaceIndexT<I>, Args &&...args) noexcept(Traits::template nothrow_constructible_from<Args...>)
        : slot_(init_slot(loia::forward<Args>(args)...)) {}

    constexpr VariantStorage(const VariantStorage &) = default;
    constexpr VariantStorage(VariantStorage &&) = default;
    constexpr VariantStorage &operator=(const VariantStorage &) = default;
    constexpr VariantStorage &operator=(VariantStorage &&) = default;

    constexpr ~VariantStorage()
        requires(kTrivialDtor)
    = default;

    constexpr ~VariantStorage()
        requires(!kTrivialDtor)
    {}

    [[nodiscard]] static constexpr usize raw_index() noexcept { return kOnlyIdx; }

    template <usize I>
        requires(I == kOnlyIdx)
    [[nodiscard]] constexpr typename Traits::lref_type get_lref() & noexcept {
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            return *slot_.val_;
        } else {
            return slot_.val_;
        }
    }

    template <usize I>
        requires(I == kOnlyIdx)
    [[nodiscard]] constexpr typename Traits::clref_type get_lref() const & noexcept {
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            return *slot_.val_;
        } else {
            return slot_.val_;
        }
    }

    template <usize I>
        requires(I == kOnlyIdx)
    constexpr void assign_same(const VariantStorage &other) noexcept(Traits::nothrow_copy_assignable) {
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            slot_.val_ = other.slot_.val_;
        } else {
            slot_.val_ = other.slot_.val_;
        }
    }

    template <usize I>
        requires(I == kOnlyIdx)
    constexpr void move_assign_same(VariantStorage &other) noexcept(Traits::nothrow_move_assignable) {
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            slot_.val_ = other.slot_.val_;
        } else {
            slot_.val_ = loia::move(other.slot_.val_);
        }
    }

    template <usize I, class Arg>
        requires(I == kOnlyIdx)
    constexpr void assign_value(Arg &&arg) noexcept(Traits::template nothrow_assignable_from<Arg>) {
        if constexpr (Traits::is_ref_alt) {
            using U = remove_reference_t<TOnly>;
            slot_.val_ = loia::addressof(static_cast<U &>(loia::forward<Arg>(arg)));
        } else if constexpr (!Traits::is_void_alt) {
            slot_.val_ = loia::forward<Arg>(arg);
        }
    }

    template <usize I>
        requires(I == kOnlyIdx)
    constexpr void swap_same(VariantStorage &other) noexcept(Traits::nothrow_swappable) {
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            loia::swap(slot_.val_, other.slot_.val_);
        } else {
            detail::adl_swap_impl::adl_swap(slot_.val_, other.slot_.val_);
        }
    }

    template <usize I, class... Args>
        requires(I == kOnlyIdx)
    constexpr typename Traits::lref_type emplace_into_empty(Args &&...args) noexcept(Traits::template nothrow_constructible_from<Args...>) {
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            using U = remove_reference_t<TOnly>;
            U *p = variant_bind_ref<U>(loia::forward<Args>(args)...);
            if consteval {
                slot_ = Slot(in_place, p);
            } else {
                slot_.val_ = p;
            }
            return *slot_.val_;
        } else {
            if consteval {
                if constexpr (kTrivialMoveAssign) {
                    slot_ = Slot(in_place, loia::forward<Args>(args)...);
                    return slot_.val_;
                }
            }
            return *loia::construct_at(loia::addressof(slot_.val_), loia::forward<Args>(args)...);
        }
    }

    constexpr void destroy_active() noexcept {
        if constexpr (!kTrivialDtor) {
            loia::destroy_at(loia::addressof(slot_.val_));
        }
    }

private:
    template <class... Args>
    static constexpr Slot init_slot(Args &&...args) noexcept(Traits::template nothrow_constructible_from<Args...>) {
        if constexpr (Traits::is_void_alt) {
            return Slot(in_place, void_v);
        } else if constexpr (Traits::is_ref_alt) {
            using U = remove_reference_t<TOnly>;
            return Slot(in_place, variant_bind_ref<U>(loia::forward<Args>(args)...));
        } else {
            return Slot(in_place, loia::forward<Args>(args)...);
        }
    }
};

// Mode 2: Pointer-niche pair — one lvalue reference U& and one stateless-empty or void alternative.
// sizeof == sizeof(void*): nullptr encodes the empty/void alternative.
template <class... Ts>
struct VariantStorage<VariantStorageMode::PtrNiche, Ts...> {
    using Meta = VariantLayoutMeta<Ts...>;
    static constexpr usize kA = Meta::kFirstLive;
    static constexpr usize kB = Meta::kSecondLive;
    using AltA = __type_pack_element<kA, Ts...>;
    using AltB = __type_pack_element<kB, Ts...>;

    static constexpr bool kRefIsFirst = VariantAltTraits<AltA>::is_ref_alt;
    static constexpr usize kRefIdx = kRefIsFirst ? kA : kB;
    static constexpr usize kEmptyIdx = kRefIsFirst ? kB : kA;
    using RefAlt = conditional_t<kRefIsFirst, AltA, AltB>;
    using EmptyAlt = conditional_t<kRefIsFirst, AltB, AltA>;
    using RefTarget = remove_reference_t<RefAlt>;
    using StoredEmpty = conditional_t<is_void_v<EmptyAlt>, Void, remove_const_t<EmptyAlt>>;

    RefTarget *ptr_ = nullptr;
    LOIA_NO_UNIQUE_ADDRESS StoredEmpty empty_{};

    constexpr VariantStorage() noexcept = default;

    template <usize I, class... Args>
        requires(I == kRefIdx || I == kEmptyIdx)
    constexpr explicit VariantStorage(InPlaceIndexT<I>, Args &&...args) noexcept(
        VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>)
        : ptr_(I == kRefIdx ? init_ptr<I>(loia::forward<Args>(args)...) : nullptr), empty_(init_empty<I>(loia::forward<Args>(args)...)) {}

    constexpr VariantStorage(const VariantStorage &) = default;
    constexpr VariantStorage(VariantStorage &&) = default;
    constexpr VariantStorage &operator=(const VariantStorage &) = default;
    constexpr VariantStorage &operator=(VariantStorage &&) = default;
    constexpr ~VariantStorage() = default;

    [[nodiscard]] constexpr usize raw_index() const noexcept { return ptr_ != nullptr ? kRefIdx : kEmptyIdx; }

    template <usize I>
        requires(I == kRefIdx || I == kEmptyIdx)
    [[nodiscard]] constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type get_lref() & noexcept {
        if constexpr (I == kRefIdx) {
            return *ptr_;
        } else if constexpr (is_void_v<EmptyAlt>) {
            return;
        } else {
            return empty_;
        }
    }

    template <usize I>
        requires(I == kRefIdx || I == kEmptyIdx)
    [[nodiscard]] constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::clref_type get_lref() const & noexcept {
        if constexpr (I == kRefIdx) {
            return *ptr_;
        } else if constexpr (is_void_v<EmptyAlt>) {
            return;
        } else {
            return empty_;
        }
    }

    template <usize I>
        requires(I == kRefIdx || I == kEmptyIdx)
    constexpr void assign_same(const VariantStorage &other) noexcept {
        ptr_ = other.ptr_;
    }

    template <usize I>
        requires(I == kRefIdx || I == kEmptyIdx)
    constexpr void move_assign_same(VariantStorage &other) noexcept {
        ptr_ = other.ptr_;
    }

    template <usize I, class Arg>
        requires(I == kRefIdx || I == kEmptyIdx)
    constexpr void
    assign_value(Arg &&arg) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_assignable_from<Arg>) {
        if constexpr (I == kRefIdx) {
            ptr_ = loia::addressof(static_cast<RefTarget &>(loia::forward<Arg>(arg)));
        } else if constexpr (!is_void_v<EmptyAlt>) {
            empty_ = loia::forward<Arg>(arg);
            ptr_ = nullptr;
        }
    }

    template <usize I>
        requires(I == kRefIdx || I == kEmptyIdx)
    constexpr void swap_same(VariantStorage &other) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::nothrow_swappable) {
        if constexpr (I == kRefIdx) {
            loia::swap(ptr_, other.ptr_);
        } else if constexpr (!is_void_v<EmptyAlt>) {
            detail::adl_swap_impl::adl_swap(empty_, other.empty_);
        }
    }

    template <usize I, class... Args>
        requires(I == kRefIdx || I == kEmptyIdx)
    constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type emplace_into_empty(Args &&...args) noexcept(
        VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>) {
        if constexpr (I == kRefIdx) {
            ptr_ = variant_bind_ref<RefTarget>(loia::forward<Args>(args)...);
            return *ptr_;
        } else if constexpr (is_void_v<EmptyAlt>) {
            ptr_ = nullptr;
            return;
        } else {
            if constexpr (sizeof...(Args) > 0) {
                if consteval {
                    empty_ = StoredEmpty(loia::forward<Args>(args)...);
                } else {
                    auto restore = loia::make_defer([&]() noexcept { ptr_ = nullptr; });
                    loia::construct_at(loia::addressof(empty_), loia::forward<Args>(args)...);
                    restore.dismiss();
                }
            }
            ptr_ = nullptr;
            return empty_;
        }
    }

    constexpr void destroy_active() noexcept {}

private:
    template <usize I, class... Args>
    static constexpr RefTarget *
    init_ptr(Args &&...args) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>) {
        if constexpr (I == kRefIdx) {
            return variant_bind_ref<RefTarget>(loia::forward<Args>(args)...);
        } else {
            return nullptr;
        }
    }

    template <usize I, class... Args>
    static constexpr StoredEmpty
    init_empty(Args &&...args) noexcept((I == kRefIdx || is_void_v<EmptyAlt>) ? true : is_nothrow_constructible_v<StoredEmpty, Args...>) {
        if constexpr (I == kEmptyIdx && !is_void_v<EmptyAlt> && sizeof...(Args) > 0) {
            return StoredEmpty(loia::forward<Args>(args)...);
        } else {
            return StoredEmpty{};
        }
    }
};

// Mode 3: All live alternatives are stateless-empty or void.
// sizeof == sizeof(IndexType) when empty alternatives are unrelated by inheritance.
template <class... Ts>
struct VariantStorage<VariantStorageMode::AllEmpty, Ts...> {
    using Meta = VariantLayoutMeta<Ts...>;
    using IndexType = typename Meta::IndexType;
    using Bag = EmptyAltBag<typename Meta::UniqueEmpties>;

    LOIA_NO_UNIQUE_ADDRESS Bag bag_{};
    IndexType index_ = 0;

    constexpr VariantStorage() noexcept = default;

    template <usize I, class... Args>
        requires(I < sizeof...(Ts) && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    constexpr explicit VariantStorage(InPlaceIndexT<I>, Args &&...args) noexcept(
        VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>)
        : bag_{}, index_(static_cast<IndexType>(I)) {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (!is_void_v<Ti> && sizeof...(Args) > 0) {
            if consteval {
                bag_.template get_empty<remove_const_t<Ti>>() = remove_const_t<Ti>(loia::forward<Args>(args)...);
            } else {
                loia::construct_at(loia::addressof(bag_.template get_empty<remove_const_t<Ti>>()), loia::forward<Args>(args)...);
                index_ = static_cast<IndexType>(I);
            }
        }
    }

    constexpr VariantStorage(const VariantStorage &) = default;
    constexpr VariantStorage(VariantStorage &&) = default;
    constexpr VariantStorage &operator=(const VariantStorage &) = default;
    constexpr VariantStorage &operator=(VariantStorage &&) = default;
    constexpr ~VariantStorage() = default;

    [[nodiscard]] constexpr usize raw_index() const noexcept { return static_cast<usize>(index_); }

    template <usize I>
        requires(I < sizeof...(Ts) && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    [[nodiscard]] constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type get_lref() & noexcept {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (is_void_v<Ti>) {
            return;
        } else {
            return bag_.template get_empty<Ti>();
        }
    }

    template <usize I>
        requires(I < sizeof...(Ts) && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    [[nodiscard]] constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::clref_type get_lref() const & noexcept {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (is_void_v<Ti>) {
            return;
        } else {
            return bag_.template get_empty<Ti>();
        }
    }

    template <usize I>
    constexpr void assign_same(const VariantStorage &) noexcept {}

    template <usize I>
    constexpr void move_assign_same(VariantStorage &) noexcept {}

    template <usize I, class Arg>
    constexpr void
    assign_value(Arg &&arg) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_assignable_from<Arg>) {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (!is_void_v<Ti>) {
            bag_.template get_empty<Ti>() = loia::forward<Arg>(arg);
        }
    }

    template <usize I>
    constexpr void swap_same(VariantStorage &other) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::nothrow_swappable) {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (!is_void_v<Ti>) {
            detail::adl_swap_impl::adl_swap(bag_.template get_empty<Ti>(), other.bag_.template get_empty<Ti>());
        }
    }

    template <usize I, class... Args>
        requires(I < sizeof...(Ts) && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type emplace_into_empty(Args &&...args) noexcept(
        VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>) {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (!is_void_v<Ti> && sizeof...(Args) > 0) {
            if consteval {
                bag_.template get_empty<remove_const_t<Ti>>() = remove_const_t<Ti>(loia::forward<Args>(args)...);
            } else {
                loia::construct_at(loia::addressof(bag_.template get_empty<remove_const_t<Ti>>()), loia::forward<Args>(args)...);
            }
        }
        index_ = static_cast<IndexType>(I);
        if constexpr (is_void_v<Ti>) {
            return;
        } else {
            return bag_.template get_empty<Ti>();
        }
    }

    constexpr void destroy_active() noexcept {}
};

// Mode 4: General balanced binary-tree union + compact discriminant.
template <class... Ts>
struct VariantStorage<VariantStorageMode::General, Ts...> {
    using Meta = VariantLayoutMeta<Ts...>;
    using IndexType = typename Meta::IndexType;
    static constexpr usize kSize = sizeof...(Ts);
    static constexpr bool kTrivialDtor = (VariantAltTraits<Ts>::trivial_destructible && ...);
    static constexpr bool kTrivialMoveAssign =
        ((VariantAltTraits<Ts>::move_constructible && VariantAltTraits<Ts>::move_assignable &&
          VariantAltTraits<Ts>::trivial_move_constructible && VariantAltTraits<Ts>::trivial_move_assignable) &&
         ...) &&
        kTrivialDtor;

    using Tree = VariantTreeT<kTrivialDtor, typename VariantAltTraits<Ts>::storage_type...>;

    Tree tree_;
    IndexType index_;

    constexpr VariantStorage() noexcept : tree_(), index_(IndexType{0}) {}

    template <usize I, class... Args>
        requires(I < kSize && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    constexpr explicit VariantStorage(InPlaceIndexT<I>, Args &&...args) noexcept(
        VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>)
        : tree_(init_tree<I>(loia::forward<Args>(args)...)), index_(static_cast<IndexType>(I)) {}

    constexpr VariantStorage(const VariantStorage &) = default;
    constexpr VariantStorage(VariantStorage &&) = default;
    constexpr VariantStorage &operator=(const VariantStorage &) = default;
    constexpr VariantStorage &operator=(VariantStorage &&) = default;

    constexpr ~VariantStorage()
        requires(kTrivialDtor)
    = default;

    constexpr ~VariantStorage()
        requires(!kTrivialDtor)
    {}

    [[nodiscard]] constexpr usize raw_index() const noexcept { return static_cast<usize>(index_); }

    template <usize I>
        requires(I < kSize && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    [[nodiscard]] constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type get_lref() & noexcept {
        using Traits = VariantAltTraits<__type_pack_element<I, Ts...>>;
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            return *tree_.template get<I>();
        } else {
            return tree_.template get<I>();
        }
    }

    template <usize I>
        requires(I < kSize && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    [[nodiscard]] constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::clref_type get_lref() const & noexcept {
        using Traits = VariantAltTraits<__type_pack_element<I, Ts...>>;
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            return *tree_.template get<I>();
        } else {
            return tree_.template get<I>();
        }
    }

    template <usize I>
        requires(I < kSize && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    constexpr void
    assign_same(const VariantStorage &other) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::nothrow_copy_assignable) {
        using Traits = VariantAltTraits<__type_pack_element<I, Ts...>>;
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            tree_.template get<I>() = other.tree_.template get<I>();
        } else {
            tree_.template get<I>() = other.tree_.template get<I>();
        }
    }

    template <usize I>
        requires(I < kSize && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    constexpr void
    move_assign_same(VariantStorage &other) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::nothrow_move_assignable) {
        using Traits = VariantAltTraits<__type_pack_element<I, Ts...>>;
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            tree_.template get<I>() = other.tree_.template get<I>();
        } else {
            tree_.template get<I>() = loia::move(other.tree_.template get<I>());
        }
    }

    template <usize I, class Arg>
        requires(I < kSize && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    constexpr void
    assign_value(Arg &&arg) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_assignable_from<Arg>) {
        using Ti = __type_pack_element<I, Ts...>;
        using Traits = VariantAltTraits<Ti>;
        if constexpr (Traits::is_ref_alt) {
            using U = remove_reference_t<Ti>;
            tree_.template get<I>() = loia::addressof(static_cast<U &>(loia::forward<Arg>(arg)));
        } else if constexpr (!Traits::is_void_alt) {
            tree_.template get<I>() = loia::forward<Arg>(arg);
        }
    }

    template <usize I>
        requires(I < kSize && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    constexpr void swap_same(VariantStorage &other) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::nothrow_swappable) {
        using Traits = VariantAltTraits<__type_pack_element<I, Ts...>>;
        if constexpr (Traits::is_void_alt) {
            return;
        } else if constexpr (Traits::is_ref_alt) {
            loia::swap(tree_.template get<I>(), other.tree_.template get<I>());
        } else {
            detail::adl_swap_impl::adl_swap(tree_.template get<I>(), other.tree_.template get<I>());
        }
    }

    template <usize I, class... Args>
        requires(I < kSize && VariantAltTraits<__type_pack_element<I, Ts...>>::is_live)
    constexpr typename VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type emplace_into_empty(Args &&...args) noexcept(
        VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>) {
        using Ti = __type_pack_element<I, Ts...>;
        using Traits = VariantAltTraits<Ti>;
        if constexpr (Traits::is_void_alt) {
            if consteval {
                if constexpr (kTrivialMoveAssign) {
                    tree_ = Tree(in_place_index<I>, void_v);
                    index_ = static_cast<IndexType>(I);
                    return;
                }
            }
            (void) tree_.template construct<I>(void_v);
            index_ = static_cast<IndexType>(I);
            return;
        } else if constexpr (Traits::is_ref_alt) {
            using U = remove_reference_t<Ti>;
            U *p = variant_bind_ref<U>(loia::forward<Args>(args)...);
            if consteval {
                if constexpr (kTrivialMoveAssign) {
                    tree_ = Tree(in_place_index<I>, p);
                    index_ = static_cast<IndexType>(I);
                    return *tree_.template get<I>();
                }
            }
            U *&slot = tree_.template construct<I>(p);
            index_ = static_cast<IndexType>(I);
            return *slot;
        } else {
            if consteval {
                if constexpr (kTrivialMoveAssign) {
                    tree_ = Tree(in_place_index<I>, loia::forward<Args>(args)...);
                    index_ = static_cast<IndexType>(I);
                    return tree_.template get<I>();
                }
            }
            Ti &ref = tree_.template construct<I>(loia::forward<Args>(args)...);
            index_ = static_cast<IndexType>(I);
            return ref;
        }
    }

    constexpr void destroy_active() noexcept {
        if constexpr (!kTrivialDtor) {
            visit_index<void, kSize>(static_cast<usize>(index_), [&]<usize I>() {
                if constexpr (VariantAltTraits<__type_pack_element<I, Ts...>>::is_live) {
                    tree_.template destroy<I>();
                }
            });
        }
    }

private:
    template <usize I, class... Args>
    static constexpr Tree
    init_tree(Args &&...args) noexcept(VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>) {
        using Ti = __type_pack_element<I, Ts...>;
        using Traits = VariantAltTraits<Ti>;
        if constexpr (Traits::is_void_alt) {
            return Tree(in_place_index<I>, void_v);
        } else if constexpr (Traits::is_ref_alt) {
            using U = remove_reference_t<Ti>;
            return Tree(in_place_index<I>, variant_bind_ref<U>(loia::forward<Args>(args)...));
        } else {
            return Tree(in_place_index<I>, loia::forward<Args>(args)...);
        }
    }
};

struct VariantAccess {
    template <usize I, class... Ts>
        requires ValidVariantTypes<Ts...>
    [[nodiscard]] static constexpr decltype(auto) get_unchecked(Variant<Ts...> &v) noexcept {
        return v.storage_.template get_lref<I>();
    }

    template <usize I, class... Ts>
        requires ValidVariantTypes<Ts...>
    [[nodiscard]] static constexpr decltype(auto) get_unchecked(const Variant<Ts...> &v) noexcept {
        return v.storage_.template get_lref<I>();
    }

    template <usize I, class... Ts>
        requires ValidVariantTypes<Ts...>
    [[nodiscard]] static constexpr decltype(auto) get_unchecked(Variant<Ts...> &&v) noexcept {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (is_void_v<Ti>) {
            return;
        } else if constexpr (is_lvalue_reference_v<Ti>) {
            return v.storage_.template get_lref<I>();
        } else {
            return loia::move(v.storage_.template get_lref<I>());
        }
    }

    template <usize I, class... Ts>
        requires ValidVariantTypes<Ts...>
    [[nodiscard]] static constexpr decltype(auto) get_unchecked(const Variant<Ts...> &&v) noexcept {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (is_void_v<Ti>) {
            return;
        } else if constexpr (is_lvalue_reference_v<Ti>) {
            return v.storage_.template get_lref<I>();
        } else {
            return loia::move(v.storage_.template get_lref<I>());
        }
    }

    // Visitation payload: maps `void` alternatives to an lvalue `const Void &` (never a temporary).
    template <usize I, class Var>
    [[nodiscard]] static constexpr decltype(auto) get_visit_arg(Var &&v) noexcept {
        using V = remove_cvref_t<Var>;
        using Ti = variant_alternative_t<I, V>;
        if constexpr (is_void_v<Ti>) {
            return static_cast<const Void &>(void_v);
        } else {
            return get_unchecked<I>(loia::forward<Var>(v));
        }
    }
};

template <class Ti, class VarRef>
struct VariantVisitArgForRef {
    using Clean = remove_reference_t<VarRef>;
    static constexpr bool kIsConst = is_const_v<Clean>;
    static constexpr bool kIsLval = is_lvalue_reference_v<VarRef>;
    using type = conditional_t<kIsLval, conditional_t<kIsConst, const Ti &, Ti &>, conditional_t<kIsConst, const Ti &&, Ti &&>>;
};

template <class VarRef>
struct VariantVisitArgForRef<void, VarRef> {
    using type = const Void &;
};

template <class U, class VarRef>
struct VariantVisitArgForRef<U &, VarRef> {
    using type = U &;
};

template <class Ti, class VarRef>
using variant_visit_arg_for_ref_t = typename VariantVisitArgForRef<Ti, VarRef>::type;

template <bool RequireExact, class R, class BranchRet>
inline constexpr bool variant_visit_ret_ok_v =
    RequireExact ?
        is_same_v<R, BranchRet> :
        (is_void_v<R> || (is_convertible_v<BranchRet, R> && (!is_reference_v<R> || !reference_converts_from_temporary_v<R, BranchRet>) ));

template <class Visitor, class VarRef, class... Ts>
consteval bool variant_member_visit_ok() {
    constexpr usize kFirst = variant_first_live_index<Ts...>();
    using FirstArg = variant_visit_arg_for_ref_t<__type_pack_element<kFirst, Ts...>, VarRef>;
    if constexpr (!is_invocable_v<Visitor, FirstArg>) {
        return false;
    } else {
        using R = invoke_result_t<Visitor, FirstArg>;
        return ([]<usize... Is>(IndexSeq<Is...>) consteval {
            return ([&]<usize I>() consteval {
                using Ti = __type_pack_element<I, Ts...>;
                if constexpr (is_never_v<Ti>) {
                    return true;
                } else if constexpr (!is_invocable_v<Visitor, variant_visit_arg_for_ref_t<Ti, VarRef>>) {
                    return false;
                } else {
                    return variant_visit_ret_ok_v<true, R, invoke_result_t<Visitor, variant_visit_arg_for_ref_t<Ti, VarRef>>>;
                }
            }.template operator()<Is>() &&
                    ...);
        })(MakeIndexSeq<sizeof...(Ts)>{});
    }
}

template <class R, class Visitor, class VarRef, class... Ts>
consteval bool variant_member_visit_r_ok() {
    return ([]<usize... Is>(IndexSeq<Is...>) consteval {
        return ([&]<usize I>() consteval {
            using Ti = __type_pack_element<I, Ts...>;
            if constexpr (is_never_v<Ti>) {
                return true;
            } else if constexpr (!is_invocable_v<Visitor, variant_visit_arg_for_ref_t<Ti, VarRef>>) {
                return false;
            } else {
                return variant_visit_ret_ok_v<false, R, invoke_result_t<Visitor, variant_visit_arg_for_ref_t<Ti, VarRef>>>;
            }
        }.template operator()<Is>() &&
                ...);
    })(MakeIndexSeq<sizeof...(Ts)>{});
}

template <class Visitor, class VarRef, class... Ts>
consteval bool variant_member_visit_idx_ok() {
    constexpr usize kFirst = variant_first_live_index<Ts...>();
    using FirstT = __type_pack_element<kFirst, Ts...>;
    using FirstArg = variant_visit_arg_for_ref_t<FirstT, VarRef>;
    using FirstInfo = VariantAlternativeInfo<kFirst, FirstT>;
    if constexpr (!is_invocable_v<Visitor, FirstArg, FirstInfo>) {
        return false;
    } else {
        using R = invoke_result_t<Visitor, FirstArg, FirstInfo>;
        return ([]<usize... Is>(IndexSeq<Is...>) consteval {
            return ([&]<usize I>() consteval {
                using Ti = __type_pack_element<I, Ts...>;
                if constexpr (is_never_v<Ti>) {
                    return true;
                } else if constexpr (!is_invocable_v<Visitor, variant_visit_arg_for_ref_t<Ti, VarRef>, VariantAlternativeInfo<I, Ti>>) {
                    return false;
                } else {
                    return variant_visit_ret_ok_v<
                        true, R, invoke_result_t<Visitor, variant_visit_arg_for_ref_t<Ti, VarRef>, VariantAlternativeInfo<I, Ti>>
                    >;
                }
            }.template operator()<Is>() &&
                    ...);
        })(MakeIndexSeq<sizeof...(Ts)>{});
    }
}

template <class R, class Visitor, class VarRef, class... Ts>
consteval bool variant_member_visit_idx_r_ok() {
    return ([]<usize... Is>(IndexSeq<Is...>) consteval {
        return ([&]<usize I>() consteval {
            using Ti = __type_pack_element<I, Ts...>;
            if constexpr (is_never_v<Ti>) {
                return true;
            } else if constexpr (!is_invocable_v<Visitor, variant_visit_arg_for_ref_t<Ti, VarRef>, VariantAlternativeInfo<I, Ti>>) {
                return false;
            } else {
                return variant_visit_ret_ok_v<
                    false, R, invoke_result_t<Visitor, variant_visit_arg_for_ref_t<Ti, VarRef>, VariantAlternativeInfo<I, Ti>>
                >;
            }
        }.template operator()<Is>() &&
                ...);
    })(MakeIndexSeq<sizeof...(Ts)>{});
}

} // namespace detail

template <class... Ts>
    requires ValidVariantTypes<Ts...>
class Variant {
    static_assert((((is_reference_v<Ts> || is_void_v<Ts> || is_never_v<Ts>) || NothrowMoveOrImmovable<Ts>) && ...),
                  "loia::Variant forbids throwing destructors and throwing move operations");

    friend struct detail::VariantAccess;

    using Meta = detail::VariantLayoutMeta<Ts...>;
    static constexpr usize kSize = sizeof...(Ts);
    using T0 = __type_pack_element<0, Ts...>;

    static constexpr bool kTrivialDtor = (detail::VariantAltTraits<Ts>::trivial_destructible && ...);
    static constexpr bool kCanCopyCtor = (detail::VariantAltTraits<Ts>::copy_constructible && ...);
    static constexpr bool kTrivialCopyCtor = kCanCopyCtor && (detail::VariantAltTraits<Ts>::trivial_copy_constructible && ...);
    static constexpr bool kCanMoveCtor = (detail::VariantAltTraits<Ts>::move_constructible && ...);
    static constexpr bool kTrivialMoveCtor = kCanMoveCtor && (detail::VariantAltTraits<Ts>::trivial_move_constructible && ...);
    static constexpr bool kCanCopyAssign =
        ((detail::VariantAltTraits<Ts>::copy_constructible && detail::VariantAltTraits<Ts>::copy_assignable &&
          (detail::VariantAltTraits<Ts>::move_constructible || detail::VariantAltTraits<Ts>::nothrow_copy_constructible)) &&
         ...);
    static constexpr bool kTrivialCopyAssign =
        kCanCopyAssign && kTrivialDtor &&
        ((detail::VariantAltTraits<Ts>::trivial_copy_constructible && detail::VariantAltTraits<Ts>::trivial_copy_assignable) && ...);
    static constexpr bool kCanMoveAssign =
        ((detail::VariantAltTraits<Ts>::move_constructible && detail::VariantAltTraits<Ts>::move_assignable) && ...);
    static constexpr bool kTrivialMoveAssign =
        kCanMoveAssign && kTrivialDtor &&
        ((detail::VariantAltTraits<Ts>::trivial_move_constructible && detail::VariantAltTraits<Ts>::trivial_move_assignable) && ...);

    using Storage = detail::VariantStorage<Meta::kMode, Ts...>;

public:
    constexpr Variant() noexcept(detail::VariantAltTraits<T0>::nothrow_default_constructible)
        requires(detail::VariantAltTraits<T0>::default_constructible)
        : storage_(in_place_index<0>) {}

    constexpr Variant(const Variant &)
        requires(kTrivialCopyCtor)
    = default;

    constexpr Variant(const Variant &other) noexcept((detail::VariantAltTraits<Ts>::nothrow_copy_constructible && ...))
        requires(kCanCopyCtor && !kTrivialCopyCtor)
        : storage_() {
        detail::visit_index<void, kSize>(other.storage_.raw_index(), [&]<usize I>() {
            using Ti = __type_pack_element<I, Ts...>;
            if constexpr (detail::VariantAltTraits<Ti>::is_never_alt) {
                loia::unreachable();
            } else if constexpr (detail::VariantAltTraits<Ti>::is_void_alt) {
                storage_.template emplace_into_empty<I>();
            } else {
                storage_.template emplace_into_empty<I>(other.storage_.template get_lref<I>());
            }
        });
    }

    Variant(const Variant &)
        requires(!kCanCopyCtor)
    = delete;

    constexpr Variant(Variant &&)
        requires(kTrivialMoveCtor)
    = default;

    constexpr Variant(Variant &&other) noexcept
        requires(kCanMoveCtor && !kTrivialMoveCtor)
        : storage_() {
        detail::visit_index<void, kSize>(other.storage_.raw_index(), [&]<usize I>() {
            using Ti = __type_pack_element<I, Ts...>;
            if constexpr (detail::VariantAltTraits<Ti>::is_never_alt) {
                loia::unreachable();
            } else if constexpr (detail::VariantAltTraits<Ti>::is_void_alt) {
                storage_.template emplace_into_empty<I>();
            } else if constexpr (detail::VariantAltTraits<Ti>::is_ref_alt) {
                storage_.template emplace_into_empty<I>(other.storage_.template get_lref<I>());
            } else {
                storage_.template emplace_into_empty<I>(loia::move(other.storage_.template get_lref<I>()));
            }
        });
    }

    Variant(Variant &&)
        requires(!kCanMoveCtor)
    = delete;

    template <usize I, class... Args>
        requires(I < kSize && detail::VariantAltTraits<__type_pack_element<I, Ts...>>::template constructible_from<Args...>)
    constexpr explicit Variant(InPlaceIndexT<I>, Args &&...args) noexcept(
        detail::VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>)
        : storage_(in_place_index<I>, loia::forward<Args>(args)...) {}

    template <class T, class... Args>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && detail::VariantAltTraits<T>::template constructible_from<Args...>)
    constexpr explicit Variant(InPlaceTypeT<T>,
                               Args &&...args) noexcept(detail::VariantAltTraits<T>::template nothrow_constructible_from<Args...>)
        : Variant(in_place_index<detail::variant_find_type_index<T, Ts...>()>, loia::forward<Args>(args)...) {}

    template <class T>
        requires(!SameAs<remove_cvref_t<T>, Variant> && !detail::is_in_place_type_v<remove_cvref_t<T>> &&
                 !detail::is_in_place_index_v<remove_cvref_t<T>> && detail::VariantHasBestAlt<T, Ts...> &&
                 !is_lvalue_reference_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>> &&
                 detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template constructible_from<T>)
    constexpr Variant(T &&val) noexcept(
        detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template nothrow_constructible_from<T>)
        : storage_(in_place_index<detail::variant_best_alt_v<T, Ts...>>, loia::forward<T>(val)) {}

    template <class T>
        requires(!SameAs<remove_cvref_t<T>, Variant> && !detail::is_in_place_type_v<remove_cvref_t<T>> &&
                 !detail::is_in_place_index_v<remove_cvref_t<T>> && detail::VariantHasBestAlt<T, Ts...> &&
                 is_lvalue_reference_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>> &&
                 detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template constructible_from<T>)
    constexpr Variant(T &&val [[clang::lifetimebound]]) noexcept(
        detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template nothrow_constructible_from<T>)
        : storage_(in_place_index<detail::variant_best_alt_v<T, Ts...>>, loia::forward<T>(val)) {}

    constexpr ~Variant()
        requires(kTrivialDtor)
    = default;

    constexpr ~Variant() { storage_.destroy_active(); }

    constexpr Variant &operator=(const Variant &)
        requires(kTrivialCopyAssign)
    = default;

    constexpr Variant &operator=(const Variant &other) noexcept(
        ((detail::VariantAltTraits<Ts>::nothrow_copy_constructible && detail::VariantAltTraits<Ts>::nothrow_copy_assignable) && ...))
        requires(kCanCopyAssign && !kTrivialCopyAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if (storage_.raw_index() == other.storage_.raw_index()) {
            detail::visit_index<void, kSize>(storage_.raw_index(), [&]<usize I>() {
                if constexpr (detail::VariantAltTraits<__type_pack_element<I, Ts...>>::is_never_alt) {
                    loia::unreachable();
                } else {
                    storage_.template assign_same<I>(other.storage_);
                }
            });
        } else {
            detail::visit_index<void, kSize>(other.storage_.raw_index(), [&]<usize I>() {
                using Ti = __type_pack_element<I, Ts...>;
                if constexpr (detail::VariantAltTraits<Ti>::is_never_alt) {
                    loia::unreachable();
                } else if constexpr (detail::VariantAltTraits<Ti>::is_void_alt) {
                    storage_.destroy_active();
                    storage_.template emplace_into_empty<I>();
                } else if constexpr (detail::VariantAltTraits<Ti>::is_ref_alt) {
                    Ti ref = other.storage_.template get_lref<I>();
                    storage_.destroy_active();
                    storage_.template emplace_into_empty<I>(ref);
                } else if constexpr (is_move_constructible_v<Ti>) {
                    Ti tmp(other.storage_.template get_lref<I>());
                    storage_.destroy_active();
                    storage_.template emplace_into_empty<I>(loia::move(tmp));
                } else {
                    storage_.destroy_active();
                    storage_.template emplace_into_empty<I>(other.storage_.template get_lref<I>());
                }
            });
        }
        return *this;
    }

    Variant &operator=(const Variant &)
        requires(!kCanCopyAssign)
    = delete;

    constexpr Variant &operator=(Variant &&)
        requires(kTrivialMoveAssign)
    = default;

    constexpr Variant &operator=(Variant &&other) noexcept
        requires(kCanMoveAssign && !kTrivialMoveAssign)
    {
        if (this == loia::addressof(other)) return *this;
        if (storage_.raw_index() == other.storage_.raw_index()) {
            detail::visit_index<void, kSize>(storage_.raw_index(), [&]<usize I>() {
                if constexpr (detail::VariantAltTraits<__type_pack_element<I, Ts...>>::is_never_alt) {
                    loia::unreachable();
                } else {
                    storage_.template move_assign_same<I>(other.storage_);
                }
            });
        } else {
            detail::visit_index<void, kSize>(other.storage_.raw_index(), [&]<usize I>() {
                using Ti = __type_pack_element<I, Ts...>;
                if constexpr (detail::VariantAltTraits<Ti>::is_never_alt) {
                    loia::unreachable();
                } else if constexpr (detail::VariantAltTraits<Ti>::is_void_alt) {
                    storage_.destroy_active();
                    storage_.template emplace_into_empty<I>();
                } else if constexpr (detail::VariantAltTraits<Ti>::is_ref_alt) {
                    Ti ref = other.storage_.template get_lref<I>();
                    storage_.destroy_active();
                    storage_.template emplace_into_empty<I>(ref);
                } else {
                    Ti tmp(loia::move(other.storage_.template get_lref<I>()));
                    storage_.destroy_active();
                    storage_.template emplace_into_empty<I>(loia::move(tmp));
                }
            });
        }
        return *this;
    }

    Variant &operator=(Variant &&)
        requires(!kCanMoveAssign)
    = delete;

    template <class T>
        requires(
            !SameAs<remove_cvref_t<T>, Variant> && detail::VariantHasBestAlt<T, Ts...> &&
            !is_lvalue_reference_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>> &&
            detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template constructible_from<T> &&
            detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template assignable_from<T> &&
            (detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::move_constructible ||
             detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>,
                                                          Ts...>>::template nothrow_constructible_from<T>) )
    constexpr Variant &operator=(T &&val) noexcept(
        detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>,
                                                     Ts...>>::template nothrow_constructible_from<T> &&
        detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template nothrow_assignable_from<T>) {
        constexpr usize kJ = detail::variant_best_alt_v<T, Ts...>;
        using Tj = __type_pack_element<kJ, Ts...>;
        if (storage_.raw_index() == kJ) {
            storage_.template assign_value<kJ>(loia::forward<T>(val));
        } else if constexpr (is_move_constructible_v<Tj>) {
            Tj tmp(loia::forward<T>(val));
            storage_.destroy_active();
            storage_.template emplace_into_empty<kJ>(loia::move(tmp));
        } else {
            storage_.destroy_active();
            storage_.template emplace_into_empty<kJ>(loia::forward<T>(val));
        }
        return *this;
    }

    template <class T>
        requires(
            !SameAs<remove_cvref_t<T>, Variant> && detail::VariantHasBestAlt<T, Ts...> &&
            is_lvalue_reference_v<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>> &&
            detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template constructible_from<T> &&
            detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template assignable_from<T>)
    constexpr Variant &operator=(T &&val [[clang::lifetimebound]]) noexcept(
        detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>,
                                                     Ts...>>::template nothrow_constructible_from<T> &&
        detail::VariantAltTraits<__type_pack_element<detail::variant_best_alt_v<T, Ts...>, Ts...>>::template nothrow_assignable_from<T>) {
        constexpr usize kJ = detail::variant_best_alt_v<T, Ts...>;
        using Tj = __type_pack_element<kJ, Ts...>;
        if (storage_.raw_index() == kJ) {
            storage_.template assign_value<kJ>(loia::forward<T>(val));
        } else {
            Tj ref = static_cast<Tj>(loia::forward<T>(val));
            storage_.destroy_active();
            storage_.template emplace_into_empty<kJ>(ref);
        }
        return *this;
    }

    template <usize I, class... Args>
        requires(I < kSize && detail::VariantAltTraits<__type_pack_element<I, Ts...>>::template constructible_from<Args...> &&
                 (detail::VariantAltTraits<__type_pack_element<I, Ts...>>::move_constructible ||
                  detail::VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>) )
    constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type emplace(Args &&...args) noexcept(
        detail::VariantAltTraits<__type_pack_element<I, Ts...>>::template nothrow_constructible_from<Args...>) {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (detail::VariantAltTraits<Ti>::is_void_alt) {
            storage_.destroy_active();
            storage_.template emplace_into_empty<I>();
            return;
        } else if constexpr (detail::VariantAltTraits<Ti>::is_ref_alt) {
            using U = remove_reference_t<Ti>;
            U *p = detail::variant_bind_ref<U>(loia::forward<Args>(args)...);
            storage_.destroy_active();
            return storage_.template emplace_into_empty<I>(*p);
        } else if constexpr (is_move_constructible_v<Ti>) {
            Ti tmp(loia::forward<Args>(args)...);
            storage_.destroy_active();
            return storage_.template emplace_into_empty<I>(loia::move(tmp));
        } else {
            storage_.destroy_active();
            return storage_.template emplace_into_empty<I>(loia::forward<Args>(args)...);
        }
    }

    template <class T, class... Args>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && detail::VariantAltTraits<T>::template constructible_from<Args...> &&
                 (detail::VariantAltTraits<T>::move_constructible ||
                  detail::VariantAltTraits<T>::template nothrow_constructible_from<Args...>) )
    constexpr typename detail::VariantAltTraits<T>::lref_type
    emplace(Args &&...args) noexcept(detail::VariantAltTraits<T>::template nothrow_constructible_from<Args...>) {
        return emplace<detail::variant_find_type_index<T, Ts...>()>(loia::forward<Args>(args)...);
    }

    [[nodiscard]] constexpr usize index() const noexcept { return storage_.raw_index(); }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr bool is() const noexcept {
        return index() == I;
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr bool is() const noexcept {
        constexpr usize kI = detail::variant_find_type_index<T, Ts...>();
        return index() == kI;
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1)
    [[nodiscard]] constexpr bool holds() const noexcept {
        return is<T>();
    }

    template <usize I>
        requires(I < kSize && !is_void_v<__type_pack_element<I, Ts...>> && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::ptr_type get_if() noexcept {
        return index() == I ? loia::addressof(storage_.template get_lref<I>()) : nullptr;
    }

    template <usize I>
        requires(I < kSize && !is_void_v<__type_pack_element<I, Ts...>> && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::cptr_type get_if() const noexcept {
        return index() == I ? loia::addressof(storage_.template get_lref<I>()) : nullptr;
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_void_v<T> && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::ptr_type get_if() noexcept {
        return get_if<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_void_v<T> && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::cptr_type get_if() const noexcept {
        return get_if<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <usize I>
        requires(I < kSize && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type as() & noexcept {
        detail::debug_assert(index() == I);
        return detail::VariantAccess::template get_unchecked<I>(*this);
    }

    template <usize I>
        requires(I < kSize && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::clref_type as() const & noexcept {
        detail::debug_assert(index() == I);
        return detail::VariantAccess::template get_unchecked<I>(*this);
    }

    template <usize I>
        requires(I < kSize && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::rref_type as() && noexcept {
        detail::debug_assert(index() == I);
        return detail::VariantAccess::template get_unchecked<I>(loia::move(*this));
    }

    template <usize I>
        requires(I < kSize && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::crref_type as() const && noexcept {
        detail::debug_assert(index() == I);
        return detail::VariantAccess::template get_unchecked<I>(loia::move(*this));
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::lref_type as() & noexcept {
        return as<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::clref_type as() const & noexcept {
        return as<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::rref_type as() && noexcept {
        return loia::move(*this).template as<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::crref_type as() const && noexcept {
        return loia::move(*this).template as<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <usize I>
        requires(I < kSize && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type get() & noexcept {
        if (index() != I) __builtin_trap();
        return detail::VariantAccess::template get_unchecked<I>(*this);
    }

    template <usize I>
        requires(I < kSize && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::clref_type get() const & noexcept {
        if (index() != I) __builtin_trap();
        return detail::VariantAccess::template get_unchecked<I>(*this);
    }

    template <usize I>
        requires(I < kSize && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::rref_type get() && noexcept {
        if (index() != I) __builtin_trap();
        return detail::VariantAccess::template get_unchecked<I>(loia::move(*this));
    }

    template <usize I>
        requires(I < kSize && !is_never_v<__type_pack_element<I, Ts...>>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::crref_type get() const && noexcept {
        if (index() != I) __builtin_trap();
        return detail::VariantAccess::template get_unchecked<I>(loia::move(*this));
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::lref_type get() & noexcept {
        return get<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::clref_type get() const & noexcept {
        return get<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::rref_type get() && noexcept {
        return loia::move(*this).template get<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <class T>
        requires(detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
    [[nodiscard]] constexpr typename detail::VariantAltTraits<T>::crref_type get() const && noexcept {
        return loia::move(*this).template get<detail::variant_find_type_index<T, Ts...>()>();
    }

    template <class Visitor>
        requires(detail::variant_member_visit_ok<Visitor, Variant &, Ts...>())
    constexpr decltype(auto) visit(Visitor &&vis) &;

    template <class Visitor>
        requires(detail::variant_member_visit_ok<Visitor, const Variant &, Ts...>())
    constexpr decltype(auto) visit(Visitor &&vis) const &;

    template <class Visitor>
        requires(detail::variant_member_visit_ok<Visitor, Variant &&, Ts...>())
    constexpr decltype(auto) visit(Visitor &&vis) &&;

    template <class Visitor>
        requires(detail::variant_member_visit_ok<Visitor, const Variant &&, Ts...>())
    constexpr decltype(auto) visit(Visitor &&vis) const &&;

    template <class R, class Visitor>
        requires(detail::variant_member_visit_r_ok<R, Visitor, Variant &, Ts...>())
    constexpr R visit(Visitor &&vis) &;

    template <class R, class Visitor>
        requires(detail::variant_member_visit_r_ok<R, Visitor, const Variant &, Ts...>())
    constexpr R visit(Visitor &&vis) const &;

    template <class R, class Visitor>
        requires(detail::variant_member_visit_r_ok<R, Visitor, Variant &&, Ts...>())
    constexpr R visit(Visitor &&vis) &&;

    template <class R, class Visitor>
        requires(detail::variant_member_visit_r_ok<R, Visitor, const Variant &&, Ts...>())
    constexpr R visit(Visitor &&vis) const &&;

    template <class Visitor>
        requires(detail::variant_member_visit_idx_ok<Visitor, Variant &, Ts...>())
    constexpr decltype(auto) visit_with_index(Visitor &&vis) &;

    template <class Visitor>
        requires(detail::variant_member_visit_idx_ok<Visitor, const Variant &, Ts...>())
    constexpr decltype(auto) visit_with_index(Visitor &&vis) const &;

    template <class Visitor>
        requires(detail::variant_member_visit_idx_ok<Visitor, Variant &&, Ts...>())
    constexpr decltype(auto) visit_with_index(Visitor &&vis) &&;

    template <class Visitor>
        requires(detail::variant_member_visit_idx_ok<Visitor, const Variant &&, Ts...>())
    constexpr decltype(auto) visit_with_index(Visitor &&vis) const &&;

    template <class R, class Visitor>
        requires(detail::variant_member_visit_idx_r_ok<R, Visitor, Variant &, Ts...>())
    constexpr R visit_with_index(Visitor &&vis) &;

    template <class R, class Visitor>
        requires(detail::variant_member_visit_idx_r_ok<R, Visitor, const Variant &, Ts...>())
    constexpr R visit_with_index(Visitor &&vis) const &;

    template <class R, class Visitor>
        requires(detail::variant_member_visit_idx_r_ok<R, Visitor, Variant &&, Ts...>())
    constexpr R visit_with_index(Visitor &&vis) &&;

    template <class R, class Visitor>
        requires(detail::variant_member_visit_idx_r_ok<R, Visitor, const Variant &&, Ts...>())
    constexpr R visit_with_index(Visitor &&vis) const &&;

    constexpr void swap(Variant &other) noexcept((detail::VariantAltTraits<Ts>::nothrow_swappable && ...))
        requires((detail::VariantAltTraits<Ts>::swappable && ...))
    {
        if (this == loia::addressof(other)) return;
        if constexpr (Meta::kMode == detail::VariantStorageMode::PtrNiche) {
            if (storage_.raw_index() == other.storage_.raw_index()) {
                if (storage_.ptr_ != nullptr) {
                    loia::swap(storage_.ptr_, other.storage_.ptr_);
                } else {
                    storage_.template swap_same<Storage::kEmptyIdx>(other.storage_);
                }
            } else {
                loia::swap(storage_.ptr_, other.storage_.ptr_);
            }
            return;
        } else if constexpr (Meta::kMode == detail::VariantStorageMode::AllEmpty) {
            if (storage_.index_ == other.storage_.index_) {
                detail::visit_index<void, kSize>(storage_.raw_index(), [&]<usize I>() {
                    if constexpr (detail::VariantAltTraits<__type_pack_element<I, Ts...>>::is_never_alt) {
                        loia::unreachable();
                    } else {
                        storage_.template swap_same<I>(other.storage_);
                    }
                });
            } else {
                loia::swap(storage_.index_, other.storage_.index_);
            }
            return;
        } else {
            if (storage_.raw_index() == other.storage_.raw_index()) {
                detail::visit_index<void, kSize>(storage_.raw_index(), [&]<usize I>() {
                    if constexpr (detail::VariantAltTraits<__type_pack_element<I, Ts...>>::is_never_alt) {
                        loia::unreachable();
                    } else {
                        storage_.template swap_same<I>(other.storage_);
                    }
                });
                return;
            }
            Variant tmp(loia::move(other));
            other.storage_.destroy_active();
            other.move_from_other_into_empty(*this);
            storage_.destroy_active();
            move_from_other_into_empty(tmp);
        }
    }

private:
    constexpr void move_from_other_into_empty(Variant &other) noexcept {
        detail::visit_index<void, kSize>(other.storage_.raw_index(), [&]<usize I>() {
            using Ti = __type_pack_element<I, Ts...>;
            if constexpr (detail::VariantAltTraits<Ti>::is_never_alt) {
                loia::unreachable();
            } else if constexpr (detail::VariantAltTraits<Ti>::is_void_alt) {
                storage_.template emplace_into_empty<I>();
            } else if constexpr (detail::VariantAltTraits<Ti>::is_ref_alt) {
                storage_.template emplace_into_empty<I>(other.storage_.template get_lref<I>());
            } else {
                storage_.template emplace_into_empty<I>(loia::move(other.storage_.template get_lref<I>()));
            }
        });
    }

    Storage storage_;
};

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1)
[[nodiscard]] constexpr bool holds_alternative(const Variant<Ts...> &v) noexcept {
    return v.template is<T>();
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type get(Variant<Ts...> &v) noexcept {
    return v.template get<I>();
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::clref_type get(const Variant<Ts...> &v) noexcept {
    return v.template get<I>();
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::rref_type get(Variant<Ts...> &&v) noexcept {
    return loia::move(v).template get<I>();
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::crref_type
get(const Variant<Ts...> &&v) noexcept {
    return loia::move(v).template get<I>();
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::lref_type get(Variant<Ts...> &v) noexcept {
    return v.template get<T>();
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::clref_type get(const Variant<Ts...> &v) noexcept {
    return v.template get<T>();
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::rref_type get(Variant<Ts...> &&v) noexcept {
    return loia::move(v).template get<T>();
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::crref_type get(const Variant<Ts...> &&v) noexcept {
    return loia::move(v).template get<T>();
}

// Debug-asserted unchecked getters (zero runtime branch in release builds).
template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::lref_type unsafe_get(Variant<Ts...> &v) noexcept {
    return v.template as<I>();
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::clref_type
unsafe_get(const Variant<Ts...> &v) noexcept {
    return v.template as<I>();
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::rref_type
unsafe_get(Variant<Ts...> &&v) noexcept {
    return loia::move(v).template as<I>();
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::crref_type
unsafe_get(const Variant<Ts...> &&v) noexcept {
    return loia::move(v).template as<I>();
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::lref_type unsafe_get(Variant<Ts...> &v) noexcept {
    return v.template as<T>();
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::clref_type unsafe_get(const Variant<Ts...> &v) noexcept {
    return v.template as<T>();
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::rref_type unsafe_get(Variant<Ts...> &&v) noexcept {
    return loia::move(v).template as<T>();
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::crref_type unsafe_get(const Variant<Ts...> &&v) noexcept {
    return loia::move(v).template as<T>();
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_void_v<__type_pack_element<I, Ts...>> &&
             !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::ptr_type get_if(Variant<Ts...> *v) noexcept {
    return v != nullptr ? v->template get_if<I>() : nullptr;
}

template <usize I, class... Ts>
    requires(ValidVariantTypes<Ts...> && I < sizeof...(Ts) && !is_void_v<__type_pack_element<I, Ts...>> &&
             !is_never_v<__type_pack_element<I, Ts...>>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<__type_pack_element<I, Ts...>>::cptr_type
get_if(const Variant<Ts...> *v) noexcept {
    return v != nullptr ? v->template get_if<I>() : nullptr;
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_void_v<T> && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::ptr_type get_if(Variant<Ts...> *v) noexcept {
    return loia::get_if<detail::variant_find_type_index<T, Ts...>()>(v);
}

template <class T, class... Ts>
    requires(ValidVariantTypes<Ts...> && detail::variant_type_count_v<T, Ts...> == 1 && !is_void_v<T> && !is_never_v<T>)
[[nodiscard]] constexpr typename detail::VariantAltTraits<T>::cptr_type get_if(const Variant<Ts...> *v) noexcept {
    return loia::get_if<detail::variant_find_type_index<T, Ts...>()>(v);
}

namespace detail {

template <class Var>
struct VariantFirstLiveHelper;

template <class... Ts>
    requires ValidVariantTypes<Ts...>
struct VariantFirstLiveHelper<Variant<Ts...>> {
    static constexpr usize index = variant_first_live_index<Ts...>();
};

template <class Var>
inline constexpr usize variant_first_live_v = VariantFirstLiveHelper<remove_cvref_t<Var>>::index;

template <usize I, class Var>
using visit_alt_arg_t = decltype(VariantAccess::template get_visit_arg<I>(loia::declval<Var>()));

template <usize I, class Var>
using visit_alt_info_t = VariantAlternativeInfo<I, variant_alternative_t<I, remove_cvref_t<Var>>>;

template <bool RequireExact, class R, class BranchRet>
inline constexpr bool visit_branch_return_ok_v =
    RequireExact ?
        is_same_v<R, BranchRet> :
        (is_void_v<R> || (is_convertible_v<BranchRet, R> && (!is_reference_v<R> || !reference_converts_from_temporary_v<R, BranchRet>) ));

template <class...>
struct VisitTypeList {};

template <bool RequireExact, class R, class Visitor, class BoundList, class... RestVars>
struct VisitCheck;

template <bool RequireExact, class R, class Visitor, class... BoundArgs>
struct VisitCheck<RequireExact, R, Visitor, VisitTypeList<BoundArgs...>> {
    static constexpr bool value = []() consteval {
        if constexpr (!is_invocable_v<Visitor, BoundArgs...>) {
            return false;
        } else {
            return visit_branch_return_ok_v<RequireExact, R, invoke_result_t<Visitor, BoundArgs...>>;
        }
    }();
};

template <bool RequireExact, class R, class Visitor, class... BoundArgs, class V1, class... RestVars>
struct VisitCheck<RequireExact, R, Visitor, VisitTypeList<BoundArgs...>, V1, RestVars...> {
    template <usize I>
    static consteval bool check_one() noexcept {
        using AltT = variant_alternative_t<I, remove_cvref_t<V1>>;
        if constexpr (is_never_v<AltT>) {
            return true;
        } else {
            return VisitCheck<RequireExact, R, Visitor, VisitTypeList<BoundArgs..., visit_alt_arg_t<I, V1>>, RestVars...>::value;
        }
    }

    template <usize... Is>
    static consteval bool check_all(IndexSeq<Is...>) noexcept {
        return (check_one<Is>() && ...);
    }

    static constexpr bool value = check_all(MakeIndexSeq<variant_size_v<remove_cvref_t<V1>>>{});
};

template <bool RequireExact, class R, class Visitor, class Var>
struct VisitWithIndexCheck {
    template <usize I>
    static consteval bool check_one() noexcept {
        using AltT = variant_alternative_t<I, remove_cvref_t<Var>>;
        if constexpr (is_never_v<AltT>) {
            return true;
        } else if constexpr (!is_invocable_v<Visitor, visit_alt_arg_t<I, Var>, visit_alt_info_t<I, Var>>) {
            return false;
        } else {
            return visit_branch_return_ok_v<RequireExact, R, invoke_result_t<Visitor, visit_alt_arg_t<I, Var>, visit_alt_info_t<I, Var>>>;
        }
    }

    template <usize... Is>
    static consteval bool check_all(IndexSeq<Is...>) noexcept {
        return (check_one<Is>() && ...);
    }

    static constexpr bool value = check_all(MakeIndexSeq<variant_size_v<remove_cvref_t<Var>>>{});
};

template <class R, class Visitor, class V1, class... Rest>
constexpr R visit_multi(Visitor &&vis, V1 &&v1, Rest &&...rest) {
    using V1Clean = remove_cvref_t<V1>;
    constexpr usize kN = variant_size_v<V1Clean>;
    return visit_index<R, kN>(v1.index(), [&]<usize I>() -> R {
        using AltT = variant_alternative_t<I, V1Clean>;
        if constexpr (is_never_v<AltT>) {
            loia::unreachable();
        } else if constexpr (sizeof...(Rest) == 0) {
            if constexpr (is_void_v<R>) {
                loia::invoke(loia::forward<Visitor>(vis), VariantAccess::template get_visit_arg<I>(loia::forward<V1>(v1)));
                return;
            } else {
                return loia::invoke(loia::forward<Visitor>(vis), VariantAccess::template get_visit_arg<I>(loia::forward<V1>(v1)));
            }
        } else {
            decltype(auto) elem = VariantAccess::template get_visit_arg<I>(loia::forward<V1>(v1));
            auto bound = [&]<class... TailArgs>(TailArgs &&...tail_args) -> decltype(auto) {
                return loia::invoke(loia::forward<Visitor>(vis), static_cast<decltype(elem)>(elem), loia::forward<TailArgs>(tail_args)...);
            };
            return visit_multi<R>(bound, loia::forward<Rest>(rest)...);
        }
    });
}

template <class R, class Visitor, class Var>
constexpr R visit_with_index_impl(Visitor &&vis, Var &&var) {
    using VarClean = remove_cvref_t<Var>;
    constexpr usize kN = variant_size_v<VarClean>;
    return visit_index<R, kN>(var.index(), [&]<usize I>() -> R {
        using AltT = variant_alternative_t<I, VarClean>;
        if constexpr (is_never_v<AltT>) {
            loia::unreachable();
        } else {
            using Info = VariantAlternativeInfo<I, AltT>;
            if constexpr (is_void_v<R>) {
                loia::invoke(loia::forward<Visitor>(vis), VariantAccess::template get_visit_arg<I>(loia::forward<Var>(var)), Info{});
                return;
            } else {
                return loia::invoke(loia::forward<Visitor>(vis), VariantAccess::template get_visit_arg<I>(loia::forward<Var>(var)), Info{});
            }
        }
    });
}

} // namespace detail

template <class Visitor>
    requires(is_invocable_v<Visitor>)
constexpr decltype(auto) visit(Visitor &&vis) {
    return loia::invoke(loia::forward<Visitor>(vis));
}

template <class Visitor, class... Vars>
    requires(sizeof...(Vars) >= 1 && (detail::is_variant_v<remove_cvref_t<Vars>> && ...) &&
             is_invocable_v<Visitor, detail::visit_alt_arg_t<detail::variant_first_live_v<Vars>, Vars>...> &&
             detail::VisitCheck<true, invoke_result_t<Visitor, detail::visit_alt_arg_t<detail::variant_first_live_v<Vars>, Vars>...>,
                                Visitor, detail::VisitTypeList<>, Vars...>::value)
constexpr decltype(auto) visit(Visitor &&vis, Vars &&...vars) {
    using R = invoke_result_t<Visitor, detail::visit_alt_arg_t<detail::variant_first_live_v<Vars>, Vars>...>;
    return detail::visit_multi<R>(loia::forward<Visitor>(vis), loia::forward<Vars>(vars)...);
}

template <class R, class Visitor>
    requires(is_invocable_v<Visitor> && detail::visit_branch_return_ok_v<false, R, invoke_result_t<Visitor>>)
constexpr R visit(Visitor &&vis) {
    if constexpr (is_void_v<R>) {
        loia::invoke(loia::forward<Visitor>(vis));
        return;
    } else {
        return loia::invoke(loia::forward<Visitor>(vis));
    }
}

template <class R, class Visitor, class... Vars>
    requires(sizeof...(Vars) >= 1 && (detail::is_variant_v<remove_cvref_t<Vars>> && ...) &&
             detail::VisitCheck<false, R, Visitor, detail::VisitTypeList<>, Vars...>::value)
constexpr R visit(Visitor &&vis, Vars &&...vars) {
    return detail::visit_multi<R>(loia::forward<Visitor>(vis), loia::forward<Vars>(vars)...);
}

template <class Visitor, class Var>
    requires(detail::is_variant_v<remove_cvref_t<Var>> &&
             is_invocable_v<Visitor, detail::visit_alt_arg_t<detail::variant_first_live_v<Var>, Var>,
                            detail::visit_alt_info_t<detail::variant_first_live_v<Var>, Var>> &&
             detail::VisitWithIndexCheck<true,
                                         invoke_result_t<Visitor, detail::visit_alt_arg_t<detail::variant_first_live_v<Var>, Var>,
                                                         detail::visit_alt_info_t<detail::variant_first_live_v<Var>, Var>>,
                                         Visitor, Var>::value)
constexpr decltype(auto) visit_with_index(Visitor &&vis, Var &&var) {
    using R = invoke_result_t<Visitor, detail::visit_alt_arg_t<detail::variant_first_live_v<Var>, Var>,
                              detail::visit_alt_info_t<detail::variant_first_live_v<Var>, Var>>;
    return detail::visit_with_index_impl<R>(loia::forward<Visitor>(vis), loia::forward<Var>(var));
}

template <class R, class Visitor, class Var>
    requires(detail::is_variant_v<remove_cvref_t<Var>> && detail::VisitWithIndexCheck<false, R, Visitor, Var>::value)
constexpr R visit_with_index(Visitor &&vis, Var &&var) {
    return detail::visit_with_index_impl<R>(loia::forward<Visitor>(vis), loia::forward<Var>(var));
}

// Member visit / visit_with_index definitions.

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class Visitor>
    requires(detail::variant_member_visit_ok<Visitor, Variant<Ts...> &, Ts...>())
constexpr decltype(auto) Variant<Ts...>::visit(Visitor &&vis) & {
    return loia::visit(loia::forward<Visitor>(vis), *this);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class Visitor>
    requires(detail::variant_member_visit_ok<Visitor, const Variant<Ts...> &, Ts...>())
constexpr decltype(auto) Variant<Ts...>::visit(Visitor &&vis) const & {
    return loia::visit(loia::forward<Visitor>(vis), *this);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class Visitor>
    requires(detail::variant_member_visit_ok<Visitor, Variant<Ts...> &&, Ts...>())
constexpr decltype(auto) Variant<Ts...>::visit(Visitor &&vis) && {
    return loia::visit(loia::forward<Visitor>(vis), loia::move(*this));
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class Visitor>
    requires(detail::variant_member_visit_ok<Visitor, const Variant<Ts...> &&, Ts...>())
constexpr decltype(auto) Variant<Ts...>::visit(Visitor &&vis) const && {
    return loia::visit(loia::forward<Visitor>(vis), loia::move(*this));
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class R, class Visitor>
    requires(detail::variant_member_visit_r_ok<R, Visitor, Variant<Ts...> &, Ts...>())
constexpr R Variant<Ts...>::visit(Visitor &&vis) & {
    return loia::visit<R>(loia::forward<Visitor>(vis), *this);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class R, class Visitor>
    requires(detail::variant_member_visit_r_ok<R, Visitor, const Variant<Ts...> &, Ts...>())
constexpr R Variant<Ts...>::visit(Visitor &&vis) const & {
    return loia::visit<R>(loia::forward<Visitor>(vis), *this);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class R, class Visitor>
    requires(detail::variant_member_visit_r_ok<R, Visitor, Variant<Ts...> &&, Ts...>())
constexpr R Variant<Ts...>::visit(Visitor &&vis) && {
    return loia::visit<R>(loia::forward<Visitor>(vis), loia::move(*this));
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class R, class Visitor>
    requires(detail::variant_member_visit_r_ok<R, Visitor, const Variant<Ts...> &&, Ts...>())
constexpr R Variant<Ts...>::visit(Visitor &&vis) const && {
    return loia::visit<R>(loia::forward<Visitor>(vis), loia::move(*this));
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class Visitor>
    requires(detail::variant_member_visit_idx_ok<Visitor, Variant<Ts...> &, Ts...>())
constexpr decltype(auto) Variant<Ts...>::visit_with_index(Visitor &&vis) & {
    return loia::visit_with_index(loia::forward<Visitor>(vis), *this);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class Visitor>
    requires(detail::variant_member_visit_idx_ok<Visitor, const Variant<Ts...> &, Ts...>())
constexpr decltype(auto) Variant<Ts...>::visit_with_index(Visitor &&vis) const & {
    return loia::visit_with_index(loia::forward<Visitor>(vis), *this);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class Visitor>
    requires(detail::variant_member_visit_idx_ok<Visitor, Variant<Ts...> &&, Ts...>())
constexpr decltype(auto) Variant<Ts...>::visit_with_index(Visitor &&vis) && {
    return loia::visit_with_index(loia::forward<Visitor>(vis), loia::move(*this));
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class Visitor>
    requires(detail::variant_member_visit_idx_ok<Visitor, const Variant<Ts...> &&, Ts...>())
constexpr decltype(auto) Variant<Ts...>::visit_with_index(Visitor &&vis) const && {
    return loia::visit_with_index(loia::forward<Visitor>(vis), loia::move(*this));
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class R, class Visitor>
    requires(detail::variant_member_visit_idx_r_ok<R, Visitor, Variant<Ts...> &, Ts...>())
constexpr R Variant<Ts...>::visit_with_index(Visitor &&vis) & {
    return loia::visit_with_index<R>(loia::forward<Visitor>(vis), *this);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class R, class Visitor>
    requires(detail::variant_member_visit_idx_r_ok<R, Visitor, const Variant<Ts...> &, Ts...>())
constexpr R Variant<Ts...>::visit_with_index(Visitor &&vis) const & {
    return loia::visit_with_index<R>(loia::forward<Visitor>(vis), *this);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class R, class Visitor>
    requires(detail::variant_member_visit_idx_r_ok<R, Visitor, Variant<Ts...> &&, Ts...>())
constexpr R Variant<Ts...>::visit_with_index(Visitor &&vis) && {
    return loia::visit_with_index<R>(loia::forward<Visitor>(vis), loia::move(*this));
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
template <class R, class Visitor>
    requires(detail::variant_member_visit_idx_r_ok<R, Visitor, const Variant<Ts...> &&, Ts...>())
constexpr R Variant<Ts...>::visit_with_index(Visitor &&vis) const && {
    return loia::visit_with_index<R>(loia::forward<Visitor>(vis), loia::move(*this));
}

template <class... Ts>
    requires(ValidVariantTypes<Ts...> && requires(Variant<Ts...> &a, Variant<Ts...> &b) { a.swap(b); })
constexpr void swap(Variant<Ts...> &lhs, Variant<Ts...> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class... Ts>
    requires(ValidVariantTypes<Ts...> && (detail::VariantAltTraits<Ts>::nothrow_eq_comparable && ...))
[[nodiscard]] constexpr bool operator==(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) noexcept {
    if (lhs.index() != rhs.index()) return false;
    return detail::visit_index<bool, sizeof...(Ts)>(lhs.index(), [&]<usize I>() -> bool {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (is_never_v<Ti>) {
            loia::unreachable();
        } else if constexpr (is_void_v<Ti>) {
            return true;
        } else {
            return static_cast<bool>(static_cast<const remove_reference_t<Ti> &>(detail::VariantAccess::template get_unchecked<I>(lhs)) ==
                                     static_cast<const remove_reference_t<Ti> &>(detail::VariantAccess::template get_unchecked<I>(rhs)));
        }
    });
}

template <class... Ts>
    requires(ValidVariantTypes<Ts...> && (detail::VariantAltTraits<Ts>::nothrow_eq_comparable && ...))
[[nodiscard]] constexpr bool operator!=(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) noexcept {
    return !(lhs == rhs);
}

template <class... Ts>
    requires(ValidVariantTypes<Ts...> && (detail::VariantAltTraits<Ts>::nothrow_lt_comparable && ...))
[[nodiscard]] constexpr bool operator<(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) noexcept {
    if (lhs.index() < rhs.index()) return true;
    if (lhs.index() > rhs.index()) return false;
    return detail::visit_index<bool, sizeof...(Ts)>(lhs.index(), [&]<usize I>() -> bool {
        using Ti = __type_pack_element<I, Ts...>;
        if constexpr (is_never_v<Ti>) {
            loia::unreachable();
        } else if constexpr (is_void_v<Ti>) {
            return false;
        } else {
            return static_cast<bool>(static_cast<const remove_reference_t<Ti> &>(detail::VariantAccess::template get_unchecked<I>(lhs)) <
                                     static_cast<const remove_reference_t<Ti> &>(detail::VariantAccess::template get_unchecked<I>(rhs)));
        }
    });
}

template <class... Ts>
    requires(ValidVariantTypes<Ts...> && (detail::VariantAltTraits<Ts>::nothrow_lt_comparable && ...))
[[nodiscard]] constexpr bool operator<=(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) noexcept {
    return !(rhs < lhs);
}

template <class... Ts>
    requires(ValidVariantTypes<Ts...> && (detail::VariantAltTraits<Ts>::nothrow_lt_comparable && ...))
[[nodiscard]] constexpr bool operator>(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) noexcept {
    return rhs < lhs;
}

template <class... Ts>
    requires(ValidVariantTypes<Ts...> && (detail::VariantAltTraits<Ts>::nothrow_lt_comparable && ...))
[[nodiscard]] constexpr bool operator>=(const Variant<Ts...> &lhs, const Variant<Ts...> &rhs) noexcept {
    return !(lhs < rhs);
}

template <class... Ts>
    requires ValidVariantTypes<Ts...>
struct IsTriviallyRelocatable<Variant<Ts...>> : bool_constant<(detail::VariantAltTraits<Ts>::trivially_relocatable && ...)> {};

} // namespace loia

// === expected ===
export namespace loia {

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
struct ExpectedEmptyPairBase<T, E, false> : remove_const_t<T>, remove_const_t<E> {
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

    LOIA_NO_UNIQUE_ADDRESS Inner inner_{};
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
    LOIA_NO_UNIQUE_ADDRESS ExpectedEmptyPairBase<T, E> pair_{};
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
    LOIA_NO_UNIQUE_ADDRESS ExpectedEmptyErrBase<E> err_{};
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
    LOIA_NO_UNIQUE_ADDRESS ExpectedEmptyErrBase<E> err_{};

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

// === error_set ===
export namespace loia {

namespace detail {

template <class... Ts>
inline constexpr bool error_set_all_unique_v = ((variant_type_count_v<Ts, Ts...> == 1) && ...);

} // namespace detail

template <class T>
concept ErrorSetElement = SingleObjectType<T> && !is_never_v<T>;

template <class... Es>
concept ValidErrorSetTypes = sizeof...(Es) > 0 && sizeof...(Es) < 65535 && detail::error_set_all_unique_v<Es...> &&
                             (ErrorSetElement<Es> && ...);

template <class... Es>
    requires ValidErrorSetTypes<Es...>
class ErrorSet;

namespace detail {

template <class T>
inline constexpr bool is_error_set_v = false;

template <class... Es>
    requires ValidErrorSetTypes<Es...>
inline constexpr bool is_error_set_v<ErrorSet<Es...>> = true;

// Map a source error alternative SrcAlt (with value-category ref SrcRef) into ErrorSet<Dsts...>:
// prefers exact type match (preserving cv), then cv-stripped match, then Variant overload resolution.
template <class SrcAlt, class SrcRef, class... Dsts>
consteval usize error_set_target_index() {
    if constexpr (variant_type_count_v<SrcAlt, Dsts...> == 1) {
        return variant_find_type_index<SrcAlt, Dsts...>();
    } else if constexpr (variant_type_count_v<remove_cv_t<SrcAlt>, Dsts...> == 1) {
        return variant_find_type_index<remove_cv_t<SrcAlt>, Dsts...>();
    } else if constexpr (VariantHasBestAlt<SrcRef, Dsts...>) {
        return variant_best_alt_v<SrcRef, Dsts...>;
    } else {
        return kVariantNpos;
    }
}

template <class SrcAlt, class SrcRef, class... Dsts>
consteval bool error_set_elem_constructible() {
    constexpr usize kIdx = error_set_target_index<SrcAlt, SrcRef, Dsts...>();
    if constexpr (kIdx == kVariantNpos) {
        return false;
    } else {
        return is_constructible_v<__type_pack_element<kIdx, Dsts...>, SrcRef>;
    }
}

template <class SrcAlt, class SrcRef, class... Dsts>
consteval bool error_set_elem_convertible() {
    constexpr usize kIdx = error_set_target_index<SrcAlt, SrcRef, Dsts...>();
    if constexpr (kIdx == kVariantNpos) {
        return false;
    } else {
        return is_convertible_v<SrcRef, __type_pack_element<kIdx, Dsts...>>;
    }
}

template <class SrcAlt, class SrcRef, class... Dsts>
consteval bool error_set_elem_nothrow() {
    constexpr usize kIdx = error_set_target_index<SrcAlt, SrcRef, Dsts...>();
    if constexpr (kIdx == kVariantNpos) {
        return false;
    } else {
        return is_nothrow_constructible_v<__type_pack_element<kIdx, Dsts...>, SrcRef>;
    }
}

template <class... Ts>
struct ErrorSetList {};

template <class List>
struct ErrorSetFromList;

template <class... Es>
    requires ValidErrorSetTypes<Es...>
struct ErrorSetFromList<ErrorSetList<Es...>> {
    using type = ErrorSet<Es...>;
};

template <class List, class T>
struct ErrorSetAppendUnique;

template <class... Es, class T>
struct ErrorSetAppendUnique<ErrorSetList<Es...>, T> {
    using type = conditional_t<(is_same_v<T, Es> || ...), ErrorSetList<Es...>, ErrorSetList<Es..., T>>;
};

template <class Acc, class... Items>
struct ErrorSetMerge;

template <class Acc>
struct ErrorSetMerge<Acc> {
    using type = Acc;
};

template <class Acc, class Head, class... Tail>
struct ErrorSetMerge<Acc, Head, Tail...> {
    using Next = typename ErrorSetAppendUnique<Acc, Head>::type;
    using type = typename ErrorSetMerge<Next, Tail...>::type;
};

template <class Acc, class... Inner, class... Tail>
    requires ValidErrorSetTypes<Inner...>
struct ErrorSetMerge<Acc, ErrorSet<Inner...>, Tail...> {
    using Next = typename ErrorSetMerge<Acc, Inner...>::type;
    using type = typename ErrorSetMerge<Next, Tail...>::type;
};

} // namespace detail

// Type-level union of ErrorSet instantiations and/or bare error types (deduplicated, order-preserving).
template <class... Items>
using ErrorSetUnion = typename detail::ErrorSetFromList<typename detail::ErrorSetMerge<detail::ErrorSetList<>, Items...>::type>::type;

// Discriminated union of unique error types with automatic subset/reordered set widening.
// Stores a loia::Variant<Es...>, inheriting 1-byte storage for empty error sets, balanced
// binary-tree storage for payload errors, and switch-based visitation.
template <class... Es>
    requires ValidErrorSetTypes<Es...>
class ErrorSet {
    template <class... Gs>
        requires ValidErrorSetTypes<Gs...>
    friend class ErrorSet;

public:
    using variant_type = Variant<Es...>;
    static constexpr usize kSize = sizeof...(Es);

    constexpr ErrorSet() noexcept(is_nothrow_default_constructible_v<variant_type>)
        requires(is_default_constructible_v<variant_type>)
    = default;

    constexpr ErrorSet(const ErrorSet &) = default;
    constexpr ErrorSet(ErrorSet &&) = default;
    constexpr ErrorSet &operator=(const ErrorSet &) = default;
    constexpr ErrorSet &operator=(ErrorSet &&) = default;
    constexpr ~ErrorSet() = default;

    template <usize I, class... Args>
        requires(I < kSize && is_constructible_v<__type_pack_element<I, Es...>, Args...>)
    constexpr explicit ErrorSet(InPlaceIndexT<I>,
                                Args &&...args) noexcept(is_nothrow_constructible_v<__type_pack_element<I, Es...>, Args...>)
        : storage_(in_place_index<I>, loia::forward<Args>(args)...) {}

    template <class E, class... Args>
        requires(detail::variant_type_count_v<E, Es...> == 1 && is_constructible_v<E, Args...>)
    constexpr explicit ErrorSet(InPlaceTypeT<E>, Args &&...args) noexcept(is_nothrow_constructible_v<E, Args...>)
        : storage_(in_place_type<E>, loia::forward<Args>(args)...) {}

    // Bare error construction (e.g. ErrA -> ErrorSet<ErrA, ErrB>).
    template <class T>
        requires(!SameAs<remove_cvref_t<T>, ErrorSet> && !detail::is_error_set_v<remove_cvref_t<T>> &&
                 !detail::is_in_place_type_v<remove_cvref_t<T>> && !detail::is_in_place_index_v<remove_cvref_t<T>> &&
                 detail::error_set_elem_constructible<remove_reference_t<T>, T, Es...>())
    constexpr explicit(!detail::error_set_elem_convertible<remove_reference_t<T>, T, Es...>())
        ErrorSet(T &&err) noexcept(detail::error_set_elem_nothrow<remove_reference_t<T>, T, Es...>())
        : storage_(in_place_index<detail::error_set_target_index<remove_reference_t<T>, T, Es...>()>, loia::forward<T>(err)) {}

    // Subset / reordered ErrorSet widening (e.g. ErrorSet<B> -> ErrorSet<A, B, C>).
    template <class... Gs>
        requires(ValidErrorSetTypes<Gs...> && !SameAs<ErrorSet<Gs...>, ErrorSet> &&
                 (detail::error_set_elem_constructible<Gs, const Gs &, Es...>() && ...))
    constexpr explicit(!(detail::error_set_elem_convertible<Gs, const Gs &, Es...>() && ...))
        ErrorSet(const ErrorSet<Gs...> &other) noexcept((detail::error_set_elem_nothrow<Gs, const Gs &, Es...>() && ...))
        : storage_(construct_from_subset(other)) {}

    template <class... Gs>
        requires(ValidErrorSetTypes<Gs...> && !SameAs<ErrorSet<Gs...>, ErrorSet> &&
                 (detail::error_set_elem_constructible<Gs, Gs &&, Es...>() && ...))
    constexpr explicit(!(detail::error_set_elem_convertible<Gs, Gs &&, Es...>() && ...))
        ErrorSet(ErrorSet<Gs...> &&other) noexcept((detail::error_set_elem_nothrow<Gs, Gs &&, Es...>() && ...))
        : storage_(construct_from_subset(loia::move(other))) {}

    template <class T>
        requires(!SameAs<remove_cvref_t<T>, ErrorSet> && !detail::is_error_set_v<remove_cvref_t<T>> &&
                 detail::error_set_elem_constructible<remove_reference_t<T>, T, Es...>() &&
                 is_assignable_v<__type_pack_element<detail::error_set_target_index<remove_reference_t<T>, T, Es...>(), Es...> &, T>)
    constexpr ErrorSet &operator=(T &&err) noexcept(
        is_nothrow_assignable_v<__type_pack_element<detail::error_set_target_index<remove_reference_t<T>, T, Es...>(), Es...> &, T> &&
        noexcept(loia::declval<variant_type &>().template emplace<detail::error_set_target_index<remove_reference_t<T>, T, Es...>()>(
            loia::forward<T>(err)))) {
        constexpr usize kTarget = detail::error_set_target_index<remove_reference_t<T>, T, Es...>();
        if (storage_.index() == kTarget) {
            storage_.template as<kTarget>() = loia::forward<T>(err);
        } else {
            storage_.template emplace<kTarget>(loia::forward<T>(err));
        }
        return *this;
    }

    template <class... Gs>
        requires(ValidErrorSetTypes<Gs...> && !SameAs<ErrorSet<Gs...>, ErrorSet> &&
                 (detail::error_set_elem_constructible<Gs, const Gs &, Es...>() && ...) && is_move_assignable_v<variant_type>)
    constexpr ErrorSet &operator=(const ErrorSet<Gs...> &other) noexcept((detail::error_set_elem_nothrow<Gs, const Gs &, Es...>() && ...)) {
        storage_ = construct_from_subset(other);
        return *this;
    }

    template <class... Gs>
        requires(ValidErrorSetTypes<Gs...> && !SameAs<ErrorSet<Gs...>, ErrorSet> &&
                 (detail::error_set_elem_constructible<Gs, Gs &&, Es...>() && ...) && is_move_assignable_v<variant_type>)
    constexpr ErrorSet &operator=(ErrorSet<Gs...> &&other) noexcept((detail::error_set_elem_nothrow<Gs, Gs &&, Es...>() && ...)) {
        storage_ = construct_from_subset(loia::move(other));
        return *this;
    }

    template <usize I, class... Args>
        requires(I < kSize && is_constructible_v<__type_pack_element<I, Es...>, Args...>)
    constexpr __type_pack_element<I, Es...> &
    emplace(Args &&...args) noexcept(noexcept(storage_.template emplace<I>(loia::forward<Args>(args)...))) {
        return storage_.template emplace<I>(loia::forward<Args>(args)...);
    }

    template <class E, class... Args>
        requires(detail::variant_type_count_v<E, Es...> == 1 && is_constructible_v<E, Args...>)
    constexpr E &emplace(Args &&...args) noexcept(noexcept(storage_.template emplace<E>(loia::forward<Args>(args)...))) {
        return storage_.template emplace<E>(loia::forward<Args>(args)...);
    }

    [[nodiscard]] constexpr usize index() const noexcept { return storage_.index(); }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr bool is() const noexcept {
        return storage_.template is<I>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr bool is() const noexcept {
        return storage_.template is<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr bool holds() const noexcept {
        return storage_.template holds<E>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> *get_if() noexcept {
        return storage_.template get_if<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> *get_if() const noexcept {
        return storage_.template get_if<I>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E *get_if() noexcept {
        return storage_.template get_if<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E *get_if() const noexcept {
        return storage_.template get_if<E>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> &as() & noexcept {
        return storage_.template as<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> &as() const & noexcept {
        return storage_.template as<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> &&as() && noexcept {
        return loia::move(storage_).template as<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> &&as() const && noexcept {
        return loia::move(storage_).template as<I>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E &as() & noexcept {
        return storage_.template as<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E &as() const & noexcept {
        return storage_.template as<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E &&as() && noexcept {
        return loia::move(storage_).template as<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E &&as() const && noexcept {
        return loia::move(storage_).template as<E>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> &get() & noexcept {
        return storage_.template get<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> &get() const & noexcept {
        return storage_.template get<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr __type_pack_element<I, Es...> &&get() && noexcept {
        return loia::move(storage_).template get<I>();
    }

    template <usize I>
        requires(I < kSize)
    [[nodiscard]] constexpr const __type_pack_element<I, Es...> &&get() const && noexcept {
        return loia::move(storage_).template get<I>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E &get() & noexcept {
        return storage_.template get<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E &get() const & noexcept {
        return storage_.template get<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr E &&get() && noexcept {
        return loia::move(storage_).template get<E>();
    }

    template <class E>
        requires(detail::variant_type_count_v<E, Es...> == 1)
    [[nodiscard]] constexpr const E &&get() const && noexcept {
        return loia::move(storage_).template get<E>();
    }

    template <class Visitor>
        requires requires(Visitor &&vis, variant_type &s) { loia::visit(loia::forward<Visitor>(vis), s); }
    constexpr decltype(auto) visit(Visitor &&vis) & {
        return storage_.visit(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, const variant_type &s) { loia::visit(loia::forward<Visitor>(vis), s); }
    constexpr decltype(auto) visit(Visitor &&vis) const & {
        return storage_.visit(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, variant_type &&s) { loia::visit(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr decltype(auto) visit(Visitor &&vis) && {
        return loia::move(storage_).visit(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, const variant_type &&s) { loia::visit(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr decltype(auto) visit(Visitor &&vis) const && {
        return loia::move(storage_).visit(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, variant_type &s) { loia::visit<R>(loia::forward<Visitor>(vis), s); }
    constexpr R visit(Visitor &&vis) & {
        return storage_.template visit<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, const variant_type &s) { loia::visit<R>(loia::forward<Visitor>(vis), s); }
    constexpr R visit(Visitor &&vis) const & {
        return storage_.template visit<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, variant_type &&s) { loia::visit<R>(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr R visit(Visitor &&vis) && {
        return loia::move(storage_).template visit<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, const variant_type &&s) { loia::visit<R>(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr R visit(Visitor &&vis) const && {
        return loia::move(storage_).template visit<R>(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, variant_type &s) { loia::visit_with_index(loia::forward<Visitor>(vis), s); }
    constexpr decltype(auto) visit_with_index(Visitor &&vis) & {
        return storage_.visit_with_index(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, const variant_type &s) { loia::visit_with_index(loia::forward<Visitor>(vis), s); }
    constexpr decltype(auto) visit_with_index(Visitor &&vis) const & {
        return storage_.visit_with_index(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, variant_type &&s) { loia::visit_with_index(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr decltype(auto) visit_with_index(Visitor &&vis) && {
        return loia::move(storage_).visit_with_index(loia::forward<Visitor>(vis));
    }

    template <class Visitor>
        requires requires(Visitor &&vis, const variant_type &&s) { loia::visit_with_index(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr decltype(auto) visit_with_index(Visitor &&vis) const && {
        return loia::move(storage_).visit_with_index(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, variant_type &s) { loia::visit_with_index<R>(loia::forward<Visitor>(vis), s); }
    constexpr R visit_with_index(Visitor &&vis) & {
        return storage_.template visit_with_index<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, const variant_type &s) { loia::visit_with_index<R>(loia::forward<Visitor>(vis), s); }
    constexpr R visit_with_index(Visitor &&vis) const & {
        return storage_.template visit_with_index<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, variant_type &&s) { loia::visit_with_index<R>(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr R visit_with_index(Visitor &&vis) && {
        return loia::move(storage_).template visit_with_index<R>(loia::forward<Visitor>(vis));
    }

    template <class R, class Visitor>
        requires requires(Visitor &&vis, const variant_type &&s) { loia::visit_with_index<R>(loia::forward<Visitor>(vis), loia::move(s)); }
    constexpr R visit_with_index(Visitor &&vis) const && {
        return loia::move(storage_).template visit_with_index<R>(loia::forward<Visitor>(vis));
    }

    [[nodiscard]] constexpr variant_type &as_variant() & noexcept { return storage_; }

    [[nodiscard]] constexpr const variant_type &as_variant() const & noexcept { return storage_; }

    [[nodiscard]] constexpr variant_type &&as_variant() && noexcept { return loia::move(storage_); }

    [[nodiscard]] constexpr const variant_type &&as_variant() const && noexcept { return loia::move(storage_); }

    constexpr void swap(ErrorSet &other) noexcept(noexcept(storage_.swap(other.storage_)))
        requires requires(variant_type &a, variant_type &b) { a.swap(b); }
    {
        storage_.swap(other.storage_);
    }

    friend constexpr bool operator==(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowEqComparable<variant_type>)
    {
        return lhs.storage_ == rhs.storage_;
    }

    friend constexpr bool operator!=(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowEqComparable<variant_type>)
    {
        return !(lhs == rhs);
    }

    friend constexpr bool operator<(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowLtComparable<variant_type>)
    {
        return lhs.storage_ < rhs.storage_;
    }

    friend constexpr bool operator<=(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowLtComparable<variant_type>)
    {
        return !(rhs < lhs);
    }

    friend constexpr bool operator>(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowLtComparable<variant_type>)
    {
        return rhs < lhs;
    }

    friend constexpr bool operator>=(const ErrorSet &lhs, const ErrorSet &rhs) noexcept
        requires(NothrowLtComparable<variant_type>)
    {
        return !(lhs < rhs);
    }

private:
    template <class... Gs>
        requires ValidErrorSetTypes<Gs...>
    static constexpr variant_type
    construct_from_subset(const ErrorSet<Gs...> &other) noexcept((detail::error_set_elem_nothrow<Gs, const Gs &, Es...>() && ...)) {
        return detail::visit_index<variant_type, sizeof...(Gs)>(other.index(), [&]<usize I>() -> variant_type {
            using G = __type_pack_element<I, Gs...>;
            constexpr usize kTarget = detail::error_set_target_index<G, const G &, Es...>();
            return variant_type(in_place_index<kTarget>, other.template as<I>());
        });
    }

    template <class... Gs>
        requires ValidErrorSetTypes<Gs...>
    static constexpr variant_type
    construct_from_subset(ErrorSet<Gs...> &&other) noexcept((detail::error_set_elem_nothrow<Gs, Gs &&, Es...>() && ...)) {
        return detail::visit_index<variant_type, sizeof...(Gs)>(other.index(), [&]<usize I>() -> variant_type {
            using G = __type_pack_element<I, Gs...>;
            constexpr usize kTarget = detail::error_set_target_index<G, G &&, Es...>();
            return variant_type(in_place_index<kTarget>, loia::move(other).template as<I>());
        });
    }

    variant_type storage_;
};

template <class... Es, class E>
    requires(ValidErrorSetTypes<Es...> && detail::variant_type_count_v<E, Es...> == 1 && NothrowEqComparable<E>)
[[nodiscard]] constexpr bool operator==(const ErrorSet<Es...> &set, const E &err) noexcept {
    const E *p = set.template get_if<E>();
    return p != nullptr && static_cast<bool>(*p == err);
}

template <class E, class... Es>
    requires(ValidErrorSetTypes<Es...> && detail::variant_type_count_v<E, Es...> == 1 && NothrowEqComparable<E>)
[[nodiscard]] constexpr bool operator==(const E &err, const ErrorSet<Es...> &set) noexcept {
    return set == err;
}

template <class... Es, class E>
    requires(ValidErrorSetTypes<Es...> && detail::variant_type_count_v<E, Es...> == 1 && NothrowEqComparable<E>)
[[nodiscard]] constexpr bool operator!=(const ErrorSet<Es...> &set, const E &err) noexcept {
    return !(set == err);
}

template <class E, class... Es>
    requires(ValidErrorSetTypes<Es...> && detail::variant_type_count_v<E, Es...> == 1 && NothrowEqComparable<E>)
[[nodiscard]] constexpr bool operator!=(const E &err, const ErrorSet<Es...> &set) noexcept {
    return !(set == err);
}

template <class... Es>
    requires(ValidErrorSetTypes<Es...> && requires(ErrorSet<Es...> &a, ErrorSet<Es...> &b) { a.swap(b); })
constexpr void swap(ErrorSet<Es...> &lhs, ErrorSet<Es...> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class... Es>
    requires ValidErrorSetTypes<Es...>
struct IsTriviallyRelocatable<ErrorSet<Es...>> : bool_constant<(is_trivially_relocatable_v<Es> && ...)> {};

} // namespace loia

// === try ===
// Runtime helpers backing `<loia/macros/try.h>` for ergonomic `loia::Expected`
// error propagation. The preprocessor wrappers stay in the companion macro header
// so `loia.core` remains 100% macro-free.

export namespace loia::detail {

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

export namespace loia::macro_rt {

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

export namespace loia::detail {

using macro_rt::try_assign_in_expr;
using macro_rt::try_consume_void;
using macro_rt::try_error;
using macro_rt::try_stage_owned;

} // namespace loia::detail

#undef LOIA_NO_UNIQUE_ADDRESS
