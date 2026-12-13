export module loia.core:num;

import :lang;

// === limits ===
export namespace loia {

template <class T>
struct Limits {
    static constexpr bool is_specialized = false;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = false;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = 0;
};

template <class T>
struct Limits<const T> : Limits<T> {};

template <class T>
struct Limits<volatile T> : Limits<T> {};

template <class T>
struct Limits<const volatile T> : Limits<T> {};

template <>
struct Limits<bool> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = 1;

    [[nodiscard]] static constexpr bool min() noexcept { return false; }

    [[nodiscard]] static constexpr bool max() noexcept { return true; }

    [[nodiscard]] static constexpr bool lowest() noexcept { return false; }

    [[nodiscard]] static constexpr bool epsilon() noexcept { return false; }

    [[nodiscard]] static constexpr bool infinity() noexcept { return false; }

    [[nodiscard]] static constexpr bool quiet_nan() noexcept { return false; }
};

template <>
struct Limits<char> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = (static_cast<char>(-1) < static_cast<char>(0));
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = is_signed ? (__CHAR_BIT__ - 1) : __CHAR_BIT__;

    [[nodiscard]] static constexpr char min() noexcept { return is_signed ? static_cast<char>(-__SCHAR_MAX__ - 1) : static_cast<char>(0); }

    [[nodiscard]] static constexpr char max() noexcept {
        return is_signed ? static_cast<char>(__SCHAR_MAX__) : static_cast<char>(static_cast<unsigned char>(~0u));
    }

    [[nodiscard]] static constexpr char lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr char epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr char infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr char quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<signed char> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = __CHAR_BIT__ - 1;

    [[nodiscard]] static constexpr signed char min() noexcept { return static_cast<signed char>(-__SCHAR_MAX__ - 1); }

    [[nodiscard]] static constexpr signed char max() noexcept { return static_cast<signed char>(__SCHAR_MAX__); }

    [[nodiscard]] static constexpr signed char lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr signed char epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr signed char infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr signed char quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<unsigned char> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = __CHAR_BIT__;

    [[nodiscard]] static constexpr unsigned char min() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned char max() noexcept { return static_cast<unsigned char>(~0u); }

    [[nodiscard]] static constexpr unsigned char lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned char epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned char infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned char quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<char8_t> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(char8_t) * __CHAR_BIT__);

    [[nodiscard]] static constexpr char8_t min() noexcept { return 0; }

    [[nodiscard]] static constexpr char8_t max() noexcept { return static_cast<char8_t>(~0u); }

    [[nodiscard]] static constexpr char8_t lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr char8_t epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr char8_t infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr char8_t quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<char16_t> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(char16_t) * __CHAR_BIT__);

    [[nodiscard]] static constexpr char16_t min() noexcept { return 0; }

    [[nodiscard]] static constexpr char16_t max() noexcept { return static_cast<char16_t>(~0u); }

    [[nodiscard]] static constexpr char16_t lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr char16_t epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr char16_t infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr char16_t quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<char32_t> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(char32_t) * __CHAR_BIT__);

    [[nodiscard]] static constexpr char32_t min() noexcept { return 0; }

    [[nodiscard]] static constexpr char32_t max() noexcept { return static_cast<char32_t>(~0u); }

    [[nodiscard]] static constexpr char32_t lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr char32_t epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr char32_t infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr char32_t quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<wchar_t> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = (static_cast<wchar_t>(-1) < static_cast<wchar_t>(0));
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(wchar_t) * __CHAR_BIT__ - (is_signed ? 1 : 0));

    [[nodiscard]] static constexpr wchar_t min() noexcept { return static_cast<wchar_t>(__WCHAR_MIN__); }

    [[nodiscard]] static constexpr wchar_t max() noexcept { return static_cast<wchar_t>(__WCHAR_MAX__); }

    [[nodiscard]] static constexpr wchar_t lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr wchar_t epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr wchar_t infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr wchar_t quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<short> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(short) * __CHAR_BIT__ - 1);

    [[nodiscard]] static constexpr short min() noexcept { return static_cast<short>(-__SHRT_MAX__ - 1); }

    [[nodiscard]] static constexpr short max() noexcept { return static_cast<short>(__SHRT_MAX__); }

    [[nodiscard]] static constexpr short lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr short epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr short infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr short quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<unsigned short> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(unsigned short) * __CHAR_BIT__);

    [[nodiscard]] static constexpr unsigned short min() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned short max() noexcept { return static_cast<unsigned short>(~0u); }

    [[nodiscard]] static constexpr unsigned short lowest() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned short epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned short infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr unsigned short quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<int> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(int) * __CHAR_BIT__ - 1);

    [[nodiscard]] static constexpr int min() noexcept { return -__INT_MAX__ - 1; }

    [[nodiscard]] static constexpr int max() noexcept { return __INT_MAX__; }

    [[nodiscard]] static constexpr int lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr int epsilon() noexcept { return 0; }

    [[nodiscard]] static constexpr int infinity() noexcept { return 0; }

    [[nodiscard]] static constexpr int quiet_nan() noexcept { return 0; }
};

template <>
struct Limits<unsigned int> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(unsigned int) * __CHAR_BIT__);

    [[nodiscard]] static constexpr unsigned int min() noexcept { return 0u; }

    [[nodiscard]] static constexpr unsigned int max() noexcept { return ~0u; }

    [[nodiscard]] static constexpr unsigned int lowest() noexcept { return 0u; }

    [[nodiscard]] static constexpr unsigned int epsilon() noexcept { return 0u; }

    [[nodiscard]] static constexpr unsigned int infinity() noexcept { return 0u; }

    [[nodiscard]] static constexpr unsigned int quiet_nan() noexcept { return 0u; }
};

template <>
struct Limits<long> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(long) * __CHAR_BIT__ - 1);

    [[nodiscard]] static constexpr long min() noexcept { return -__LONG_MAX__ - 1L; }

    [[nodiscard]] static constexpr long max() noexcept { return __LONG_MAX__; }

    [[nodiscard]] static constexpr long lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr long epsilon() noexcept { return 0L; }

    [[nodiscard]] static constexpr long infinity() noexcept { return 0L; }

    [[nodiscard]] static constexpr long quiet_nan() noexcept { return 0L; }
};

template <>
struct Limits<unsigned long> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(unsigned long) * __CHAR_BIT__);

    [[nodiscard]] static constexpr unsigned long min() noexcept { return 0UL; }

    [[nodiscard]] static constexpr unsigned long max() noexcept { return ~0UL; }

    [[nodiscard]] static constexpr unsigned long lowest() noexcept { return 0UL; }

    [[nodiscard]] static constexpr unsigned long epsilon() noexcept { return 0UL; }

    [[nodiscard]] static constexpr unsigned long infinity() noexcept { return 0UL; }

    [[nodiscard]] static constexpr unsigned long quiet_nan() noexcept { return 0UL; }
};

