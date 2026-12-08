#include <cstdint>
#include <cstring>
#include <functional>

#include <gtest/gtest.h>
#include <loia/alloc.h>
#include <loia/array.h>
#include <loia/box.h>
#include <loia/expected.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/traits.h>
#include <loia/unique_fn.h>
#include <loia/utility.h>
#include <loia/vec.h>

namespace {

// Intrusive opt-in type (non-trivially-copyable because of custom move/dtor).
struct OptInReloc {
    using trivially_relocatable_self = OptInReloc;

    int value = 0;
    int *moves = nullptr;
    int *dtors = nullptr;

    OptInReloc(int v, int *m = nullptr, int *d = nullptr) noexcept : value(v), moves(m), dtors(d) {}

    OptInReloc(OptInReloc &&other) noexcept : value(other.value), moves(other.moves), dtors(other.dtors) {
        other.value = -1;
        other.dtors = nullptr;
        if (moves) ++(*moves);
    }

    OptInReloc(const OptInReloc &) = delete;
    OptInReloc &operator=(const OptInReloc &) = delete;
    OptInReloc &operator=(OptInReloc &&) = delete;

    ~OptInReloc() noexcept {
        if (dtors) ++(*dtors);
    }
};

// Derived from OptInReloc inherits trivially_relocatable_self = OptInReloc != DerivedFromOptIn.
struct DerivedFromOptIn : OptInReloc {
    int extra = 0;

    explicit DerivedFromOptIn(int v) noexcept : OptInReloc(v), extra(v + 1) {}
};

// Self-referential type that is NOT trivially relocatable.
struct SelfRef {
    int value = 0;
    int *self_ptr = nullptr;
    int *moves = nullptr;
    int *dtors = nullptr;

    SelfRef(int v, int *m = nullptr, int *d = nullptr) noexcept : value(v), self_ptr(&value), moves(m), dtors(d) {}

    SelfRef(SelfRef &&other) noexcept : value(other.value), self_ptr(&value), moves(other.moves), dtors(other.dtors) {
        other.value = -1;
        other.self_ptr = &other.value;
        other.dtors = nullptr;
        if (moves) ++(*moves);
    }

    SelfRef(const SelfRef &) = delete;
    SelfRef &operator=(const SelfRef &) = delete;
    SelfRef &operator=(SelfRef &&) = delete;

    ~SelfRef() noexcept {
        if (dtors) ++(*dtors);
    }

    bool valid() const noexcept { return self_ptr == &value; }
};

struct CustomDtorPod {
    int x = 0;

    ~CustomDtorPod() {}
};

struct CustomDtorEmpty {
    ~CustomDtorEmpty() {}
};

struct AggWithBox {
    int id;
    loia::Box<int> payload;
};

struct AggWithArrayOfBox {
    loia::Array<loia::Box<int>, 3> items;
    double weight;
};

struct AggWithRawArrayOfBox {
    loia::Box<int> items[3];
    double weight;
};

struct AggWithStringAndCustomDtor {
    loia::String s;

    ~AggWithStringAndCustomDtor() {}
};

struct SelfRefBase {
    int x = 0;
    int *p = &x;
    SelfRefBase() = default;

    SelfRefBase(const SelfRefBase &o) : x(o.x), p(&x) {}

    SelfRefBase(SelfRefBase &&o) noexcept : x(o.x), p(&x) {}

    SelfRefBase &operator=(const SelfRefBase &o) {
        x = o.x;
        p = &x;
        return *this;
    }
};

struct DerivedSelfRef : SelfRefBase {
    int y = 0;
};

struct MultiArgSelfRefBase {
    int a;
    int b;
    int *p;

    MultiArgSelfRefBase(int a_, int b_) noexcept : a(a_), b(b_), p(&a) {}

    MultiArgSelfRefBase(const MultiArgSelfRefBase &o) noexcept : a(o.a), b(o.b), p(&a) {}

    MultiArgSelfRefBase(MultiArgSelfRefBase &&o) noexcept : a(o.a), b(o.b), p(&a) {}
};

struct DerivedSelfRefWithString : MultiArgSelfRefBase {
    loia::String name;
};

struct EmptyCustomDtor {
    ~EmptyCustomDtor() {}
};

struct DerivedNonTrivEmpty : EmptyCustomDtor {
    loia::Box<int> payload;
};

struct NoexceptCopyNonTrivDtor {
    int x = 0;
    NoexceptCopyNonTrivDtor() noexcept = default;

    NoexceptCopyNonTrivDtor(const NoexceptCopyNonTrivDtor &o) noexcept : x(o.x) {}

    NoexceptCopyNonTrivDtor(NoexceptCopyNonTrivDtor &&o) noexcept : x(o.x) {}

    ~NoexceptCopyNonTrivDtor() noexcept {}
};

struct AggNoexceptCopyCustomDtor {
    NoexceptCopyNonTrivDtor field;

    ~AggNoexceptCopyCustomDtor() noexcept {}
};

struct GoodRow {
    loia::String name;
    loia::Vec<int> ids;
    int flags;
};

struct GoodBox {
    int id;
    loia::Box<int> payload;
};

struct AggWithNonReloc {
    int id;
    SelfRef ref;
};

struct AggWithRefMember {
    int &r;
    loia::Box<int> payload;
};

struct AggNonDefaultCtorMember {
    OptInReloc a;
    int b;
};

struct ExternalOptIn {
    int x = 0;

    ExternalOptIn(ExternalOptIn &&other) noexcept : x(other.x) { other.x = 0; }

