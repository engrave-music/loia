// Production-style TU: includes ONLY <loia/compare.h> and <loia/initializer_list.h>
// (zero other C++ standard library headers) to verify cross-TU ABI compatibility
// with consumers that also include <compare>, <initializer_list>, and <loia/test.h>.

#include <loia/compare.h>
#include <loia/initializer_list.h>
#include <loia/new.h>

namespace loia_compare_link_test {

struct Record {
    int a = 0;
    int b = 0;

    loia::StrongOrdering operator<=>(const Record &) const;
    bool operator==(const Record &) const = default;
};

loia::StrongOrdering Record::operator<=>(const Record &) const = default;

loia::StrongOrdering compare_records(Record lhs, Record rhs) noexcept { return lhs <=> rhs; }

loia::PartialOrdering compare_floats(float lhs, float rhs) noexcept { return lhs <=> rhs; }

bool accept_strong_equal(loia::StrongOrdering ord) noexcept { return ord == 0; }

bool accept_partial_unordered(loia::PartialOrdering ord) noexcept { return ord == loia::PartialOrdering::unordered; }

int sum_init_list(loia::InitList<int> items) noexcept {
    int total = 0;
    for (int v : items) {
        total += v;
    }
    return total;
}

struct DestroyingNode {
    int *counter = nullptr;
    int value = 0;

    static void operator delete(DestroyingNode *ptr, loia::DestroyingDeleteT) noexcept {
        if (ptr->counter) *ptr->counter += ptr->value;
        ptr->~DestroyingNode();
        ::operator delete(ptr);
    }
};

void destroy_node_cross_tu(DestroyingNode *node) noexcept { delete node; }

int placement_roundtrip(int v) noexcept {
    alignas(int) unsigned char buf[sizeof(int)]{};
    int *p = ::new (static_cast<void *>(buf)) int(v);
    const int out = *p;
    ::operator delete(p, static_cast<void *>(buf));
    return out;
}

} // namespace loia_compare_link_test
