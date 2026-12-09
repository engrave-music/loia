#include <functional>

#include <loia/alloc.h>
#include <loia/array.h>
#include <loia/box.h>
#include <loia/expected.h>
#include <loia/fn.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/test.h>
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

TEST("AllocTest/ZeroAndNullBehavior") {
    CHECK(loia::alloc_bytes(0) == nullptr);
    CHECK(loia::alloc_bytes(0, 64) == nullptr);
    loia::free_bytes(nullptr);
    loia::free_bytes(nullptr, 0, 64);

    void *p = loia::realloc_bytes(nullptr, 0, 0);
    CHECK(p == nullptr);

    void *p2 = loia::realloc_bytes(nullptr, 0, 32);
    REQUIRE(p2 != nullptr);
    loia::mem_set(p2, 0x5A, 32);
    void *p3 = loia::realloc_bytes(p2, 32, 0);
    CHECK(p3 == nullptr);
}

TEST("AllocTest/DefaultAlignedAllocReallocFree") {
    auto *p = static_cast<unsigned char *>(loia::alloc_bytes(16));
    REQUIRE(p != nullptr);
    for (int i = 0; i < 16; ++i) p[i] = static_cast<unsigned char>(i + 1);

    auto *grown = static_cast<unsigned char *>(loia::realloc_bytes(p, 16, 128));
    REQUIRE(grown != nullptr);
    for (int i = 0; i < 16; ++i) CHECK(grown[i] == static_cast<unsigned char>(i + 1));

    auto *shrunk = static_cast<unsigned char *>(loia::realloc_bytes(grown, 128, 8));
    REQUIRE(shrunk != nullptr);
    for (int i = 0; i < 8; ++i) CHECK(shrunk[i] == static_cast<unsigned char>(i + 1));

    loia::free_bytes(shrunk, 8);
}

TEST("AllocTest/OverAlignedAllocReallocFree") {
    constexpr loia::usize align = 64;
    auto *p = static_cast<unsigned char *>(loia::alloc_bytes(64, align));
    REQUIRE(p != nullptr);
    CHECK(reinterpret_cast<loia::uptr>(p) % align == 0u);
    for (int i = 0; i < 64; ++i) p[i] = static_cast<unsigned char>(i ^ 0xA5);

    auto *grown = static_cast<unsigned char *>(loia::realloc_bytes(p, 64, 256, align));
    REQUIRE(grown != nullptr);
    CHECK(reinterpret_cast<loia::uptr>(grown) % align == 0u);
    for (int i = 0; i < 64; ++i) CHECK(grown[i] == static_cast<unsigned char>(i ^ 0xA5));

    auto *shrunk = static_cast<unsigned char *>(loia::realloc_bytes(grown, 256, 32, align));
    REQUIRE(shrunk != nullptr);
    CHECK(reinterpret_cast<loia::uptr>(shrunk) % align == 0u);
    for (int i = 0; i < 32; ++i) CHECK(shrunk[i] == static_cast<unsigned char>(i ^ 0xA5));

    // Free via realloc to 0.
    CHECK(loia::realloc_bytes(shrunk, 32, 0, align) == nullptr);
}

TEST("AllocTest/TypedArrayWrappersAndOverflow") {
    CHECK(loia::alloc_array<int>(0) == nullptr);

    // Overflow must return nullptr without allocating.
    constexpr loia::usize huge = (~loia::usize(0)) / sizeof(OverAligned64) + 1;
    CHECK(loia::alloc_array<OverAligned64>(huge) == nullptr);

    OverAligned64 *arr = loia::alloc_array<OverAligned64>(2);
    REQUIRE(arr != nullptr);
    CHECK(reinterpret_cast<loia::uptr>(arr) % 64u == 0u);
    arr[0].data[0] = 42;
    arr[1].data[15] = 99;

    // Overflow in realloc_array preserves original block and returns nullptr.
    CHECK(loia::realloc_array<OverAligned64>(arr, 2, huge) == nullptr);
    CHECK(arr[0].data[0] == 42);
    CHECK(arr[1].data[15] == 99);

    OverAligned64 *arr2 = loia::realloc_array<OverAligned64>(arr, 2, 4);
    REQUIRE(arr2 != nullptr);
    CHECK(reinterpret_cast<loia::uptr>(arr2) % 64u == 0u);
    CHECK(arr2[0].data[0] == 42);
    CHECK(arr2[1].data[15] == 99);

    loia::free_array(arr2, 4);
}