    ~ExternalOptIn() {}
};

struct alignas(64) OverAligned64 {
    int data[16];
};

struct LifecycleCounter {
    int id = 0;
    int *alive = nullptr;

    LifecycleCounter(int i, int *a) noexcept : id(i), alive(a) { ++(*alive); }

    LifecycleCounter(const LifecycleCounter &) = delete;
    LifecycleCounter &operator=(const LifecycleCounter &) = delete;

    ~LifecycleCounter() noexcept {
        if (alive) --(*alive);
    }
};

struct IncompleteType;

// Pimpl-style holder using niche-optimized Optional<Box<IncompleteType>> while IncompleteType is incomplete.
struct IncompleteHolder {
    loia::Optional<loia::Box<IncompleteType>> ptr;

    IncompleteHolder() noexcept = default;
    IncompleteHolder(IncompleteHolder &&) noexcept = default;
    ~IncompleteHolder();
    IncompleteHolder &operator=(IncompleteHolder &&) noexcept;
};

struct NonMovable {
    NonMovable() = default;
    NonMovable(const NonMovable &) = delete;
    NonMovable(NonMovable &&) = delete;
};

struct AggWithNonMovable {
    NonMovable nm;
};

union PodUnion {
    int a;
    double b;
};

union NonTrivialUnion {
    int a;
    loia::Box<int> b;

    NonTrivialUnion() : a(0) {}

    ~NonTrivialUnion() {}
};

struct Polymorphic {
    virtual ~Polymorphic() = default;
    int x = 0;
};

#if defined(__cpp_exceptions)
struct ThrowingCtor {
    explicit ThrowingCtor(bool should_throw) {
        if (should_throw) throw 42;
    }
};
#endif

} // namespace

namespace loia {

template <>
struct IsTriviallyRelocatable<ExternalOptIn> : true_type {};

template <>
struct IsTriviallyRelocatable<NoexceptCopyNonTrivDtor> : true_type {};

} // namespace loia

// Static checks for concepts and IsTriviallyRelocatable resolution order.
static_assert(loia::Movable<int>);
static_assert(loia::NothrowMovable<int>);
static_assert(loia::Copyable<int>);
static_assert(loia::Relocatable<int>);

static_assert(loia::Movable<loia::Box<int>>);
static_assert(loia::NothrowMovable<loia::Box<int>>);
static_assert(!loia::Copyable<loia::Box<int>>);
static_assert(loia::Relocatable<loia::Box<int>>);

static_assert(!loia::Movable<OptInReloc>); // move-assign deleted
static_assert(loia::Relocatable<OptInReloc>);

static_assert(loia::TriviallyRelocatable<int>);
static_assert(loia::TriviallyRelocatable<const int>);
static_assert(loia::TriviallyRelocatable<int *>);
static_assert(!loia::TriviallyRelocatable<void>);
static_assert(!loia::TriviallyRelocatable<int &>);
static_assert(!loia::TriviallyRelocatable<int[]>);

// 1. Intrusive opt-in and inheritance safety.
static_assert(loia::TriviallyRelocatable<OptInReloc>);
static_assert(!loia::TriviallyRelocatable<DerivedFromOptIn>);

// External specialization.
static_assert(loia::TriviallyRelocatable<ExternalOptIn>);

// 3. Bounded C-arrays.
static_assert(loia::TriviallyRelocatable<int[4]>);
static_assert(loia::TriviallyRelocatable<loia::Box<int>[4]>);
static_assert(loia::TriviallyRelocatable<const loia::Box<int>[2][3]>);
static_assert(!loia::TriviallyRelocatable<SelfRef[2]>);

// 4. Structured-bindable aggregates.
static_assert(loia::TriviallyRelocatable<AggWithBox>);
static_assert(loia::TriviallyRelocatable<AggWithArrayOfBox>);
static_assert(!loia::TriviallyRelocatable<AggWithRawArrayOfBox>);
static_assert(loia::TriviallyRelocatable<AggNonDefaultCtorMember>);
static_assert(loia::TriviallyRelocatable<GoodRow>);
static_assert(loia::TriviallyRelocatable<GoodBox>);
static_assert(!loia::TriviallyRelocatable<AggWithStringAndCustomDtor>);
static_assert(!loia::TriviallyRelocatable<DerivedSelfRef>);
static_assert(!loia::TriviallyRelocatable<DerivedSelfRefWithString>);
static_assert(!loia::TriviallyRelocatable<DerivedNonTrivEmpty>);
static_assert(!loia::TriviallyRelocatable<AggNoexceptCopyCustomDtor>);
static_assert(!loia::TriviallyRelocatable<SelfRef>);
static_assert(!loia::TriviallyRelocatable<AggWithNonReloc>);
static_assert(!loia::TriviallyRelocatable<CustomDtorPod>);
static_assert(!loia::TriviallyRelocatable<CustomDtorEmpty>);
static_assert(!loia::TriviallyRelocatable<AggWithRefMember>);
static_assert(!loia::TriviallyRelocatable<NonMovable>);
static_assert(!loia::TriviallyRelocatable<AggWithNonMovable>);
static_assert(loia::TriviallyRelocatable<PodUnion>);
static_assert(!loia::TriviallyRelocatable<NonTrivialUnion>);
static_assert(!loia::TriviallyRelocatable<Polymorphic>);

