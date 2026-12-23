import loia.core;
import loia.algo.seq;

static_assert(loia::gcd(42, 30) == 6);
static_assert([] {
    int values[] = {1, 3, 5};
    return loia::lower_bound(loia::Span<int>(values), 4) == values + 2;
}());

int main() {
    int values[] = {3, 1, 2};
    loia::stable_sort(loia::Span<int>(values));
    return values[0] == 1 && values[1] == 2 && values[2] == 3 ? 0 : 1;
}
