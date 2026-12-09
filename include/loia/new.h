#pragma once

// Opt-in language-support bridge for C++20 destroying delete (`std::destroying_delete_t`)
// and global placement `::operator new(size_t, void *)` / `::operator delete(void *, void *)`.
// On libc++ (pinned xclang toolchain), pulls only `<__new/destroying_delete_t.h>` and
// `<__new/placement_new_delete.h>` (~88% smaller than `<new>`), falling back to `<new>`
// on other standard libraries. Not included by `<loia/loia.h>`.

#if defined(__clang__) && defined(__has_include)
#if __has_include(<__new/destroying_delete_t.h>) && __has_include(<__new/placement_new_delete.h>)
#include <__new/destroying_delete_t.h>
#include <__new/placement_new_delete.h>
#else
#include <new>
#endif
#else
#include <new>
#endif

namespace loia {

using DestroyingDeleteT = std::destroying_delete_t;
inline constexpr DestroyingDeleteT destroying_delete = std::destroying_delete;

} // namespace loia