// Built-in wrapper specializations.
static_assert(loia::TriviallyRelocatable<loia::Box<int>>);
static_assert(loia::TriviallyRelocatable<loia::Box<SelfRef>>);
static_assert(loia::TriviallyRelocatable<loia::Pair<int, loia::Box<int>>>);
static_assert(!loia::TriviallyRelocatable<loia::Pair<int, SelfRef>>);
static_assert(!loia::TriviallyRelocatable<loia::Pair<int, int &>>);
static_assert(loia::TriviallyRelocatable<loia::Array<loia::Box<int>, 4>>);
static_assert(loia::TriviallyRelocatable<loia::Array<SelfRef, 0>>);
static_assert(!loia::TriviallyRelocatable<loia::Array<SelfRef, 2>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::Box<int>>>);
static_assert(!loia::TriviallyRelocatable<loia::Optional<SelfRef>>);
static_assert(loia::TriviallyRelocatable<loia::Expected<loia::Box<int>, int>>);
static_assert(loia::TriviallyRelocatable<loia::Expected<void, loia::Box<int>>>);
static_assert(!loia::TriviallyRelocatable<loia::Expected<SelfRef, int>>);
static_assert(!loia::TriviallyRelocatable<loia::Expected<int, SelfRef>>);
static_assert(!loia::TriviallyRelocatable<loia::Expected<void, SelfRef>>);
static_assert(loia::TriviallyRelocatable<loia::Unexpected<loia::Box<int>>>);
static_assert(!loia::TriviallyRelocatable<loia::Unexpected<SelfRef>>);

static_assert(sizeof(loia::Box<int>) == sizeof(int *));
static_assert(sizeof(loia::Box<IncompleteType>) == sizeof(void *));
static_assert(sizeof(loia::Optional<loia::Box<int>>) == sizeof(void *));
static_assert(sizeof(loia::Optional<loia::Box<IncompleteType>>) == sizeof(void *));
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::Box<IncompleteType>>>);
static_assert(loia::is_default_constructible_v<loia::Optional<loia::Box<IncompleteType>>>);
static_assert(!loia::is_copy_constructible_v<loia::Optional<loia::Box<int>>>);
static_assert(loia::is_move_constructible_v<loia::Optional<loia::Box<int>>>);

template <class T>
concept CanBoolConvert = requires(const T &x) { static_cast<bool>(x); };

template <class T>
concept CanReset = requires(T &x) { x.reset(); };

template <class T>
concept CanRelease = requires(T &x) { x.release(); };

template <class T>
concept CanEqNullptr = requires(const T &x) { x == nullptr; };

template <class T>
concept CanLvalueIntoRaw = requires(T &x) { x.into_raw(); };

template <class T>
concept CanRvalueIntoRaw = requires(T &&x) {
    { loia::move(x).into_raw() };
};

template <class T>
concept CanEqSelf = requires(const T &a, const T &b) { a == b; };

// Non-null Box<T> rejects null / default construction, bool conversion, reset, release, and lvalue into_raw.
static_assert(!loia::is_default_constructible_v<loia::Box<int>>);
static_assert(!loia::is_constructible_v<loia::Box<int>, int *>);
static_assert(!loia::is_constructible_v<loia::Box<int>, loia::nullptr_t>);
static_assert(!loia::is_assignable_v<loia::Box<int> &, loia::nullptr_t>);
static_assert(!CanBoolConvert<loia::Box<int>>);
static_assert(!CanReset<loia::Box<int>>);
static_assert(!CanRelease<loia::Box<int>>);
static_assert(!CanEqNullptr<loia::Box<int>>);
static_assert(!CanLvalueIntoRaw<loia::Box<int>>);
static_assert(CanRvalueIntoRaw<loia::Box<int>>);

// Deep-const accessors on Box<T> and Box<const T> support.
static_assert(loia::SameAs<decltype(loia::declval<loia::Box<int> &>().get()), int *>);
static_assert(loia::SameAs<decltype(loia::declval<const loia::Box<int> &>().get()), const int *>);
static_assert(loia::SameAs<decltype(*loia::declval<loia::Box<int> &>()), int &>);
static_assert(loia::SameAs<decltype(*loia::declval<const loia::Box<int> &>()), const int &>);
static_assert(loia::SameAs<decltype(loia::declval<loia::Box<int> &>().operator->()), int *>);
static_assert(loia::SameAs<decltype(loia::declval<const loia::Box<int> &>().operator->()), const int *>);
static_assert(loia::SameAs<decltype(loia::declval<loia::Box<const int> &>().get()), const int *>);
static_assert(loia::SameAs<decltype(*loia::declval<loia::Box<const int> &>()), const int &>);
static_assert(sizeof(loia::Optional<loia::Box<const int>>) == sizeof(void *));

// Value equality on Box<T> is constrained on element equality.
static_assert(CanEqSelf<loia::Box<int>>);
static_assert(!CanEqSelf<loia::Box<LifecycleCounter>>);

static_assert(sizeof(loia::UniqueFn<void()>) == 4 * sizeof(void *));
static_assert(!loia::TriviallyRelocatable<loia::UniqueFn<void()>>);
static_assert(!loia::TriviallyRelocatable<loia::UniqueFn<int(int) const noexcept>>);
static_assert(!loia::Copyable<loia::UniqueFn<void()>>);
static_assert(loia::NothrowMovable<loia::UniqueFn<void()>>);
static_assert(!loia::is_constructible_v<loia::UniqueFn<void()>, loia::FnRef<void()>>);
static_assert(!loia::is_constructible_v<loia::UniqueFn<void()>, std::reference_wrapper<loia::UniqueFn<void()>>>);

template <class T>
concept CanReallocArray = requires(T *p, loia::usize n) { loia::realloc_array<T>(p, n, n); };

