#include <loia/macros/test.h>

import loia;
import loia.test;

namespace {

struct RingRelocSentinel {
    using trivially_relocatable_self = RingRelocSentinel;

    static inline int copies = 0;
    static inline int moves = 0;
    static inline int dtors = 0;

    static void reset() {
        copies = 0;
        moves = 0;
        dtors = 0;
    }

    int value = 0;

    explicit RingRelocSentinel(int v = 0) noexcept : value(v) {}

    RingRelocSentinel(const RingRelocSentinel &o) noexcept : value(o.value) { ++copies; }

    RingRelocSentinel &operator=(const RingRelocSentinel &o) noexcept {
        value = o.value;
        ++copies;
        return *this;
    }

    RingRelocSentinel(RingRelocSentinel &&o) noexcept : value(o.value) {
        o.value = -1;
        ++moves;
    }

    RingRelocSentinel &operator=(RingRelocSentinel &&o) noexcept {
        value = o.value;
        o.value = -1;
        ++moves;
        return *this;
    }

    ~RingRelocSentinel() noexcept { ++dtors; }
};

struct RingSelfRef {
    static inline int moves = 0;
    static inline int dtors = 0;

    static void reset() {
        moves = 0;
        dtors = 0;
    }

    int value = 0;
    int *self = nullptr;

    explicit RingSelfRef(int v = 0) noexcept : value(v), self(&value) {}

    RingSelfRef(const RingSelfRef &o) noexcept : value(o.value), self(&value) {}

    RingSelfRef &operator=(const RingSelfRef &o) noexcept {
        value = o.value;
        self = &value;
        return *this;
    }

    RingSelfRef(RingSelfRef &&o) noexcept : value(o.value), self(&value) {
        o.value = -1;
        ++moves;
    }

    RingSelfRef &operator=(RingSelfRef &&o) noexcept {
        value = o.value;
        self = &value;
        o.value = -1;
        ++moves;
        return *this;
    }

    ~RingSelfRef() noexcept {
        CHECK(self == &value);
        ++dtors;
    }

    [[nodiscard]] bool valid() const noexcept { return self == &value; }
};

struct RingConstElem {
    const int x;

    explicit RingConstElem(int v) noexcept : x(v) {}
};

struct RingArcNode {
    static inline int live_count = 0;

    int value = 0;
    loia::Ring<loia::Arc<RingArcNode>> children{};

    explicit RingArcNode(int v) noexcept : value(v) { ++live_count; }

    ~RingArcNode() noexcept { --live_count; }
};

struct alignas(64) RingAligned64 {
    loia::u64 v[8]{};

