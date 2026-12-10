module;

// Internal IEEE-754 binary32/binary64 shortest round-trip serializer adapted from Victor Zverovich's zmij library:
//   https://github.com/vitaut/zmij
//
// MIT License
// Copyright (c) 2025 - present, Victor Zverovich
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
//
// Adaptation notes for engrave-music/loia:
// - Supports both f32 (binary32) and f64 (binary64), finite inputs only (caller handles NaN/Inf).
// - Output format matches std::to_chars(..., std::chars_format::general):
//   fixed notation for -4 <= sci_exp < 6, lowercase 'e', explicit '+'/'-' sign,
//   minimum 2-digit exponent width (e.g. e+06, e-05), "-0" for -0.0.
// - Always uses full lookup tables for peak throughput.

#if defined(__SSE2__) && !defined(LOIA_ZMIJ_DISABLE_SIMD)
#define LOIA_ZMIJ_USE_SSE2 1
#define LOIA_ZMIJ_USE_NEON 0
#if defined(__SSE4_1__) || defined(__AVX__)
#include <smmintrin.h>
#define LOIA_ZMIJ_SSE4_1 1
#else
#include <emmintrin.h>
#define LOIA_ZMIJ_SSE4_1 0
#endif
#elif defined(__aarch64__) && !defined(LOIA_ZMIJ_DISABLE_SIMD)
#include <arm_neon.h>
#define LOIA_ZMIJ_USE_SSE2 0
#define LOIA_ZMIJ_USE_NEON 1
#define LOIA_ZMIJ_SSE4_1 0
#else
#define LOIA_ZMIJ_USE_SSE2 0
#define LOIA_ZMIJ_USE_NEON 0
#define LOIA_ZMIJ_SSE4_1 0
#endif

module loia.internal.charconv;

import loia.core;

namespace loia::detail::charconv::zmij {

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "loia::detail::charconv::zmij requires little-endian byte order");

