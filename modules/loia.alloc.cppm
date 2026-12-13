export module loia.alloc;

import loia.core;

export namespace loia {

struct MaxAlign {
    long long a;
    double b;
    long double c;
    void *d;
};

inline constexpr usize default_align = alignof(MaxAlign);

} // namespace loia

export extern "C++" {

    namespace loia {

    [[nodiscard]] void *alloc_bytes(usize bytes, usize align = default_align) noexcept;

    [[nodiscard]] void *realloc_bytes(void *ptr, usize old_bytes, usize new_bytes, usize align = default_align) noexcept;

    void free_bytes(void *ptr, usize bytes = 0, usize align = default_align) noexcept;

    } // namespace loia

} // extern "C++"

// Preserve the allocator provider's 0.21 no-argument termination hook. Only
// the location-aware overload is visible to importers.
extern "C++" {
namespace loia {
[[noreturn]] void oom_abort() noexcept;
} // namespace loia
}

namespace loia::detail {

[[noreturn]] inline void terminate_oom() noexcept { loia::oom_abort(); }

} // namespace loia::detail

export namespace loia {

[[noreturn]] inline void oom_abort(SourceLocation loc = SourceLocation::current()) noexcept {
    detail::report_oom(loc);
    detail::terminate_oom();
}

template <class T>
[[nodiscard]] inline T *alloc_array(usize n) noexcept {
    if (n == 0) return nullptr;
    if (n > (~usize(0)) / sizeof(T)) return nullptr;
    return static_cast<T *>(alloc_bytes(n * sizeof(T), alignof(T)));
}

template <class T>
    requires(TriviallyRelocatable<T>)
[[nodiscard]] inline T *realloc_array(T *ptr, usize old_n, usize new_n) noexcept {
    if (old_n > (~usize(0)) / sizeof(T)) return nullptr;
    if (new_n == 0) {
        free_bytes(ptr, old_n * sizeof(T), alignof(T));
        return nullptr;
    }
    if (new_n > (~usize(0)) / sizeof(T)) return nullptr;
    return static_cast<T *>(realloc_bytes(ptr, old_n * sizeof(T), new_n * sizeof(T), alignof(T)));
}

template <class T>
inline void free_array(T *ptr, usize n) noexcept {
    free_bytes(ptr, n * sizeof(T), alignof(T));
}

} // namespace loia
