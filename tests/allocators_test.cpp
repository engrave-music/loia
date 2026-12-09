#include <map>

#include <loia/algo.h>
#include <loia/arena.h>
#include <loia/array.h>
#include <loia/limits.h>
#include <loia/offset_allocator.h>
#include <loia/span.h>
#include <loia/str_view.h>
#include <loia/test.h>
#include <loia/traits.h>
#include <loia/utility.h>
#include <loia/vec.h>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
extern "C" int __asan_address_is_poisoned(void const volatile *addr);
#endif
#elif defined(__SANITIZE_ADDRESS__)
extern "C" int __asan_address_is_poisoned(void const volatile *addr);
#endif

namespace {

// Static type property checks for Arena, ArenaScope, OffsetAlloc, OffsetAllocator.
static_assert(loia::TriviallyRelocatable<loia::Arena>);
static_assert(!loia::Copyable<loia::Arena>);
static_assert(loia::NothrowMovable<loia::Arena>);
static_assert(loia::is_trivially_copyable_v<loia::Arena::Mark>);

static_assert(!loia::is_copy_constructible_v<loia::ArenaScope>);
static_assert(!loia::is_move_constructible_v<loia::ArenaScope>);
static_assert(!loia::is_copy_assignable_v<loia::ArenaScope>);
static_assert(!loia::is_move_assignable_v<loia::ArenaScope>);

static_assert(sizeof(loia::OffsetAlloc) == 8);
static_assert(loia::is_trivially_copyable_v<loia::OffsetAlloc>);
static_assert(loia::TriviallyRelocatable<loia::OffsetAlloc>);
static_assert(!loia::is_default_constructible_v<loia::OffsetAlloc>);
static_assert(!loia::is_constructible_v<loia::OffsetAlloc, loia::u32, loia::u32>);
static_assert(sizeof(loia::Optional<loia::OffsetAlloc>) == 8);
static_assert(loia::is_trivially_copyable_v<loia::Optional<loia::OffsetAlloc>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::OffsetAlloc>>);
static_assert(loia::SameAs<decltype(loia::declval<loia::OffsetAllocator &>().allocate(1)), loia::Optional<loia::OffsetAlloc>>);
static_assert(loia::TriviallyRelocatable<loia::OffsetAllocator>);
static_assert(!loia::Copyable<loia::OffsetAllocator>);
static_assert(loia::NothrowMovable<loia::OffsetAllocator>);

// Static checks for IntegerSeq / IndexSeq / MakeIndexSeq, unreachable, gcd, lcm, unique.
static_assert(loia::SameAs<loia::MakeIndexSeq<0>, loia::IndexSeq<>>);
static_assert(loia::SameAs<loia::MakeIndexSeq<4>, loia::IndexSeq<0, 1, 2, 3>>);
static_assert(loia::SameAs<loia::MakeIndexSeq<4>::value_type, loia::usize>);
static_assert(loia::MakeIndexSeq<0>::size() == 0);
static_assert(loia::MakeIndexSeq<5>::size() == 5);
static_assert(loia::SameAs<loia::IntegerSeq<int, 1, 2>::value_type, int>);

template <loia::usize... Is>
constexpr loia::usize sum_indices(loia::IndexSeq<Is...>) noexcept {
    return (loia::usize(0) + ... + Is);
}

static_assert(sum_indices(loia::MakeIndexSeq<0>{}) == 0);
static_assert(sum_indices(loia::MakeIndexSeq<6>{}) == 15);

constexpr int exhaustive_switch(int x) noexcept {
    switch (x & 3) {
        case 0: return 10;
        case 1: return 20;
        case 2: return 30;
        case 3: return 40;
        default: loia::unreachable();
    }
}

static_assert(exhaustive_switch(0) == 10);
static_assert(exhaustive_switch(3) == 40);

static_assert(loia::gcd(0, 0) == 0);
static_assert(loia::gcd(0, 14) == 14);
static_assert(loia::gcd(-14, 0) == 14);
static_assert(loia::gcd(48, 18) == 6);
static_assert(loia::gcd(-48, 18) == 6);
static_assert(loia::gcd(48, -18) == 6);
static_assert(loia::gcd(-48, -18) == 6);
static_assert(loia::gcd(loia::Limits<loia::i32>::min(), 12) == 4);
static_assert(loia::gcd(loia::Limits<loia::i64>::min(), loia::i64(24)) == 8);
static_assert(loia::gcd(loia::Limits<loia::i32>::min(), loia::u32(0)) == 0x80000000u);
static_assert(loia::gcd(loia::Limits<loia::i64>::min(), loia::u64(0)) == (loia::u64(1) << 63));
static_assert(loia::gcd(loia::Limits<loia::i32>::min(), loia::i64(0)) == (loia::i64(1) << 31));

static_assert(loia::lcm(0, 0) == 0);
static_assert(loia::lcm(0, 9) == 0);
static_assert(loia::lcm(9, 0) == 0);
static_assert(loia::lcm(12, 18) == 36);
static_assert(loia::lcm(-12, 18) == 36);
static_assert(loia::lcm(-12, -18) == 36);
static_assert(loia::lcm(1000000000, 1000000000) == 1000000000);

template <class A, class B>
concept HasGcd = requires(A a, B b) { loia::gcd(a, b); };

template <class A, class B>
concept HasLcm = requires(A a, B b) { loia::lcm(a, b); };

static_assert(!HasGcd<bool, bool>);
static_assert(!HasGcd<bool, int>);
static_assert(!HasLcm<int, bool>);
static_assert(HasGcd<loia::i16, loia::u32>);
static_assert(HasLcm<loia::i32, loia::i64>);

constexpr bool constexpr_unique_check() {
    loia::Array<int, 9> a = {1, 1, 2, 3, 3, 3, 2, 2, 4};
    int *end = loia::unique(a.begin(), a.end());
    if (end - a.begin() != 5) return false;
    const int expected[5] = {1, 2, 3, 2, 4};
    for (int i = 0; i < 5; ++i) {
        if (a[static_cast<loia::usize>(i)] != expected[i]) return false;
    }
    return true;
}

static_assert(constexpr_unique_check());

struct TrackedObj {
    int id = 0;
    loia::Vec<int> *dtor_log = nullptr;

    TrackedObj(int i, loia::Vec<int> *log) noexcept : id(i), dtor_log(log) {}

    ~TrackedObj() noexcept {
        if (dtor_log) dtor_log->push_back(id);
    }
};

struct alignas(64) Aligned64 {
    loia::u64 lanes[8];
};

struct DefaultInit42 {
    int a = 42;
    int b = -7;
};

struct ThrowingMake {
    int id = 0;
    loia::Vec<int> *dtor_log = nullptr;

    ThrowingMake(int i, [[maybe_unused]] bool should_throw, loia::Vec<int> *log) : id(i), dtor_log(log) {
#if defined(__cpp_exceptions)
        if (should_throw) throw i;
#endif
    }