TEST("UtilityRelocTest/MemHelpersZeroLengthSafe") {
    loia::mem_copy(nullptr, nullptr, 0);
    loia::mem_move(nullptr, nullptr, 0);
    loia::mem_set(nullptr, 0, 0);

    char buf[8] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'};
    loia::mem_move(buf + 2, buf, 4);
    CHECK(loia::mem_cmp(buf, "ababcdgh", 8) == 0);

    loia::mem_set(buf, 'z', 3);
    CHECK(loia::mem_cmp(buf, "zzzbcdgh", 8) == 0);
}

TEST("UtilityRelocTest/RelocateTrivialSkipsMoveAndDtor") {
    int moves = 0;
    int dtors = 0;

    alignas(OptInReloc) unsigned char buf[sizeof(OptInReloc) * 6];
    auto *slots = reinterpret_cast<OptInReloc *>(buf);

    for (int i = 0; i < 3; ++i) {
        loia::construct_at(slots + i, (i + 1) * 10, &moves, &dtors);
    }

    // Relocate right (overlapping: [0..3) -> [2..5)).
    loia::relocate_backward_n(slots, 3, slots + 2);
    CHECK(moves == 0);
    CHECK(dtors == 0);
    CHECK(slots[2].value == 10);
    CHECK(slots[3].value == 20);
    CHECK(slots[4].value == 30);

    // Relocate left (overlapping: [2..5) -> [1..4)).
    loia::relocate_n(slots + 2, 3, slots + 1);
    CHECK(moves == 0);
    CHECK(dtors == 0);
    CHECK(slots[1].value == 10);
    CHECK(slots[2].value == 20);
    CHECK(slots[3].value == 30);

    // Relocate single element.
    loia::relocate_at(slots + 1, slots + 5);
    CHECK(moves == 0);
    CHECK(dtors == 0);
    CHECK(slots[5].value == 10);

    loia::destroy_at(slots + 5);
    loia::destroy_n(slots + 2, 2);
    CHECK(dtors == 3);
}