template <>
struct Limits<long long> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(long long) * __CHAR_BIT__ - 1);

    [[nodiscard]] static constexpr long long min() noexcept { return -__LONG_LONG_MAX__ - 1LL; }

    [[nodiscard]] static constexpr long long max() noexcept { return __LONG_LONG_MAX__; }

    [[nodiscard]] static constexpr long long lowest() noexcept { return min(); }

    [[nodiscard]] static constexpr long long epsilon() noexcept { return 0LL; }

    [[nodiscard]] static constexpr long long infinity() noexcept { return 0LL; }

    [[nodiscard]] static constexpr long long quiet_nan() noexcept { return 0LL; }
};

template <>
struct Limits<unsigned long long> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = false;
    static constexpr bool is_integer = true;
    static constexpr bool is_iec559 = false;
    static constexpr int digits = static_cast<int>(sizeof(unsigned long long) * __CHAR_BIT__);

    [[nodiscard]] static constexpr unsigned long long min() noexcept { return 0ULL; }

    [[nodiscard]] static constexpr unsigned long long max() noexcept { return ~0ULL; }

    [[nodiscard]] static constexpr unsigned long long lowest() noexcept { return 0ULL; }

    [[nodiscard]] static constexpr unsigned long long epsilon() noexcept { return 0ULL; }

    [[nodiscard]] static constexpr unsigned long long infinity() noexcept { return 0ULL; }

    [[nodiscard]] static constexpr unsigned long long quiet_nan() noexcept { return 0ULL; }
};

template <>
struct Limits<f32> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = false;
    static constexpr bool is_iec559 = true;
    static constexpr int digits = __FLT_MANT_DIG__;

    [[nodiscard]] static constexpr f32 min() noexcept { return __FLT_MIN__; }

    [[nodiscard]] static constexpr f32 max() noexcept { return __FLT_MAX__; }

    [[nodiscard]] static constexpr f32 lowest() noexcept { return -__FLT_MAX__; }

    [[nodiscard]] static constexpr f32 epsilon() noexcept { return __FLT_EPSILON__; }

    [[nodiscard]] static constexpr f32 infinity() noexcept { return __builtin_huge_valf(); }

    [[nodiscard]] static constexpr f32 quiet_nan() noexcept { return __builtin_nanf(""); }
};

template <>
struct Limits<f64> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = false;
    static constexpr bool is_iec559 = true;
    static constexpr int digits = __DBL_MANT_DIG__;

    [[nodiscard]] static constexpr f64 min() noexcept { return __DBL_MIN__; }

    [[nodiscard]] static constexpr f64 max() noexcept { return __DBL_MAX__; }

    [[nodiscard]] static constexpr f64 lowest() noexcept { return -__DBL_MAX__; }

    [[nodiscard]] static constexpr f64 epsilon() noexcept { return __DBL_EPSILON__; }

    [[nodiscard]] static constexpr f64 infinity() noexcept { return __builtin_huge_val(); }

    [[nodiscard]] static constexpr f64 quiet_nan() noexcept { return __builtin_nan(""); }
};

template <>
struct Limits<long double> {
    static constexpr bool is_specialized = true;
    static constexpr bool is_signed = true;
    static constexpr bool is_integer = false;
    static constexpr bool is_iec559 = true;
    static constexpr int digits = __LDBL_MANT_DIG__;

    [[nodiscard]] static constexpr long double min() noexcept { return __LDBL_MIN__; }

    [[nodiscard]] static constexpr long double max() noexcept { return __LDBL_MAX__; }

    [[nodiscard]] static constexpr long double lowest() noexcept { return -__LDBL_MAX__; }

    [[nodiscard]] static constexpr long double epsilon() noexcept { return __LDBL_EPSILON__; }

    [[nodiscard]] static constexpr long double infinity() noexcept { return __builtin_huge_vall(); }

    [[nodiscard]] static constexpr long double quiet_nan() noexcept { return __builtin_nanl(""); }
};

template <class T>
    requires(Limits<T>::is_integer)
[[nodiscard]] constexpr T min_value() noexcept {
    return Limits<T>::min();
}

template <class T>
    requires(Limits<T>::is_iec559)