template <class T>
concept CanAllocArray = requires(loia::usize n) {
    { loia::alloc_array<T>(n) } -> loia::SameAs<T *>;
};

static_assert(CanReallocArray<int>);
static_assert(CanReallocArray<OptInReloc>);
static_assert(CanReallocArray<OverAligned64>);
static_assert(CanReallocArray<loia::Box<int>>);
static_assert(!CanReallocArray<SelfRef>);
static_assert(!CanReallocArray<NonMovable>);
static_assert(!CanReallocArray<AggWithNonReloc>);
static_assert(CanAllocArray<SelfRef>);
static_assert(CanAllocArray<NonMovable>);

TEST(AllocTest, ZeroAndNullBehavior) {
    EXPECT_EQ(loia::alloc_bytes(0), nullptr);
    EXPECT_EQ(loia::alloc_bytes(0, 64), nullptr);
    loia::free_bytes(nullptr);
    loia::free_bytes(nullptr, 0, 64);

    void *p = loia::realloc_bytes(nullptr, 0, 0);
    EXPECT_EQ(p, nullptr);

    void *p2 = loia::realloc_bytes(nullptr, 0, 32);
    ASSERT_NE(p2, nullptr);
    std::memset(p2, 0x5A, 32);
    void *p3 = loia::realloc_bytes(p2, 32, 0);
    EXPECT_EQ(p3, nullptr);
}

TEST(AllocTest, DefaultAlignedAllocReallocFree) {
    auto *p = static_cast<unsigned char *>(loia::alloc_bytes(16));
    ASSERT_NE(p, nullptr);
    for (int i = 0; i < 16; ++i) p[i] = static_cast<unsigned char>(i + 1);

    auto *grown = static_cast<unsigned char *>(loia::realloc_bytes(p, 16, 128));
    ASSERT_NE(grown, nullptr);
    for (int i = 0; i < 16; ++i) EXPECT_EQ(grown[i], static_cast<unsigned char>(i + 1));

    auto *shrunk = static_cast<unsigned char *>(loia::realloc_bytes(grown, 128, 8));
    ASSERT_NE(shrunk, nullptr);
    for (int i = 0; i < 8; ++i) EXPECT_EQ(shrunk[i], static_cast<unsigned char>(i + 1));

    loia::free_bytes(shrunk, 8);
}

TEST(AllocTest, OverAlignedAllocReallocFree) {
    constexpr loia::usize align = 64;
    auto *p = static_cast<unsigned char *>(loia::alloc_bytes(64, align));
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(p) % align, 0u);
    for (int i = 0; i < 64; ++i) p[i] = static_cast<unsigned char>(i ^ 0xA5);

    auto *grown = static_cast<unsigned char *>(loia::realloc_bytes(p, 64, 256, align));
    ASSERT_NE(grown, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(grown) % align, 0u);
    for (int i = 0; i < 64; ++i) EXPECT_EQ(grown[i], static_cast<unsigned char>(i ^ 0xA5));

    auto *shrunk = static_cast<unsigned char *>(loia::realloc_bytes(grown, 256, 32, align));
    ASSERT_NE(shrunk, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(shrunk) % align, 0u);
    for (int i = 0; i < 32; ++i) EXPECT_EQ(shrunk[i], static_cast<unsigned char>(i ^ 0xA5));

    // Free via realloc to 0.
    EXPECT_EQ(loia::realloc_bytes(shrunk, 32, 0, align), nullptr);
}

TEST(AllocTest, TypedArrayWrappersAndOverflow) {
    EXPECT_EQ(loia::alloc_array<int>(0), nullptr);

    // Overflow must return nullptr without allocating.
    constexpr loia::usize huge = (~loia::usize(0)) / sizeof(OverAligned64) + 1;
    EXPECT_EQ(loia::alloc_array<OverAligned64>(huge), nullptr);

    OverAligned64 *arr = loia::alloc_array<OverAligned64>(2);
    ASSERT_NE(arr, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(arr) % 64u, 0u);
    arr[0].data[0] = 42;
    arr[1].data[15] = 99;

    // Overflow in realloc_array preserves original block and returns nullptr.
    EXPECT_EQ(loia::realloc_array<OverAligned64>(arr, 2, huge), nullptr);
    EXPECT_EQ(arr[0].data[0], 42);
    EXPECT_EQ(arr[1].data[15], 99);

    OverAligned64 *arr2 = loia::realloc_array<OverAligned64>(arr, 2, 4);
    ASSERT_NE(arr2, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(arr2) % 64u, 0u);
    EXPECT_EQ(arr2[0].data[0], 42);
    EXPECT_EQ(arr2[1].data[15], 99);

    loia::free_array(arr2, 4);
}

TEST(UtilityRelocTest, MemHelpersZeroLengthSafe) {
    loia::mem_copy(nullptr, nullptr, 0);
    loia::mem_move(nullptr, nullptr, 0);
    loia::mem_set(nullptr, 0, 0);

    char buf[8] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
    loia::mem_move(buf + 2, buf, 4);
    EXPECT_EQ(std::memcmp(buf, "ababcdgh", 8), 0);

    loia::mem_set(buf, 'z', 3);
    EXPECT_EQ(std::memcmp(buf, "zzzbcdgh", 8), 0);
}

