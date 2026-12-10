module loia.text;

import loia.core;
import loia.mem;
import loia.internal.charconv;

namespace loia {

namespace {

constexpr u8 kDigitTable[256] = {
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0,   1,   2,   3,
    4,   5,   6,   7,   8,   9,   255, 255, 255, 255, 255, 255, 255, 10,  11,  12,  13,  14,  15,  16,  17,  18,  19,  20,  21,  22,
    23,  24,  25,  26,  27,  28,  29,  30,  31,  32,  33,  34,  35,  255, 255, 255, 255, 255, 255, 10,  11,  12,  13,  14,  15,  16,
    17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,  32,  33,  34,  35,  255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
};

constexpr char kLowerDigits36[] = "0123456789abcdefghijklmnopqrstuvwxyz";

struct IntScanResult {
    u64 mag;
    const char *end;
    bool neg;
    bool overflow;
    bool valid;
};

IntScanResult scan_int_raw(StrView s, int radix, bool allow_minus) noexcept {
    IntScanResult out{};
    if (radix < 2 || radix > 36 || s.empty()) return out;

    const char *p = s.data();
    const char *const last = p + s.size();
    bool neg = false;
    if (allow_minus && *p == '-') {
        neg = true;
        ++p;
        if (p == last) return out;
    }

    const u64 max_mag = allow_minus ? (neg ? (u64{1} << 63) : ((u64{1} << 63) - 1ULL)) : ~u64{0};

    if (radix == 10) {
        if (static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0') >= 10u) return out;
        while (p < last && *p == '0') ++p;

        const u64 limit_div = max_mag / 10ULL;
        const u64 limit_rem = max_mag % 10ULL;
        u64 mag = 0;
        bool overflow = false;

        while (p < last) {
            const u32 d = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
            if (d >= 10u) break;
            if (!overflow) {
                if (mag > limit_div || (mag == limit_div && d > limit_rem)) {
                    overflow = true;
                } else {
                    mag = mag * 10ULL + d;
                }
            }
            ++p;
        }
        return IntScanResult{mag, p, neg, overflow, true};
    }

    const u32 r32 = static_cast<u32>(radix);
    if (kDigitTable[static_cast<u8>(*p)] >= r32) return out;
    while (p < last && *p == '0') ++p;

    const u64 r = static_cast<u64>(r32);
    const u64 limit_div = max_mag / r;
    const u64 limit_rem = max_mag % r;
    u64 mag = 0;
    bool overflow = false;

    while (p < last) {
        const u32 d = kDigitTable[static_cast<u8>(*p)];
        if (d >= r32) break;
        if (!overflow) {
            if (mag > limit_div || (mag == limit_div && d > limit_rem)) {
                overflow = true;
            } else {
                mag = mag * r + d;
            }
        }
        ++p;
    }
    return IntScanResult{mag, p, neg, overflow, true};
}

usize format_uint_radix(char *tmp_end, u64 mag, bool neg, int radix) noexcept {
    char *p = tmp_end;
    if (mag == 0) {
        *--p = '0';
    } else if (radix == 16) {
        u64 v = mag;
        while (v != 0) {
            *--p = kLowerDigits36[v & 15u];
            v >>= 4;
        }
    } else if (radix == 2) {
        u64 v = mag;
        while (v != 0) {
            *--p = static_cast<char>('0' + (v & 1u));
            v >>= 1;
        }
    } else if (radix == 8) {
        u64 v = mag;
        while (v != 0) {
            *--p = static_cast<char>('0' + (v & 7u));
            v >>= 3;
        }
    } else {
        const u64 r = static_cast<u64>(radix);
        u64 v = mag;
        while (v != 0) {
            const u64 q = v / r;
            *--p = kLowerDigits36[v - q * r];
            v = q;
        }
    }
    if (neg) *--p = '-';
    return static_cast<usize>(tmp_end - p);
}

// --- Pure-integer exact decimal-to-binary conversion (Nigel Tao / Eisel-Lemire decimal shift) ---

// 768 significant digits distinguish every IEEE-754 binary64 midpoint (longest is (2^53-1)*2^-1075 = 768 digits);
// 800 retained digits during binary shifts add 32 guard digits so truncation can never cross any midpoint.
constexpr i32 kMaxInputDigits = 768;
constexpr i32 kMaxDecimalDigits = 800;
constexpr i32 kLeftShiftPad = 20;
constexpr i32 kDecimalBufSize = kMaxDecimalDigits + kLeftShiftPad + 4;
constexpr i32 kMaxBinShift = 60;
constexpr i64 kMaxAbsExp = 1'000'000'000'000'000LL; // 10^15: saturates only far beyond any representable magnitude.

struct IeeeFormat {
    i32 mant_bits;     // Total significand bits including implicit bit (53 for f64, 24 for f32).
    i32 exp_bits;      // Exponent field width (11 for f64, 8 for f32).
    i32 exp_bias;      // Exponent bias (1023 for f64, 127 for f32).
    i32 min_exp;       // Minimum normal binary exponent (-1022 for f64, -126 for f32).
    i32 max_exp;       // Maximum normal binary exponent (1023 for f64, 127 for f32).
    i32 infinite_exp;  // Biased exponent for Inf/NaN (2047 for f64, 255 for f32).
    i32 min_dec_point; // decimal_point <= min_dec_point is guaranteed underflow to 0.
    i32 max_dec_point; // decimal_point >= max_dec_point is guaranteed overflow to inf.
};

constexpr IeeeFormat kF64Format{53, 11, 1023, -1022, 1023, 2047, -324, 310};
constexpr IeeeFormat kF32Format{24, 8, 127, -126, 127, 255, -46, 40};

// Represents 0.digits[0]digits[1]...digits[num_digits-1] * 10^decimal_point (digits[0] != 0 when num_digits > 0).
struct Decimal {
    u8 digits[kDecimalBufSize];
    i32 num_digits = 0;
    i32 decimal_point = 0;
    bool truncated = false;
};

void decimal_right_shift(Decimal &d, i32 shift) noexcept {
    detail::debug_assert(shift >= 1 && shift <= kMaxBinShift);
    const u64 divisor = u64{1} << shift;
    const u64 mask = divisor - 1ULL;

    i32 read = 0;
    u64 n = 0;
    while (n < divisor) {
        const u64 digit = (read < d.num_digits) ? static_cast<u64>(d.digits[read]) : 0ULL;
        n = n * 10ULL + digit;
        ++read;
    }
    d.decimal_point -= (read - 1);

    i32 write = 0;
    d.digits[write++] = static_cast<u8>(n >> shift);
    n &= mask;

    while (read < d.num_digits) {
        n = n * 10ULL + static_cast<u64>(d.digits[read++]);
        const u8 q = static_cast<u8>(n >> shift);
        n &= mask;
        if (write < kMaxDecimalDigits) {
            d.digits[write++] = q;
        } else if (q != 0) {
            d.truncated = true;
        }
    }

    while (n != 0) {
        if (write >= kMaxDecimalDigits) {
            d.truncated = true;
            break;
        }
        n *= 10ULL;
        const u8 q = static_cast<u8>(n >> shift);
        n &= mask;
        d.digits[write++] = q;
    }

    while (write > 0 && d.digits[write - 1] == 0) {
        --write;
    }
    d.num_digits = write;
}

void decimal_left_shift(Decimal &d, i32 shift) noexcept {
    detail::debug_assert(shift >= 1 && shift <= kMaxBinShift);
    detail::debug_assert(d.num_digits > 0 && d.num_digits <= kMaxDecimalDigits);

    i32 read = d.num_digits - 1;
    i32 write = read + kLeftShiftPad;
    u64 carry = 0;
    for (; read >= 0; --read, --write) {
        const u64 n = (static_cast<u64>(d.digits[read]) << shift) + carry;
        carry = n / 10ULL;
        d.digits[write] = static_cast<u8>(n - carry * 10ULL);
    }
    while (carry != 0) {
        const u64 q = carry / 10ULL;
        d.digits[write--] = static_cast<u8>(carry - q * 10ULL);
        carry = q;
    }

    const i32 start = write + 1;
    const i32 added = kLeftShiftPad - start;
    i32 new_len = d.num_digits + added;
    while (new_len > 0 && d.digits[start + new_len - 1] == 0) {
        --new_len;
    }
    if (new_len > kMaxDecimalDigits) {
        d.truncated = true;
        new_len = kMaxDecimalDigits;
        while (new_len > 0 && d.digits[start + new_len - 1] == 0) {
            --new_len;
        }
    }
    __builtin_memmove(d.digits, d.digits + start, static_cast<usize>(new_len));
    d.num_digits = new_len;
    d.decimal_point += added;
}

Expected<u64, ParseNumError> decimal_to_ieee_bits(Decimal &d, const IeeeFormat &fmt, bool neg) noexcept {
    const u64 sign_bit = neg ? (u64{1} << (fmt.mant_bits + fmt.exp_bits - 1)) : 0ULL;
    if (d.num_digits == 0) {
        return sign_bit;
    }
    if (d.decimal_point <= fmt.min_dec_point) {
        return Unexpected(ParseNumError::Underflow);
    }
    if (d.decimal_point >= fmt.max_dec_point) {
        return Unexpected(ParseNumError::Overflow);
    }

    // Scale d into [1, 2) by powers of 2, strictly monotonically (right-only if >= 2, left-only if < 1).
    i32 exp2 = 0;
    while (d.decimal_point > 0) {
        if (d.decimal_point == 1 && d.digits[0] == 1) break;
        i32 shift = 1;
        if (d.decimal_point == 1) {
            shift = d.digits[0] >= 8 ? 3 : (d.digits[0] >= 4 ? 2 : 1);
        } else {
            // 217705 / 65536 = 3.3219146 < log2(10), so 2^shift <= 10^(dp - 1) never overshoots below 1.0.
            shift = static_cast<i32>((static_cast<i64>(d.decimal_point - 1) * 217705LL) >> 16);
            if (shift < 1) shift = 1;
            if (shift > kMaxBinShift) shift = kMaxBinShift;
        }
        decimal_right_shift(d, shift);
        exp2 += shift;
    }
    while (d.decimal_point <= 0) {
        i32 shift = 1;
        if (d.decimal_point == 0) {
            shift = d.digits[0] >= 5 ? 1 : (d.digits[0] >= 2 ? 2 : 3);
        } else {
            shift = static_cast<i32>((static_cast<i64>(-d.decimal_point) * 217705LL) >> 16);
            if (shift < 1) shift = 1;
            if (shift > kMaxBinShift) shift = kMaxBinShift;
        }
        decimal_left_shift(d, shift);
        exp2 -= shift;
    }
    detail::debug_assert(d.decimal_point == 1 && d.digits[0] == 1);

    if (exp2 > fmt.max_exp) {
        return Unexpected(ParseNumError::Overflow);
    }

    i32 ieee_exp = 0;
    if (exp2 >= fmt.min_exp) {
        ieee_exp = exp2 + fmt.exp_bias;
        decimal_left_shift(d, fmt.mant_bits - 1);
    } else {
        ieee_exp = 0;
        const i32 sub_shift = exp2 - fmt.min_exp + (fmt.mant_bits - 1);
        if (sub_shift < -1) {
            return Unexpected(ParseNumError::Underflow);
        }
        if (sub_shift == -1) {
            // d is in [1, 2); value is d * 0.5 in [0.5, 1.0). Exact 0.5 rounds to even (0 -> Underflow).
            if (d.num_digits == 1 && d.digits[0] == 1 && !d.truncated) {
                return Unexpected(ParseNumError::Underflow);
            }
            return sign_bit | 1ULL;
        }
        if (sub_shift > 0) {
            decimal_left_shift(d, sub_shift);
        }
    }

    u64 m = 0;
    for (i32 i = 0; i < d.decimal_point; ++i) {
        m = m * 10ULL + (i < d.num_digits ? static_cast<u64>(d.digits[i]) : 0ULL);
    }

    bool round_up = false;
    if (d.decimal_point < d.num_digits) {
        const u8 half_digit = d.digits[d.decimal_point];
        if (half_digit > 5u) {
            round_up = true;
        } else if (half_digit == 5u) {
            if (d.num_digits > d.decimal_point + 1 || d.truncated) {
                round_up = true;
            } else {
                round_up = (m & 1ULL) != 0;
            }
        }
    }
    if (round_up) {
        ++m;
    }

    if (ieee_exp == 0) {
        if (m == (u64{1} << (fmt.mant_bits - 1))) {
            ieee_exp = 1;
            m = 0;
        }
    } else if (m == (u64{1} << fmt.mant_bits)) {
        m >>= 1;
        ++ieee_exp;
        if (ieee_exp >= fmt.infinite_exp) {
            return Unexpected(ParseNumError::Overflow);
        }
    }

    const u64 mant_mask = (u64{1} << (fmt.mant_bits - 1)) - 1ULL;
    return sign_bit | (static_cast<u64>(ieee_exp) << (fmt.mant_bits - 1)) | (m & mant_mask);
}

Expected<u64, ParseNumError> exact_from_mantissa(u64 mantissa, i64 exp10, bool neg, const IeeeFormat &fmt) noexcept {
    if (mantissa == 0) {
        return neg ? (u64{1} << (fmt.mant_bits + fmt.exp_bits - 1)) : 0ULL;
    }
    Decimal d;
    u8 rev[20];
    i32 count = 0;
    u64 v = mantissa;
    while (v != 0) {
        const u64 q = v / 10ULL;
        rev[count++] = static_cast<u8>(v - q * 10ULL);
        v = q;
    }
    for (i32 i = 0; i < count; ++i) {
        d.digits[i] = rev[count - 1 - i];
    }
    i32 n = count;
    while (n > 0 && d.digits[n - 1] == 0) --n;
    d.num_digits = n;
    d.truncated = false;

    const i64 dp64 = static_cast<i64>(count) + exp10;
    if (dp64 <= fmt.min_dec_point) return Unexpected(ParseNumError::Underflow);
    if (dp64 >= fmt.max_dec_point) return Unexpected(ParseNumError::Overflow);
    d.decimal_point = static_cast<i32>(dp64);
    return decimal_to_ieee_bits(d, fmt, neg);
}

Expected<u64, ParseNumError> exact_from_span(const char *first, const char *last, const IeeeFormat &fmt) noexcept {
    if (first >= last) return Unexpected(ParseNumError::Invalid);
    const char *p = first;
    bool neg = false;
    if (*p == '-') {
        neg = true;
        ++p;
    }

    Decimal d;
    i64 int_sig_digits = 0;
    i64 leading_frac_zeros = 0;
    bool has_any_digit = false;

    while (p < last && *p == '0') {
        has_any_digit = true;
        ++p;
    }
    while (p < last) {
        const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
        if (dig >= 10u) break;
        has_any_digit = true;
        ++int_sig_digits;
        if (d.num_digits < kMaxInputDigits) {
            d.digits[d.num_digits++] = static_cast<u8>(dig);
        } else if (dig != 0u) {
            d.truncated = true;
        }
        ++p;
    }

    if (p < last && *p == '.') {
        ++p;
        if (d.num_digits == 0) {
            while (p < last && *p == '0') {
                has_any_digit = true;
                ++leading_frac_zeros;
                ++p;
            }
        }
        while (p < last) {
            const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
            if (dig >= 10u) break;
            has_any_digit = true;
            if (d.num_digits < kMaxInputDigits) {
                d.digits[d.num_digits++] = static_cast<u8>(dig);
            } else if (dig != 0u) {
                d.truncated = true;
            }
            ++p;
        }
    }

    if (!has_any_digit) return Unexpected(ParseNumError::Invalid);

    i64 exp_val = 0;
    if (p < last && (*p == 'e' || *p == 'E')) {
        ++p;
        bool exp_neg = false;
        if (p < last && (*p == '+' || *p == '-')) {
            exp_neg = (*p == '-');
            ++p;
        }
        if (p >= last || static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0') >= 10u) {
            return Unexpected(ParseNumError::Invalid);
        }
        while (p < last) {
            const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
            if (dig >= 10u) break;
            if (exp_val < kMaxAbsExp) {
                exp_val = exp_val * 10LL + static_cast<i64>(dig);
            }
            ++p;
        }
        if (exp_neg) exp_val = -exp_val;
    }

    if (p != last) return Unexpected(ParseNumError::Invalid);

    while (d.num_digits > 0 && d.digits[d.num_digits - 1] == 0) {
        --d.num_digits;
    }
    if (d.num_digits == 0) {
        return neg ? (u64{1} << (fmt.mant_bits + fmt.exp_bits - 1)) : 0ULL;
    }

    const i64 dp64 = (int_sig_digits > 0 ? int_sig_digits : -leading_frac_zeros) + exp_val;
    if (dp64 <= fmt.min_dec_point) return Unexpected(ParseNumError::Underflow);
    if (dp64 >= fmt.max_dec_point) return Unexpected(ParseNumError::Overflow);
    d.decimal_point = static_cast<i32>(dp64);
    return decimal_to_ieee_bits(d, fmt, neg);
}

struct FloatScanResult {
    u64 mantissa;
    i64 exp10;
    const char *end;
    bool neg;
    bool truncated;
    bool valid;
};

FloatScanResult scan_float_prefix(StrView s) noexcept {
    FloatScanResult out{};
    if (s.empty()) return out;

    const char *p = s.data();
    const char *const last = p + s.size();
    bool neg = false;
    if (*p == '-') {
        neg = true;
        ++p;
        if (p == last) return out;
    }

    u64 mantissa = 0;
    i32 sig_digits = 0;
    i64 digit_exp10 = 0;
    bool truncated = false;
    bool has_any_digit = false;

    while (p < last && *p == '0') {
        has_any_digit = true;
        ++p;
    }
    while (p < last) {
        const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
        if (dig >= 10u) break;
        has_any_digit = true;
        if (sig_digits < 19) {
            mantissa = mantissa * 10ULL + dig;
            ++sig_digits;
        } else {
            ++digit_exp10;
            if (dig != 0u) truncated = true;
        }
        ++p;
    }

    if (p < last && *p == '.') {
        ++p;
        if (sig_digits == 0) {
            while (p < last && *p == '0') {
                has_any_digit = true;
                --digit_exp10;
                ++p;
            }
        }
        while (p < last) {
            const u32 dig = static_cast<u32>(static_cast<u8>(*p)) - static_cast<u32>('0');
            if (dig >= 10u) break;
            has_any_digit = true;
            if (sig_digits < 19) {
                mantissa = mantissa * 10ULL + dig;
                ++sig_digits;
                --digit_exp10;
            } else if (dig != 0u) {
                truncated = true;
            }
            ++p;
        }
    }

    if (!has_any_digit) return out;

    const char *valid_end = p;
    i64 raw_exp = 0;
    if (p < last && (*p == 'e' || *p == 'E')) {
        const char *q = p + 1;
        bool exp_neg = false;
        if (q < last && (*q == '+' || *q == '-')) {
            exp_neg = (*q == '-');
            ++q;
        }
        if (q < last && static_cast<u32>(static_cast<u8>(*q)) - static_cast<u32>('0') < 10u) {
            while (q < last) {
                const u32 dig = static_cast<u32>(static_cast<u8>(*q)) - static_cast<u32>('0');
                if (dig >= 10u) break;
                if (raw_exp < kMaxAbsExp) {
                    raw_exp = raw_exp * 10LL + static_cast<i64>(dig);
                }
                ++q;
            }
            if (exp_neg) raw_exp = -raw_exp;
            valid_end = q;
        }
    }

    return FloatScanResult{mantissa, digit_exp10 + raw_exp, valid_end, neg, truncated, true};
}

struct HexFloatScanResult {
    u64 sig;
    i64 exp2;
    const char *end;
    bool neg;
    bool sticky;
    bool valid;
};

inline void append_hex_nibble(u64 &sig, i32 &filled_bits, bool &sticky, u32 d) noexcept {
    if (filled_bits <= 60) {
        sig |= static_cast<u64>(d) << static_cast<u32>(60 - filled_bits);
        filled_bits += 4;
    } else if (filled_bits < 64) {
        const u32 rem = static_cast<u32>(64 - filled_bits);
        const u32 drop = 4u - rem;
        sig |= static_cast<u64>(d >> drop);
        if ((d & ((1u << drop) - 1u)) != 0u) sticky = true;
        filled_bits = 64;
    } else if (d != 0u) {
        sticky = true;
    }
}

HexFloatScanResult scan_hex_float_prefix(StrView s) noexcept {
    HexFloatScanResult out{};
    if (s.empty()) return out;

    const char *p = s.data();
    const char *const last = p + s.size();
    bool neg = false;
    if (*p == '-') {
        neg = true;
        ++p;
        if (p == last) return out;
    }

    u64 sig = 0;
    i32 filled_bits = 0;
    i64 msb_exp2 = 0;
    bool sticky = false;
    bool has_any_digit = false;

    while (p < last && *p == '0') {
        has_any_digit = true;
        ++p;
    }
    while (p < last) {
        const u32 d = kDigitTable[static_cast<u8>(*p)];
        if (d >= 16u) break;
        has_any_digit = true;
        if (filled_bits == 0) {
            const i32 d_bits = 32 - __builtin_clz(d);
            sig = static_cast<u64>(d) << static_cast<u32>(64 - d_bits);
            filled_bits = d_bits;
            msb_exp2 = static_cast<i64>(d_bits - 1);
        } else {
            msb_exp2 += 4;
            append_hex_nibble(sig, filled_bits, sticky, d);
        }
        ++p;
    }

    if (p < last && *p == '.') {
        ++p;
        if (filled_bits == 0) {
            i64 frac_zeros = 0;
            while (p < last && *p == '0') {
                has_any_digit = true;
                ++frac_zeros;
                ++p;
            }
            if (p < last) {
                const u32 d = kDigitTable[static_cast<u8>(*p)];
                if (d < 16u) {
                    has_any_digit = true;
                    const i32 d_bits = 32 - __builtin_clz(d);
                    sig = static_cast<u64>(d) << static_cast<u32>(64 - d_bits);
                    filled_bits = d_bits;
                    msb_exp2 = -4LL * (frac_zeros + 1LL) + static_cast<i64>(d_bits - 1);
                    ++p;
                }
            }
        }
        while (p < last) {
            const u32 d = kDigitTable[static_cast<u8>(*p)];
            if (d >= 16u) break;
            has_any_digit = true;
            append_hex_nibble(sig, filled_bits, sticky, d);
            ++p;
        }
    }

    if (!has_any_digit) return out;

    const char *valid_end = p;
    i64 raw_exp = 0;
    if (p < last && (*p == 'p' || *p == 'P')) {
        const char *q = p + 1;
        bool exp_neg = false;
        if (q < last && (*q == '+' || *q == '-')) {
            exp_neg = (*q == '-');
            ++q;
        }
        if (q < last && static_cast<u32>(static_cast<u8>(*q)) - static_cast<u32>('0') < 10u) {
            while (q < last) {
                const u32 dig = static_cast<u32>(static_cast<u8>(*q)) - static_cast<u32>('0');
                if (dig >= 10u) break;
                if (raw_exp < kMaxAbsExp) {
                    raw_exp = raw_exp * 10LL + static_cast<i64>(dig);
                }
                ++q;
            }
            if (exp_neg) raw_exp = -raw_exp;
            valid_end = q;
        }
    }

    return HexFloatScanResult{sig, msb_exp2 + raw_exp, valid_end, neg, sticky, true};
}

Expected<u64, ParseNumError> hex_float_to_ieee_bits(const HexFloatScanResult &scan, const IeeeFormat &fmt) noexcept {
    const u64 sign_bit = scan.neg ? (u64{1} << (fmt.mant_bits + fmt.exp_bits - 1)) : 0ULL;
    if (scan.sig == 0ULL) {
        return sign_bit;
    }
    if (scan.exp2 > fmt.max_exp) {
        return Unexpected(ParseNumError::Overflow);
    }
    if (scan.exp2 >= fmt.min_exp) {
        const u32 shift = static_cast<u32>(64 - fmt.mant_bits);
        u64 m = scan.sig >> shift;
        const u64 rem = scan.sig & ((u64{1} << shift) - 1ULL);
        const u64 half = u64{1} << (shift - 1u);
        const bool round_up = (rem > half) || (rem == half && (scan.sticky || ((m & 1ULL) != 0ULL)));
        i32 ieee_exp = static_cast<i32>(scan.exp2) + fmt.exp_bias;
        if (round_up) {
            ++m;
            if (m == (u64{1} << fmt.mant_bits)) {
                m >>= 1;
                ++ieee_exp;
                if (ieee_exp >= fmt.infinite_exp) {
                    return Unexpected(ParseNumError::Overflow);
                }
            }
        }
        const u64 mant_mask = (u64{1} << (fmt.mant_bits - 1)) - 1ULL;
        return sign_bit | (static_cast<u64>(ieee_exp) << (fmt.mant_bits - 1)) | (m & mant_mask);
    }

    // Subnormal range: exp2 in [min_exp - mant_bits, min_exp - 1].
    if (scan.exp2 < static_cast<i64>(fmt.min_exp - fmt.mant_bits)) {
        return Unexpected(ParseNumError::Underflow);
    }
    const u32 shift = static_cast<u32>((64 - fmt.mant_bits) + (fmt.min_exp - static_cast<i32>(scan.exp2)));
    if (shift == 64u) {
        // Bit 63 of scan.sig is the exact halfway bit to the smallest subnormal (0 is even).
        if ((scan.sig & ((u64{1} << 63) - 1ULL)) != 0ULL || scan.sticky) {
            return sign_bit | 1ULL;
        }
        return Unexpected(ParseNumError::Underflow);
    }
    u64 m = scan.sig >> shift;
    const u64 rem = scan.sig & ((u64{1} << shift) - 1ULL);
    const u64 half = u64{1} << (shift - 1u);
    const bool round_up = (rem > half) || (rem == half && (scan.sticky || ((m & 1ULL) != 0ULL)));
    if (round_up) {
        ++m;
    }
    // If m carries to (1 << (mant_bits - 1)), bit (mant_bits - 1) sets biased_exp = 1 (min normal).
    return sign_bit | m;
}

// --- Pure-integer exact IEEE-754 formatted float output (Fixed / Scientific / General) ---

consteval auto make_pow5_u64_table() noexcept {
    struct Table {
        u64 v[28];
    } t{};

    t.v[0] = 1ULL;
    for (int i = 1; i < 28; ++i) {
        t.v[i] = t.v[i - 1] * 5ULL;
    }
    return t;
}

constexpr auto kPow5U64 = make_pow5_u64_table();

consteval auto make_pow10_u64_table() noexcept {
    struct Table {
        u64 v[20];
    } t{};

    t.v[0] = 1ULL;
    for (int i = 1; i < 20; ++i) {
        t.v[i] = t.v[i - 1] * 10ULL;
    }
    return t;
}

constexpr auto kPow10U64 = make_pow10_u64_table();

struct SpanSink {
    char *data = nullptr;
    usize cap = 0;
    usize len = 0;
    bool overflow = false;

    void put(char c) noexcept {
        if (len < cap) {
            data[len++] = c;
        } else {
            overflow = true;
        }
    }

    void put_n(const char *s, usize n) noexcept {
        if (n == 0) return;
        if (n <= cap - len) {
            __builtin_memcpy(data + len, s, n);
            len += n;
        } else {
            overflow = true;
        }
    }

    void put_repeat(usize count, char c) noexcept {
        if (count == 0) return;
        if (count <= cap - len) {
            __builtin_memset(data + len, static_cast<unsigned char>(c), count);
            len += count;
        } else {
            overflow = true;
        }
    }
};

struct StrBufSink {
    StrBuf *out = nullptr;

    void put(char c) { out->push_back(c); }

    void put_n(const char *s, usize n) {
        if (n > 0) out->append(s, n);
    }

    void put_repeat(usize count, char c) {
        if (count > 0) out->append_repeated(c, count);
    }
};

// Exact positive decimal value = (digits[0].digits[1..num_digits-1]) * 10^exp10.
// Max exact decimal digits of any IEEE-754 binary64 (sig * 5^1074) is 767; 800 provides headroom.
struct ExactDecimal {
    char digits[800];
    i32 num_digits = 0;
    i32 exp10 = 0;
};

// Rounds exact decimal d (no trailing zeros) to keep64 significant digits using round-half-to-even.
// Returns false iff the rounded value is zero (only possible when keep64 <= 0).
bool round_decimal(ExactDecimal &d, i64 keep64) noexcept {
    if (keep64 < 0) {
        d.num_digits = 0;
        return false;
    }
    if (keep64 == 0) {
        const bool round_up = (d.digits[0] > '5') || (d.digits[0] == '5' && d.num_digits > 1);
        if (!round_up) {
            d.num_digits = 0;
            return false;
        }
        d.digits[0] = '1';
        d.num_digits = 1;
        d.exp10 += 1;
        return true;
    }
    if (keep64 >= static_cast<i64>(d.num_digits)) {
        return true;
    }
    const i32 keep = static_cast<i32>(keep64);
    const char next_dig = d.digits[keep];
    bool round_up = false;
    if (next_dig > '5') {
        round_up = true;
    } else if (next_dig == '5') {
        if (d.num_digits > keep + 1) {
            round_up = true;
        } else {
            round_up = ((d.digits[keep - 1] - '0') & 1) != 0;
        }
    }
    d.num_digits = keep;
    if (round_up) {
        i32 i = keep - 1;
        while (i >= 0 && d.digits[i] == '9') {
            d.digits[i] = '0';
            --i;
        }
        if (i >= 0) {
            d.digits[i] = static_cast<char>(d.digits[i] + 1);
        } else {
            d.digits[0] = '1';
            d.num_digits = 1;
            d.exp10 += 1;
        }
    }
    return true;
}

template <class Sink>
void emit_fixed(Sink &sink, const ExactDecimal &d, bool is_zero, i32 precision, bool alt) {
    if (is_zero) {
        sink.put('0');
        if (precision > 0) {
            sink.put('.');
            sink.put_repeat(static_cast<usize>(precision), '0');
        } else if (alt) {
            sink.put('.');
        }
        return;
    }
    const i32 nd = d.num_digits;
    if (d.exp10 >= 0) {
        const i32 int_digits = d.exp10 + 1;
        const i32 avail_int = nd < int_digits ? nd : int_digits;
        sink.put_n(d.digits, static_cast<usize>(avail_int));
        if (int_digits > avail_int) {
            sink.put_repeat(static_cast<usize>(int_digits - avail_int), '0');
        }
        if (precision > 0) {
            sink.put('.');
            const i32 frac_avail = nd > int_digits ? (nd - int_digits) : 0;
            const i32 frac_copy = frac_avail < precision ? frac_avail : precision;
            if (frac_copy > 0) {
                sink.put_n(d.digits + int_digits, static_cast<usize>(frac_copy));
            }
            if (precision > frac_copy) {
                sink.put_repeat(static_cast<usize>(precision - frac_copy), '0');
            }
        } else if (alt) {
            sink.put('.');
        }
    } else {
        sink.put('0');
        if (precision > 0) {
            sink.put('.');
            const i32 lead_zeros = -d.exp10 - 1;
            const i32 z = lead_zeros < precision ? lead_zeros : precision;
            sink.put_repeat(static_cast<usize>(z), '0');
            const i32 rem_frac = precision - z;
            const i32 copy_n = nd < rem_frac ? nd : rem_frac;
            if (copy_n > 0) {
                sink.put_n(d.digits, static_cast<usize>(copy_n));
            }
            if (rem_frac > copy_n) {
                sink.put_repeat(static_cast<usize>(rem_frac - copy_n), '0');
            }
        } else if (alt) {
            sink.put('.');
        }
    }
}

template <class Sink>
void emit_scientific(Sink &sink, const ExactDecimal &d, bool is_zero, i32 precision, bool upper, bool alt, bool strip_trailing_zeros) {
    if (is_zero) {
        sink.put('0');
        if (!strip_trailing_zeros && precision > 0) {
            sink.put('.');
            sink.put_repeat(static_cast<usize>(precision), '0');
        } else if (alt) {
            sink.put('.');
        }
        sink.put(upper ? 'E' : 'e');
        sink.put_n("+00", 3);
        return;
    }

    sink.put(d.digits[0]);
    if (strip_trailing_zeros) {
        const i64 max_digits = static_cast<i64>(precision) + 1LL;
        i32 last_nz = static_cast<i64>(d.num_digits) < max_digits ? d.num_digits : static_cast<i32>(max_digits);
        while (last_nz > 1 && d.digits[last_nz - 1] == '0') {
            --last_nz;
        }
        if (last_nz > 1) {
            sink.put('.');
            sink.put_n(d.digits + 1, static_cast<usize>(last_nz - 1));
        } else if (alt) {
            sink.put('.');
        }
    } else {
        if (precision > 0) {
            sink.put('.');
            const i32 avail = d.num_digits > 1 ? (d.num_digits - 1) : 0;
            const i32 copy_n = avail < precision ? avail : precision;
            if (copy_n > 0) {
                sink.put_n(d.digits + 1, static_cast<usize>(copy_n));
            }
            if (precision > copy_n) {
                sink.put_repeat(static_cast<usize>(precision - copy_n), '0');
            }
        } else if (alt) {
            sink.put('.');
        }
    }

    sink.put(upper ? 'E' : 'e');
    i32 e = d.exp10;
    if (e < 0) {
        sink.put('-');
        e = -e;
    } else {
        sink.put('+');
    }
    if (e >= 100) {
        sink.put(static_cast<char>('0' + (e / 100)));
        const u32 rem2 = static_cast<u32>(e % 100) * 2u;
        sink.put_n(detail::charconv::kDigits100 + rem2, 2);
    } else {
        const u32 idx = static_cast<u32>(e) * 2u;
        sink.put_n(detail::charconv::kDigits100 + idx, 2);
    }
}

template <class Sink>
void emit_general(Sink &sink, const ExactDecimal &d, bool is_zero, i32 p_sig, bool upper, bool alt) {
    if (is_zero) {
        sink.put('0');
        if (alt) {
            sink.put('.');
            if (p_sig > 1) {
                sink.put_repeat(static_cast<usize>(p_sig - 1), '0');
            }
        }
        return;
    }
    if (d.exp10 < -4 || d.exp10 >= p_sig) {
        emit_scientific(sink, d, false, p_sig - 1, upper, alt, !alt);
        return;
    }
    if (alt) {
        const i32 nd = d.num_digits < p_sig ? d.num_digits : p_sig;
        if (d.exp10 >= 0) {
            const i32 int_digits = d.exp10 + 1;
            const i32 avail_int = nd < int_digits ? nd : int_digits;
            sink.put_n(d.digits, static_cast<usize>(avail_int));
            if (int_digits > avail_int) {
                sink.put_repeat(static_cast<usize>(int_digits - avail_int), '0');
            }
            sink.put('.');
            const i32 frac_total = p_sig - int_digits;
            if (frac_total > 0) {
                const i32 frac_avail = nd > int_digits ? (nd - int_digits) : 0;
                const i32 frac_copy = frac_avail < frac_total ? frac_avail : frac_total;
                if (frac_copy > 0) {
                    sink.put_n(d.digits + int_digits, static_cast<usize>(frac_copy));
                }
                if (frac_total > frac_copy) {
                    sink.put_repeat(static_cast<usize>(frac_total - frac_copy), '0');
                }
            }
        } else {
            sink.put('0');
            sink.put('.');
            sink.put_repeat(static_cast<usize>(-d.exp10 - 1), '0');
            sink.put_n(d.digits, static_cast<usize>(nd));
            if (p_sig > nd) {
                sink.put_repeat(static_cast<usize>(p_sig - nd), '0');
            }
        }
        return;
    }
    i32 sig_len = d.num_digits < p_sig ? d.num_digits : p_sig;
    while (sig_len > 1 && d.digits[sig_len - 1] == '0') {
        --sig_len;
    }
    if (d.exp10 >= 0) {
        const i32 int_digits = d.exp10 + 1;
        const i32 avail_int = sig_len < int_digits ? sig_len : int_digits;
        sink.put_n(d.digits, static_cast<usize>(avail_int));
        if (int_digits > avail_int) {
            sink.put_repeat(static_cast<usize>(int_digits - avail_int), '0');
        }
        if (sig_len > int_digits) {
            sink.put('.');
            sink.put_n(d.digits + int_digits, static_cast<usize>(sig_len - int_digits));
        }
    } else {
        sink.put('0');
        sink.put('.');
        sink.put_repeat(static_cast<usize>(-d.exp10 - 1), '0');
        sink.put_n(d.digits, static_cast<usize>(sig_len));
    }
}

template <class Sink>
void emit_exact_decimal(Sink &sink, ExactDecimal &d, FloatFormat fmt, i32 precision, bool upper, bool alt) {
    if (fmt == FloatFormat::Fixed) {
        const i64 keep64 = static_cast<i64>(d.exp10) + 1LL + static_cast<i64>(precision);
        const bool non_zero = round_decimal(d, keep64);
        emit_fixed(sink, d, !non_zero, precision, alt);
    } else if (fmt == FloatFormat::Scientific) {
        const i64 keep64 = static_cast<i64>(precision) + 1LL;
        (void) round_decimal(d, keep64);
        emit_scientific(sink, d, false, precision, upper, alt, false);
    } else {
        const i32 p_sig = precision <= 0 ? 1 : precision;
        (void) round_decimal(d, static_cast<i64>(p_sig));
        emit_general(sink, d, false, p_sig, upper, alt);
    }
}

// Computes exact base-10 digits (stripped of trailing zeros) for sig * 2^exp2 using stack base-10^9 limbs.
void expand_dyadic_bigdec(u64 sig, i32 exp2, ExactDecimal &out) noexcept {
    constexpr u32 kBase = 1'000'000'000u;
    constexpr i32 kMaxLimbs = 96; // Max needed is 86 limbs for sig * 5^1074 (< 10^767).
    u32 limbs[kMaxLimbs];
    i32 nlimbs = 0;
    {
        u64 v = sig;
        while (v != 0) {
            limbs[nlimbs++] = static_cast<u32>(v % kBase);
            v /= kBase;
        }
    }

    if (exp2 > 0) {
        // 10^9 * 2^34 < UINT64_MAX, so 34 bits per step never overflows u64.
        i32 rem = exp2;
        while (rem > 0) {
            const i32 chunk = rem > 34 ? 34 : rem;
            const u64 mult = u64{1} << static_cast<u32>(chunk);
            u64 carry = 0;
            for (i32 i = 0; i < nlimbs; ++i) {
                const u64 prod = static_cast<u64>(limbs[i]) * mult + carry;
                carry = prod / kBase;
                limbs[i] = static_cast<u32>(prod - carry * kBase);
            }
            while (carry > 0) {
                detail::debug_assert(nlimbs < kMaxLimbs);
                limbs[nlimbs++] = static_cast<u32>(carry % kBase);
                carry /= kBase;
            }
            rem -= chunk;
        }
    } else if (exp2 < 0) {
        // 10^9 * 5^14 < UINT64_MAX, so 14 powers of 5 per step never overflows u64.
        i32 rem = -exp2;
        while (rem > 0) {
            const i32 chunk = rem > 14 ? 14 : rem;
            const u64 mult = kPow5U64.v[chunk];
            u64 carry = 0;
            for (i32 i = 0; i < nlimbs; ++i) {
                const u64 prod = static_cast<u64>(limbs[i]) * mult + carry;
                carry = prod / kBase;
                limbs[i] = static_cast<u32>(prod - carry * kBase);
            }
            while (carry > 0) {
                detail::debug_assert(nlimbs < kMaxLimbs);
                limbs[nlimbs++] = static_cast<u32>(carry % kBase);
                carry /= kBase;
            }
            rem -= chunk;
        }
    }

    char *p = detail::charconv::write_u32_to(out.digits, limbs[nlimbs - 1]);
    for (i32 i = nlimbs - 2; i >= 0; --i) {
        const u32 v = limbs[i];
        const u32 top = v / 100'000'000u;
        const u32 rem8 = v - top * 100'000'000u;
        *p++ = static_cast<char>('0' + top);
        detail::charconv::write_8_digits_padded(p, rem8);
        p += 8;
    }

    i32 total_digits = static_cast<i32>(p - out.digits);
    out.exp10 = (exp2 >= 0) ? (total_digits - 1) : (total_digits - 1 + exp2);
    while (total_digits > 1 && out.digits[total_digits - 1] == '0') {
        --total_digits;
    }
    out.num_digits = total_digits;
}

template <class Sink>
void format_f64_magnitude(Sink &sink, u64 abs_bits, FloatFormat fmt, i32 precision, bool upper, bool alt) {
    if (abs_bits == 0) {
        ExactDecimal empty_d;
        if (fmt == FloatFormat::Fixed) {
            emit_fixed(sink, empty_d, true, precision, alt);
        } else if (fmt == FloatFormat::Scientific) {
            emit_scientific(sink, empty_d, true, precision, upper, alt, false);
        } else {
            emit_general(sink, empty_d, true, precision <= 0 ? 1 : precision, upper, alt);
        }
        return;
    }

    const u32 biased_exp = static_cast<u32>(abs_bits >> 52);
    const u64 frac = abs_bits & ((u64{1} << 52) - 1ULL);
    u64 sig = 0;
    i32 exp2 = 0;
    if (biased_exp != 0) {
        sig = (u64{1} << 52) | frac;
        exp2 = static_cast<i32>(biased_exp) - 1075;
    } else {
        sig = frac;
        exp2 = -1074;
    }
    const int tz = __builtin_ctzll(sig);
    sig >>= tz;
    exp2 += tz;

    // Fast path 1: exact u64 integer (sig * 2^exp2 fits in u64).
    if (exp2 >= 0 && exp2 <= __builtin_clzll(sig)) {
        ExactDecimal d;
        const u64 iv = sig << static_cast<u32>(exp2);
        char *end = detail::charconv::write_u64_to(d.digits, iv);
        i32 nd = static_cast<i32>(end - d.digits);
        d.exp10 = nd - 1;
        while (nd > 1 && d.digits[nd - 1] == '0') {
            --nd;
        }
        d.num_digits = nd;
        emit_exact_decimal(sink, d, fmt, precision, upper, alt);
        return;
    }

    // Fast path 2: exact 128-bit Fixed scaling for common precisions [0..27].
    if (fmt == FloatFormat::Fixed && exp2 < 0 && precision <= 27) {
        const i32 s = exp2 + precision;
        if (s <= 12) {
            const detail::charconv::u128 num = static_cast<detail::charconv::u128>(sig) * kPow5U64.v[precision];
            detail::charconv::u128 rounded = 0;
            bool is_zero = false;
            if (s >= 0) {
                rounded = num << static_cast<u32>(s);
            } else {
                const i32 r = -s;
                if (r >= 128) {
                    is_zero = true;
                } else {
                    const u32 ru = static_cast<u32>(r);
                    const detail::charconv::u128 q = num >> ru;
                    const detail::charconv::u128 rem = num & ((detail::charconv::u128{1} << ru) - 1);
                    const detail::charconv::u128 half = detail::charconv::u128{1} << (ru - 1);
                    rounded = q + ((rem > half || (rem == half && (q & 1) != 0)) ? detail::charconv::u128{1} : detail::charconv::u128{0});
                    is_zero = (rounded == 0);
                }
            }
            if (is_zero) {
                ExactDecimal empty_d;
                emit_fixed(sink, empty_d, true, precision, alt);
                return;
            }
            if (rounded <= ~u64{0}) {
                ExactDecimal d;
                char *end = detail::charconv::write_u64_to(d.digits, static_cast<u64>(rounded));
                d.num_digits = static_cast<i32>(end - d.digits);
                d.exp10 = d.num_digits - 1 - precision;
                emit_fixed(sink, d, false, precision, alt);
                return;
            }
        }
    }

    // Fast path 3: exact 128-bit Scientific / General scaling for common precisions (1..19 significant digits).
    if (fmt != FloatFormat::Fixed) {
        const i64 keep64 =
            (fmt == FloatFormat::Scientific) ? (static_cast<i64>(precision) + 1LL) : (precision <= 0 ? 1LL : static_cast<i64>(precision));
        if (keep64 >= 1 && keep64 <= 19) {
            const i32 keep = static_cast<i32>(keep64);
            const i32 msb_exp2 = exp2 + (63 - __builtin_clzll(sig));
            i32 e10 = static_cast<i32>((static_cast<i64>(msb_exp2) * 78913LL) >> 18);
            const u64 lo = kPow10U64.v[keep - 1];
            const u64 hi = kPow10U64.v[keep];
            for (int attempt = 0; attempt < 2; ++attempt) {
                const i32 p = keep - 1 - e10;
                if (p < 0 || p > 27) break;
                const i32 s = exp2 + p;
                if (s > 12 || s < -127) break;
                const detail::charconv::u128 num = static_cast<detail::charconv::u128>(sig) * kPow5U64.v[p];
                detail::charconv::u128 q = 0;
                detail::charconv::u128 rounded = 0;
                if (s >= 0) {
                    q = num << static_cast<u32>(s);
                    rounded = q;
                } else {
                    const u32 ru = static_cast<u32>(-s);
                    q = num >> ru;
                    const detail::charconv::u128 rem = num & ((detail::charconv::u128{1} << ru) - 1);
                    const detail::charconv::u128 half = detail::charconv::u128{1} << (ru - 1);
                    rounded = q + ((rem > half || (rem == half && (q & 1) != 0)) ? detail::charconv::u128{1} : detail::charconv::u128{0});
                }
                if (q < lo) {
                    --e10;
                    continue;
                }
                if (q >= hi) {
                    ++e10;
                    continue;
                }
                ExactDecimal d;
                if (rounded == hi) {
                    d.digits[0] = '1';
                    d.num_digits = 1;
                    d.exp10 = e10 + 1;
                } else {
                    char *end = detail::charconv::write_u64_to(d.digits, static_cast<u64>(rounded));
                    d.num_digits = static_cast<i32>(end - d.digits);
                    d.exp10 = e10;
                }
                if (fmt == FloatFormat::Scientific) {
                    emit_scientific(sink, d, false, precision, upper, alt, false);
                } else {
                    emit_general(sink, d, false, keep, upper, alt);
                }
                return;
            }
        }
    }

    // Exact stack base-10^9 big-uint fallback for all remaining exponents and precisions.
    ExactDecimal d;
    expand_dyadic_bigdec(sig, exp2, d);
    emit_exact_decimal(sink, d, fmt, precision, upper, alt);
}

} // namespace

namespace detail::charconv {

Expected<f64, ParseNumError> parse_f64_exact_decimal(const char *first, const char *last) noexcept {
    auto bits = exact_from_span(first, last, kF64Format);
    if (!bits) return Unexpected(bits.error());
    return __builtin_bit_cast(f64, *bits);
}

Expected<f32, ParseNumError> parse_f32_exact_decimal(const char *first, const char *last) noexcept {
    auto bits = exact_from_span(first, last, kF32Format);
    if (!bits) return Unexpected(bits.error());
    return __builtin_bit_cast(f32, static_cast<u32>(*bits));
}

Optional<StrView> write_f64_formatted(Span<char> buf, f64 abs_val, FloatFormat fmt, int precision, bool uppercase,
                                      bool alternate_form) noexcept {
    if (precision < 0) return nullopt;
    const u64 abs_bits = __builtin_bit_cast(u64, abs_val) & 0x7FFFFFFFFFFFFFFFULL;
    SpanSink sink{buf.data(), buf.size()};
    format_f64_magnitude(sink, abs_bits, fmt, static_cast<i32>(precision), uppercase, alternate_form);
    if (sink.overflow) return nullopt;
    return StrView(buf.data(), sink.len);
}

void append_f64_formatted(StrBuf &out, f64 abs_val, FloatFormat fmt, int precision, bool uppercase, bool alternate_form) {
    debug_assert(precision >= 0);
    const i32 prec = precision < 0 ? 0 : static_cast<i32>(precision);
    const u64 abs_bits = __builtin_bit_cast(u64, abs_val) & 0x7FFFFFFFFFFFFFFFULL;
    StrBufSink sink{&out};
    format_f64_magnitude(sink, abs_bits, fmt, prec, uppercase, alternate_form);
}

} // namespace detail::charconv

namespace detail {

Expected<i64, ParseNumError> from_chars_i64(StrView s, int radix) noexcept {
    const IntScanResult scan = scan_int_raw(s, radix, true);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    if (scan.overflow) return Unexpected(ParseNumError::Overflow);
    return scan.neg ? static_cast<i64>(0ULL - scan.mag) : static_cast<i64>(scan.mag);
}

Expected<u64, ParseNumError> from_chars_u64(StrView s, int radix) noexcept {
    const IntScanResult scan = scan_int_raw(s, radix, false);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    if (scan.overflow) return Unexpected(ParseNumError::Overflow);
    return scan.mag;
}

Expected<Parsed<i64>, ParseNumError> from_chars_i64_prefix(StrView s, int radix) noexcept {
    const IntScanResult scan = scan_int_raw(s, radix, true);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    if (scan.overflow) return Unexpected(ParseNumError::Overflow);
    const i64 val = scan.neg ? static_cast<i64>(0ULL - scan.mag) : static_cast<i64>(scan.mag);
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    return Parsed<i64>{val, rest};
}

Expected<Parsed<u64>, ParseNumError> from_chars_u64_prefix(StrView s, int radix) noexcept {
    const IntScanResult scan = scan_int_raw(s, radix, false);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    if (scan.overflow) return Unexpected(ParseNumError::Overflow);
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    return Parsed<u64>{scan.mag, rest};
}

Expected<f64, ParseNumError> from_chars_f64(StrView s) noexcept {
    const FloatScanResult scan = scan_float_prefix(s);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    if (scan.mantissa == 0) return scan.neg ? -0.0 : 0.0;

    if (!scan.truncated) {
        f64 out = 0.0;
        if (charconv::eisel_lemire_f64(scan.mantissa, scan.exp10, scan.neg, out)) [[likely]] {
            return out;
        }
        auto bits = exact_from_mantissa(scan.mantissa, scan.exp10, scan.neg, kF64Format);
        if (!bits) return Unexpected(bits.error());
        return __builtin_bit_cast(f64, *bits);
    }
    return charconv::parse_f64_exact_decimal(s.data(), scan.end);
}

Expected<f32, ParseNumError> from_chars_f32(StrView s) noexcept {
    const FloatScanResult scan = scan_float_prefix(s);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    if (scan.mantissa == 0) return scan.neg ? -0.0f : 0.0f;

    if (!scan.truncated) {
        f32 out = 0.0f;
        if (charconv::eisel_lemire_f32(scan.mantissa, scan.exp10, scan.neg, out)) [[likely]] {
            return out;
        }
        auto bits = exact_from_mantissa(scan.mantissa, scan.exp10, scan.neg, kF32Format);
        if (!bits) return Unexpected(bits.error());
        return __builtin_bit_cast(f32, static_cast<u32>(*bits));
    }
    return charconv::parse_f32_exact_decimal(s.data(), scan.end);
}

Expected<Parsed<f64>, ParseNumError> from_chars_f64_prefix(StrView s) noexcept {
    const FloatScanResult scan = scan_float_prefix(s);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    if (scan.mantissa == 0) return Parsed<f64>{scan.neg ? -0.0 : 0.0, rest};

    if (!scan.truncated) {
        f64 out = 0.0;
        if (charconv::eisel_lemire_f64(scan.mantissa, scan.exp10, scan.neg, out)) [[likely]] {
            return Parsed<f64>{out, rest};
        }
        auto bits = exact_from_mantissa(scan.mantissa, scan.exp10, scan.neg, kF64Format);
        if (!bits) return Unexpected(bits.error());
        return Parsed<f64>{__builtin_bit_cast(f64, *bits), rest};
    }
    auto val = charconv::parse_f64_exact_decimal(s.data(), scan.end);
    if (!val) return Unexpected(val.error());
    return Parsed<f64>{*val, rest};
}

Expected<Parsed<f32>, ParseNumError> from_chars_f32_prefix(StrView s) noexcept {
    const FloatScanResult scan = scan_float_prefix(s);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    if (scan.mantissa == 0) return Parsed<f32>{scan.neg ? -0.0f : 0.0f, rest};

    if (!scan.truncated) {
        f32 out = 0.0f;
        if (charconv::eisel_lemire_f32(scan.mantissa, scan.exp10, scan.neg, out)) [[likely]] {
            return Parsed<f32>{out, rest};
        }
        auto bits = exact_from_mantissa(scan.mantissa, scan.exp10, scan.neg, kF32Format);
        if (!bits) return Unexpected(bits.error());
        return Parsed<f32>{__builtin_bit_cast(f32, static_cast<u32>(*bits)), rest};
    }
    auto val = charconv::parse_f32_exact_decimal(s.data(), scan.end);
    if (!val) return Unexpected(val.error());
    return Parsed<f32>{*val, rest};
}

Expected<f64, ParseNumError> from_chars_hex_f64(StrView s) noexcept {
    const HexFloatScanResult scan = scan_hex_float_prefix(s);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    auto bits = hex_float_to_ieee_bits(scan, kF64Format);
    if (!bits) return Unexpected(bits.error());
    return __builtin_bit_cast(f64, *bits);
}

Expected<f32, ParseNumError> from_chars_hex_f32(StrView s) noexcept {
    const HexFloatScanResult scan = scan_hex_float_prefix(s);
    if (!scan.valid || scan.end != s.data() + s.size()) return Unexpected(ParseNumError::Invalid);
    auto bits = hex_float_to_ieee_bits(scan, kF32Format);
    if (!bits) return Unexpected(bits.error());
    return __builtin_bit_cast(f32, static_cast<u32>(*bits));
}

Expected<Parsed<f64>, ParseNumError> from_chars_hex_f64_prefix(StrView s) noexcept {
    const HexFloatScanResult scan = scan_hex_float_prefix(s);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    auto bits = hex_float_to_ieee_bits(scan, kF64Format);
    if (!bits) return Unexpected(bits.error());
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    return Parsed<f64>{__builtin_bit_cast(f64, *bits), rest};
}

Expected<Parsed<f32>, ParseNumError> from_chars_hex_f32_prefix(StrView s) noexcept {
    const HexFloatScanResult scan = scan_hex_float_prefix(s);
    if (!scan.valid) return Unexpected(ParseNumError::Invalid);
    auto bits = hex_float_to_ieee_bits(scan, kF32Format);
    if (!bits) return Unexpected(bits.error());
    const StrView rest(scan.end, static_cast<usize>((s.data() + s.size()) - scan.end));
    return Parsed<f32>{__builtin_bit_cast(f32, static_cast<u32>(*bits)), rest};
}

Optional<StrView> to_chars_u64(Span<char> buf, u64 value, int radix) noexcept {
    if (radix < 2 || radix > 36) return nullopt;
    if (radix == 10) {
        if (buf.size() >= kMaxIntChars) {
            char *end = charconv::write_u64_to(buf.data(), value);
            return StrView(buf.data(), static_cast<usize>(end - buf.data()));
        }
        char tmp[kMaxIntChars];
        char *end = charconv::write_u64_to(tmp, value);
        const usize len = static_cast<usize>(end - tmp);
        if (len > buf.size()) return nullopt;
        __builtin_memcpy(buf.data(), tmp, len);
        return StrView(buf.data(), len);
    }
    char tmp[kMaxBinChars];
    const usize len = format_uint_radix(tmp + kMaxBinChars, value, false, radix);
    if (len > buf.size()) return nullopt;
    __builtin_memcpy(buf.data(), tmp + kMaxBinChars - len, len);
    return StrView(buf.data(), len);
}

Optional<StrView> to_chars_i64(Span<char> buf, i64 value, int radix) noexcept {
    if (radix < 2 || radix > 36) return nullopt;
    if (radix == 10) {
        if (buf.size() >= kMaxIntChars) {
            char *end = charconv::write_i64_to(buf.data(), value);
            return StrView(buf.data(), static_cast<usize>(end - buf.data()));
        }
        char tmp[kMaxIntChars];
        char *end = charconv::write_i64_to(tmp, value);
        const usize len = static_cast<usize>(end - tmp);
        if (len > buf.size()) return nullopt;
        __builtin_memcpy(buf.data(), tmp, len);
        return StrView(buf.data(), len);
    }
    const bool neg = value < 0;
    const u64 mag = neg ? (0ULL - static_cast<u64>(value)) : static_cast<u64>(value);
    char tmp[kMaxBinChars];
    const usize len = format_uint_radix(tmp + kMaxBinChars, mag, neg, radix);
    if (len > buf.size()) return nullopt;
    __builtin_memcpy(buf.data(), tmp + kMaxBinChars - len, len);
    return StrView(buf.data(), len);
}

Optional<StrView> to_chars_f64(Span<char> buf, f64 value) noexcept {
    const u64 bits = __builtin_bit_cast(u64, value);
    const u32 exp_bits = static_cast<u32>((bits >> 52) & 0x7FFULL);
    if (exp_bits == 0x7FFu) [[unlikely]] {
        const bool is_nan = (bits & ((u64{1} << 52) - 1ULL)) != 0;
        const StrView tok = is_nan ? StrView("nan", 3) : ((bits >> 63) != 0 ? StrView("-inf", 4) : StrView("inf", 3));
        if (buf.size() < tok.size()) return nullopt;
        __builtin_memcpy(buf.data(), tok.data(), tok.size());
        return StrView(buf.data(), tok.size());
    }
    if (buf.size() >= kMaxFloatChars) {
        char *end = charconv::write_f64_to(buf.data(), value);
        return StrView(buf.data(), static_cast<usize>(end - buf.data()));
    }
    char tmp[kMaxFloatChars];
    char *end = charconv::write_f64_to(tmp, value);
    const usize len = static_cast<usize>(end - tmp);
    if (len > buf.size()) return nullopt;
    __builtin_memcpy(buf.data(), tmp, len);
    return StrView(buf.data(), len);
}

Optional<StrView> to_chars_f32(Span<char> buf, f32 value) noexcept {
    const u32 bits = __builtin_bit_cast(u32, value);
    const u32 exp_bits = (bits >> 23) & 0xFFu;
    if (exp_bits == 0xFFu) [[unlikely]] {
        const bool is_nan = (bits & ((u32{1} << 23) - 1u)) != 0;
        const StrView tok = is_nan ? StrView("nan", 3) : ((bits >> 31) != 0 ? StrView("-inf", 4) : StrView("inf", 3));
        if (buf.size() < tok.size()) return nullopt;
        __builtin_memcpy(buf.data(), tok.data(), tok.size());
        return StrView(buf.data(), tok.size());
    }
    if (buf.size() >= kMaxFloatChars) {
        char *end = charconv::write_f32_to(buf.data(), value);
        return StrView(buf.data(), static_cast<usize>(end - buf.data()));
    }
    char tmp[kMaxFloatChars];
    char *end = charconv::write_f32_to(tmp, value);
    const usize len = static_cast<usize>(end - tmp);
    if (len > buf.size()) return nullopt;
    __builtin_memcpy(buf.data(), tmp, len);
    return StrView(buf.data(), len);
}

void append_chars_u64(StrBuf &out, u64 value, int radix) noexcept {
    debug_assert(radix >= 2 && radix <= 36);
    if (radix < 2 || radix > 36) return;
    if (radix == 10) {
        char tmp[kMaxIntChars];
        char *end = charconv::write_u64_to(tmp, value);
        out.append(tmp, static_cast<usize>(end - tmp));
        return;
    }
    char tmp[kMaxBinChars];
    const usize len = format_uint_radix(tmp + kMaxBinChars, value, false, radix);
    out.append(tmp + kMaxBinChars - len, len);
}

void append_chars_i64(StrBuf &out, i64 value, int radix) noexcept {
    debug_assert(radix >= 2 && radix <= 36);
    if (radix < 2 || radix > 36) return;
    if (radix == 10) {
        char tmp[kMaxIntChars];
        char *end = charconv::write_i64_to(tmp, value);
        out.append(tmp, static_cast<usize>(end - tmp));
        return;
    }
    const bool neg = value < 0;
    const u64 mag = neg ? (0ULL - static_cast<u64>(value)) : static_cast<u64>(value);
    char tmp[kMaxBinChars];
    const usize len = format_uint_radix(tmp + kMaxBinChars, mag, neg, radix);
    out.append(tmp + kMaxBinChars - len, len);
}

void append_chars_f64(StrBuf &out, f64 value) noexcept {
    const u64 bits = __builtin_bit_cast(u64, value);
    const u32 exp_bits = static_cast<u32>((bits >> 52) & 0x7FFULL);
    if (exp_bits == 0x7FFu) [[unlikely]] {
        const bool is_nan = (bits & ((u64{1} << 52) - 1ULL)) != 0;
        out.append(is_nan ? StrView("nan", 3) : ((bits >> 63) != 0 ? StrView("-inf", 4) : StrView("inf", 3)));
        return;
    }
    char tmp[kMaxFloatChars];
    char *end = charconv::write_f64_to(tmp, value);
    out.append(tmp, static_cast<usize>(end - tmp));
}

void append_chars_f32(StrBuf &out, f32 value) noexcept {
    const u32 bits = __builtin_bit_cast(u32, value);
    const u32 exp_bits = (bits >> 23) & 0xFFu;
    if (exp_bits == 0xFFu) [[unlikely]] {
        const bool is_nan = (bits & ((u32{1} << 23) - 1u)) != 0;
        out.append(is_nan ? StrView("nan", 3) : ((bits >> 31) != 0 ? StrView("-inf", 4) : StrView("inf", 3)));
        return;
    }
    char tmp[kMaxFloatChars];
    char *end = charconv::write_f32_to(tmp, value);
    out.append(tmp, static_cast<usize>(end - tmp));
}

Optional<StrView> to_chars_f64_fmt(Span<char> buf, f64 value, FloatFormat fmt, int precision) noexcept {
    if (precision < 0) return nullopt;
    const u64 bits = __builtin_bit_cast(u64, value);
    const u32 exp_bits = static_cast<u32>((bits >> 52) & 0x7FFULL);
    if (exp_bits == 0x7FFu) [[unlikely]] {
        const bool is_nan = (bits & ((u64{1} << 52) - 1ULL)) != 0;
        const StrView tok = is_nan ? StrView("nan", 3) : ((bits >> 63) != 0 ? StrView("-inf", 4) : StrView("inf", 3));
        if (buf.size() < tok.size()) return nullopt;
        __builtin_memcpy(buf.data(), tok.data(), tok.size());
        return StrView(buf.data(), tok.size());
    }
    SpanSink sink{buf.data(), buf.size()};
    if ((bits >> 63) != 0) {
        sink.put('-');
    }
    format_f64_magnitude(sink, bits & 0x7FFFFFFFFFFFFFFFULL, fmt, static_cast<i32>(precision), false, false);
    if (sink.overflow) return nullopt;
    return StrView(buf.data(), sink.len);
}

Optional<StrView> to_chars_f32_fmt(Span<char> buf, f32 value, FloatFormat fmt, int precision) noexcept {
    // Every finite IEEE-754 binary32 value (plus -0.0f, +/-inf, NaN) widens losslessly to binary64.
    return to_chars_f64_fmt(buf, static_cast<f64>(value), fmt, precision);
}

void append_chars_f64_fmt(StrBuf &out, f64 value, FloatFormat fmt, int precision) noexcept {
    debug_assert(precision >= 0);
    const i32 prec = precision < 0 ? 0 : static_cast<i32>(precision);
    const u64 bits = __builtin_bit_cast(u64, value);
    const u32 exp_bits = static_cast<u32>((bits >> 52) & 0x7FFULL);
    if (exp_bits == 0x7FFu) [[unlikely]] {
        const bool is_nan = (bits & ((u64{1} << 52) - 1ULL)) != 0;
        out.append(is_nan ? StrView("nan", 3) : ((bits >> 63) != 0 ? StrView("-inf", 4) : StrView("inf", 3)));
        return;
    }
    StrBufSink sink{&out};
    if ((bits >> 63) != 0) {
        sink.put('-');
    }
    format_f64_magnitude(sink, bits & 0x7FFFFFFFFFFFFFFFULL, fmt, prec, false, false);
}

void append_chars_f32_fmt(StrBuf &out, f32 value, FloatFormat fmt, int precision) noexcept {
    append_chars_f64_fmt(out, static_cast<f64>(value), fmt, precision);
}

} // namespace detail

} // namespace loia