    explicit RingAligned64(loia::u64 x = 0) noexcept {
        for (int i = 0; i < 8; ++i) v[i] = x + static_cast<loia::u64>(i);
    }
};

// Static checks for Ring traits and constexpr empty construction.
static_assert(loia::TriviallyRelocatable<loia::Ring<int>>);
static_assert(loia::TriviallyRelocatable<loia::Ring<RingRelocSentinel>>);
static_assert(loia::TriviallyRelocatable<loia::Ring<RingSelfRef>>);
static_assert(loia::TriviallyRelocatable<loia::Ring<loia::Box<int>>>);
static_assert(!loia::Copyable<loia::Ring<loia::Box<int>>>);
static_assert(loia::is_copy_constructible_v<loia::Ring<RingConstElem>>);
static_assert(loia::is_copy_assignable_v<loia::Ring<RingConstElem>>);

inline constexpr loia::Ring<int> k_constexpr_empty_ring{};
static_assert(k_constexpr_empty_ring.empty());
static_assert(k_constexpr_empty_ring.size() == 0);
static_assert(k_constexpr_empty_ring.capacity() == 0);

// Static checks for RNG constexpr evaluation.
consteval loia::u64 test_consteval_sm64() {
    loia::SplitMix64 sm(0);
    return sm.next_u64();
}

static_assert(test_consteval_sm64() == 0xe220a8397b1dcdafULL);

consteval loia::u64 test_consteval_xoshiro() {
    loia::Xoshiro256 rng(0);
    return rng.next_u64();
}

static_assert(test_consteval_xoshiro() == 0x99ec5f36cb75f2b4ULL);

consteval loia::u64 test_consteval_xoshiro_jump() {
    loia::Xoshiro256 rng(0);
    rng.jump();
    return rng.next_u64();
}

static_assert(test_consteval_xoshiro_jump() == 0x376215edc846d62cULL);

// Static checks for Limits.
static_assert(loia::Limits<bool>::is_specialized && !loia::Limits<bool>::is_signed && loia::Limits<bool>::is_integer);
static_assert(loia::Limits<bool>::min() == false && loia::Limits<bool>::max() == true);

static_assert(loia::Limits<char8_t>::is_specialized && !loia::Limits<char8_t>::is_signed && loia::Limits<char8_t>::is_integer &&
              loia::Limits<char8_t>::min() == 0 && loia::Limits<char8_t>::max() == static_cast<char8_t>(0xFF));
static_assert(loia::Limits<char16_t>::is_specialized && !loia::Limits<char16_t>::is_signed && loia::Limits<char16_t>::is_integer &&
              loia::Limits<char16_t>::min() == 0 && loia::Limits<char16_t>::max() == static_cast<char16_t>(0xFFFF));
static_assert(loia::Limits<char32_t>::is_specialized && !loia::Limits<char32_t>::is_signed && loia::Limits<char32_t>::is_integer &&
              loia::Limits<char32_t>::min() == 0 && loia::Limits<char32_t>::max() == static_cast<char32_t>(0xFFFFFFFFu));
static_assert(loia::Limits<wchar_t>::is_specialized && loia::Limits<wchar_t>::is_integer &&
              loia::Limits<wchar_t>::min() == static_cast<wchar_t>(__WCHAR_MIN__) &&
              loia::Limits<wchar_t>::max() == static_cast<wchar_t>(__WCHAR_MAX__));

struct UnspecLimitsType {};
template <class T>
concept HasLimitsMin = requires { loia::Limits<T>::min(); };
template <class T>
concept HasLimitsMax = requires { loia::Limits<T>::max(); };
template <class T>
concept HasLimitsLowest = requires { loia::Limits<T>::lowest(); };
template <class T>
concept HasMaxValue = requires { loia::max_value<T>(); };
template <class T>
concept HasLowestValue = requires { loia::lowest_value<T>(); };
template <class T>
concept HasMinValue = requires { loia::min_value<T>(); };
template <class T>
concept HasMinPositive = requires { loia::min_positive<T>(); };
template <class T>
concept CanAbs = requires(T v) { loia::abs(v); };
template <class T>
concept CanApproxEqTwoArg = requires(T a, T b) { loia::approx_eq(a, b); };

static_assert(!loia::Limits<UnspecLimitsType>::is_specialized);
static_assert(!HasLimitsMin<UnspecLimitsType>);
static_assert(!HasLimitsMax<UnspecLimitsType>);
static_assert(!HasLimitsLowest<UnspecLimitsType>);
static_assert(!HasMaxValue<UnspecLimitsType>);
static_assert(!HasLowestValue<UnspecLimitsType>);

static_assert(loia::Limits<loia::i8>::min() == -128 && loia::Limits<loia::i8>::max() == 127 && loia::Limits<loia::i8>::digits == 7);
static_assert(loia::Limits<loia::u8>::min() == 0 && loia::Limits<loia::u8>::max() == 255 && loia::Limits<loia::u8>::digits == 8);
static_assert(loia::Limits<loia::i16>::min() == -32768 && loia::Limits<loia::i16>::max() == 32767 && loia::Limits<loia::i16>::digits == 15);
static_assert(loia::Limits<loia::u16>::min() == 0 && loia::Limits<loia::u16>::max() == 65535 && loia::Limits<loia::u16>::digits == 16);
static_assert(loia::Limits<loia::i32>::min() == (-0x7FFFFFFF - 1) && loia::Limits<loia::i32>::max() == 0x7FFFFFFF);
static_assert(loia::Limits<loia::u32>::min() == 0u && loia::Limits<loia::u32>::max() == 0xFFFFFFFFu);
static_assert(loia::Limits<loia::i64>::min() == (-0x7FFFFFFFFFFFFFFFLL - 1LL) && loia::Limits<loia::i64>::max() == 0x7FFFFFFFFFFFFFFFLL);
static_assert(loia::Limits<loia::u64>::min() == 0ULL && loia::Limits<loia::u64>::max() == 0xFFFFFFFFFFFFFFFFULL);
static_assert(loia::Limits<long>::is_specialized && loia::Limits<long>::is_signed);
static_assert(loia::Limits<unsigned long>::is_specialized && !loia::Limits<unsigned long>::is_signed);
static_assert(loia::Limits<long long>::is_specialized && loia::Limits<long long>::is_signed);
static_assert(loia::Limits<unsigned long long>::is_specialized && !loia::Limits<unsigned long long>::is_signed);
static_assert(loia::Limits<const loia::i32>::max() == 0x7FFFFFFF);
static_assert(loia::max_value<loia::u16>() == 65535 && loia::min_value<loia::i8>() == -128);
static_assert(loia::Limits<loia::f32>::is_iec559 && loia::Limits<loia::f32>::digits == 24);
static_assert(loia::Limits<loia::f64>::is_iec559 && loia::Limits<loia::f64>::digits == 53);
static_assert(loia::Limits<long double>::is_specialized && loia::Limits<long double>::is_iec559 &&
              loia::Limits<long double>::digits == __LDBL_MANT_DIG__);
static_assert(loia::lowest_value<loia::f32>() == -loia::max_value<loia::f32>());
static_assert(loia::lowest_value<loia::f64>() == -loia::max_value<loia::f64>());
static_assert(loia::lowest_value<long double>() == -loia::max_value<long double>());
static_assert(loia::min_positive<loia::f32>() > 0.0f && loia::min_positive<loia::f64>() > 0.0 && loia::min_positive<long double>() > 0.0L);
static_assert(!HasMinValue<loia::f32>);
static_assert(!HasMinValue<loia::f64>);
static_assert(!HasMinValue<long double>);
static_assert(!HasMinPositive<int>);

// Static checks for Math constexpr functions and mixed-precision promotion.
static_assert(loia::abs(-42) == 42 && loia::abs(42) == 42);
static_assert(loia::abs(loia::i8{-5}) == loia::i8{5} && loia::abs(loia::i16{-7}) == loia::i16{7} &&
              loia::abs(loia::i64{-9}) == loia::i64{9});
static_assert(!CanAbs<unsigned int>);
static_assert(loia::abs(-3.5f) == 3.5f && loia::fabs(-2.25) == 2.25);
static_assert(loia::SameAs<decltype(loia::fabs(-3)), loia::f64> && loia::fabs(-3) == 3.0);
static_assert(loia::copysign(5.0, -1.0) == -5.0 && loia::copysign(-5.0f, 1.0f) == 5.0f);
static_assert(loia::SameAs<decltype(loia::copysign(5, -1.0f)), loia::f64> && loia::copysign(5, -1.0f) == -5.0);
static_assert(loia::SameAs<decltype(loia::pow(1.0f, 2)), loia::f64>);
static_assert(loia::SameAs<decltype(loia::sqrt(4)), loia::f64>);
static_assert(loia::SameAs<decltype(loia::atan2(1.0f, 2)), loia::f64>);
static_assert(loia::SameAs<decltype(loia::fma(1.0f, 2, 3.0f)), loia::f64>);
static_assert(loia::SameAs<decltype(loia::fmod(5.5f, 2)), loia::f64>);
static_assert(loia::SameAs<decltype(loia::hypot(3.0f, 4)), loia::f64>);
static_assert(loia::SameAs<decltype(loia::pow(2.0f, 3.0f)), loia::f32> && loia::SameAs<decltype(loia::sqrt(4.0f)), loia::f32>);
static_assert(loia::is_nan(loia::quiet_nan<loia::f64>()) && !loia::is_nan(1.0) && !loia::is_nan(42));
static_assert(loia::is_inf(loia::infinity<loia::f64>()) && loia::is_inf(-loia::infinity<loia::f32>()) && !loia::is_inf(42));
static_assert(loia::is_finite(1.5) && !loia::is_finite(loia::infinity<loia::f64>()) && loia::is_finite(42));
static_assert(loia::signbit(-0.0) && !loia::signbit(0.0) && !loia::signbit(0));
static_assert(loia::lerp(10.0, 20.0, 0.0) == 10.0 && loia::lerp(10.0, 20.0, 1.0) == 20.0 && loia::lerp(10.0, 20.0, 0.25) == 12.5);
static_assert(loia::approx_eq(1.0, 1.0 + 1e-13, 1e-12) && !loia::approx_eq(1.0, 1.0 + 1e-6, 1e-12));
static_assert(!CanApproxEqTwoArg<loia::f64>);
static_assert(!CanApproxEqTwoArg<loia::f32>);

TEST("RingTest/WrapAroundPushPopAndGrow") {
    loia::Ring<int> r;
    CHECK(r.empty());
    CHECK(r.size() == 0u);
    CHECK(r.capacity() == 0u);
    CHECK(!r.get(0).has_value());
    CHECK(!r.try_pop_front().has_value());
    CHECK(!r.try_pop_back().has_value());

    // Fill initial capacity (8), then advance head via pop_front and wrap around.
    for (int i = 0; i < 8; ++i) r.push_back(i);
    CHECK(r.capacity() == 8u);
    CHECK(r.size() == 8u);

    for (int i = 0; i < 5; ++i) {
        auto v = r.try_pop_front();
        REQUIRE(v.has_value());
        CHECK(*v == i);
    }
    CHECK(r.size() == 3u);

    // Push 5 more elements so ring wraps around physical end of buffer.
    for (int i = 8; i < 13; ++i) r.push_back(i);
    CHECK(r.size() == 8u);
    CHECK(r.capacity() == 8u);
    for (loia::usize i = 0; i < r.size(); ++i) {
        CHECK(r[i] == static_cast<int>(i + 5));
    }

    // Trigger reallocation while head is in the middle and ring is wrapped.
    r.push_back(13);
    CHECK(r.capacity() == 16u);
    CHECK(r.size() == 9u);
    r.push_front(4);
    r.emplace_front(3);
    r.emplace_back(14);
    CHECK(r.size() == 12u);
    CHECK(r.front() == 3);
    CHECK(r.back() == 14);
    for (loia::usize i = 0; i < r.size(); ++i) {
        CHECK(r[i] == static_cast<int>(i + 3));
        auto g = r.get(i);
        REQUIRE(g.has_value());
        CHECK(*g == static_cast<int>(i + 3));
    }
    CHECK(!r.get(r.size()).has_value());

    r.pop_front();
    r.pop_back();
    CHECK(r.front() == 4);
    CHECK(r.back() == 13);
    auto popped_b = r.try_pop_back();
    REQUIRE(popped_b.has_value());
    CHECK(*popped_b == 13);
}

TEST("RingTest/RelocationAndDestructorCounts", loia::test::Serial) {
    RingRelocSentinel::reset();
    {
        loia::Ring<RingRelocSentinel> r;
        for (int i = 0; i < 8; ++i) r.emplace_back(i);
        CHECK(r.capacity() == 8u);
        r.pop_front();
        r.pop_front();
        r.emplace_back(8);
        r.emplace_back(9);
        // Wrapped with size == 8, cap == 8. Next push grows to 16 via relocate_n (0 moves/copies).
        const int moves_before = RingRelocSentinel::moves;
        const int copies_before = RingRelocSentinel::copies;
        r.emplace_back(10);
        CHECK(RingRelocSentinel::moves == moves_before);
        CHECK(RingRelocSentinel::copies == copies_before);
        CHECK(r.size() == 9u);
        CHECK(r.capacity() == 16u);
        for (int i = 0; i < 9; ++i) CHECK(r[static_cast<loia::usize>(i)].value == i + 2);
    }
    // 11 emplaced elements total (0..10).
    CHECK(RingRelocSentinel::dtors == 11);

    RingSelfRef::reset();
    {
        loia::Ring<RingSelfRef> r;
        for (int i = 0; i < 4; ++i) r.emplace_back(i);
        r.pop_front();
        r.emplace_back(4);
        // Wrapped with size == 4, cap == 4 -> grow to 8 must move-construct, not memcpy.
        r.emplace_front(0);
        CHECK(RingSelfRef::moves > 0);
        CHECK(r.size() == 5u);
        for (loia::usize i = 0; i < r.size(); ++i) {
            CHECK(r[i].valid());
            CHECK(r[i].value == (i == 0 ? 0 : static_cast<int>(i)));
        }
    }
    CHECK(RingSelfRef::dtors == 6 + RingSelfRef::moves);
}

TEST("RingTest/MoveOnlyBoxAndAliasing") {
    loia::Ring<loia::Box<int>> r;
    for (int i = 0; i < 6; ++i) r.push_back(loia::make_box<int>(i * 10));
    CHECK(*r.try_pop_front().value() == 0);
    CHECK(*r.try_pop_front().value() == 10);
    r.push_front(loia::make_box<int>(10));
    r.push_back(loia::make_box<int>(60));
    r.push_back(loia::make_box<int>(70));
    r.push_back(loia::make_box<int>(80));
    // Trigger grow while wrapped with move-only Box<int>.
    r.push_back(loia::make_box<int>(90));
    CHECK(r.size() == 9u);
    CHECK(*r.front() == 10);
    CHECK(*r.back() == 90);

    // Aliasing during reallocation (push_back(ring.front()) and push_front(ring.back())).
    loia::Ring<loia::String> sr;
    sr.reserve(4);
    sr.emplace_back("a");
    sr.emplace_back("b");
    sr.pop_front();
    sr.emplace_back("c");
    sr.emplace_back("d");
    sr.emplace_back("e");
    REQUIRE(sr.size() == 4u);
    REQUIRE(sr.capacity() == 4u);
    sr.push_back(sr.front()); // grows 4 -> 8 while aliasing front ("b")
    CHECK(sr.size() == 5u);
    CHECK(sr.back().view() == "b");

    while (sr.size() < sr.capacity()) sr.emplace_back("x");
    sr.push_front(sr.back()); // grows 8 -> 16 while aliasing back ("x")
    CHECK(sr.size() == 9u);
    CHECK(sr.front().view() == "x");
}

TEST("RingTest/CopyMoveIteratorsSortAndShrink") {
    loia::Ring<int> r;
    for (int i = 0; i < 8; ++i) r.push_back(i);
    for (int i = 0; i < 5; ++i) r.pop_front();
    for (int i = 0; i < 4; ++i) r.push_back(100 - i);
    // r holds wrapped: [5, 6, 7, 100, 99, 98, 97]
    loia::Ring<int> copy(r);
    CHECK(copy == r);

    loia::Ring<int> moved(loia::move(copy));
    CHECK(copy.empty());
    CHECK(moved == r);

    // Random-access iterator checks including Iterator -> ConstIterator conversion.
    auto it = r.begin();
    loia::Ring<int>::ConstIterator cit = r.cbegin();
    CHECK((it == cit));
    CHECK(r.end() - r.begin() == 7);
    CHECK(cit[3] == 100);
    CHECK(*(it + 4) == 99);
    CHECK(*(4 + it) == 99);
    CHECK((it < r.end()));
    CHECK((r.cend() > cit));

    // Sort directly through wrapped Ring iterators.
    loia::sort(r.begin(), r.end());
    const int expected[] = {5, 6, 7, 97, 98, 99, 100};
    for (loia::usize i = 0; i < r.size(); ++i) {
        CHECK(r[i] == expected[i]);
    }

    r.reserve(32);
    CHECK(r.capacity() == 32u);
    r.shrink_to_fit();
    CHECK(r.capacity() == 8u);
    r.clear();
    CHECK(r.empty());
    r.shrink_to_fit();
    CHECK(r.capacity() == 0u);

    // Copy-constructible non-copy-assignable element.
    loia::Ring<RingConstElem> cr1;
    cr1.emplace_back(1);
    cr1.emplace_back(2);
    loia::Ring<RingConstElem> cr2;
    cr2.emplace_back(9);
    cr2 = cr1;
    CHECK(cr2.size() == 2u);
    CHECK(cr2[0].x == 1);
    CHECK(cr2[1].x == 2);

    // Over-aligned type.
    loia::Ring<RingAligned64> ar;
    for (loia::u64 i = 0; i < 6; ++i) ar.emplace_back(i);
    CHECK(reinterpret_cast<loia::uptr>(&ar[0]) % 64u == 0u);
    CHECK(ar[5].v[3] == 8u);
}

TEST("RingTest/SelfContainedCopyAssignment", loia::test::Serial) {
    RingArcNode::live_count = 0;
    {
        auto root = loia::make_arc<RingArcNode>(1);
        root->children.push_back(loia::make_arc<RingArcNode>(10));
        root->children.push_back(loia::make_arc<RingArcNode>(20));

        loia::Ring<loia::Arc<RingArcNode>> roots;
        roots.push_back(loia::move(root));
        REQUIRE(roots.size() == 1u);
        REQUIRE(roots.capacity() >= 2u);
        REQUIRE(roots.front().use_count() == 1u);

        // roots owns the last Arc to root; assigning roots.front()->children must not UAF.
        roots = roots.front()->children;
        REQUIRE(roots.size() == 2u);
        CHECK(roots[0]->value == 10);
        CHECK(roots[1]->value == 20);
        CHECK(RingArcNode::live_count == 2);

        // Also verify empty child ring assignment when roots owns the last Arc.
        roots = roots.front()->children;
        CHECK(roots.empty());
        CHECK(RingArcNode::live_count == 0);
    }
    CHECK(RingArcNode::live_count == 0);
}

TEST("RngTest/DeterministicVectorsAndUniformity") {
    loia::SplitMix64 sm(0);
    CHECK(sm.next_u64() == 0xe220a8397b1dcdafULL);
    CHECK(sm.next_u64() == 0x6e789e6aa1b965f4ULL);
    CHECK(sm.next_u64() == 0x06c45d188009454fULL);
    CHECK(sm.next_u64() == 0xf88bb8a8724c81ecULL);
    CHECK(loia::SplitMix64(0).next_u32() == static_cast<loia::u32>(0xe220a8397b1dcdafULL >> 32));

    loia::Xoshiro256 rng(0);
    CHECK(rng.next_u64() == 0x99ec5f36cb75f2b4ULL);
    CHECK(rng.next_u64() == 0xbf6e1f784956452aULL);
    CHECK(rng.next_u64() == 0x1a5f849d4933e6e0ULL);
    CHECK(rng.next_u64() == 0x6aa594f1262d2d2cULL);

    loia::Xoshiro256 jumped(0);
    jumped.jump();
    CHECK(jumped.next_u64() == 0x376215edc846d62cULL);
    CHECK(jumped.next_u64() == 0x57c0611de8350ca7ULL);

    // Zero-state guard produces non-zero output.
    loia::Xoshiro256 zero_guarded(0, 0, 0, 0);
    CHECK(zero_guarded.next_u64() != 0ULL);

    // Float range checks.
    loia::Xoshiro256 frng(12345);
    loia::f64 sum = 0.0;
    constexpr int kSamples = 10000;
    for (int i = 0; i < kSamples; ++i) {
        const loia::f64 d = frng.next_f64();
        CHECK(d >= 0.0);
        CHECK(d < 1.0);
        sum += d;

        const loia::f32 f = frng.next_f32();
        CHECK(f >= 0.0f);
        CHECK(f < 1.0f);
    }
    const loia::f64 mean = sum / kSamples;
    CHECK(mean > 0.45);
    CHECK(mean < 0.55);

    // First draw is zero and must be rejected for a non-power-of-two bound.
    loia::SplitMix64 reject_zero(0ULL - 0x9e3779b97f4a7c15ULL);
    CHECK(reject_zero.uniform_u64(10) == 8);
    CHECK(reject_zero.state == 0x9e3779b97f4a7c15ULL);

    // uniform_u64 / uniform_i64 bounds and bucket sanity.
    CHECK(frng.uniform_u64(1) == 0ULL);
    CHECK(frng.uniform_i64(-7, -7) == -7);
    loia::u64 buckets[7]{};
    for (int i = 0; i < 7000; ++i) {
        const loia::u64 v = frng.uniform_u64(7);
        REQUIRE(v < 7ULL);
        ++buckets[v];

        const loia::i64 sv = frng.uniform_i64(-5, 5);
        CHECK(sv >= -5);
        CHECK(sv <= 5);
    }
    for (loia::u64 c : buckets) {
        CHECK(c > 800ULL);
        CHECK(c < 1200ULL);
    }

    // Full i64 range doesn't overflow.
    const loia::i64 full_v = frng.uniform_i64(loia::min_value<loia::i64>(), loia::max_value<loia::i64>());
    loia::ignore = full_v;

    // fill_bytes matches little-endian next_u64() bytes.
    loia::Xoshiro256 brng1(999);
    loia::Xoshiro256 brng2(999);
    loia::u8 buf[13]{};
    brng1.fill_bytes(loia::Span<loia::u8>(buf));
    const loia::u64 w0 = brng2.next_u64();
    const loia::u64 w1 = brng2.next_u64();
    for (int i = 0; i < 8; ++i) CHECK(buf[i] == static_cast<loia::u8>(w0 >> (i * 8)));
    for (int i = 0; i < 5; ++i) CHECK(buf[8 + i] == static_cast<loia::u8>(w1 >> (i * 8)));
}

TEST("RngTest/OsEntropy") {
    loia::u8 empty_buf[1]{};
    CHECK(loia::os_random_bytes(loia::Span<loia::u8>(empty_buf, loia::usize{0})));

    loia::u8 a[32]{};
    loia::u8 b[32]{};
    REQUIRE(loia::os_random_bytes(loia::Span<loia::u8>(a)));
    REQUIRE(loia::os_random_bytes(loia::Span<loia::u8>(b)));
    bool any_nonzero = false;
    bool any_diff = false;
    for (int i = 0; i < 32; ++i) {
        if (a[i] != 0) any_nonzero = true;
        if (a[i] != b[i]) any_diff = true;
    }
    CHECK(any_nonzero);
    CHECK(any_diff);

    auto r1 = loia::Xoshiro256::from_os();
    auto r2 = loia::Xoshiro256::from_os();
    REQUIRE(r1.has_value());
    REQUIRE(r2.has_value());
    CHECK(r1->next_u64() != r2->next_u64());
}

TEST("LimitsAndMathTest/FloatLimitsAndOperations", loia::test::Serial) {
    CHECK(1.0f + loia::epsilon<loia::f32>() != 1.0f);
    CHECK(1.0f + loia::epsilon<loia::f32>() * 0.25f == 1.0f);
    CHECK(1.0 + loia::epsilon<loia::f64>() != 1.0);
    CHECK(1.0 + loia::epsilon<loia::f64>() * 0.25 == 1.0);
    CHECK(1.0L + loia::epsilon<long double>() != 1.0L);
    CHECK(loia::min_positive<loia::f32>() > 0.0f);
    CHECK(loia::min_positive<loia::f64>() > 0.0);
    CHECK(loia::min_positive<long double>() > 0.0L);

    CHECK(loia::is_inf(loia::infinity<loia::f64>()));
    CHECK(loia::is_nan(loia::quiet_nan<loia::f64>()));
    CHECK(loia::infinity<long double>() > loia::max_value<long double>());
    CHECK(loia::quiet_nan<long double>() != loia::quiet_nan<long double>());
    CHECK(!loia::is_finite(loia::infinity<loia::f32>()));
    CHECK(!loia::is_finite(loia::quiet_nan<loia::f32>()));

    CHECK(loia::approx_eq(loia::kTau, 2.0 * loia::kPi, 1e-12));
    CHECK(loia::approx_eq(loia::kHalfPi, 0.5 * loia::kPi, 1e-12));
    CHECK(loia::approx_eq(loia::kInvPi * loia::kPi, 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::kSqrt2 * loia::kSqrt2, 2.0, 1e-12));
    CHECK(loia::approx_eq(loia::log(loia::kE), 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::kTauF, 2.0f * loia::kPiF, 1e-6f));

    CHECK(loia::lround(2.6) == 3L);
    CHECK(loia::lround(-2.6f) == -3L);
    CHECK(loia::lround(3) == 3L);
    CHECK(loia::llround(4.6) == 5LL);
    CHECK(loia::llround(-4.6f) == -5LL);
    CHECK(loia::llround(5) == 5LL);

    CHECK(loia::approx_eq(loia::sqrt(9.0), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::sqrt(16.0f), 4.0f, 1e-6f));
    CHECK(loia::approx_eq(loia::sqrt(4), 2.0, 1e-12));
    CHECK(loia::approx_eq(loia::cbrt(27.0), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::cbrt(-8.0f), -2.0f, 1e-6f));
    CHECK(loia::approx_eq(loia::cbrt(27), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::fma(2.0, 3.0, 4.0), 10.0, 1e-12));
    CHECK(loia::approx_eq(loia::fma(2.0f, 3.0f, 4.0f), 10.0f, 1e-6f));
    CHECK(loia::approx_eq(loia::fma(2.0f, 3, 4), 10.0, 1e-12));
    CHECK(loia::approx_eq(loia::fmod(5.5, 2.0), 1.5, 1e-12));
    CHECK(loia::approx_eq(loia::fmod(5.5f, 2.0f), 1.5f, 1e-6f));
    CHECK(loia::approx_eq(loia::fmod(5.5f, 2), 1.5, 1e-12));
    CHECK(loia::approx_eq(loia::hypot(3.0, 4.0), 5.0, 1e-12));
    CHECK(loia::approx_eq(loia::hypot(5.0f, 12.0f), 13.0f, 1e-6f));
    CHECK(loia::approx_eq(loia::hypot(3.0f, 4), 5.0, 1e-12));

    CHECK(loia::approx_eq(loia::sin(0.0), 0.0, 1e-12));
    CHECK(loia::approx_eq(loia::sin(0), 0.0, 1e-12));
    CHECK(loia::approx_eq(loia::sin(loia::kHalfPi), 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::cos(0.0), 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::cos(0), 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::cos(loia::kPi), -1.0, 1e-12));
    CHECK(loia::approx_eq(loia::tan(loia::kPi * 0.25), 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::tan(0), 0.0, 1e-12));
    CHECK(loia::approx_eq(loia::asin(1.0), loia::kHalfPi, 1e-12));
    CHECK(loia::approx_eq(loia::asin(0), 0.0, 1e-12));
    CHECK(loia::approx_eq(loia::acos(0.0), loia::kHalfPi, 1e-12));
    CHECK(loia::approx_eq(loia::acos(1), 0.0, 1e-12));
    CHECK(loia::approx_eq(loia::atan(1.0), loia::kPi * 0.25, 1e-12));
    CHECK(loia::approx_eq(loia::atan(0), 0.0, 1e-12));
    CHECK(loia::approx_eq(loia::atan2(1.0, -1.0), 0.75 * loia::kPi, 1e-12));
    CHECK(loia::approx_eq(loia::atan2(1.0f, 2), loia::atan2(1.0, 2.0), 1e-12));
    CHECK(loia::approx_eq(loia::sin(loia::kHalfPiF), 1.0f, 1e-6f));
    CHECK(loia::approx_eq(loia::cos(loia::kPiF), -1.0f, 1e-6f));
    CHECK(loia::approx_eq(loia::atan2(0.0f, -1.0f), loia::kPiF, 1e-6f));

    CHECK(loia::approx_eq(loia::exp(0.0), 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::exp(0), 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::exp2(10.0), 1024.0, 1e-12));
    CHECK(loia::approx_eq(loia::exp2(5.0f), 32.0f, 1e-6f));
    CHECK(loia::approx_eq(loia::exp2(3), 8.0, 1e-12));
    CHECK(loia::approx_eq(loia::log2(1024.0), 10.0, 1e-12));
    CHECK(loia::approx_eq(loia::log2(8), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::log10(1000.0), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::log10(100), 2.0, 1e-12));
    CHECK(loia::approx_eq(loia::floor(3), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::ceil(3), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::trunc(3), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::round(3), 3.0, 1e-12));
    CHECK(loia::approx_eq(loia::pow(2.0, 10.0), 1024.0, 1e-12));
    CHECK(loia::approx_eq(loia::pow(3.0f, 3.0f), 27.0f, 1e-6f));
    CHECK(loia::approx_eq(loia::pow(1.0f, 2), 1.0, 1e-12));
    CHECK(loia::approx_eq(loia::pow(2.0f, 3), 8.0, 1e-12));
    CHECK(loia::approx_eq(loia::ldexp(1.5, 3), 12.0, 1e-12));
    CHECK(loia::approx_eq(loia::ldexp(1.5f, 3), 12.0f, 1e-6f));

    int exp_out = 0;
    CHECK(loia::approx_eq(loia::frexp(12.0, &exp_out), 0.75, 1e-12));
    CHECK(exp_out == 4);
    CHECK(loia::approx_eq(loia::frexp(6.0f, &exp_out), 0.75f, 1e-6f));
    CHECK(exp_out == 3);

    CHECK(loia::approx_eq(loia::lerp(1.0f, 5.0f, 0.25f), 2.0f, 1e-6f));
    CHECK(loia::approx_eq(1e9, 1e9 + 1.0, 2.0));
    CHECK(!loia::approx_eq(1e9, 1e9 + 1.0, 0.5));
    CHECK(!loia::approx_eq(loia::quiet_nan<loia::f64>(), loia::quiet_nan<loia::f64>(), 1e-12));
}

} // namespace
