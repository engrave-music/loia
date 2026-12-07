#pragma once

#include "loia/expected.h"
#include "loia/optional.h"
#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/traits.h"

namespace loia {

struct StrBuf;

inline constexpr usize kMaxIntChars = 21;
inline constexpr usize kMaxBinChars = 65;
// Sized for shortest round-trip float formatting only (not arbitrary FloatFormat::Fixed / high precision).
inline constexpr usize kMaxFloatChars = 32;

// Error classification for numeric parsing:
// - Invalid: empty input, invalid radix (outside [2, 36]), malformed syntax (leading '+', leading whitespace,
//   non-finite tokens like "nan"/"inf", '-' for unsigned integers, or trailing junk in whole-slice from_chars).
// - Overflow: integer outside [min(T), max(T)] (including negative values below min(T)), or floating-point
//   magnitude rounding to +/-infinity.
// - Underflow: non-zero floating-point magnitude rounding to +/-0.0 (never returned for exact zero inputs
//   such as "0", "-0.0", or "0e-999").
enum class ParseNumError : u8 {
    Invalid,
    Overflow,
    Underflow,
};

enum class FloatFormat : u8 {
    General,
    Fixed,
    Scientific,
};

template <class T>
struct Parsed {
    T value;
    StrView rest;
};

template <class T>
concept CharconvInt = Integral<remove_cv_t<T>> && !SameAs<remove_cv_t<T>, bool> && !SameAs<remove_cv_t<T>, char> &&
                      !SameAs<remove_cv_t<T>, char8_t> && !SameAs<remove_cv_t<T>, char16_t> && !SameAs<remove_cv_t<T>, char32_t> &&
                      !SameAs<remove_cv_t<T>, wchar_t> && sizeof(remove_cv_t<T>) <= sizeof(u64);

template <class T>
concept CharconvFloat = SameAs<remove_cv_t<T>, f32> || SameAs<remove_cv_t<T>, f64>;

template <class T>
concept CharconvNumber = CharconvInt<T> || CharconvFloat<T>;

namespace detail {

[[nodiscard]] Expected<i64, ParseNumError> from_chars_i64(StrView s, int radix) noexcept;
[[nodiscard]] Expected<u64, ParseNumError> from_chars_u64(StrView s, int radix) noexcept;
[[nodiscard]] Expected<f32, ParseNumError> from_chars_f32(StrView s) noexcept;
[[nodiscard]] Expected<f64, ParseNumError> from_chars_f64(StrView s) noexcept;
[[nodiscard]] Expected<f32, ParseNumError> from_chars_hex_f32(StrView s) noexcept;
[[nodiscard]] Expected<f64, ParseNumError> from_chars_hex_f64(StrView s) noexcept;

[[nodiscard]] Expected<Parsed<i64>, ParseNumError> from_chars_i64_prefix(StrView s, int radix) noexcept;
[[nodiscard]] Expected<Parsed<u64>, ParseNumError> from_chars_u64_prefix(StrView s, int radix) noexcept;
[[nodiscard]] Expected<Parsed<f32>, ParseNumError> from_chars_f32_prefix(StrView s) noexcept;
[[nodiscard]] Expected<Parsed<f64>, ParseNumError> from_chars_f64_prefix(StrView s) noexcept;
[[nodiscard]] Expected<Parsed<f32>, ParseNumError> from_chars_hex_f32_prefix(StrView s) noexcept;
[[nodiscard]] Expected<Parsed<f64>, ParseNumError> from_chars_hex_f64_prefix(StrView s) noexcept;

[[nodiscard]] Optional<StrView> to_chars_i64(Span<char> buf, i64 value, int radix) noexcept;
[[nodiscard]] Optional<StrView> to_chars_u64(Span<char> buf, u64 value, int radix) noexcept;
[[nodiscard]] Optional<StrView> to_chars_f32(Span<char> buf, f32 value) noexcept;
[[nodiscard]] Optional<StrView> to_chars_f64(Span<char> buf, f64 value) noexcept;
[[nodiscard]] Optional<StrView> to_chars_f32_fmt(Span<char> buf, f32 value, FloatFormat fmt, int precision) noexcept;
[[nodiscard]] Optional<StrView> to_chars_f64_fmt(Span<char> buf, f64 value, FloatFormat fmt, int precision) noexcept;

void append_chars_i64(StrBuf &out, i64 value, int radix) noexcept;
void append_chars_u64(StrBuf &out, u64 value, int radix) noexcept;
void append_chars_f32(StrBuf &out, f32 value) noexcept;
void append_chars_f64(StrBuf &out, f64 value) noexcept;
void append_chars_f32_fmt(StrBuf &out, f32 value, FloatFormat fmt, int precision) noexcept;
void append_chars_f64_fmt(StrBuf &out, f64 value, FloatFormat fmt, int precision) noexcept;

template <CharconvInt T>
[[nodiscard]] constexpr i64 charconv_signed_max() noexcept {
    using U = remove_cv_t<T>;
    constexpr u64 bits = sizeof(U) * 8ULL;
    return static_cast<i64>((u64{1} << (bits - 1ULL)) - 1ULL);
}

template <CharconvInt T>
[[nodiscard]] constexpr i64 charconv_signed_min() noexcept {
    return -charconv_signed_max<T>() - 1LL;
}

template <CharconvInt T>
[[nodiscard]] constexpr u64 charconv_unsigned_max() noexcept {
    using U = remove_cv_t<T>;
    if constexpr (sizeof(U) == sizeof(u64)) {
        return ~u64{0};
    } else {
        return (u64{1} << (sizeof(U) * 8ULL)) - 1ULL;
    }
}

} // namespace detail

// Whole-slice integer parse in radix [2, 36] (case-insensitive digits, no leading '+' or whitespace, no trailing chars).
template <CharconvInt T>
[[nodiscard]] inline Expected<remove_cv_t<T>, ParseNumError> from_chars(StrView s, int radix = 10) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (is_signed_v<U>) {
        auto res = detail::from_chars_i64(s, radix);
        if (!res) return Unexpected(res.error());
        if constexpr (sizeof(U) < sizeof(i64)) {
            if (*res < detail::charconv_signed_min<U>() || *res > detail::charconv_signed_max<U>()) {
                return Unexpected(ParseNumError::Overflow);
            }
        }
        return static_cast<U>(*res);
    } else {
        auto res = detail::from_chars_u64(s, radix);
        if (!res) return Unexpected(res.error());
        if constexpr (sizeof(U) < sizeof(u64)) {
            if (*res > detail::charconv_unsigned_max<U>()) {
                return Unexpected(ParseNumError::Overflow);
            }
        }
        return static_cast<U>(*res);
    }
}

