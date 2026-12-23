import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;
import loia.test;
import loia.io;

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
        loia::InplaceVec<int, 4> values;
        for (int i = 0; i < 4; ++i) values.emplace_back(i);
        if (values.try_push_back(5)) return 101;
        values.swap_remove(1);
        if (values[1] != 3) return 102;
    }
    {
        loia::u8 storage[3];
        auto reader = loia::io::buffered(loia::io::MemoryReader(loia::StrView("abc defg").as_bytes()), storage);
        auto first = reader.next_token();
        if (!first || !*first || **first != "abc") return 104;
        auto second = reader.next_token();
        if (second || second.error().code != loia::IoErrorCode::FileTooLarge) return 105;
        auto input = loia::io::buffered(loia::io::MemoryReader(loia::StrView("42 id=7").as_bytes()));
        auto count = input.next<int>();
        if (!count || !*count || **count != 42) return 106;
        auto record = input.scan<int>("id={}");
        if (!record || !*record || loia::get<0>(**record) != 7) return 107;
    }
    if (loia_custom_alloc_count() || loia_custom_realloc_count() || loia_custom_free_count()) return 103;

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

    // Sample inside a running test so setup and result storage are excluded.
    const loia::test::TestCase cases[] = {
        {"passing helpers", __FILE__, __LINE__, loia::test::Serial,
         [] {
             const auto before = loia_custom_alloc_count();
             const auto before_realloc = loia_custom_realloc_count();
             {
                 const auto outer = loia::test::call_site();
                 const auto inner = loia::test::call_site();
                 loia::test::expect(true, "a message longer than the inline string capacity");
                 loia::test::expect_eq(42u, 42);
             }
             loia::test::expect_eq(loia_custom_alloc_count(), before);
             loia::test::expect_eq(loia_custom_realloc_count(), before_realloc);
         }},
    };
    const auto result = loia::test::run_cases(cases, {.jobs = 1}, true);
    if (result.passed != 1 || result.assertions != 4) return 14;
    return 0;
}
