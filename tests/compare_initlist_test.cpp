// Include loia wrappers BEFORE STL/loia-test headers to verify coexistence in
// loia-first order (and cross-TU linking against compare_initlist_tu2.cpp).
// clang-format off
import loia.compare;
import loia.initializer_list;
import loia.new_ops;
// clang-format on

#include <compare>
#include <initializer_list>
#include <new>
#include <optional>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

#include <loia/macros/test.h>

import loia.core;
import loia.test;

namespace loia_compare_link_test {

struct Record {
    int a = 0;
    int b = 0;

    loia::StrongOrdering operator<=>(const Record &) const;
    bool operator==(const Record &) const = default;
};

loia::StrongOrdering compare_records(Record lhs, Record rhs) noexcept;
loia::PartialOrdering compare_floats(float lhs, float rhs) noexcept;
bool accept_strong_equal(loia::StrongOrdering ord) noexcept;
bool accept_partial_unordered(loia::PartialOrdering ord) noexcept;
int sum_init_list(loia::InitList<int> items) noexcept;
int sum_init_list_std_and_adl(loia::InitList<int> items) noexcept;

struct DestroyingNode {
    int *counter = nullptr;
    int value = 0;

    static void operator delete(DestroyingNode *ptr, loia::DestroyingDeleteT) noexcept;
};

void destroy_node_cross_tu(DestroyingNode *node) noexcept;
int placement_roundtrip(int v) noexcept;

} // namespace loia_compare_link_test

namespace {

struct Point {
    int x = 0;
    int y = 0;

    constexpr auto operator<=>(const Point &) const = default;
};

struct MixedPoint {
    int id = 0;
    float score = 0.0f;

    constexpr auto operator<=>(const MixedPoint &) const = default;
};

struct WeakKey {
    int bucket = 0;
    int payload = 0;

    constexpr loia::WeakOrdering operator<=>(const WeakKey &rhs) const noexcept { return bucket <=> rhs.bucket; }

    constexpr bool operator==(const WeakKey &rhs) const noexcept { return bucket == rhs.bucket; }
};

struct InitBag {
    int sum = 0;
    int count = 0;

    constexpr InitBag(loia::InitList<int> list) noexcept {
        for (int v : list) {
            sum += v;
            ++count;
        }
    }
};

static_assert(loia::SameAs<loia::StrongOrdering, std::strong_ordering>);
static_assert(loia::SameAs<loia::WeakOrdering, std::weak_ordering>);
static_assert(loia::SameAs<loia::PartialOrdering, std::partial_ordering>);
static_assert(loia::SameAs<loia::InitList<int>, std::initializer_list<int>>);
static_assert(loia::SameAs<loia::DestroyingDeleteT, std::destroying_delete_t>);

static_assert((Point{1, 2} <=> Point{1, 3}) < 0);
static_assert(Point{1, 2} < Point{1, 3});
static_assert(Point{1, 3} > Point{1, 2});
static_assert(Point{1, 2} <= Point{1, 2});
static_assert(Point{1, 2} >= Point{1, 2});
static_assert(Point{1, 2} == Point{1, 2});
static_assert(Point{1, 2} != Point{2, 2});
static_assert(0 < (Point{2, 0} <=> Point{1, 9}));
static_assert(0 == (Point{1, 2} <=> Point{1, 2}));

static_assert(loia::SameAs<decltype(MixedPoint{1, 1.0f} <=> MixedPoint{1, 2.0f}), loia::PartialOrdering>);
static_assert(MixedPoint{1, 1.0f} < MixedPoint{1, 2.0f});
static_assert(WeakKey{2, 100} == WeakKey{2, 200});
static_assert(WeakKey{1, 999} < WeakKey{2, 0});

consteval int eval_init_bag() {
    constexpr InitBag bag{3, 4, 5};
    return bag.sum * 10 + bag.count;
}

static_assert(eval_init_bag() == 123);

TEST("CompareInitList/CrossTuOrderingAndNanRuntime") {
    using namespace loia_compare_link_test;

    const Record a{1, 2};
    const Record b{1, 5};
    const Record c{1, 2};

    CHECK(((a <=> b) < 0));
    CHECK(((b <=> a) > 0));
    CHECK(((a <=> c) == 0));
    CHECK(a < b);
    CHECK(b > a);
    CHECK(a <= c);
    CHECK(a >= c);
    CHECK(a == c);
    CHECK(a != b);

    CHECK((compare_records(a, b) < 0));
    CHECK(accept_strong_equal(std::strong_ordering::equal));
    CHECK(!accept_strong_equal(std::strong_ordering::less));

    const float nan = loia::quiet_nan<float>();
    const loia::PartialOrdering nan_ord = compare_floats(nan, 1.0f);
    CHECK(nan_ord == std::partial_ordering::unordered);
    CHECK(!(nan_ord < 0));
    CHECK(!(nan_ord > 0));
    CHECK(!(nan_ord == 0));
    CHECK(accept_partial_unordered(nan_ord));
    CHECK(accept_partial_unordered(std::partial_ordering::unordered));
    CHECK(!accept_partial_unordered(std::partial_ordering::equivalent));
}

TEST("CompareInitList/CrossTuInitListAndStlCoexistence") {
    using namespace loia_compare_link_test;

    CHECK(sum_init_list({}) == 0);
    CHECK(sum_init_list({1, 2, 3, 4}) == 10);
    CHECK(sum_init_list_std_and_adl({2, 3, 5}) == 20);

    const std::initializer_list<int> std_il = {10, 20, 30};
    CHECK(sum_init_list(std_il) == 60);

    const auto deduced = {2, 4, 6};
    static_assert(loia::SameAs<decltype(deduced), const loia::InitList<int>>);
    CHECK(sum_init_list(deduced) == 12);

    // Verify STL three-way comparisons and common_comparison_category_t coexist cleanly.
    const std::string s1 = "alpha";
    const std::string s2 = "beta";
    CHECK(((s1 <=> s2) < 0));

    const std::vector<int> v1{1, 2, 3};
    const std::vector<int> v2{1, 2, 4};
    CHECK(((v1 <=> v2) < 0));

    const std::tuple<int, float> t1{1, 2.0f};
    const std::tuple<int, float> t2{1, 3.0f};
    CHECK(((t1 <=> t2) < 0));

    const std::optional<int> o1 = 1;
    const std::optional<int> o2 = 2;
    CHECK(((o1 <=> o2) < 0));

    const std::variant<int, float> var1 = 1;
    const std::variant<int, float> var2 = 2;
    CHECK(((var1 <=> var2) < 0));

    static_assert(loia::SameAs<std::common_comparison_category_t<loia::StrongOrdering, loia::PartialOrdering>, std::partial_ordering>);

    CHECK(placement_roundtrip(77) == 77);
    int destroyed_sum = 0;
    destroy_node_cross_tu(new DestroyingNode{&destroyed_sum, 42});
    CHECK(destroyed_sum == 42);
}

} // namespace
