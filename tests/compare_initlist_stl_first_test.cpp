// Include STL/loia-test headers BEFORE loia wrappers to verify coexistence in
// STL-first include order as well.
#include <compare>
#include <initializer_list>
#include <new>
#include <string>
#include <vector>

#include <loia/macros/test.h>

import loia.compare;
import loia.initializer_list;
import loia.new_ops;
import loia.test;

namespace loia_compare_link_test {

struct Record {
    int a = 0;
    int b = 0;

    loia::StrongOrdering operator<=>(const Record &) const;
    bool operator==(const Record &) const = default;
};

loia::StrongOrdering compare_records(Record lhs, Record rhs) noexcept;
int sum_init_list(loia::InitList<int> items) noexcept;
int placement_roundtrip(int v) noexcept;

} // namespace loia_compare_link_test

namespace {

TEST("CompareInitListStlFirst/CoexistsAndLinksAcrossTus") {
    using namespace loia_compare_link_test;

    const Record a{3, 1};
    const Record b{3, 9};
    CHECK((compare_records(a, b) < 0));
    CHECK(a < b);
    CHECK(sum_init_list({5, 6, 7}) == 18);
    CHECK(placement_roundtrip(91) == 91);

    const std::string x = "a";
    const std::string y = "b";
    CHECK(((x <=> y) < 0));
    const std::vector<int> v{1, 2, 3};
    CHECK(v.size() == 3u);
}

} // namespace