TEST(UtilityRelocTest, RelocateTrivialSkipsMoveAndDtor) {
    int moves = 0;
    int dtors = 0;

    alignas(OptInReloc) unsigned char buf[sizeof(OptInReloc) * 6];
    auto *slots = reinterpret_cast<OptInReloc *>(buf);

    for (int i = 0; i < 3; ++i) {
        loia::construct_at(slots + i, (i + 1) * 10, &moves, &dtors);
    }

    // Relocate right (overlapping: [0..3) -> [2..5)).
    loia::relocate_backward_n(slots, 3, slots + 2);
    EXPECT_EQ(moves, 0);
    EXPECT_EQ(dtors, 0);
    EXPECT_EQ(slots[2].value, 10);
    EXPECT_EQ(slots[3].value, 20);
    EXPECT_EQ(slots[4].value, 30);

    // Relocate left (overlapping: [2..5) -> [1..4)).
    loia::relocate_n(slots + 2, 3, slots + 1);
    EXPECT_EQ(moves, 0);
    EXPECT_EQ(dtors, 0);
    EXPECT_EQ(slots[1].value, 10);
    EXPECT_EQ(slots[2].value, 20);
    EXPECT_EQ(slots[3].value, 30);

    // Relocate single element.
    loia::relocate_at(slots + 1, slots + 5);
    EXPECT_EQ(moves, 0);
    EXPECT_EQ(dtors, 0);
    EXPECT_EQ(slots[5].value, 10);

    loia::destroy_at(slots + 5);
    loia::destroy_n(slots + 2, 2);
    EXPECT_EQ(dtors, 3);
}

TEST(UtilityRelocTest, RelocateNonTrivialInvokesMoveAndDtor) {
    int moves = 0;
    int dtors = 0;

    alignas(SelfRef) unsigned char buf[sizeof(SelfRef) * 6];
    auto *slots = reinterpret_cast<SelfRef *>(buf);

    for (int i = 0; i < 3; ++i) {
        loia::construct_at(slots + i, (i + 1) * 10, &moves, &dtors);
        EXPECT_TRUE(slots[i].valid());
    }

    // Overlapping right shift: [0..3) -> [1..4).
    loia::relocate_backward_n(slots, 3, slots + 1);
    EXPECT_EQ(moves, 3);
    EXPECT_EQ(dtors, 0); // moved-from clears dtors pointer; active count unchanged
    for (int i = 1; i < 4; ++i) {
        EXPECT_TRUE(slots[i].valid());
        EXPECT_EQ(slots[i].value, i * 10);
    }

    // Overlapping left shift: [1..4) -> [0..3).
    loia::relocate_n(slots + 1, 3, slots);
    EXPECT_EQ(moves, 6);
    for (int i = 0; i < 3; ++i) {
        EXPECT_TRUE(slots[i].valid());
        EXPECT_EQ(slots[i].value, (i + 1) * 10);
    }

    // Single relocate_at.
    loia::relocate_at(slots + 0, slots + 4);
    EXPECT_EQ(moves, 7);
    EXPECT_TRUE(slots[4].valid());
    EXPECT_EQ(slots[4].value, 10);

    loia::destroy_at(slots + 4);
    loia::destroy_n(slots + 1, 2);
    EXPECT_EQ(dtors, 3);
}

namespace {

struct IncompleteType {
    int payload = 0;
    int *alive = nullptr;

    IncompleteType(int p, int *a) noexcept : payload(p), alive(a) { ++(*alive); }

    ~IncompleteType() noexcept {
        if (alive) --(*alive);
    }
};

IncompleteHolder::~IncompleteHolder() = default;
IncompleteHolder &IncompleteHolder::operator=(IncompleteHolder &&) noexcept = default;

} // namespace

TEST(BoxTest, BasicLifecycleDeepConstValueEqAndIntoRaw) {
    int alive = 0;
    {
        auto b1 = loia::make_box<LifecycleCounter>(10, &alive);
        EXPECT_EQ(b1->id, 10);
        EXPECT_EQ((*b1).id, 10);
        EXPECT_EQ(alive, 1);

        auto opt_b2 = loia::try_make_box<LifecycleCounter>(20, &alive);
        ASSERT_TRUE(opt_b2.has_value());
        EXPECT_EQ((*opt_b2)->id, 20);
        EXPECT_EQ(alive, 2);

        loia::Box<LifecycleCounter> b2 = loia::move(*opt_b2);
        EXPECT_FALSE(opt_b2.has_value());
        EXPECT_EQ(b2->id, 20);

        b1.swap(b2);
        EXPECT_EQ(b1->id, 20);
        EXPECT_EQ(b2->id, 10);

        loia::Box<LifecycleCounter> b3(loia::move(b1));
        EXPECT_EQ(b3->id, 20);

        // Move assignment destroys previous target.
        b3 = loia::move(b2);
        EXPECT_EQ(alive, 1);
        EXPECT_EQ(b3->id, 10);

        // Self move assignment is safe.
        auto *raw = b3.get();
        auto &self_ref = b3;
        b3 = loia::move(self_ref);
        EXPECT_EQ(b3.get(), raw);
        EXPECT_EQ(alive, 1);

        // Rvalue-only into_raw + from_raw ownership handoff.
        LifecycleCounter *handed = loia::move(b3).into_raw();
        EXPECT_EQ(alive, 1);
        auto b4 = loia::Box<LifecycleCounter>::from_raw(handed);
        EXPECT_EQ(b4.get(), handed);
        EXPECT_EQ(b4->id, 10);
    }
    EXPECT_EQ(alive, 0);

    // Value equality compares *lhs == *rhs, not pointer identity.
    auto x1 = loia::make_box<int>(42);
    auto x2 = loia::make_box<int>(42);
    auto x3 = loia::make_box<int>(99);
    EXPECT_NE(x1.get(), x2.get());
    EXPECT_EQ(x1, x2);
    EXPECT_NE(x1, x3);

    // Deep-const: mutable Box allows mutation; const Box yields const refs/ptrs.
    *x1 = 77;
    const loia::Box<int> &cx1 = x1;
    EXPECT_EQ(*cx1, 77);
    EXPECT_EQ(*cx1.get(), 77);

    // Box<const T> allocates, moves, destroys, and frees cleanly.
    {
        auto bc1 = loia::make_box<const int>(42);
        auto bc2 = loia::make_box<const int>(99);
        EXPECT_EQ(*bc1, 42);
        EXPECT_EQ(bc1, x2);
        bc1 = loia::move(bc2);
        EXPECT_EQ(*bc1, 99);
        const int *raw_c = loia::move(bc1).into_raw();
        auto bc3 = loia::Box<const int>::from_raw(raw_c);
        EXPECT_EQ(*bc3, 99);

        loia::Optional<loia::Box<const int>> opt_bc = loia::try_make_box<const int>(123);
        ASSERT_TRUE(opt_bc.has_value());
        EXPECT_EQ(**opt_bc, 123);
        opt_bc.emplace(456);
        EXPECT_EQ(**opt_bc, 456);

        auto bc_life = loia::make_box<const LifecycleCounter>(7, &alive);
        EXPECT_EQ(bc_life->id, 7);
        EXPECT_EQ(alive, 1);
    }
    EXPECT_EQ(alive, 0);
}

