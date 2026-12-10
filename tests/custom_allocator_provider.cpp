#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <malloc.h>
#endif

namespace {

constexpr bool is_pow2(size_t x) noexcept { return x != 0 && (x & (x - 1)) == 0; }

struct MaxAlign {
    long long a;
    double b;
    long double c;
    void *d;
};

constexpr size_t kDefaultAlign = alignof(MaxAlign);

uint64_t g_alloc_calls = 0;
uint64_t g_realloc_calls = 0;
uint64_t g_free_calls = 0;
int64_t g_live_allocs = 0;

} // namespace

extern "C" {

void loia_custom_alloc_reset(void) noexcept {
    __atomic_store_n(&g_alloc_calls, uint64_t(0), __ATOMIC_SEQ_CST);
    __atomic_store_n(&g_realloc_calls, uint64_t(0), __ATOMIC_SEQ_CST);
    __atomic_store_n(&g_free_calls, uint64_t(0), __ATOMIC_SEQ_CST);
    __atomic_store_n(&g_live_allocs, int64_t(0), __ATOMIC_SEQ_CST);
}

uint64_t loia_custom_alloc_count(void) noexcept { return __atomic_load_n(&g_alloc_calls, __ATOMIC_SEQ_CST); }

uint64_t loia_custom_realloc_count(void) noexcept { return __atomic_load_n(&g_realloc_calls, __ATOMIC_SEQ_CST); }

uint64_t loia_custom_free_count(void) noexcept { return __atomic_load_n(&g_free_calls, __ATOMIC_SEQ_CST); }

int64_t loia_custom_live_allocs(void) noexcept { return __atomic_load_n(&g_live_allocs, __ATOMIC_SEQ_CST); }

} // extern "C"

extern "C++" {

namespace loia {

void *alloc_bytes(size_t bytes, size_t align) noexcept {
    if (bytes == 0 || !is_pow2(align)) return nullptr;
    void *ptr = nullptr;
    if (align <= kDefaultAlign) {
        ptr = ::malloc(bytes);
    } else {
#if defined(_WIN32)
        ptr = _aligned_malloc(bytes, align);
#else
        const size_t eff_align = align < sizeof(void *) ? sizeof(void *) : align;
        if (posix_memalign(&ptr, eff_align, bytes) != 0) ptr = nullptr;
#endif
    }
    if (ptr != nullptr) {
        __atomic_fetch_add(&g_alloc_calls, uint64_t(1), __ATOMIC_SEQ_CST);
        __atomic_fetch_add(&g_live_allocs, int64_t(1), __ATOMIC_SEQ_CST);
    }
    return ptr;
}

void free_bytes(void *ptr, size_t, size_t align) noexcept {
    if (ptr == nullptr) return;
    __atomic_fetch_add(&g_free_calls, uint64_t(1), __ATOMIC_SEQ_CST);
    __atomic_fetch_sub(&g_live_allocs, int64_t(1), __ATOMIC_SEQ_CST);
    if (align <= kDefaultAlign) {
        ::free(ptr);
        return;
    }
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    ::free(ptr);
#endif
}

void *realloc_bytes(void *ptr, size_t old_bytes, size_t new_bytes, size_t align) noexcept {
    if (!is_pow2(align)) return nullptr;
    if (new_bytes == 0) {
        free_bytes(ptr, old_bytes, align);
        return nullptr;
    }
    if (ptr == nullptr) {
        return alloc_bytes(new_bytes, align);
    }
    __atomic_fetch_add(&g_realloc_calls, uint64_t(1), __ATOMIC_SEQ_CST);
    if (align <= kDefaultAlign) {
        return ::realloc(ptr, new_bytes);
    }
    void *next = nullptr;
#if defined(_WIN32)
    next = _aligned_malloc(new_bytes, align);
#else
    const size_t eff_align = align < sizeof(void *) ? sizeof(void *) : align;
    if (posix_memalign(&next, eff_align, new_bytes) != 0) next = nullptr;
#endif
    if (next == nullptr) return nullptr;
    const size_t copy_bytes = old_bytes < new_bytes ? old_bytes : new_bytes;
    if (copy_bytes > 0) {
        ::memcpy(next, ptr, copy_bytes);
    }
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    ::free(ptr);
#endif
    return next;
}

[[noreturn]] void oom_abort() noexcept { __builtin_trap(); }

} // namespace loia

} // extern "C++"