namespace {

__extension__ using u128 = unsigned __int128;

struct U128Pair {
    u64 hi;
    u64 lo;
};

struct alignas(16) Vec128Const {
    u64 w0;
    u64 w1;
};

// IEEE-754 binary64 constants.
inline constexpr i32 kNumSigBits64 = 52;
inline constexpr i32 kExpMask64 = 0x7FF;
inline constexpr i32 kExpBias64 = 1023;
inline constexpr i32 kExpOffset64 = kExpBias64 + kNumSigBits64; // 1075
inline constexpr u64 kImplicitBit64 = u64{1} << kNumSigBits64;
inline constexpr i32 kMaxDigits10_64 = 17;
inline constexpr u64 kThreshold64 = 1'000'000'000'000'000ULL; // 10^15

// IEEE-754 binary32 constants.
inline constexpr i32 kNumSigBits32 = 23;
inline constexpr i32 kExpMask32 = 0xFF;
inline constexpr i32 kExpBias32 = 127;
inline constexpr i32 kExpOffset32 = kExpBias32 + kNumSigBits32; // 150
inline constexpr u32 kImplicitBit32 = u32{1} << kNumSigBits32;
inline constexpr i32 kMaxDigits10_32 = 9;
inline constexpr i64 kThreshold32 = 10'000'000LL; // 10^7

inline constexpr i32 kMinFixedDecExp = -4;
inline constexpr i32 kMaxFixedDecExp = 5; // Matches std::chars_format::general (-4 <= sci_exp < 6).
inline constexpr i32 kMinDecExp = -324;   // 5e-324 (DBL_TRUE_MIN)
inline constexpr i32 kMaxDecExp = 308;    // 1.7976931348623157e+308 (DBL_MAX)

inline constexpr u64 kBiasedHalf = (u64{1} << 63) + 6ULL;

inline constexpr i32 kDiv10kExp = 40;
inline constexpr u32 kDiv10kSig = static_cast<u32>((u64{1} << kDiv10kExp) / 10000ULL + 1ULL);
inline constexpr u32 kNeg10k = static_cast<u32>((u64{1} << 32) - 10000ULL);

[[maybe_unused]] inline constexpr i32 kDiv100Exp = 19;
[[maybe_unused]] inline constexpr u32 kDiv100Sig = (1u << kDiv100Exp) / 100u + 1u;
[[maybe_unused]] inline constexpr u32 kNeg100 = (1u << 16) - 100u;

[[maybe_unused]] inline constexpr i32 kDiv10Exp = 10;
[[maybe_unused]] inline constexpr u32 kDiv10Sig = (1u << kDiv10Exp) / 10u + 1u;
[[maybe_unused]] inline constexpr u32 kNeg10 = (1u << 8) - 10u;

inline constexpr u64 kZeros = 0x0101010101010101ULL * static_cast<u64>('0');

constexpr u64 umul128_hi64(u64 x, u64 y) noexcept { return static_cast<u64>((static_cast<u128>(x) * y) >> 64); }

inline u64 umul128_add_hi64(u64 x, u64 y, u64 c) noexcept { return static_cast<u64>((static_cast<u128>(x) * y + c) >> 64); }

inline U128Pair umul192_hi128(u64 x_hi, u64 x_lo, u64 y) noexcept {
    const u128 p = static_cast<u128>(x_hi) * y;
    const u64 p_lo = static_cast<u64>(p);
    const u64 lo = p_lo + static_cast<u64>((static_cast<u128>(x_lo) * y) >> 64);
    return {static_cast<u64>(p >> 64) + static_cast<u64>(lo < p_lo), lo};
}

__attribute__((always_inline)) inline u64 div10(u64 x) noexcept {
    loia::detail::debug_assert(x <= (u64{1} << 62));
    constexpr u64 kDiv10Sig64 = (u64{1} << 63) / 5ULL + 1ULL;
    return umul128_hi64(x, kDiv10Sig64);
}

constexpr i32 compute_dec_exp(i64 bin_exp, bool regular = true) noexcept {
    loia::detail::debug_assert(bin_exp >= -1334 && bin_exp <= 2620);
    constexpr i64 kLog10ThreeOverFourSig = 131'072;
    constexpr i64 kLog10TwoSig = 315'653;
    constexpr i32 kLog10TwoExp = 20;
    return static_cast<i32>((bin_exp * kLog10TwoSig - static_cast<i64>(!regular) * kLog10ThreeOverFourSig) >> kLog10TwoExp);
}

__attribute__((always_inline)) constexpr i32 compute_exp_shift(i64 bin_exp, i32 dec_exp) noexcept {
    loia::detail::debug_assert(dec_exp >= -350 && dec_exp <= 350);
    constexpr i64 kLog2Pow10Sig = 217'707;
    constexpr i32 kLog2Pow10Exp = 16;
    const i64 pow10_bin_exp = (-static_cast<i64>(dec_exp) * kLog2Pow10Sig) >> kLog2Pow10Exp;
    return static_cast<i32>(bin_exp + pow10_bin_exp + 1);
}

inline constexpr u64 kPow10Minor[] = {
    0x8000000000000000ULL, 0xa000000000000000ULL, 0xc800000000000000ULL, 0xfa00000000000000ULL, 0x9c40000000000000ULL,
    0xc350000000000000ULL, 0xf424000000000000ULL, 0x9896800000000000ULL, 0xbebc200000000000ULL, 0xee6b280000000000ULL,
    0x9502f90000000000ULL, 0xba43b74000000000ULL, 0xe8d4a51000000000ULL, 0x9184e72a00000000ULL, 0xb5e620f480000000ULL,
    0xe35fa931a0000000ULL, 0x8e1bc9bf04000000ULL, 0xb1a2bc2ec5000000ULL, 0xde0b6b3a76400000ULL, 0x8ac7230489e80000ULL,
    0xad78ebc5ac620000ULL, 0xd8d726b7177a8000ULL, 0x878678326eac9000ULL, 0xa968163f0a57b400ULL, 0xd3c21bcecceda100ULL,
    0x84595161401484a0ULL, 0xa56fa5b99019a5c8ULL, 0xcecb8f27f4200f3aULL,
};

inline constexpr U128Pair kPow10Major[] = {
    {0xaf8e5410288e1b6fULL, 0x07ecf0ae5ee44ddaULL}, {0xb1442798f49ffb4aULL, 0x99cd11cfdf41779dULL},
    {0xb2fe3f0b8599ef07ULL, 0x861fa7e6dcb4aa15ULL}, {0xb4bca50b065abe63ULL, 0x0fed077a756b53aaULL},
    {0xb67f6455292cbf08ULL, 0x1a3bc84c17b1d543ULL}, {0xb84687c269ef3bfbULL, 0x3d5d514f40eea742ULL},
    {0xba121a4650e4ddebULL, 0x92f34d62616ce413ULL}, {0xbbe226efb628afeaULL, 0x890489f70a55368cULL},
    {0xbdb6b8e905cb600fULL, 0x5400e987bbc1c921ULL}, {0xbf8fdb78849a5f96ULL, 0xde98520472bdd034ULL},
    {0xc16d9a0095928a27ULL, 0x75b7053c0f178294ULL}, {0xc350000000000000ULL, 0x0000000000000000ULL},
    {0xc5371912364ce305ULL, 0x6c28000000000000ULL}, {0xc722f0ef9d80aad6ULL, 0x424d3ad2b7b97ef6ULL},
    {0xc913936dd571c84cULL, 0x03bc3a19cd1e38eaULL}, {0xcb090c8001ab551cULL, 0x5cadf5bfd3072cc6ULL},
    {0xcd036837130890a1ULL, 0x36dba887c37a8c10ULL}, {0xcf02b2c21207ef2eULL, 0x94f967e45e03f4bcULL},
    {0xd106f86e69d785c7ULL, 0xe13336d701beba52ULL}, {0xd31045a8341ca07cULL, 0x1ede48111209a051ULL},
    {0xd51ea6fa85785631ULL, 0x552a74227f3ea566ULL}, {0xd732290fbacaf133ULL, 0xa97c177947ad4096ULL},
    {0xd94ad8b1c7380874ULL, 0x18375281ae7822bcULL},
};

inline constexpr u32 kPow10Fixups[] = {
    0x0a4e363fu, 0x00001840u, 0x00006400u, 0x24200040u, 0x00000000u, 0x0c000000u, 0x82c81380u, 0x5e4ce01fu, 0xd730f60fu, 0x0000001bu,
    0x00000000u, 0xcdf7fffcu, 0x6e8201d8u, 0x40cd3fd1u, 0xdb642501u, 0x00000d0du, 0x14042400u, 0x53713840u, 0x11781db4u, 0x00000000u,
};

struct Pow10SignificandTable {
#if defined(__aarch64__)
    static constexpr bool kSplitTables = true;
#else
    static constexpr bool kSplitTables = false;
#endif
    static constexpr i32 kNumPow10s = 618;
    static constexpr i32 kDecExpMin = -293;

    u64 data[kNumPow10s * 2] = {};

