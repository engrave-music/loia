#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

#include <gtest/gtest.h>
#include <loia/algo.h>
#include <loia/array.h>
#include <loia/fn.h>
#include <loia/str_view.h>

namespace {

// FnRef and niche Optional<FnRef> size and triviality guarantees.
static_assert(sizeof(loia::FnRef<void()>) == 2 * sizeof(void *));
static_assert(sizeof(loia::FnRef<int(int, int) const noexcept>) == 2 * sizeof(void *));
static_assert(loia::is_trivially_copyable_v<loia::FnRef<void()>>);
static_assert(loia::is_trivially_copyable_v<loia::FnRef<int(int) const noexcept>>);
static_assert(loia::TriviallyRelocatable<loia::FnRef<void()>>);
static_assert(sizeof(loia::Optional<loia::FnRef<void()>>) == 2 * sizeof(void *));
static_assert(sizeof(loia::Optional<loia::FnRef<int(int, int) const noexcept>>) == 2 * sizeof(void *));
static_assert(loia::is_trivially_copyable_v<loia::Optional<loia::FnRef<void()>>>);
static_assert(loia::is_trivially_copyable_v<loia::Optional<loia::FnRef<int(int, int) const noexcept>>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::FnRef<void()>>>);

template <class T>
concept CanBoolConvert = requires(const T &x) { static_cast<bool>(x); };

template <class T>
concept CanEqNullptr = requires(const T &x) { x == nullptr; };

// Non-null FnRef rejects default construction, nullptr, bool conversion, and null equality.
static_assert(!loia::is_default_constructible_v<loia::FnRef<void()>>);
static_assert(!loia::is_constructible_v<loia::FnRef<void()>, loia::nullptr_t>);
static_assert(!loia::is_assignable_v<loia::FnRef<int(int)> &, loia::nullptr_t>);
static_assert(!CanBoolConvert<loia::FnRef<void()>>);
static_assert(!CanEqNullptr<loia::FnRef<void()>>);
static_assert(CanBoolConvert<loia::Optional<loia::FnRef<void()>>>);
static_assert(!loia::is_constructible_v<loia::Optional<loia::FnRef<int(int)>>, loia::nullptr_t>);
static_assert(!loia::is_assignable_v<loia::Optional<loia::FnRef<int(int)>> &, loia::nullptr_t>);

// Dangling reference from temporary must be rejected at compile time.
struct ReturnsValue {
    int operator()() const noexcept { return 42; }
};

static_assert(!loia::is_constructible_v<loia::FnRef<const int &()>, ReturnsValue &>);
static_assert(!loia::is_constructible_v<loia::FnRef<const int &() const noexcept>, ReturnsValue &>);

// Mutable-only functor rejected by const FnRef; throwing functor rejected by noexcept FnRef.
struct MutableOnly {
    int count = 0;

    int operator()(int x) {
        count += x;
        return count;
    }
};

static_assert(loia::is_constructible_v<loia::FnRef<int(int)>, MutableOnly &>);
static_assert(!loia::is_constructible_v<loia::FnRef<int(int) const>, MutableOnly &>);
static_assert(!loia::is_constructible_v<loia::FnRef<int(int) noexcept>, MutableOnly &>);

// Assignment from arbitrary callable or nullptr is deleted to prevent accidental dangling rebind.
static_assert(!loia::is_assignable_v<loia::FnRef<int(int)>, MutableOnly &>);
static_assert(!loia::is_assignable_v<loia::FnRef<int(int)>, loia::nullptr_t>);

constexpr int free_add(int a, int b) noexcept { return a + b; }

struct Widget {
    int scale = 3;

    int apply(int x) { return scale * x; }

    int apply_const(int x) const noexcept { return scale * x + 1; }
};

// Compile-time null nontype function/member pointers are rejected for non-null FnRef.
static_assert(!loia::is_constructible_v<loia::FnRef<int(Widget &, int)>, loia::NontypeT<static_cast<int (Widget::*)(int)>(nullptr)>>);
static_assert(!loia::is_constructible_v<loia::FnRef<int(int, int)>, loia::NontypeT<static_cast<int (*)(int, int)>(nullptr)>>);

// Raw member pointers (rvalue, lvalue, and reference_wrapper) must be rejected by FnRef(F&&) (C++26 P0792R14).
static_assert(!loia::is_constructible_v<loia::FnRef<int(Widget &, int)>, decltype(&Widget::apply)>);
static_assert(!loia::is_constructible_v<loia::FnRef<int(Widget &, int)>, decltype(&Widget::apply) &>);
static_assert(!loia::is_constructible_v<loia::FnRef<int(const Widget &, int) const noexcept>, decltype(&Widget::apply_const)>);
static_assert(!loia::is_constructible_v<loia::FnRef<int(const Widget &, int) const noexcept>, decltype(&Widget::apply_const) &>);
static_assert(!loia::is_constructible_v<loia::FnRef<int &(Widget &) const noexcept>, decltype(&Widget::scale)>);
static_assert(!loia::is_constructible_v<loia::FnRef<int &(Widget &) const noexcept>, decltype(&Widget::scale) &>);
static_assert(!loia::is_constructible_v<loia::FnRef<int(Widget &, int)>, std::reference_wrapper<decltype(&Widget::apply)>>);

template <class T>
struct CustomRefWrap {
    using type = T;
    T *ptr;

    constexpr T &get() const noexcept { return *ptr; }

    constexpr operator T &() const noexcept { return *ptr; }
};

template <class Opt, class U>
concept CanFnValueOr = requires(const Opt &o, U &&u) { o.value_or(loia::forward<U>(u)); };

template <class Opt, class F>
concept CanFnValueOrElse = requires(const Opt &o, F &&f) { o.value_or_else(loia::forward<F>(f)); };

struct CapturingClosure {
    int k = 1;

    int operator()(int x) const noexcept { return x + k; }
};

struct ReturnsClosureByValue {
    int k = 2;

