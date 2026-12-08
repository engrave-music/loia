#pragma once

#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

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
    [[no_unique_address]] StoredEmpty empty_{};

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

    [[no_unique_address]] Bag bag_{};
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