    static constexpr U128Pair compute(u32 i) noexcept {
        constexpr u32 kStride = static_cast<u32>(sizeof(kPow10Minor) / sizeof(*kPow10Minor));
        const u64 m = kPow10Minor[(i + 10u) % kStride];
        const U128Pair h = kPow10Major[(i + 10u) / kStride];

        const u64 h1 = umul128_hi64(h.lo, m);
        const u64 c0 = h.lo * m;
        const u64 c1 = h1 + h.hi * m;
        const u64 c2 = static_cast<u64>(c1 < h1) + umul128_hi64(h.hi, m);

        U128Pair result = (c2 >> 63) != 0 ? U128Pair{c2, c1} : U128Pair{(c2 << 1) | (c1 >> 63), (c1 << 1) | (c0 >> 63)};
        result.lo -= (kPow10Fixups[i >> 5] >> (i & 31u)) & 1u;
        return result;
    }

    constexpr Pow10SignificandTable() noexcept {
        for (i32 i = 0; i < kNumPow10s; ++i) {
            const U128Pair result = compute(static_cast<u32>(i));
            if constexpr (kSplitTables) {
                data[kNumPow10s - i - 1] = result.hi;
                data[kNumPow10s * 2 - i - 1] = result.lo;
            } else {
                data[i * 2] = result.hi;
                data[i * 2 + 1] = result.lo;
            }
        }
    }

    constexpr U128Pair operator[](i32 dec_exp) const noexcept {
        const i32 i = dec_exp - kDecExpMin;
        loia::detail::debug_assert(i >= 0 && i < kNumPow10s);
        if constexpr (!kSplitTables) {
            return {data[i * 2], data[i * 2 + 1]};
        } else {
            const u64 *hi = data + kNumPow10s + kDecExpMin - 1;
            const u64 *lo = hi + kNumPow10s;
            if !consteval {
                __asm__ volatile("" : "+r"(hi), "+r"(lo));
            }
            return {hi[-dec_exp], lo[-dec_exp]};
        }
    }
};

struct ExpShiftTable {
    static constexpr i32 kExtraShift = 6;
    u8 data[kExpMask64 + 1] = {};

    constexpr ExpShiftTable() noexcept {
        for (i32 raw_exp = 0; raw_exp <= kExpMask64; ++raw_exp) {
            i32 bin_exp = raw_exp - kExpOffset64;
            if (raw_exp == 0) ++bin_exp;
            const i32 dec_exp = compute_dec_exp(bin_exp);
            data[raw_exp] = static_cast<u8>(compute_exp_shift(bin_exp, dec_exp + 1) + kExtraShift);
        }
    }
};

inline constexpr ExpShiftTable kExpShifts;

// Pre-encoded exponent suffixes matching std::chars_format::general:
// lowercase 'e', explicit '+'/'-', minimum 2 digits (e.g. "e+06", "e-05", "e+308", "e-324").
// Bits [48..55] store the suffix length (4 or 5); bytes [0..4] store ASCII bytes in little-endian order.
struct ExpStringTable {
    static constexpr i32 kOffset = -kMinDecExp;
    static constexpr usize kSize = static_cast<usize>(kMaxDecExp - kMinDecExp + 1);
    u64 data[kSize] = {};

    constexpr ExpStringTable() noexcept {
        for (i32 e = kMinDecExp; e <= kMaxDecExp; ++e) {
            const u64 abs_e = static_cast<u64>(e >= 0 ? e : -e);
            const u64 sign = static_cast<u64>(e >= 0 ? '+' : '-');
            u64 packed = static_cast<u64>('e') | (sign << 8);
            u64 len = 0;
            if (abs_e >= 100u) {
                const u64 d0 = abs_e / 100u + '0';
                const u64 d1 = (abs_e / 10u) % 10u + '0';
                const u64 d2 = abs_e % 10u + '0';
                packed |= (d0 << 16) | (d1 << 24) | (d2 << 32);
                len = 5u;
            } else {
                const u64 d0 = abs_e / 10u + '0';
                const u64 d1 = abs_e % 10u + '0';
                packed |= (d0 << 16) | (d1 << 24);
                len = 4u;
            }
            data[static_cast<usize>(e + kOffset)] = (len << 48) | packed;
        }
    }
};

inline constexpr ExpStringTable kExpStrings;

// Branchless fixed-point layout table for dec_exp in [kMinFixedDecExp, kMaxFixedDecExp] ([-4, 5]).
struct DecExpFormatTable {
    static constexpr i32 kNumEntries = kMaxFixedDecExp - kMinFixedDecExp + 1;

    struct Entry {
        u8 start_pos;
        u8 point_pos;
        u8 shift_pos;
        u8 exp_pos[kMaxDigits10_64];
    };

    Entry data[kNumEntries] = {};

    constexpr DecExpFormatTable() noexcept {
        for (i32 dec_exp = kMinFixedDecExp; dec_exp <= kMaxFixedDecExp; ++dec_exp) {
            Entry &e = data[dec_exp - kMinFixedDecExp];
            const bool neg_fixed = dec_exp < 0;
            e.start_pos = static_cast<u8>(neg_fixed ? 1 - dec_exp : 0);
            e.point_pos = static_cast<u8>(neg_fixed ? 1 : 1 + dec_exp);
            e.shift_pos = static_cast<u8>(e.point_pos + static_cast<i32>(!neg_fixed));

            for (i32 s = 1; s <= kMaxDigits10_64; ++s) {
                if (neg_fixed) {
                    e.exp_pos[s - 1] = static_cast<u8>(s);
                } else {
                    e.exp_pos[s - 1] = static_cast<u8>(s > dec_exp + 1 ? s + 1 : dec_exp + 1);
                }
            }
        }
    }

