#pragma once

// Pure-preprocessor companion header for <loia/assert.h> (and C++23 module consumers).
// Contains ONLY macro definitions — zero #include directives and zero C++ declarations.

#if defined(__GNUC__) || defined(__clang__)
#define LOIA_DETAIL_ASSERT_LIKELY(x) __builtin_expect(static_cast<bool>(x), 1)
#else
#define LOIA_DETAIL_ASSERT_LIKELY(x) static_cast<bool>(x)
#endif

#define LOIA_ASSERT(cond) \
    (LOIA_DETAIL_ASSERT_LIKELY(cond) ? static_cast<void>(0) : ::loia::macro_rt::assert_fail(#cond, __FILE__, __LINE__))

#if defined(NDEBUG)
#define LOIA_DEBUG_ASSERT(cond) (static_cast<void>(0))
#else
#define LOIA_DEBUG_ASSERT(cond) LOIA_ASSERT(cond)
#endif
