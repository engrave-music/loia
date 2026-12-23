#include <string_view>

#include <loia/macros/test.h>

import loia;
import loia.test;

namespace {

// Sentinel that IS trivially relocatable via intrusive opt-in, tracking copies/moves/dtors.
struct RelocSentinel {
    using trivially_relocatable_self = RelocSentinel;

    static inline int copies = 0;
    static inline int moves = 0;
    static inline int dtors = 0;

    static void reset() {
        copies = 0;
        moves = 0;
        dtors = 0;
    }

    int value = 0;

    explicit RelocSentinel(int v = 0) noexcept : value(v) {}

    RelocSentinel(const RelocSentinel &o) noexcept : value(o.value) { ++copies; }

    RelocSentinel &operator=(const RelocSentinel &o) noexcept {
        value = o.value;
        ++copies;
        return *this;
    }

    RelocSentinel(RelocSentinel &&o) noexcept : value(o.value) {
        o.value = -1;
        ++moves;
    }

    RelocSentinel &operator=(RelocSentinel &&o) noexcept {
        value = o.value;
        o.value = -1;
        ++moves;
        return *this;
    }

    ~RelocSentinel() noexcept { ++dtors; }
};

// Self-referential type that is NOT trivially relocatable (stores pointer to its own member).
struct SelfRef {
    static inline int moves = 0;
    static inline int dtors = 0;

    static void reset() {
        moves = 0;
        dtors = 0;
    }

    int value = 0;
    int *self = nullptr;

    explicit SelfRef(int v = 0) noexcept : value(v), self(&value) {}

    SelfRef(const SelfRef &o) noexcept : value(o.value), self(&value) {}

    SelfRef &operator=(const SelfRef &o) noexcept {
        value = o.value;
        self = &value;
        return *this;
    }

    SelfRef(SelfRef &&o) noexcept : value(o.value), self(&value) {
        o.value = -1;
        ++moves;
    }

    SelfRef &operator=(SelfRef &&o) noexcept {
        value = o.value;
        self = &value;
        o.value = -1;
        ++moves;
        return *this;
    }

    ~SelfRef() noexcept {
        CHECK(self == (&value));
        ++dtors;
    }

    [[nodiscard]] bool valid() const noexcept { return self == &value; }
};

struct alignas(64) Aligned64 {
    loia::u64 data[8]{};

    explicit Aligned64(loia::u64 v = 0) noexcept {
        for (int i = 0; i < 8; ++i) data[i] = v + static_cast<loia::u64>(i);
    }
};

struct NonTrivialCopyItem {
    loia::String label;
    int tag = 0;

    NonTrivialCopyItem(loia::StrView s, int t) : label(s), tag(t) {}
};

// Static layout & relocation trait assertions.
static_assert(sizeof(loia::Vec<int>) == 24);
static_assert(sizeof(loia::Vec<SelfRef>) == 24);
static_assert(sizeof(loia::String) == 24);

static_assert(loia::TriviallyRelocatable<RelocSentinel>);
static_assert(!loia::TriviallyRelocatable<SelfRef>);
static_assert(loia::TriviallyRelocatable<loia::Vec<int>>);
static_assert(loia::TriviallyRelocatable<loia::Vec<SelfRef>>);
static_assert(loia::TriviallyRelocatable<loia::String>);
static_assert(loia::TriviallyRelocatable<loia::SmallVec<int, 4>>);
static_assert(loia::TriviallyRelocatable<loia::SmallVec<loia::String, 4>>);
static_assert(loia::TriviallyRelocatable<loia::SmallVec<RelocSentinel, 4>>);
static_assert(!loia::TriviallyRelocatable<loia::SmallVec<SelfRef, 4>>);
static_assert(loia::TriviallyRelocatable<loia::Vec<loia::Box<int>>>);
static_assert(!loia::Copyable<loia::Vec<loia::Box<int>>>);
static_assert(!loia::Copyable<loia::SmallVec<loia::Box<int>, 4>>);
static_assert(!loia::is_constructible_v<loia::String, loia::nullptr_t>);

// Constexpr empty default construction and destruction (required for <loia/reflect.h> exemplar DTOs),
// plus short-literal constexpr String member defaults.
struct ConstexprDto {
    loia::String s;
    loia::String fmt = "mscz";
    loia::String max_sso = "01234567890123456789012";
    loia::Vec<int> v;
    loia::SmallVec<int, 4> sv;
    loia::Optional<loia::String> o;
};

inline constexpr ConstexprDto k_constexpr_dto_exemplar{};
static_assert(k_constexpr_dto_exemplar.s.empty());
static_assert(!k_constexpr_dto_exemplar.s.is_long());
static_assert(k_constexpr_dto_exemplar.s.size() == 0);
static_assert(k_constexpr_dto_exemplar.fmt == "mscz");
static_assert(!k_constexpr_dto_exemplar.fmt.is_long());
static_assert(k_constexpr_dto_exemplar.fmt.size() == 4);
static_assert(k_constexpr_dto_exemplar.max_sso == "01234567890123456789012");
static_assert(!k_constexpr_dto_exemplar.max_sso.is_long());
static_assert(k_constexpr_dto_exemplar.max_sso.size() == 23);
static_assert(k_constexpr_dto_exemplar.v.empty());
static_assert(k_constexpr_dto_exemplar.v.size() == 0);
static_assert(k_constexpr_dto_exemplar.sv.empty());
static_assert(!k_constexpr_dto_exemplar.sv.is_heap());
static_assert(k_constexpr_dto_exemplar.sv.size() == 0);
static_assert(!k_constexpr_dto_exemplar.o.has_value());

// Ambiguous (count, val) constructors are deleted in favor of Vec::filled / SmallVec::filled / String::repeated.
static_assert(!loia::is_constructible_v<loia::Vec<int>, loia::usize, const int &>);
static_assert(!loia::is_constructible_v<loia::SmallVec<int, 4>, loia::usize, const int &>);
static_assert(!loia::is_constructible_v<loia::String, loia::usize, char>);

template <class T>
concept HasNpos = requires { T::npos; };

static_assert(!HasNpos<loia::String>);

template <class S>
concept HasCountCharAppend = requires(S &s) { s.append(loia::usize(3), 'x'); };

template <class S>
concept HasCountCharAssign = requires(S &s) { s.assign(loia::usize(3), 'x'); };

static_assert(!HasCountCharAppend<loia::String>);
static_assert(!HasCountCharAssign<loia::String>);

// Copy-constructible but non-copy-assignable element type (const member).
struct ConstMemberElem {
    const int x;