    constexpr const Entry &get(i32 dec_exp) const noexcept {
        loia::detail::debug_assert(dec_exp >= kMinFixedDecExp && dec_exp <= kMaxFixedDecExp);
        return data[dec_exp - kMinFixedDecExp];
    }
};

inline constexpr DecExpFormatTable kDecExpFormats;

struct alignas(64) Constants {
    static constexpr Vec128Const splat64(u64 x) noexcept { return {x, x}; }

    static constexpr Vec128Const splat32(u32 x) noexcept { return splat64((static_cast<u64>(x) << 32) | x); }

    static constexpr Vec128Const splat16(u16 x) noexcept { return splat32((static_cast<u32>(x) << 16) | x); }

    static constexpr u64 pack8(u8 a, u8 b, u8 c, u8 d, u8 e, u8 f, u8 g, u8 h) noexcept {
        return (static_cast<u64>(h) << 56) | (static_cast<u64>(g) << 48) | (static_cast<u64>(f) << 40) | (static_cast<u64>(e) << 32) |
               (static_cast<u64>(d) << 24) | (static_cast<u64>(c) << 16) | (static_cast<u64>(b) << 8) | static_cast<u64>(a);
    }

#if LOIA_ZMIJ_USE_NEON
    u64 threshold = kThreshold64;
    u64 biased_half = kBiasedHalf;
    u64 mul_const = 0xabcc77118461cefdULL;
    u64 hundred_million = 100'000'000ULL;
    alignas(16) i32 multipliers32[4] = {
        static_cast<i32>(kDiv10kSig),
        -10000 + 0x10000,
        static_cast<i32>(kDiv100Sig << 12),
        static_cast<i32>(kNeg100),
    };
    alignas(16) i16 multipliers16[8] = {
        static_cast<i16>(0xce0), static_cast<i16>(kNeg10), 0, 0, 0, 0, 0, 0,
    };
#elif LOIA_ZMIJ_USE_SSE2
    Vec128Const div100 = splat32(kDiv100Sig);
    Vec128Const div10 = splat16(static_cast<u16>((1u << 16) / 10u + 1u));
#if LOIA_ZMIJ_SSE4_1
    Vec128Const neg100 = splat32(kNeg100);
    Vec128Const neg10 = splat16(static_cast<u16>(kNeg10));
    Vec128Const bswap = {pack8(15, 14, 13, 12, 11, 10, 9, 8), pack8(7, 6, 5, 4, 3, 2, 1, 0)};
#else
    Vec128Const hundred = splat32(100u);
    Vec128Const moddiv10 = splat16(static_cast<u16>(10u * (1u << 8) - 1u));
#endif
    Vec128Const div10k = splat64(kDiv10kSig);
    Vec128Const neg10k = splat64(kNeg10k);
    Vec128Const zeros = splat64(kZeros);
#endif