    CapturingClosure operator()() const noexcept { return CapturingClosure{k}; }
};

struct ReturnsClosureRef {
    CapturingClosure *target;

    CapturingClosure &operator()() const noexcept { return *target; }
};

struct ReturnsFnRef {
    CapturingClosure *target;

    loia::FnRef<int(int) const noexcept> operator()() const noexcept { return *target; }
};

struct ReturnsFnPtr {
    int (*operator()() const noexcept)(int, int) noexcept { return &free_add; }
};

// Optional<FnRef>::value_or / value_or_else reject by-value prvalue closures that would dangle on return.
static_assert(!CanFnValueOr<loia::Optional<loia::FnRef<int(int)>>, CapturingClosure>);
static_assert(!CanFnValueOr<loia::Optional<loia::FnRef<int(int)>>, CapturingClosure &&>);
static_assert(CanFnValueOr<loia::Optional<loia::FnRef<int(int)>>, CapturingClosure &>);
static_assert(CanFnValueOr<loia::Optional<loia::FnRef<int(int)>>, loia::FnRef<int(int)>>);
static_assert(CanFnValueOr<loia::Optional<loia::FnRef<int(int, int)>>, int (*)(int, int) noexcept>);
static_assert(!CanFnValueOrElse<loia::Optional<loia::FnRef<int(int)>>, ReturnsClosureByValue>);
static_assert(CanFnValueOrElse<loia::Optional<loia::FnRef<int(int)>>, ReturnsClosureRef>);
static_assert(CanFnValueOrElse<loia::Optional<loia::FnRef<int(int)>>, ReturnsFnRef>);
static_assert(CanFnValueOrElse<loia::Optional<loia::FnRef<int(int, int)>>, ReturnsFnPtr>);

consteval int consteval_optional_fn_ref_checks() {
    loia::Optional<loia::FnRef<int(int, int) const noexcept>> empty;
    if (empty.has_value() || static_cast<bool>(empty) || empty != loia::nullopt) return -1;

    loia::Optional<loia::FnRef<int(int, int) const noexcept>> opt(loia::nontype<&free_add>);
    if (!opt.has_value() || !opt || opt == loia::nullopt) return -2;
    const int sum = (*opt)(3, 4);
    if (sum != 7) return -3;

    // Qualifier-relaxing Optional<FnRef> conversion.
    loia::Optional<loia::FnRef<int(int, int)>> relaxed = opt;
    if (!relaxed || (*relaxed)(10, 20) != 30) return -4;

    auto taken = opt.take();
    if (opt.has_value() || !taken || (*taken)(1, 2) != 3) return -5;

    opt.emplace(loia::nontype<&free_add>);
    if (!opt) return -6;
    opt.reset();
    if (opt.has_value()) return -7;
    return sum + (*relaxed)(10, 20);
}

static_assert(consteval_optional_fn_ref_checks() == 37);

TEST(FnRefTest, FreeFunctionsLambdasAndQualifierRebind) {
    loia::FnRef<int(int, int) const noexcept> f_cn = free_add;
    EXPECT_EQ(f_cn(4, 5), 9);

    // Direct rebind to relaxed qualifiers preserves exact call semantics.
    loia::FnRef<int(int, int) const> f_c = f_cn;
    loia::FnRef<int(int, int) noexcept> f_n = f_cn;
    loia::FnRef<int(int, int)> f_plain = f_cn;
    EXPECT_EQ(f_c(2, 3), 5);
    EXPECT_EQ(f_n(6, 7), 13);
    EXPECT_EQ(f_plain(10, 20), 30);

    // Function pointer (including prvalue address-of) binds without dangling.
    loia::FnRef<int(int, int) const noexcept> f_ptr = &free_add;
    EXPECT_EQ(f_ptr(8, 9), 17);

    // Stateful mutable lambda.
    int acc = 0;
    auto lam = [&acc](int d) {
        acc += d;
        return acc;
    };
    loia::FnRef<int(int)> f_lam = lam;
    EXPECT_EQ(f_lam(3), 3);
    EXPECT_EQ(f_lam(4), 7);

    // Swap two FnRefs.
    int other_acc = 100;
    auto lam2 = [&other_acc](int d) {
        other_acc += d;
        return other_acc;
    };
    loia::FnRef<int(int)> f_lam2 = lam2;
    loia::swap(f_lam, f_lam2);
    EXPECT_EQ(f_lam(5), 105);
    EXPECT_EQ(f_lam2(5), 12);
}

TEST(FnRefTest, NicheOptionalFnRefCallbacks) {
    auto invoke_opt = [](loia::Optional<loia::FnRef<int(int)>> cb, int x) -> int {
        if (!cb) return -1;
        return (*cb)(x);
    };

    EXPECT_EQ(invoke_opt(loia::nullopt, 5), -1);
    EXPECT_EQ(invoke_opt({}, 5), -1);
    EXPECT_EQ(invoke_opt([](int x) { return x * 3; }, 7), 21);

    int factor = 4;
    auto scale = [&factor](int x) { return x * factor; };
    loia::Optional<loia::FnRef<int(int)>> opt = scale;
    ASSERT_TRUE(opt.has_value());
    EXPECT_NE(opt, loia::nullopt);
    EXPECT_EQ((*opt)(6), 24);
    EXPECT_EQ(opt.value()(7), 28);
    EXPECT_EQ(opt->operator()(8), 32);

    // Optional<FnRef> from free function, stricter FnRef, and nontype.
    loia::Optional<loia::FnRef<int(int, int) const noexcept>> opt_free = free_add;
    ASSERT_TRUE(opt_free);
    EXPECT_EQ((*opt_free)(2, 9), 11);

    loia::Optional<loia::FnRef<int(int, int)>> opt_relaxed = *opt_free;
    ASSERT_TRUE(opt_relaxed);
    EXPECT_EQ((*opt_relaxed)(5, 6), 11);

    Widget w{5};
    loia::Optional<loia::FnRef<int(int)>> opt_nt(loia::nontype<&Widget::apply>, w);
    ASSERT_TRUE(opt_nt);
    EXPECT_EQ((*opt_nt)(4), 20);

    loia::Optional<loia::FnRef<int(int)>> opt_nt_ptr(loia::nontype<&Widget::apply>, &w);
    ASSERT_TRUE(opt_nt_ptr);
    EXPECT_EQ((*opt_nt_ptr)(3), 15);

    auto taken = opt.take();
    EXPECT_FALSE(opt.has_value());
    EXPECT_EQ(opt, loia::nullopt);
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ((*taken)(5), 20);

    // value_or, value_or_else, and monadic ops.
    auto fallback_fn = [](int x) { return x + 100; };
    EXPECT_EQ(opt.value_or(fallback_fn)(5), 105);
    EXPECT_EQ(opt.value_or_else([&] { return loia::FnRef<int(int)>(scale); })(5), 20);
    EXPECT_EQ(taken.transform([](loia::FnRef<int(int)> f) { return f(9); }), 36);
    EXPECT_EQ(opt.and_then([](loia::FnRef<int(int)> f) { return loia::Optional<int>(f(1)); }), loia::nullopt);
    auto recovered = opt.or_else([&] { return loia::Optional<loia::FnRef<int(int)>>(fallback_fn); });
    ASSERT_TRUE(recovered);
    EXPECT_EQ((*recovered)(7), 107);

    // Optional<T>::transform returning FnRef produces niche Optional<FnRef>.
    loia::Optional<int> trigger = 1;
    auto transformed_cb = trigger.transform([&](int) { return loia::FnRef<int(int)>(scale); });
    ASSERT_TRUE(transformed_cb);
    EXPECT_EQ((*transformed_cb)(3), 12);
}

TEST(FnRefTest, MemberPointersViaNontypeBinding) {
    Widget w{5};

    // Unbound compile-time nontype member function pointers.
    loia::FnRef<int(Widget &, int)> f_pm(loia::nontype<&Widget::apply>);
    loia::FnRef<int(const Widget &, int) const noexcept> f_pmc(loia::nontype<&Widget::apply_const>);
    EXPECT_EQ(f_pm(w, 4), 20);
    EXPECT_EQ(f_pmc(w, 4), 21);

    // Unbound and bound compile-time nontype member data pointers.
    loia::FnRef<int &(Widget &) const noexcept> f_data(loia::nontype<&Widget::scale>);
    EXPECT_EQ(f_data(w), 5);
    f_data(w) = 8;
    EXPECT_EQ(w.scale, 8);

    loia::FnRef<int &() noexcept> f_bound_data(loia::nontype<&Widget::scale>, w);
    EXPECT_EQ(f_bound_data(), 8);
    f_bound_data() = 9;
    EXPECT_EQ(w.scale, 9);

    loia::FnRef<const int &() const noexcept> f_bound_cdata(loia::nontype<&Widget::scale>, w);
    EXPECT_EQ(f_bound_cdata(), 9);

    // Bound compile-time nontype member function pointers (ref & ptr).
    loia::FnRef<int(int) const noexcept> nt_bound_ref(loia::nontype<&Widget::apply_const>, w);
    EXPECT_EQ(nt_bound_ref(3), 28);

    loia::FnRef<int(int)> nt_bound_ptr(loia::nontype<&Widget::apply>, &w);
    EXPECT_EQ(nt_bound_ptr(3), 27);
}

TEST(FnRefTest, ReferenceWrapperUnwrappingWithoutFunctionalInHeader) {
    MutableOnly m{10};
    auto std_wrap = std::ref(m);
    loia::FnRef<int(int)> f_std = std_wrap;
    EXPECT_EQ(f_std(5), 15);
    EXPECT_EQ(m.count, 15);

    CustomRefWrap<MutableOnly> custom_wrap{&m};
    loia::FnRef<int(int)> f_custom = custom_wrap;
    EXPECT_EQ(f_custom(7), 22);
    EXPECT_EQ(m.count, 22);

    const auto const_lam = [](int x) noexcept { return x * 3; };
    loia::FnRef<int(int) const noexcept> f_cref = std::cref(const_lam);
    EXPECT_EQ(f_cref(9), 27);
}

// Unsafe C++98 3-iterator equal overloads must not exist.
template <class It>
concept CanEqual3 = requires(It a, It b, It c) { loia::equal(a, b, c); };

template <class It>
concept CanEqual3Pred = requires(It a, It b, It c) { loia::equal(a, b, c, [](int x, int y) noexcept { return x == y; }); };

static_assert(!CanEqual3<const int *>);
static_assert(!CanEqual3Pred<const int *>);

template <class Comp>
concept CanSortComp = requires(int *p, Comp c) { loia::sort(p, p, c); };

template <class Comp>
concept CanStableSortComp = requires(int *p, Comp c) { loia::stable_sort(p, p, c); };

template <class Comp>
concept CanLowerBoundComp = requires(int *p, Comp c) { loia::lower_bound(p, p, 0, c); };

template <class Eq>
concept CanEqualPred = requires(int *p, Eq eq) { loia::equal(p, p, p, p, eq); };

static_assert(!CanSortComp<decltype([](int a, int b) { return a < b; })>);
static_assert(CanSortComp<decltype([](int a, int b) noexcept { return a < b; })>);
static_assert(!CanStableSortComp<decltype([](int a, int b) { return a < b; })>);
static_assert(CanStableSortComp<decltype([](int a, int b) noexcept { return a < b; })>);
static_assert(!CanLowerBoundComp<decltype([](int a, int b) { return a < b; })>);
static_assert(CanLowerBoundComp<decltype([](int a, int b) noexcept { return a < b; })>);
static_assert(!CanEqualPred<decltype([](int a, int b) { return a == b; })>);
static_assert(CanEqualPred<decltype([](int a, int b) noexcept { return a == b; })>);

// Constexpr algorithm verification.
constexpr bool constexpr_algo_checks() {
    if (loia::min(5, 2) != 2 || loia::max(5, 2) != 5) return false;
    if (loia::clamp(-5, 0, 10) != 0 || loia::clamp(15, 0, 10) != 10 || loia::clamp(4, 0, 10) != 4) return false;

    loia::Array<int, 20> arr = {19, 3, 17, 1, 15, 5, 13, 7, 11, 9, 18, 2, 16, 4, 14, 6, 12, 8, 10, 0};
    loia::sort(arr.as_span());
    for (loia::usize i = 0; i < arr.size(); ++i) {
        if (arr[i] != static_cast<int>(i)) return false;
    }
    if (!loia::contains(arr.as_span(), 11) || loia::contains(arr.as_span(), 99)) return false;
    if (loia::find(arr.as_span(), 7) != &arr[7]) return false;
    if (loia::find_if(arr.as_span(), [](int x) { return x > 18; }) != &arr[19]) return false;
    if (loia::find_index(arr.as_span(), 0) != 0u) return false;
    if (loia::find_index(arr.as_span(), 7) != 7u) return false;
    if (loia::find_index(arr.as_span(), 99).has_value()) return false;
    if (loia::find_index_if(arr.as_span(), [](int x) { return x > 18; }) != 19u) return false;
    if (loia::find_index_if(arr.as_span(), [](int x) { return x > 100; }).has_value()) return false;
    const auto arr_copy = arr;
    if (!loia::equal(arr.as_span(), arr_copy.as_span())) return false;
    if (!loia::equal(arr.span(), arr_copy.span())) return false;
    if (loia::equal(arr.as_span(), arr_copy.as_span().first(5))) return false;
    if (!loia::equal(arr.as_span().first(4), loia::Span<const int>(arr_copy.data(), 4), [](int a, int b) noexcept { return a == b; }))
        return false;

    // Array::get returns Optional<T &> / Optional<const T &>.
    loia::Optional<int &> g0 = arr.get(0);
    loia::Optional<const int &> cg19 = arr_copy.get(19);
    if (!g0 || *g0 != 0 || !cg19 || *cg19 != 19 || arr.get(20).has_value() || arr_copy.get(20).has_value()) return false;
    *g0 = 100;
    if (arr[0] != 100) return false;
    *g0 = 0;
    loia::Array<int, 0> zero_arr{};
    if (zero_arr.get(0).has_value() || !zero_arr.span().empty()) return false;
    loia::reverse(arr.as_span());
    if (arr[0] != 19 || arr[19] != 0) return false;
    loia::stable_sort(arr.as_span());
    if (arr[0] != 0 || arr[19] != 19) return false;
    loia::reverse(arr.begin(), arr.end());
    if (arr[0] != 19 || arr[19] != 0) return false;

    // Constexpr Less on same-array pointers.
    if (!loia::Less{}(&arr[0], &arr[1]) || loia::Less{}(&arr[1], &arr[0]) || loia::Less{}(&arr[0], &arr[0])) return false;

    // Constexpr insertion_sort & stable_sort (both in-place and scratch-buffer).
    loia::Array<loia::Pair<int, int>, 20> pairs{};
    for (int i = 0; i < 20; ++i) {
        pairs[static_cast<loia::usize>(i)] = {19 - (i % 5), i};
    }
    auto by_first = [](const loia::Pair<int, int> &a, const loia::Pair<int, int> &b) noexcept { return a.first < b.first; };

    auto p_ins = pairs;
    loia::insertion_sort(p_ins.begin(), p_ins.end(), by_first);
    for (loia::usize i = 1; i < p_ins.size(); ++i) {
        if (p_ins[i].first < p_ins[i - 1].first) return false;
        if (p_ins[i].first == p_ins[i - 1].first && p_ins[i].second <= p_ins[i - 1].second) return false;
    }

    auto p_inplace = pairs;
    loia::stable_sort(p_inplace.begin(), p_inplace.end(), by_first);
    for (loia::usize i = 0; i < p_inplace.size(); ++i) {
        if (p_inplace[i] != p_ins[i]) return false;
    }

    auto p_scratch_src = pairs;
    loia::Array<loia::Pair<int, int>, 20> scratch{};
    loia::stable_sort(p_scratch_src.begin(), p_scratch_src.end(), scratch.begin(), by_first);
    for (loia::usize i = 0; i < p_scratch_src.size(); ++i) {
        if (p_scratch_src[i] != p_ins[i]) return false;
    }
    return true;
}

static_assert(constexpr_algo_checks());

TEST(AlgoTest, QueriesBoundsCopyFillReverseLexCompare) {
    loia::Array<int, 7> a = {1, 2, 2, 2, 4, 7, 9};
    EXPECT_EQ(loia::find(a.begin(), a.end(), 4) - a.begin(), 4);
    EXPECT_EQ(loia::find(a.begin(), a.end(), 99), a.end());
    EXPECT_EQ(loia::find_if(a.begin(), a.end(), [](int x) { return x > 5; }) - a.begin(), 5);
    EXPECT_TRUE(loia::any_of(a.begin(), a.end(), [](int x) { return x == 7; }));
    EXPECT_TRUE(loia::all_of(a.begin(), a.end(), [](int x) { return x > 0; }));
    EXPECT_TRUE(loia::none_of(a.begin(), a.end(), [](int x) { return x < 0; }));
    EXPECT_EQ(loia::count_if(a.begin(), a.end(), [](int x) { return x == 2; }), 3u);

    EXPECT_EQ(loia::lower_bound(a.begin(), a.end(), 2) - a.begin(), 1);
    EXPECT_EQ(loia::upper_bound(a.begin(), a.end(), 2) - a.begin(), 4);
    EXPECT_EQ(loia::lower_bound(a.begin(), a.end(), 3) - a.begin(), 4);
    EXPECT_EQ(loia::upper_bound(a.begin(), a.end(), 9) - a.begin(), 7);
    EXPECT_EQ(loia::lower_bound(a.begin(), a.end(), 0) - a.begin(), 0);

    loia::Array<int, 7> b{};
    loia::copy(a.begin(), a.end(), b.begin());
    EXPECT_TRUE(loia::equal(a.begin(), a.end(), b.begin(), b.end()));
    EXPECT_TRUE(loia::equal(a.as_span(), b.as_span()));
    EXPECT_FALSE(loia::equal(a.as_span(), b.as_span().first(6)));
    EXPECT_TRUE(loia::equal(a.as_span(), b.as_span(), [](int x, int y) noexcept { return x == y; }));

    EXPECT_EQ(loia::find_index(a.as_span(), 2), 1u);
    EXPECT_EQ(loia::find_index(a.as_span(), 9), 6u);
    EXPECT_EQ(loia::find_index(a.as_span(), 42), loia::nullopt);
    EXPECT_EQ(loia::find_index_if(a.as_span(), [](int x) { return x > 5; }), 5u);
    EXPECT_EQ(loia::find_index_if(a.as_span(), [](int x) { return x < 0; }), loia::nullopt);
    loia::Span<const int> empty_span{};
    EXPECT_EQ(loia::find_index(empty_span, 1), loia::nullopt);
    EXPECT_EQ(loia::find_index_if(empty_span, [](int) { return true; }), loia::nullopt);

    loia::fill(b.begin(), b.end(), 5);
    EXPECT_TRUE(loia::all_of(b.begin(), b.end(), [](int x) { return x == 5; }));

    loia::Array<int, 3> x = {1, 2, 3};
    loia::Array<int, 4> y = {1, 2, 3, 0};
    EXPECT_TRUE(loia::lexicographical_compare(x.begin(), x.end(), y.begin(), y.end()));
    EXPECT_FALSE(loia::lexicographical_compare(y.begin(), y.end(), x.begin(), x.end()));
}

TEST(AlgoTest, IntrosortMatchesStdSortAcrossPatterns) {
    auto verify = [](std::vector<int> data) {
        std::vector<int> expected = data;
        std::sort(expected.begin(), expected.end());
        loia::sort(data.begin(), data.end());
        EXPECT_EQ(data, expected);
    };

    verify({});
    verify({42});
    verify({2, 1});
    verify({1, 2});
    verify({3, 1, 2});
    verify(std::vector<int>(100, 7)); // all equal

    // Already sorted and reverse sorted (larger than insertion threshold).
    std::vector<int> sorted(256);
    for (int i = 0; i < 256; ++i) sorted[i] = i;
    verify(sorted);
    std::vector<int> rev = sorted;
    loia::reverse(rev.begin(), rev.end());
    verify(rev);

    // Organ-pipe pattern.
    std::vector<int> pipe(512);
    for (int i = 0; i < 256; ++i) {
        pipe[i] = i;
        pipe[511 - i] = i;
    }
    verify(pipe);

    // Deterministic LCG pseudo-random 2048 elements with duplicates.
    std::vector<int> rnd(2048);
    loia::u64 state = 0x9e3779b97f4a7c15ULL;
    for (int &v : rnd) {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        v = static_cast<int>((state >> 33) % 500) - 250;
    }
    verify(rnd);

    // Custom descending comparator.
    loia::sort(rnd.begin(), rnd.end(), [](int a, int b) noexcept { return a > b; });
    for (loia::usize i = 1; i < rnd.size(); ++i) {
        EXPECT_GE(rnd[i - 1], rnd[i]);
    }

    // Move-only sorting.
    struct MoveKey {
        int key;

        explicit MoveKey(int k) : key(k) {}

        MoveKey(const MoveKey &) = delete;
        MoveKey &operator=(const MoveKey &) = delete;
        MoveKey(MoveKey &&) noexcept = default;
        MoveKey &operator=(MoveKey &&) noexcept = default;

        bool operator<(const MoveKey &o) const noexcept { return key < o.key; }
    };

    std::vector<MoveKey> mk;
    for (int i = 30; i >= 0; --i) mk.emplace_back(i * 3 % 11);
    loia::sort(mk.begin(), mk.end());
    for (loia::usize i = 1; i < mk.size(); ++i) {
        EXPECT_LE(mk[i - 1].key, mk[i].key);
    }
}

TEST(AlgoTest, LessStrictTotalOrderOnUnrelatedPointers) {
    int a = 1;
    int b = 2;
    int c = 3;
    int *null_p = nullptr;
    const int *ca = &a;

    loia::Less less{};
    // Irreflexivity.
    EXPECT_FALSE(less(&a, &a));
    EXPECT_FALSE(less(&a, ca));
    EXPECT_FALSE(less(ca, &a));
    EXPECT_FALSE(less(null_p, null_p));

    // Trichotomy & asymmetry across unrelated objects and nullptr.
    int *ptrs[] = {null_p, &a, &b, &c};
    for (int *p : ptrs) {
        for (int *q : ptrs) {
            if (p == q) {
                EXPECT_FALSE(less(p, q));
                EXPECT_FALSE(less(q, p));
            } else {
                EXPECT_NE(less(p, q), less(q, p));
            }
        }
    }

    // Transitivity: sorting unrelated pointers with loia::Less produces a valid strict total order.
    loia::Array<int *, 4> arr = {&c, &a, null_p, &b};
    loia::sort(arr.begin(), arr.end());
    EXPECT_EQ(arr[0], nullptr);
    for (loia::usize i = 1; i < arr.size(); ++i) {
        EXPECT_TRUE(less(arr[i - 1], arr[i]));
        EXPECT_FALSE(less(arr[i], arr[i - 1]));
    }

    // Multiple inheritance: pointer adjustment via composite pointer type preserves equivalence.
    struct B1 {
        int x = 1;
    };

    struct B2 {
        int y = 2;
    };

    struct Derived : B1, B2 {};

    Derived d;
    B2 *pb2 = &d;
    Derived *pd = &d;
    EXPECT_EQ(pb2, pd);
    EXPECT_FALSE(less(pb2, pd));
    EXPECT_FALSE(less(pd, pb2));
}

TEST(AlgoTest, InsertionSortAndStableSortPreserveRelativeOrder) {
    struct Item {
        int key;
        int seq;

        bool operator==(const Item &) const = default;
    };

    auto by_key = [](const Item &a, const Item &b) noexcept { return a.key < b.key; };

    auto check_size = [&](loia::usize n) {
        std::vector<Item> src(n);
        loia::u64 state = 0x123456789abcdef0ULL ^ n;
        for (loia::usize i = 0; i < n; ++i) {
            state = state * 6364136223846793005ULL + 1442695040888963407ULL;
            src[i] = {static_cast<int>((state >> 33) % 17) - 8, static_cast<int>(i)};
        }

        std::vector<Item> expected = src;
        std::stable_sort(expected.begin(), expected.end(), by_key);

        // In-place stable_sort.
        std::vector<Item> inplace = src;
        loia::stable_sort(inplace.begin(), inplace.end(), by_key);
        EXPECT_EQ(inplace, expected) << "in-place stable_sort mismatch for n=" << n;

        // Scratch-buffer stable_sort.
        std::vector<Item> buffered = src;
        std::vector<Item> scratch(n);
        loia::stable_sort(buffered.begin(), buffered.end(), scratch.begin(), by_key);
        EXPECT_EQ(buffered, expected) << "scratch stable_sort mismatch for n=" << n;

        if (n <= 64) {
            std::vector<Item> ins = src;
            loia::insertion_sort(ins.begin(), ins.end(), by_key);
            EXPECT_EQ(ins, expected) << "insertion_sort mismatch for n=" << n;
        }
    };

    for (loia::usize n : {0u, 1u, 2u, 3u, 15u, 16u, 17u, 31u, 32u, 33u, 64u, 255u, 512u, 2048u}) {
        check_size(n);
    }

    // Default-comparator overloads (2-arg in-place, 3-arg scratch, 2-arg insertion_sort).
    std::vector<int> v1 = {5, 1, 4, 2, 3, 2, 5, 0, -1, 9, 8, 7, 6, 3, 1, 2, 4, 5};
    std::vector<int> v2 = v1;
    std::vector<int> v3 = v1;
    std::vector<int> sc(v1.size());
    std::vector<int> gold = v1;
    std::stable_sort(gold.begin(), gold.end());

    loia::stable_sort(v1.begin(), v1.end());
    loia::stable_sort(v2.begin(), v2.end(), sc.begin());
    loia::insertion_sort(v3.begin(), v3.end());
    EXPECT_EQ(v1, gold);
    EXPECT_EQ(v2, gold);
    EXPECT_EQ(v3, gold);

    // Move-only elements in both scratch and in-place stable_sort.
    struct MoveItem {
        int key;
        int seq;

        MoveItem() noexcept : key(0), seq(0) {}

        MoveItem(int k, int s) noexcept : key(k), seq(s) {}

        MoveItem(const MoveItem &) = delete;
        MoveItem &operator=(const MoveItem &) = delete;
        MoveItem(MoveItem &&) noexcept = default;
        MoveItem &operator=(MoveItem &&) noexcept = default;
    };

    auto by_move_key = [](const MoveItem &a, const MoveItem &b) noexcept { return a.key < b.key; };

    std::vector<MoveItem> m1;
    std::vector<MoveItem> m2;
    for (int i = 0; i < 40; ++i) {
        int k = (i * 7) % 5;
        m1.emplace_back(k, i);
        m2.emplace_back(k, i);
    }
    std::vector<MoveItem> mscratch(m1.size());
    loia::stable_sort(m1.begin(), m1.end(), mscratch.begin(), by_move_key);
    loia::stable_sort(m2.begin(), m2.end(), by_move_key);
    for (loia::usize i = 0; i < m1.size(); ++i) {
        EXPECT_EQ(m1[i].key, m2[i].key);
        EXPECT_EQ(m1[i].seq, m2[i].seq);
        if (i > 0) {
            EXPECT_LE(m1[i - 1].key, m1[i].key);
            if (m1[i - 1].key == m1[i].key) {
                EXPECT_LT(m1[i - 1].seq, m1[i].seq);
            }
        }
    }
}

struct AdlSwapItem {
    int key = 0;
    int *swap_count = nullptr;

