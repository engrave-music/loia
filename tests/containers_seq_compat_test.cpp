import loia.core;
import loia.containers.seq;

int main() {
    loia::Vec<loia::u64> values;
    loia::SplitMix64 rng{};
    values.push_back(rng.next_u64());
    values.push_back(rng.next_u64());
    loia::sort(values.begin(), values.end());
    return values[0] < values[1] ? 0 : 1;
}
