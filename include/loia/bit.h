#pragma once

#include "loia/traits.h"
#include "loia/types.h"
#include "loia/utility.h"

namespace loia {

enum class Endian : u8 { Little, Big, Native = __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? Little : Big };

namespace detail {

template <class T>
concept BitUnsigned =
    SameAs<remove_cv_t<T>, unsigned char> || SameAs<remove_cv_t<T>, unsigned short> || SameAs<remove_cv_t<T>, unsigned int> ||
    SameAs<remove_cv_t<T>, unsigned long> || SameAs<remove_cv_t<T>, unsigned long long>;

} // namespace detail

template <detail::BitUnsigned T>
[[nodiscard]] constexpr int popcount(T x) noexcept {
    return __builtin_popcountg(x);
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr int countr_zero(T x) noexcept {
    return __builtin_ctzg(x, static_cast<int>(sizeof(T) * 8));
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr int countl_zero(T x) noexcept {
    return __builtin_clzg(x, static_cast<int>(sizeof(T) * 8));
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr int countr_one(T x) noexcept {
    return loia::countr_zero(static_cast<T>(~x));
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr int countl_one(T x) noexcept {
    return loia::countl_zero(static_cast<T>(~x));
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr int bit_width(T x) noexcept {
    return static_cast<int>(sizeof(T) * 8) - loia::countl_zero(x);
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr bool has_single_bit(T x) noexcept {
    return loia::popcount(x) == 1;
}

// An unrepresentable next power of two yields zero.
template <detail::BitUnsigned T>
[[nodiscard]] constexpr T bit_ceil(T x) noexcept {
    if (x <= 1) return T{1};
    const int shift = loia::bit_width(static_cast<T>(x - 1));
    return shift == static_cast<int>(sizeof(T) * 8) ? T{0} : static_cast<T>(T{1} << shift);
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr T bit_floor(T x) noexcept {
    return x == 0 ? T{0} : static_cast<T>(T{1} << (loia::bit_width(x) - 1));
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr T rotl(T x, int s) noexcept {
    constexpr unsigned width = sizeof(T) * 8;
    return __builtin_stdc_rotate_left(x, static_cast<unsigned>(s) % width);
}

template <detail::BitUnsigned T>
[[nodiscard]] constexpr T rotr(T x, int s) noexcept {
    constexpr unsigned width = sizeof(T) * 8;
    return __builtin_stdc_rotate_right(x, static_cast<unsigned>(s) % width);
}

template <Integral T>
    requires(sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8)
[[nodiscard]] constexpr T byteswap(T x) noexcept {
    if constexpr (sizeof(T) == 1) return x;
    if constexpr (sizeof(T) == 2) return loia::bit_cast<T>(__builtin_bswap16(loia::bit_cast<u16>(x)));
    if constexpr (sizeof(T) == 4) return loia::bit_cast<T>(__builtin_bswap32(loia::bit_cast<u32>(x)));
    if constexpr (sizeof(T) == 8) return loia::bit_cast<T>(__builtin_bswap64(loia::bit_cast<u64>(x)));
}

} // namespace loia
