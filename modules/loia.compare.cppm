module;

// Opt-in C++20/23 three-way comparison support for defaulted `operator<=>` and
// built-in `<=>` expressions.
//
// On libc++, includes only `<__compare/ordering.h>` (~85% smaller than
// `<compare>`) while preserving exact ABI, inline namespace, hardening tags,
// and full coexistence with `<compare>` and other STL headers. Falls back to
// `<compare>` on other standard libraries.
//
// Scope: provides `std::partial_ordering`, `std::weak_ordering`,
// `std::strong_ordering`, their comparison operators against literal `0`, and
// `loia::{PartialOrdering, WeakOrdering, StrongOrdering}` aliases.
//
// Intentionally NOT re-exported by `loia` so core loia remains
// `-nostdinc -nostdinc++`.

#if __has_include(<__compare/ordering.h>)
#include <__compare/ordering.h>
#else
#include <compare>
#endif

export module loia.compare;

export namespace std {

using std::partial_ordering;
using std::strong_ordering;
using std::weak_ordering;

} // namespace std

export namespace loia {

using PartialOrdering = std::partial_ordering;
using WeakOrdering = std::weak_ordering;
using StrongOrdering = std::strong_ordering;

} // namespace loia
