#pragma once

#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/traits.h"
#include "loia/types.h"
#include "loia/utility.h"

namespace loia {

template <class... Ts>
class Tuple;

namespace detail {

inline constexpr u64 kHashSecret0 = 0x2d358dccaa6c78a5ULL;
inline constexpr u64 kHashSecret1 = 0x8bb84b93962eacc9ULL;
inline constexpr u64 kHashSecret2 = 0x4b33a62ed433d4a3ULL;
inline constexpr u64 kHashSecret3 = 0x4d5a2da51de1aa47ULL;
inline constexpr u64 kDefaultHashSeed = 0xa0761d6478bd642fULL;

constexpr void mul128(u64 &a, u64 &b) noexcept {
#if defined(__SIZEOF_INT128__)
    __extension__ using u128 = unsigned __int128;
    const u128 r = static_cast<u128>(a) * static_cast<u128>(b);
    a = static_cast<u64>(r);
    b = static_cast<u64>(r >> 64);
#else
    const u64 ha = a >> 32;
    const u64 la = static_cast<u32>(a);
    const u64 hb = b >> 32;
    const u64 lb = static_cast<u32>(b);
    const u64 rh = ha * hb;
    const u64 rm0 = ha * lb;
    const u64 rm1 = hb * la;
    const u64 rl = la * lb;
    const u64 t = rl + (rm0 << 32);
    const u64 c0 = t < rl ? 1ULL : 0ULL;
    const u64 lo = t + (rm1 << 32);
    const u64 c1 = lo < t ? 1ULL : 0ULL;
    const u64 hi = rh + (rm0 >> 32) + (rm1 >> 32) + c0 + c1;
    a = lo;
    b = hi;
#endif
}

[[nodiscard]] constexpr u64 wymix(u64 a, u64 b) noexcept {
    mul128(a, b);
    return a ^ b;
}

[[nodiscard]] inline u64 read_u64_unaligned(const u8 *p) noexcept {
    u64 v = 0;
    __builtin_memcpy(&v, p, 8);
    return v;
}

[[nodiscard]] inline u32 read_u32_unaligned(const u8 *p) noexcept {
    u32 v = 0;
    __builtin_memcpy(&v, p, 4);
    return v;
}

[[nodiscard]] inline u64 read_small_bytes(const u8 *p, usize k) noexcept {
    return (static_cast<u64>(p[0]) << 16) | (static_cast<u64>(p[k >> 1]) << 8) | static_cast<u64>(p[k - 1]);
}

[[nodiscard]] inline u64 finish_hash_bytes(u64 a, u64 b, usize len, u64 seed) noexcept {
    a ^= kHashSecret1;
    b ^= seed;
    mul128(a, b);
    return wymix(a ^ kHashSecret0 ^ static_cast<u64>(len), b ^ kHashSecret1);
}

[[nodiscard]] u64 hash_bytes_long(const void *data, usize len, u64 seed) noexcept;

template <class S>
concept CharStringLike = !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> && requires(const remove_cvref_t<S> &s) {
    requires(SameAs<decltype(s.data()), const char *> || SameAs<decltype(s.data()), char *>);
    { s.size() } -> Integral;
};

template <class S>
concept TransparentStrArg = SameAs<remove_cvref_t<S>, StrView> || SameAs<remove_cvref_t<S>, String> || SameAs<decay_t<S>, const char *> ||
                            SameAs<decay_t<S>, char *> || CharStringLike<S>;

[[nodiscard]] constexpr StrView to_str_view(StrView sv) noexcept { return sv; }

[[nodiscard]] constexpr StrView to_str_view(const String &s) noexcept { return s.view(); }

[[nodiscard]] constexpr StrView to_str_view(const char *s) noexcept { return s ? StrView(s) : StrView(); }

template <CharStringLike S>
    requires(!SameAs<remove_cvref_t<S>, StrView> && !SameAs<remove_cvref_t<S>, String>)
[[nodiscard]] constexpr StrView to_str_view(const S &s) noexcept {
    return StrView(s.data(), static_cast<usize>(s.size()));
}

template <usize I, class T>
constexpr decltype(auto) adl_tuple_get(const T &t) noexcept {
    return get<I>(t);
}

} // namespace detail

[[nodiscard]] constexpr u64 hash_u64(u64 x) noexcept {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

[[nodiscard]] constexpr u64 hash_combine(u64 h1, u64 h2) noexcept {
    return detail::wymix(h1 ^ detail::kHashSecret0, h2 ^ detail::kHashSecret1);
}

[[nodiscard]] inline u64 hash_bytes(const void *data, usize len, u64 seed = detail::kDefaultHashSeed) noexcept {
    seed ^= detail::wymix(seed ^ detail::kHashSecret0, detail::kHashSecret1);
    if (len > 16) return detail::hash_bytes_long(data, len, seed);
    u64 a = 0;
    u64 b = 0;
    if (len >= 4) {
        const auto *p = static_cast<const u8 *>(data);
        const usize mid = (len >> 3) << 2;
        a = (static_cast<u64>(detail::read_u32_unaligned(p)) << 32) | detail::read_u32_unaligned(p + mid);
        b = (static_cast<u64>(detail::read_u32_unaligned(p + len - 4)) << 32) | detail::read_u32_unaligned(p + len - 4 - mid);
    } else if (len > 0) {
        const auto *p = static_cast<const u8 *>(data);
        a = detail::read_small_bytes(p, len);
    }
    return detail::finish_hash_bytes(a, b, len, seed);
}

template <class H>
inline constexpr bool is_avalanching_v = requires { typename remove_cvref_t<H>::is_avalanching; };

template <class T>
inline constexpr bool is_transparent_v = requires { typename remove_cvref_t<T>::is_transparent; };

template <class H, class K>
concept NothrowHasher = requires(H &h, K &&k) {
    { h(static_cast<K &&>(k)) } noexcept -> NothrowConvertibleTo<u64>;
    { static_cast<u64>(h(static_cast<K &&>(k))) } noexcept;
};

template <class T, class Enable = void>
struct Hash {};

namespace detail {

template <class T>
concept Hashable = is_nothrow_default_constructible_v<Hash<remove_cv_t<T>>> && NothrowHasher<const Hash<remove_cv_t<T>>, const T &>;

} // namespace detail

template <class T>
struct Hash<T, enable_if_t<!is_const_v<T> && !is_volatile_v<T> && is_integral_v<T>>> {
    using is_avalanching = void;

    [[nodiscard]] constexpr u64 operator()(T v) const noexcept {
        if constexpr (sizeof(T) <= sizeof(u64)) {
            return hash_u64(static_cast<u64>(v));
        } else {
            const u64 lo = static_cast<u64>(v);
            const u64 hi = static_cast<u64>(v >> 64);
            return hash_combine(hash_u64(lo), hash_u64(hi));
        }
    }
};

template <class T>
struct Hash<T, enable_if_t<!is_const_v<T> && !is_volatile_v<T> && is_enum_v<T>>> {
    using is_avalanching = void;

    [[nodiscard]] constexpr u64 operator()(T v) const noexcept { return hash_u64(static_cast<u64>(loia::to_underlying(v))); }
};

template <class T>
struct Hash<T *> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const T *p) const noexcept { return hash_u64(static_cast<u64>(reinterpret_cast<uptr>(p))); }
};

