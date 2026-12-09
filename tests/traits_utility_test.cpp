#include <functional>

#include <loia/test.h>
#include <loia/traits.h>
#include <loia/types.h>
#include <loia/utility.h>

namespace {

struct BaseType {};

struct DerivedType : BaseType {};

struct UnrelatedType {};

enum class Color : loia::u16 { Red = 1, Green = 7, Blue = 42 };
enum class SignedColor : loia::i16 { Neg = -5, Zero = 0, Pos = 5 };

enum UnscopedEnum { UnscopedA = -1, UnscopedB = 1 };

struct SampleObj {
    int value = 10;

    int add(int x) { return value + x; }

    int mul(int x) const noexcept { return value * x; }
};

struct MoveOnly {
    int v;

    explicit MoveOnly(int x) : v(x) {}

    MoveOnly(const MoveOnly &) = delete;
    MoveOnly &operator=(const MoveOnly &) = delete;

    MoveOnly(MoveOnly &&o) noexcept : v(loia::exchange(o.v, -1)) {}

    MoveOnly &operator=(MoveOnly &&o) noexcept {
        v = loia::exchange(o.v, -1);
        return *this;
    }
};

struct ThrowingMove {
    ThrowingMove() = default;

    ThrowingMove(const ThrowingMove &) {}

