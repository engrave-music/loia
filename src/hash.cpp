module loia.containers.hash;

import loia.core;
import loia.mem;
import loia.text;
import loia.containers.seq;

namespace loia::detail {

u64 hash_bytes_long(const void *data, usize len, u64 seed) noexcept {
    const auto *start = static_cast<const u8 *>(data);
    const auto *end = start + len;
    const auto *p = start;
    usize rem = len;
    if (rem > 48) {
        u64 see1 = seed;
        u64 see2 = seed;
        do {
            seed = wymix(read_u64_unaligned(p) ^ kHashSecret1, read_u64_unaligned(p + 8) ^ seed);
            see1 = wymix(read_u64_unaligned(p + 16) ^ kHashSecret2, read_u64_unaligned(p + 24) ^ see1);
            see2 = wymix(read_u64_unaligned(p + 32) ^ kHashSecret3, read_u64_unaligned(p + 40) ^ see2);
            p += 48;
            rem -= 48;
        } while (rem > 48);
        seed ^= see1 ^ see2;
    }
    while (rem > 16) {
        seed = wymix(read_u64_unaligned(p) ^ kHashSecret1, read_u64_unaligned(p + 8) ^ seed);
        p += 16;
        rem -= 16;
    }
    const u64 a = read_u64_unaligned(end - 16);
    const u64 b = read_u64_unaligned(end - 8);
    return finish_hash_bytes(a, b, len, seed);
}

} // namespace loia::detail