    alignas(64) Pow10SignificandTable pow10_significands;
};

inline constexpr Constants kConsts;

struct DecDigits32 {
    u64 digits;
    i32 num_digits;
};

struct DecDigits64 {
#if LOIA_ZMIJ_USE_SSE2
    __m128i digits;
#elif LOIA_ZMIJ_USE_NEON
    uint16x8_t digits;
#else
    U128Pair digits;
#endif
    i32 num_digits;
};

struct Bcd8Result {
    u64 bcd;
    i32 len;
};

#if LOIA_ZMIJ_USE_SSE2

__attribute__((always_inline)) inline __m128i load_m128(const Vec128Const &v) noexcept {
    return _mm_load_si128(reinterpret_cast<const __m128i *>(&v));
}

__attribute__((always_inline)) inline __m128i to_bcd_4x4(__m128i y, const Constants &c) noexcept {
    const __m128i div100 = load_m128(c.div100);
    const __m128i div10 = load_m128(c.div10);
#if LOIA_ZMIJ_SSE4_1
    const __m128i neg100 = load_m128(c.neg100);
    const __m128i neg10 = load_m128(c.neg10);
    const __m128i z = _mm_add_epi64(y, _mm_mullo_epi32(neg100, _mm_srli_epi32(_mm_mulhi_epu16(y, div100), 3)));
    return _mm_add_epi16(z, _mm_mullo_epi16(neg10, _mm_mulhi_epu16(z, div10)));
#else
    const __m128i hundred = load_m128(c.hundred);
    const __m128i moddiv10 = load_m128(c.moddiv10);
    const __m128i y_div_100 = _mm_srli_epi16(_mm_mulhi_epu16(y, div100), 3);
    const __m128i y_mod_100 = _mm_sub_epi16(y, _mm_mullo_epi16(y_div_100, hundred));
    const __m128i z = _mm_or_si128(_mm_slli_epi32(y_mod_100, 16), y_div_100);
    return _mm_sub_epi16(_mm_slli_epi16(z, 8), _mm_mullo_epi16(moddiv10, _mm_mulhi_epu16(z, div10)));
#endif
}

__attribute__((always_inline)) inline Bcd8Result to_bcd8(u64 abcdefgh, const Constants &c) noexcept {
#if LOIA_ZMIJ_SSE4_1
    const u64 abcd_efgh = abcdefgh + static_cast<u64>(kNeg10k) * ((abcdefgh * kDiv10kSig) >> kDiv10kExp);
    const u64 unshuffled_bcd = static_cast<u64>(_mm_cvtsi128_si64(to_bcd_4x4(_mm_set_epi64x(0, static_cast<i64>(abcd_efgh)), c)));
    const i32 len = unshuffled_bcd ? 8 - (__builtin_ctzll(unshuffled_bcd) / 8) : 0;
    return {__builtin_bswap64(unshuffled_bcd), len};
#else
    const u64 abcd_efgh = (abcdefgh << 32) - ((10000ULL << 32) - 1ULL) * ((abcdefgh * kDiv10kSig) >> kDiv10kExp);
    const u64 bcd = static_cast<u64>(_mm_cvtsi128_si64(to_bcd_4x4(_mm_set_epi64x(0, static_cast<i64>(abcd_efgh)), c)));
    const i32 len = static_cast<i32>((70u - static_cast<u32>(__builtin_clzll((bcd << 1) | 1ULL))) / 8u);
    return {bcd, len};
#endif
}

__attribute__((always_inline)) inline DecDigits64 to_digits64(u64 value, const Constants &c) noexcept {
    const u32 hi8 = static_cast<u32>(value / 100'000'000ULL);
    const u32 lo8 = static_cast<u32>(value % 100'000'000ULL);

    const __m128i div10k = load_m128(c.div10k);
    const __m128i neg10k = load_m128(c.neg10k);
    const __m128i zeros = load_m128(c.zeros);

    const __m128i x = _mm_set_epi64x(static_cast<i64>(hi8), static_cast<i64>(lo8));
    const __m128i y = _mm_add_epi64(x, _mm_mul_epu32(neg10k, _mm_srli_epi64(_mm_mul_epu32(x, div10k), kDiv10kExp)));
    const __m128i unshuffled_bcd = to_bcd_4x4(y, c);
#if LOIA_ZMIJ_SSE4_1
    const __m128i bcd = _mm_shuffle_epi8(unshuffled_bcd, load_m128(c.bswap));
#else
    const __m128i bcd = _mm_shuffle_epi32(unshuffled_bcd, _MM_SHUFFLE(0, 1, 2, 3));
#endif
    const u64 mask = static_cast<u64>(static_cast<u32>(_mm_movemask_epi8(_mm_cmpgt_epi8(bcd, _mm_setzero_si128()))));
    const i32 len = 63 - __builtin_clzll((mask << 1) | 1ULL);
    return {_mm_or_si128(bcd, zeros), len};
}

#elif LOIA_ZMIJ_USE_NEON

__attribute__((always_inline)) inline uint8x16_t to_bcd_4x4_neon(int32x4_t quads, const Constants &c) noexcept {
    __asm__("" : "+w"(quads));
    const int32x4_t mul32 = vld1q_s32(c.multipliers32);
    const int16x8_t mul16 = vld1q_s16(c.multipliers16);
    const int32x4_t q100 = vqdmulhq_laneq_s32(quads, mul32, 2);
    const int16x8_t pairs2 = vreinterpretq_s16_s32(vmlaq_laneq_s32(quads, q100, mul32, 3));
    const int16x8_t q10 = vqdmulhq_laneq_s16(pairs2, mul16, 0);
    return vreinterpretq_u8_s16(vmlaq_laneq_s16(pairs2, q10, mul16, 1));
}

__attribute__((always_inline)) inline Bcd8Result to_bcd8(u64 abcdefgh, const Constants &c) noexcept {
    const u64 abcd_efgh_64 = abcdefgh + static_cast<u64>(kNeg10k) * ((abcdefgh * kDiv10kSig) >> kDiv10kExp);
    const int32x4_t abcd_efgh = vcombine_s32(vreinterpret_s32_u64(vcreate_u64(abcd_efgh_64)), vdup_n_s32(0));
    const uint8x16_t digits_128 = to_bcd_4x4_neon(abcd_efgh, c);
    const uint8x8_t digits = vget_low_u8(digits_128);
    const u64 bcd = vget_lane_u64(vreinterpret_u64_u8(vrev64_u8(digits)), 0);
    const i32 len = static_cast<i32>((70u - static_cast<u32>(__builtin_clzll((bcd << 1) | 1ULL))) / 8u);
    return {bcd, len};
}

__attribute__((always_inline)) inline DecDigits64 to_digits64(u64 value, const Constants &c) noexcept {
    u64 hundred_million = c.hundred_million;
    __asm__("" : "+r"(hundred_million));

    const u64 hi8 = static_cast<u64>((static_cast<u128>(value) * c.mul_const) >> 90);
    const u64 lo8 = value - hi8 * hundred_million;

    const int32x4_t mul32 = vld1q_s32(c.multipliers32);
    const int32x2_t hi8_lo8 = vreinterpret_s32_u64(vcreate_u64((lo8 << 32) | hi8));
    const int32x2_t q10k = vreinterpret_s32_u32(vshr_n_u32(vreinterpret_u32_s32(vqdmulh_laneq_s32(hi8_lo8, mul32, 0)), 9));
    const int32x2_t pairs4 = vmla_laneq_s32(hi8_lo8, q10k, mul32, 1);

    const int32x4_t quads = vreinterpretq_s32_u32(vmovl_u16(vreinterpret_u16_s32(pairs4)));
    const uint8x16_t unshuffled = to_bcd_4x4_neon(quads, c);

    const uint8x16_t digits = vrev64q_u8(unshuffled);
    const uint16x8_t ascii = vaddq_u16(vreinterpretq_u16_u8(digits), vreinterpretq_u16_s8(vdupq_n_s8('0')));
    const uint16x8_t is_nz = vreinterpretq_u16_u8(vcgtq_s8(vreinterpretq_s8_u8(digits), vdupq_n_s8(0)));
    const u64 zeroes = vget_lane_u64(vreinterpret_u64_u8(vshrn_n_u16(is_nz, 4)), 0);
    loia::detail::debug_assert(zeroes != 0);
    return {ascii, 16 - (__builtin_clzll(zeroes) >> 2)};
}

#else

inline Bcd8Result to_bcd8(u64 abcdefgh, const Constants &) noexcept {
    const u64 abcd_efgh = abcdefgh + static_cast<u64>(kNeg10k) * ((abcdefgh * kDiv10kSig) >> kDiv10kExp);
    const u64 ab_cd_ef_gh = abcd_efgh + static_cast<u64>(kNeg100) * (((abcd_efgh * kDiv100Sig) >> kDiv100Exp) & 0x7f0000007fULL);
    const u64 a_b_c_d_e_f_g_h = ab_cd_ef_gh + static_cast<u64>(kNeg10) * (((ab_cd_ef_gh * kDiv10Sig) >> kDiv10Exp) & 0xf000f000f000fULL);
    const u64 bcd = __builtin_bswap64(a_b_c_d_e_f_g_h);
    const i32 len = static_cast<i32>((70u - static_cast<u32>(__builtin_clzll((bcd << 1) | 1ULL))) / 8u);
    return {bcd, len};
}

__attribute__((always_inline)) inline DecDigits64 to_digits64(u64 value, const Constants &c) noexcept {
    const u32 hi8 = static_cast<u32>(value / 100'000'000ULL);
    const u32 lo8 = static_cast<u32>(value % 100'000'000ULL);
    const Bcd8Result hi = to_bcd8(hi8, c);
    if (lo8 == 0) return {{hi.bcd + kZeros, kZeros}, hi.len};
    const Bcd8Result lo = to_bcd8(lo8, c);
    return {{hi.bcd + kZeros, lo.bcd + kZeros}, 8 + lo.len};
}

#endif

__attribute__((always_inline)) inline DecDigits32 to_digits32(u64 value, const Constants &c) noexcept {
    const Bcd8Result r = to_bcd8(value, c);
    return {r.bcd + kZeros, r.len};
}

struct ToDecimalResult {
    i64 sig;
    i32 exp;
    i32 last_digit;
    bool has_last_digit;
};

__attribute__((always_inline)) inline ToDecimalResult to_decimal_f64(u64 bin_sig, i64 raw_exp, bool regular, const Constants &c) noexcept {
    const i64 bin_exp = raw_exp - kExpOffset64;
    i32 dec_exp = compute_dec_exp(bin_exp);
    const u64 even = 1ULL - (bin_sig & 1ULL);
    constexpr i32 kExtraShift = ExpShiftTable::kExtraShift;

    if (!regular) [[unlikely]] {
        const i32 irregular_dec_exp = compute_dec_exp(bin_exp, false);
        const i32 shift = compute_exp_shift(bin_exp, irregular_dec_exp + 1) + kExtraShift;
        loia::detail::debug_assert(shift >= 0 && shift <= kExtraShift + 1);
        const U128Pair pow10 = c.pow10_significands[-irregular_dec_exp - 1];
        const U128Pair p = umul192_hi128(pow10.hi, pow10.lo, bin_sig << shift);

        i64 integral = static_cast<i64>(p.hi >> kExtraShift);
        const u64 fractional = (p.hi << (64 - kExtraShift)) | (p.lo >> kExtraShift);

        const u64 half_ulp = pow10.hi >> (kExtraShift + 1 - shift);
        const bool round_up = half_ulp > ~u64{0} - fractional;
        const bool round_down = (half_ulp >> 1) > fractional;
        integral += static_cast<i64>(round_up);

        i32 digit = static_cast<i32>(umul128_add_hi64(fractional, 10ULL, (u64{1} << 63) - 1ULL));
        const i32 lo = static_cast<i32>(umul128_add_hi64(fractional - (half_ulp >> 1), 10ULL, ~u64{0}));
        if (digit < lo) digit = lo;
        return {integral, irregular_dec_exp, digit, !round_up && !round_down};
    }

    const i32 shift = static_cast<i32>(kExpShifts.data[static_cast<usize>(bin_exp + kExpOffset64)]);
    loia::detail::debug_assert(shift >= 0 && shift <= kExtraShift + 1);
    __asm__("" : "+r"(dec_exp));
    const U128Pair pow10 = c.pow10_significands[-dec_exp - 1];
    const U128Pair p = umul192_hi128(pow10.hi, pow10.lo, bin_sig << shift);

    i64 integral = static_cast<i64>(p.hi >> kExtraShift);
    const u64 fractional = (p.hi << (64 - kExtraShift)) | (p.lo >> kExtraShift);
    const u64 half_ulp = (pow10.hi >> (kExtraShift + 1 - shift)) + even;
    const bool round_up = (fractional + half_ulp) < fractional;
    const bool round_down = half_ulp > fractional;
    integral += static_cast<i64>(round_up);

#if LOIA_ZMIJ_USE_NEON
    const u64 biased_half = c.biased_half;
#else
    const u64 biased_half = kBiasedHalf;
#endif
    i32 digit = static_cast<i32>(umul128_add_hi64(fractional, 10ULL, biased_half));
    if (fractional == (u64{1} << 62)) [[unlikely]] {
        // Exact dyadic midpoint 0.25 * 10 = 2.5 rounds to even (2); biased_half rounds up to 3.
        digit = 2;
    }
    return {integral, dec_exp, digit, !round_up && !round_down};
}

__attribute__((always_inline)) inline ToDecimalResult to_decimal_f32(u32 bin_sig, i64 raw_exp, bool regular, const Constants &c) noexcept {
    const i64 bin_exp = raw_exp - kExpOffset32;
    const i32 dec_exp = compute_dec_exp(bin_exp);
    const u64 even = 1ULL - static_cast<u64>(bin_sig & 1u);
    constexpr i32 kExtraShift = ExpShiftTable::kExtraShift;

    if (!regular) [[unlikely]] {
        const i32 irregular_dec_exp = compute_dec_exp(bin_exp, false);
        const i32 shift = compute_exp_shift(bin_exp, irregular_dec_exp + 1) + kExtraShift;
        loia::detail::debug_assert(shift >= 0 && shift <= kExtraShift + 1);
        const U128Pair pow10 = c.pow10_significands[-irregular_dec_exp - 1];
        const U128Pair p = umul192_hi128(pow10.hi, pow10.lo, static_cast<u64>(bin_sig) << shift);

        i64 integral = static_cast<i64>(p.hi >> kExtraShift);
        const u64 fractional = (p.hi << (64 - kExtraShift)) | (p.lo >> kExtraShift);

        const u64 half_ulp = pow10.hi >> (kExtraShift + 1 - shift);
        const bool round_up = half_ulp > ~u64{0} - fractional;
        const bool round_down = (half_ulp >> 1) > fractional;
        integral += static_cast<i64>(round_up);

        i32 digit = static_cast<i32>(umul128_add_hi64(fractional, 10ULL, (u64{1} << 63) - 1ULL));
        const i32 lo = static_cast<i32>(umul128_add_hi64(fractional - (half_ulp >> 1), 10ULL, ~u64{0}));
        if (digit < lo) digit = lo;
        return {integral, irregular_dec_exp, digit, !round_up && !round_down};
    }

    constexpr i32 kFloatExtraShift = 34;
    const i32 shift = compute_exp_shift(bin_exp, dec_exp + 1) + kFloatExtraShift;
    loia::detail::debug_assert(shift >= 30 && shift <= 37);
    const u64 pow10_hi = c.pow10_significands[-dec_exp - 1].hi;
    const u64 p = umul128_hi64(pow10_hi + 1ULL, static_cast<u64>(bin_sig) << shift);

    i64 integral = static_cast<i64>(p >> kFloatExtraShift);
    const u64 fractional = p & ((u64{1} << kFloatExtraShift) - 1ULL);

    const u64 half_ulp = (pow10_hi >> (65 - shift)) + even;
    const bool round_up = ((fractional + half_ulp) >> kFloatExtraShift) != 0;
    const bool round_down = half_ulp > fractional;
    integral += static_cast<i64>(round_up);

    const u64 prod = fractional * 10ULL;
    i32 digit = static_cast<i32>(prod >> kFloatExtraShift);
    const u64 rem = prod & ((u64{1} << kFloatExtraShift) - 1ULL);
    digit += static_cast<i32>(rem > (u64{1} << (kFloatExtraShift - 1)) || (rem == (u64{1} << (kFloatExtraShift - 1)) && (digit & 1)));
    return {integral, dec_exp, digit, !round_up && !round_down};
}

} // namespace