    explicit ConstMemberElem(int v) noexcept : x(v) {}
};

static_assert(loia::is_copy_constructible_v<ConstMemberElem>);
static_assert(!loia::is_copy_assignable_v<ConstMemberElem>);
static_assert(loia::is_copy_constructible_v<loia::Vec<ConstMemberElem>>);
static_assert(loia::is_copy_assignable_v<loia::Vec<ConstMemberElem>>);
static_assert(loia::is_copy_constructible_v<loia::SmallVec<ConstMemberElem, 4>>);
static_assert(loia::is_copy_assignable_v<loia::SmallVec<ConstMemberElem, 4>>);

TEST("VecTest/BasicGrowthAndOperations") {
    loia::Vec<int> v;
    CHECK(v.empty());
    CHECK(v.size() == 0u);
    CHECK(v.capacity() == 0u);
    CHECK(!v.get(0).has_value());

    v.push_back(10);
    CHECK(v.size() == 1u);
    CHECK(v.capacity() == 8u); // sizeof(int) <= 8 initial jump to 8
    CHECK(v[0] == 10);
    static_assert(loia::SameAs<decltype(v.get(0)), loia::Optional<int &>>);
    REQUIRE(v.get(0).has_value());
    CHECK(*v.get(0) == 10);
    *v.get(0) = 15;
    CHECK(v[0] == 15);
    *v.get(0) = 10;
    const loia::Vec<int> &cv = v;
    static_assert(loia::SameAs<decltype(cv.get(0)), loia::Optional<const int &>>);
    REQUIRE(cv.get(0).has_value());
    CHECK(*cv.get(0) == 10);
    CHECK(!v.get(1).has_value());
    CHECK(v.span().size() == 1u);
    CHECK(cv.span().size() == 1u);
    loia::Span<int> implicit_sp = v;
    loia::Span<const int> implicit_csp = cv;
    CHECK(implicit_sp[0] == 10);
    CHECK(implicit_csp[0] == 10);

    for (int i = 1; i < 9; ++i) {
        v.push_back(10 + i);
    }
    CHECK(v.size() == 9u);
    CHECK(v.capacity() == 12u); // 1.5x growth: 8 -> 12
    CHECK(v.front() == 10);
    CHECK(v.back() == 18);

    v.pop_back();
    CHECK(v.size() == 8u);
    CHECK(v.back() == 17);

    v.swap_remove(1);
    CHECK(v.size() == 7u);
    CHECK(v[1] == 17);

    v.shrink_to_fit();
    CHECK(v.capacity() == 7u);

    loia::Vec<int> copy = v;
    CHECK(copy == v);
    copy[0] = 999;
    CHECK(copy != v);
    CHECK(v < copy);
    CHECK(copy > v);

    loia::Vec<int> moved = loia::move(copy);
    CHECK(copy.empty());
    CHECK(copy.data() == nullptr);
    CHECK(moved[0] == 999);
}

TEST("VecTest/FactoriesRangesResizeAndEraseInsert") {
    auto v = loia::Vec<int>::of(1, 2, 3, 4);
    CHECK(v.size() == 4u);
    CHECK(v[0] == 1);
    CHECK(v[3] == 4);

    auto empty_vec = loia::Vec<int>::of();
    CHECK(empty_vec.empty());
    auto empty_sv = loia::SmallVec<int, 4>::of();
    CHECK(empty_sv.empty());
    CHECK(!empty_sv.is_heap());

    // Pointer-to-data-member default construction must value-initialize to nullptr (not zero bytes / offset 0).
    struct PtmHost {
        int a;
        int b;
    };

    loia::Vec<int PtmHost::*> ptm_vec(4);
    for (auto pm : ptm_vec) {
        CHECK(pm == nullptr);
    }
    loia::SmallVec<int PtmHost::*, 2> ptm_sv(4);
    for (auto pm : ptm_sv) {
        CHECK(pm == nullptr);
    }

    // Copy-constructible non-copy-assignable elements work in Vec and SmallVec.
    loia::Vec<ConstMemberElem> cm_vec;
    cm_vec.emplace_back(11);
    cm_vec.emplace_back(22);
    loia::Vec<ConstMemberElem> cm_copy = cm_vec;
    loia::Vec<ConstMemberElem> cm_assigned;
    cm_assigned = cm_copy;
    REQUIRE(cm_assigned.size() == 2u);
    CHECK(cm_assigned[0].x == 11);
    CHECK(cm_assigned[1].x == 22);

    loia::SmallVec<ConstMemberElem, 2> cm_sv;
    cm_sv.emplace_back(33);
    cm_sv.emplace_back(44);
    cm_sv.emplace_back(55);
    loia::SmallVec<ConstMemberElem, 2> cm_sv_copy = cm_sv;
    loia::SmallVec<ConstMemberElem, 2> cm_sv_assigned;
    cm_sv_assigned = cm_sv_copy;
    REQUIRE(cm_sv_assigned.size() == 3u);
    CHECK(cm_sv_assigned[0].x == 33);
    CHECK(cm_sv_assigned[2].x == 55);

    auto filled = loia::Vec<int>::filled(3, 7);
    CHECK(filled == loia::Vec<int>::of(7, 7, 7));

    auto sv_filled_empty = loia::SmallVec<int, 4>::filled(0, 9);
    CHECK(sv_filled_empty.empty());
    CHECK(!sv_filled_empty.is_heap());
    auto sv_filled_inline = loia::SmallVec<int, 4>::filled(3, 7);
    CHECK(!sv_filled_inline.is_heap());
    CHECK(sv_filled_inline == (loia::SmallVec<int, 4>::of(7, 7, 7)));
    auto sv_filled_heap = loia::SmallVec<int, 4>::filled(6, 5);
    CHECK(sv_filled_heap.is_heap());
    REQUIRE(sv_filled_heap.size() == 6u);
    CHECK(sv_filled_heap[5] == 5);

    // SmallVec::get returns Optional<T&> / Optional<const T&>, plus span() & implicit Span conversion.
    static_assert(loia::SameAs<decltype(sv_filled_inline.get(0)), loia::Optional<int &>>);
    REQUIRE(sv_filled_inline.get(1).has_value());
    *sv_filled_inline.get(1) = 42;
    CHECK(sv_filled_inline[1] == 42);
    CHECK(!sv_filled_inline.get(3).has_value());
    const auto &csv = sv_filled_inline;
    static_assert(loia::SameAs<decltype(csv.get(0)), loia::Optional<const int &>>);
    CHECK(*csv.get(1) == 42);
    loia::Span<int> sv_sp = sv_filled_inline;
    loia::Span<const int> sv_csp = csv;
    CHECK(sv_filled_inline.span().size() == 3u);
    CHECK(sv_sp[1] == 42);
    CHECK(sv_csp[1] == 42);

    int raw[] = {5, 6, 7};
    auto from_sp = loia::Vec<int>::from_span(loia::Span<const int>(raw));
    CHECK(from_sp == loia::Vec<int>::of(5, 6, 7));

    loia::Vec<int> sized(4);
    CHECK(sized == loia::Vec<int>::of(0, 0, 0, 0));

    v.insert(v.begin() + 2, 99);
    CHECK(v == loia::Vec<int>::of(1, 2, 99, 3, 4));

    auto *after_erase = v.erase(v.begin() + 2);
    CHECK(*after_erase == 3);
    CHECK(v == loia::Vec<int>::of(1, 2, 3, 4));

    v.erase(v.begin() + 1, v.begin() + 3);
    CHECK(v == loia::Vec<int>::of(1, 4));

    v.resize(5, 8);
    CHECK(v == loia::Vec<int>::of(1, 4, 8, 8, 8));

    v.resize_for_overwrite(7);
    v[5] = 11;
    v[6] = 12;
    CHECK(v.size() == 7u);
    CHECK(v[6] == 12);

    v.assign(raw, raw + 3);
    CHECK(v == loia::Vec<int>::of(5, 6, 7));
}

TEST("VecTest/TriviallyRelocatableZeroMoveCtors", loia::test::Serial) {
    RelocSentinel::reset();
    {
        loia::Vec<RelocSentinel> v;
        for (int i = 0; i < 64; ++i) {
            v.emplace_back(i);
        }
        // Multiple reallocations happened (0 -> 8 -> 12 -> 18 -> 27 -> 40 -> 60 -> 90).
        CHECK(RelocSentinel::moves == 0);
        CHECK(RelocSentinel::copies == 0);
        CHECK(RelocSentinel::dtors == 0);

        v.insert(v.begin() + 5, RelocSentinel(999));
        // Only the temporary argument moved into slot; shifting 59 tail elements used memmove (0 moves).
        CHECK(RelocSentinel::moves == 1);
        CHECK(v[5].value == 999);
        CHECK(v[6].value == 5);

        const int moves_before_erase = RelocSentinel::moves;
        v.erase(v.begin() + 5);
        CHECK(RelocSentinel::moves == moves_before_erase);
        CHECK(v[5].value == 5);

        v.erase(v.begin() + 10, v.begin() + 25);
        CHECK(RelocSentinel::moves == moves_before_erase);
        CHECK(v.size() == 49u);

        v.swap_remove(2);
        CHECK(RelocSentinel::moves == moves_before_erase);
        CHECK(v[2].value == 63);
    }
    CHECK(RelocSentinel::dtors == 66); // 64 emplaced + 1 temporary + 1 move-constructed slot
}

TEST("VecTest/SelfRefNonRelocatableInvokesMoveAndDtor", loia::test::Serial) {
    SelfRef::reset();
    {
        loia::Vec<SelfRef> v;
        for (int i = 0; i < 32; ++i) {
            v.emplace_back(i);
        }
        CHECK(SelfRef::moves > 0);
        CHECK(SelfRef::moves == SelfRef::dtors);
        for (int i = 0; i < 32; ++i) {
            CHECK(v[static_cast<loia::usize>(i)].valid());
            CHECK(v[static_cast<loia::usize>(i)].value == i);
        }

        const int moves_before = SelfRef::moves;
        v.erase(v.begin() + 3);
        CHECK(SelfRef::moves > moves_before);
        for (const auto &item : v) {
            CHECK(item.valid());
        }

        v.insert(v.begin() + 1, SelfRef(777));
        CHECK(v[1].value == 777);
        for (const auto &item : v) {
            CHECK(item.valid());
        }
    }
    // Destructor assertions inside ~SelfRef also verified every element's self pointer.
    CHECK(SelfRef::dtors > 32);
}

TEST("VecTest/AliasingSafetyAcrossRealloc") {
    loia::Vec<loia::String> v;
    v.reserve_exact(2);
    v.emplace_back("alpha-long-heap-string-exceeding-23-bytes");
    v.emplace_back("beta");
    // Triggers realloc while referencing v[0].
    v.push_back(v[0]);
    CHECK(v.size() == 3u);
    CHECK(v[0] == "alpha-long-heap-string-exceeding-23-bytes");
    CHECK(v[2] == "alpha-long-heap-string-exceeding-23-bytes");

    // Triggers realloc while emplacing from a view into v[1]'s inline SSO buffer.
    v.shrink_to_fit();
    v.emplace_back(v[1].view());
    CHECK(v[3] == "beta");

    // Triggers realloc on insert referencing v[0].
    v.shrink_to_fit();
    v.insert(v.begin() + 1, v[0]);
    CHECK(v[1] == "alpha-long-heap-string-exceeding-23-bytes");

    // In-place insert (no realloc) referencing shifted tail element.
    v.reserve(v.size() + 4);
    v.insert(v.begin(), v[2]);
    CHECK(v[0] == "beta");

    // Self append_range across realloc.
    v.shrink_to_fit();
    const loia::usize prev_size = v.size();
    v.append_range(v.as_span());
    CHECK(v.size() == prev_size * 2);
    for (loia::usize i = 0; i < prev_size; ++i) {
        CHECK(v[i] == v[i + prev_size]);
    }

    // Self subrange assign.
    v.assign(v.as_span().subspan(1, 2));
    CHECK(v.size() == 2u);
    CHECK(v[0] == "alpha-long-heap-string-exceeding-23-bytes");
    CHECK(v[1] == "alpha-long-heap-string-exceeding-23-bytes");

    // Emplace from member of element inside vector across realloc.
    loia::Vec<NonTrivialCopyItem> items;
    items.reserve_exact(1);
    items.emplace_back("hello-from-element", 1);
    items.emplace_back(items[0].label.view(), 2);
    CHECK(items[1].label == "hello-from-element");
    CHECK(items[1].tag == 2);
}

TEST("VecTest/MoveOnlyAndOverAlignedAndTryReserve") {
    loia::Vec<loia::Box<int>> boxes;
    for (int i = 0; i < 20; ++i) {
        boxes.push_back(loia::make_box<int>(i * 3));
    }
    CHECK(boxes.size() == 20u);
    CHECK(*boxes[19] == 57);
    boxes.insert(boxes.begin(), loia::make_box<int>(999));
    CHECK(*boxes[0] == 999);
    boxes.erase(boxes.begin() + 1);
    CHECK(*boxes[1] == 3);
    boxes.swap_remove(0);
    CHECK(*boxes[0] == 57);

    loia::Vec<Aligned64> aligned;
    for (loia::u64 i = 0; i < 20; ++i) {
        aligned.emplace_back(i);
        CHECK(reinterpret_cast<loia::uptr>(aligned.data()) % 64u == 0u);
    }
    CHECK(aligned[19].data[7] == 26u);

    loia::Vec<int> v;
    CHECK(v.try_reserve(16));
    CHECK(v.capacity() >= 16u);
    CHECK(!v.try_reserve(loia::Vec<int>::max_size() + 1));
    CHECK(!v.try_reserve_exact(loia::Vec<int>::max_size() + 1));
}

TEST("SmallVecTest/InlineToHeapAndShrink") {
    loia::SmallVec<int, 4> sv;
    CHECK(!sv.is_heap());
    CHECK(sv.capacity() == 4u);

    for (int i = 0; i < 4; ++i) {
        sv.push_back(i * 10);
    }
    CHECK(!sv.is_heap());
    CHECK(sv.size() == 4u);

    sv.push_back(40);
    CHECK(sv.is_heap());
    CHECK(sv.size() == 5u);
    CHECK(sv.capacity() >= 6u);
    for (int i = 0; i < 5; ++i) {
        CHECK(sv[static_cast<loia::usize>(i)] == i * 10);
    }

    sv.pop_back();
    sv.pop_back();
    sv.shrink_to_fit();
    CHECK(!sv.is_heap());
    CHECK(sv.capacity() == 4u);
    CHECK(sv.size() == 3u);
    CHECK(sv[2] == 20);
}

TEST("SmallVecTest/RelocAndSelfRefAndAliasingAndSwap", loia::test::Serial) {
    RelocSentinel::reset();
    {
        loia::SmallVec<RelocSentinel, 4> sv;
        for (int i = 0; i < 20; ++i) {
            sv.emplace_back(i);
        }
        CHECK(RelocSentinel::moves == 0);
        sv.erase(sv.begin() + 2);
        CHECK(RelocSentinel::moves == 0);
        sv.swap_remove(0);
        CHECK(RelocSentinel::moves == 0);

        loia::SmallVec<RelocSentinel, 4> moved = loia::move(sv);
        CHECK(RelocSentinel::moves == 0);
        CHECK(!sv.is_heap());
        CHECK(sv.empty());
        CHECK(moved.size() == 18u);
    }

    SelfRef::reset();
    {
        loia::SmallVec<SelfRef, 4> a;
        a.emplace_back(1);
        a.emplace_back(2);
        loia::SmallVec<SelfRef, 4> b = loia::move(a); // inline -> inline move
        CHECK(SelfRef::moves > 0);
        CHECK(a.empty());
        CHECK(b.size() == 2u);
        CHECK(b[0].valid());
        CHECK(b[1].valid());

        for (int i = 3; i <= 10; ++i) {
            b.emplace_back(i); // inline -> heap -> heap grow
        }
        for (const auto &item : b) {
            CHECK(item.valid());
        }

        // Swap heap vs inline.
        a.emplace_back(99);
        loia::swap(a, b);
        CHECK(a.is_heap());
        CHECK(!b.is_heap());
        CHECK(b.size() == 1u);
        CHECK(b[0].value == 99);
        CHECK(b[0].valid());
        CHECK(a.size() == 10u);
        for (const auto &item : a) {
            CHECK(item.valid());
        }
    }

    // Aliasing on inline -> heap spill!
    loia::SmallVec<loia::String, 2> svec;
    svec.emplace_back("inline-string-0-that-exceeds-23-bytes");
    svec.emplace_back("s1");
    svec.push_back(svec[0]); // spills from inline to heap while referencing svec[0]
    CHECK(svec.is_heap());
    CHECK(svec[0] == "inline-string-0-that-exceeds-23-bytes");
    CHECK(svec[2] == "inline-string-0-that-exceeds-23-bytes");

    svec.append_range(svec.as_span());
    CHECK(svec.size() == 6u);
    CHECK(svec[3] == svec[0]);

    // Over-aligned SmallVec.
    loia::SmallVec<Aligned64, 2> aligned;
    aligned.emplace_back(1);
    aligned.emplace_back(2);
    CHECK(reinterpret_cast<loia::uptr>(aligned.data()) % 64u == 0u);
    aligned.emplace_back(3);
    CHECK(aligned.is_heap());
    CHECK(reinterpret_cast<loia::uptr>(aligned.data()) % 64u == 0u);
    CHECK(aligned[2].data[0] == 3u);

    // Move-only SmallVec.
    loia::SmallVec<loia::Box<int>, 2> boxes;
    boxes.push_back(loia::make_box<int>(10));
    boxes.push_back(loia::make_box<int>(20));
    boxes.push_back(loia::make_box<int>(30));
    CHECK(*boxes[2] == 30);
}

TEST("VecTest/RetainAndEraseIf", loia::test::Serial) {
    // Empty and no-match fast path.
    loia::Vec<int> v;
    CHECK(v.erase_if([](int x) { return x > 0; }) == 0u);
    v.retain([](int x) { return x > 0; });
    CHECK(v.empty());

    v = loia::Vec<int>::of(1, 2, 3, 4, 5, 6, 7, 8);
    CHECK(v.erase_if([](int x) { return x > 100; }) == 0u);
    CHECK(v.size() == 8u);

    CHECK(v.erase_if([](int x) { return (x & 1) == 0; }) == 4u);
    CHECK(v == loia::Vec<int>::of(1, 3, 5, 7));

    v.retain([](int x) { return x >= 3 && x <= 5; });
    CHECK(v == loia::Vec<int>::of(3, 5));

    v.retain([](int) { return false; });
    CHECK(v.empty());

    // Non-trivially-copyable RelocSentinel uses C++23 lifetime-preserving move-assignment (zero copies).
    RelocSentinel::reset();
    {
        loia::Vec<RelocSentinel> rv;
        for (int i = 0; i < 10; ++i) rv.emplace_back(i);
        CHECK(rv.erase_if([](const RelocSentinel &r) { return r.value % 3 == 0; }) == 4u); // 0, 3, 6, 9
        CHECK(RelocSentinel::copies == 0);
        CHECK(RelocSentinel::dtors == 4);
        REQUIRE(rv.size() == 6u);
        CHECK(rv[0].value == 1);
        CHECK(rv[5].value == 8);

        rv.retain([](const RelocSentinel &r) { return r.value > 5; }); // keeps 7, 8
        CHECK(RelocSentinel::copies == 0);
        CHECK(RelocSentinel::dtors == 8);
        REQUIRE(rv.size() == 2u);
        CHECK(rv[0].value == 7);
        CHECK(rv[1].value == 8);
    }
    CHECK(RelocSentinel::dtors == 10);

    // Move-only Box<int> works cleanly for both erase_if and retain.
    loia::Vec<loia::Box<int>> boxes;
    for (int i = 0; i < 6; ++i) boxes.push_back(loia::make_box<int>(i));
    CHECK(boxes.erase_if([](const loia::Box<int> &b) { return *b < 2 || *b == 4; }) == 3u);
    REQUIRE(boxes.size() == 3u);
    CHECK(*boxes[0] == 2);
    CHECK(*boxes[1] == 3);
    CHECK(*boxes[2] == 5);
    boxes.retain([](const loia::Box<int> &b) { return *b != 3; });
    REQUIRE(boxes.size() == 2u);
    CHECK(*boxes[0] == 2);
    CHECK(*boxes[1] == 5);

    // Non-trivially-copyable, non-move-assignable type uses placement move-construct + destroy_at.
    struct MoveOnlyConstMember {
        const int x;

        explicit MoveOnlyConstMember(int v) noexcept : x(v) {}

        MoveOnlyConstMember(MoveOnlyConstMember &&o) noexcept : x(o.x) {}

        MoveOnlyConstMember &operator=(MoveOnlyConstMember &&) = delete;

        ~MoveOnlyConstMember() noexcept {}
    };

    static_assert(!loia::is_trivially_copyable_v<MoveOnlyConstMember>);
    static_assert(!loia::is_move_assignable_v<MoveOnlyConstMember>);
    loia::Vec<MoveOnlyConstMember> moc;
    for (int i = 0; i < 5; ++i) moc.emplace_back(i);
    CHECK(moc.erase_if([](const MoveOnlyConstMember &m) { return (m.x & 1) == 0; }) == 3u);
    REQUIRE(moc.size() == 2u);
    CHECK(moc[0].x == 1);
    CHECK(moc[1].x == 3);

    // Non-trivially-relocatable SelfRef uses move-assign + destroy tail and preserves self pointers.
    SelfRef::reset();
    {
        loia::Vec<SelfRef> sr;
        for (int i = 0; i < 8; ++i) sr.emplace_back(i);
        const int moves_before = SelfRef::moves;
        CHECK(sr.erase_if([](const SelfRef &s) { return s.value % 2 == 1; }) == 4u);
        CHECK(SelfRef::moves > moves_before);
        REQUIRE(sr.size() == 4u);
        for (loia::usize i = 0; i < sr.size(); ++i) {
            CHECK(sr[i].valid());
            CHECK(sr[i].value == static_cast<int>(i * 2));
        }
        sr.retain([](const SelfRef &s) { return s.value == 0 || s.value == 6; });
        REQUIRE(sr.size() == 2u);
        CHECK(sr[0].valid());
        CHECK(sr[1].valid());
        CHECK(sr[0].value == 0);
        CHECK(sr[1].value == 6);
    }
}

TEST("SmallVecTest/RetainAndEraseIf", loia::test::Serial) {
    // Inline storage.
    loia::SmallVec<int, 4> sv = loia::SmallVec<int, 4>::of(10, 20, 30, 40);
    REQUIRE(!sv.is_heap());
    CHECK(sv.erase_if([](int x) { return x == 20 || x == 40; }) == 2u);
    CHECK(sv == (loia::SmallVec<int, 4>::of(10, 30)));
    sv.retain([](int x) { return x == 30; });
    CHECK(sv == (loia::SmallVec<int, 4>::of(30)));

    // Heap storage with non-trivially-copyable RelocSentinel (zero copies, exact dtors).
    RelocSentinel::reset();
    {
        loia::SmallVec<RelocSentinel, 2> rsv;
        for (int i = 0; i < 8; ++i) rsv.emplace_back(i);
        REQUIRE(rsv.is_heap());
        CHECK(rsv.erase_if([](const RelocSentinel &r) { return r.value % 2 == 0; }) == 4u);
        CHECK(RelocSentinel::copies == 0);
        CHECK(RelocSentinel::dtors == 4);
        REQUIRE(rsv.size() == 4u);
        CHECK(rsv[0].value == 1);
        CHECK(rsv[3].value == 7);

        rsv.retain([](const RelocSentinel &r) { return r.value >= 5; });
        CHECK(RelocSentinel::copies == 0);
        CHECK(RelocSentinel::dtors == 6);
        REQUIRE(rsv.size() == 2u);
        CHECK(rsv[0].value == 5);
        CHECK(rsv[1].value == 7);
    }
    CHECK(RelocSentinel::dtors == 8);

    // Move-only Box<int> across heap storage.
    loia::SmallVec<loia::Box<int>, 2> sboxes;
    for (int i = 0; i < 5; ++i) sboxes.push_back(loia::make_box<int>(i));
    CHECK(sboxes.erase_if([](const loia::Box<int> &b) { return *b % 2 == 0; }) == 3u);
    REQUIRE(sboxes.size() == 2u);
    CHECK(*sboxes[0] == 1);
    CHECK(*sboxes[1] == 3);
    sboxes.retain([](const loia::Box<int> &b) { return *b == 3; });
    REQUIRE(sboxes.size() == 1u);
    CHECK(*sboxes[0] == 3);

    // Non-trivially-relocatable SelfRef (inline and heap).
    SelfRef::reset();
    {
        loia::SmallVec<SelfRef, 3> sr;
        for (int i = 0; i < 6; ++i) sr.emplace_back(i);
        REQUIRE(sr.is_heap());
        CHECK(sr.erase_if([](const SelfRef &s) { return s.value < 2 || s.value == 4; }) == 3u);
        REQUIRE(sr.size() == 3u);
        CHECK(sr[0].value == 2);
        CHECK(sr[1].value == 3);
        CHECK(sr[2].value == 5);
        for (const auto &item : sr) CHECK(item.valid());
    }
}

TEST("StringTest/SsoBoundariesAndNullTermination") {
    loia::String empty;
    CHECK(empty.empty());
    CHECK(empty.size() == 0u);
    CHECK(empty.length() == 0u);
    CHECK(empty.capacity() == 23u);
    CHECK(empty.c_str()[0] == '\0');

    const loia::usize lens[] = {0, 1, 2, 15, 22, 23, 24, 25, 31, 32, 33, 64, 1000};
    for (loia::usize len : lens) {
        loia::String expected = loia::String::repeated('a', len);
        for (loia::usize i = 0; i < len; ++i) {
            expected[i] = static_cast<char>('a' + (i % 26));
        }

        loia::String s(expected.data(), expected.size());
        CHECK(s.size() == len);
        CHECK(s.c_str()[len] == '\0');
        CHECK(s == expected);
        if (len <= 23) {
            CHECK(s.capacity() == 23u);
        } else {
            CHECK(s.capacity() >= 32u);
        }

        // Incremental push_back crossing SSO boundary at 23 -> 24.
        loia::String inc;
        for (char c : expected) {
            inc.push_back(c);
        }
        CHECK(inc.size() == len);
        CHECK(inc.c_str()[len] == '\0');
        CHECK(inc == s);

        // Copy & move preserve exact contents.
        loia::String cp = s;
        CHECK(cp == s);
        loia::String mv = loia::move(cp);
        CHECK(cp.empty());
        CHECK(cp.c_str()[0] == '\0');
        CHECK(mv == s);
        CHECK(mv.c_str()[len] == '\0');
    }

    // Shrink back from heap to SSO, plus String::repeated for 0, SSO, and heap counts.
    CHECK(loia::String::repeated('x', 0) == "");
    CHECK(loia::String::repeated('x', 0).capacity() == 23u);
    loia::String s = loia::String::repeated('x', 100);
    CHECK(s.capacity() >= 100u);
    s.resize(23);
    s.shrink_to_fit();
    CHECK(s.size() == 23u);
    CHECK(s.capacity() == 23u);
    CHECK(s.c_str()[23] == '\0');
    CHECK(s == loia::String::repeated('x', 23));
}

TEST("StringTest/AliasingAppendAssignAndOperators") {
    // Self-append inside SSO.
    loia::String s = "abc";
    s.append(s);
    CHECK(s == "abcabc");
    CHECK(s.capacity() == 23u);

    // Self-append crossing SSO -> heap boundary.
    s = "0123456789012345"; // 16 chars
    s.append(s);            // 32 chars -> heap
    CHECK(s == "01234567890123450123456789012345");
    CHECK(s.size() == 32u);
    CHECK(s.c_str()[32] == '\0');

    // Self-append substring on heap forcing reallocation.
    s.append(s.view().substr(5, 20));
    CHECK(s == "0123456789012345012345678901234556789012345012345678");

    // Self-assignment.
    auto &self_ref = s;
    s = self_ref;
    CHECK(s.size() == 52u);

    // Overlapping assign from own substring.
    s.assign(s.view().substr(2, 6));
    CHECK(s == "234567");

    // Concatenation operators.
    loia::String a = "hello";
    loia::StrView sep = ", ";
    loia::String b = "world";
    CHECK(a + sep + b + '!' == "hello, world!");
    CHECK('[' + a + ']' == "[hello]");
    CHECK(sep + b == ", world");
    CHECK("pre:" + a == "pre:hello");
    CHECK(a + ":post" == "hello:post");
    CHECK(a + b == "helloworld");

    // Heterogeneous comparisons with StrView, const char*, std::string_view.
    CHECK(a == "hello");
    CHECK("hello" == a);
    CHECK(a == loia::StrView("hello"));
    CHECK(loia::StrView("hello") == a);
    CHECK(a == std::string_view("hello"));
    CHECK(a != "world");
    CHECK(a < "world");
    CHECK("world" > a);
    CHECK(a <= loia::StrView("hello"));
    CHECK(loia::StrView("hello") >= a);
}

TEST("StringTest/SearchSubstrHashAndResize") {
    loia::String s = "engrave::loia::String";
    CHECK(s.starts_with("engrave"));
    CHECK(s.starts_with('e'));
    CHECK(s.ends_with("String"));
    CHECK(s.ends_with('g'));
    CHECK(s.contains("loia"));
    CHECK(s.contains(':'));
    static_assert(loia::SameAs<decltype(s.find("loia")), loia::Optional<loia::usize>>);
    static_assert(loia::SameAs<decltype(s.rfind(':')), loia::Optional<loia::usize>>);
    CHECK(s.find("loia") == 9u);
    CHECK(s.find("missing") == loia::nullopt);
    CHECK(s.rfind(':') == 14u);
    CHECK(s.rfind(':', 10) == 8u);
    CHECK(s.rfind("::", 7) == 7u);
    CHECK(s.rfind("::", 6) == loia::nullopt);
    CHECK(s.find_first_of(":S") == 7u);
    CHECK(s.find_last_of(":S") == 15u);
    CHECK(s.find_last_of(":S", 14) == 14u);
    CHECK(s.find_first_not_of("engrav") == 7u);
    CHECK(s.find_last_not_of("gni") == 17u);
    CHECK(s.substr(9, 4) == "loia");
    CHECK(s.substr(9) == "loia::String");
    CHECK(s.substr(9, 999) == "loia::String");
    CHECK(s.substr(s.size()) == "");
    CHECK(s.hash() == s.view().hash());
    CHECK(loia::String("foobar").hash() == 0x85944171f73967e8ULL);

    // Implicit operator StrView and span() accessors.
    loia::StrView implicit_sv = s;
    CHECK(implicit_sv == "engrave::loia::String");
    CHECK(s.span().size() == s.size());
    const loia::String &cs = s;
    CHECK(cs.span().size() == s.size());

    s.pop_back();
    CHECK(s.back() == 'n');
    CHECK(s.front() == 'e');

    s.resize_for_overwrite(4);
    s[0] = 't';
    s[1] = 'e';
    s[2] = 's';
    s[3] = 't';
    CHECK(s == "test");
    CHECK(s.c_str()[4] == '\0');

    loia::String zero = loia::String::repeated('\0', 5);
    CHECK(zero.size() == 5u);
    zero[2] = 'z';
    CHECK(zero.find('z') == 2u);
    CHECK(zero.get(2) == 'z');
    CHECK(zero.get(5) == loia::nullopt);

    // append_repeated & assign_repeated across SSO and heap boundaries.
    loia::String rep = "hi";
    rep.append_repeated('!', 0);
    CHECK(rep == "hi");
    rep.append_repeated('!', 3);
    CHECK(rep == "hi!!!");
    rep.append_repeated('a', 30);
    CHECK(rep.size() == 35u);
    CHECK(rep.starts_with("hi!!!"));
    CHECK(rep.ends_with("aaaaa"));
    rep.assign_repeated('z', 4);
    CHECK(rep == "zzzz");
    rep.assign_repeated('q', 0);
    CHECK(rep.empty());
    rep.assign_repeated('m', 40);
    CHECK(rep.size() == 40u);
    CHECK(rep.get(0) == 'm');
    CHECK(rep.get(39) == 'm');
    CHECK(!rep.get(40).has_value());
}

TEST("StringTest/NulInclusiveSelfAliasing") {
    // 23-byte SSO: assign(data, size + 1) must grow to heap without corrupting tag byte.
    loia::String sso = "01234567890123456789012";
    REQUIRE(sso.size() == 23u);
    REQUIRE(sso.capacity() == 23u);
    sso.assign(sso.data(), sso.size() + 1);
    CHECK(sso.size() == 24u);
    CHECK(sso.capacity() >= 32u);
    CHECK(sso.view().substr(0, 23) == "01234567890123456789012");
    CHECK(sso[23] == '\0');
    CHECK(sso.c_str()[24] == '\0');

    // 23-byte SSO: append(data, size + 1) must preserve NUL and overlap safely.
    loia::String sso2 = "01234567890123456789012";
    REQUIRE(sso2.size() == 23u);
    REQUIRE(sso2.capacity() == 23u);
    sso2.append(sso2.data(), sso2.size() + 1);
    CHECK(sso2.size() == 47u);
    CHECK(sso2.view().substr(0, 23) == "01234567890123456789012");
    CHECK(sso2.view().substr(23, 23) == "01234567890123456789012");
    CHECK(sso2[46] == '\0');
    CHECK(sso2.c_str()[47] == '\0');

    // Full heap string (size == capacity): assign and append including trailing NUL.
    loia::String heap = loia::String::repeated('a', 32);
    REQUIRE(heap.size() == 32u);
    REQUIRE(heap.capacity() == 32u);
    heap.assign(heap.data(), heap.size() + 1);
    CHECK(heap.size() == 33u);
    CHECK(heap.view().substr(0, 32) == loia::String::repeated('a', 32));
    CHECK(heap[32] == '\0');
    CHECK(heap.c_str()[33] == '\0');

    loia::String heap2 = loia::String::repeated('b', 32);
    REQUIRE(heap2.size() == 32u);
    REQUIRE(heap2.capacity() == 32u);
    heap2.append(heap2.data(), heap2.size() + 1);
    CHECK(heap2.size() == 65u);
    CHECK(heap2.view().substr(0, 32) == loia::String::repeated('b', 32));
    CHECK(heap2.view().substr(32, 32) == loia::String::repeated('b', 32));
    CHECK(heap2[64] == '\0');
    CHECK(heap2.c_str()[65] == '\0');

    // Pointer right at the NUL terminator byte (empty, SSO, heap).
    loia::String empty;
    empty.append(empty.c_str(), 1);
    CHECK(empty.size() == 1u);
    CHECK(empty[0] == '\0');
    empty.assign(empty.c_str() + empty.size(), 1);
    CHECK(empty.size() == 1u);
    CHECK(empty[0] == '\0');

    loia::String sso3 = "01234567890123456789012";
    sso3.assign(sso3.data() + 1, 23);
    CHECK(sso3.size() == 23u);
    CHECK(sso3.view().substr(0, 22) == "1234567890123456789012");
    CHECK(sso3[22] == '\0');
    CHECK(sso3.c_str()[23] == '\0');
}

TEST("SmallVecTest/HeapToInlineToReEmplaceCycle", loia::test::Serial) {
    // Trivial type cycle.
    loia::SmallVec<int, 4> sv;
    for (int i = 0; i < 10; ++i) sv.push_back(i);
    REQUIRE(sv.is_heap());
    sv.erase(sv.begin() + 3, sv.end());
    sv.shrink_to_fit();
    REQUIRE(!sv.is_heap());
    CHECK(sv.size() == 3u);
    sv.emplace_back(30);
    CHECK(!sv.is_heap());
    CHECK(sv[3] == 30);
    sv.emplace_back(40);
    CHECK(sv.is_heap());
    CHECK(sv.size() == 5u);
    CHECK(sv[4] == 40);

    // Non-trivial String + SelfRef cycle, including move-assign heap <- inline -> re-emplace.
    loia::SmallVec<loia::String, 2> svec;
    svec.emplace_back("long-heap-string-exceeding-23-bytes-0");
    svec.emplace_back("long-heap-string-exceeding-23-bytes-1");
    svec.emplace_back("long-heap-string-exceeding-23-bytes-2");
    REQUIRE(svec.is_heap());
    svec.pop_back();
    svec.pop_back();
    svec.shrink_to_fit();
    REQUIRE(!svec.is_heap());
    svec.emplace_back("re-emplaced-inline");
    CHECK(!svec.is_heap());
    CHECK(svec[1] == "re-emplaced-inline");
    svec.emplace_back("spilled-again");
    CHECK(svec.is_heap());

    loia::SmallVec<loia::String, 2> inline_src;
    inline_src.emplace_back("inline-only");
    svec = loia::move(inline_src);
    REQUIRE(!svec.is_heap());
    CHECK(svec.size() == 1u);
    svec.emplace_back("second-inline");
    CHECK(svec[0] == "inline-only");
    CHECK(svec[1] == "second-inline");

    SelfRef::reset();
    {
        loia::SmallVec<SelfRef, 2> sr;
        sr.emplace_back(1);
        sr.emplace_back(2);
        sr.emplace_back(3);
        REQUIRE(sr.is_heap());
        sr.pop_back();
        sr.pop_back();
        sr.shrink_to_fit();
        REQUIRE(!sr.is_heap());
        CHECK(sr[0].valid());
        sr.emplace_back(22);
        CHECK(!sr.is_heap());
        CHECK(sr[0].valid());
        CHECK(sr[1].valid());
        sr.emplace_back(33);
        CHECK(sr.is_heap());
        for (const auto &item : sr) CHECK(item.valid());
    }
}

struct SelfContainNode {
    static inline int live = 0;

