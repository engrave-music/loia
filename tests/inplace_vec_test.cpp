#include <loia/macros/test.h>

import loia.core;
import loia.containers.seq;
import loia.test;

namespace {

using namespace loia;

template <class S>
concept Fits256 = requires { typename InplaceVec<u8, 256, S>; };

static_assert(!Fits256<bool> && !Fits256<i32> && !Fits256<u8> && !Fits256<const u16> && Fits256<u16>);
static_assert(sizeof(InplaceVec<u8, 255>) == 256);
static_assert(sizeof(InplaceVec<u8, 256>) == 258);
static_assert(sizeof(InplaceVec<u8, 65536>) == 65540);
static_assert(sizeof(InplaceVec<u8, 4, u32>) == 8);
static_assert(is_trivially_copyable_v<InplaceVec<u8, 0>>);
static_assert(is_trivially_copyable_v<InplaceVec<u8, 64, u32>>);
static_assert(!is_trivially_copyable_v<InplaceVec<u8, 65>>);
static_assert(is_trivially_copyable_v<InplaceVec<u32, 16>>);
static_assert(!is_trivially_copyable_v<InplaceVec<u32, 17>>);
static_assert(!is_trivially_copyable_v<InplaceVec<u32, 4, u8, InplaceVecCopy::Active>>);
static_assert(SameAs<TrivialInplaceVec<u32, 17, u16>, InplaceVec<u32, 17, u16, InplaceVecCopy::Trivial>>);

struct Nontrivial {
    ~Nontrivial() noexcept {}
};

template <class T>
concept CanSnapshot = requires { typename TrivialInplaceVec<T, 1>; };

static_assert(!CanSnapshot<Nontrivial>);
static_assert(!is_trivially_copyable_v<InplaceVec<Nontrivial, 1>>);
static_assert(TriviallyRelocatable<InplaceVec<int, 8>>);
static_assert(noexcept(declval<InplaceVec<int, 2> &>().try_emplace_back(3)));

static_assert([] {
    InplaceVec<int, 3> v;
    if (!v.try_push_back(7) || !v.try_emplace_back(4)) return false;
    v.push_back(v.front());
    if (!v.full() || v.try_push_back(8)) return false;
    auto copy = v;
    copy.swap_remove(0);
    copy.pop_back();
    return copy.size() == 1 && copy.front() == 7 && v.size() == 3 && v.as_span()[1] == 4;
}());

struct Point {
    int x;
    int y;
};

constexpr auto make_points() {
    InplaceVec<Point, 8> v;
    v.emplace_back(1, 2);
    v.push_back({3, 4});
    auto copy = v;
    copy.swap_remove(0);
    v = copy;
    copy = move(v);
    return copy;
}

static_assert(make_points().front().x == 3 && make_points().back().y == 4);
static_assert(make_points()[0].x == 3 && make_points().get(0)->y == 4);
constexpr auto points = make_points();
static_assert(points.size() == 1 && points.front().x == 3 && points.as_span()[0].y == 4);

struct Action {
    u32 id = 0;
    u32 flags = 0;
    u64 payload = 0;
};

using Menu = InplaceVec<Action, 512>;
using Snapshot = TrivialInplaceVec<Action, 512>;
static_assert(SameAs<Snapshot, InplaceVec<Action, 512, u16, InplaceVecCopy::Trivial>>);
static_assert(is_trivially_copyable_v<Snapshot>);
static_assert(sizeof(Snapshot) == sizeof(Menu));
static_assert(!is_trivially_copyable_v<Menu>);
static_assert(sizeof(Menu) == 512 * sizeof(Action) + alignof(Action));
static_assert(SameAs<decltype(declval<const Menu &>().as_span()), Span<const Action>>);
static_assert(SameAs<decltype(declval<const Menu &>().get(0)), Optional<const Action &>>);

TEST("InplaceVec/ExplicitActiveMoveEmptiesSmallSource") {
    InplaceVec<u32, 4, u8, InplaceVecCopy::Active> src;
    src.push_back(42);
    auto dst = move(src);
    CHECK(src.empty());
    REQUIRE(dst.size() == 1);
    CHECK(dst.front() == 42);
}

TEST("InplaceVec/ActiveCopiesLeaveSpareStorageUntouched") {
    InplaceVec<u8, 512> src, dst;
    for (usize i = 0; i < src.capacity(); ++i) {
        src.push_back(11);
        dst.push_back(22);
    }
    // Keep the unused bytes initialized and inspect their representation only.
    src.clear();
    src.push_back(42);
    dst = src;
    REQUIRE(dst.size() == 1);
    CHECK(dst.front() == 42);
    u8 tail = 0;
    mem_copy(&tail, dst.data() + 511, 1);
    CHECK(tail == 22);
    src.front() = 17;
    dst = move(src);
    CHECK(src.empty());
    REQUIRE(dst.size() == 1);
    CHECK(dst.front() == 17);
    mem_copy(&tail, dst.data() + 511, 1);
    CHECK(tail == 22);
    auto &alias = dst;
    dst = alias;
    dst = move(alias);
    REQUIRE(dst.size() == 1);
    CHECK(dst.front() == 17);
    dst = src;
    CHECK(dst.empty());
}

TEST("InplaceVec/CompactSnapshot") {
    Snapshot snapshot;
    snapshot.emplace_back(7, 1, 2);
    Snapshot clone = snapshot;
    CHECK(clone.front().id == 7);
    CHECK(clone.data() != snapshot.data());
    Menu menu;
    for (u32 i = 0; i < menu.capacity(); ++i) REQUIRE(menu.try_push_back(Action{i, 1, 2}));
    CHECK(menu.full());
    CHECK(!menu.try_push_back(menu.front()));
    Menu copy = menu;
    CHECK(copy.data() != menu.data());
    copy.swap_remove(1);
    CHECK(copy[1].id == 511);
    CHECK(menu[1].id == 1);
    CHECK(copy.size() == 511);
    copy.swap_remove(copy.size() - 1);
    CHECK(copy.back().id == 509);
    CHECK(!copy.get(510));
    REQUIRE(copy.get(1));
    CHECK(copy.get(1)->id == 511);
    copy.clear();
    CHECK(copy.empty());
    CHECK(copy.begin() == copy.end());
    CHECK(copy.try_emplace_back() == copy.data());
    CHECK(copy.front().id == 0);
}

TEST("InplaceVec/BoundariesAndAlgorithms") {
    InplaceVec<int, 0> zero;
    CHECK(zero.empty());
    CHECK(zero.full());
    CHECK(zero.data() == nullptr);
    CHECK(zero.as_span().empty());
    CHECK(!zero.try_push_back(1));
    InplaceVec<u8, 255> v;
    for (usize i = 0; i < v.capacity(); ++i) v.push_back(static_cast<u8>(255 - i));
    CHECK(!v.try_push_back(0));
    sort(v.as_span());
    const auto &view = v;
    CHECK(view.front() == 1);
    CHECK(view.back() == 255);
    CHECK(view.end() - view.begin() == 255);
    CHECK(lower_bound(view.as_span(), u8{10}) == view.cbegin() + 9);
    CHECK_DEATH(v.push_back(0), "InplaceVec capacity exceeded");
}

struct alignas(64) Owner {
    int *live;
    Owner *self;
    int id;
    int moves = 0;

