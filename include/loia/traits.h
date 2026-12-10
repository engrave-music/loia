#pragma once

#include "loia/types.h"

namespace loia {

namespace detail {

inline constexpr void debug_assert([[maybe_unused]] bool cond) noexcept {
#ifndef NDEBUG
    if (!cond) __builtin_trap();
#endif
}

} // namespace detail

template <class T, T V>
struct integral_constant {
    static constexpr T value = V;
    using value_type = T;
    using type = integral_constant;

    constexpr operator value_type() const noexcept { return value; }

    constexpr value_type operator()() const noexcept { return value; }
};

template <bool B>
using bool_constant = integral_constant<bool, B>;

using true_type = bool_constant<true>;
using false_type = bool_constant<false>;

template <class T>
struct type_identity {
    using type = T;
};

template <class T>
using type_identity_t = typename type_identity<T>::type;

template <bool B, class T, class F>
struct conditional {
    using type = T;
};

template <class T, class F>
struct conditional<false, T, F> {
    using type = F;
};

template <bool B, class T, class F>
using conditional_t = typename conditional<B, T, F>::type;

template <bool B, class T = void>
struct enable_if {};

template <class T>
struct enable_if<true, T> {
    using type = T;
};

template <bool B, class T = void>
using enable_if_t = typename enable_if<B, T>::type;

template <class...>
using void_t = void;

// CV and reference transformations.

template <class T>
struct remove_const {
    using type = T;
};

template <class T>
struct remove_const<const T> {
    using type = T;
};
template <class T>
using remove_const_t = typename remove_const<T>::type;

template <class T>
struct remove_volatile {
    using type = T;
};

template <class T>
struct remove_volatile<volatile T> {
    using type = T;
};
template <class T>
using remove_volatile_t = typename remove_volatile<T>::type;

template <class T>
using remove_cv_t = remove_volatile_t<remove_const_t<T>>;

template <class T>
struct remove_reference {
    using type = T;
};

template <class T>
struct remove_reference<T &> {
    using type = T;
};

template <class T>
struct remove_reference<T &&> {
    using type = T;
};
template <class T>
using remove_reference_t = typename remove_reference<T>::type;

template <class T>
using remove_cvref_t = remove_cv_t<remove_reference_t<T>>;

template <class T>
using add_const_t = const T;

namespace detail {

template <class T>
auto try_add_lvalue_ref(int) -> type_identity<T &>;
template <class T>
auto try_add_lvalue_ref(...) -> type_identity<T>;

template <class T>
auto try_add_rvalue_ref(int) -> type_identity<T &&>;
template <class T>
auto try_add_rvalue_ref(...) -> type_identity<T>;

} // namespace detail

template <class T>
using add_lvalue_reference_t = typename decltype(detail::try_add_lvalue_ref<T>(0))::type;

template <class T>
using add_rvalue_reference_t = typename decltype(detail::try_add_rvalue_ref<T>(0))::type;

template <class T>
struct remove_pointer {
    using type = T;
};

template <class T>
struct remove_pointer<T *> {
    using type = T;
};

template <class T>
struct remove_pointer<T *const> {
    using type = T;
};

template <class T>
struct remove_pointer<T *volatile> {
    using type = T;
};

template <class T>
struct remove_pointer<T *const volatile> {
    using type = T;
};
template <class T>
using remove_pointer_t = typename remove_pointer<T>::type;

template <class T>
struct remove_extent {
    using type = T;
};

template <class T>
struct remove_extent<T[]> {
    using type = T;
};

template <class T, usize N>
struct remove_extent<T[N]> {
    using type = T;
};
template <class T>
using remove_extent_t = typename remove_extent<T>::type;

// Core type predicates (Clang compiler builtins).

template <class T, class U>
inline constexpr bool is_same_v = __is_same(T, U);

template <class T>
inline constexpr bool is_void_v = __is_same(remove_cv_t<T>, void);

template <class T>
inline constexpr bool is_null_pointer_v = __is_same(remove_cv_t<T>, nullptr_t);

template <class T>
inline constexpr bool is_const_v = false;
template <class T>
inline constexpr bool is_const_v<const T> = true;

template <class T>
inline constexpr bool is_volatile_v = false;
template <class T>
inline constexpr bool is_volatile_v<volatile T> = true;

template <class T>
inline constexpr bool is_lvalue_reference_v = false;
template <class T>
inline constexpr bool is_lvalue_reference_v<T &> = true;

template <class T>
inline constexpr bool is_rvalue_reference_v = false;
template <class T>
inline constexpr bool is_rvalue_reference_v<T &&> = true;

template <class T>
inline constexpr bool is_reference_v = is_lvalue_reference_v<T> || is_rvalue_reference_v<T>;

template <class T>
inline constexpr bool is_pointer_v = false;
template <class T>
inline constexpr bool is_pointer_v<T *> = true;
template <class T>
inline constexpr bool is_pointer_v<T *const> = true;
template <class T>
inline constexpr bool is_pointer_v<T *volatile> = true;
template <class T>
inline constexpr bool is_pointer_v<T *const volatile> = true;

template <class T>
inline constexpr bool is_array_v = false;
template <class T>
inline constexpr bool is_array_v<T[]> = true;
template <class T, usize N>
inline constexpr bool is_array_v<T[N]> = true;

template <class T>
inline constexpr bool is_bounded_array_v = false;
template <class T, usize N>
inline constexpr bool is_bounded_array_v<T[N]> = true;

template <class T>
inline constexpr bool is_unbounded_array_v = false;
template <class T>
inline constexpr bool is_unbounded_array_v<T[]> = true;

template <class T>
inline constexpr bool is_function_v = !is_const_v<const T> && !is_reference_v<T>;

template <class T>
inline constexpr bool is_member_pointer_v = __is_member_pointer(T);

template <class T>
inline constexpr bool is_member_function_pointer_v = __is_member_function_pointer(T);

template <class T>
inline constexpr bool is_member_object_pointer_v = __is_member_object_pointer(T);

template <class T>
inline constexpr bool is_integral_v = __is_integral(T);

template <class T>
inline constexpr bool is_floating_point_v = __is_floating_point(T);

template <class T>
inline constexpr bool is_arithmetic_v = __is_arithmetic(T);

template <class T>
inline constexpr bool is_signed_v = is_arithmetic_v<T> && __is_signed(T);

template <class T>
inline constexpr bool is_unsigned_v = is_arithmetic_v<T> && __is_unsigned(T);

template <class T>
inline constexpr bool is_enum_v = __is_enum(T);

template <class T>
inline constexpr bool is_scalar_v = is_arithmetic_v<T> || is_enum_v<T> || is_pointer_v<T> || is_member_pointer_v<T> || is_null_pointer_v<T>;

template <class T>
inline constexpr bool is_class_v = __is_class(T);

template <class T>
inline constexpr bool is_union_v = __is_union(T);

template <class T>
inline constexpr bool is_empty_v = __is_empty(T);

template <class T>
inline constexpr bool is_final_v = __is_final(T);

template <class T>
inline constexpr bool is_object_v = !is_function_v<T> && !is_reference_v<T> && !is_void_v<T>;

template <class Base, class Derived>
inline constexpr bool is_base_of_v = __is_base_of(Base, Derived);

template <class From, class To>
inline constexpr bool is_convertible_v = __is_convertible(From, To);

template <class T, class U>
inline constexpr bool reference_converts_from_temporary_v = __reference_converts_from_temporary(T, U);

// decay_t and underlying_type_t.

namespace detail {

template <class T>
struct decay_impl {
    using U = remove_reference_t<T>;
    using type = conditional_t<is_array_v<U>, remove_extent_t<U> *, conditional_t<is_function_v<U>, U *, remove_cv_t<U>>>;
};

template <class T, bool = is_enum_v<T>>
struct underlying_type_impl {};

template <class T>
struct underlying_type_impl<T, true> {
    using type = __underlying_type(T);
};

template <class T>
inline constexpr bool always_false_v = false;

} // namespace detail

template <class T>
using decay_t = typename detail::decay_impl<T>::type;

template <class T>
using underlying_type_t = typename detail::underlying_type_impl<T>::type;

template <class T>
add_rvalue_reference_t<T> declval() noexcept {
    static_assert(detail::always_false_v<T>, "loia::declval must not be evaluated");
}

// Constructibility, assignability, destructibility, triviality, nothrow traits.

template <class T, class... Args>
inline constexpr bool is_constructible_v = __is_constructible(T, Args...);

template <class T>
inline constexpr bool is_default_constructible_v = __is_constructible(T);

template <class T>
inline constexpr bool is_copy_constructible_v = __is_constructible(T, add_lvalue_reference_t<const T>);

template <class T>
inline constexpr bool is_move_constructible_v = __is_constructible(T, add_rvalue_reference_t<T>);

template <class T, class U>
inline constexpr bool is_assignable_v = __is_assignable(T, U);

template <class T>
inline constexpr bool is_copy_assignable_v = __is_assignable(add_lvalue_reference_t<T>, add_lvalue_reference_t<const T>);

template <class T>
inline constexpr bool is_move_assignable_v = __is_assignable(add_lvalue_reference_t<T>, add_rvalue_reference_t<T>);

template <class T>
inline constexpr bool is_destructible_v = __is_destructible(T);

template <class T>
inline constexpr bool is_trivially_copyable_v = __is_trivially_copyable(T);

template <class T, class... Args>
inline constexpr bool is_trivially_constructible_v = __is_trivially_constructible(T, Args...);

template <class T>
inline constexpr bool is_trivially_default_constructible_v = __is_trivially_constructible(T);

template <class T>
inline constexpr bool is_trivially_copy_constructible_v = __is_trivially_constructible(T, add_lvalue_reference_t<const T>);

template <class T>
inline constexpr bool is_trivially_move_constructible_v = __is_trivially_constructible(T, add_rvalue_reference_t<T>);

template <class T, class U>
inline constexpr bool is_trivially_assignable_v = __is_trivially_assignable(T, U);

template <class T>
inline constexpr bool is_trivially_copy_assignable_v =
    __is_trivially_assignable(add_lvalue_reference_t<T>, add_lvalue_reference_t<const T>);

template <class T>
inline constexpr bool is_trivially_move_assignable_v = __is_trivially_assignable(add_lvalue_reference_t<T>, add_rvalue_reference_t<T>);

template <class T>
inline constexpr bool is_trivially_destructible_v = __is_trivially_destructible(T);

template <class T, class... Args>
inline constexpr bool is_nothrow_constructible_v = __is_nothrow_constructible(T, Args...);

template <class T>
inline constexpr bool is_nothrow_default_constructible_v = __is_nothrow_constructible(T);

template <class T>
inline constexpr bool is_nothrow_copy_constructible_v = __is_nothrow_constructible(T, add_lvalue_reference_t<const T>);

template <class T>
inline constexpr bool is_nothrow_move_constructible_v = __is_nothrow_constructible(T, add_rvalue_reference_t<T>);

template <class T, class U>
inline constexpr bool is_nothrow_assignable_v = __is_nothrow_assignable(T, U);

template <class T>
inline constexpr bool is_nothrow_copy_assignable_v = __is_nothrow_assignable(add_lvalue_reference_t<T>, add_lvalue_reference_t<const T>);

template <class T>
inline constexpr bool is_nothrow_move_assignable_v = __is_nothrow_assignable(add_lvalue_reference_t<T>, add_rvalue_reference_t<T>);

template <class T>
inline constexpr bool is_nothrow_destructible_v = __is_nothrow_destructible(T);

namespace detail {

// Stateless trivial empty class whose SMFs are all trivial no-ops, safe to
// elide from active union storage via [[no_unique_address]].
template <class T>
inline constexpr bool is_stateless_empty_v =
    is_empty_v<T> && !is_volatile_v<T> && is_trivially_default_constructible_v<remove_const_t<T>> &&
    is_trivially_copy_constructible_v<remove_const_t<T>> && is_trivially_move_constructible_v<remove_const_t<T>> &&
    is_trivially_copy_assignable_v<remove_const_t<T>> && is_trivially_move_assignable_v<remove_const_t<T>> &&
    is_trivially_destructible_v<remove_const_t<T>>;

} // namespace detail

namespace detail {

template <class To>
void test_nothrow_convert_helper(To) noexcept;

template <class From, class To, bool = is_convertible_v<From, To>>
struct is_nothrow_convertible_impl : false_type {};

template <class From, class To>
struct is_nothrow_convertible_impl<From, To, true>
    : bool_constant<is_void_v<To> || noexcept(test_nothrow_convert_helper<To>(declval<From>()))> {};

} // namespace detail

// Core concepts (declared before invoke traits that may reference them).

template <class T, class U>
concept SameAs = __is_same(T, U) && __is_same(U, T);

template <class Derived, class Base>
concept DerivedFrom = is_base_of_v<Base, Derived> && is_convertible_v<const volatile Derived *, const volatile Base *>;

template <class From, class To>
concept ConvertibleTo = is_convertible_v<From, To> && requires { static_cast<To>(declval<From>()); };

template <class T>
concept Integral = is_integral_v<T>;

template <class T>
concept SignedIntegral = Integral<T> && is_signed_v<T>;

template <class T>
concept UnsignedIntegral = Integral<T> && !SignedIntegral<T>;

template <class T>
concept FloatingPoint = is_floating_point_v<T>;

template <class T>
concept Enum = is_enum_v<T>;

template <class From, class To>
inline constexpr bool is_nothrow_convertible_v = detail::is_nothrow_convertible_impl<From, To>::value;

// INVOKE type traits (supports regular callables, member function pointers,
// member object pointers, pointers/smart-pointers, and reference_wrapper-like types).

namespace detail {

template <class W>
concept RefWrapper = !is_pointer_v<remove_cvref_t<W>> && !is_member_pointer_v<remove_cvref_t<W>> && requires(const remove_cvref_t<W> &w) {
    typename remove_cvref_t<W>::type;
    requires is_same_v<decltype(w.get()), typename remove_cvref_t<W>::type &>;
} && is_convertible_v<const remove_cvref_t<W> &, typename remove_cvref_t<W>::type &>;

template <class T>
struct member_ptr_class;

template <class M, class C>
struct member_ptr_class<M C::*> {
    using type = C;
};

template <class PM>
using member_ptr_class_t = typename member_ptr_class<remove_cvref_t<PM>>::type;

template <class F, class... Args>
auto test_invoke(int) -> decltype(declval<F>()(declval<Args>()...));

template <class PM, class T1, class... Args>
auto test_invoke_memfn(int) -> decltype((declval<T1>().*declval<PM>())(declval<Args>()...))
    requires(is_base_of_v<member_ptr_class_t<PM>, remove_cvref_t<T1>>);

template <class PM, class T1, class... Args>
auto test_invoke_memfn(int) -> decltype((declval<T1>().get().*declval<PM>())(declval<Args>()...))
    requires(!is_base_of_v<member_ptr_class_t<PM>, remove_cvref_t<T1>> && RefWrapper<T1>);

template <class PM, class T1, class... Args>
auto test_invoke_memfn(int) -> decltype(((*declval<T1>()).*declval<PM>())(declval<Args>()...))
    requires(!is_base_of_v<member_ptr_class_t<PM>, remove_cvref_t<T1>> && !RefWrapper<T1>);

template <class PM, class T1>
auto test_invoke_memobj(int) -> decltype(declval<T1>().*declval<PM>())
    requires(is_base_of_v<member_ptr_class_t<PM>, remove_cvref_t<T1>>);

template <class PM, class T1>
auto test_invoke_memobj(int) -> decltype(declval<T1>().get().*declval<PM>())
    requires(!is_base_of_v<member_ptr_class_t<PM>, remove_cvref_t<T1>> && RefWrapper<T1>);

template <class PM, class T1>
auto test_invoke_memobj(int) -> decltype((*declval<T1>()).*declval<PM>())
    requires(!is_base_of_v<member_ptr_class_t<PM>, remove_cvref_t<T1>> && !RefWrapper<T1>);

template <class F, class... Args>
struct invoke_traits_impl {
    static constexpr bool invocable = false;
    static constexpr bool nothrow = false;
};

// Regular callable.
template <class F, class... Args>
    requires(!is_member_pointer_v<remove_cvref_t<F>> && requires { test_invoke<F, Args...>(0); })
struct invoke_traits_impl<F, Args...> {
    using result_type = decltype(declval<F>()(declval<Args>()...));
    static constexpr bool invocable = true;
    static constexpr bool nothrow = noexcept(declval<F>()(declval<Args>()...));
};

// Member function pointer.
template <class PM, class T1, class... Args>
    requires(is_member_function_pointer_v<remove_cvref_t<PM>> && requires { test_invoke_memfn<PM, T1, Args...>(0); })
struct invoke_traits_impl<PM, T1, Args...> {
    using C = member_ptr_class_t<PM>;
    using result_type = decltype(test_invoke_memfn<PM, T1, Args...>(0));
    static constexpr bool invocable = true;
    static constexpr bool nothrow = []() consteval {
        if constexpr (is_base_of_v<C, remove_cvref_t<T1>>) {
            return noexcept((declval<T1>().*declval<PM>())(declval<Args>()...));
        } else if constexpr (RefWrapper<T1>) {
            return noexcept((declval<T1>().get().*declval<PM>())(declval<Args>()...));
        } else {
            return noexcept(((*declval<T1>()).*declval<PM>())(declval<Args>()...));
        }
    }();
};

// Member object pointer.
template <class PM, class T1>
    requires(is_member_object_pointer_v<remove_cvref_t<PM>> && requires { test_invoke_memobj<PM, T1>(0); })
struct invoke_traits_impl<PM, T1> {
    using C = member_ptr_class_t<PM>;
    using result_type = decltype(test_invoke_memobj<PM, T1>(0));
    static constexpr bool invocable = true;
    static constexpr bool nothrow = []() consteval {
        if constexpr (is_base_of_v<C, remove_cvref_t<T1>>) {
            return noexcept(declval<T1>().*declval<PM>());
        } else if constexpr (RefWrapper<T1>) {
            return noexcept(declval<T1>().get().*declval<PM>());
        } else {
            return noexcept((*declval<T1>()).*declval<PM>());
        }
    }();
};

template <class F, class... Args>
struct invoke_result_holder {};

template <class F, class... Args>
    requires(invoke_traits_impl<F, Args...>::invocable)
struct invoke_result_holder<F, Args...> {
    using type = typename invoke_traits_impl<F, Args...>::result_type;
};

template <class R, class F, class... Args>
consteval bool check_invocable_r() {
    using Traits = invoke_traits_impl<F, Args...>;
    if constexpr (!Traits::invocable) {
        return false;
    } else if constexpr (is_void_v<R>) {
        return true;
    } else {
        return is_convertible_v<typename Traits::result_type, R>;
    }
}

template <class R, class F, class... Args>
consteval bool check_nothrow_invocable_r() {
    using Traits = invoke_traits_impl<F, Args...>;
    if constexpr (!Traits::invocable || !Traits::nothrow) {
        return false;
    } else if constexpr (is_void_v<R>) {
        return true;
    } else {
        return is_nothrow_convertible_v<typename Traits::result_type, R>;
    }
}

} // namespace detail

template <class F, class... Args>
struct invoke_result : detail::invoke_result_holder<F, Args...> {};

template <class F, class... Args>
using invoke_result_t = typename invoke_result<F, Args...>::type;

template <class F, class... Args>
inline constexpr bool is_invocable_v = detail::invoke_traits_impl<F, Args...>::invocable;

template <class R, class F, class... Args>
inline constexpr bool is_invocable_r_v = detail::check_invocable_r<R, F, Args...>();

template <class F, class... Args>
inline constexpr bool is_nothrow_invocable_v =
    detail::invoke_traits_impl<F, Args...>::invocable && detail::invoke_traits_impl<F, Args...>::nothrow;

template <class R, class F, class... Args>
inline constexpr bool is_nothrow_invocable_r_v = detail::check_nothrow_invocable_r<R, F, Args...>();

template <class F, class... Args>
concept Invocable = is_invocable_v<F, Args...>;

template <class T>
concept ObjectType = is_object_v<T>;

template <class T>
concept SingleObjectType = is_object_v<T> && !is_array_v<T>;

template <class T>
concept Movable = is_object_v<T> && is_move_constructible_v<T> && is_move_assignable_v<T> && is_destructible_v<T>;

template <class T>
concept NothrowMovable =
    Movable<T> && is_nothrow_move_constructible_v<T> && is_nothrow_move_assignable_v<T> && is_nothrow_destructible_v<T>;

template <class T>
concept Copyable = Movable<T> && is_copy_constructible_v<T> && is_copy_assignable_v<T>;

template <class T>
concept Relocatable = is_move_constructible_v<T> && is_destructible_v<T>;

template <class From, class To>
concept NothrowConvertibleTo = is_nothrow_convertible_v<From, To>;

// loia forbids throwing destructors and throwing move operations across sum types and containers.
// Immovable types (deleted move ctor/assign) remain allowed in by-value wrappers like Optional,
// Expected, Variant, and pointer-stable maps.
template <class T>
concept NothrowMoveOrImmovable = is_nothrow_destructible_v<T> && (!is_move_constructible_v<T> || is_nothrow_move_constructible_v<T>) &&
                                 (!is_move_assignable_v<T> || is_nothrow_move_assignable_v<T>);

// Contiguous/rehashable containers relocate elements by move construction + destruction.
template <class T>
concept NothrowRelocatable =
    is_nothrow_destructible_v<T> && is_nothrow_move_constructible_v<T> && (!is_move_assignable_v<T> || is_nothrow_move_assignable_v<T>);

template <class T, class U = T>
concept NothrowEqComparable = requires(const remove_reference_t<T> &t, const remove_reference_t<U> &u) {
    { t == u } noexcept -> NothrowConvertibleTo<bool>;
    { static_cast<bool>(t == u) } noexcept;
};

template <class T, class U = T>
concept NothrowLtComparable = requires(const remove_reference_t<T> &t, const remove_reference_t<U> &u) {
    { t < u } noexcept -> NothrowConvertibleTo<bool>;
    { static_cast<bool>(t < u) } noexcept;
};

template <class F, class A, class B = A>
concept NothrowBinaryPredicate = requires(F &f, A &&a, B &&b) {
    { f(static_cast<A &&>(a), static_cast<B &&>(b)) } noexcept -> NothrowConvertibleTo<bool>;
    { static_cast<bool>(f(static_cast<A &&>(a), static_cast<B &&>(b))) } noexcept;
};

template <class T>
struct IsTriviallyRelocatable;

template <class T>
inline constexpr bool is_trivially_relocatable_v = IsTriviallyRelocatable<remove_cv_t<T>>::value;

template <class T>
concept TriviallyRelocatable = is_trivially_relocatable_v<T>;

namespace detail {

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++26-extensions"
#endif

template <class T>
auto aggregate_trivially_relocatable_probe(T &t) {
    [[maybe_unused]] auto &[... m] = t;
    constexpr bool no_refs = (!is_reference_v<decltype(m)> && ...);
    if constexpr (!no_refs) {
        return false_type{};
    } else {
        constexpr bool all_reloc = (is_trivially_relocatable_v<remove_cvref_t<decltype(m)>> && ...);
        constexpr bool all_triv_dtor = (is_trivially_destructible_v<remove_cvref_t<decltype(m)>> && ...);
        constexpr bool all_triv_move = (is_trivially_move_constructible_v<remove_cvref_t<decltype(m)>> && ...);
        constexpr bool all_nothrow_move = (is_nothrow_move_constructible_v<remove_cvref_t<decltype(m)>> && ...);
        constexpr bool any_throwing_or_deleted_copy = ((!is_nothrow_copy_constructible_v<remove_cvref_t<decltype(m)>>) || ...);
        constexpr bool direct_agg_init = requires { T{declval<remove_cvref_t<decltype(m)>>()...}; };
        constexpr bool has_extra_base_slot = requires { T{{}, declval<remove_cvref_t<decltype(m)>>()...}; };
        constexpr bool wrapped_single_base = (sizeof...(m) >= 2) && requires { T{{declval<remove_cvref_t<decltype(m)>>()...}}; };
        constexpr bool base_free = direct_agg_init && !has_extra_base_slot && !wrapped_single_base;
        constexpr bool dtor_ok = all_triv_dtor ? is_trivially_destructible_v<T> :
                                                 (any_throwing_or_deleted_copy && all_nothrow_move && is_nothrow_move_constructible_v<T>);
        constexpr bool move_ok = !all_triv_move || is_trivially_move_constructible_v<T>;
        return bool_constant<all_reloc && base_free && dtor_ok && move_ok>{};
    }
}

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

template <class T>
consteval bool eval_trivially_relocatable() {
    if constexpr (!is_object_v<T> || is_unbounded_array_v<T>) {
        return false;
    } else if constexpr (requires {
                             typename T::trivially_relocatable_self;
                             requires SameAs<typename T::trivially_relocatable_self, T>;
                         }) {
        return true;
    } else if constexpr (__is_trivially_copyable(T) && is_move_constructible_v<T> && is_destructible_v<T>) {
        return true;
    } else if constexpr (__is_aggregate(T) && !__is_union(T) && is_move_constructible_v<T> && is_destructible_v<T>) {
        if constexpr (requires { __builtin_structured_binding_size(T); }) {
            if constexpr (__builtin_structured_binding_size(T) > 0) {
                return decltype(aggregate_trivially_relocatable_probe(declval<T &>()))::value;
            }
        }
        return false;
    } else {
        return false;
    }
}

} // namespace detail

template <class T>
struct IsTriviallyRelocatable : bool_constant<detail::eval_trivially_relocatable<T>()> {};

template <class T, usize N>
struct IsTriviallyRelocatable<T[N]> : bool_constant<is_trivially_relocatable_v<T>> {};

// Owner-defined low-level memory layout contract for containers and wrappers that
// opt into fast-path type-erased inspection (such as JSON reflection codecs).
// Types specialize `RawLayout<T>` alongside their class definition rather than
// granting cross-header friend access to private internals.
template <class T>
struct RawLayout {};

} // namespace loia