    int id = 0;
    loia::SmallVec<loia::Box<SelfContainNode>, 2> kids;

    explicit SelfContainNode(int i) noexcept : id(i) { ++live; }

    SelfContainNode(SelfContainNode &&o) noexcept : id(o.id), kids(loia::move(o.kids)) { ++live; }

    SelfContainNode &operator=(SelfContainNode &&o) noexcept {
        if (this != &o) {
            id = o.id;
            kids = loia::move(o.kids);
        }
        return *this;
    }

    ~SelfContainNode() noexcept { --live; }
};

struct NonRelocNode;

struct NonRelocEdge {
    loia::Box<NonRelocNode> child;
    int tag = 0;
    int *self = nullptr;

    NonRelocEdge(loia::Box<NonRelocNode> c, int t) noexcept;
    NonRelocEdge(NonRelocEdge &&o) noexcept;
    NonRelocEdge &operator=(NonRelocEdge &&o) noexcept;
    ~NonRelocEdge() noexcept;

    [[nodiscard]] bool valid() const noexcept { return self == &tag; }
};

struct NonRelocNode {
    loia::SmallVec<NonRelocEdge, 2> edges;
};

NonRelocEdge::NonRelocEdge(loia::Box<NonRelocNode> c, int t) noexcept : child(loia::move(c)), tag(t), self(&tag) {}

NonRelocEdge::NonRelocEdge(NonRelocEdge &&o) noexcept : child(loia::move(o.child)), tag(o.tag), self(&tag) { o.tag = -1; }

NonRelocEdge &NonRelocEdge::operator=(NonRelocEdge &&o) noexcept {
    child = loia::move(o.child);
    tag = o.tag;
    self = &tag;
    o.tag = -1;
    return *this;
}

NonRelocEdge::~NonRelocEdge() noexcept { CHECK(self == (&tag)); }

static_assert(!loia::TriviallyRelocatable<NonRelocEdge>);

TEST("SmallVecTest/SelfContainmentMoveAssignAllStorageCombinations", loia::test::Serial) {
    auto make_tree = [](int root_id, int root_kids, int child0_kids) {
        SelfContainNode root(root_id);
        for (int i = 0; i < root_kids; ++i) {
            auto child = loia::make_box<SelfContainNode>(root_id * 10 + i + 1);
            if (i == 0) {
                for (int j = 0; j < child0_kids; ++j) {
                    child->kids.push_back(loia::make_box<SelfContainNode>(100 + j));
                }
            }
            root.kids.push_back(loia::move(child));
        }
        return root;
    };

    // 1. Heap root <- Heap child (enclosing SelfContainNode move-assign).
    SelfContainNode::live = 0;
    {
        SelfContainNode root = make_tree(1, 3, 3);
        REQUIRE(root.kids.is_heap());
        REQUIRE(root.kids[0]->kids.is_heap());
        REQUIRE(SelfContainNode::live == 7);

        root = loia::move(*root.kids[0]);
        CHECK(root.id == 11);
        CHECK(root.kids.is_heap());
        REQUIRE(root.kids.size() == 3u);
        CHECK(root.kids[0]->id == 100);
        CHECK(root.kids[1]->id == 101);
        CHECK(root.kids[2]->id == 102);
        CHECK(SelfContainNode::live == 4);
    }
    CHECK(SelfContainNode::live == 0);

    // 2. Heap root <- Inline child (other lives inside root's heap buffer via Box<SelfContainNode>).
    {
        SelfContainNode root = make_tree(2, 3, 2);
        REQUIRE(root.kids.is_heap());
        REQUIRE(!root.kids[0]->kids.is_heap());
        REQUIRE(SelfContainNode::live == 6);

        root = loia::move(*root.kids[0]);
        CHECK(root.id == 21);
        CHECK(!root.kids.is_heap());
        REQUIRE(root.kids.size() == 2u);
        CHECK(root.kids[0]->id == 100);
        CHECK(root.kids[1]->id == 101);
        CHECK(SelfContainNode::live == 3);
    }
    CHECK(SelfContainNode::live == 0);

    // 3. Inline root <- Heap child.
    {
        SelfContainNode root = make_tree(3, 2, 3);
        REQUIRE(!root.kids.is_heap());
        REQUIRE(root.kids[0]->kids.is_heap());
        REQUIRE(SelfContainNode::live == 6);

        root = loia::move(*root.kids[0]);
        CHECK(root.id == 31);
        CHECK(root.kids.is_heap());
        REQUIRE(root.kids.size() == 3u);
        CHECK(root.kids[0]->id == 100);
        CHECK(root.kids[2]->id == 102);
        CHECK(SelfContainNode::live == 4);
    }
    CHECK(SelfContainNode::live == 0);

    // 4. Inline root <- Inline child (destroying root's inline Box frees child!).
    {
        SelfContainNode root = make_tree(4, 2, 2);
        REQUIRE(!root.kids.is_heap());
        REQUIRE(!root.kids[0]->kids.is_heap());
        REQUIRE(SelfContainNode::live == 5);

        root = loia::move(*root.kids[0]);
        CHECK(root.id == 41);
        CHECK(!root.kids.is_heap());
        REQUIRE(root.kids.size() == 2u);
        CHECK(root.kids[0]->id == 100);
        CHECK(root.kids[1]->id == 101);
        CHECK(SelfContainNode::live == 3);
    }
    CHECK(SelfContainNode::live == 0);

    // 5. Heap root <- Empty inline child, and Inline root <- Empty inline child.
    {
        SelfContainNode root_h = make_tree(5, 3, 0);
        REQUIRE(root_h.kids.is_heap());
        root_h = loia::move(*root_h.kids[0]);
        CHECK(root_h.id == 51);
        CHECK(!root_h.kids.is_heap());
        CHECK(root_h.kids.empty());
        CHECK(SelfContainNode::live == 1);

        SelfContainNode root_i = make_tree(6, 1, 0);
        REQUIRE(!root_i.kids.is_heap());
        root_i = loia::move(*root_i.kids[0]);
        CHECK(root_i.id == 61);
        CHECK(!root_i.kids.is_heap());
        CHECK(root_i.kids.empty());
        CHECK(SelfContainNode::live == 2);
    }
    CHECK(SelfContainNode::live == 0);

    // 6. Non-trivially-relocatable element type (uses move+dtor relocation path) for heap<-inline and inline<-inline.
    // Heap <- Inline with non-trivially-relocatable edges.
    {
        NonRelocNode root;
        for (int i = 0; i < 3; ++i) {
            auto c = loia::make_box<NonRelocNode>();
            if (i == 0) {
                c->edges.emplace_back(loia::make_box<NonRelocNode>(), 77);
            }
            root.edges.emplace_back(loia::move(c), i);
        }
        REQUIRE(root.edges.is_heap());
        REQUIRE(!root.edges[0].child->edges.is_heap());
        root.edges = loia::move(root.edges[0].child->edges);
        CHECK(!root.edges.is_heap());
        REQUIRE(root.edges.size() == 1u);
        CHECK(root.edges[0].tag == 77);
        CHECK(root.edges[0].valid());
    }

    // Inline <- Inline with non-trivially-relocatable edges.
    {
        NonRelocNode root;
        auto c = loia::make_box<NonRelocNode>();
        c->edges.emplace_back(loia::make_box<NonRelocNode>(), 88);
        c->edges.emplace_back(loia::make_box<NonRelocNode>(), 99);
        root.edges.emplace_back(loia::move(c), 1);
        REQUIRE(!root.edges.is_heap());
        REQUIRE(!root.edges[0].child->edges.is_heap());
        root.edges = loia::move(root.edges[0].child->edges);
        CHECK(!root.edges.is_heap());
        REQUIRE(root.edges.size() == 2u);
        CHECK(root.edges[0].tag == 88);
        CHECK(root.edges[1].tag == 99);
        CHECK(root.edges[0].valid());
        CHECK(root.edges[1].valid());
    }
}

TEST("ContainersSwapTest/QualifiedAndAdlSwapUseSpecializedOverloads", loia::test::Serial) {
    // Vec: qualified loia::swap exchanges backing pointers with 0 element moves.
    loia::Vec<int> v1 = loia::Vec<int>::of(1, 2, 3);
    loia::Vec<int> v2 = loia::Vec<int>::of(4, 5);
    const int *p1 = v1.data();
    const int *p2 = v2.data();
    loia::swap(v1, v2);
    CHECK(v1.data() == p2);
    CHECK(v2.data() == p1);

    // String: qualified loia::swap exchanges heap pointers directly.
    loia::String s1("long-heap-string-alpha-exceeding-23-bytes");
    loia::String s2("long-heap-string-beta-exceeding-23-bytes");
    const char *sp1 = s1.data();
    const char *sp2 = s2.data();
    loia::swap(s1, s2);
    CHECK(s1.data() == sp2);
    CHECK(s2.data() == sp1);

    // SmallVec: qualified loia::swap on heap buffers exchanges pointers with 0 element moves.
    RelocSentinel::reset();
    {
        loia::SmallVec<RelocSentinel, 2> sv1;
        loia::SmallVec<RelocSentinel, 2> sv2;
        for (int i = 0; i < 4; ++i) sv1.emplace_back(i);
        for (int i = 10; i < 15; ++i) sv2.emplace_back(i);
        REQUIRE(sv1.is_heap());
        REQUIRE(sv2.is_heap());
        const RelocSentinel *svp1 = sv1.data();
        const RelocSentinel *svp2 = sv2.data();
        loia::swap(sv1, sv2);
        CHECK(sv1.data() == svp2);
        CHECK(sv2.data() == svp1);
        CHECK(RelocSentinel::moves == 0);
    }
}

#if defined(__cpp_exceptions)

struct ThrowErr {};

struct ThrowCopyNothrowMove {
    static inline int live = 0;
    static inline int copy_countdown = -1;
    static inline int default_countdown = -1;

