import loia.core;
import loia.random;

static_assert(loia::SplitMix64{}.uniform_u64(10) == 8);
static_assert(loia::Xoshiro256(0).next_u64() == 0x99ec5f36cb75f2b4ULL);

int main() {
    // Exercise the out-of-line implementation without relying on OS entropy.
    return loia::os_random_bytes(loia::Span<loia::u8>{}) ? 0 : 1;
}
