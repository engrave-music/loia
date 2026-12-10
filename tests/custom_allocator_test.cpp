import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;

extern "C" {
void loia_custom_alloc_reset() noexcept;
loia::u64 loia_custom_alloc_count() noexcept;
loia::u64 loia_custom_realloc_count() noexcept;
loia::u64 loia_custom_free_count() noexcept;
loia::i64 loia_custom_live_allocs() noexcept;
}

int main() {
    loia_custom_alloc_reset();

    {
        loia::Vec<loia::u64> vec;
        for (loia::u64 i = 0; i < 64; ++i) {
            vec.push_back(i * 3u + 1u);
        }
        if (vec.size() != 64 || vec[63] != 190u) return 1;

        loia::String s("custom_allocator_module_seam_check_exceeds_sso_buffer_size_cleanly");
        s.append("_tail_growth_triggering_reallocation_across_module_boundary");
        if (s.size() < 100) return 2;

        // Also test over-aligned allocation path directly via loia.alloc seam.
        void *aligned_buf = loia::alloc_bytes(128, 64);
        if (aligned_buf == nullptr) return 3;
        aligned_buf = loia::realloc_bytes(aligned_buf, 128, 256, 64);
        if (aligned_buf == nullptr) return 4;
        loia::free_bytes(aligned_buf, 256, 64);
    }

    const loia::u64 allocs = loia_custom_alloc_count();
    const loia::u64 reallocs = loia_custom_realloc_count();
    const loia::u64 frees = loia_custom_free_count();
    const loia::i64 live = loia_custom_live_allocs();

    if (allocs == 0) return 10;
    if (reallocs == 0) return 11;
    if (frees == 0) return 12;
    if (live != 0) return 13;
    return 0;
}
