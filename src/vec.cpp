module loia.containers.seq;

import loia.core;
import loia.alloc;

namespace loia::detail {

bool vec_reallocate_trivial(void *&data, usize &cap, usize new_cap, usize elem_size, usize elem_align) noexcept {
    void *p = loia::realloc_bytes(data, cap * elem_size, new_cap * elem_size, elem_align);
    if (!p) return false;
    data = p;
    cap = new_cap;
    return true;
}

usize vec_grow_capacity(usize cap, usize min_cap, usize max_sz, usize init_cap) noexcept {
    if (min_cap > max_sz) return 0;
    const usize increment = cap == 0 ? init_cap : cap / 2;
    const usize grown = increment > max_sz - cap ? max_sz : cap + increment;
    return grown < min_cap ? min_cap : grown;
}

} // namespace loia::detail