[[nodiscard]] constexpr T min_positive() noexcept {
    return Limits<T>::min();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T max_value() noexcept {
    return Limits<T>::max();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T lowest_value() noexcept {
    return Limits<T>::lowest();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T epsilon() noexcept {
    return Limits<T>::epsilon();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T infinity() noexcept {
    return Limits<T>::infinity();
}

template <class T>
    requires(Limits<T>::is_specialized)
[[nodiscard]] constexpr T quiet_nan() noexcept {
    return Limits<T>::quiet_nan();
}

} // namespace loia

// === bit ===
export namespace loia {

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

// === ascii ===
export namespace loia {

[[nodiscard]] constexpr bool is_ascii(char c) noexcept { return static_cast<unsigned char>(c) <= 0x7f; }

[[nodiscard]] constexpr bool is_ascii_space(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b == ' ' || (b >= '\t' && b <= '\r');
}

[[nodiscard]] constexpr bool is_ascii_digit(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b >= '0' && b <= '9';
}

[[nodiscard]] constexpr bool is_ascii_lower(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b >= 'a' && b <= 'z';
}

[[nodiscard]] constexpr bool is_ascii_upper(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b >= 'A' && b <= 'Z';
}

[[nodiscard]] constexpr bool is_ascii_alpha(char c) noexcept { return is_ascii_lower(c) || is_ascii_upper(c); }

[[nodiscard]] constexpr bool is_ascii_alnum(char c) noexcept { return is_ascii_alpha(c) || is_ascii_digit(c); }

[[nodiscard]] constexpr bool is_ascii_print(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b >= 0x20 && b <= 0x7e;
}

[[nodiscard]] constexpr bool is_ascii_graph(char c) noexcept { return c != ' ' && is_ascii_print(c); }

[[nodiscard]] constexpr bool is_ascii_punct(char c) noexcept { return is_ascii_graph(c) && !is_ascii_alnum(c); }

[[nodiscard]] constexpr bool is_ascii_cntrl(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b < 0x20 || b == 0x7f;
}

[[nodiscard]] constexpr char to_ascii_lower(char c) noexcept { return is_ascii_upper(c) ? static_cast<char>(c + ('a' - 'A')) : c; }

[[nodiscard]] constexpr char to_ascii_upper(char c) noexcept { return is_ascii_lower(c) ? static_cast<char>(c - ('a' - 'A')) : c; }

[[nodiscard]] constexpr int ascii_hex_value(char c) noexcept {
    if (is_ascii_digit(c)) return c - '0';
    const auto b = static_cast<unsigned char>(to_ascii_lower(c));
    return b >= 'a' && b <= 'f' ? b - 'a' + 10 : -1;
}

[[nodiscard]] constexpr bool is_ascii_xdigit(char c) noexcept { return ascii_hex_value(c) >= 0; }

[[nodiscard]] constexpr bool ascii_iequal(const char *a, const char *b, usize n) noexcept {
    for (usize i = 0; i < n; ++i) {
        if (to_ascii_lower(a[i]) != to_ascii_lower(b[i])) return false;
    }
    return true;
}

} // namespace loia

// === math ===
export namespace loia {

template <FloatingPoint T>
inline constexpr T pi_v = static_cast<T>(3.141592653589793238462643383279502884L);

template <FloatingPoint T>
inline constexpr T tau_v = static_cast<T>(6.283185307179586476925286766559005768L);

template <FloatingPoint T>
inline constexpr T half_pi_v = static_cast<T>(1.570796326794896619231321691639751442L);

template <FloatingPoint T>
inline constexpr T inv_pi_v = static_cast<T>(0.318309886183790671537767526745028724L);

template <FloatingPoint T>
inline constexpr T sqrt2_v = static_cast<T>(1.414213562373095048801688724209698079L);

template <FloatingPoint T>
inline constexpr T e_v = static_cast<T>(2.718281828459045235360287471352662498L);

inline constexpr f64 kPi = pi_v<f64>;
inline constexpr f64 kTau = tau_v<f64>;
inline constexpr f64 kHalfPi = half_pi_v<f64>;
inline constexpr f64 kInvPi = inv_pi_v<f64>;
inline constexpr f64 kSqrt2 = sqrt2_v<f64>;
inline constexpr f64 kE = e_v<f64>;

inline constexpr f32 kPiF = pi_v<f32>;
inline constexpr f32 kTauF = tau_v<f32>;
inline constexpr f32 kHalfPiF = half_pi_v<f32>;
inline constexpr f32 kInvPiF = inv_pi_v<f32>;
inline constexpr f32 kSqrt2F = sqrt2_v<f32>;
inline constexpr f32 kEF = e_v<f32>;

namespace detail {

template <class A, class B>
concept MixedFloatArgs =
    is_arithmetic_v<A> && is_arithmetic_v<B> && !(SameAs<A, f32> && SameAs<B, f32>) && !(SameAs<A, f64> && SameAs<B, f64>);

template <class A, class B, class C>
concept MixedFloat3Args = is_arithmetic_v<A> && is_arithmetic_v<B> && is_arithmetic_v<C> &&
                          !(SameAs<A, f32> && SameAs<B, f32> && SameAs<C, f32>) && !(SameAs<A, f64> && SameAs<B, f64> && SameAs<C, f64>);

} // namespace detail

template <SignedIntegral T>
[[nodiscard]] constexpr T abs(T v) noexcept {
    return static_cast<T>(v < 0 ? -v : v);
}

template <UnsignedIntegral T>
constexpr T abs(T) = delete;

[[nodiscard]] constexpr f32 abs(f32 v) noexcept { return __builtin_fabsf(v); }

[[nodiscard]] constexpr f64 abs(f64 v) noexcept { return __builtin_fabs(v); }

[[nodiscard]] constexpr f32 fabs(f32 v) noexcept { return __builtin_fabsf(v); }

[[nodiscard]] constexpr f64 fabs(f64 v) noexcept { return __builtin_fabs(v); }

template <Integral T>
[[nodiscard]] constexpr f64 fabs(T v) noexcept {
    return fabs(static_cast<f64>(v));
}

[[nodiscard]] inline f32 floor(f32 v) noexcept { return __builtin_floorf(v); }

[[nodiscard]] inline f64 floor(f64 v) noexcept { return __builtin_floor(v); }

template <Integral T>
[[nodiscard]] inline f64 floor(T v) noexcept {
    return floor(static_cast<f64>(v));
}

[[nodiscard]] inline f32 ceil(f32 v) noexcept { return __builtin_ceilf(v); }

[[nodiscard]] inline f64 ceil(f64 v) noexcept { return __builtin_ceil(v); }

template <Integral T>
[[nodiscard]] inline f64 ceil(T v) noexcept {
    return ceil(static_cast<f64>(v));
}

[[nodiscard]] inline f32 trunc(f32 v) noexcept { return __builtin_truncf(v); }

[[nodiscard]] inline f64 trunc(f64 v) noexcept { return __builtin_trunc(v); }

template <Integral T>
[[nodiscard]] inline f64 trunc(T v) noexcept {
    return trunc(static_cast<f64>(v));
}

[[nodiscard]] inline f32 round(f32 v) noexcept { return __builtin_roundf(v); }

[[nodiscard]] inline f64 round(f64 v) noexcept { return __builtin_round(v); }

template <Integral T>
[[nodiscard]] inline f64 round(T v) noexcept {
    return round(static_cast<f64>(v));
}

[[nodiscard]] inline long lround(f32 v) noexcept { return __builtin_lroundf(v); }

[[nodiscard]] inline long lround(f64 v) noexcept { return __builtin_lround(v); }

template <Integral T>
[[nodiscard]] inline long lround(T v) noexcept {
    return lround(static_cast<f64>(v));
}

[[nodiscard]] inline long long llround(f32 v) noexcept { return __builtin_llroundf(v); }

[[nodiscard]] inline long long llround(f64 v) noexcept { return __builtin_llround(v); }

template <Integral T>
[[nodiscard]] inline long long llround(T v) noexcept {
    return llround(static_cast<f64>(v));
}

[[nodiscard]] inline long lrint(f32 v) noexcept { return __builtin_lrintf(v); }

[[nodiscard]] inline long lrint(f64 v) noexcept { return __builtin_lrint(v); }

template <Integral T>
[[nodiscard]] inline long lrint(T v) noexcept {
    return lrint(static_cast<f64>(v));
}

[[nodiscard]] inline long long llrint(f32 v) noexcept { return __builtin_llrintf(v); }

[[nodiscard]] inline long long llrint(f64 v) noexcept { return __builtin_llrint(v); }

template <Integral T>
[[nodiscard]] inline long long llrint(T v) noexcept {
    return llrint(static_cast<f64>(v));
}

[[nodiscard]] inline f32 nearbyint(f32 v) noexcept { return __builtin_nearbyintf(v); }

[[nodiscard]] inline f64 nearbyint(f64 v) noexcept { return __builtin_nearbyint(v); }

template <Integral T>
[[nodiscard]] inline f64 nearbyint(T v) noexcept {
    return nearbyint(static_cast<f64>(v));
}

[[nodiscard]] inline f32 sqrt(f32 v) noexcept { return __builtin_sqrtf(v); }

[[nodiscard]] inline f64 sqrt(f64 v) noexcept { return __builtin_sqrt(v); }

template <Integral T>
[[nodiscard]] inline f64 sqrt(T v) noexcept {
    return sqrt(static_cast<f64>(v));
}

[[nodiscard]] inline f32 cbrt(f32 v) noexcept { return __builtin_cbrtf(v); }

[[nodiscard]] inline f64 cbrt(f64 v) noexcept { return __builtin_cbrt(v); }

template <Integral T>
[[nodiscard]] inline f64 cbrt(T v) noexcept {
    return cbrt(static_cast<f64>(v));
}

[[nodiscard]] inline f32 fma(f32 a, f32 b, f32 c) noexcept { return __builtin_fmaf(a, b, c); }

[[nodiscard]] inline f64 fma(f64 a, f64 b, f64 c) noexcept { return __builtin_fma(a, b, c); }

template <class A, class B, class C>
    requires(detail::MixedFloat3Args<A, B, C>)
[[nodiscard]] inline f64 fma(A a, B b, C c) noexcept {
    return fma(static_cast<f64>(a), static_cast<f64>(b), static_cast<f64>(c));
}

[[nodiscard]] inline f32 fmod(f32 a, f32 b) noexcept { return __builtin_fmodf(a, b); }

[[nodiscard]] inline f64 fmod(f64 a, f64 b) noexcept { return __builtin_fmod(a, b); }

template <class A, class B>
    requires(detail::MixedFloatArgs<A, B>)
[[nodiscard]] inline f64 fmod(A a, B b) noexcept {
    return fmod(static_cast<f64>(a), static_cast<f64>(b));
}

[[nodiscard]] constexpr f32 copysign(f32 mag, f32 sgn) noexcept { return __builtin_copysignf(mag, sgn); }

[[nodiscard]] constexpr f64 copysign(f64 mag, f64 sgn) noexcept { return __builtin_copysign(mag, sgn); }

template <class A, class B>
    requires(detail::MixedFloatArgs<A, B>)
[[nodiscard]] constexpr f64 copysign(A mag, B sgn) noexcept {
    return copysign(static_cast<f64>(mag), static_cast<f64>(sgn));
}

[[nodiscard]] inline f32 hypot(f32 a, f32 b) noexcept {
#if defined(_WIN32)
    return static_cast<f32>(__builtin_hypot(static_cast<f64>(a), static_cast<f64>(b)));
#else
    return __builtin_hypotf(a, b);
#endif
}

[[nodiscard]] inline f64 hypot(f64 a, f64 b) noexcept { return __builtin_hypot(a, b); }

template <class A, class B>
    requires(detail::MixedFloatArgs<A, B>)
[[nodiscard]] inline f64 hypot(A a, B b) noexcept {
    return hypot(static_cast<f64>(a), static_cast<f64>(b));
}

[[nodiscard]] inline f32 sin(f32 v) noexcept { return __builtin_sinf(v); }

[[nodiscard]] inline f64 sin(f64 v) noexcept { return __builtin_sin(v); }

template <Integral T>
[[nodiscard]] inline f64 sin(T v) noexcept {
    return sin(static_cast<f64>(v));
}

[[nodiscard]] inline f32 cos(f32 v) noexcept { return __builtin_cosf(v); }

[[nodiscard]] inline f64 cos(f64 v) noexcept { return __builtin_cos(v); }

template <Integral T>
[[nodiscard]] inline f64 cos(T v) noexcept {
    return cos(static_cast<f64>(v));
}

[[nodiscard]] inline f32 tan(f32 v) noexcept { return __builtin_tanf(v); }

[[nodiscard]] inline f64 tan(f64 v) noexcept { return __builtin_tan(v); }

template <Integral T>
[[nodiscard]] inline f64 tan(T v) noexcept {
    return tan(static_cast<f64>(v));
}

[[nodiscard]] inline f32 sinh(f32 v) noexcept { return __builtin_sinhf(v); }

[[nodiscard]] inline f64 sinh(f64 v) noexcept { return __builtin_sinh(v); }

template <Integral T>
[[nodiscard]] inline f64 sinh(T v) noexcept {
    return sinh(static_cast<f64>(v));
}

[[nodiscard]] inline f32 cosh(f32 v) noexcept { return __builtin_coshf(v); }

[[nodiscard]] inline f64 cosh(f64 v) noexcept { return __builtin_cosh(v); }

template <Integral T>
[[nodiscard]] inline f64 cosh(T v) noexcept {
    return cosh(static_cast<f64>(v));
}

[[nodiscard]] inline f32 tanh(f32 v) noexcept { return __builtin_tanhf(v); }

[[nodiscard]] inline f64 tanh(f64 v) noexcept { return __builtin_tanh(v); }

template <Integral T>
[[nodiscard]] inline f64 tanh(T v) noexcept {
    return tanh(static_cast<f64>(v));
}

[[nodiscard]] inline f32 asin(f32 v) noexcept { return __builtin_asinf(v); }

[[nodiscard]] inline f64 asin(f64 v) noexcept { return __builtin_asin(v); }

template <Integral T>
[[nodiscard]] inline f64 asin(T v) noexcept {
    return asin(static_cast<f64>(v));
}

[[nodiscard]] inline f32 acos(f32 v) noexcept { return __builtin_acosf(v); }

[[nodiscard]] inline f64 acos(f64 v) noexcept { return __builtin_acos(v); }

template <Integral T>
[[nodiscard]] inline f64 acos(T v) noexcept {
    return acos(static_cast<f64>(v));
}

[[nodiscard]] inline f32 atan(f32 v) noexcept { return __builtin_atanf(v); }

[[nodiscard]] inline f64 atan(f64 v) noexcept { return __builtin_atan(v); }

template <Integral T>
[[nodiscard]] inline f64 atan(T v) noexcept {
    return atan(static_cast<f64>(v));
}

[[nodiscard]] inline f32 atan2(f32 y, f32 x) noexcept { return __builtin_atan2f(y, x); }

[[nodiscard]] inline f64 atan2(f64 y, f64 x) noexcept { return __builtin_atan2(y, x); }

template <class A, class B>
    requires(detail::MixedFloatArgs<A, B>)
[[nodiscard]] inline f64 atan2(A y, B x) noexcept {
    return atan2(static_cast<f64>(y), static_cast<f64>(x));
}

[[nodiscard]] inline f32 exp(f32 v) noexcept { return __builtin_expf(v); }

[[nodiscard]] inline f64 exp(f64 v) noexcept { return __builtin_exp(v); }

template <Integral T>
[[nodiscard]] inline f64 exp(T v) noexcept {
    return exp(static_cast<f64>(v));
}

[[nodiscard]] inline f32 exp2(f32 v) noexcept { return __builtin_exp2f(v); }

[[nodiscard]] inline f64 exp2(f64 v) noexcept { return __builtin_exp2(v); }

template <Integral T>
[[nodiscard]] inline f64 exp2(T v) noexcept {
    return exp2(static_cast<f64>(v));
}

[[nodiscard]] inline f32 log(f32 v) noexcept { return __builtin_logf(v); }

[[nodiscard]] inline f64 log(f64 v) noexcept { return __builtin_log(v); }

template <Integral T>
[[nodiscard]] inline f64 log(T v) noexcept {
    return log(static_cast<f64>(v));
}

[[nodiscard]] inline f32 log2(f32 v) noexcept { return __builtin_log2f(v); }

[[nodiscard]] inline f64 log2(f64 v) noexcept { return __builtin_log2(v); }

template <Integral T>
[[nodiscard]] inline f64 log2(T v) noexcept {
    return log2(static_cast<f64>(v));
}

[[nodiscard]] inline f32 log10(f32 v) noexcept { return __builtin_log10f(v); }

[[nodiscard]] inline f64 log10(f64 v) noexcept { return __builtin_log10(v); }

template <Integral T>
[[nodiscard]] inline f64 log10(T v) noexcept {
    return log10(static_cast<f64>(v));
}

[[nodiscard]] inline f32 pow(f32 base, f32 exponent) noexcept { return __builtin_powf(base, exponent); }

[[nodiscard]] inline f64 pow(f64 base, f64 exponent) noexcept { return __builtin_pow(base, exponent); }

template <class A, class B>
    requires(detail::MixedFloatArgs<A, B>)
[[nodiscard]] inline f64 pow(A base, B exponent) noexcept {
    return pow(static_cast<f64>(base), static_cast<f64>(exponent));
}

[[nodiscard]] inline f32 ldexp(f32 v, int exponent) noexcept {
#if defined(_WIN32)
    return static_cast<f32>(__builtin_ldexp(static_cast<f64>(v), exponent));
#else
    return __builtin_ldexpf(v, exponent);
#endif
}

[[nodiscard]] inline f64 ldexp(f64 v, int exponent) noexcept { return __builtin_ldexp(v, exponent); }

[[nodiscard]] inline f32 frexp(f32 v, int *exponent) noexcept {
#if defined(_WIN32)
    return static_cast<f32>(__builtin_frexp(static_cast<f64>(v), exponent));
#else
    return __builtin_frexpf(v, exponent);
#endif
}

[[nodiscard]] inline f64 frexp(f64 v, int *exponent) noexcept { return __builtin_frexp(v, exponent); }

[[nodiscard]] constexpr bool is_nan(f32 v) noexcept { return __builtin_isnan(v) != 0; }

[[nodiscard]] constexpr bool is_nan(f64 v) noexcept { return __builtin_isnan(v) != 0; }

template <Integral T>
[[nodiscard]] constexpr bool is_nan(T v) noexcept {
    return is_nan(static_cast<f64>(v));
}

[[nodiscard]] constexpr bool is_inf(f32 v) noexcept { return __builtin_isinf(v) != 0; }

[[nodiscard]] constexpr bool is_inf(f64 v) noexcept { return __builtin_isinf(v) != 0; }

template <Integral T>
[[nodiscard]] constexpr bool is_inf(T v) noexcept {
    return is_inf(static_cast<f64>(v));
}

[[nodiscard]] constexpr bool is_finite(f32 v) noexcept { return __builtin_isfinite(v) != 0; }

[[nodiscard]] constexpr bool is_finite(f64 v) noexcept { return __builtin_isfinite(v) != 0; }

template <Integral T>
[[nodiscard]] constexpr bool is_finite(T v) noexcept {
    return is_finite(static_cast<f64>(v));
}

[[nodiscard]] constexpr bool is_normal(f32 v) noexcept { return __builtin_isnormal(v) != 0; }

[[nodiscard]] constexpr bool is_normal(f64 v) noexcept { return __builtin_isnormal(v) != 0; }

template <Integral T>
[[nodiscard]] constexpr bool is_normal(T v) noexcept {
    return is_normal(static_cast<f64>(v));
}

[[nodiscard]] constexpr bool signbit(f32 v) noexcept { return __builtin_signbit(v) != 0; }

[[nodiscard]] constexpr bool signbit(f64 v) noexcept { return __builtin_signbit(v) != 0; }

template <Integral T>
[[nodiscard]] constexpr bool signbit(T v) noexcept {
    return signbit(static_cast<f64>(v));
}

namespace detail {

template <FloatingPoint T>
[[nodiscard]] constexpr T lerp_impl(T a, T b, T t) noexcept {
    if ((a <= T{0} && b >= T{0}) || (a >= T{0} && b <= T{0})) {
        return t * b + (T{1} - t) * a;
    }
    if (t == T{1}) {
        return b;
    }
    const T x = a + t * (b - a);
    if ((t > T{1}) == (b > a)) {
        return b < x ? x : b;
    }
    return x < b ? x : b;
}

} // namespace detail

[[nodiscard]] constexpr f32 lerp(f32 a, f32 b, f32 t) noexcept { return detail::lerp_impl(a, b, t); }

[[nodiscard]] constexpr f64 lerp(f64 a, f64 b, f64 t) noexcept { return detail::lerp_impl(a, b, t); }

[[nodiscard]] constexpr bool approx_eq(f32 a, f32 b, f32 eps) noexcept {
    if (a == b) return true;
    return fabs(a - b) <= eps;
}

[[nodiscard]] constexpr bool approx_eq(f64 a, f64 b, f64 eps) noexcept {
    if (a == b) return true;
    return fabs(a - b) <= eps;
}

} // namespace loia

// === atomic ===
export namespace loia {

enum class MemoryOrder : int {
    Relaxed = __ATOMIC_RELAXED,
    Consume = __ATOMIC_CONSUME,
    Acquire = __ATOMIC_ACQUIRE,
    Release = __ATOMIC_RELEASE,
    AcqRel = __ATOMIC_ACQ_REL,
    SeqCst = __ATOMIC_SEQ_CST,
};

inline void atomic_thread_fence(MemoryOrder order) noexcept { __atomic_thread_fence(static_cast<int>(order)); }

inline void atomic_signal_fence(MemoryOrder order) noexcept { __atomic_signal_fence(static_cast<int>(order)); }

namespace detail {

[[nodiscard]] constexpr MemoryOrder default_cas_failure_order(MemoryOrder order) noexcept {
    switch (order) {
        case MemoryOrder::Release: return MemoryOrder::Relaxed;
        case MemoryOrder::AcqRel: return MemoryOrder::Acquire;
        default: return order;
    }
}

[[nodiscard]] constexpr bool is_valid_load_order(MemoryOrder order) noexcept {
    return order != MemoryOrder::Release && order != MemoryOrder::AcqRel;
}

[[nodiscard]] constexpr bool is_valid_store_order(MemoryOrder order) noexcept {
    return order != MemoryOrder::Consume && order != MemoryOrder::Acquire && order != MemoryOrder::AcqRel;
}

[[nodiscard]] constexpr bool is_valid_cas_failure_order(MemoryOrder order) noexcept {
    return order != MemoryOrder::Release && order != MemoryOrder::AcqRel;
}

template <class T>
inline void clear_atomic_padding(T &val) noexcept {
#if __has_builtin(__builtin_clear_padding)
    __builtin_clear_padding(loia::addressof(val));
#else
    (void) val;
#endif
}

template <usize Size>
struct AtomicUnsigned;

template <>
struct AtomicUnsigned<1> {
    using type = u8;
};

template <>
struct AtomicUnsigned<2> {
    using type = u16;
};

template <>
struct AtomicUnsigned<4> {
    using type = u32;
};

template <>
struct AtomicUnsigned<8> {
    using type = u64;
};

template <class T>
using atomic_unsigned_t = typename AtomicUnsigned<sizeof(T)>::type;

template <class T>
[[nodiscard]] constexpr T atomic_wrapping_add(T a, T b) noexcept {
    using U = atomic_unsigned_t<T>;
    return static_cast<T>(static_cast<U>(static_cast<U>(a) + static_cast<U>(b)));
}

template <class T>
[[nodiscard]] constexpr T atomic_wrapping_sub(T a, T b) noexcept {
    using U = atomic_unsigned_t<T>;
    return static_cast<T>(static_cast<U>(static_cast<U>(a) - static_cast<U>(b)));
}

template <class T>
concept AtomicValue = is_object_v<T> && !is_const_v<T> && !is_volatile_v<T> && !is_array_v<T> && is_trivially_copyable_v<T> &&
                      (sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8);

template <class T>
concept AtomicIntegral = is_integral_v<T> && !SameAs<T, bool>;

template <class T>
concept AtomicObjectPointer = is_pointer_v<T> && is_object_v<remove_pointer_t<T>>;

} // namespace detail

template <class T>
    requires(detail::AtomicValue<T>)
struct Atomic {
    using value_type = T;

    static constexpr bool is_always_lock_free = __atomic_always_lock_free(sizeof(T), nullptr);

    constexpr Atomic() noexcept
        requires(is_default_constructible_v<T>)
        : value_{} {
        if !consteval {
            detail::clear_atomic_padding(value_.val);
        }
    }

    constexpr Atomic(T desired) noexcept : value_{desired} {
        if !consteval {
            detail::clear_atomic_padding(value_.val);
        }
    }

    Atomic(const Atomic &) = delete;
    Atomic &operator=(const Atomic &) = delete;
    Atomic(Atomic &&) = delete;
    Atomic &operator=(Atomic &&) = delete;

    [[nodiscard]] bool is_lock_free() const noexcept { return __atomic_is_lock_free(sizeof(T), loia::addressof(value_)); }

    [[nodiscard]] T load(MemoryOrder order = MemoryOrder::SeqCst) const noexcept {
        detail::debug_assert(detail::is_valid_load_order(order));
        ResultSlot out;
        __atomic_load(loia::addressof(value_), loia::addressof(out.aligned), static_cast<int>(order));
        return out.aligned.val;
    }

    void store(T desired, MemoryOrder order = MemoryOrder::SeqCst) noexcept {
        detail::debug_assert(detail::is_valid_store_order(order));
        detail::clear_atomic_padding(desired);
        AlignedStorage src{desired};
        __atomic_store(loia::addressof(value_), loia::addressof(src), static_cast<int>(order));
    }

    T exchange(T desired, MemoryOrder order = MemoryOrder::SeqCst) noexcept {
        detail::clear_atomic_padding(desired);
        AlignedStorage src{desired};
        ResultSlot out;
        __atomic_exchange(loia::addressof(value_), loia::addressof(src), loia::addressof(out.aligned), static_cast<int>(order));
        return out.aligned.val;
    }

    bool compare_exchange_weak(T &expected, T desired, MemoryOrder success, MemoryOrder failure) noexcept {
        detail::debug_assert(detail::is_valid_cas_failure_order(failure));
        const MemoryOrder safe_failure = detail::default_cas_failure_order(failure);
        detail::clear_atomic_padding(desired);
        AlignedStorage src{desired};
        ResultSlot exp_slot;
        __builtin_memcpy(exp_slot.raw, loia::addressof(expected), sizeof(T));
        detail::clear_atomic_padding(exp_slot.aligned.val);
        const bool ok = __atomic_compare_exchange(loia::addressof(value_), loia::addressof(exp_slot.aligned), loia::addressof(src), true,
                                                  static_cast<int>(success), static_cast<int>(safe_failure));
        if (!ok) {
            __builtin_memcpy(loia::addressof(expected), exp_slot.raw, sizeof(T));
        }
        return ok;
    }

    bool compare_exchange_weak(T &expected, T desired, MemoryOrder order = MemoryOrder::SeqCst) noexcept {
        return compare_exchange_weak(expected, desired, order, detail::default_cas_failure_order(order));
    }

    bool compare_exchange_strong(T &expected, T desired, MemoryOrder success, MemoryOrder failure) noexcept {
        detail::debug_assert(detail::is_valid_cas_failure_order(failure));
        const MemoryOrder safe_failure = detail::default_cas_failure_order(failure);
        detail::clear_atomic_padding(desired);
        AlignedStorage src{desired};
        ResultSlot exp_slot;
        __builtin_memcpy(exp_slot.raw, loia::addressof(expected), sizeof(T));
        detail::clear_atomic_padding(exp_slot.aligned.val);
        const bool ok = __atomic_compare_exchange(loia::addressof(value_), loia::addressof(exp_slot.aligned), loia::addressof(src), false,
                                                  static_cast<int>(success), static_cast<int>(safe_failure));
        if (!ok) {
            __builtin_memcpy(loia::addressof(expected), exp_slot.raw, sizeof(T));
        }
        return ok;
    }

    bool compare_exchange_strong(T &expected, T desired, MemoryOrder order = MemoryOrder::SeqCst) noexcept {
        return compare_exchange_strong(expected, desired, order, detail::default_cas_failure_order(order));
    }

    operator T() const noexcept { return load(); }

    T operator=(T desired) noexcept {
        store(desired);
        return desired;
    }

    // Integral fetch and compound assignment operations (excluding bool).

    T fetch_add(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_add(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T fetch_sub(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_sub(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T fetch_and(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_and(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T fetch_or(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_or(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T fetch_xor(T arg, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return __atomic_fetch_xor(loia::addressof(value_.val), arg, static_cast<int>(order));
    }

    T operator++() noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return detail::atomic_wrapping_add(fetch_add(static_cast<T>(1)), static_cast<T>(1));
    }

    T operator++(int) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return fetch_add(static_cast<T>(1));
    }

    T operator--() noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return detail::atomic_wrapping_sub(fetch_sub(static_cast<T>(1)), static_cast<T>(1));
    }

    T operator--(int) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return fetch_sub(static_cast<T>(1));
    }

    T operator+=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return detail::atomic_wrapping_add(fetch_add(arg), arg);
    }

    T operator-=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return detail::atomic_wrapping_sub(fetch_sub(arg), arg);
    }

    T operator&=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return static_cast<T>(fetch_and(arg) & arg);
    }

    T operator|=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return static_cast<T>(fetch_or(arg) | arg);
    }

    T operator^=(T arg) noexcept
        requires(detail::AtomicIntegral<T>)
    {
        return static_cast<T>(fetch_xor(arg) ^ arg);
    }

    // Object pointer arithmetic operations (scaled by sizeof(remove_pointer_t<T>)).

    T fetch_add(isize delta, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        using Pointee = remove_pointer_t<T>;
        const isize byte_delta = static_cast<isize>(static_cast<usize>(delta) * sizeof(Pointee));
        return __atomic_fetch_add(loia::addressof(value_.val), byte_delta, static_cast<int>(order));
    }

    T fetch_sub(isize delta, MemoryOrder order = MemoryOrder::SeqCst) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        using Pointee = remove_pointer_t<T>;
        const isize byte_delta = static_cast<isize>(static_cast<usize>(delta) * sizeof(Pointee));
        return __atomic_fetch_sub(loia::addressof(value_.val), byte_delta, static_cast<int>(order));
    }

    T operator++() noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_add(1) + 1;
    }

    T operator++(int) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_add(1);
    }

    T operator--() noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_sub(1) - 1;
    }

    T operator--(int) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_sub(1);
    }

    T operator+=(isize delta) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_add(delta) + delta;
    }

    T operator-=(isize delta) noexcept
        requires(detail::AtomicObjectPointer<T>)
    {
        return fetch_sub(delta) - delta;
    }

