#pragma once

namespace loia {

namespace types {

using i8 = __INT8_TYPE__;
using i16 = __INT16_TYPE__;
using i32 = __INT32_TYPE__;
using i64 = __INT64_TYPE__;
using u8 = __UINT8_TYPE__;
using u16 = __UINT16_TYPE__;
using u32 = __UINT32_TYPE__;
using u64 = __UINT64_TYPE__;
using isize = __PTRDIFF_TYPE__;
using usize = __SIZE_TYPE__;
using iptr = __INTPTR_TYPE__;
using uptr = __UINTPTR_TYPE__;
using f32 = float;
using f64 = double;

} // namespace types

using types::i8;
using types::i16;
using types::i32;
using types::i64;
using types::u8;
using types::u16;
using types::u32;
using types::u64;
using types::isize;
using types::usize;
using types::iptr;
using types::uptr;
using types::f32;
using types::f64;

using size_t = usize;
using ptrdiff_t = isize;
using nullptr_t = decltype(nullptr);

static_assert(sizeof(f32) == 4 && sizeof(f64) == 8, "loia::f32/f64 require IEEE 32/64-bit floats");

} // namespace loia