    ~ThrowingMake() noexcept {
        if (dtor_log) dtor_log->push_back(id);
    }
};

struct ThrowingArrayElem {
    static inline int next_id = 0;
#if defined(__cpp_exceptions)
    static inline int fail_at = -1;
#endif
    static inline loia::Vec<int> *log = nullptr;

    int id = -1;

    ThrowingArrayElem() {
        const int cur = next_id++;
#if defined(__cpp_exceptions)
        if (cur == fail_at) throw cur;
#endif
        id = cur;
    }

    ThrowingArrayElem(const ThrowingArrayElem &other) {
        const int cur = next_id++;
#if defined(__cpp_exceptions)
        if (cur == fail_at) throw cur;
#endif
        id = other.id * 10 + cur;
    }

    ~ThrowingArrayElem() noexcept {
        if (log) log->push_back(id);
    }
};

loia::u32 expected_bin_size(loia::u32 bin) noexcept {
    const loia::u32 exp = bin >> 3;
    const loia::u32 mant = bin & 7u;
    if (exp == 0u) return mant;
    if (exp >= 30u) return 0xffffffffu;
    return (mant | 8u) << (exp - 1u);
}

loia::u64 next_rng(loia::u64 &state) noexcept {
    state += 0x9e3779b97f4a7c15ULL;
    loia::u64 z = state;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

// ============================================================================
// Arena tests
// ============================================================================

TEST("ArenaTest/DefaultAndClampedCtorsZeroInitialAlloc") {
    loia::Arena def;
    CHECK(def.bytes_used() == 0u);
    CHECK(def.bytes_reserved() == 0u);
    CHECK(def.try_alloc(0) == nullptr);
    CHECK(def.alloc(0) == nullptr);
    CHECK(def.bytes_used() == 0u);
    CHECK(def.bytes_reserved() == 0u);

    // Small initial size clamps up to >= 256 B; max clamps up to >= initial.
    loia::Arena small_clamped(16, 64);
    CHECK(small_clamped.bytes_reserved() == 0u);
    void *p1 = small_clamped.alloc(16);
    REQUIRE(p1 != nullptr);
    CHECK(small_clamped.bytes_reserved() == 256u);

    // Because max was clamped to 256, the next regular block is also 256 (not 512).
    void *p2 = small_clamped.alloc(256);
    REQUIRE(p2 != nullptr);
    CHECK(small_clamped.bytes_reserved() == 512u);

    // max < initial clamps max up to initial.
    loia::Arena inv_clamped(512, 128);
    REQUIRE(inv_clamped.alloc(32) != nullptr);
    CHECK(inv_clamped.bytes_reserved() == 512u);
    REQUIRE(inv_clamped.alloc(512) != nullptr);
    CHECK(inv_clamped.bytes_reserved() == 1024u);
}

TEST("ArenaTest/TryAllocValidationAndOverAlignedAllocations") {
    loia::Arena arena(512, 4096);

    // Non-power-of-two alignments and overflow return nullptr without mutating arena.
    CHECK(arena.try_alloc(16, 0) == nullptr);
    CHECK(arena.try_alloc(16, 3) == nullptr);
    CHECK(arena.try_alloc(16, 6) == nullptr);
    CHECK(arena.try_alloc(16, 24) == nullptr);
    CHECK(arena.try_alloc(~loia::usize(0), 16) == nullptr);
    CHECK(arena.try_alloc(~loia::usize(0) - 4, 64) == nullptr);
    CHECK(arena.bytes_used() == 0u);
    CHECK(arena.bytes_reserved() == 0u);

    // Verify alignments from 1 through 4096 and non-overlapping payload preservation.
    struct Slice {
        loia::u8 *ptr;
        loia::usize len;
        loia::u8 tag;
    };

    loia::Vec<Slice> slices;
    const loia::usize aligns[] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 4096};
    for (loia::usize i = 0; i < sizeof(aligns) / sizeof(aligns[0]); ++i) {
        const loia::usize al = aligns[i];
        const loia::usize sz = 13 + i * 7;
        auto *p = static_cast<loia::u8 *>(arena.alloc(sz, al));
        REQUIRE(p != nullptr);
        CHECK(reinterpret_cast<loia::uptr>(p) % al == 0u, "align={}", al);
        const auto tag = static_cast<loia::u8>(0x30 + i);
        loia::mem_set(p, tag, sz);
        slices.push_back({p, sz, tag});
    }

    for (const auto &s : slices) {
        for (loia::usize k = 0; k < s.len; ++k) {
            CHECK(s.ptr[k] == s.tag);
        }
    }
}

TEST("ArenaTest/GeometricGrowthDedicatedBlocksReuseAndRelease") {
    loia::Arena arena(256, 1024);

    // Regular block growth: 256 -> 512 -> 1024 -> 1024 (capped).
    auto *b1 = static_cast<loia::u8 *>(arena.alloc(200, 8));
    REQUIRE(b1 != nullptr);
    CHECK(arena.bytes_reserved() == 256u);

    auto *b2 = static_cast<loia::u8 *>(arena.alloc(400, 8));
    REQUIRE(b2 != nullptr);
    CHECK(arena.bytes_reserved() == 256u + 512u);

    auto *b3 = static_cast<loia::u8 *>(arena.alloc(800, 8));
    REQUIRE(b3 != nullptr);
    CHECK(arena.bytes_reserved() == 256u + 512u + 1024u);

    auto *b4 = static_cast<loia::u8 *>(arena.alloc(800, 8));
    REQUIRE(b4 != nullptr);
    CHECK(arena.bytes_reserved() == 256u + 512u + 1024u + 1024u);

    // Oversized allocation (> max_block_bytes) gets a dedicated block freed immediately on rewind.
    const loia::Arena::Mark before_big = arena.mark();
    const loia::usize reserved_before_big = arena.bytes_reserved();
    void *big = arena.alloc(4096, 8);
    REQUIRE(big != nullptr);
    CHECK(arena.bytes_reserved() == reserved_before_big + 4096u);
    arena.rewind(before_big);
    CHECK(arena.bytes_reserved() == reserved_before_big);

    // Dirty memory in regular blocks, then reset(): regular blocks move to free_blocks_ for reuse.
    loia::mem_set(b1, 0xAB, 200);
    loia::mem_set(b2, 0xCD, 400);
    arena.reset();
    CHECK(arena.bytes_used() == 0u);
    CHECK(arena.bytes_reserved() == reserved_before_big);

    // Re-allocating reuses the exact cached regular blocks with zero new heap reservations.
    auto *r1 = static_cast<loia::u8 *>(arena.alloc_zeroed(200, 8));
    CHECK(r1 == b1);
    for (loia::usize i = 0; i < 200; ++i) CHECK(r1[i] == 0u);

    auto *r2 = static_cast<loia::u8 *>(arena.try_alloc_zeroed(400, 8));
    CHECK(r2 == b2);
    for (loia::usize i = 0; i < 400; ++i) CHECK(r2[i] == 0u);
    CHECK(arena.bytes_reserved() == reserved_before_big);

    // Oversized allocation (> next_block_bytes) on a fresh arena is also freed immediately on reset.
    loia::Arena fresh(256, 4096);
    REQUIRE(fresh.alloc(1024, 8) != nullptr);
    CHECK(fresh.bytes_reserved() == 1024u);
    fresh.reset();
    CHECK(fresh.bytes_used() == 0u);
    CHECK(fresh.bytes_reserved() == 0u);

    // release() frees BOTH active and cached blocks and resets growth schedule.
    arena.release();
    CHECK(arena.bytes_used() == 0u);
    CHECK(arena.bytes_reserved() == 0u);
    REQUIRE(arena.alloc(16, 8) != nullptr);
    CHECK(arena.bytes_reserved() == 256u);
}

TEST("ArenaTest/TypedMakeLifoDestructionAndExceptionSafety") {
    loia::Vec<int> dtors;

    {
        loia::Arena arena(512);

        // Trivially destructible make has zero DtorNode overhead.
        int *a = arena.make<int>(11);
        const loia::usize used_after_a = arena.bytes_used();
        int *b = arena.try_make<int>(22);
        REQUIRE(a != nullptr);
        REQUIRE(b != nullptr);
        CHECK(*a == 11);
        CHECK(*b == 22);
        CHECK(arena.bytes_used() - used_after_a == sizeof(int));

        auto *over = arena.make<Aligned64>();
        REQUIRE(over != nullptr);
        CHECK(reinterpret_cast<loia::uptr>(over) % 64u == 0u);

        // Non-trivial LIFO destruction across mark/rewind and ArenaScope.
        loia::ignore = arena.make<TrackedObj>(1, &dtors);
        loia::ignore = arena.try_make<TrackedObj>(2, &dtors);
        {
            loia::ArenaScope scope(arena);
            loia::ignore = arena.make<TrackedObj>(3, &dtors);
            loia::ignore = arena.make<TrackedObj>(4, &dtors);
            CHECK(dtors.empty());
        }
        CHECK(dtors == (loia::Vec<int>::of(4, 3)));

#if defined(__cpp_exceptions)
        // Throwing constructors must NOT register destructors.
        CHECK_THROWS(loia::ignore = arena.make<ThrowingMake>(100, true, &dtors), int);
        CHECK_THROWS(loia::ignore = arena.try_make<ThrowingMake>(101, true, &dtors), int);
#endif
        loia::ignore = arena.make<ThrowingMake>(5, false, &dtors);
        CHECK(dtors == (loia::Vec<int>::of(4, 3)));

        // Reentrant arena allocation inside constructor: inner finishes first, so outer destroys first.
        struct Outer {
            TrackedObj *inner;
            loia::Vec<int> *log;

            Outer(loia::Arena &a, loia::Vec<int> *l) : inner(a.make<TrackedObj>(6, l)), log(l) {}

            ~Outer() noexcept { log->push_back(7); }
        };

        loia::ignore = arena.make<Outer>(arena, &dtors);
    }

    CHECK(dtors == (loia::Vec<int>::of(4, 3, 7, 6, 5, 2, 1)));
}

TEST("ArenaTest/ArraysSlicesStringsAndUnwindSafety", loia::test::Serial) {
    loia::Arena arena(512);

    // Dirty reused block verifies alloc_array zeroes primitives and runs default member initializers.
    auto *dirty = static_cast<loia::u8 *>(arena.alloc(256, 8));
    loia::mem_set(dirty, 0xFF, 256);
    arena.reset();

    CHECK(arena.alloc_array<int>(0).empty());
    loia::Span<int> ints = arena.alloc_array<int>(16);
    REQUIRE(ints.size() == 16u);
    for (int v : ints) CHECK(v == 0);

    loia::Span<DefaultInit42> defs = arena.alloc_array<DefaultInit42>(5);
    REQUIRE(defs.size() == 5u);
    for (const auto &d : defs) {
        CHECK(d.a == 42);
        CHECK(d.b == -7);
    }

    loia::Span<loia::u64> uninit = arena.alloc_array_uninit<loia::u64>(8);
    REQUIRE(uninit.size() == 8u);
    for (loia::usize i = 0; i < uninit.size(); ++i) uninit[i] = i * 3;
    loia::Span<loia::u64> copied = arena.copy_slice<loia::u64>(uninit);
    REQUIRE(copied.size() == 8u);
    CHECK(copied.data() != uninit.data());
    for (loia::usize i = 0; i < copied.size(); ++i) CHECK(copied[i] == i * 3);
    CHECK(arena.copy_slice<loia::u64>(loia::Span<const loia::u64>{}).empty());

    // Non-trivial array LIFO destruction and unwind on throw.
    loia::Vec<int> elem_log;
    ThrowingArrayElem::log = &elem_log;
    {
        loia::ArenaScope scope(arena);
        ThrowingArrayElem::next_id = 0;
#if defined(__cpp_exceptions)
        ThrowingArrayElem::fail_at = -1;
#endif
        loia::Span<ThrowingArrayElem> arr = arena.alloc_array<ThrowingArrayElem>(4);
        REQUIRE(arr.size() == 4u);
        for (int i = 0; i < 4; ++i) CHECK(arr[static_cast<loia::usize>(i)].id == i);

        // Copy non-trivial slice; copies get ids 0*10+4=4, 1*10+5=15, 2*10+6=26, 3*10+7=37.
        loia::Span<ThrowingArrayElem> arr_copy = arena.copy_slice<ThrowingArrayElem>(arr);
        REQUIRE(arr_copy.size() == 4u);
        CHECK(arr_copy[0].id == 4);
        CHECK(arr_copy[3].id == 37);

#if defined(__cpp_exceptions)
        // Throwing on 3rd element of alloc_array destroys 1, 0 in reverse and registers nothing.
        ThrowingArrayElem::next_id = 50;
        ThrowingArrayElem::fail_at = 52;
        CHECK_THROWS(loia::ignore = arena.alloc_array<ThrowingArrayElem>(5), int);
        CHECK(elem_log == (loia::Vec<int>::of(51, 50)));

        // Throwing on 2nd element of copy_slice destroys 0th copied element and registers nothing.
        ThrowingArrayElem::next_id = 80;
        ThrowingArrayElem::fail_at = 81;
        CHECK_THROWS(loia::ignore = arena.copy_slice<ThrowingArrayElem>(arr), int);
        CHECK(elem_log == (loia::Vec<int>::of(51, 50, 80)));
#endif
    }
#if defined(__cpp_exceptions)
    CHECK(elem_log == (loia::Vec<int>::of(51, 50, 80, 37, 26, 15, 4, 3, 2, 1, 0)));
#else
    CHECK(elem_log == (loia::Vec<int>::of(37, 26, 15, 4, 3, 2, 1, 0)));
#endif
    ThrowingArrayElem::log = nullptr;

    // copy_str & copy_cstr (normal, empty, embedded NUL).
    char src_buf[] = {'h', 'e', 'l', 'l', 'o'};
    loia::StrView copied_sv = arena.copy_str(loia::StrView(src_buf, 5));
    src_buf[0] = 'X';
    CHECK(copied_sv == "hello");
    CHECK(copied_sv.data()[copied_sv.size()] == '\0');

    loia::StrView empty_sv = arena.copy_str(loia::StrView{});
    CHECK(empty_sv.empty());
    REQUIRE(empty_sv.data() != nullptr);
    CHECK(empty_sv.data()[0] == '\0');

    const char embedded[] = {'a', '\0', 'b', 'c'};
    loia::StrView emb_sv = arena.copy_str(loia::StrView(embedded, 4));
    CHECK(emb_sv.size() == 4u);
    CHECK(loia::mem_cmp(emb_sv.data(), embedded, 4) == 0);
    CHECK(emb_sv.data()[4] == '\0');

    const char *cs = arena.copy_cstr("engrave");
    REQUIRE(cs != nullptr);
    CHECK(loia::StrView(cs) == loia::StrView("engrave"));
    const char *empty_cs = arena.copy_cstr("");
    REQUIRE(empty_cs != nullptr);
    CHECK(empty_cs[0] == '\0');
}

TEST("ArenaTest/MoveSemanticsAndSelfMove") {
    loia::Vec<int> dtors;
    loia::Arena a(512);
    loia::ignore = a.make<TrackedObj>(10, &dtors);
    const loia::usize used = a.bytes_used();
    const loia::usize reserved = a.bytes_reserved();

    loia::Arena b(loia::move(a));
    CHECK(a.bytes_used() == 0u);
    CHECK(a.bytes_reserved() == 0u);
    CHECK(b.bytes_used() == used);
    CHECK(b.bytes_reserved() == reserved);
    CHECK(dtors.empty());

    // Moved-from arena remains reusable.
    loia::ignore = a.make<TrackedObj>(20, &dtors);
    CHECK(a.bytes_used() > 0u);

    // Move assignment destroys target's previous objects before adopting source.
    b = loia::move(a);
    CHECK(dtors == (loia::Vec<int>::of(10)));
    CHECK(a.bytes_used() == 0u);
    CHECK(a.bytes_reserved() == 0u);

    // Self move assignment preserves live objects and memory.
    loia::Arena &self_ref = b;
    b = loia::move(self_ref);
    CHECK(dtors == (loia::Vec<int>::of(10)));
    CHECK(b.bytes_used() > 0u);

    b.release();
    CHECK(dtors == (loia::Vec<int>::of(10, 20)));
}

TEST("ArenaTest/SingleDtorNodeArrayOverheadAndNestedScopes", loia::test::Serial) {
    // Non-trivial alloc_array and copy_slice use a single DtorNode (O(1) metadata overhead, not O(N)).
    loia::Vec<int> elem_log;
    ThrowingArrayElem::log = &elem_log;
    ThrowingArrayElem::next_id = 0;
#if defined(__cpp_exceptions)
    ThrowingArrayElem::fail_at = -1;
#endif
    {
        loia::Arena arena(8192);
        const loia::usize kCount = 128;
        const loia::usize before_arr = arena.bytes_used();
        loia::Span<ThrowingArrayElem> arr = arena.alloc_array<ThrowingArrayElem>(kCount);
        const loia::usize arr_delta = arena.bytes_used() - before_arr;
        REQUIRE(arr.size() == kCount);
        // Single DtorNode (32 B) + alignment slack is <= 64 B regardless of kCount.
        CHECK(arr_delta <= kCount * sizeof(ThrowingArrayElem) + 64u);

        const loia::usize before_copy = arena.bytes_used();
        loia::Span<ThrowingArrayElem> copy = arena.copy_slice<ThrowingArrayElem>(arr);
        const loia::usize copy_delta = arena.bytes_used() - before_copy;
        REQUIRE(copy.size() == kCount);
        CHECK(copy_delta <= kCount * sizeof(ThrowingArrayElem) + 64u);
    }
    CHECK(elem_log.size() == 256u);
    // Reverse order within each array, LIFO between arrays (copy destroyed before arr).
    CHECK(elem_log[128] == 127);
    CHECK(elem_log[255] == 0);
    ThrowingArrayElem::log = nullptr;

    // Nested ArenaScopes (including empty nested scopes and post-reset reuse) preserve LIFO and bytes_used.
    loia::Vec<int> dtors;
    loia::Arena arena(512);
    {
        loia::ArenaScope outer(arena);
        loia::ignore = arena.make<TrackedObj>(1, &dtors);
        const loia::usize after_outer_obj = arena.bytes_used();
        {
            loia::ArenaScope mid(arena);
            loia::ignore = arena.make<TrackedObj>(2, &dtors);
            const loia::usize after_mid_obj = arena.bytes_used();
            { loia::ArenaScope inner_empty(arena); }
            CHECK(arena.bytes_used() == after_mid_obj);
            {
                loia::ArenaScope inner(arena);
                loia::ignore = arena.make<TrackedObj>(3, &dtors);
                CHECK(dtors.empty());
            }
            CHECK(dtors == (loia::Vec<int>::of(3)));
            CHECK(arena.bytes_used() == after_mid_obj);
        }
        CHECK(dtors == (loia::Vec<int>::of(3, 2)));
        CHECK(arena.bytes_used() == after_outer_obj);
    }
    CHECK(dtors == (loia::Vec<int>::of(3, 2, 1)));
    CHECK(arena.bytes_used() == 0u);

    // After reset(), fresh marks and nested scopes continue to work cleanly.
    arena.reset();
    {
        loia::ArenaScope s1(arena);
        loia::ignore = arena.make<TrackedObj>(10, &dtors);
        {
            loia::ArenaScope s2(arena);
            loia::ignore = arena.make<TrackedObj>(20, &dtors);
        }
        CHECK(dtors == (loia::Vec<int>::of(3, 2, 1, 20)));
    }
    CHECK(dtors == (loia::Vec<int>::of(3, 2, 1, 20, 10)));
}

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define BASE_TEST_ASAN_ENABLED 1
#endif
#elif defined(__SANITIZE_ADDRESS__)
#define BASE_TEST_ASAN_ENABLED 1
#endif

#if defined(BASE_TEST_ASAN_ENABLED)
TEST("ArenaTest/AsanManualPoisoningOnAllocRewindAndReuse") {
    loia::Arena arena(512);

    auto *p1 = static_cast<loia::u8 *>(arena.alloc(1, 1));
    REQUIRE(p1 != nullptr);
    CHECK(__asan_address_is_poisoned(p1) == 0);
    CHECK(__asan_address_is_poisoned(p1 + 1) != 0);

    const loia::Arena::Mark m = arena.mark();
    auto *p2 = static_cast<loia::u8 *>(arena.alloc(3, 1));
    auto *p3 = static_cast<loia::u8 *>(arena.alloc(32, 16));
    REQUIRE(p2 != nullptr);
    REQUIRE(p3 != nullptr);
    for (int i = 0; i < 3; ++i) CHECK(__asan_address_is_poisoned(p2 + i) == 0);
    for (int i = 0; i < 32; ++i) CHECK(__asan_address_is_poisoned(p3 + i) == 0);

    // Rewinding keeps p1 unpoisoned and re-poisons p2 (partial granule) and p3.
    arena.rewind(m);
    CHECK(__asan_address_is_poisoned(p1) == 0);
    CHECK(__asan_address_is_poisoned(p2) != 0);
    CHECK(__asan_address_is_poisoned(p3) != 0);
    CHECK(__asan_address_is_poisoned(p3 + 15) != 0);

    // Re-allocating unpoisons the exact new slice again.
    auto *p2_again = static_cast<loia::u8 *>(arena.alloc(3, 1));
    CHECK(p2_again == p2);
    for (int i = 0; i < 3; ++i) CHECK(__asan_address_is_poisoned(p2_again + i) == 0);
}
#endif

// ============================================================================
// OffsetAllocator tests
// ============================================================================

TEST("OffsetAllocatorTest/EmptyZeroAndMaxCapacityClamping") {
    loia::OffsetAllocator def;
    CHECK(def.capacity() == 0u);
    CHECK(def.max_allocs() == 0u);
    CHECK(!def.allocate(1).has_value());
    CHECK(def.storage_report().total_free_space == 0u);
    CHECK(def.storage_report().largest_free_region == 0u);
    def.reset();

    loia::OffsetAllocator zero_size(0, 64);
    CHECK(zero_size.capacity() == 0u);
    CHECK(!zero_size.allocate(1).has_value());

    loia::OffsetAllocator zero_nodes(1024, 0);
    CHECK(zero_nodes.capacity() == 0u);
    CHECK(!zero_nodes.allocate(1).has_value());

    // Capacities above k_max_size clamp safely to k_max_size (0xf0000000).
    loia::OffsetAllocator clamped(0xffffffffu, 32);
    CHECK(clamped.capacity() == loia::OffsetAllocator::k_max_size);
    const auto rep = clamped.storage_report();
    CHECK(rep.total_free_space == loia::OffsetAllocator::k_max_size);
    CHECK(rep.largest_free_region == loia::OffsetAllocator::k_max_size);

    // Exact k_max_size succeeds; k_max_size + 1 fails cleanly.
    CHECK(!clamped.allocate(loia::OffsetAllocator::k_max_size + 1u).has_value());
    CHECK(!clamped.allocate(0).has_value());
    loia::Optional<loia::OffsetAlloc> whole = clamped.allocate(loia::OffsetAllocator::k_max_size);
    REQUIRE(whole.has_value());
    CHECK(whole->offset() == 0u);
    CHECK(*whole == *whole);
    CHECK(whole.transform([](const loia::OffsetAlloc &a) { return a.offset(); }) == 0u);
    const auto taken = whole.take();
    CHECK(!whole.has_value());
    REQUIRE(taken.has_value());
    CHECK(clamped.allocation_size(*taken) == loia::OffsetAllocator::k_max_size);
    CHECK(clamped.storage_report().total_free_space == 0u);

    clamped.free(*taken);
    CHECK(clamped.storage_report().total_free_space == loia::OffsetAllocator::k_max_size);
    CHECK(clamped.storage_report().largest_free_region == loia::OffsetAllocator::k_max_size);
}

TEST("OffsetAllocatorTest/FloatBinTableAndBoundarySizes") {
    loia::OffsetAllocator alloc(loia::OffsetAllocator::k_max_size, 256);

    const auto full = alloc.storage_report_full();
    loia::u32 total_free_blocks = 0;
    for (loia::u32 i = 0; i < 256; ++i) {
        CHECK(full.free_regions[i].size == expected_bin_size(i), "bin={}", i);
        total_free_blocks += full.free_regions[i].count;
        if (i >= 240) {
            CHECK(full.free_regions[i].count == 0u);
        }
    }
    CHECK(total_free_blocks == 1u);
    CHECK(full.free_regions[239].count == 1u);

    // Allocate & free across exponent/mantissa rounding boundaries.
    const loia::u32 sizes[] = {
        1u,    2u,     7u,     8u,     9u,          15u,         16u,         17u,         30u,         31u,   32u,
        33u,   60u,    61u,    63u,    64u,         65u,         255u,        256u,        257u,        1023u, 1024u,
        1025u, 65535u, 65536u, 65537u, 0x0fffffffu, 0x10000000u, 0x7fffffffu, 0x80000000u, 0xefffffffu,
    };
    for (loia::u32 sz : sizes) {
        const auto h = alloc.allocate(sz);
        REQUIRE(h.has_value(), "size={}", sz);
        CHECK(h->offset() == 0u);
        CHECK(alloc.allocation_size(*h) == sz);
        CHECK(alloc.storage_report().total_free_space == loia::OffsetAllocator::k_max_size - sz);
        alloc.free(*h);
        CHECK(alloc.storage_report().total_free_space == loia::OffsetAllocator::k_max_size);
    }
}

TEST("OffsetAllocatorTest/BidirectionalCoalescingAndBinMaskClearing") {
    // 128, 256, and 384 are exact float-bin boundaries, enabling exact-fill coalescing checks.
    loia::OffsetAllocator alloc(384, 64);

    // 1. Middle free, then left coalesce, then right coalesce.
    const auto a = alloc.allocate(128);
    const auto b = alloc.allocate(128);
    const auto c = alloc.allocate(128);
    REQUIRE((a && b && c));
    CHECK(a->offset() == 0u);
    CHECK(b->offset() == 128u);
    CHECK(c->offset() == 256u);
    CHECK(*a != *b);
    CHECK(alloc.storage_report().total_free_space == 0u);

    alloc.free(*b);
    CHECK(alloc.storage_report().total_free_space == 128u);
    alloc.free(*a); // right-coalesces with b -> [0, 256)
    CHECK(alloc.storage_report().total_free_space == 256u);
    const auto ab = alloc.allocate(256);
    REQUIRE(ab);
    CHECK(ab->offset() == 0u);
    alloc.free(*c);
    alloc.free(*ab); // coalesces with c -> [0, 384)
    CHECK(alloc.storage_report().total_free_space == 384u);

    // 2. Both-sides coalesce: free left, free right, then free middle.
    const auto x = alloc.allocate(128);
    const auto y = alloc.allocate(128);
    const auto z = alloc.allocate(128);
    REQUIRE((x && y && z));
    alloc.free(*x);
    alloc.free(*z);
    CHECK(!alloc.allocate(192)); // two disjoint 128-byte holes
    alloc.free(*y);              // merges all three into [0, 384)
    const auto all = alloc.allocate(384);
    REQUIRE(all);
    CHECK(all->offset() == 0u);
    alloc.free(*all);

    // Non-bin-aligned capacity (100 lies between bin 96 and bin 104):
    // largest_free_region reports the O(1) guaranteed-allocatable bin floor (96).
    loia::OffsetAllocator quant(100, 16);
    CHECK(quant.storage_report().total_free_space == 100u);
    CHECK(quant.storage_report().largest_free_region == 96u);
    CHECK(!quant.allocate(100));
    const auto q96 = quant.allocate(96);
    REQUIRE(q96);
    CHECK(quant.storage_report().total_free_space == 4u);
    quant.free(*q96);
    CHECK(quant.storage_report().total_free_space == 100u);

    // 3. Multiple free blocks in the exact same leaf bin, then drain bin completely.
    loia::OffsetAllocator multi(1024, 64);
    loia::Vec<loia::OffsetAlloc> guards;
    loia::Vec<loia::OffsetAlloc> holes;
    for (int i = 0; i < 4; ++i) {
        auto h = multi.allocate(64);
        auto g = multi.allocate(64);
        REQUIRE((h && g));
        holes.push_back(*h);
        guards.push_back(*g);
    }
    for (auto h : holes) multi.free(h);

    const auto mid_full = multi.storage_report_full();
    // 64 is exact bin (4 << 3) | 0 = 32.
    CHECK(mid_full.free_regions[32].size == 64u);
    CHECK(mid_full.free_regions[32].count == 4u);

    loia::Vec<loia::OffsetAlloc> reallocated;
    for (int i = 0; i < 4; ++i) {
        auto h = multi.allocate(64);
        REQUIRE(h);
        reallocated.push_back(*h);
    }
    CHECK(multi.storage_report_full().free_regions[32].count == 0u);
    // Next 64-byte allocation must cleanly find the remaining trailing block at offset 512.
    const auto tail = multi.allocate(64);
    REQUIRE(tail);
    CHECK(tail->offset() == 512u);

    for (auto h : reallocated) multi.free(h);
    for (auto g : guards) multi.free(g);
    multi.free(*tail);
    CHECK(multi.storage_report().total_free_space == 1024u);
    CHECK(multi.storage_report().largest_free_region == 1024u);
}

TEST("OffsetAllocatorTest/NodePoolExhaustionPreservesExactAccounting") {
    // Single-node allocator: cannot split, hands out the whole block cleanly.
    loia::OffsetAllocator one(1000, 1);
    const auto h1 = one.allocate(100);
    REQUIRE(h1);
    CHECK(h1->offset() == 0u);
    CHECK(one.allocation_size(*h1) == 1000u);
    CHECK(one.storage_report().total_free_space == 0u);
    CHECK(!one.allocate(1));
    one.free(*h1);
    CHECK(one.storage_report().total_free_space == 1000u);

    // 4-node allocator: 3 splits consume all 4 nodes; 4th allocation gets unsplit remainder.
    loia::OffsetAllocator tight(1000, 4);
    const auto a1 = tight.allocate(100);
    const auto a2 = tight.allocate(100);
    const auto a3 = tight.allocate(100);
    REQUIRE((a1 && a2 && a3));
    CHECK(tight.allocation_size(*a1) == 100u);
    CHECK(tight.allocation_size(*a2) == 100u);
    CHECK(tight.allocation_size(*a3) == 100u);
    CHECK(tight.storage_report().total_free_space == 700u);

    // Node pool is now exhausted (free_count_ == 0): 4th alloc succeeds with full 700-byte remainder.
    const auto a4 = tight.allocate(100);
    REQUIRE(a4);
    CHECK(a4->offset() == 300u);
    CHECK(tight.allocation_size(*a4) == 700u);
    CHECK(tight.storage_report().total_free_space == 0u);
    CHECK(tight.allocation_size(*a1) + tight.allocation_size(*a2) + tight.allocation_size(*a3) + tight.allocation_size(*a4) == 1000u);

    // 5th alloc fails cleanly without underflow.
    CHECK(!tight.allocate(1));

    // Freeing a2 creates a 100-byte hole; re-allocating 50 gets the full unsplit 100-byte hole.
    tight.free(*a2);
    CHECK(tight.storage_report().total_free_space == 100u);
    const auto a2b = tight.allocate(50);
    REQUIRE(a2b);
    CHECK(a2b->offset() == 100u);
    CHECK(tight.allocation_size(*a2b) == 100u);
    CHECK(tight.storage_report().total_free_space == 0u);

    tight.free(*a1);
    tight.free(*a2b);
    tight.free(*a3);
    tight.free(*a4);
    CHECK(tight.storage_report().total_free_space == 1000u);

    const auto full = tight.storage_report_full();
    loia::u32 blocks = 0;
    for (const auto &r : full.free_regions) blocks += r.count;
    CHECK(blocks == 1u);
}

TEST("OffsetAllocatorTest/MoveSemanticsAndReset") {
    loia::OffsetAllocator a(4096, 64);
    const auto h1 = a.allocate(512);
    const auto h2 = a.allocate(1024);
    REQUIRE((h1 && h2));

    loia::OffsetAllocator b(loia::move(a));
    CHECK(a.capacity() == 0u);
    CHECK(a.max_allocs() == 0u);
    CHECK(!a.allocate(1));
    CHECK(b.capacity() == 4096u);
    CHECK(b.allocation_size(*h1) == 512u);
    CHECK(b.allocation_size(*h2) == 1024u);
    CHECK(b.storage_report().total_free_space == 4096u - 512u - 1024u);

    loia::OffsetAllocator c;
    c = loia::move(b);
    CHECK(b.capacity() == 0u);

    // Self-move preserves live handles.
    loia::OffsetAllocator &self_ref = c;
    c = loia::move(self_ref);
    CHECK(c.allocation_size(*h1) == 512u);

    c.free(*h1);
    c.free(*h2);
    CHECK(c.storage_report().total_free_space == 4096u);

    REQUIRE(c.allocate(2048));
    c.reset();
    CHECK(c.storage_report().total_free_space == 4096u);
    CHECK(c.storage_report().largest_free_region == 4096u);
}

void run_offset_allocator_stress(loia::u32 capacity, loia::u32 max_allocs, int ops, loia::u64 seed) {
    loia::OffsetAllocator alloc(capacity, max_allocs);

    struct Live {
        loia::OffsetAlloc handle;
        loia::u32 size;
    };

    loia::Vec<Live> live_vec;
    std::map<loia::u32, loia::u32> intervals; // offset -> size
    loia::u64 live_bytes = 0;
    loia::u64 rng = seed;

    for (int step = 0; step < ops; ++step) {
        const bool do_alloc = live_vec.empty() || ((next_rng(rng) & 100u) < 55u);
        if (do_alloc) {
            const loia::u64 kind = next_rng(rng) % 5u;
            loia::u32 req = 1u;
            if (kind == 0) {
                req = static_cast<loia::u32>((next_rng(rng) % 32u) + 1u);
            } else if (kind == 1) {
                req = 1u << (next_rng(rng) % 16u);
            } else if (kind == 2) {
                req = static_cast<loia::u32>((next_rng(rng) % 4096u) + 1u);
            } else if (kind == 3) {
                req = static_cast<loia::u32>((next_rng(rng) % 65536u) + 1u);
            } else {
                req = static_cast<loia::u32>((next_rng(rng) % 524288u) + 1u);
            }

            const auto h = alloc.allocate(req);
            if (h.has_value()) {
                const loia::u32 actual = alloc.allocation_size(*h);
                REQUIRE(actual >= req, "step={}", step);
                REQUIRE(loia::u64(h->offset()) + actual <= capacity, "step={}", step);

                // Zero-overlap invariant against both immediate neighbors in offset order.
                auto [it, inserted] = intervals.emplace(h->offset(), actual);
                REQUIRE(inserted, "duplicate offset at step={}", step);
                if (it != intervals.begin()) {
                    auto prev = it;
                    --prev;
                    REQUIRE(loia::u64(prev->first) + prev->second <= it->first, "left overlap at step={}", step);
                }
                auto next = it;
                ++next;
                if (next != intervals.end()) {
                    REQUIRE(loia::u64(it->first) + it->second <= next->first, "right overlap at step={}", step);
                }

                live_vec.push_back({*h, actual});
                live_bytes += actual;
            }
        } else {
            const loia::usize idx = static_cast<loia::usize>(next_rng(rng) % live_vec.size());
            const Live item = live_vec[idx];
            live_vec[idx] = live_vec.back();
            live_vec.pop_back();

            REQUIRE(alloc.allocation_size(item.handle) == item.size, "step={}", step);
            alloc.free(item.handle);
            REQUIRE(intervals.erase(item.handle.offset()) == 1u);
            live_bytes -= item.size;
        }

        const auto rep = alloc.storage_report();
        REQUIRE(live_bytes + rep.total_free_space == capacity, "step={}", step);
    }

    // Drain remaining live allocations in pseudo-random order.
    while (!live_vec.empty()) {
        const loia::usize idx = static_cast<loia::usize>(next_rng(rng) % live_vec.size());
        const Live item = live_vec[idx];
        live_vec[idx] = live_vec.back();
        live_vec.pop_back();
        alloc.free(item.handle);
        live_bytes -= item.size;
    }

    CHECK(live_bytes == 0u);
    const auto final_rep = alloc.storage_report();
    CHECK(final_rep.total_free_space == capacity);

    // Must recover 100% into a single completely coalesced free block.
    const auto full = alloc.storage_report_full();
    loia::u32 region_count = 0;
    for (const auto &r : full.free_regions) region_count += r.count;
    CHECK(region_count == 1u);

    const auto full_alloc = alloc.allocate(capacity);
    REQUIRE(full_alloc);
    CHECK(full_alloc->offset() == 0u);
    CHECK(alloc.allocation_size(*full_alloc) == capacity);
    alloc.free(*full_alloc);
}

TEST("OffsetAllocatorTest/Randomized50kOpStressTest") {
    run_offset_allocator_stress(16u * 1024u * 1024u, 4096u, 50000, 0x517cc1b727220a95ULL);
}

TEST("OffsetAllocatorTest/RandomizedStressWithTightNodePool") {
    // Tight max_allocs=64 repeatedly exercises free_count_ == 0 unsplit fallback and recovery.
    run_offset_allocator_stress(2u * 1024u * 1024u, 64u, 20000, 0xdeadbeefcafebabeULL);
}

// ============================================================================
// Utility & Algo v0.3 additions tests
// ============================================================================

TEST("AlgoUtilityV03Test/GcdLcmEdgeCasesAndIntMin") {
    CHECK(loia::gcd(0, 0) == 0);
    CHECK(loia::gcd(1071, 462) == 21);
    CHECK(loia::gcd(-1071, 462) == 21);
    CHECK(loia::gcd(1071, -462) == 21);
    CHECK(loia::gcd(-1071, -462) == 21);

    // INT_MIN with no signed overflow under UBSan.
    const loia::i32 i32_min = loia::Limits<loia::i32>::min();
    CHECK(loia::gcd(i32_min, 12) == 4);
    CHECK(loia::gcd(i32_min, -16) == 16);
    CHECK(loia::gcd(i32_min, 1024) == 1024);

    const loia::i64 i64_min = loia::Limits<loia::i64>::min();
    CHECK(loia::gcd(i64_min, loia::i64(48)) == 16);
    CHECK(loia::gcd(i64_min, loia::u64(0)) == 0x8000000000000000ULL);

    const loia::i8 i8_min = loia::Limits<loia::i8>::min();
    CHECK(loia::gcd(i8_min, loia::i8(24)) == 8);

    CHECK(loia::lcm(0, 42) == 0);
    CHECK(loia::lcm(42, 0) == 0);
    CHECK(loia::lcm(21, 6) == 42);
    CHECK(loia::lcm(-21, 6) == 42);
    CHECK(loia::lcm(-21, -6) == 42);
    CHECK(loia::lcm(i32_min / 2, 2) == 1073741824);

    // Narrow unsigned types must not overflow signed int via integral promotion under UBSan.
    CHECK(loia::lcm(loia::u16(255), loia::u16(256)) == loia::u16(65280));
    // gcd(65535, 65534) == 1; 65535 * 65534 == 4294770690 == 2 (mod 65536), no signed int UB.
    const loia::u16 u16_wrap = loia::lcm(loia::u16(65535), loia::u16(65534));
    CHECK(u16_wrap == loia::u16(2));

#if defined(__SIZEOF_INT128__)
    constexpr __int128 big = static_cast<__int128>(1) << 64;
    static_assert(loia::gcd(big, big) == big);
    static_assert(loia::lcm(big, big) == big);
    static_assert(loia::gcd(-big, big / 2) == big / 2);
    CHECK(loia::gcd(big, big) == big);
    CHECK(loia::lcm(big, big) == big);
    CHECK(loia::gcd(-big, big / 2) == big / 2);
#endif
}

#if defined(__cpp_exceptions)
struct Boom {};
#endif

struct ReentrantHelper {
    loia::Vec<int> *log;
    int id;
    const bool *elem0_alive;