    constexpr bool operator<(const AdlSwapItem &other) const noexcept { return key < other.key; }

    friend constexpr void swap(AdlSwapItem &a, AdlSwapItem &b) noexcept {
        if (a.swap_count) ++(*a.swap_count);
        const int tmp = a.key;
        a.key = b.key;
        b.key = tmp;
    }
};

constexpr int constexpr_adl_swap_check() {
    int swaps = 0;
    loia::Array<AdlSwapItem, 4> arr = {{
        AdlSwapItem{4, &swaps},
        AdlSwapItem{1, &swaps},
        AdlSwapItem{3, &swaps},
        AdlSwapItem{2, &swaps},
    }};
    loia::reverse(arr.begin(), arr.end());
    if (arr[0].key != 2 || arr[3].key != 4) return -1;
    return swaps;
}

static_assert(constexpr_adl_swap_check() == 2);

TEST(AlgoTest, AdlSwapDispatchesToHiddenFriendAndAvoidsStdAmbiguity) {
    int swaps = 0;
    std::vector<AdlSwapItem> v;
    for (int i = 0; i < 40; ++i) {
        v.push_back(AdlSwapItem{(i * 13) % 40, &swaps});
    }

    // loia::reverse must invoke hidden friend swap.
    swaps = 0;
    loia::reverse(v.begin(), v.end());
    EXPECT_EQ(swaps, 20);

    // loia::sort (>16 elements triggers introsort partitioning & swaps) must invoke hidden friend swap.
    swaps = 0;
    loia::sort(v.begin(), v.end());
    EXPECT_GT(swaps, 0);
    for (loia::usize i = 1; i < v.size(); ++i) {
        EXPECT_LE(v[i - 1].key, v[i].key);
    }

    swaps = 0;
    auto middle = loia::rotate(v.begin(), v.begin() + 3, v.end());
    EXPECT_GT(swaps, 0);
    EXPECT_EQ(v.front().key, 3);
    EXPECT_EQ(middle->key, 0);

    // std:: type without specialized std::swap (std::byte) and loia:: type without specialized swap (StrView)
    // must compile and sort without ambiguity.
    loia::Array<std::byte, 4> bytes = {{std::byte{3}, std::byte{1}, std::byte{4}, std::byte{2}}};
    loia::reverse(bytes.begin(), bytes.end());
    loia::sort(bytes.begin(), bytes.end());
    EXPECT_EQ(bytes[0], std::byte{1});
    EXPECT_EQ(bytes[3], std::byte{4});

    loia::Array<loia::StrView, 3> views = {{"charlie", "alpha", "bravo"}};
    loia::reverse(views.begin(), views.end());
    loia::sort(views.begin(), views.end());
    EXPECT_EQ(views[0], "alpha");
    EXPECT_EQ(views[2], "charlie");
}

struct ExplicitThrowingBoolProxy {
    bool value = false;