TEST(BoxTest, NicheOptionalBoxAndIncompleteType) {
    int alive = 0;
    {
        loia::Optional<loia::Box<LifecycleCounter>> opt;
        EXPECT_FALSE(opt.has_value());
        EXPECT_FALSE(static_cast<bool>(opt));
        EXPECT_EQ(opt, loia::nullopt);
        EXPECT_EQ(loia::nullopt, opt);

        opt.emplace(11, &alive);
        ASSERT_TRUE(opt.has_value());
        EXPECT_NE(opt, loia::nullopt);
        EXPECT_EQ((*opt)->id, 11);
        EXPECT_EQ(alive, 1);

        opt.emplace(loia::make_box<LifecycleCounter>(22, &alive));
        EXPECT_EQ(alive, 1);
        EXPECT_EQ(opt.value()->id, 22);

        auto taken = opt.take();
        EXPECT_FALSE(opt.has_value());
        ASSERT_TRUE(taken.has_value());
        EXPECT_EQ((*taken)->id, 22);
        EXPECT_EQ(alive, 1);

        opt = loia::move(taken);
        EXPECT_FALSE(taken.has_value());
        ASSERT_TRUE(opt.has_value());

        opt.reset();
        EXPECT_FALSE(opt.has_value());
        EXPECT_EQ(alive, 0);

        // Monadic ops and Optional<T>::transform -> Optional<Box<U>>.
        loia::Optional<int> seed = 5;
        auto boxed = seed.transform([](int v) { return loia::make_box<int>(v * 3); });
        ASSERT_TRUE(boxed.has_value());
        EXPECT_EQ(**boxed, 15);
        EXPECT_EQ(boxed, loia::Optional<loia::Box<int>>(loia::make_box<int>(15)));
        EXPECT_NE(boxed, loia::Optional<loia::Box<int>>(loia::make_box<int>(16)));

        auto doubled = loia::move(boxed).and_then([](loia::Box<int> &&b) { return loia::Optional<int>(*b * 2); });
        EXPECT_EQ(doubled, 30);

        loia::Optional<loia::Box<int>> empty_box;
        auto fallback = loia::move(empty_box).value_or_else([] { return loia::make_box<int>(88); });
        EXPECT_EQ(*fallback, 88);

        // Incomplete-type holder works across header/definition boundary.
        IncompleteHolder holder;
        EXPECT_FALSE(holder.ptr.has_value());
        holder.ptr.emplace(99, &alive);
        ASSERT_TRUE(holder.ptr.has_value());
        EXPECT_EQ((*holder.ptr)->payload, 99);
        EXPECT_EQ(alive, 1);
        IncompleteHolder moved_holder = loia::move(holder);
        EXPECT_FALSE(holder.ptr.has_value());
        ASSERT_TRUE(moved_holder.ptr.has_value());
        EXPECT_EQ((*moved_holder.ptr)->payload, 99);
    }
    EXPECT_EQ(alive, 0);
}

TEST(BoxTest, OverAlignedBox) {
    auto b = loia::make_box<OverAligned64>();
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(b.get()) % 64u, 0u);
    b->data[0] = 777;
    EXPECT_EQ(b->data[0], 777);
}

#if defined(__cpp_exceptions)
TEST(BoxTest, ThrowingConstructorFreesMemory) {
    EXPECT_THROW((void) loia::make_box<ThrowingCtor>(true), int);
    EXPECT_THROW((void) loia::try_make_box<ThrowingCtor>(true), int);
    auto ok = loia::make_box<ThrowingCtor>(false);
    EXPECT_NE(ok.get(), nullptr);
}
#endif

TEST(BoxTest, FromRawAdoptsIntoRawPointer) {
    int alive = 0;
    auto b1 = loia::make_box<LifecycleCounter>(55, &alive);
    EXPECT_EQ(alive, 1);
    LifecycleCounter *raw = loia::move(b1).into_raw();
    EXPECT_EQ(alive, 1);
    {
        auto b2 = loia::Box<LifecycleCounter>::from_raw(raw);
        EXPECT_EQ(b2->id, 55);
    }
    EXPECT_EQ(alive, 0);
}

