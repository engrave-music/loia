#pragma once

// Zero-header runtime and debug assertion macros (`LOIA_ASSERT`, `LOIA_DEBUG_ASSERT`).
// Both expand to `void` expressions usable in statements and `constexpr` functions.
// Avoids `<assert.h>` (which pulls `<stdlib.h>` on MinGW and libc++ wrappers).

namespace loia::macro_rt {

inline constexpr __UINT32_TYPE__ abi_version = 1;

[[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept;

} // namespace loia::macro_rt

namespace loia::detail {

[[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept;

} // namespace loia::detail

#include "loia/macros/assert.h"