    Owner(int &count, int value) noexcept : live(&count), self(this), id(value) { ++*live; }

    Owner(Owner &&other) noexcept : Owner(*other.live, exchange(other.id, -1)) { moves = other.moves + 1; }

    ~Owner() noexcept {
        CHECK(self == this);
        --*live;
    }
};

using Owners = InplaceVec<Owner, 3>;
static_assert(!is_copy_constructible_v<Owners> && !is_copy_assignable_v<Owners>);
static_assert(is_nothrow_move_constructible_v<Owners> && is_nothrow_move_assignable_v<Owners>);
static_assert(!TriviallyRelocatable<Owners> && alignof(Owners) == 64);

TEST("InplaceVec/MoveOnlyNonAssignable") {
    int live = 0;
    {
        Owners a;
        CHECK(live == 0);
        a.emplace_back(live, 1);
        a.emplace_back(live, 2);
        a.emplace_back(live, 3);
        CHECK(!a.try_push_back(move(a[0])));
        CHECK(a[0].id == 1);
        CHECK(live == 3);
        a.swap_remove(0);
        CHECK(a[0].id == 3);
        CHECK(live == 2);
        Owners b(move(a));
        CHECK(a.empty());
        CHECK(b.size() == 2);
        a.emplace_back(live, 4);
        const int moves = b.front().moves;
        a = move(b);
        CHECK(a.front().moves == moves + 1);
        CHECK(b.empty());
        CHECK(a.front().id == 3);
        CHECK(a.back().id == 2);
        CHECK(live == 2);
        a.pop_back();
        CHECK(live == 1);
    }
    CHECK(live == 0);
}

} // namespace
