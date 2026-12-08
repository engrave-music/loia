// Include loia wrappers BEFORE STL/gtest headers to verify coexistence in
// loia-first order (and cross-TU linking against compare_initlist_tu2.cpp).
#include <compare>
#include <initializer_list>
#include <optional>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

#include <gtest/gtest.h>
#include <loia/compare.h>
#include <loia/initializer_list.h>
#include <loia/limits.h>
#include <loia/traits.h>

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

TEST(CompareInitList, CrossTuOrderingAndNanRuntime) {
    using namespace loia_compare_link_test;

    const Record a{1, 2};
    const Record b{1, 5};
    const Record c{1, 2};

    EXPECT_TRUE((a <=> b) < 0);
    EXPECT_TRUE((b <=> a) > 0);
    EXPECT_TRUE((a <=> c) == 0);
    EXPECT_TRUE(a < b);
    EXPECT_TRUE(b > a);
    EXPECT_TRUE(a <= c);
    EXPECT_TRUE(a >= c);
    EXPECT_TRUE(a == c);
    EXPECT_TRUE(a != b);

    EXPECT_TRUE(compare_records(a, b) < 0);
    EXPECT_TRUE(accept_strong_equal(std::strong_ordering::equal));
    EXPECT_FALSE(accept_strong_equal(std::strong_ordering::less));

    const float nan = loia::quiet_nan<float>();
    const loia::PartialOrdering nan_ord = compare_floats(nan, 1.0f);
    EXPECT_TRUE(nan_ord == std::partial_ordering::unordered);
    EXPECT_FALSE(nan_ord < 0);
    EXPECT_FALSE(nan_ord > 0);
    EXPECT_FALSE(nan_ord == 0);
    EXPECT_TRUE(accept_partial_unordered(nan_ord));
    EXPECT_TRUE(accept_partial_unordered(std::partial_ordering::unordered));
    EXPECT_FALSE(accept_partial_unordered(std::partial_ordering::equivalent));
}

TEST(CompareInitList, CrossTuInitListAndStlCoexistence) {
    using namespace loia_compare_link_test;

    EXPECT_EQ(sum_init_list({}), 0);
    EXPECT_EQ(sum_init_list({1, 2, 3, 4}), 10);

    const std::initializer_list<int> std_il = {10, 20, 30};
    EXPECT_EQ(sum_init_list(std_il), 60);

    const auto deduced = {2, 4, 6};
    static_assert(loia::SameAs<decltype(deduced), const loia::InitList<int>>);
    EXPECT_EQ(sum_init_list(deduced), 12);

    // Verify STL three-way comparisons and common_comparison_category_t coexist cleanly.
    const std::string s1 = "alpha";
    const std::string s2 = "beta";
    EXPECT_TRUE((s1 <=> s2) < 0);

    const std::vector<int> v1{1, 2, 3};
    const std::vector<int> v2{1, 2, 4};
    EXPECT_TRUE((v1 <=> v2) < 0);

    const std::tuple<int, float> t1{1, 2.0f};
    const std::tuple<int, float> t2{1, 3.0f};
    EXPECT_TRUE((t1 <=> t2) < 0);

    const std::optional<int> o1 = 1;
    const std::optional<int> o2 = 2;
    EXPECT_TRUE((o1 <=> o2) < 0);

    const std::variant<int, float> var1 = 1;
    const std::variant<int, float> var2 = 2;
    EXPECT_TRUE((var1 <=> var2) < 0);

    static_assert(loia::SameAs<std::common_comparison_category_t<loia::StrongOrdering, loia::PartialOrdering>, std::partial_ordering>);
}

} // namespace