// Whole-slice finite decimal/scientific float parse (correctly rounded IEEE-754, rounding-mode independent).
template <CharconvFloat T>
[[nodiscard]] inline Expected<remove_cv_t<T>, ParseNumError> from_chars(StrView s) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (SameAs<U, f32>) {
        auto res = detail::from_chars_f32(s);
        if (!res) return Unexpected(res.error());
        return *res;
    } else {
        auto res = detail::from_chars_f64(s);
        if (!res) return Unexpected(res.error());
        return *res;
    }
}

// Prefix integer parse in radix [2, 36]; returns parsed value and unconsumed suffix.
template <CharconvInt T>
[[nodiscard]] inline Expected<Parsed<remove_cv_t<T>>, ParseNumError> from_chars_prefix(StrView s, int radix = 10) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (is_signed_v<U>) {
        auto res = detail::from_chars_i64_prefix(s, radix);
        if (!res) return Unexpected(res.error());
        if constexpr (sizeof(U) < sizeof(i64)) {
            if (res->value < detail::charconv_signed_min<U>() || res->value > detail::charconv_signed_max<U>()) {
                return Unexpected(ParseNumError::Overflow);
            }
        }
        return Parsed<U>{static_cast<U>(res->value), res->rest};
    } else {
        auto res = detail::from_chars_u64_prefix(s, radix);
        if (!res) return Unexpected(res.error());
        if constexpr (sizeof(U) < sizeof(u64)) {
            if (res->value > detail::charconv_unsigned_max<U>()) {
                return Unexpected(ParseNumError::Overflow);
            }
        }
        return Parsed<U>{static_cast<U>(res->value), res->rest};
    }
}