    operator int() const noexcept { return value ? 1 : 0; }

    explicit operator bool() const { return value; }
};

struct ExplicitThrowingLtElem {
    int v = 0;

    ExplicitThrowingBoolProxy operator<(const ExplicitThrowingLtElem &o) const noexcept { return {v < o.v}; }
};

template <class T>
concept CanLess = requires(const T &a, const T &b) { loia::Less{}(a, b); };

static_assert(!CanLess<ExplicitThrowingLtElem>);
static_assert(!loia::NothrowLtComparable<ExplicitThrowingLtElem>);

TEST(AlgoTest, MutableSpanDefaultComparisonsInvokeConstOverloads) {
    struct MutableThrowConstNothrowEq {
        int v = 0;

        bool operator==(MutableThrowConstNothrowEq &o) {
            (void) o;
#if defined(__cpp_exceptions)
            throw 42;
#else
            __builtin_trap();
#endif
        }

        bool operator==(const MutableThrowConstNothrowEq &o) const noexcept { return v == o.v; }
    };

    loia::Array<MutableThrowConstNothrowEq, 3> a = {{{1}, {2}, {3}}};
    loia::Array<MutableThrowConstNothrowEq, 3> b = {{{1}, {2}, {3}}};
    loia::Span<MutableThrowConstNothrowEq> sa = a.as_span();
    loia::Span<MutableThrowConstNothrowEq> sb = b.as_span();
    EXPECT_TRUE(loia::equal(sa, sb));
    EXPECT_TRUE(loia::equal(sa.begin(), sa.end(), sb.begin(), sb.end()));
    EXPECT_EQ(loia::find(sa, MutableThrowConstNothrowEq{2}), &a[1]);
    EXPECT_EQ(loia::find_index(sa, MutableThrowConstNothrowEq{3}), 2u);
    EXPECT_TRUE(loia::contains(sa, MutableThrowConstNothrowEq{1}));
}

template <class Comp>
concept CanFindExtrema = requires(loia::Span<int> s, Comp comp) {
    loia::min_element(s, comp);
    loia::max_element(s, comp);
    loia::minmax_element(s, comp);
    loia::minmax(s[0], s[1], comp);
};

template <class T>
concept CanCountEqual = requires(loia::Span<T> s) { loia::count(s, s[0]); };

template <class T>
concept CanRemoveEqual = requires(loia::Span<T> s) { loia::remove(s, s[0]); };

struct ThrowingEquality {
    bool operator==(const ThrowingEquality &) const noexcept(false);
};

static_assert(CanFindExtrema<loia::Less>);
static_assert(!CanFindExtrema<decltype([](int x, int y) { return x < y; })>);
static_assert(!CanCountEqual<ThrowingEquality>);
static_assert(!CanRemoveEqual<ThrowingEquality>);

constexpr bool extrema_and_counts() {
    constexpr auto odd = [](int x) { return (x & 1) != 0; };
    constexpr auto greater = [](int x, int y) noexcept { return x > y; };
    int values[] = {1, 1, 3, 7, 7};
    loia::Span<int, 5> s(values);
    const auto mm = loia::minmax_element(s);
    const auto rev = loia::minmax_element(s.begin(), s.end(), greater);
    const auto tied = loia::minmax(values[3], values[4]);
    const auto inverted = loia::minmax(values[0], values[4], greater);
    return mm.first == values && mm.second == values + 4 && rev.first == values + 3 && rev.second == values + 1 &&
           &tied.first == values + 3 && &tied.second == values + 4 && &inverted.first == values + 4 && &inverted.second == values &&
           loia::min_element(s) == values && loia::max_element(s) == values + 3 && loia::min_element(s, greater) == values + 3 &&
           loia::max_element(s.begin(), s.end(), greater) == values && loia::any_of(s, odd) && loia::all_of(s, odd) &&
           !loia::none_of(s, odd) && loia::find_if_not(s, odd) == s.end() && loia::count_if(s, odd) == 5 && loia::count(s, 7) == 2 &&
           loia::count(s.begin(), s.end(), 5) == 0 && loia::lower_bound(s, 7) == values + 3 && loia::upper_bound(s, 1) == values + 2;
}

static_assert(extrema_and_counts());

TEST(AlgoTest, EmptyAndSingletonRanges) {
    loia::Span<int> s;
    const auto positive = [](int x) { return x > 0; };
    EXPECT_EQ(loia::min_element(s), s.end());
    EXPECT_EQ(loia::max_element(s), s.end());
    EXPECT_EQ(loia::minmax_element(s).first, s.end());
    EXPECT_EQ(loia::minmax_element(s).second, s.end());
    EXPECT_TRUE(loia::all_of(s, positive));
    EXPECT_TRUE(loia::none_of(s, positive));
    EXPECT_FALSE(loia::any_of(s, positive));
    EXPECT_EQ(loia::count(s, 1), 0u);
    EXPECT_EQ(loia::count_if(s, positive), 0u);
    EXPECT_EQ(loia::rotate(s, 0), s.end());
    EXPECT_EQ(loia::remove(s, 0), s.end());
    EXPECT_EQ(loia::unique(s), s.end());
    EXPECT_EQ(loia::find_if_not(s, positive), s.end());
    EXPECT_EQ(loia::accumulate(s, 17), 17);
    int dest = 42;
    EXPECT_EQ(loia::merge(s, s, &dest), &dest);
    EXPECT_EQ(loia::set_difference(s, s, &dest), &dest);
    EXPECT_EQ(dest, 42);

    s = loia::Span<int>(&dest, 1);
    auto mm = loia::minmax_element(s);
    EXPECT_EQ(mm.first, s.begin());
    EXPECT_EQ(mm.second, s.begin());
    EXPECT_EQ(loia::rotate(s, 0), s.end());
    EXPECT_EQ(loia::rotate(s, 1), s.begin());
    EXPECT_EQ(loia::remove(s, 0), s.end());
    EXPECT_EQ(loia::remove_if(s, positive), s.begin());
}

TEST(AlgoTest, StableCompactionRotationAndFold) {
    int values[] = {8, 3, 8, 4, 6, 8, 2};
    loia::Span<int> all(values);
    const auto kept = all.first(static_cast<loia::usize>(loia::remove(all, 8) - values));
    EXPECT_EQ(kept.size(), 4u);
    EXPECT_EQ(loia::find_if_not(kept, [](int x) { return x > 2; }), values + 3);
    EXPECT_EQ(loia::rotate(kept, 1), values + 3);
    EXPECT_EQ(loia::accumulate(kept, 0, [](int a, int b) { return 10 * a + b; }), 4623);
    EXPECT_EQ(loia::accumulate(kept.begin(), kept.end(), 10), 25);
    EXPECT_EQ(loia::remove_if(kept, [](int n) { return n % 3 == 0; }), values + 2);
    EXPECT_EQ(values[0], 4);
    EXPECT_EQ(values[1], 2);

    int sorted[] = {9, 9, 6, 4, 4};
    loia::Span<int, 5> desc(sorted);
    auto greater = [](int a, int b) noexcept { return a > b; };
    EXPECT_EQ(loia::lower_bound(desc, 4, greater), sorted + 3);
    EXPECT_EQ(loia::upper_bound(desc, 9, greater), sorted + 2);
    EXPECT_EQ(loia::unique(desc, [](int a, int b) noexcept { return a == b; }), sorted + 3);
    EXPECT_EQ(sorted[1], 6);
    EXPECT_EQ(sorted[2], 4);
}

TEST(AlgoTest, SortedRangeMergeAndMultisetDifference) {
    using Item = loia::Pair<int, char>;
    Item left[] = {{3, 'a'}, {2, 'b'}, {2, 'c'}, {1, 'd'}};
    Item right[] = {{2, 'x'}, {1, 'y'}, {1, 'z'}};
    auto desc = [](const Item &x, const Item &y) noexcept { return x.first > y.first; };
    Item output[7]{};
    EXPECT_EQ(loia::merge(loia::Span(left), loia::Span(right), output, desc), output + 7);
    for (int i = 0; i < 7; ++i) EXPECT_EQ(output[i].second, "abcxdyz"[i]);
    EXPECT_EQ(loia::set_difference(left, left + 4, right, right + 3, output, desc), output + 2);
    EXPECT_EQ(output[0].second, 'a');
    EXPECT_EQ(output[1].second, 'c');
    EXPECT_EQ(loia::set_difference(right, right + 3, left, left + 4, output, desc), output + 1);
    EXPECT_EQ(output[0].second, 'z');
}

TEST(AlgoTest, SortsPreserveMoveOnlyOwnershipAndStableTies) {
    struct Entry {
        int key;
        std::unique_ptr<int> serial;

        Entry(int k, int id) : key(k), serial(std::make_unique<int>(id)) {}
    };

    const auto by_key = [](const Entry &a, const Entry &b) noexcept { return a.key < b.key; };
    for (bool stable : {false, true}) {
        std::vector<Entry> data;
        constexpr int size = 513;
        for (int i = 0; i < size; ++i) data.emplace_back((size - i) % 11, i);
        if (stable)
            loia::stable_sort(data.begin(), data.end(), by_key);
        else
            loia::sort(data.begin(), data.end(), by_key);
        bool seen[size]{};
        for (int i = 0; i < size; ++i) {
            ASSERT_TRUE(data[i].serial);
            const int id = *data[i].serial;
            ASSERT_GE(id, 0);
            ASSERT_LT(id, size);
            ASSERT_FALSE(seen[id]);
            seen[id] = true;
            EXPECT_EQ(data[i].key, (size - id) % 11);
            if (i == 0) continue;
            EXPECT_LE(data[i - 1].key, data[i].key);
            if (stable && data[i - 1].key == data[i].key) EXPECT_LT(*data[i - 1].serial, id);
        }
    }
}

TEST(AlgoTest, NearlySortedAndEqualInputsTakeLinearComparisons) {
    std::vector<int> data(4096);
    int comparisons = 0;
    auto by_value = [&](int a, int b) noexcept {
        ++comparisons;
        return a < b;
    };
    for (bool all_equal : {false, true}) {
        for (int i = 0; i < 4096; ++i) data[i] = all_equal ? 3 : i;
        std::swap(data[1800], data[1801]);
        comparisons = 0;
        loia::sort(data.begin(), data.end(), by_value);
        EXPECT_TRUE(std::is_sorted(data.begin(), data.end()));
        EXPECT_LT(comparisons, 2 * 4096);
    }
}

} // namespace