// Formats a finite IEEE-754 f64 into buffer using Zmij, matching std::to_chars(..., general).
// Caller must guarantee finite value and at least kDoubleBufferSize (32) writable bytes at buffer.
char *write_f64(char *buffer, f64 value) noexcept {
    const u64 bits = __builtin_bit_cast(u64, value);
    const i32 bin_exp = static_cast<i32>((bits << 1) >> (kNumSigBits64 + 1));
    const u64 bin_sig = bits & (kImplicitBit64 - 1ULL);
    loia::detail::debug_assert(bin_exp != kExpMask64);

    *buffer = '-';
    buffer += (bits >> 63);

    const Constants *c = &kConsts;
    __asm__("" : "+r"(c));
#if LOIA_ZMIJ_USE_NEON
    const i64 threshold = static_cast<i64>(c->threshold);
#else
    const i64 threshold = static_cast<i64>(kThreshold64);
#endif

    ToDecimalResult dec{};
    if (bin_exp == 0) [[unlikely]] {
        if (bin_sig == 0) {
            *buffer = '0';
            return buffer + 1;
        }
        dec = to_decimal_f64(bin_sig, 1, true, *c);
        i64 dec_sig = dec.sig * 10 + (dec.has_last_digit ? dec.last_digit : 0);
        i32 dec_exp = dec.exp;
        while (dec_sig < threshold) {
            dec_sig *= 10;
            --dec_exp;
        }
        const i64 d = static_cast<i64>(div10(static_cast<u64>(dec_sig)));
        const i32 last_digit = static_cast<i32>(dec_sig - d * 10);
        dec = {d, dec_exp, last_digit, last_digit != 0};
    } else {
        dec = to_decimal_f64(bin_sig | kImplicitBit64, bin_exp, bin_sig != 0, *c);
    }

    const bool extra_digit = dec.sig >= threshold;
    const i32 dec_exp = dec.exp + kMaxDigits10_64 - 2 + static_cast<i32>(extra_digit);

    char *const start = buffer;
    const DecDigits64 dig = to_digits64(static_cast<u64>(dec.sig), *c);
    constexpr i32 kBcdSize = 16;

    if (dec_exp >= kMinFixedDecExp && dec_exp <= kMaxFixedDecExp) {
        __builtin_memcpy(start, &kZeros, 8);
        const DecExpFormatTable::Entry &fmt = kDecExpFormats.get(dec_exp);
        buffer += fmt.start_pos;
        __builtin_memcpy(buffer, &dig.digits, kBcdSize);
        buffer[kBcdSize] = static_cast<char>('0' + (dec.has_last_digit ? dec.last_digit : 0));
        __builtin_memmove(buffer, buffer + static_cast<i32>(!extra_digit), kBcdSize);
        __builtin_memmove(start + fmt.shift_pos, start + fmt.point_pos, kBcdSize);
        start[fmt.point_pos] = '.';
        const i32 num_digits = dec.has_last_digit ? kBcdSize : (dig.num_digits - 1);
        return buffer + fmt.exp_pos[num_digits + static_cast<i32>(extra_digit) - 1];
    }

    buffer += static_cast<i32>(extra_digit);
    __builtin_memcpy(buffer, &dig.digits, kBcdSize);
    buffer[kBcdSize] = static_cast<char>('0' + dec.last_digit);
    buffer += dec.has_last_digit ? (kBcdSize + 1) : dig.num_digits;
    start[0] = start[1];
    start[1] = '.';
    buffer -= static_cast<i32>((buffer - 1) == (start + 1));

    loia::detail::debug_assert(dec_exp >= kMinDecExp && dec_exp <= kMaxDecExp);
    const u64 exp_data = kExpStrings.data[static_cast<usize>(dec_exp + ExpStringTable::kOffset)];
    const i32 len = static_cast<i32>(exp_data >> 48);
    __builtin_memcpy(buffer, &exp_data, 8);
    return buffer + len;
}

