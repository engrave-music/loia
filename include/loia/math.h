#pragma once

#include "loia/traits.h"
#include "loia/types.h"

namespace loia {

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