template <>
struct Hash<nullptr_t> {
    using is_avalanching = void;

    [[nodiscard]] constexpr u64 operator()(nullptr_t) const noexcept { return hash_u64(0); }
};

template <>
struct Hash<f32> {
    using is_avalanching = void;

    [[nodiscard]] constexpr u64 operator()(f32 v) const noexcept {
        u32 bits = loia::bit_cast<u32>(v);
        const u32 abs_bits = bits & 0x7fffffffU;
        if (abs_bits == 0U) {
            bits = 0U;
        } else if (abs_bits > 0x7f800000U) {
            bits = 0x7fc00000U;
        }
        return hash_u64(static_cast<u64>(bits));
    }
};

template <>
struct Hash<f64> {
    using is_avalanching = void;

    [[nodiscard]] constexpr u64 operator()(f64 v) const noexcept {
        u64 bits = loia::bit_cast<u64>(v);
        const u64 abs_bits = bits & 0x7fffffffffffffffULL;
        if (abs_bits == 0ULL) {
            bits = 0ULL;
        } else if (abs_bits > 0x7ff0000000000000ULL) {
            bits = 0x7ff8000000000000ULL;
        }
        return hash_u64(bits);
    }
};

template <>
struct Hash<StrView> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(StrView sv) const noexcept { return hash_bytes(sv.data(), sv.size()); }
};

