#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <malloc.h>
#endif

import loia.core;

namespace loia { namespace {

union MaxAlign {
    long long ll;
    long double ld;
    void *p;
};

constexpr usize kDefaultAlign = alignof(MaxAlign);

constexpr bool is_power_of_two(usize x) noexcept { return x != 0 && (x & (x - 1)) == 0; }

}} // namespace loia

extern "C++" {

namespace loia {

void free_bytes(void *ptr, usize, usize align) noexcept;

void *alloc_bytes(usize bytes, usize align) noexcept {
    if (bytes == 0) return nullptr;
    if (!is_power_of_two(align)) return nullptr;
    if (align <= kDefaultAlign) {
        return ::malloc(bytes);
    }
#if defined(_WIN32)
    return _aligned_malloc(bytes, align);
#else
    const usize eff_align = align < sizeof(void *) ? sizeof(void *) : align;
    void *ptr = nullptr;
    if (posix_memalign(&ptr, eff_align, bytes) != 0) return nullptr;
    return ptr;
#endif
}

void *realloc_bytes(void *ptr, usize old_bytes, usize new_bytes, usize align) noexcept {
    if (!is_power_of_two(align)) return nullptr;
    if (new_bytes == 0) {
        free_bytes(ptr, old_bytes, align);
        return nullptr;
    }
    if (ptr == nullptr) {
        return alloc_bytes(new_bytes, align);
    }
    if (align <= kDefaultAlign) {
        return ::realloc(ptr, new_bytes);
    }
    void *next = alloc_bytes(new_bytes, align);
    if (next == nullptr) return nullptr;
    const usize copy_bytes = old_bytes < new_bytes ? old_bytes : new_bytes;
    if (copy_bytes > 0) {
        ::memcpy(next, ptr, copy_bytes);
    }
    free_bytes(ptr, old_bytes, align);
    return next;
}

void free_bytes(void *ptr, usize, usize align) noexcept {
    if (ptr == nullptr) return;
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

// loia.alloc has already emitted the caller location before invoking this provider hook.
[[noreturn]] void oom_abort() noexcept { __builtin_trap(); }

} // namespace loia

} // extern "C++"