// Prefix finite decimal/scientific float parse; returns parsed value and unconsumed suffix.
template <CharconvFloat T>
[[nodiscard]] inline Expected<Parsed<remove_cv_t<T>>, ParseNumError> from_chars_prefix(StrView s) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (SameAs<U, f32>) {
        auto res = detail::from_chars_f32_prefix(s);
        if (!res) return Unexpected(res.error());
        return Parsed<U>{res->value, res->rest};
    } else {
        auto res = detail::from_chars_f64_prefix(s);
        if (!res) return Unexpected(res.error());
        return Parsed<U>{res->value, res->rest};
    }
}

// Whole-slice finite hexadecimal floating-point parse (correctly rounded IEEE-754, rounding-mode independent).
// Matches std::from_chars(..., std::chars_format::hex): optional '-', no '0x'/'0X' prefix, no leading '+' or whitespace,
// hex digits with optional '.', optional binary exponent 'p'/'P' [+-] dec-digits (at least one hex digit required).
template <CharconvFloat T>
[[nodiscard]] inline Expected<remove_cv_t<T>, ParseNumError> from_chars_hex(StrView s) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (SameAs<U, f32>) {
        return detail::from_chars_hex_f32(s);
    } else {
        return detail::from_chars_hex_f64(s);
    }
}

// Prefix finite hexadecimal floating-point parse; returns parsed value and unconsumed suffix.
template <CharconvFloat T>
[[nodiscard]] inline Expected<Parsed<remove_cv_t<T>>, ParseNumError> from_chars_hex_prefix(StrView s) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (SameAs<U, f32>) {
        return detail::from_chars_hex_f32_prefix(s);
    } else {
        return detail::from_chars_hex_f64_prefix(s);
    }
}

// Formats integer into buf in radix [2, 36] (lowercase for radix > 10); returns nullopt if radix is invalid or buf too small.
template <CharconvInt T>
[[nodiscard]] inline Optional<StrView> to_chars(Span<char> buf, T value, int radix = 10) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (is_signed_v<U>) {
        return detail::to_chars_i64(buf, static_cast<i64>(value), radix);
    } else {
        return detail::to_chars_u64(buf, static_cast<u64>(value), radix);
    }
}

// Formats float into buf (shortest round-trip std::chars_format::general parity; "nan", "inf", "-inf" for non-finite).
template <CharconvFloat T>
[[nodiscard]] inline Optional<StrView> to_chars(Span<char> buf, T value) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (SameAs<U, f32>) {
        return detail::to_chars_f32(buf, value);
    } else {
        return detail::to_chars_f64(buf, value);
    }
}

// Formats float into buf with explicit FloatFormat and precision (exact IEEE-754 round-half-to-even).
// Returns nullopt if precision < 0 or buf is too small; emits "nan", "inf", "-inf" for non-finite values.
template <CharconvFloat T>
[[nodiscard]] inline Optional<StrView> to_chars(Span<char> buf, T value, FloatFormat fmt, int precision) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (SameAs<U, f32>) {
        return detail::to_chars_f32_fmt(buf, value, fmt, precision);
    } else {
        return detail::to_chars_f64_fmt(buf, value, fmt, precision);
    }
}

// Appends formatted integer to StrBuf in radix [2, 36].
template <CharconvInt T>
inline void append_chars(StrBuf &out, T value, int radix = 10) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (is_signed_v<U>) {
        detail::append_chars_i64(out, static_cast<i64>(value), radix);
    } else {
        detail::append_chars_u64(out, static_cast<u64>(value), radix);
    }
}

// Appends formatted float to StrBuf (shortest round-trip std::chars_format::general parity; "nan", "inf", "-inf").
template <CharconvFloat T>
inline void append_chars(StrBuf &out, T value) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (SameAs<U, f32>) {
        detail::append_chars_f32(out, value);
    } else {
        detail::append_chars_f64(out, value);
    }
}

// Appends formatted float to StrBuf with explicit FloatFormat and precision (exact IEEE-754 round-half-to-even).
template <CharconvFloat T>
inline void append_chars(StrBuf &out, T value, FloatFormat fmt, int precision) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (SameAs<U, f32>) {
        detail::append_chars_f32_fmt(out, value, fmt, precision);
    } else {
        detail::append_chars_f64_fmt(out, value, fmt, precision);
    }
}

} // namespace loia