private:
    struct alignas(sizeof(T)) AlignedStorage {
        T val;
    };

    union ResultSlot {
        unsigned char raw[sizeof(T)];
        AlignedStorage aligned;

        ResultSlot() noexcept {}
    };

    AlignedStorage value_;
};

} // namespace loia

// === time ===
export namespace loia {

struct Duration {
    constexpr Duration() noexcept = default;

    [[nodiscard]] static constexpr Duration zero() noexcept { return Duration(0); }

    [[nodiscard]] static constexpr Duration ns(i64 n) noexcept { return Duration(n); }

    [[nodiscard]] static constexpr Duration us(i64 n) noexcept { return Duration(n * 1'000LL); }

    [[nodiscard]] static constexpr Duration ms(i64 n) noexcept { return Duration(n * 1'000'000LL); }

    [[nodiscard]] static constexpr Duration s(i64 n) noexcept { return Duration(n * 1'000'000'000LL); }

    [[nodiscard]] static constexpr Duration from_seconds_f64(double secs) noexcept { return Duration(static_cast<i64>(secs * 1e9)); }

    [[nodiscard]] constexpr i64 as_ns() const noexcept { return nanos_; }

    [[nodiscard]] constexpr i64 as_us() const noexcept { return nanos_ / 1'000LL; }

    [[nodiscard]] constexpr i64 as_ms() const noexcept { return nanos_ / 1'000'000LL; }

    [[nodiscard]] constexpr i64 as_s() const noexcept { return nanos_ / 1'000'000'000LL; }

    [[nodiscard]] constexpr double as_us_f64() const noexcept { return static_cast<double>(nanos_) * 1e-3; }

    [[nodiscard]] constexpr double as_ms_f64() const noexcept { return static_cast<double>(nanos_) * 1e-6; }

    [[nodiscard]] constexpr double as_s_f64() const noexcept { return static_cast<double>(nanos_) * 1e-9; }

    [[nodiscard]] constexpr Duration abs() const noexcept {
        constexpr i64 kMinI64 = static_cast<i64>(u64(1) << 63);
        constexpr i64 kMaxI64 = static_cast<i64>((~u64(0)) >> 1);
        if (nanos_ >= 0) return *this;
        return Duration(nanos_ == kMinI64 ? kMaxI64 : -nanos_);
    }

    [[nodiscard]] constexpr Duration operator-() const noexcept { return Duration(-nanos_); }

    constexpr Duration &operator+=(Duration rhs) noexcept {
        nanos_ += rhs.nanos_;
        return *this;
    }

    constexpr Duration &operator-=(Duration rhs) noexcept {
        nanos_ -= rhs.nanos_;
        return *this;
    }

    constexpr Duration &operator*=(i64 factor) noexcept {
        nanos_ *= factor;
        return *this;
    }

    constexpr Duration &operator/=(i64 divisor) noexcept {
        detail::debug_assert(divisor != 0);
        nanos_ /= divisor;
        return *this;
    }

    friend constexpr Duration operator+(Duration a, Duration b) noexcept { return Duration(a.nanos_ + b.nanos_); }

    friend constexpr Duration operator-(Duration a, Duration b) noexcept { return Duration(a.nanos_ - b.nanos_); }

    friend constexpr Duration operator*(Duration d, i64 factor) noexcept { return Duration(d.nanos_ * factor); }

    friend constexpr Duration operator*(i64 factor, Duration d) noexcept { return Duration(factor * d.nanos_); }

    friend constexpr Duration operator/(Duration d, i64 divisor) noexcept {
        detail::debug_assert(divisor != 0);
        return Duration(d.nanos_ / divisor);
    }

    friend constexpr i64 operator/(Duration a, Duration b) noexcept {
        detail::debug_assert(b.nanos_ != 0);
        return a.nanos_ / b.nanos_;
    }

    friend constexpr bool operator==(Duration a, Duration b) noexcept = default;
    friend constexpr bool operator!=(Duration a, Duration b) noexcept = default;

    friend constexpr bool operator<(Duration a, Duration b) noexcept { return a.nanos_ < b.nanos_; }

    friend constexpr bool operator<=(Duration a, Duration b) noexcept { return a.nanos_ <= b.nanos_; }

    friend constexpr bool operator>(Duration a, Duration b) noexcept { return a.nanos_ > b.nanos_; }

    friend constexpr bool operator>=(Duration a, Duration b) noexcept { return a.nanos_ >= b.nanos_; }

private:
    constexpr explicit Duration(i64 nanos) noexcept : nanos_(nanos) {}

    i64 nanos_ = 0;
};

struct TimePoint {
    constexpr TimePoint() noexcept = default;

    constexpr explicit TimePoint(i64 nanos) noexcept : nanos_(nanos) {}

    [[nodiscard]] constexpr Duration since_epoch() const noexcept { return Duration::ns(nanos_); }

    [[nodiscard]] Duration elapsed() const noexcept;

    constexpr TimePoint &operator+=(Duration d) noexcept {
        nanos_ += d.as_ns();
        return *this;
    }

    constexpr TimePoint &operator-=(Duration d) noexcept {
        nanos_ -= d.as_ns();
        return *this;
    }

    friend constexpr Duration operator-(TimePoint a, TimePoint b) noexcept { return Duration::ns(a.nanos_ - b.nanos_); }

    friend constexpr TimePoint operator+(TimePoint tp, Duration d) noexcept { return TimePoint(tp.nanos_ + d.as_ns()); }

    friend constexpr TimePoint operator+(Duration d, TimePoint tp) noexcept { return TimePoint(d.as_ns() + tp.nanos_); }

    friend constexpr TimePoint operator-(TimePoint tp, Duration d) noexcept { return TimePoint(tp.nanos_ - d.as_ns()); }

    friend constexpr bool operator==(TimePoint a, TimePoint b) noexcept = default;
    friend constexpr bool operator!=(TimePoint a, TimePoint b) noexcept = default;

    friend constexpr bool operator<(TimePoint a, TimePoint b) noexcept { return a.nanos_ < b.nanos_; }

    friend constexpr bool operator<=(TimePoint a, TimePoint b) noexcept { return a.nanos_ <= b.nanos_; }

    friend constexpr bool operator>(TimePoint a, TimePoint b) noexcept { return a.nanos_ > b.nanos_; }

    friend constexpr bool operator>=(TimePoint a, TimePoint b) noexcept { return a.nanos_ >= b.nanos_; }

private:
    i64 nanos_ = 0;
};

struct CivilDateTime {
    i32 year = 1970;
    u8 month = 1;
    u8 day = 1;
    u8 hour = 0;
    u8 minute = 0;
    u8 second = 0;
    u32 nanosecond = 0;

    friend constexpr bool operator==(const CivilDateTime &, const CivilDateTime &) noexcept = default;
};

namespace detail {

// Positive divisor. Computing the remainder directly also works for min_value<i64>().
struct TimeSplit {
    i64 whole;
    i64 remainder;
};

constexpr TimeSplit split_time(i64 value, i64 unit) noexcept {
    const i64 q = value / unit;
    const i64 r = value % unit;
    return r < 0 ? TimeSplit{q - 1, r + unit} : TimeSplit{q, r};
}

} // namespace detail

// Proleptic Gregorian calendar, for dates whose year fits in i32.
// Apply the offset to the sub-day part so adding it cannot overflow unix_seconds.
[[nodiscard]] constexpr CivilDateTime civil_from_unix_seconds(i64 unix_seconds, i32 utc_offset_minutes = 0) noexcept {
    constexpr i64 seconds_per_day = 86'400;
    const auto [carry, second_of_day] =
        detail::split_time(unix_seconds % seconds_per_day + static_cast<i64>(utc_offset_minutes) * 60, seconds_per_day);
    const i64 days = unix_seconds / seconds_per_day + carry;

    // Howard Hinnant's civil_from_days, with 400-year eras starting on March 1.
    const auto [era, day_of_era] = detail::split_time(days + 719468, 146097);
    const i64 year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    const i64 day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    const i64 march_month = (5 * day_of_year + 2) / 153;
    const i64 day = day_of_year - (153 * march_month + 2) / 5 + 1;
    const i64 month = march_month < 10 ? march_month + 3 : march_month - 9;
    const i64 year = era * 400 + year_of_era + (month <= 2);
    return {static_cast<i32>(year),
            static_cast<u8>(month),
            static_cast<u8>(day),
            static_cast<u8>(second_of_day / 3600),
            static_cast<u8>(second_of_day / 60 % 60),
            static_cast<u8>(second_of_day % 60)};
}

struct SystemTime {
    constexpr SystemTime() noexcept = default;

    [[nodiscard]] static constexpr SystemTime from_unix_epoch(Duration d) noexcept { return SystemTime(d.as_ns()); }

    [[nodiscard]] constexpr Duration since_unix_epoch() const noexcept { return Duration::ns(nanos_); }

    [[nodiscard]] constexpr CivilDateTime to_civil(i32 utc_offset_minutes = 0) const noexcept {
        const auto [seconds, nanos] = detail::split_time(nanos_, 1'000'000'000);
        CivilDateTime result = civil_from_unix_seconds(seconds, utc_offset_minutes);
        result.nanosecond = static_cast<u32>(nanos);
        return result;
    }

    constexpr SystemTime &operator+=(Duration d) noexcept {
        nanos_ += d.as_ns();
        return *this;
    }

    constexpr SystemTime &operator-=(Duration d) noexcept {
        nanos_ -= d.as_ns();
        return *this;
    }

    friend constexpr Duration operator-(SystemTime a, SystemTime b) noexcept { return Duration::ns(a.nanos_ - b.nanos_); }

    friend constexpr SystemTime operator+(SystemTime t, Duration d) noexcept { return SystemTime(t.nanos_ + d.as_ns()); }

    friend constexpr SystemTime operator+(Duration d, SystemTime t) noexcept { return SystemTime(d.as_ns() + t.nanos_); }

    friend constexpr SystemTime operator-(SystemTime t, Duration d) noexcept { return SystemTime(t.nanos_ - d.as_ns()); }

    friend constexpr bool operator==(SystemTime a, SystemTime b) noexcept = default;
    friend constexpr bool operator!=(SystemTime a, SystemTime b) noexcept = default;

    friend constexpr bool operator<(SystemTime a, SystemTime b) noexcept { return a.nanos_ < b.nanos_; }

    friend constexpr bool operator<=(SystemTime a, SystemTime b) noexcept { return a.nanos_ <= b.nanos_; }

    friend constexpr bool operator>(SystemTime a, SystemTime b) noexcept { return a.nanos_ > b.nanos_; }

    friend constexpr bool operator>=(SystemTime a, SystemTime b) noexcept { return a.nanos_ >= b.nanos_; }

private:
    constexpr explicit SystemTime(i64 nanos) noexcept : nanos_(nanos) {}

    i64 nanos_ = 0;
};

struct SteadyClock {
    [[nodiscard]] static TimePoint now() noexcept;
};

inline Duration TimePoint::elapsed() const noexcept { return SteadyClock::now() - *this; }

struct SystemClock {
    [[nodiscard]] static SystemTime now() noexcept;
};

} // namespace loia