    ThrowingMove(ThrowingMove &&) {}
};

// Compile-time checks for traits.h.
static_assert(loia::SameAs<loia::remove_cvref_t<const volatile int &>, int>);
static_assert(loia::SameAs<loia::remove_cvref_t<int &&>, int>);
static_assert(loia::SameAs<loia::remove_reference_t<int &>, int>);
static_assert(loia::SameAs<loia::conditional_t<true, int, double>, int>);
static_assert(loia::SameAs<loia::conditional_t<false, int, double>, double>);
static_assert(loia::SameAs<loia::enable_if_t<true, long>, long>);
static_assert(loia::SameAs<loia::decay_t<int[4]>, int *>);
static_assert(loia::SameAs<loia::decay_t<const int &>, int>);
static_assert(loia::SameAs<loia::decay_t<int(double)>, int (*)(double)>);
static_assert(loia::SameAs<loia::underlying_type_t<Color>, loia::u16>);

static_assert(loia::DerivedFrom<DerivedType, BaseType>);
static_assert(!loia::DerivedFrom<BaseType, DerivedType>);
static_assert(!loia::DerivedFrom<UnrelatedType, BaseType>);
static_assert(loia::ConvertibleTo<DerivedType *, BaseType *>);
static_assert(!loia::ConvertibleTo<BaseType *, DerivedType *>);
static_assert(loia::Integral<int>);
static_assert(loia::SignedIntegral<loia::i64>);
static_assert(loia::UnsignedIntegral<loia::u64>);
static_assert(!loia::Integral<double>);
static_assert(loia::FloatingPoint<float>);
static_assert(loia::FloatingPoint<double>);
static_assert(loia::Enum<Color>);
static_assert(!loia::Enum<int>);

// is_signed_v / is_unsigned_v must be false for enums and non-arithmetic types.
static_assert(loia::is_signed_v<int>);
static_assert(loia::is_signed_v<double>);
static_assert(!loia::is_signed_v<unsigned int>);
static_assert(!loia::is_signed_v<bool>);
static_assert(!loia::is_signed_v<Color>);
static_assert(!loia::is_signed_v<SignedColor>);
static_assert(!loia::is_signed_v<UnscopedEnum>);
static_assert(!loia::is_signed_v<SampleObj>);

static_assert(loia::is_unsigned_v<unsigned int>);
static_assert(loia::is_unsigned_v<bool>);
static_assert(!loia::is_unsigned_v<int>);
static_assert(!loia::is_unsigned_v<double>);
static_assert(!loia::is_unsigned_v<Color>);
static_assert(!loia::is_unsigned_v<SignedColor>);
static_assert(!loia::is_unsigned_v<UnscopedEnum>);
static_assert(!loia::is_unsigned_v<SampleObj>);

// is_scalar_v and pointer-width integer aliases.
static_assert(loia::is_scalar_v<int>);
static_assert(loia::is_scalar_v<const double>);
static_assert(loia::is_scalar_v<Color>);
static_assert(loia::is_scalar_v<const SignedColor>);
static_assert(loia::is_scalar_v<int *>);
static_assert(loia::is_scalar_v<const void *const>);
static_assert(loia::is_scalar_v<loia::nullptr_t>);
static_assert(loia::is_scalar_v<int SampleObj::*>);
static_assert(loia::is_scalar_v<int (SampleObj::*)(int)>);
static_assert(!loia::is_scalar_v<SampleObj>);
static_assert(!loia::is_scalar_v<int[4]>);
static_assert(!loia::is_scalar_v<int &>);
static_assert(!loia::is_scalar_v<void>);
static_assert(!loia::is_scalar_v<void()>);

static_assert(sizeof(loia::uptr) == sizeof(void *));
static_assert(sizeof(loia::iptr) == sizeof(void *));
static_assert(loia::UnsignedIntegral<loia::uptr>);
static_assert(loia::SignedIntegral<loia::iptr>);

// loia::types namespace aliases match loia:: top-level aliases and exact widths.
static_assert(loia::SameAs<loia::types::i8, loia::i8> && sizeof(loia::types::i8) == 1 && loia::SignedIntegral<loia::types::i8>);
static_assert(loia::SameAs<loia::types::i16, loia::i16> && sizeof(loia::types::i16) == 2 && loia::SignedIntegral<loia::types::i16>);
static_assert(loia::SameAs<loia::types::i32, loia::i32> && sizeof(loia::types::i32) == 4 && loia::SignedIntegral<loia::types::i32>);
static_assert(loia::SameAs<loia::types::i64, loia::i64> && sizeof(loia::types::i64) == 8 && loia::SignedIntegral<loia::types::i64>);
static_assert(loia::SameAs<loia::types::u8, loia::u8> && sizeof(loia::types::u8) == 1 && loia::UnsignedIntegral<loia::types::u8>);
static_assert(loia::SameAs<loia::types::u16, loia::u16> && sizeof(loia::types::u16) == 2 && loia::UnsignedIntegral<loia::types::u16>);
static_assert(loia::SameAs<loia::types::u32, loia::u32> && sizeof(loia::types::u32) == 4 && loia::UnsignedIntegral<loia::types::u32>);
static_assert(loia::SameAs<loia::types::u64, loia::u64> && sizeof(loia::types::u64) == 8 && loia::UnsignedIntegral<loia::types::u64>);
static_assert(loia::SameAs<loia::types::isize, loia::isize> && loia::SameAs<loia::ptrdiff_t, loia::isize>);
static_assert(loia::SameAs<loia::types::usize, loia::usize> && loia::SameAs<loia::size_t, loia::usize>);
static_assert(loia::SameAs<loia::types::iptr, loia::iptr> && loia::SameAs<loia::types::uptr, loia::uptr>);
static_assert(loia::SameAs<loia::types::f32, loia::f32> && sizeof(loia::types::f32) == 4 && loia::FloatingPoint<loia::types::f32>);
static_assert(loia::SameAs<loia::types::f64, loia::f64> && sizeof(loia::types::f64) == 8 && loia::FloatingPoint<loia::types::f64>);

constexpr loia::types::i32 test_using_namespace_types() {
    using namespace loia::types;
    i8 a = -1;
    u16 b = 10;
    i32 c = static_cast<i32>(a) + static_cast<i32>(b);
    f32 d = 2.0f;
    f64 e = 3.0;
    usize u = 4;
    isize s = -2;
    return c + static_cast<i32>(d) + static_cast<i32>(e) + static_cast<i32>(u) + static_cast<i32>(s);
}

static_assert(test_using_namespace_types() == 16);

static_assert(loia::is_trivially_copyable_v<int>);
static_assert(loia::is_trivially_destructible_v<int>);
static_assert(loia::is_trivially_copy_constructible_v<int>);
static_assert(loia::is_trivially_move_constructible_v<int>);
static_assert(loia::is_nothrow_move_constructible_v<MoveOnly>);
static_assert(!loia::is_copy_constructible_v<MoveOnly>);
static_assert(!loia::is_nothrow_move_constructible_v<ThrowingMove>);
static_assert(!loia::is_trivially_copyable_v<ThrowingMove>);

// Invoke trait checks across free functions, lambdas, member pointers, and ref wrappers.
using AddFn = int (SampleObj::*)(int);
using MulFn = int (SampleObj::*)(int) const noexcept;
using ValMem = int SampleObj::*;

static_assert(loia::is_invocable_v<AddFn, SampleObj &, int>);
static_assert(!loia::is_invocable_v<AddFn, const SampleObj &, int>);
static_assert(loia::is_invocable_r_v<long, AddFn, SampleObj &, int>);
static_assert(!loia::is_nothrow_invocable_r_v<int, AddFn, SampleObj &, int>);
static_assert(loia::is_nothrow_invocable_r_v<int, MulFn, const SampleObj &, int>);
static_assert(loia::is_nothrow_invocable_r_v<int, MulFn, const SampleObj *, int>);
static_assert(loia::is_nothrow_invocable_r_v<int, MulFn, std::reference_wrapper<const SampleObj>, int>);
static_assert(loia::SameAs<loia::invoke_result_t<ValMem, SampleObj &>, int &>);
static_assert(loia::SameAs<loia::invoke_result_t<ValMem, const SampleObj &>, const int &>);

// Pair triviality & constexpr checks.
static_assert(loia::is_trivially_copyable_v<loia::Pair<int, double>>);

constexpr int constexpr_utility_suite() {
    int a = 3;
    int b = 9;
    loia::swap(a, b);
    int old = loia::exchange(a, 100);
    loia::Pair p{1, 2};
    loia::Pair q{1, 5};
    int res = (a == 100 && b == 3 && old == 9 && p < q && p != q) ? 1 : 0;
    loia::ignore = a;
    loia::ignore = 42;
    loia::ignore = loia::ignore = p;
    static_assert(noexcept(loia::ignore = a));
    res += static_cast<int>(loia::to_underlying(Color::Blue));
    int deferred = 0;
    {
        loia::Defer d([&] { deferred += 10; });
        loia::Defer dismissed([&] { deferred += 1000; });
        dismissed.dismiss();
    }
    return res + deferred;
}

static_assert(constexpr_utility_suite() == 53);

// bit_cast constexpr checks and constraints.
static_assert(loia::bit_cast<loia::u32>(1.0f) == 0x3f800000u);
static_assert(loia::bit_cast<float>(0x3f800000u) == 1.0f);
static_assert(loia::bit_cast<loia::u64>(-0.0) == 0x8000000000000000ULL);

template <class To, class From>
concept CanBitCast = requires(const From &f) { loia::bit_cast<To>(f); };

static_assert(CanBitCast<loia::u32, float>);
static_assert(!CanBitCast<loia::u64, float>);
static_assert(!CanBitCast<loia::u32, MoveOnly>);

TEST("TraitsUtilityTest/MoveForwardExchangeSwap") {
    MoveOnly a(10);
    MoveOnly b(20);
    loia::swap(a, b);
    CHECK(a.v == 20);
    CHECK(b.v == 10);

    MoveOnly c = loia::exchange(a, MoveOnly(99));
    CHECK(c.v == 20);
    CHECK(a.v == 99);

    int arr1[3] = {1, 2, 3};
    int arr2[3] = {4, 5, 6};
    loia::swap(arr1, arr2);
    CHECK(arr1[0] == 4);
    CHECK(arr1[2] == 6);
    CHECK(arr2[0] == 1);
    CHECK(arr2[2] == 3);
}

TEST("TraitsUtilityTest/PairOperationsAndStructuredBindings") {
    loia::Pair p1{2, 10};
    loia::Pair p2{2, 20};
    loia::Pair p3{3, 1};
    CHECK(p1 < p2);
    CHECK(p2 < p3);
    CHECK(p3 > p1);
    CHECK(p1 <= p1);
    CHECK(p1 >= p1);
    CHECK(p1 != p2);

    loia::swap(p1, p3);
    auto [k, v] = p1;
    CHECK(k == 3);
    CHECK(v == 1);
}

TEST("TraitsUtilityTest/DeferRunsInReverseOrderAndSupportsMoveDismiss") {
    int log = 0;
    {
        loia::Defer d1([&] { log = log * 10 + 1; });
        loia::Defer d2([&] { log = log * 10 + 2; });
        loia::Defer d3 = loia::make_defer([&] { log = log * 10 + 3; });
        loia::Defer d3_moved = loia::move(d3);
        CHECK(!d3.active());
        CHECK(d3_moved.active());

        loia::Defer skipped([&] { log = -999; });
        skipped.dismiss();
        CHECK(!skipped.active());
    }
    CHECK(log == 321);
}

TEST("TraitsUtilityTest/InvokeMemberPointersAndRefWrapper") {
    SampleObj obj{7};
    CHECK(loia::invoke(&SampleObj::add, obj, 5) == 12);
    CHECK(loia::invoke(&SampleObj::mul, &obj, 6) == 42);
    CHECK(loia::invoke(&SampleObj::mul, std::cref(obj), 3) == 21);
    CHECK(loia::invoke(&SampleObj::value, obj) == 7);
    loia::invoke(&SampleObj::value, obj) = 19;
    CHECK(obj.value == 19);
}

TEST("TraitsUtilityTest/IgnoreAndConstructDestroyAt") {
    MoveOnly m(77);
    loia::ignore = m;
    loia::ignore = MoveOnly(88);
    CHECK(m.v == 77);

    struct Tracked {
        int *counter;
        int val;

        Tracked(int *c, int v) noexcept : counter(c), val(v) { ++(*counter); }

        ~Tracked() { --(*counter); }
    };

    int alive = 0;
    alignas(Tracked) unsigned char buf[sizeof(Tracked)];
    Tracked *p = loia::construct_at(reinterpret_cast<Tracked *>(buf), &alive, 123);
    CHECK(alive == 1);
    CHECK(p->val == 123);
    loia::destroy_at(p);
    CHECK(alive == 0);

    alignas(int) unsigned char const_buf[sizeof(int)];
    const int *cp = loia::construct_at(reinterpret_cast<const int *>(const_buf), 456);
    CHECK(*cp == 456);
    loia::destroy_at(cp);
}

TEST("TraitsTest/NothrowContractsConcepts") {
    struct ThrowingDtor {
        ~ThrowingDtor() noexcept(false) {}
    };

    struct ImmovableOk {
        ImmovableOk() = default;
        ImmovableOk(const ImmovableOk &) = delete;
        ImmovableOk(ImmovableOk &&) = delete;
        ImmovableOk &operator=(const ImmovableOk &) = delete;
        ImmovableOk &operator=(ImmovableOk &&) = delete;
        ~ImmovableOk() noexcept = default;
    };

    struct ThrowingBool {
        operator bool() const { return true; }
    };

    struct NothrowBool {
        operator bool() const noexcept { return true; }
    };

    struct GoodCmp {
        int v = 0;

        bool operator==(const GoodCmp &o) const noexcept { return v == o.v; }

        bool operator<(const GoodCmp &o) const noexcept { return v < o.v; }
    };

    struct ThrowingCmp {
        int v = 0;

        bool operator==(const ThrowingCmp &o) const { return v == o.v; }

        bool operator<(const ThrowingCmp &o) const { return v < o.v; }
    };

    struct ThrowingProxyCmp {
        ThrowingBool operator==(const ThrowingProxyCmp &) const noexcept { return {}; }

        ThrowingBool operator<(const ThrowingProxyCmp &) const noexcept { return {}; }
    };

    struct GoodPred {
        bool operator()(int a, int b) const noexcept { return a < b; }
    };

    struct ThrowingPred {
        bool operator()(int a, int b) const { return a < b; }
    };

    struct ThrowingProxyPred {
        ThrowingBool operator()(int, int) const noexcept { return {}; }
    };

    struct ExplicitThrowingBoolProxy {
        operator int() const noexcept { return 1; }

        explicit operator bool() const { return true; }
    };

    struct ExplicitThrowingBoolCmp {
        ExplicitThrowingBoolProxy operator==(const ExplicitThrowingBoolCmp &) const noexcept { return {}; }

        ExplicitThrowingBoolProxy operator<(const ExplicitThrowingBoolCmp &) const noexcept { return {}; }
    };

    struct ExplicitThrowingBoolPred {
        ExplicitThrowingBoolProxy operator()(int, int) const noexcept { return {}; }
    };

    static_assert(loia::NothrowConvertibleTo<NothrowBool, bool>);
    static_assert(!loia::NothrowConvertibleTo<ThrowingBool, bool>);
    static_assert(loia::NothrowConvertibleTo<ExplicitThrowingBoolProxy, bool>);

    static_assert(loia::NothrowMoveOrImmovable<int>);
    static_assert(loia::NothrowMoveOrImmovable<MoveOnly>);
    static_assert(loia::NothrowMoveOrImmovable<ImmovableOk>);
    static_assert(!loia::NothrowMoveOrImmovable<ThrowingMove>);
    static_assert(!loia::NothrowMoveOrImmovable<ThrowingDtor>);

    static_assert(loia::NothrowRelocatable<int>);
    static_assert(loia::NothrowRelocatable<MoveOnly>);
    static_assert(!loia::NothrowRelocatable<ImmovableOk>);
    static_assert(!loia::NothrowRelocatable<ThrowingMove>);
    static_assert(!loia::NothrowRelocatable<ThrowingDtor>);

    static_assert(loia::NothrowEqComparable<int>);
    static_assert(loia::NothrowEqComparable<GoodCmp>);
    static_assert(!loia::NothrowEqComparable<ThrowingCmp>);
    static_assert(!loia::NothrowEqComparable<ThrowingProxyCmp>);
    static_assert(!loia::NothrowEqComparable<ExplicitThrowingBoolCmp>);

    static_assert(loia::NothrowLtComparable<int>);
    static_assert(loia::NothrowLtComparable<GoodCmp>);
    static_assert(!loia::NothrowLtComparable<ThrowingCmp>);
    static_assert(!loia::NothrowLtComparable<ThrowingProxyCmp>);
    static_assert(!loia::NothrowLtComparable<ExplicitThrowingBoolCmp>);

    static_assert(loia::NothrowBinaryPredicate<const GoodPred, int>);
    static_assert(!loia::NothrowBinaryPredicate<const ThrowingPred, int>);
    static_assert(!loia::NothrowBinaryPredicate<const ThrowingProxyPred, int>);
    static_assert(!loia::NothrowBinaryPredicate<const ExplicitThrowingBoolPred, int>);
}

} // namespace
