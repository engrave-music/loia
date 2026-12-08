// Include STL/gtest headers BEFORE loia wrappers to verify coexistence in
// STL-first include order as well.
#include <compare>
#include <initializer_list>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <loia/compare.h>
#include <loia/initializer_list.h>

namespace loia_compare_link_test {

struct Record {
    int a = 0;
    int b = 0;

    loia::StrongOrdering operator<=>(const Record &) const;
    bool operator==(const Record &) const = default;
};

loia::StrongOrdering compare_records(Record lhs, Record rhs) noexcept;
int sum_init_list(loia::InitList<int> items) noexcept;

} // namespace loia_compare_link_test

namespace {

TEST(CompareInitListStlFirst, CoexistsAndLinksAcrossTus) {
    using namespace loia_compare_link_test;

    const Record a{3, 1};
    const Record b{3, 9};
    EXPECT_TRUE(compare_records(a, b) < 0);
    EXPECT_TRUE(a < b);
    EXPECT_EQ(sum_init_list({5, 6, 7}), 18);

    const std::string x = "a";
    const std::string y = "b";
    EXPECT_TRUE((x <=> y) < 0);
    const std::vector<int> v{1, 2, 3};
    EXPECT_EQ(v.size(), 3u);
}

} // namespace