TEST("UtilityRelocTest/RelocateNonTrivialInvokesMoveAndDtor") {
    int moves = 0;
    int dtors = 0;

    alignas(SelfRef) unsigned char buf[sizeof(SelfRef) * 6];
    auto *slots = reinterpret_cast<SelfRef *>(buf);

    for (int i = 0; i < 3; ++i) {
        loia::construct_at(slots + i, (i + 1) * 10, &moves, &dtors);
        CHECK(slots[i].valid());
    }

    // Overlapping right shift: [0..3) -> [1..4).
    loia::relocate_backward_n(slots, 3, slots + 1);
    CHECK(moves == 3);
    CHECK(dtors == 0); // moved-from clears dtors pointer; active count unchanged
    for (int i = 1; i < 4; ++i) {
        CHECK(slots[i].valid());
        CHECK(slots[i].value == i * 10);
    }

    // Overlapping left shift: [1..4) -> [0..3).
    loia::relocate_n(slots + 1, 3, slots);
    CHECK(moves == 6);
    for (int i = 0; i < 3; ++i) {
        CHECK(slots[i].valid());
        CHECK(slots[i].value == (i + 1) * 10);
    }

    // Single relocate_at.
    loia::relocate_at(slots + 0, slots + 4);
    CHECK(moves == 7);
    CHECK(slots[4].valid());
    CHECK(slots[4].value == 10);

    loia::destroy_at(slots + 4);
    loia::destroy_n(slots + 1, 2);
    CHECK(dtors == 3);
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

TEST("BoxTest/BasicLifecycleDeepConstValueEqAndIntoRaw") {
    int alive = 0;
    {
        auto b1 = loia::make_box<LifecycleCounter>(10, &alive);
        CHECK(b1->id == 10);
        CHECK((*b1).id == 10);
        CHECK(alive == 1);

        auto opt_b2 = loia::try_make_box<LifecycleCounter>(20, &alive);
        REQUIRE(opt_b2.has_value());
        CHECK((*opt_b2)->id == 20);
        CHECK(alive == 2);

        loia::Box<LifecycleCounter> b2 = loia::move(*opt_b2);
        CHECK(!opt_b2.has_value());
        CHECK(b2->id == 20);

        b1.swap(b2);
        CHECK(b1->id == 20);
        CHECK(b2->id == 10);

        loia::Box<LifecycleCounter> b3(loia::move(b1));
        CHECK(b3->id == 20);

        // Move assignment destroys previous target.
        b3 = loia::move(b2);
        CHECK(alive == 1);
        CHECK(b3->id == 10);

        // Self move assignment is safe.
        auto *raw = b3.get();
        auto &self_ref = b3;
        b3 = loia::move(self_ref);
        CHECK(b3.get() == raw);
        CHECK(alive == 1);

        // Rvalue-only into_raw + from_raw ownership handoff.
        LifecycleCounter *handed = loia::move(b3).into_raw();
        CHECK(alive == 1);
        auto b4 = loia::Box<LifecycleCounter>::from_raw(handed);
        CHECK(b4.get() == handed);
        CHECK(b4->id == 10);
    }
    CHECK(alive == 0);

    // Value equality compares *lhs == *rhs, not pointer identity.
    auto x1 = loia::make_box<int>(42);
    auto x2 = loia::make_box<int>(42);
    auto x3 = loia::make_box<int>(99);
    CHECK(x1.get() != x2.get());
    CHECK(x1 == x2);
    CHECK(x1 != x3);

    // Deep-const: mutable Box allows mutation; const Box yields const refs/ptrs.
    *x1 = 77;
    const loia::Box<int> &cx1 = x1;
    CHECK(*cx1 == 77);
    CHECK(*cx1.get() == 77);

    // Box<const T> allocates, moves, destroys, and frees cleanly.
    {
        auto bc1 = loia::make_box<const int>(42);
        auto bc2 = loia::make_box<const int>(99);
        CHECK(*bc1 == 42);
        CHECK(bc1 == x2);
        bc1 = loia::move(bc2);
        CHECK(*bc1 == 99);
        const int *raw_c = loia::move(bc1).into_raw();
        auto bc3 = loia::Box<const int>::from_raw(raw_c);
        CHECK(*bc3 == 99);

        loia::Optional<loia::Box<const int>> opt_bc = loia::try_make_box<const int>(123);
        REQUIRE(opt_bc.has_value());
        CHECK(**opt_bc == 123);
        opt_bc.emplace(456);
        CHECK(**opt_bc == 456);

        auto bc_life = loia::make_box<const LifecycleCounter>(7, &alive);
        CHECK(bc_life->id == 7);
        CHECK(alive == 1);
    }
    CHECK(alive == 0);
}

TEST("BoxTest/NicheOptionalBoxAndIncompleteType") {
    int alive = 0;
    {
        loia::Optional<loia::Box<LifecycleCounter>> opt;
        CHECK(!opt.has_value());
        CHECK(!(static_cast<bool>(opt)));
        CHECK(opt == loia::nullopt);
        CHECK(loia::nullopt == opt);

        opt.emplace(11, &alive);
        REQUIRE(opt.has_value());
        CHECK(opt != loia::nullopt);
        CHECK((*opt)->id == 11);
        CHECK(alive == 1);

        opt.emplace(loia::make_box<LifecycleCounter>(22, &alive));
        CHECK(alive == 1);
        CHECK(opt.value()->id == 22);

        auto taken = opt.take();
        CHECK(!opt.has_value());
        REQUIRE(taken.has_value());
        CHECK((*taken)->id == 22);
        CHECK(alive == 1);

        opt = loia::move(taken);
        CHECK(!taken.has_value());
        REQUIRE(opt.has_value());

        opt.reset();
        CHECK(!opt.has_value());
        CHECK(alive == 0);

        // Monadic ops and Optional<T>::transform -> Optional<Box<U>>.
        loia::Optional<int> seed = 5;
        auto boxed = seed.transform([](int v) { return loia::make_box<int>(v * 3); });
        REQUIRE(boxed.has_value());
        CHECK(**boxed == 15);
        CHECK(boxed == loia::Optional<loia::Box<int>>(loia::make_box<int>(15)));
        CHECK(boxed != loia::Optional<loia::Box<int>>(loia::make_box<int>(16)));

        auto doubled = loia::move(boxed).and_then([](loia::Box<int> &&b) { return loia::Optional<int>(*b * 2); });
        CHECK(doubled == 30);

        loia::Optional<loia::Box<int>> empty_box;
        auto fallback = loia::move(empty_box).value_or_else([] { return loia::make_box<int>(88); });
        CHECK(*fallback == 88);

        // Incomplete-type holder works across header/definition boundary.
        IncompleteHolder holder;
        CHECK(!holder.ptr.has_value());
        holder.ptr.emplace(99, &alive);
        REQUIRE(holder.ptr.has_value());
        CHECK((*holder.ptr)->payload == 99);
        CHECK(alive == 1);
        IncompleteHolder moved_holder = loia::move(holder);
        CHECK(!holder.ptr.has_value());
        REQUIRE(moved_holder.ptr.has_value());
        CHECK((*moved_holder.ptr)->payload == 99);
    }
    CHECK(alive == 0);
}

TEST("BoxTest/OverAlignedBox") {
    auto b = loia::make_box<OverAligned64>();
    CHECK(reinterpret_cast<loia::uptr>(b.get()) % 64u == 0u);
    b->data[0] = 777;
    CHECK(b->data[0] == 777);
}

#if defined(__cpp_exceptions)
TEST("BoxTest/ThrowingConstructorFreesMemory") {
    CHECK_THROWS((void) loia::make_box<ThrowingCtor>(true), int);
    CHECK_THROWS((void) loia::try_make_box<ThrowingCtor>(true), int);
    auto ok = loia::make_box<ThrowingCtor>(false);
    CHECK(ok.get() != nullptr);
}
#endif

TEST("BoxTest/FromRawAdoptsIntoRawPointer") {
    int alive = 0;
    auto b1 = loia::make_box<LifecycleCounter>(55, &alive);
    CHECK(alive == 1);
    LifecycleCounter *raw = loia::move(b1).into_raw();
    CHECK(alive == 1);
    {
        auto b2 = loia::Box<LifecycleCounter>::from_raw(raw);
        CHECK(b2->id == 55);
    }
    CHECK(alive == 0);
}

TEST("BoxTest/NothrowEqualityAndRecursiveDefaultedEq") {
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
    CHECK(b1 == b2);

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
    CHECK(a == b);
    CHECK(!(a == c));
}

TEST("AllocTest/RejectsNonPowerOfTwoAlignments") {
    CHECK(loia::alloc_bytes(16, 0) == nullptr);
    CHECK(loia::alloc_bytes(16, 3) == nullptr);
    CHECK(loia::alloc_bytes(16, 6) == nullptr);
    CHECK(loia::alloc_bytes(16, 24) == nullptr);

    auto *p = static_cast<unsigned char *>(loia::alloc_bytes(16, 8));
    REQUIRE(p != nullptr);
    p[0] = 0xAB;
    CHECK(loia::realloc_bytes(p, 16, 32, 0) == nullptr);
    CHECK(loia::realloc_bytes(p, 16, 32, 3) == nullptr);
    CHECK(loia::realloc_bytes(p, 16, 32, 24) == nullptr);
    CHECK(p[0] == 0xAB);
    loia::free_bytes(p, 16, 8);
}

TEST("UniqueFnTest/EmptyAndNullableTargets") {
    loia::UniqueFn<int(int)> empty;
    CHECK(!empty);
    CHECK(empty == nullptr);
    CHECK(nullptr == empty);

    int (*null_fp)(int) = nullptr;
    loia::UniqueFn<int(int)> from_null_fp = null_fp;
    CHECK(!from_null_fp);

    loia::UniqueFn<int(int)> from_nullptr = nullptr;
    CHECK(!from_nullptr);

    loia::UniqueFn<int(int)> nested_empty = loia::move(empty);
    CHECK(!nested_empty);
}

TEST("UniqueFnTest/InlineSboAndHeapMoveOnlyTargets") {
    // Small trivial target (SBO).
    int factor = 3;
    loia::UniqueFn<int(int) const noexcept> sbo_fn = [factor](int x) noexcept { return x * factor; };
    REQUIRE(sbo_fn);
    CHECK(sbo_fn != nullptr);
    CHECK(sbo_fn(7) == 21);

    auto sbo_moved = loia::move(sbo_fn);
    CHECK(!sbo_fn);
    REQUIRE(sbo_moved);
    CHECK(sbo_moved(5) == 15);

    // Move-only lambda capturing Box<int> fits inline in SBO and survives move/swap/reset/Vec realloc.
    int alive = 0;
    {
        auto payload = loia::make_box<LifecycleCounter>(42, &alive);
        CHECK(alive == 1);
        loia::UniqueFn<loia::uptr()> lambda_fn = [p = loia::move(payload)]() -> loia::uptr {
            CHECK(p->id == 42);
            return reinterpret_cast<loia::uptr>(&p);
        };
        REQUIRE(lambda_fn);
        const loia::uptr fn_lo = reinterpret_cast<loia::uptr>(&lambda_fn);
        const loia::uptr fn_hi = fn_lo + sizeof(lambda_fn);
        const loia::uptr cap_addr = lambda_fn();
        CHECK(cap_addr >= fn_lo);
        CHECK(cap_addr < fn_hi);
        CHECK(alive == 1);

        loia::UniqueFn<loia::uptr()> lambda_moved;
        lambda_moved = loia::move(lambda_fn);
        CHECK(!lambda_fn);
        const loia::uptr moved_lo = reinterpret_cast<loia::uptr>(&lambda_moved);
        const loia::uptr moved_hi = moved_lo + sizeof(lambda_moved);
        const loia::uptr moved_addr = lambda_moved();
        CHECK(moved_addr >= moved_lo);
        CHECK(moved_addr < moved_hi);
        CHECK(alive == 1);

        loia::swap(lambda_fn, lambda_moved);
        CHECK(lambda_fn);
        CHECK(!lambda_moved);
        CHECK(lambda_fn() >= fn_lo);
        CHECK(lambda_fn() < fn_hi);

        lambda_fn = nullptr;
        CHECK(!lambda_fn);
        CHECK(alive == 0);
    }
    CHECK(alive == 0);

    // Self-referential inline callable (<= 24B, nothrow movable) must relocate via typed move+dtor, not memcpy.
    struct SelfRefFn {
        int val;
        int *self;

        explicit SelfRefFn(int v) noexcept : val(v), self(&val) {}

        SelfRefFn(SelfRefFn &&o) noexcept : val(o.val), self(&val) { o.val = -1; }

        SelfRefFn(const SelfRefFn &) = delete;
        SelfRefFn &operator=(const SelfRefFn &) = delete;
        SelfRefFn &operator=(SelfRefFn &&) = delete;

        ~SelfRefFn() noexcept { CHECK(self == (&val)); }

        int operator()() const noexcept {
            CHECK(self == (&val));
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
        CHECK(fns[0]() == 16);
        CHECK(fns[15]() == 1);
        for (int i = 1; i < 15; ++i) {
            CHECK(fns[static_cast<loia::usize>(i)]() == i + 1);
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
        CHECK(alive == 2);
        CHECK(f1() == 11);
        CHECK(f2() == 22);

        loia::swap(f1, f2);
        CHECK(f1() == 22);
        CHECK(f2() == 11);

        f1 = loia::move(f2);
        CHECK(alive == 1);
        CHECK(!f2);
        CHECK(f1() == 11);

        loia::UniqueFn<loia::usize() const noexcept> sf = StringFn{loia::String("long-heap-string-exceeding-23-bytes")};
        CHECK(sf() == 35u);
        loia::UniqueFn<loia::usize() const noexcept> vf = VecFn{loia::Vec<int>::of(1, 2, 3, 4)};
        CHECK(vf() == 4u);
        loia::swap(sf, vf);
        CHECK(sf() == 4u);
        CHECK(vf() == 35u);
    }
    CHECK(alive == 0);
}

TEST("UniqueFnTest/ReentrantReassignDuringDestructionAndThrowSafety") {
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
    CHECK(destroyed == 2);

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

    CHECK_THROWS((void) loia::UniqueFn<void()>(ThrowOnMove{true}), int);
#endif
}