    static void reset(int copy_cd = -1, int default_cd = -1) {
        live = 0;
        copy_countdown = copy_cd;
        default_countdown = default_cd;
    }

    int value = 0;

    ThrowCopyNothrowMove() : value(0) {
        if (default_countdown == 0) throw ThrowErr{};
        if (default_countdown > 0) --default_countdown;
        ++live;
    }

    explicit ThrowCopyNothrowMove(int v) noexcept : value(v) { ++live; }

    ThrowCopyNothrowMove(const ThrowCopyNothrowMove &o) : value(o.value) {
        if (copy_countdown == 0) throw ThrowErr{};
        if (copy_countdown > 0) --copy_countdown;
        ++live;
    }

    ThrowCopyNothrowMove &operator=(const ThrowCopyNothrowMove &o) {
        if (copy_countdown == 0) throw ThrowErr{};
        if (copy_countdown > 0) --copy_countdown;
        value = o.value;
        return *this;
    }

    ThrowCopyNothrowMove(ThrowCopyNothrowMove &&o) noexcept : value(o.value) {
        o.value = -1;
        ++live;
    }

    ThrowCopyNothrowMove &operator=(ThrowCopyNothrowMove &&o) noexcept {
        value = o.value;
        o.value = -1;
        return *this;
    }

