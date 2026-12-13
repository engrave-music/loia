#pragma once

// Pure-preprocessor companion header for `loia.core` assertions.
// Contains ONLY macro definitions — zero #include directives and zero C++ declarations.
//
// Avoids raw `__builtin_expect` so expanding `LOIA_ASSERT` / `LOIA_DEBUG_ASSERT` inside a
// named C++23 module purview never collides with glibc's global-module `__builtin_expect`.
// `::loia::macro_rt::assert_fail_at` is `[[noreturn]]`, so the compiler already treats the
// failure branch as cold.

#define LOIA_ASSERT(cond) \
    (static_cast<bool>(cond) ? static_cast<void>(0) : ::loia::macro_rt::assert_fail_at(#cond, ::loia::SourceLocation::current()))

#if defined(NDEBUG)
#define LOIA_DEBUG_ASSERT(cond) (static_cast<void>(0))
#else
#define LOIA_DEBUG_ASSERT(cond) LOIA_ASSERT(cond)
#endif
