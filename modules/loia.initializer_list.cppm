module;

// Opt-in thin re-export of `<initializer_list>` for compiler-magic braced-init
// overloads (`loia::InitList<T>` / `std::initializer_list<T>`).
//
// Kept as a direct include of `<initializer_list>` (~48 preprocessed lines on
// libc++) to preserve exact ABI layout and ODR coexistence with STL/test TUs.
//
// Intentionally NOT re-exported by `loia` so core loia remains
// `-nostdinc -nostdinc++`.

#include <initializer_list>

export module loia.initializer_list;

export namespace std {

#if !defined(_MSVC_STL_VERSION)
using std::begin;
using std::end;
#endif
using std::initializer_list;

} // namespace std

export namespace loia {

template <class T>
using InitList = std::initializer_list<T>;

} // namespace loia
