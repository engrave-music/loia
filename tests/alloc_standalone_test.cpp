// Verifies @loia//:alloc links standalone (without @loia//:mem) via
// label_flag(":allocator") under -nostdinc -nostdinc++.

import loia.core;
import loia.alloc;

int main() {
    void *p = loia::alloc_bytes(64, loia::default_align);
    if (p == nullptr) return 1;
    p = loia::realloc_bytes(p, 64, 128, loia::default_align);
    if (p == nullptr) return 2;
    loia::free_bytes(p, 128, loia::default_align);

    void *aligned = loia::alloc_bytes(128, 64);
    if (aligned == nullptr) return 3;
    if ((reinterpret_cast<loia::uptr>(aligned) & 63u) != 0u) return 4;
    loia::free_bytes(aligned, 128, 64);
    return 0;
}
