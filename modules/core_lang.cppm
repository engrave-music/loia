export module loia.core:lang;

// === types ===
export namespace loia {

namespace types {

using i8 = __INT8_TYPE__;
using i16 = __INT16_TYPE__;
using i32 = __INT32_TYPE__;
using i64 = __INT64_TYPE__;
using u8 = __UINT8_TYPE__;
using u16 = __UINT16_TYPE__;
using u32 = __UINT32_TYPE__;
using u64 = __UINT64_TYPE__;
using isize = __PTRDIFF_TYPE__;
using usize = __SIZE_TYPE__;
using iptr = __INTPTR_TYPE__;
using uptr = __UINTPTR_TYPE__;
using f32 = float;
using f64 = double;

} // namespace types

using types::i8;
using types::i16;
using types::i32;
using types::i64;
using types::u8;
using types::u16;
using types::u32;
using types::u64;
using types::isize;
using types::usize;
using types::iptr;
using types::uptr;
using types::f32;
using types::f64;

using size_t = usize;
using ptrdiff_t = isize;
using nullptr_t = decltype(nullptr);

static_assert(sizeof(f32) == 4 && sizeof(f64) == 8, "loia::f32/f64 require IEEE 32/64-bit floats");

} // namespace loia

// Non-owning, like std::source_location. Names must outlive the location.
export namespace loia {

class SourceLocation {
public:
    constexpr SourceLocation() noexcept = default;

    constexpr SourceLocation(const char *file, const char *function, u32 line, u32 column = 0) noexcept
        : file_(file ? file : ""), function_(function ? function : ""), line_(line), column_(column) {}

    template <class T>
        requires requires(const T &loc) {
            static_cast<const char *>(loc.file_name());
            static_cast<const char *>(loc.function_name());
            static_cast<u32>(loc.line());
            static_cast<u32>(loc.column());
        }
    constexpr SourceLocation(const T &loc) noexcept
        : SourceLocation(static_cast<const char *>(loc.file_name()), static_cast<const char *>(loc.function_name()),
                         static_cast<u32>(loc.line()), static_cast<u32>(loc.column())) {}

    [[nodiscard]] static constexpr SourceLocation current(const char *file = __builtin_FILE(), const char *function = __builtin_FUNCTION(),
                                                          u32 line = __builtin_LINE(), u32 column = __builtin_COLUMN()) noexcept {
        return {file, function, line, column};
    }

    [[nodiscard]] constexpr const char *file_name() const noexcept { return file_; }

    [[nodiscard]] constexpr const char *function_name() const noexcept { return function_; }

    [[nodiscard]] constexpr u32 line() const noexcept { return line_; }

    [[nodiscard]] constexpr u32 column() const noexcept { return column_; }

    [[nodiscard]] constexpr bool valid() const noexcept { return line_ != 0 && file_[0] != '\0'; }

    friend constexpr bool operator==(const SourceLocation &a, const SourceLocation &b) noexcept {
        return a.line_ == b.line_ && a.column_ == b.column_ && __builtin_strcmp(a.file_, b.file_) == 0 &&
               __builtin_strcmp(a.function_, b.function_) == 0;
    }

private:
    const char *file_ = "";
    const char *function_ = "";
    u32 line_ = 0;
    u32 column_ = 0;
};

} // namespace loia

// === traits ===
export namespace loia {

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

template <class T>
struct has_unique_object_representations : bool_constant<__has_unique_object_representations(T)> {};

template <class T>
inline constexpr bool has_unique_object_representations_v = has_unique_object_representations<T>::value;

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

// === utility ===
export namespace loia::detail {

struct PlacementTag {};

} // namespace loia::detail

// Tagged placement new/delete (standard user-defined placement allocation
// functions; never displaces global ::operator new(size_t, void*) from <new>).
export extern "C++" {

    inline void *operator new(loia::usize, void *p, loia::detail::PlacementTag) noexcept { return p; }

    inline void operator delete(void *, void *, loia::detail::PlacementTag) noexcept {}

} // extern "C++"

export namespace loia {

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

[[noreturn]] void panic_cstr(const char *msg, SourceLocation loc = SourceLocation::current()) noexcept;
void report_oom(SourceLocation loc) noexcept;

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

// === assert ===
// Assertion runtime contract (macro wrappers live in include/loia/macros/assert.h).
export namespace loia::macro_rt {

inline constexpr u32 abi_version = 1;

} // namespace loia::macro_rt

export extern "C++" {

    namespace loia::macro_rt {

    [[noreturn]] void assert_fail_at(const char *expr, SourceLocation loc) noexcept;
    [[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept;

    } // namespace loia::macro_rt

    namespace loia::detail {

    [[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept;

    } // namespace loia::detail

} // extern "C++"

export namespace loia::bench {

// The compiler must treat the operand as both read and potentially changed.
template <class T>
    requires(!is_const_v<T>)
inline void do_not_optimize(T &value) noexcept {
    asm volatile("" : "+r,m"(value) : : "memory");
}

// Compiler barrier only. Does not synchronize threads.
inline void clobber_memory() noexcept { asm volatile("" : : : "memory"); }

} // namespace loia::bench