    ~ThrowCopyNothrowMove() noexcept { --live; }
};

static_assert(noexcept(loia::declval<loia::Vec<int> &>().try_reserve(10)));
static_assert(noexcept(loia::declval<loia::Vec<SelfRef> &>().try_reserve(10)));
static_assert(noexcept(loia::declval<loia::Vec<ThrowCopyNothrowMove> &>().try_reserve(10)));
static_assert(noexcept(loia::declval<loia::Vec<ThrowCopyNothrowMove> &>().try_reserve_exact(10)));
static_assert(noexcept(loia::declval<loia::SmallVec<int, 4> &>().try_reserve(10)));
static_assert(noexcept(loia::declval<loia::SmallVec<SelfRef, 4> &>().try_reserve(10)));
static_assert(noexcept(loia::declval<loia::SmallVec<ThrowCopyNothrowMove, 4> &>().try_reserve(10)));
static_assert(noexcept(loia::declval<loia::SmallVec<ThrowCopyNothrowMove, 4> &>().try_reserve_exact(10)));

TEST("InplaceVec/ThrowingCopyAndEmplace", loia::test::Serial) {
    using Item = ThrowCopyNothrowMove;
    Item::reset();
    {
        loia::InplaceVec<Item, 3> src;
        src.emplace_back(1);
        src.emplace_back(2);
        loia::InplaceVec<Item, 3> dst;
        dst.emplace_back(9);
        Item::copy_countdown = 1;
        CHECK_THROWS((loia::InplaceVec<Item, 3>(src)), ThrowErr);
        CHECK(Item::live == 3);
        Item::copy_countdown = 1;
        CHECK_THROWS(dst = src, ThrowErr);
        CHECK(Item::live == 3);
        CHECK(dst.size() == 1);
        CHECK(dst.front().value == 1);
        Item::default_countdown = 0;
        CHECK_THROWS(loia::ignore = src.try_emplace_back(), ThrowErr);
        CHECK(src.size() == 2);
        CHECK(Item::live == 3);
        Item::copy_countdown = -1;
        dst = src;
        CHECK(dst.size() == 2);
        CHECK(dst.back().value == 2);
    }
    CHECK(Item::live == 0);
    Item::reset();
}

TEST("VecExceptionSafetyTest/ConstructorsGrowthAndMiddleInsert", loia::test::Serial) {
    // 1. Default ctor (usize) throwing mid-way.
    ThrowCopyNothrowMove::reset(-1, 3);
    CHECK_THROWS((loia::Vec<ThrowCopyNothrowMove>(8)), ThrowErr);
    CHECK(ThrowCopyNothrowMove::live == 0);

    // 2. filled(count, val) throwing mid-way.
    ThrowCopyNothrowMove::reset(2, -1);
    {
        ThrowCopyNothrowMove proto(42);
        CHECK_THROWS((loia::ignore = loia::Vec<ThrowCopyNothrowMove>::filled(6, proto)), ThrowErr);
    }
    CHECK(ThrowCopyNothrowMove::live == 0);

    // 3. Copy ctor throwing mid-way.
    ThrowCopyNothrowMove::reset();
    {
        loia::Vec<ThrowCopyNothrowMove> src;
        for (int i = 0; i < 6; ++i) src.emplace_back(i);
        ThrowCopyNothrowMove::copy_countdown = 3;
        CHECK_THROWS((loia::Vec<ThrowCopyNothrowMove>(src)), ThrowErr);
        CHECK(ThrowCopyNothrowMove::live == 6);
    }
    CHECK(ThrowCopyNothrowMove::live == 0);

    // 4. Middle insert with throwing copy ctor (both in-place and realloc) leaves vector intact (no dead hole!).
    ThrowCopyNothrowMove::reset();
    {
        loia::Vec<ThrowCopyNothrowMove> v;
        v.reserve_exact(8);
        for (int i = 0; i < 4; ++i) v.emplace_back(i * 10);
        ThrowCopyNothrowMove val(99);
        ThrowCopyNothrowMove::copy_countdown = 0;
        CHECK_THROWS(v.insert(v.begin() + 1, val), ThrowErr);
        CHECK(v.size() == 4u);
        for (int i = 0; i < 4; ++i) CHECK(v[static_cast<loia::usize>(i)].value == i * 10);
        CHECK(ThrowCopyNothrowMove::live == 5);

        v.shrink_to_fit();
        ThrowCopyNothrowMove::copy_countdown = 0;
        CHECK_THROWS(v.insert(v.begin() + 2, val), ThrowErr);
        CHECK(v.size() == 4u);
        for (int i = 0; i < 4; ++i) CHECK(v[static_cast<loia::usize>(i)].value == i * 10);
    }
    CHECK(ThrowCopyNothrowMove::live == 0);
}

TEST("SmallVecExceptionSafetyTest/ConstructorsGrowthShrinkAndMiddleInsert", loia::test::Serial) {
    // 1. Default ctor throwing (both inline and heap).
    ThrowCopyNothrowMove::reset(-1, 2);
    CHECK_THROWS((loia::SmallVec<ThrowCopyNothrowMove, 4>(3)), ThrowErr);
    CHECK(ThrowCopyNothrowMove::live == 0);

    ThrowCopyNothrowMove::reset(-1, 4);
    CHECK_THROWS((loia::SmallVec<ThrowCopyNothrowMove, 4>(8)), ThrowErr);
    CHECK(ThrowCopyNothrowMove::live == 0);

    // 2. filled(count, val) throwing (heap).
    ThrowCopyNothrowMove::reset(3, -1);
    {
        ThrowCopyNothrowMove proto(7);
        CHECK_THROWS((loia::ignore = loia::SmallVec<ThrowCopyNothrowMove, 2>::filled(6, proto)), ThrowErr);
    }
    CHECK(ThrowCopyNothrowMove::live == 0);

    // 3. Copy ctor throwing (heap).
    ThrowCopyNothrowMove::reset();
    {
        loia::SmallVec<ThrowCopyNothrowMove, 2> src;
        for (int i = 0; i < 5; ++i) src.emplace_back(i);
        ThrowCopyNothrowMove::copy_countdown = 3;
        CHECK_THROWS((loia::SmallVec<ThrowCopyNothrowMove, 2>(src)), ThrowErr);
        CHECK(ThrowCopyNothrowMove::live == 5);
    }
    CHECK(ThrowCopyNothrowMove::live == 0);

    // 4. Middle insert with throwing copy ctor (inline in-place and spill).
    ThrowCopyNothrowMove::reset();
    {
        loia::SmallVec<ThrowCopyNothrowMove, 4> sv;
        sv.emplace_back(1);
        sv.emplace_back(2);
        sv.emplace_back(3);
        ThrowCopyNothrowMove val(99);
        ThrowCopyNothrowMove::copy_countdown = 0;
        CHECK_THROWS(sv.insert(sv.begin() + 1, val), ThrowErr);
        CHECK(sv.size() == 3u);
        CHECK(sv[0].value == 1);
        CHECK(sv[1].value == 2);
        CHECK(sv[2].value == 3);

        sv.emplace_back(4);
        ThrowCopyNothrowMove::copy_countdown = 0;
        CHECK_THROWS(sv.insert(sv.begin() + 2, val), ThrowErr);
        CHECK(sv.size() == 4u);
        CHECK(!sv.is_heap());
    }
    CHECK(ThrowCopyNothrowMove::live == 0);

    // 5. Throwing predicate mid-erase_if on Vec & SmallVec (trivially copyable, Box<int>, move-assignable, placement-move).
    {
        loia::Vec<int> iv = loia::Vec<int>::of(0, 1, 2, 3, 4, 5);
        CHECK_THROWS(loia::ignore = iv.erase_if([](int x) {
            if (x == 4) throw ThrowErr{};
            return x == 1 || x == 3;
        }),
                     ThrowErr);
        CHECK(iv == loia::Vec<int>::of(0, 2, 4, 5));

        loia::Vec<loia::Box<int>> bv;
        for (int i = 0; i < 6; ++i) bv.push_back(loia::make_box<int>(i));
        CHECK_THROWS(loia::ignore = bv.erase_if([](const loia::Box<int> &b) {
            if (*b == 4) throw ThrowErr{};
            return *b == 1 || *b == 3;
        }),
                     ThrowErr);
        REQUIRE(bv.size() == 4u);
        CHECK(*bv[0] == 0);
        CHECK(*bv[1] == 2);
        CHECK(*bv[2] == 4);
        CHECK(*bv[3] == 5);

        int const_elem_live = 0;

        struct ConstElem {
            int *live;
            const int x;

            ConstElem(int *counter, int v) noexcept : live(counter), x(v) { ++(*live); }

            ConstElem(ConstElem &&o) noexcept : live(o.live), x(o.x) { ++(*live); }

            ConstElem &operator=(ConstElem &&) = delete;

            ~ConstElem() noexcept { --(*live); }
        };

        {
            loia::Vec<ConstElem> cv;
            for (int i = 0; i < 6; ++i) cv.emplace_back(&const_elem_live, i);
            CHECK_THROWS(loia::ignore = cv.erase_if([](const ConstElem &e) {
                if (e.x == 4) throw ThrowErr{};
                return e.x == 1 || e.x == 3;
            }),
                         ThrowErr);
            REQUIRE(cv.size() == 4u);
            CHECK(cv[0].x == 0);
            CHECK(cv[1].x == 2);
            CHECK(cv[2].x == 4);
            CHECK(cv[3].x == 5);
        }
        CHECK(const_elem_live == 0);
    }

    RelocSentinel::reset();
    {
        loia::Vec<RelocSentinel> v;
        for (int i = 0; i < 6; ++i) v.emplace_back(i);
        CHECK_THROWS(loia::ignore = v.erase_if([](const RelocSentinel &r) {
            if (r.value == 4) throw ThrowErr{};
            return r.value == 1 || r.value == 3;
        }),
                     ThrowErr);
        REQUIRE(v.size() == 4u);
        CHECK(v[0].value == 0);
        CHECK(v[1].value == 2);
        CHECK(v[2].value == 4);
        CHECK(v[3].value == 5);
    }
    CHECK(RelocSentinel::dtors == 6);

    RelocSentinel::reset();
    {
        loia::SmallVec<RelocSentinel, 4> sv;
        for (int i = 0; i < 6; ++i) sv.emplace_back(i);
        CHECK_THROWS(loia::ignore = sv.erase_if([](const RelocSentinel &r) {
            if (r.value == 4) throw ThrowErr{};
            return r.value == 1 || r.value == 3;
        }),
                     ThrowErr);
        REQUIRE(sv.size() == 4u);
        CHECK(sv[0].value == 0);
        CHECK(sv[1].value == 2);
        CHECK(sv[2].value == 4);
        CHECK(sv[3].value == 5);
    }
    CHECK(RelocSentinel::dtors == 6);
}

TEST("VecTest/ComparisonsInvokeConstElementOperators", loia::test::Serial) {
    struct MutableThrowConstNothrowElem {
        int v = 0;

        bool operator==(MutableThrowConstNothrowElem &o) {
            throw ThrowErr{};
            return v == o.v;
        }

        bool operator==(const MutableThrowConstNothrowElem &o) const noexcept { return v == o.v; }

        bool operator<(MutableThrowConstNothrowElem &o) {
            throw ThrowErr{};
            return v < o.v;
        }

        bool operator<(const MutableThrowConstNothrowElem &o) const noexcept { return v < o.v; }
    };

    loia::Vec<MutableThrowConstNothrowElem> a;
    a.push_back(MutableThrowConstNothrowElem{1});
    a.push_back(MutableThrowConstNothrowElem{2});
    loia::Vec<MutableThrowConstNothrowElem> b;
    b.push_back(MutableThrowConstNothrowElem{1});
    b.push_back(MutableThrowConstNothrowElem{3});
    CHECK(a == a);
    CHECK(!(a == b));
    CHECK(a < b);
    CHECK(!(b < a));
}

#endif // defined(__cpp_exceptions)

} // namespace
