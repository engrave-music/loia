// Zero-STL, -fno-exceptions tests for AlignedArray/AlignedVec using loia.test.

#include <loia/macros/test.h>

import loia.core;
import loia.mem;
import loia.text;
import loia.containers.seq;
import loia.test;

namespace {

using namespace loia;

struct TrackedObj {
    static inline i32 live = 0;
    i32 value = 0;

    TrackedObj() noexcept { ++live; }

    explicit TrackedObj(i32 v) noexcept : value(v) { ++live; }

    TrackedObj(const TrackedObj &o) noexcept : value(o.value) { ++live; }

    TrackedObj(TrackedObj &&o) noexcept : value(o.value) {
        o.value = -1;
        ++live;
    }

    TrackedObj &operator=(const TrackedObj &o) noexcept = default;

    TrackedObj &operator=(TrackedObj &&o) noexcept {
        value = o.value;
        o.value = -1;
        return *this;
    }

    ~TrackedObj() noexcept { --live; }

    bool operator==(const TrackedObj &o) const noexcept { return value == o.value; }
};

struct alignas(64) OverAlignedBoxTarget {
    f32 lanes[16]{};
};

static_assert(alignof(AlignedArray<f32, 8, 64>) == 64);
static_assert(alignof(AlignedArray<f32, 0, 32>) == 32);
static_assert(TriviallyRelocatable<AlignedArray<f32, 8, 64>>);
static_assert(TriviallyRelocatable<AlignedVec<f32, 64>>);
static_assert(TriviallyRelocatable<AlignedVec<String, 64>>);
static_assert(AlignedArray<f32, 4, 64>::alignment == 64);
static_assert(AlignedVec<f32, 64>::alignment == 64);

constexpr bool test_aligned_array_constexpr() {
    AlignedArray<i32, 4, 64> a{{1, 2, 3, 4}};
    if (a.size() != 4 || a.empty() || a.front() != 1 || a.back() != 4) return false;
    i32 *p = assume_aligned<64>(a.data());
    if (p[2] != 3) return false;
    a.fill(9);
    if (a[0] != 9 || a[3] != 9) return false;
    AlignedArray<i32, 0, 32> z{};
    if (!z.empty() || z.size() != 0 || z.data() != nullptr) return false;
    return true;
}

static_assert(test_aligned_array_constexpr());

TEST("aligned/array_alignment_and_span") {
    AlignedArray<f32, 16, 64> a{};
    CHECK((reinterpret_cast<uptr>(a.data()) % 64u) == 0);
    a.fill(2.5f);
    CHECK(a[0] == 2.5f);
    CHECK(a[15] == 2.5f);

    Span<f32> dyn = a;
    Span<const f32, 16> fixed = a.as_span();
    CHECK(dyn.size() == 16);
    CHECK(fixed.size() == 16);
    CHECK(dyn.data() == a.data());
    CHECK(fixed[3] == 2.5f);

    CHECK_OK(a.get(15));
    CHECK_ERR(a.get(16));

    AlignedArray<f32, 16, 64> b{};
    b.fill(1.0f);
    CHECK(a != b);
    a.swap(b);
    CHECK(a[0] == 1.0f);
    CHECK(b[0] == 2.5f);
}

TEST("aligned/vec_alignment_growth_and_span") {
    AlignedVec<f32, 64> v;
    CHECK(v.empty());
    CHECK(v.data() == nullptr);

    for (i32 i = 0; i < 200; ++i) {
        v.push_back(static_cast<f32>(i));
        CHECK((reinterpret_cast<uptr>(v.data()) % 64u) == 0);
    }
    CHECK(v.size() == 200);
    CHECK(v.front() == 0.0f);
    CHECK(v.back() == 199.0f);

    Span<f32> s = v;
    CHECK(s.size() == 200);
    CHECK(s.data() == v.data());

    v.resize(64);
    CHECK(v.size() == 64);
    v.shrink_to_fit();
    CHECK(v.capacity() == 64);
    CHECK((reinterpret_cast<uptr>(v.data()) % 64u) == 0);

    v.resize(128, 3.0f);
    CHECK(v.size() == 128);
    CHECK(v[63] == 63.0f);
    CHECK(v[64] == 3.0f);
    CHECK(v[127] == 3.0f);
    CHECK((reinterpret_cast<uptr>(v.data()) % 64u) == 0);
}

TEST("aligned/vec_aliasing_copy_move_and_factories") {
    auto v = AlignedVec<i32, 32>::of(10, 20, 30);
    CHECK((reinterpret_cast<uptr>(v.data()) % 32u) == 0);
    CHECK(v.size() == 3);

    // Self-aliasing push_back across growth boundary.
    for (i32 i = 0; i < 32; ++i) {
        v.push_back(v[0]);
    }
    CHECK(v.size() == 35);
    CHECK(v.back() == 10);

    // Self-aliasing assign from subspan.
    v.assign(v.as_span().subspan(1, 4));
    CHECK(v.size() == 4);
    CHECK(v[0] == 20);
    CHECK(v[1] == 30);
    CHECK(v[2] == 10);

    auto filled = AlignedVec<i32, 64>::filled(10, 7);
    CHECK((reinterpret_cast<uptr>(filled.data()) % 64u) == 0);
    CHECK(filled.size() == 10);
    CHECK(filled[9] == 7);

    auto copy = filled;
    CHECK(copy == filled);
    CHECK((reinterpret_cast<uptr>(copy.data()) % 64u) == 0);

    auto moved = loia::move(copy);
    CHECK(copy.empty());
    CHECK(moved == filled);
}

TEST("aligned/vec_nontrivial_lifetime", test::Serial) {
    TrackedObj::live = 0;
    {
        AlignedVec<TrackedObj, 64> v;
        for (i32 i = 0; i < 50; ++i) {
            v.emplace_back(i);
            CHECK((reinterpret_cast<uptr>(v.data()) % 64u) == 0);
        }
        CHECK(TrackedObj::live == 50);
        v.resize(10);
        CHECK(TrackedObj::live == 10);
        v.pop_back();
        CHECK(TrackedObj::live == 9);
        v.clear();
        CHECK(TrackedObj::live == 0);
    }
    CHECK(TrackedObj::live == 0);
}

TEST("aligned/box_overaligned_struct") {
    auto b = make_box<OverAlignedBoxTarget>();
    CHECK((reinterpret_cast<uptr>(b.get()) % 64u) == 0);
    b->lanes[0] = 42.0f;
    CHECK(b->lanes[0] == 42.0f);
}

} // namespace
