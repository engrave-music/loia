#pragma once

// Zero-header runtime and debug assertion macros (`LOIA_ASSERT`, `LOIA_DEBUG_ASSERT`).
// Both expand to `void` expressions usable in statements and `constexpr` functions.
// Avoids `<assert.h>` (which pulls `<stdlib.h>` on MinGW and libc++ wrappers).

namespace loia::detail {

[[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept;

} // namespace loia::detail

#if defined(__GNUC__) || defined(__clang__)
#define LOIA_DETAIL_ASSERT_LIKELY(x) __builtin_expect(static_cast<bool>(x), 1)
#else
#define LOIA_DETAIL_ASSERT_LIKELY(x) static_cast<bool>(x)
#endif

#define LOIA_ASSERT(cond) (LOIA_DETAIL_ASSERT_LIKELY(cond) ? static_cast<void>(0) : ::loia::detail::assert_fail(#cond, __FILE__, __LINE__))

#if defined(NDEBUG)
#define LOIA_DEBUG_ASSERT(cond) (static_cast<void>(0))
#else
#define LOIA_DEBUG_ASSERT(cond) LOIA_ASSERT(cond)
#endif