    ReentrantHelper(loia::Vec<int> *l, int i, const bool *alive) : log(l), id(i), elem0_alive(alive) {}

    ~ReentrantHelper() {
        if (elem0_alive) CHECK(*elem0_alive);
        log->push_back(id);
    }
};

struct ReentrantElem {
    static inline loia::Arena *cur_arena = nullptr;
    static inline loia::Vec<int> *cur_log = nullptr;
    static inline int next_idx = 0;
#if defined(__cpp_exceptions)
    static inline int throw_at = -1;
#endif
    static inline bool elem0_alive = false;

    int id;

    ReentrantElem() : id(next_idx++) {
        if (id == 0) {
            elem0_alive = true;
        } else if (id == 1) {
            loia::ignore = cur_arena->make<ReentrantHelper>(cur_log, 100, &elem0_alive);
#if defined(__cpp_exceptions)
            if (throw_at == 1) throw Boom{};
#endif
        } else if (id == 2) {
            loia::ignore = cur_arena->make<ReentrantHelper>(cur_log, 200, &elem0_alive);
#if defined(__cpp_exceptions)
            if (throw_at == 2) throw Boom{};
#endif
        }
    }

    ReentrantElem(const ReentrantElem &other) : id(other.id) {
        if (id == 0) {
            elem0_alive = true;
        } else if (id == 1) {
            loia::ignore = cur_arena->make<ReentrantHelper>(cur_log, 100, &elem0_alive);
#if defined(__cpp_exceptions)
            if (throw_at == 1) throw Boom{};
#endif
        } else if (id == 2) {
            loia::ignore = cur_arena->make<ReentrantHelper>(cur_log, 200, &elem0_alive);
#if defined(__cpp_exceptions)
            if (throw_at == 2) throw Boom{};
#endif
        }
    }