TEST(BoxTest, NothrowEqualityAndRecursiveDefaultedEq) {
    struct ThrowingEq {
        int v = 0;

        bool operator==(const ThrowingEq &o) const { return v == o.v; }
    };

    auto has_eq = []<class T>(loia::type_identity<T>) consteval { return requires(const T &a, const T &b) { a == b; }; };

    static_assert(has_eq(loia::type_identity<loia::Box<int>>{}));
    static_assert(has_eq(loia::type_identity<loia::Optional<loia::Box<int>>>{}));
    static_assert(!has_eq(loia::type_identity<loia::Box<ThrowingEq>>{}));
    static_assert(!has_eq(loia::type_identity<loia::Optional<loia::Box<ThrowingEq>>>{}));

    auto b1 = loia::make_box<int>(7);
    auto b2 = loia::make_box<int>(7);
    static_assert(noexcept(b1 == b2));
    static_assert(noexcept(b1 != b2));
    EXPECT_TRUE(b1 == b2);

    struct RecNode {
        int v = 0;
        loia::Optional<loia::Box<RecNode>> next;

        bool operator==(const RecNode &) const noexcept = default;
    };

    static_assert(loia::NothrowEqComparable<RecNode>);
    static_assert(loia::NothrowEqComparable<loia::Box<RecNode>>);
    static_assert(loia::NothrowEqComparable<loia::Optional<loia::Box<RecNode>>>);

    RecNode a{1, loia::make_box<RecNode>(RecNode{2, loia::nullopt})};
    RecNode b{1, loia::make_box<RecNode>(RecNode{2, loia::nullopt})};
    RecNode c{1, loia::make_box<RecNode>(RecNode{3, loia::nullopt})};
    EXPECT_TRUE(a == b);
    EXPECT_FALSE(a == c);
}

TEST(AllocTest, RejectsNonPowerOfTwoAlignments) {
    EXPECT_EQ(loia::alloc_bytes(16, 0), nullptr);
    EXPECT_EQ(loia::alloc_bytes(16, 3), nullptr);
    EXPECT_EQ(loia::alloc_bytes(16, 6), nullptr);
    EXPECT_EQ(loia::alloc_bytes(16, 24), nullptr);

    auto *p = static_cast<unsigned char *>(loia::alloc_bytes(16, 8));
    ASSERT_NE(p, nullptr);
    p[0] = 0xAB;
    EXPECT_EQ(loia::realloc_bytes(p, 16, 32, 0), nullptr);
    EXPECT_EQ(loia::realloc_bytes(p, 16, 32, 3), nullptr);
    EXPECT_EQ(loia::realloc_bytes(p, 16, 32, 24), nullptr);
    EXPECT_EQ(p[0], 0xAB);
    loia::free_bytes(p, 16, 8);
}

TEST(UniqueFnTest, EmptyAndNullableTargets) {
    loia::UniqueFn<int(int)> empty;
    EXPECT_FALSE(empty);
    EXPECT_EQ(empty, nullptr);
    EXPECT_EQ(nullptr, empty);

    int (*null_fp)(int) = nullptr;
    loia::UniqueFn<int(int)> from_null_fp = null_fp;
    EXPECT_FALSE(from_null_fp);

    loia::UniqueFn<int(int)> from_nullptr = nullptr;
    EXPECT_FALSE(from_nullptr);

    loia::UniqueFn<int(int)> nested_empty = loia::move(empty);
    EXPECT_FALSE(nested_empty);
}