template <>
struct Hash<String> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const String &s) const noexcept { return hash_bytes(s.data(), s.size()); }
};

template <class S>
struct Hash<S, enable_if_t<!is_const_v<S> && !is_volatile_v<S> && detail::CharStringLike<S> && !SameAs<S, StrView> && !SameAs<S, String>>> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const S &s) const noexcept { return hash_bytes(s.data(), static_cast<usize>(s.size())); }
};

template <class A, class B>
struct Hash<Pair<A, B>, enable_if_t<detail::Hashable<A> && detail::Hashable<B>>> {
    using is_avalanching = void;

    [[nodiscard]] constexpr u64 operator()(const Pair<A, B> &p) const noexcept {
        const Hash<remove_cv_t<A>> ha{};
        const Hash<remove_cv_t<B>> hb{};
        return hash_combine(static_cast<u64>(ha(p.first)), static_cast<u64>(hb(p.second)));
    }
};

template <class... Ts>
struct Hash<Tuple<Ts...>, enable_if_t<(detail::Hashable<Ts> && ...)>> {
    using is_avalanching = void;

    [[nodiscard]] constexpr u64 operator()(const Tuple<Ts...> &t) const noexcept {
        return hash_tuple_impl(t, MakeIndexSeq<sizeof...(Ts)>{});
    }

private:
    template <class T>
    static constexpr u64 hash_elem(const T &v) noexcept {
        const Hash<remove_cv_t<T>> h{};
        return static_cast<u64>(h(v));
    }

    template <usize... Is>
    static constexpr u64 hash_tuple_impl([[maybe_unused]] const Tuple<Ts...> &t, IndexSeq<Is...>) noexcept {
        if constexpr (sizeof...(Ts) == 0) {
            return hash_u64(0);
        } else {
            u64 h = detail::kDefaultHashSeed;
            ((h = hash_combine(h, hash_elem(detail::adl_tuple_get<Is>(t)))), ...);
            return h;
        }
    }
};

template <class T>
struct Hash<const T, enable_if_t<detail::Hashable<T>>> : Hash<T> {};

struct TransparentStrHash {
    using is_transparent = void;
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(StrView sv) const noexcept { return hash_bytes(sv.data(), sv.size()); }

    [[nodiscard]] u64 operator()(const String &s) const noexcept { return hash_bytes(s.data(), s.size()); }

    [[nodiscard]] u64 operator()(const char *s) const noexcept {
        if (!s) return hash_bytes(nullptr, 0);
        return hash_bytes(s, __builtin_strlen(s));
    }

    template <detail::CharStringLike S>
        requires(!SameAs<remove_cvref_t<S>, StrView> && !SameAs<remove_cvref_t<S>, String>)
    [[nodiscard]] u64 operator()(const S &s) const noexcept {
        return hash_bytes(s.data(), static_cast<usize>(s.size()));
    }
};

struct TransparentStrEqual {
    using is_transparent = void;

    template <class A, class B>
        requires(detail::TransparentStrArg<A> && detail::TransparentStrArg<B>)
    [[nodiscard]] constexpr bool operator()(const A &a, const B &b) const noexcept {
        return detail::to_str_view(a) == detail::to_str_view(b);
    }
};

template <class T = void>
struct EqualTo {
    [[nodiscard]] constexpr bool operator()(const T &a, const T &b) const noexcept
        requires(NothrowEqComparable<T>)
    {
        return static_cast<bool>(a == b);
    }
};

template <>
struct EqualTo<void> {
    using is_transparent = void;

    template <class A, class B>
        requires(NothrowEqComparable<A, B>)
    [[nodiscard]] constexpr bool operator()(const A &a, const B &b) const noexcept {
        return static_cast<bool>(a == b);
    }
};

template <class K>
using DefaultHash = conditional_t<detail::CharStringLike<K>, TransparentStrHash, Hash<K>>;

template <class K>
using DefaultEqual = conditional_t<detail::CharStringLike<K>, TransparentStrEqual, EqualTo<K>>;

} // namespace loia