    ~ReentrantElem() {
        cur_log->push_back(id);
        if (id == 0) elem0_alive = false;
    }
};

TEST("ArenaTest/ReentrantArrayConstructionPreservesStrictLifoOnRewindAndThrow") {
    // Normal rewind: element 1 -> helper 100 (while elem 0 still alive!) -> element 0.
    {
        loia::Arena arena(512);
        loia::Vec<int> log;
        ReentrantElem::cur_arena = &arena;
        ReentrantElem::cur_log = &log;
        ReentrantElem::next_idx = 0;
#if defined(__cpp_exceptions)
        ReentrantElem::throw_at = -1;
#endif
        ReentrantElem::elem0_alive = false;

        const auto m = arena.mark();
        auto arr = arena.alloc_array<ReentrantElem>(2);
        REQUIRE(arr.size() == 2u);
        arena.rewind(m);
        CHECK(log == (loia::Vec<int>::of(1, 100, 0)));
        CHECK(arena.bytes_used() == 0u);
    }

#if defined(__cpp_exceptions)
    // Throwing constructor after helper allocation: unwind destroys helper 100 (elem 0 alive), then elem 0.
    {
        loia::Arena arena(512);
        loia::Vec<int> log;
        ReentrantElem::cur_arena = &arena;
        ReentrantElem::cur_log = &log;
        ReentrantElem::next_idx = 0;
        ReentrantElem::throw_at = 1;
        ReentrantElem::elem0_alive = false;

        CHECK_THROWS(loia::ignore = arena.alloc_array<ReentrantElem>(2), Boom);
        CHECK(log == (loia::Vec<int>::of(100, 0)));
        CHECK(arena.bytes_used() == 0u);
    }

    // Multi-element reentrant + later throw: elem 0 succeeds, elem 1 allocates helper 100 & succeeds,
    // elem 2 allocates helper 200 & throws -> exact LIFO unwind: 200, 1, 100, 0.
    {
        loia::Arena arena(512);
        loia::Vec<int> log;
        ReentrantElem::cur_arena = &arena;
        ReentrantElem::cur_log = &log;
        ReentrantElem::next_idx = 0;
        ReentrantElem::throw_at = 2;
        ReentrantElem::elem0_alive = false;

        CHECK_THROWS(loia::ignore = arena.alloc_array<ReentrantElem>(3), Boom);
        CHECK(log == (loia::Vec<int>::of(200, 1, 100, 0)));
        CHECK(arena.bytes_used() == 0u);
    }
#endif
}

TEST("AlgoUtilityV03Test/UniqueDefaultPredicateCustomPredicateAndMoveOnly") {
    // Empty and single-element ranges.
    loia::Vec<int> empty;
    CHECK(loia::unique(empty.begin(), empty.end()) == empty.end());

    auto one = loia::Vec<int>::of(7);
    CHECK(loia::unique(one.begin(), one.end()) == one.end());
    CHECK(one[0] == 7);

    // All-distinct range must perform zero move assignments.
    struct MoveCounter {
        int val;
        int *moves;

        MoveCounter(int v, int *m) noexcept : val(v), moves(m) {}

        MoveCounter(const MoveCounter &) = delete;
        MoveCounter &operator=(const MoveCounter &) = delete;

        MoveCounter(MoveCounter &&o) noexcept : val(o.val), moves(o.moves) {}

        MoveCounter &operator=(MoveCounter &&o) noexcept {
            val = o.val;
            moves = o.moves;
            ++(*moves);
            return *this;
        }

        bool operator==(const MoveCounter &o) const noexcept { return val == o.val; }
    };

    int move_count = 0;
    loia::Vec<MoveCounter> distinct;
    for (int i = 0; i < 6; ++i) distinct.emplace_back(i, &move_count);
    auto d_end = loia::unique(distinct.begin(), distinct.end());
    CHECK(d_end == distinct.end());
    CHECK(move_count == 0);

    // Move-only with duplicates.
    loia::Vec<MoveCounter> dups;
    for (int v : {1, 1, 2, 2, 2, 3, 1, 1}) dups.emplace_back(v, &move_count);
    auto u_end = loia::unique(dups.begin(), dups.end());
    REQUIRE(u_end - dups.begin() == 4);
    CHECK(dups[0].val == 1);
    CHECK(dups[1].val == 2);
    CHECK(dups[2].val == 3);
    CHECK(dups[3].val == 1);

    // Custom equivalence predicate (deduplicate by parity).
    auto nums = loia::Vec<int>::of(2, 4, 6, 3, 5, 8, 10, 7);
    auto p_end = loia::unique(nums.begin(), nums.end(), [](int a, int b) noexcept { return (a & 1) == (b & 1); });
    nums.erase(p_end, nums.end());
    CHECK(nums == (loia::Vec<int>::of(2, 3, 8, 7)));
}

TEST("AlgoUtilityV03Test/IndexSeqAndUnreachable") {
    CHECK(sum_indices(loia::MakeIndexSeq<10>{}) == 45u);
    CHECK(exhaustive_switch(1) == 20);
    CHECK(exhaustive_switch(2) == 30);
}

} // namespace