TEST(UniqueFnTest, InlineSboAndHeapMoveOnlyTargets) {
    // Small trivial target (SBO).
    int factor = 3;
    loia::UniqueFn<int(int) const noexcept> sbo_fn = [factor](int x) noexcept { return x * factor; };
    ASSERT_TRUE(sbo_fn);
    EXPECT_NE(sbo_fn, nullptr);
    EXPECT_EQ(sbo_fn(7), 21);

    auto sbo_moved = loia::move(sbo_fn);
    EXPECT_FALSE(sbo_fn);
    ASSERT_TRUE(sbo_moved);
    EXPECT_EQ(sbo_moved(5), 15);

    // Move-only lambda capturing Box<int> fits inline in SBO and survives move/swap/reset/Vec realloc.
    int alive = 0;
    {
        auto payload = loia::make_box<LifecycleCounter>(42, &alive);
        EXPECT_EQ(alive, 1);
        loia::UniqueFn<std::uintptr_t()> lambda_fn = [p = loia::move(payload)]() -> std::uintptr_t {
            EXPECT_EQ(p->id, 42);
            return reinterpret_cast<std::uintptr_t>(&p);
        };
        ASSERT_TRUE(lambda_fn);
        const std::uintptr_t fn_lo = reinterpret_cast<std::uintptr_t>(&lambda_fn);
        const std::uintptr_t fn_hi = fn_lo + sizeof(lambda_fn);
        const std::uintptr_t cap_addr = lambda_fn();
        EXPECT_GE(cap_addr, fn_lo);
        EXPECT_LT(cap_addr, fn_hi);
        EXPECT_EQ(alive, 1);

        loia::UniqueFn<std::uintptr_t()> lambda_moved;
        lambda_moved = loia::move(lambda_fn);
        EXPECT_FALSE(lambda_fn);
        const std::uintptr_t moved_lo = reinterpret_cast<std::uintptr_t>(&lambda_moved);
        const std::uintptr_t moved_hi = moved_lo + sizeof(lambda_moved);
        const std::uintptr_t moved_addr = lambda_moved();
        EXPECT_GE(moved_addr, moved_lo);
        EXPECT_LT(moved_addr, moved_hi);
        EXPECT_EQ(alive, 1);

        loia::swap(lambda_fn, lambda_moved);
        EXPECT_TRUE(lambda_fn);
        EXPECT_FALSE(lambda_moved);
        EXPECT_GE(lambda_fn(), fn_lo);
        EXPECT_LT(lambda_fn(), fn_hi);

        lambda_fn = nullptr;
        EXPECT_FALSE(lambda_fn);
        EXPECT_EQ(alive, 0);
    }
    EXPECT_EQ(alive, 0);

    // Self-referential inline callable (<= 24B, nothrow movable) must relocate via typed move+dtor, not memcpy.
    struct SelfRefFn {
        int val;
        int *self;

        explicit SelfRefFn(int v) noexcept : val(v), self(&val) {}

        SelfRefFn(SelfRefFn &&o) noexcept : val(o.val), self(&val) { o.val = -1; }

        SelfRefFn(const SelfRefFn &) = delete;
        SelfRefFn &operator=(const SelfRefFn &) = delete;
        SelfRefFn &operator=(SelfRefFn &&) = delete;

        ~SelfRefFn() noexcept { EXPECT_EQ(self, &val); }

        int operator()() const noexcept {
            EXPECT_EQ(self, &val);
            return val;
        }
    };

    static_assert(sizeof(SelfRefFn) <= 24 && loia::is_nothrow_move_constructible_v<SelfRefFn>);
    {
        loia::Vec<loia::UniqueFn<int() const noexcept>> fns;
        for (int i = 0; i < 16; ++i) {
            fns.emplace_back(SelfRefFn(i + 1));
        }
        loia::swap(fns[0], fns[15]);
        EXPECT_EQ(fns[0](), 16);
        EXPECT_EQ(fns[15](), 1);
        for (int i = 1; i < 15; ++i) {
            EXPECT_EQ(fns[static_cast<loia::usize>(i)](), i + 1);
        }
    }

    // TriviallyRelocatable non-trivially-destructible move-only targets (Box, String, Vec) live inline in SBO.
    struct BoxFn {
        loia::Box<LifecycleCounter> payload;

        int operator()() const noexcept { return payload->id; }
    };

    struct StringFn {
        loia::String s;

        loia::usize operator()() const noexcept { return s.size(); }
    };

    struct VecFn {
        loia::Vec<int> v;

        loia::usize operator()() const noexcept { return v.size(); }
    };

    static_assert(loia::TriviallyRelocatable<BoxFn> && sizeof(BoxFn) <= 24);
    static_assert(loia::is_nothrow_move_constructible_v<StringFn> && sizeof(StringFn) <= 24);
    static_assert(loia::TriviallyRelocatable<VecFn> && sizeof(VecFn) <= 24);

    {
        loia::UniqueFn<int() const noexcept> f1 = BoxFn{loia::make_box<LifecycleCounter>(11, &alive)};
        loia::UniqueFn<int() const noexcept> f2 = BoxFn{loia::make_box<LifecycleCounter>(22, &alive)};
        EXPECT_EQ(alive, 2);
        EXPECT_EQ(f1(), 11);
        EXPECT_EQ(f2(), 22);

        loia::swap(f1, f2);
        EXPECT_EQ(f1(), 22);
        EXPECT_EQ(f2(), 11);

        f1 = loia::move(f2);
        EXPECT_EQ(alive, 1);
        EXPECT_FALSE(f2);
        EXPECT_EQ(f1(), 11);

        loia::UniqueFn<loia::usize() const noexcept> sf = StringFn{loia::String("long-heap-string-exceeding-23-bytes")};
        EXPECT_EQ(sf(), 35u);
        loia::UniqueFn<loia::usize() const noexcept> vf = VecFn{loia::Vec<int>::of(1, 2, 3, 4)};
        EXPECT_EQ(vf(), 4u);
        loia::swap(sf, vf);
        EXPECT_EQ(sf(), 4u);
        EXPECT_EQ(vf(), 35u);
    }
    EXPECT_EQ(alive, 0);
}

TEST(UniqueFnTest, ReentrantReassignDuringDestructionAndThrowSafety) {
    int destroyed = 0;

    struct Reentrant {
        loia::UniqueFn<void()> *slot;
        int *destroyed_count;
        int phase;

        ~Reentrant() {
            if (destroyed_count) ++(*destroyed_count);
            if (slot && phase == 1) {
                int *cnt = destroyed_count;
                *slot = Reentrant{nullptr, cnt, 2};
            }
        }

        Reentrant(loia::UniqueFn<void()> *s, int *d, int p) noexcept : slot(s), destroyed_count(d), phase(p) {}

        Reentrant(Reentrant &&o) noexcept : slot(o.slot), destroyed_count(o.destroyed_count), phase(o.phase) {
            o.slot = nullptr;
            o.destroyed_count = nullptr;
        }

        void operator()() const {}
    };

    {
        loia::UniqueFn<void()> fn;
        fn = Reentrant{&fn, &destroyed, 1};
    }
    EXPECT_EQ(destroyed, 2);

#if defined(__cpp_exceptions)
    struct ThrowOnMove {
        int pad[8]{};
        bool should_throw = false;

        explicit ThrowOnMove(bool t) : should_throw(t) {}

        ThrowOnMove(ThrowOnMove &&o) : should_throw(o.should_throw) {
            if (should_throw) throw 99;
        }

        void operator()() const {}
    };

    EXPECT_THROW((void) loia::UniqueFn<void()>(ThrowOnMove{true}), int);
#endif
}