// Formats a finite IEEE-754 f32 into buffer using Zmij, matching std::to_chars(..., general).
// Caller must guarantee finite value and at least kFloatBufferSize (32) writable bytes at buffer.
char *write_f32(char *buffer, f32 value) noexcept {
    const u32 bits = __builtin_bit_cast(u32, value);
    const i32 bin_exp = static_cast<i32>((bits << 1) >> (kNumSigBits32 + 1));
    const u32 bin_sig = bits & (kImplicitBit32 - 1u);
    loia::detail::debug_assert(bin_exp != kExpMask32);

    *buffer = '-';
    buffer += (bits >> 31);

    const Constants *c = &kConsts;
    __asm__("" : "+r"(c));

    ToDecimalResult dec{};
    if (bin_exp == 0) [[unlikely]] {
        if (bin_sig == 0) {
            *buffer = '0';
            return buffer + 1;
        }
        dec = to_decimal_f32(bin_sig, 1, true, *c);
        i64 dec_sig = dec.sig * 10 + (dec.has_last_digit ? dec.last_digit : 0);
        i32 dec_exp = dec.exp;
        while (dec_sig < kThreshold32) {
            dec_sig *= 10;
            --dec_exp;
        }
        const i64 d = static_cast<i64>(div10(static_cast<u64>(dec_sig)));
        const i32 last_digit = static_cast<i32>(dec_sig - d * 10);
        dec = {d, dec_exp, last_digit, last_digit != 0};
    } else {
        dec = to_decimal_f32(bin_sig | kImplicitBit32, bin_exp, bin_sig != 0, *c);
    }

    const bool extra_digit = dec.sig >= kThreshold32;
    i32 dec_exp = dec.exp + kMaxDigits10_32 - 2 + static_cast<i32>(extra_digit);
    if (dec.sig < 1'000'000) [[unlikely]] {
        dec.sig = 10 * dec.sig + (dec.has_last_digit ? dec.last_digit : 0);
        dec.has_last_digit = false;
        --dec_exp;
    }

    char *const start = buffer;
    const DecDigits32 dig = to_digits32(static_cast<u64>(dec.sig), *c);
    constexpr i32 kBcdSize = 8;

    if (dec_exp >= kMinFixedDecExp && dec_exp <= kMaxFixedDecExp) {
        __builtin_memcpy(start, &kZeros, 8);
        const DecExpFormatTable::Entry &fmt = kDecExpFormats.get(dec_exp);
        buffer += fmt.start_pos;
        __builtin_memcpy(buffer, &dig.digits, kBcdSize);
        buffer[kBcdSize] = static_cast<char>('0' + (dec.has_last_digit ? dec.last_digit : 0));
        __builtin_memmove(buffer, buffer + static_cast<i32>(!extra_digit), kBcdSize);
        __builtin_memmove(start + fmt.shift_pos, start + fmt.point_pos, kBcdSize);
        start[fmt.point_pos] = '.';
        const i32 num_digits = dec.has_last_digit ? kBcdSize : (dig.num_digits - 1);
        return buffer + fmt.exp_pos[num_digits + static_cast<i32>(extra_digit) - 1];
    }

    buffer += static_cast<i32>(extra_digit);
    __builtin_memcpy(buffer, &dig.digits, kBcdSize);
    buffer[kBcdSize] = static_cast<char>('0' + dec.last_digit);
    buffer += dec.has_last_digit ? (kBcdSize + 1) : dig.num_digits;
    start[0] = start[1];
    start[1] = '.';
    buffer -= static_cast<i32>((buffer - 1) == (start + 1));

    loia::detail::debug_assert(dec_exp >= kMinDecExp && dec_exp <= kMaxDecExp);
    const u64 exp_data = kExpStrings.data[static_cast<usize>(dec_exp + ExpStringTable::kOffset)];
    const i32 len = static_cast<i32>(exp_data >> 48);
    __builtin_memcpy(buffer, &exp_data, 8);
    return buffer + len;
}

} // namespace loia::detail::charconv::zmij

#undef LOIA_ZMIJ_SSE4_1
#undef LOIA_ZMIJ_USE_NEON
#undef LOIA_ZMIJ_USE_SSE2
