export module loia.containers.hash;

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;

#if defined(_MSC_VER) && !defined(__MINGW32__)
#define LOIA_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define LOIA_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

export namespace loia {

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

    [[nodiscard]] inline u64 operator()(StrView sv) const noexcept { return hash_bytes(sv.data(), sv.size()); }
};

template <>
struct Hash<String> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const String &s) const noexcept { return hash_bytes(s.data(), s.size()); }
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

    [[nodiscard]] inline u64 operator()(StrView sv) const noexcept { return hash_bytes(sv.data(), sv.size()); }

    [[nodiscard]] inline u64 operator()(const String &s) const noexcept { return hash_bytes(s.data(), s.size()); }

    [[nodiscard]] inline u64 operator()(const char *s) const noexcept {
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

export namespace loia {

namespace detail {

struct HashBucket {
    static constexpr u32 kDistInc = 1U << 8;
    static constexpr u32 kFingerprintMask = kDistInc - 1U;
    static constexpr u32 kMaxDistAndFp = ~u32(0) - kDistInc;

    u32 dist_and_fingerprint = 0;
    u32 value_idx = 0;
};

inline constexpr usize kMinHashBuckets = 8;
inline constexpr usize kMaxHashEntries = (usize(1) << 31);
inline constexpr usize kHashNotFound = ~usize(0);
inline constexpr f32 kMinLoadFactor = 0.05f;
inline constexpr f32 kMaxLoadFactor = 0.95f;
inline constexpr f32 kDefaultMaxLoadFactor = 0.8f;

[[nodiscard]] constexpr f32 clamp_load_factor(f32 lf) noexcept {
    if (!(lf >= kMinLoadFactor && lf <= kMaxLoadFactor)) {
        if (lf != lf) return kDefaultMaxLoadFactor;
        if (lf < kMinLoadFactor) return kMinLoadFactor;
        return kMaxLoadFactor;
    }
    return lf;
}

[[nodiscard]] constexpr usize next_pow2_buckets(usize n) noexcept {
    if (n <= kMinHashBuckets) return kMinHashBuckets;
    if (n > kMaxHashEntries) return 0;
    const int lz = __builtin_clzll(static_cast<unsigned long long>(n - 1));
    return usize(1) << (64 - lz);
}

[[nodiscard]] constexpr u32 shift_for_buckets(usize bucket_count) noexcept {
    const u32 log2_b = static_cast<u32>(__builtin_ctzll(static_cast<unsigned long long>(bucket_count)));
    return 64U - log2_b;
}

[[nodiscard]] constexpr usize max_load_for_buckets(usize bucket_count, f32 max_lf) noexcept {
    if (bucket_count == 0) return 0;
    const f32 safe_lf = clamp_load_factor(max_lf);
    const usize raw = static_cast<usize>(static_cast<f64>(bucket_count) * static_cast<f64>(safe_lf));
    if (raw < 1) return 1;
    if (raw >= bucket_count) return bucket_count - 1;
    return raw;
}

[[nodiscard]] constexpr usize buckets_for_elements(usize elem_count, f32 max_lf) noexcept {
    if (elem_count == 0) return 0;
    if (elem_count > kMaxHashEntries - 1) return 0;
    usize b = kMinHashBuckets;
    while (b <= kMaxHashEntries && max_load_for_buckets(b, max_lf) < elem_count) {
        if (b == kMaxHashEntries) return 0;
        b <<= 1;
    }
    return b;
}

struct HashProbeResult {
    usize bucket_idx;
    u32 dist_and_fp;
    bool found;
};

[[nodiscard]] constexpr u32 dist_and_fp_from_hash(u64 h) noexcept {
    return HashBucket::kDistInc | static_cast<u32>(h & HashBucket::kFingerprintMask);
}

[[nodiscard]] HashBucket *alloc_zeroed_buckets(usize count) noexcept;
[[nodiscard]] HashProbeResult find_insert_spot_for_new(const HashBucket *buckets, usize mask, u32 shift, u64 h) noexcept;
void place_and_shift_up_in(HashBucket *buckets, usize mask, HashBucket bucket, usize idx) noexcept;
void erase_bucket_at(HashBucket *buckets, usize mask, usize idx) noexcept;

template <class T>
consteval bool is_nothrow_swap_hash_functor() noexcept {
    if constexpr (__is_empty(T) && is_trivially_copyable_v<T>) {
        return true;
    } else {
        return noexcept(adl_swap_impl::adl_swap(declval<T &>(), declval<T &>()));
    }
}

template <class T>
constexpr void swap_hash_functor(T &a, T &b) noexcept(is_nothrow_swap_hash_functor<T>()) {
    if constexpr (!(__is_empty(T) && is_trivially_copyable_v<T>) ) {
        adl_swap_impl::adl_swap(a, b);
    }
}

template <class H, class Eq>
constexpr void swap_hash_and_eq(H &h1, H &h2, Eq &e1,
                                Eq &e2) noexcept(is_nothrow_swap_hash_functor<H>() && is_nothrow_swap_hash_functor<Eq>()) {
    if constexpr (is_nothrow_swap_hash_functor<Eq>()) {
        swap_hash_functor(h1, h2);
        swap_hash_functor(e1, e2);
    } else if constexpr (is_nothrow_swap_hash_functor<H>()) {
        swap_hash_functor(e1, e2);
        swap_hash_functor(h1, h2);
    } else {
        swap_hash_functor(h1, h2);
        auto restore_hasher = loia::make_defer([&h1, &h2]() noexcept {
            if constexpr (is_nothrow_move_constructible_v<H> && is_nothrow_move_assignable_v<H>) {
                H tmp = loia::move(h1);
                h1 = loia::move(h2);
                h2 = loia::move(tmp);
            }
        });
        swap_hash_functor(e1, e2);
        restore_hasher.dismiss();
    }
}

template <class H, class Eq>
inline constexpr bool is_transparent_hash_pair_v = is_transparent_v<H> && is_transparent_v<Eq>;

template <class K, class KArg, class H, class Eq>
concept TransparentHashKey = is_transparent_hash_pair_v<H, Eq> && !SameAs<remove_cvref_t<KArg>, K> &&
                             NothrowHasher<const H, const KArg &> && NothrowBinaryPredicate<const Eq, const K &, const KArg &>;

template <class It>
concept HashInputIterator = !Integral<remove_cvref_t<It>> && requires(It it) {
    *it;
    ++it;
};

template <class K, class KArg>
    requires(is_constructible_v<K, KArg &&>)
[[nodiscard]] constexpr decltype(auto) forward_or_make_key(KArg &&k) {
    if constexpr (SameAs<remove_cvref_t<KArg>, K>) {
        return loia::forward<KArg>(k);
    } else {
        return K(loia::forward<KArg>(k));
    }
}

template <class V, class... Args>
    requires(is_constructible_v<V, Args &&...>)
[[nodiscard]] constexpr decltype(auto) forward_or_make_mapped(Args &&...args) {
    if constexpr (sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, V> && ...)) {
        return loia::forward<Args...>(args...);
    } else if constexpr (sizeof...(Args) == 0) {
        return V();
    } else {
        return V(loia::forward<Args>(args)...);
    }
}

template <class P>
concept HashPairLike = requires(P &&p) {
    loia::forward<P>(p).first;
    loia::forward<P>(p).second;
};

template <class K, class V, class P>
concept HashPairConstructible =
    HashPairLike<P> && ((is_lvalue_reference_v<P> && is_constructible_v<K, decltype((declval<P>().first))> &&
                         is_constructible_v<V, decltype((declval<P>().second))>) ||
                        (!is_lvalue_reference_v<P> && is_constructible_v<K, decltype(loia::move(declval<P &>().first))> &&
                         is_constructible_v<V, decltype(loia::move(declval<P &>().second))>) );

template <class K, class ValueType, bool IsMap, class H, class Eq>
struct DenseHashCore {
    using key_type = K;
    using value_type = ValueType;
    using hasher = H;
    using key_equal = Eq;

    using ProbeResult = HashProbeResult;

    DenseHashCore() noexcept(is_nothrow_default_constructible_v<H> && is_nothrow_default_constructible_v<Eq>) = default;

    explicit DenseHashCore(usize bucket_count, const H &h = H(), const Eq &eq = Eq()) : hasher_(h), eq_(eq) {
        if (bucket_count > 0) {
            rehash(bucket_count);
        }
    }

    DenseHashCore(const DenseHashCore &other)
        requires(is_copy_constructible_v<ValueType> && is_copy_constructible_v<H> && is_copy_constructible_v<Eq>)
        : values_(other.values_), max_load_factor_(other.max_load_factor_), hasher_(other.hasher_), eq_(other.eq_) {
        if (!values_.empty() && other.bucket_count_ > 0) {
            buckets_ = loia::alloc_array<HashBucket>(other.bucket_count_);
            if (!buckets_) loia::oom_abort();
            loia::mem_copy(buckets_, other.buckets_, other.bucket_count_ * sizeof(HashBucket));
            bucket_count_ = other.bucket_count_;
            bucket_mask_ = other.bucket_mask_;
            max_bucket_load_ = other.max_bucket_load_;
            shift_ = other.shift_;
        }
    }

    DenseHashCore(const DenseHashCore &)
        requires(!(is_copy_constructible_v<ValueType> && is_copy_constructible_v<H> && is_copy_constructible_v<Eq>) )
    = delete;

    DenseHashCore(DenseHashCore &&other) noexcept : hasher_(loia::move(other.hasher_)), eq_(loia::move(other.eq_)) {
        values_ = loia::move(other.values_);
        buckets_ = loia::exchange(other.buckets_, nullptr);
        bucket_count_ = loia::exchange(other.bucket_count_, 0);
        bucket_mask_ = loia::exchange(other.bucket_mask_, 0);
        max_bucket_load_ = loia::exchange(other.max_bucket_load_, 0);
        shift_ = loia::exchange(other.shift_, 64U);
        max_load_factor_ = other.max_load_factor_;
    }

    DenseHashCore &operator=(const DenseHashCore &other)
        requires(is_copy_constructible_v<ValueType> && is_copy_constructible_v<H> && is_copy_constructible_v<Eq>)
    {
        if (this == &other) return *this;
        DenseHashCore tmp(other);
        swap(tmp);
        return *this;
    }

    DenseHashCore &operator=(const DenseHashCore &)
        requires(!(is_copy_constructible_v<ValueType> && is_copy_constructible_v<H> && is_copy_constructible_v<Eq>) )
    = delete;

    DenseHashCore &operator=(DenseHashCore &&other) noexcept(is_nothrow_swap_hash_functor<H>() && is_nothrow_swap_hash_functor<Eq>()) {
        if (this == &other) return *this;
        DenseHashCore tmp(loia::move(other));
        swap(tmp);
        return *this;
    }

    ~DenseHashCore() noexcept {
        static_assert(NothrowRelocatable<ValueType>, "loia::HashMap/HashSet require nothrow-movable, nothrow-destructible element types");
        static_assert(NothrowMoveOrImmovable<H> && NothrowMoveOrImmovable<Eq>,
                      "loia::HashMap/HashSet forbid throwing destructors and throwing move operations for hash/eq functors");
        static_assert(NothrowHasher<const H, const K &>, "loia::HashMap/HashSet require a noexcept hasher");
        static_assert(NothrowBinaryPredicate<const Eq, const K &>, "loia::HashMap/HashSet require a noexcept key equality");
        if (buckets_) {
            loia::free_array(buckets_, bucket_count_);
        }
    }

    static constexpr const K &extract_key(const ValueType &v) noexcept {
        if constexpr (IsMap) {
            return v.first;
        } else {
            return v;
        }
    }

    template <class KArg>
    [[nodiscard]] u64 mixed_hash(const KArg &k) const noexcept {
        const u64 h = static_cast<u64>(hasher_(k));
        if constexpr (is_avalanching_v<H>) {
            return h;
        } else {
            return hash_u64(h);
        }
    }

    [[nodiscard]] constexpr usize bucket_idx_from_hash(u64 h) const noexcept { return static_cast<usize>(h >> shift_); }

    template <class KArg>
    [[nodiscard]] usize find_value_idx(const KArg &k) const noexcept {
        if (bucket_count_ == 0) return kHashNotFound;
        const u64 h = mixed_hash(k);
        u64 dist_and_fp = dist_and_fp_from_hash(h);
        usize idx = bucket_idx_from_hash(h);
        while (true) {
            const HashBucket b = buckets_[idx];
            if (dist_and_fp == b.dist_and_fingerprint) {
                if (static_cast<bool>(eq_(extract_key(values_[b.value_idx]), k))) {
                    return b.value_idx;
                }
            } else if (dist_and_fp > b.dist_and_fingerprint) {
                return kHashNotFound;
            }
            dist_and_fp += HashBucket::kDistInc;
            idx = (idx + 1) & bucket_mask_;
        }
    }

    template <class KArg>
    [[nodiscard]] ProbeResult probe_key(const KArg &k, u64 h) const noexcept {
        u32 dist_and_fp = dist_and_fp_from_hash(h);
        usize idx = bucket_idx_from_hash(h);
        while (dist_and_fp <= buckets_[idx].dist_and_fingerprint) {
            if (dist_and_fp == buckets_[idx].dist_and_fingerprint &&
                static_cast<bool>(eq_(extract_key(values_[buckets_[idx].value_idx]), k))) {
                return ProbeResult{idx, dist_and_fp, true};
            }
            if (dist_and_fp >= HashBucket::kMaxDistAndFp) __builtin_trap();
            dist_and_fp += HashBucket::kDistInc;
            idx = (idx + 1) & bucket_mask_;
        }
        return ProbeResult{idx, dist_and_fp, false};
    }

    [[nodiscard]] ProbeResult find_insert_spot_for_new(u64 h) const noexcept {
        return detail::find_insert_spot_for_new(buckets_, bucket_mask_, shift_, h);
    }

    void place_and_shift_up(HashBucket bucket, usize idx) noexcept { place_and_shift_up_in(buckets_, bucket_mask_, bucket, idx); }

    void rehash_buckets(usize new_bucket_count) noexcept {
        if (new_bucket_count == 0) {
            if (buckets_) {
                loia::free_array(buckets_, bucket_count_);
                buckets_ = nullptr;
            }
            bucket_count_ = 0;
            bucket_mask_ = 0;
            max_bucket_load_ = 0;
            shift_ = 64U;
            return;
        }
        HashBucket *new_buckets = alloc_zeroed_buckets(new_bucket_count);
        const usize new_mask = new_bucket_count - 1;
        const u32 new_shift = shift_for_buckets(new_bucket_count);
        const usize n = values_.size();
        for (usize i = 0; i < n; ++i) {
            const u64 h = mixed_hash(extract_key(values_[i]));
            const auto spot = detail::find_insert_spot_for_new(new_buckets, new_mask, new_shift, h);
            place_and_shift_up_in(new_buckets, new_mask, HashBucket{spot.dist_and_fp, static_cast<u32>(i)}, spot.bucket_idx);
        }
        if (buckets_) {
            loia::free_array(buckets_, bucket_count_);
        }
        buckets_ = new_buckets;
        bucket_count_ = new_bucket_count;
        bucket_mask_ = new_mask;
        shift_ = new_shift;
        max_bucket_load_ = max_load_for_buckets(new_bucket_count, max_load_factor_);
    }

    void ensure_bucket_capacity_for_one_more() noexcept {
        const usize needed = values_.size() + 1;
        if (bucket_count_ != 0 && needed <= max_bucket_load_) return;
        usize target = (bucket_count_ == 0) ? kMinHashBuckets : (bucket_count_ << 1);
        if (target == 0 || target > kMaxHashEntries) loia::oom_abort();
        while (max_load_for_buckets(target, max_load_factor_) < needed) {
            if (target >= kMaxHashEntries) loia::oom_abort();
            target <<= 1;
        }
        rehash_buckets(target);
    }

    void rehash(usize count) noexcept {
        if (count == 0 && values_.empty()) {
            rehash_buckets(0);
            return;
        }
        const usize min_for_size = buckets_for_elements(values_.size(), max_load_factor_);
        const usize req = (count == 0) ? 0 : next_pow2_buckets(count);
        if (count > 0 && req == 0) loia::oom_abort();
        const usize target = req > min_for_size ? req : min_for_size;
        if (target == bucket_count_) return;
        rehash_buckets(target);
    }

    void reserve(usize elem_count) noexcept {
        if (elem_count == 0) return;
        const usize target_buckets = buckets_for_elements(elem_count, max_load_factor_);
        if (target_buckets == 0) loia::oom_abort();
        if (target_buckets > bucket_count_) {
            rehash_buckets(target_buckets);
        }
        values_.reserve(elem_count);
    }

    void set_max_load_factor(f32 ml) noexcept {
        max_load_factor_ = clamp_load_factor(ml);
        if (bucket_count_ > 0) {
            max_bucket_load_ = max_load_for_buckets(bucket_count_, max_load_factor_);
            if (values_.size() > max_bucket_load_) {
                const usize target = buckets_for_elements(values_.size(), max_load_factor_);
                if (target == 0) loia::oom_abort();
                rehash_buckets(target);
            }
        }
    }

    void clear() noexcept {
        values_.clear();
        if (buckets_) {
            loia::mem_set(buckets_, 0, bucket_count_ * sizeof(HashBucket));
        }
    }

    void erase_at_bucket_and_value(usize bucket_idx, usize value_idx) noexcept {
        const usize last_idx = values_.size() - 1;
        if (value_idx == last_idx) {
            detail::erase_bucket_at(buckets_, bucket_mask_, bucket_idx);
            values_.pop_back();
            return;
        }
        const u64 moved_h = mixed_hash(extract_key(values_[last_idx]));
        values_.swap_remove(value_idx);
        detail::erase_bucket_at(buckets_, bucket_mask_, bucket_idx);
        usize idx = bucket_idx_from_hash(moved_h);
        const u32 old_last = static_cast<u32>(last_idx);
        while (buckets_[idx].dist_and_fingerprint == 0 || buckets_[idx].value_idx != old_last) {
            idx = (idx + 1) & bucket_mask_;
        }
        buckets_[idx].value_idx = static_cast<u32>(value_idx);
    }

    void erase_at_value_idx(usize value_idx) noexcept {
        detail::debug_assert(value_idx < values_.size());
        const u64 h = mixed_hash(extract_key(values_[value_idx]));
        usize idx = bucket_idx_from_hash(h);
        const u32 target = static_cast<u32>(value_idx);
        while (buckets_[idx].dist_and_fingerprint == 0 || buckets_[idx].value_idx != target) {
            idx = (idx + 1) & bucket_mask_;
        }
        erase_at_bucket_and_value(idx, value_idx);
    }

    template <class KArg>
    usize erase_by_key(const KArg &k) noexcept {
        if (bucket_count_ == 0) return 0;
        const u64 h = mixed_hash(k);
        const ProbeResult res = probe_key(k, h);
        if (!res.found) return 0;
        erase_at_bucket_and_value(res.bucket_idx, buckets_[res.bucket_idx].value_idx);
        return 1;
    }

    void swap(DenseHashCore &other) noexcept(is_nothrow_swap_hash_functor<H>() && is_nothrow_swap_hash_functor<Eq>()) {
        swap_hash_and_eq(hasher_, other.hasher_, eq_, other.eq_);
        values_.swap(other.values_);
        loia::swap(buckets_, other.buckets_);
        loia::swap(bucket_count_, other.bucket_count_);
        loia::swap(bucket_mask_, other.bucket_mask_);
        loia::swap(max_bucket_load_, other.max_bucket_load_);
        loia::swap(shift_, other.shift_);
        loia::swap(max_load_factor_, other.max_load_factor_);
    }

    Vec<ValueType> values_{};
    HashBucket *buckets_ = nullptr;
    usize bucket_count_ = 0;
    usize bucket_mask_ = 0;
    usize max_bucket_load_ = 0;
    u32 shift_ = 64U;
    f32 max_load_factor_ = kDefaultMaxLoadFactor;
    LOIA_NO_UNIQUE_ADDRESS H hasher_{};
    LOIA_NO_UNIQUE_ADDRESS Eq eq_{};
};

template <class Table, bool IsConst>
class SegmentedHashIterator {
    friend Table;
    template <class, bool>
    friend class SegmentedHashIterator;

public:
    using value_type = typename Table::value_type;
    using difference_type = isize;
    using pointer = conditional_t<IsConst, const value_type *, value_type *>;
    using reference = conditional_t<IsConst, const value_type &, value_type &>;

    constexpr SegmentedHashIterator() noexcept = default;
    constexpr SegmentedHashIterator(const SegmentedHashIterator &) noexcept = default;
    constexpr SegmentedHashIterator &operator=(const SegmentedHashIterator &) noexcept = default;

    template <bool OtherConst>
        requires(IsConst && !OtherConst)
    constexpr SegmentedHashIterator(const SegmentedHashIterator<Table, OtherConst> &other) noexcept
        : table_(other.table_), seg_idx_(other.seg_idx_), slot_in_seg_(other.slot_in_seg_) {}

    [[nodiscard]] reference operator*() const noexcept {
        detail::debug_assert(table_ != nullptr && seg_idx_ < table_->segments_.size());
        return *table_->segments_[seg_idx_]->slot_ptr(slot_in_seg_);
    }

    [[nodiscard]] pointer operator->() const noexcept {
        detail::debug_assert(table_ != nullptr && seg_idx_ < table_->segments_.size());
        return table_->segments_[seg_idx_]->slot_ptr(slot_in_seg_);
    }

    SegmentedHashIterator &operator++() noexcept {
        advance();
        return *this;
    }

    SegmentedHashIterator operator++(int) noexcept {
        SegmentedHashIterator tmp = *this;
        advance();
        return tmp;
    }

    friend constexpr bool operator==(const SegmentedHashIterator &a, const SegmentedHashIterator &b) noexcept {
        return a.table_ == b.table_ && a.seg_idx_ == b.seg_idx_ && a.slot_in_seg_ == b.slot_in_seg_;
    }

    friend constexpr bool operator!=(const SegmentedHashIterator &a, const SegmentedHashIterator &b) noexcept { return !(a == b); }

private:
    using TablePtr = conditional_t<IsConst, const Table *, Table *>;

    constexpr SegmentedHashIterator(TablePtr table, usize seg_idx, u32 slot_in_seg) noexcept
        : table_(table), seg_idx_(seg_idx), slot_in_seg_(slot_in_seg) {}

    void advance() noexcept {
        detail::debug_assert(table_ != nullptr && seg_idx_ < table_->segments_.size());
        const u64 mask = table_->segments_[seg_idx_]->live_mask;
        const u64 remaining = (slot_in_seg_ < 63U) ? (mask & (~u64(0) << (slot_in_seg_ + 1U))) : u64(0);
        if (remaining != 0) {
            slot_in_seg_ = static_cast<u32>(__builtin_ctzll(remaining));
            return;
        }
        const usize n_segs = table_->segments_.size();
        for (++seg_idx_; seg_idx_ < n_segs; ++seg_idx_) {
            const u64 next_mask = table_->segments_[seg_idx_]->live_mask;
            if (next_mask != 0) {
                slot_in_seg_ = static_cast<u32>(__builtin_ctzll(next_mask));
                return;
            }
        }
        seg_idx_ = n_segs;
        slot_in_seg_ = 0;
    }

    TablePtr table_ = nullptr;
    usize seg_idx_ = 0;
    u32 slot_in_seg_ = 0;
};

template <class K, class ValueType, bool IsMap, class H, class Eq>
struct SegmentedHashCore {
    static constexpr usize kBlockShift = 6;
    static constexpr usize kBlockSize = usize(1) << kBlockShift;
    static constexpr usize kBlockMask = kBlockSize - 1;

    using key_type = K;
    using value_type = ValueType;
    using hasher = H;
    using key_equal = Eq;
    using iterator = SegmentedHashIterator<SegmentedHashCore, false>;
    using const_iterator = SegmentedHashIterator<SegmentedHashCore, true>;

    struct Segment {
        u64 live_mask = 0;
        alignas(ValueType) unsigned char storage[kBlockSize * sizeof(ValueType)];

        [[nodiscard]] ValueType *slot_ptr(usize i) noexcept {
            return __builtin_launder(reinterpret_cast<ValueType *>(storage + i * sizeof(ValueType)));
        }

        [[nodiscard]] const ValueType *slot_ptr(usize i) const noexcept {
            return __builtin_launder(reinterpret_cast<const ValueType *>(storage + i * sizeof(ValueType)));
        }

        [[nodiscard]] void *raw_slot(usize i) noexcept { return static_cast<void *>(storage + i * sizeof(ValueType)); }
    };

    using ProbeResult = HashProbeResult;

    struct SlotHandle {
        u32 slot_idx;
        usize seg_idx;
        u32 in_block;
        bool from_freelist;
    };

    SegmentedHashCore() noexcept(is_nothrow_default_constructible_v<H> && is_nothrow_default_constructible_v<Eq>) = default;

    explicit SegmentedHashCore(usize bucket_count, const H &h = H(), const Eq &eq = Eq()) : hasher_(h), eq_(eq) {
        if (bucket_count > 0) {
            rehash(bucket_count);
        }
    }

    SegmentedHashCore(const SegmentedHashCore &other)
        requires(is_copy_constructible_v<ValueType> && is_copy_constructible_v<H> && is_copy_constructible_v<Eq>)
        : max_load_factor_(other.max_load_factor_), hasher_(other.hasher_), eq_(other.eq_) {
        if (other.size_ == 0) return;
        auto cleanup = loia::make_defer([this]() noexcept { destroy_all(); });
        reserve(other.size_);
        for (const auto &val : other) {
            const u64 h = mixed_hash(extract_key(val));
            const ProbeResult spot = find_insert_spot_for_new(h);
            const SlotHandle sh = acquire_slot();
            loia::construct_at(static_cast<ValueType *>(segments_[sh.seg_idx]->raw_slot(sh.in_block)), val);
            commit_slot(sh, spot.dist_and_fp, spot.bucket_idx);
        }
        cleanup.dismiss();
    }

    SegmentedHashCore(const SegmentedHashCore &)
        requires(!(is_copy_constructible_v<ValueType> && is_copy_constructible_v<H> && is_copy_constructible_v<Eq>) )
    = delete;

    SegmentedHashCore(SegmentedHashCore &&other) noexcept : hasher_(loia::move(other.hasher_)), eq_(loia::move(other.eq_)) {
        segments_ = loia::move(other.segments_);
        free_slots_ = loia::move(other.free_slots_);
        buckets_ = loia::exchange(other.buckets_, nullptr);
        bucket_count_ = loia::exchange(other.bucket_count_, 0);
        bucket_mask_ = loia::exchange(other.bucket_mask_, 0);
        max_bucket_load_ = loia::exchange(other.max_bucket_load_, 0);
        size_ = loia::exchange(other.size_, 0);
        shift_ = loia::exchange(other.shift_, 64U);
        next_fresh_slot_ = loia::exchange(other.next_fresh_slot_, 0U);
        max_load_factor_ = other.max_load_factor_;
    }

    SegmentedHashCore &operator=(const SegmentedHashCore &other)
        requires(is_copy_constructible_v<ValueType> && is_copy_constructible_v<H> && is_copy_constructible_v<Eq>)
    {
        if (this == &other) return *this;
        SegmentedHashCore tmp(other);
        swap(tmp);
        return *this;
    }

    SegmentedHashCore &operator=(const SegmentedHashCore &)
        requires(!(is_copy_constructible_v<ValueType> && is_copy_constructible_v<H> && is_copy_constructible_v<Eq>) )
    = delete;

    SegmentedHashCore &operator=(SegmentedHashCore &&other) noexcept(is_nothrow_swap_hash_functor<H>() &&
                                                                     is_nothrow_swap_hash_functor<Eq>()) {
        if (this == &other) return *this;
        SegmentedHashCore tmp(loia::move(other));
        swap(tmp);
        return *this;
    }

    ~SegmentedHashCore() noexcept {
        static_assert(NothrowMoveOrImmovable<ValueType>,
                      "loia::SegmentedHashMap/SegmentedHashSet forbid throwing destructors and throwing move operations");
        static_assert(
            NothrowMoveOrImmovable<H> && NothrowMoveOrImmovable<Eq>,
            "loia::SegmentedHashMap/SegmentedHashSet forbid throwing destructors and throwing move operations for hash/eq functors");
        static_assert(NothrowHasher<const H, const K &>, "loia::SegmentedHashMap/SegmentedHashSet require a noexcept hasher");
        static_assert(NothrowBinaryPredicate<const Eq, const K &>,
                      "loia::SegmentedHashMap/SegmentedHashSet require a noexcept key equality");
        destroy_all();
    }

    static constexpr const K &extract_key(const ValueType &v) noexcept {
        if constexpr (IsMap) {
            return v.first;
        } else {
            return v;
        }
    }

    [[nodiscard]] ValueType *slot_ptr_by_idx(u32 slot_idx) noexcept {
        return segments_[static_cast<usize>(slot_idx) >> kBlockShift]->slot_ptr(static_cast<usize>(slot_idx) & kBlockMask);
    }

    [[nodiscard]] const ValueType *slot_ptr_by_idx(u32 slot_idx) const noexcept {
        return segments_[static_cast<usize>(slot_idx) >> kBlockShift]->slot_ptr(static_cast<usize>(slot_idx) & kBlockMask);
    }

    [[nodiscard]] iterator make_iter_for_slot(u32 slot_idx) noexcept {
        return iterator(this, static_cast<usize>(slot_idx) >> kBlockShift, static_cast<u32>(slot_idx & kBlockMask));
    }

    [[nodiscard]] const_iterator make_citer_for_slot(u32 slot_idx) const noexcept {
        return const_iterator(this, static_cast<usize>(slot_idx) >> kBlockShift, static_cast<u32>(slot_idx & kBlockMask));
    }

    [[nodiscard]] iterator begin() noexcept {
        const usize n = segments_.size();
        for (usize i = 0; i < n; ++i) {
            const u64 m = segments_[i]->live_mask;
            if (m != 0) {
                return iterator(this, i, static_cast<u32>(__builtin_ctzll(m)));
            }
        }
        return iterator(this, n, 0);
    }

    [[nodiscard]] const_iterator begin() const noexcept {
        const usize n = segments_.size();
        for (usize i = 0; i < n; ++i) {
            const u64 m = segments_[i]->live_mask;
            if (m != 0) {
                return const_iterator(this, i, static_cast<u32>(__builtin_ctzll(m)));
            }
        }
        return const_iterator(this, n, 0);
    }

    [[nodiscard]] iterator end() noexcept { return iterator(this, segments_.size(), 0); }

    [[nodiscard]] const_iterator end() const noexcept { return const_iterator(this, segments_.size(), 0); }

    template <class KArg>
    [[nodiscard]] u64 mixed_hash(const KArg &k) const noexcept {
        const u64 h = static_cast<u64>(hasher_(k));
        if constexpr (is_avalanching_v<H>) {
            return h;
        } else {
            return hash_u64(h);
        }
    }

    [[nodiscard]] constexpr usize bucket_idx_from_hash(u64 h) const noexcept { return static_cast<usize>(h >> shift_); }

    template <class KArg>
    [[nodiscard]] usize find_slot_idx(const KArg &k) const noexcept {
        if (bucket_count_ == 0) return kHashNotFound;
        const u64 h = mixed_hash(k);
        u64 dist_and_fp = dist_and_fp_from_hash(h);
        usize idx = bucket_idx_from_hash(h);
        while (true) {
            const HashBucket b = buckets_[idx];
            if (dist_and_fp == b.dist_and_fingerprint) {
                if (static_cast<bool>(eq_(extract_key(*slot_ptr_by_idx(b.value_idx)), k))) {
                    return b.value_idx;
                }
            } else if (dist_and_fp > b.dist_and_fingerprint) {
                return kHashNotFound;
            }
            dist_and_fp += HashBucket::kDistInc;
            idx = (idx + 1) & bucket_mask_;
        }
    }

    template <class KArg>
    [[nodiscard]] ProbeResult probe_key(const KArg &k, u64 h) const noexcept {
        u32 dist_and_fp = dist_and_fp_from_hash(h);
        usize idx = bucket_idx_from_hash(h);
        while (dist_and_fp <= buckets_[idx].dist_and_fingerprint) {
            if (dist_and_fp == buckets_[idx].dist_and_fingerprint &&
                static_cast<bool>(eq_(extract_key(*slot_ptr_by_idx(buckets_[idx].value_idx)), k))) {
                return ProbeResult{idx, dist_and_fp, true};
            }
            if (dist_and_fp >= HashBucket::kMaxDistAndFp) __builtin_trap();
            dist_and_fp += HashBucket::kDistInc;
            idx = (idx + 1) & bucket_mask_;
        }
        return ProbeResult{idx, dist_and_fp, false};
    }

    [[nodiscard]] ProbeResult find_insert_spot_for_new(u64 h) const noexcept {
        return detail::find_insert_spot_for_new(buckets_, bucket_mask_, shift_, h);
    }

    [[nodiscard]] SlotHandle acquire_slot() noexcept {
        if (!free_slots_.empty()) {
            const u32 slot_idx = free_slots_.back();
            return SlotHandle{slot_idx, static_cast<usize>(slot_idx) >> kBlockShift, static_cast<u32>(slot_idx & kBlockMask), true};
        }
        const u32 slot_idx = next_fresh_slot_;
        const usize seg_idx = static_cast<usize>(slot_idx) >> kBlockShift;
        if (seg_idx == segments_.size()) {
            void *mem = loia::alloc_bytes(sizeof(Segment), alignof(Segment));
            if (!mem) loia::oom_abort();
            auto *seg = static_cast<Segment *>(mem);
            seg->live_mask = 0;
            segments_.push_back(seg);
        }
        return SlotHandle{slot_idx, seg_idx, static_cast<u32>(slot_idx & kBlockMask), false};
    }

    void commit_slot(const SlotHandle &sh, u32 dist_and_fp, usize bucket_idx) noexcept {
        if (sh.from_freelist) {
            free_slots_.pop_back();
        } else {
            ++next_fresh_slot_;
        }
        segments_[sh.seg_idx]->live_mask |= (u64(1) << sh.in_block);
        ++size_;
        place_and_shift_up_in(buckets_, bucket_mask_, HashBucket{dist_and_fp, sh.slot_idx}, bucket_idx);
    }

    void rehash_buckets(usize new_bucket_count) noexcept {
        if (new_bucket_count == 0) {
            if (buckets_) {
                loia::free_array(buckets_, bucket_count_);
                buckets_ = nullptr;
            }
            bucket_count_ = 0;
            bucket_mask_ = 0;
            max_bucket_load_ = 0;
            shift_ = 64U;
            return;
        }
        HashBucket *new_buckets = alloc_zeroed_buckets(new_bucket_count);
        const usize new_mask = new_bucket_count - 1;
        const u32 new_shift = shift_for_buckets(new_bucket_count);
        const usize n_segs = segments_.size();
        for (usize s = 0; s < n_segs; ++s) {
            Segment *seg = segments_[s];
            u64 mask = seg->live_mask;
            while (mask != 0) {
                const u32 bit = static_cast<u32>(__builtin_ctzll(mask));
                mask &= mask - 1;
                const u32 slot_idx = static_cast<u32>((s << kBlockShift) | bit);
                const u64 h = mixed_hash(extract_key(*seg->slot_ptr(bit)));
                const auto spot = detail::find_insert_spot_for_new(new_buckets, new_mask, new_shift, h);
                place_and_shift_up_in(new_buckets, new_mask, HashBucket{spot.dist_and_fp, slot_idx}, spot.bucket_idx);
            }
        }
        if (buckets_) {
            loia::free_array(buckets_, bucket_count_);
        }
        buckets_ = new_buckets;
        bucket_count_ = new_bucket_count;
        bucket_mask_ = new_mask;
        shift_ = new_shift;
        max_bucket_load_ = max_load_for_buckets(new_bucket_count, max_load_factor_);
    }

    void ensure_bucket_capacity_for_one_more() noexcept {
        const usize needed = size_ + 1;
        if (bucket_count_ != 0 && needed <= max_bucket_load_) return;
        usize target = (bucket_count_ == 0) ? kMinHashBuckets : (bucket_count_ << 1);
        if (target == 0 || target > kMaxHashEntries) loia::oom_abort();
        while (max_load_for_buckets(target, max_load_factor_) < needed) {
            if (target >= kMaxHashEntries) loia::oom_abort();
            target <<= 1;
        }
        rehash_buckets(target);
    }

    void rehash(usize count) noexcept {
        if (count == 0 && size_ == 0) {
            rehash_buckets(0);
            return;
        }
        const usize min_for_size = buckets_for_elements(size_, max_load_factor_);
        const usize req = (count == 0) ? 0 : next_pow2_buckets(count);
        if (count > 0 && req == 0) loia::oom_abort();
        const usize target = req > min_for_size ? req : min_for_size;
        if (target == bucket_count_) return;
        rehash_buckets(target);
    }

    void reserve(usize elem_count) noexcept {
        if (elem_count == 0) return;
        const usize target_buckets = buckets_for_elements(elem_count, max_load_factor_);
        if (target_buckets == 0) loia::oom_abort();
        if (target_buckets > bucket_count_) {
            rehash_buckets(target_buckets);
        }
    }

    void set_max_load_factor(f32 ml) noexcept {
        max_load_factor_ = clamp_load_factor(ml);
        if (bucket_count_ > 0) {
            max_bucket_load_ = max_load_for_buckets(bucket_count_, max_load_factor_);
            if (size_ > max_bucket_load_) {
                const usize target = buckets_for_elements(size_, max_load_factor_);
                if (target == 0) loia::oom_abort();
                rehash_buckets(target);
            }
        }
    }

    void clear() noexcept {
        const usize n_segs = segments_.size();
        for (usize s = 0; s < n_segs; ++s) {
            Segment *seg = segments_[s];
            u64 mask = seg->live_mask;
            while (mask != 0) {
                const u32 bit = static_cast<u32>(__builtin_ctzll(mask));
                mask &= mask - 1;
                loia::destroy_at(seg->slot_ptr(bit));
            }
            seg->live_mask = 0;
        }
        size_ = 0;
        next_fresh_slot_ = 0;
        free_slots_.clear();
        if (buckets_) {
            loia::mem_set(buckets_, 0, bucket_count_ * sizeof(HashBucket));
        }
    }

    void erase_at_bucket_and_slot(usize bucket_idx, u32 slot_idx) noexcept {
        detail::erase_bucket_at(buckets_, bucket_mask_, bucket_idx);
        const usize seg_idx = static_cast<usize>(slot_idx) >> kBlockShift;
        const u32 in_block = static_cast<u32>(slot_idx & kBlockMask);
        Segment *seg = segments_[seg_idx];
        loia::destroy_at(seg->slot_ptr(in_block));
        seg->live_mask &= ~(u64(1) << in_block);
        --size_;
        free_slots_.push_back(slot_idx);
    }

    template <class KArg>
    usize erase_by_key(const KArg &k) noexcept {
        if (bucket_count_ == 0) return 0;
        const u64 h = mixed_hash(k);
        const ProbeResult res = probe_key(k, h);
        if (!res.found) return 0;
        erase_at_bucket_and_slot(res.bucket_idx, buckets_[res.bucket_idx].value_idx);
        return 1;
    }

    iterator erase_at_iter(const_iterator pos) noexcept {
        detail::debug_assert(pos.table_ == this && pos.seg_idx_ < segments_.size());
        const_iterator next_c = pos;
        ++next_c;
        const u32 slot_idx = static_cast<u32>((pos.seg_idx_ << kBlockShift) | pos.slot_in_seg_);
        const u64 h = mixed_hash(extract_key(*segments_[pos.seg_idx_]->slot_ptr(pos.slot_in_seg_)));
        usize idx = bucket_idx_from_hash(h);
        while (buckets_[idx].dist_and_fingerprint == 0 || buckets_[idx].value_idx != slot_idx) {
            idx = (idx + 1) & bucket_mask_;
        }
        erase_at_bucket_and_slot(idx, slot_idx);
        return iterator(this, next_c.seg_idx_, next_c.slot_in_seg_);
    }

    iterator erase_range(const_iterator first, const_iterator last) noexcept {
        while (first != last) {
            first = erase_at_iter(first);
        }
        return iterator(this, first.seg_idx_, first.slot_in_seg_);
    }

    void swap(SegmentedHashCore &other) noexcept(is_nothrow_swap_hash_functor<H>() && is_nothrow_swap_hash_functor<Eq>()) {
        swap_hash_and_eq(hasher_, other.hasher_, eq_, other.eq_);
        segments_.swap(other.segments_);
        free_slots_.swap(other.free_slots_);
        loia::swap(buckets_, other.buckets_);
        loia::swap(bucket_count_, other.bucket_count_);
        loia::swap(bucket_mask_, other.bucket_mask_);
        loia::swap(max_bucket_load_, other.max_bucket_load_);
        loia::swap(size_, other.size_);
        loia::swap(shift_, other.shift_);
        loia::swap(next_fresh_slot_, other.next_fresh_slot_);
        loia::swap(max_load_factor_, other.max_load_factor_);
    }

    void destroy_all() noexcept {
        const usize n_segs = segments_.size();
        for (usize s = 0; s < n_segs; ++s) {
            Segment *seg = segments_[s];
            u64 mask = seg->live_mask;
            while (mask != 0) {
                const u32 bit = static_cast<u32>(__builtin_ctzll(mask));
                mask &= mask - 1;
                loia::destroy_at(seg->slot_ptr(bit));
            }
            loia::free_bytes(seg, sizeof(Segment), alignof(Segment));
        }
        segments_.clear();
        free_slots_.clear();
        if (buckets_) {
            loia::free_array(buckets_, bucket_count_);
            buckets_ = nullptr;
        }
        bucket_count_ = 0;
        bucket_mask_ = 0;
        max_bucket_load_ = 0;
        size_ = 0;
        shift_ = 64U;
        next_fresh_slot_ = 0;
    }

    Vec<Segment *> segments_{};
    Vec<u32> free_slots_{};
    HashBucket *buckets_ = nullptr;
    usize bucket_count_ = 0;
    usize bucket_mask_ = 0;
    usize max_bucket_load_ = 0;
    usize size_ = 0;
    u32 shift_ = 64U;
    u32 next_fresh_slot_ = 0;
    f32 max_load_factor_ = kDefaultMaxLoadFactor;
    LOIA_NO_UNIQUE_ADDRESS H hasher_{};
    LOIA_NO_UNIQUE_ADDRESS Eq eq_{};
};

} // namespace detail

template <class K, class V, class H = DefaultHash<K>, class Eq = DefaultEqual<K>>
class HashMap {
    using Core = detail::DenseHashCore<K, Pair<K, V>, true, H, Eq>;

public:
    using key_type = K;
    using mapped_type = V;
    using value_type = Pair<K, V>;
    using size_type = usize;
    using difference_type = isize;
    using hasher = H;
    using key_equal = Eq;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = value_type *;
    using const_pointer = const value_type *;
    using iterator = value_type *;
    using const_iterator = const value_type *;

    HashMap() noexcept(is_nothrow_default_constructible_v<H> && is_nothrow_default_constructible_v<Eq>) = default;

    explicit HashMap(usize bucket_count, const H &hash = H(), const Eq &eq = Eq()) : core_(bucket_count, hash, eq) {}

    template <detail::HashInputIterator InputIt>
    HashMap(InputIt first, InputIt last, usize bucket_count = 0, const H &hash = H(), const Eq &eq = Eq()) : core_(bucket_count, hash, eq) {
        insert(first, last);
    }

    template <usize N>
    HashMap(const value_type (&arr)[N], const H &hash = H(), const Eq &eq = Eq()) : core_(0, hash, eq) {
        reserve(N);
        for (usize i = 0; i < N; ++i) {
            insert(arr[i]);
        }
    }

    HashMap(const HashMap &) = default;
    HashMap(HashMap &&) noexcept = default;
    HashMap &operator=(const HashMap &) = default;
    HashMap &operator=(HashMap &&) noexcept(is_nothrow_move_assignable_v<Core>) = default;
    ~HashMap() noexcept = default;

    [[nodiscard]] static HashMap from_span(Span<const value_type> s, const H &hash = H(), const Eq &eq = Eq()) {
        HashMap m(0, hash, eq);
        m.reserve(s.size());
        for (const auto &v : s) {
            m.insert(v);
        }
        return m;
    }

    [[nodiscard]] iterator begin() noexcept [[clang::lifetimebound]] { return core_.values_.begin(); }

    [[nodiscard]] const_iterator begin() const noexcept [[clang::lifetimebound]] { return core_.values_.begin(); }

    [[nodiscard]] const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return core_.values_.cbegin(); }

    [[nodiscard]] iterator end() noexcept [[clang::lifetimebound]] { return core_.values_.end(); }

    [[nodiscard]] const_iterator end() const noexcept [[clang::lifetimebound]] { return core_.values_.end(); }

    [[nodiscard]] const_iterator cend() const noexcept [[clang::lifetimebound]] { return core_.values_.cend(); }

    [[nodiscard]] bool empty() const noexcept { return core_.values_.empty(); }

    [[nodiscard]] usize size() const noexcept { return core_.values_.size(); }

    [[nodiscard]] usize capacity() const noexcept { return core_.max_bucket_load_; }

    [[nodiscard]] usize bucket_count() const noexcept { return core_.bucket_count_; }

    [[nodiscard]] f32 load_factor() const noexcept {
        return core_.bucket_count_ == 0 ? 0.0f : static_cast<f32>(core_.values_.size()) / static_cast<f32>(core_.bucket_count_);
    }

    [[nodiscard]] f32 max_load_factor() const noexcept { return core_.max_load_factor_; }

    void max_load_factor(f32 ml) noexcept { core_.set_max_load_factor(ml); }

    void reserve(usize n) noexcept { core_.reserve(n); }

    void rehash(usize n) noexcept { core_.rehash(n); }

    void clear() noexcept { core_.clear(); }

    [[nodiscard]] const Vec<value_type> &values() const noexcept [[clang::lifetimebound]] { return core_.values_; }

    [[nodiscard]] const hasher &hash_function() const noexcept { return core_.hasher_; }

    [[nodiscard]] const key_equal &key_eq() const noexcept { return core_.eq_; }

    [[nodiscard]] iterator find(const K &k) noexcept [[clang::lifetimebound]] { return find_impl(k); }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return find_impl(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] iterator find(const KArg &k) noexcept [[clang::lifetimebound]] {
        return find_impl(k);
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] const_iterator find(const KArg &k) const noexcept [[clang::lifetimebound]] {
        return find_impl(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return core_.find_value_idx(k) != detail::kHashNotFound; }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] bool contains(const KArg &k) const noexcept {
        return core_.find_value_idx(k) != detail::kHashNotFound;
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return contains(k) ? 1 : 0; }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] usize count(const KArg &k) const noexcept {
        return contains(k) ? 1 : 0;
    }

    [[nodiscard]] V &at(const K &k) noexcept [[clang::lifetimebound]] { return at_impl(k); }

    [[nodiscard]] const V &at(const K &k) const noexcept [[clang::lifetimebound]] { return at_impl(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] V &at(const KArg &k) noexcept [[clang::lifetimebound]] {
        return at_impl(k);
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] const V &at(const KArg &k) const noexcept [[clang::lifetimebound]] {
        return at_impl(k);
    }

    [[nodiscard]] Optional<V &> get(const K &k) noexcept [[clang::lifetimebound]] { return get_impl(k); }

    [[nodiscard]] Optional<const V &> get(const K &k) const noexcept [[clang::lifetimebound]] { return get_impl(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] Optional<V &> get(const KArg &k) noexcept [[clang::lifetimebound]] {
        return get_impl(k);
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] Optional<const V &> get(const KArg &k) const noexcept [[clang::lifetimebound]] {
        return get_impl(k);
    }

    V &operator[](const K &k) [[clang::lifetimebound]] requires(is_copy_constructible_v<K> &&is_default_constructible_v<V>) {
        return try_emplace(k).first->second;
    }

    V &operator[](K &&k) [[clang::lifetimebound]] requires(is_move_constructible_v<K> &&is_default_constructible_v<V>) {
        return try_emplace(loia::move(k)).first->second;
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&> && is_default_constructible_v<V>)
    V &operator[](KArg &&k) [[clang::lifetimebound]] {
        return try_emplace(loia::forward<KArg>(k)).first->second;
    }

    Pair<iterator, bool> insert(const value_type &val)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<V>)
    {
        return try_emplace_impl(val.first, val.second);
    }

    Pair<iterator, bool> insert(value_type &&val) noexcept
        requires(is_move_constructible_v<K> && is_move_constructible_v<V>)
    {
        return try_emplace_impl(loia::move(val.first), loia::move(val.second));
    }

    iterator insert(const_iterator, const value_type &val)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<V>)
    {
        return insert(val).first;
    }

    iterator insert(const_iterator, value_type &&val) noexcept
        requires(is_move_constructible_v<K> && is_move_constructible_v<V>)
    {
        return insert(loia::move(val)).first;
    }

    template <class P>
        requires(!SameAs<remove_cvref_t<P>, value_type> &&
                 (detail::HashPairConstructible<K, V, P> || is_constructible_v<value_type, P &&>) )
    Pair<iterator, bool> insert(P &&val) {
        return emplace_single_arg(loia::forward<P>(val));
    }

    template <detail::HashInputIterator InputIt>
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            emplace(*first);
        }
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    Pair<iterator, bool> emplace(KArg &&k, VArg &&v) {
        return emplace_pair_args(loia::forward<KArg>(k), loia::forward<VArg>(v));
    }

    template <class P>
        requires(detail::HashPairConstructible<K, V, P> || is_constructible_v<value_type, P &&>)
    Pair<iterator, bool> emplace(P &&p) {
        return emplace_single_arg(loia::forward<P>(p));
    }

    template <class... Args>
        requires(sizeof...(Args) != 1 && sizeof...(Args) != 2 && is_constructible_v<value_type, Args &&...>)
    Pair<iterator, bool> emplace(Args &&...args) {
        value_type tmp(loia::forward<Args>(args)...);
        return insert(loia::move(tmp));
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    iterator emplace_hint(const_iterator, KArg &&k, VArg &&v) {
        return emplace_pair_args(loia::forward<KArg>(k), loia::forward<VArg>(v)).first;
    }

    template <class P>
        requires(detail::HashPairConstructible<K, V, P> || is_constructible_v<value_type, P &&>)
    iterator emplace_hint(const_iterator, P &&p) {
        return emplace_single_arg(loia::forward<P>(p)).first;
    }

    template <class... Args>
        requires(sizeof...(Args) != 1 && sizeof...(Args) != 2 && is_constructible_v<value_type, Args &&...>)
    iterator emplace_hint(const_iterator, Args &&...args) {
        return emplace(loia::forward<Args>(args)...).first;
    }

    template <class... Args>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(const K &k, Args &&...args) {
        return try_emplace_impl(k, loia::forward<Args>(args)...);
    }

    template <class... Args>
        requires(is_move_constructible_v<K> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(K &&k, Args &&...args) {
        return try_emplace_impl(loia::move(k), loia::forward<Args>(args)...);
    }

    template <class KArg, class... Args>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && !is_convertible_v<KArg &&, iterator> &&
                 !is_convertible_v<KArg &&, const_iterator> && is_constructible_v<K, KArg &&> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(KArg &&k, Args &&...args) {
        return try_emplace_impl(loia::forward<KArg>(k), loia::forward<Args>(args)...);
    }

    template <class... Args>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator, const K &k, Args &&...args) {
        return try_emplace(k, loia::forward<Args>(args)...).first;
    }

    template <class... Args>
        requires(is_move_constructible_v<K> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator, K &&k, Args &&...args) {
        return try_emplace(loia::move(k), loia::forward<Args>(args)...).first;
    }

    template <class KArg, class... Args>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator, KArg &&k, Args &&...args) {
        return try_emplace(loia::forward<KArg>(k), loia::forward<Args>(args)...).first;
    }

    template <class M>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(const K &k, M &&val) {
        return insert_or_assign_impl(k, loia::forward<M>(val));
    }

    template <class M>
        requires(is_move_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(K &&k, M &&val) {
        return insert_or_assign_impl(loia::move(k), loia::forward<M>(val));
    }

    template <class KArg, class M>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&> && is_constructible_v<V, M &&> &&
                 is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(KArg &&k, M &&val) {
        return insert_or_assign_impl(loia::forward<KArg>(k), loia::forward<M>(val));
    }

    template <class M>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator, const K &k, M &&val) {
        return insert_or_assign(k, loia::forward<M>(val)).first;
    }

    template <class M>
        requires(is_move_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator, K &&k, M &&val) {
        return insert_or_assign(loia::move(k), loia::forward<M>(val)).first;
    }

    template <class KArg, class M>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&> && is_constructible_v<V, M &&> &&
                 is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator, KArg &&k, M &&val) {
        return insert_or_assign(loia::forward<KArg>(k), loia::forward<M>(val)).first;
    }

    usize erase(const K &k) noexcept { return core_.erase_by_key(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && !is_convertible_v<KArg &&, iterator> &&
                 !is_convertible_v<KArg &&, const_iterator>)
    usize erase(const KArg &k) noexcept {
        return core_.erase_by_key(k);
    }

    iterator erase(iterator pos) noexcept { return erase(static_cast<const_iterator>(pos)); }

    iterator erase(const_iterator pos) noexcept {
        detail::debug_assert(pos >= core_.values_.begin() && pos < core_.values_.end());
        const usize idx = static_cast<usize>(pos - core_.values_.begin());
        core_.erase_at_value_idx(idx);
        return core_.values_.begin() + idx;
    }

    iterator erase(const_iterator first, const_iterator last) noexcept {
        detail::debug_assert(first >= core_.values_.begin() && first <= last && last <= core_.values_.end());
        const usize idx_first = static_cast<usize>(first - core_.values_.begin());
        const usize idx_last = static_cast<usize>(last - core_.values_.begin());
        if (idx_first == idx_last) return core_.values_.begin() + idx_first;
        if (idx_first == 0 && idx_last == core_.values_.size()) {
            clear();
            return core_.values_.end();
        }
        // Erase back-to-front so swap_remove only touches indices >= i, leaving [idx_first, i) intact.
        for (usize i = idx_last; i > idx_first; --i) {
            core_.erase_at_value_idx(i - 1);
        }
        return core_.values_.begin() + idx_first;
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        usize erased = 0;
        for (usize i = core_.values_.size(); i > 0; --i) {
            const usize idx = i - 1;
            if (static_cast<bool>(pred(core_.values_[idx]))) {
                core_.erase_at_value_idx(idx);
                ++erased;
            }
        }
        return erased;
    }

    void swap(HashMap &other) noexcept(noexcept(core_.swap(other.core_))) { core_.swap(other.core_); }

    friend bool operator==(const HashMap &lhs, const HashMap &rhs) noexcept
        requires(NothrowEqComparable<V>)
    {
        if (lhs.size() != rhs.size()) return false;
        for (const auto &kv : lhs.core_.values_) {
            const auto it = rhs.find(kv.first);
            if (it == rhs.end() || !static_cast<bool>(it->second == kv.second)) return false;
        }
        return true;
    }

    friend bool operator!=(const HashMap &lhs, const HashMap &rhs) noexcept
        requires(NothrowEqComparable<V>)
    {
        return !(lhs == rhs);
    }

private:
    template <class KArg>
    [[nodiscard]] iterator find_impl(const KArg &k) noexcept {
        const usize idx = core_.find_value_idx(k);
        return idx == detail::kHashNotFound ? core_.values_.end() : (core_.values_.begin() + idx);
    }

    template <class KArg>
    [[nodiscard]] const_iterator find_impl(const KArg &k) const noexcept {
        const usize idx = core_.find_value_idx(k);
        return idx == detail::kHashNotFound ? core_.values_.end() : (core_.values_.begin() + idx);
    }

    template <class KArg>
    [[nodiscard]] V &at_impl(const KArg &k) noexcept {
        const usize idx = core_.find_value_idx(k);
        if (idx == detail::kHashNotFound) __builtin_trap();
        return core_.values_[idx].second;
    }

    template <class KArg>
    [[nodiscard]] const V &at_impl(const KArg &k) const noexcept {
        const usize idx = core_.find_value_idx(k);
        if (idx == detail::kHashNotFound) __builtin_trap();
        return core_.values_[idx].second;
    }

    template <class KArg>
    [[nodiscard]] Optional<V &> get_impl(const KArg &k) noexcept {
        const usize idx = core_.find_value_idx(k);
        if (idx == detail::kHashNotFound) return nullopt;
        return core_.values_[idx].second;
    }

    template <class KArg>
    [[nodiscard]] Optional<const V &> get_impl(const KArg &k) const noexcept {
        const usize idx = core_.find_value_idx(k);
        if (idx == detail::kHashNotFound) return nullopt;
        return core_.values_[idx].second;
    }

    template <class A, class B>
    Pair<iterator, bool> emplace_pair_args(A &&a, B &&b) {
        if constexpr (SameAs<remove_cvref_t<A>, K> || detail::TransparentHashKey<K, A, H, Eq>) {
            return try_emplace_impl(loia::forward<A>(a), loia::forward<B>(b));
        } else {
            K key(loia::forward<A>(a));
            return try_emplace_impl(loia::move(key), loia::forward<B>(b));
        }
    }

    template <class P>
    Pair<iterator, bool> emplace_single_arg(P &&p) {
        if constexpr (detail::HashPairConstructible<K, V, P>) {
            if constexpr (is_lvalue_reference_v<P>) {
                return emplace_pair_args(p.first, p.second);
            } else {
                return emplace_pair_args(loia::move(p.first), loia::move(p.second));
            }
        } else {
            value_type tmp(loia::forward<P>(p));
            return insert(loia::move(tmp));
        }
    }

    template <class KArg, class... Args>
    Pair<iterator, bool> try_emplace_impl(KArg &&k, Args &&...args) {
        const u64 h = core_.mixed_hash(k);
        typename Core::ProbeResult spot{};
        if (core_.bucket_count_ > 0) {
            spot = core_.probe_key(k, h);
            if (spot.found) {
                return {core_.values_.begin() + core_.buckets_[spot.bucket_idx].value_idx, false};
            }
        }
        const bool need_grow = (core_.bucket_count_ == 0) || (core_.values_.size() + 1 > core_.max_bucket_load_);
        if (need_grow) {
            // Rehash only buckets_ so references into values_ remain live until values_.emplace_back runs.
            core_.ensure_bucket_capacity_for_one_more();
            spot = core_.find_insert_spot_for_new(h);
        }
        core_.values_.emplace_back(detail::forward_or_make_key<K>(loia::forward<KArg>(k)),
                                   detail::forward_or_make_mapped<V>(loia::forward<Args>(args)...));
        const u32 new_idx = static_cast<u32>(core_.values_.size() - 1);
        core_.place_and_shift_up(detail::HashBucket{spot.dist_and_fp, new_idx}, spot.bucket_idx);
        return {core_.values_.begin() + new_idx, true};
    }

    template <class KArg, class M>
    Pair<iterator, bool> insert_or_assign_impl(KArg &&k, M &&val) {
        const u64 h = core_.mixed_hash(k);
        typename Core::ProbeResult spot{};
        if (core_.bucket_count_ > 0) {
            spot = core_.probe_key(k, h);
            if (spot.found) {
                const usize slot = core_.buckets_[spot.bucket_idx].value_idx;
                core_.values_[slot].second = loia::forward<M>(val);
                return {core_.values_.begin() + slot, false};
            }
        }
        const bool need_grow = (core_.bucket_count_ == 0) || (core_.values_.size() + 1 > core_.max_bucket_load_);
        if (need_grow) {
            core_.ensure_bucket_capacity_for_one_more();
            spot = core_.find_insert_spot_for_new(h);
        }
        core_.values_.emplace_back(detail::forward_or_make_key<K>(loia::forward<KArg>(k)),
                                   detail::forward_or_make_mapped<V>(loia::forward<M>(val)));
        const u32 new_idx = static_cast<u32>(core_.values_.size() - 1);
        core_.place_and_shift_up(detail::HashBucket{spot.dist_and_fp, new_idx}, spot.bucket_idx);
        return {core_.values_.begin() + new_idx, true};
    }

    Core core_{};
};

template <class K, class V, class H, class Eq>
inline void swap(HashMap<K, V, H, Eq> &lhs, HashMap<K, V, H, Eq> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class H = DefaultHash<K>, class Eq = DefaultEqual<K>>
class HashSet {
    using Core = detail::DenseHashCore<K, K, false, H, Eq>;

public:
    using key_type = K;
    using value_type = K;
    using size_type = usize;
    using difference_type = isize;
    using hasher = H;
    using key_equal = Eq;
    using reference = const K &;
    using const_reference = const K &;
    using pointer = const K *;
    using const_pointer = const K *;
    using iterator = const K *;
    using const_iterator = const K *;

    HashSet() noexcept(is_nothrow_default_constructible_v<H> && is_nothrow_default_constructible_v<Eq>) = default;

    explicit HashSet(usize bucket_count, const H &hash = H(), const Eq &eq = Eq()) : core_(bucket_count, hash, eq) {}

    template <detail::HashInputIterator InputIt>
    HashSet(InputIt first, InputIt last, usize bucket_count = 0, const H &hash = H(), const Eq &eq = Eq()) : core_(bucket_count, hash, eq) {
        insert(first, last);
    }

    template <usize N>
    HashSet(const K (&arr)[N], const H &hash = H(), const Eq &eq = Eq()) : core_(0, hash, eq) {
        reserve(N);
        for (usize i = 0; i < N; ++i) {
            insert(arr[i]);
        }
    }

    HashSet(const HashSet &) = default;
    HashSet(HashSet &&) noexcept = default;
    HashSet &operator=(const HashSet &) = default;
    HashSet &operator=(HashSet &&) noexcept(is_nothrow_move_assignable_v<Core>) = default;
    ~HashSet() noexcept = default;

    [[nodiscard]] static HashSet from_span(Span<const K> s, const H &hash = H(), const Eq &eq = Eq()) {
        HashSet set(0, hash, eq);
        set.reserve(s.size());
        for (const auto &v : s) {
            set.insert(v);
        }
        return set;
    }

    [[nodiscard]] const_iterator begin() const noexcept [[clang::lifetimebound]] { return core_.values_.begin(); }

    [[nodiscard]] const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return core_.values_.cbegin(); }

    [[nodiscard]] const_iterator end() const noexcept [[clang::lifetimebound]] { return core_.values_.end(); }

    [[nodiscard]] const_iterator cend() const noexcept [[clang::lifetimebound]] { return core_.values_.cend(); }

    [[nodiscard]] bool empty() const noexcept { return core_.values_.empty(); }

    [[nodiscard]] usize size() const noexcept { return core_.values_.size(); }

    [[nodiscard]] usize capacity() const noexcept { return core_.max_bucket_load_; }

    [[nodiscard]] usize bucket_count() const noexcept { return core_.bucket_count_; }

    [[nodiscard]] f32 load_factor() const noexcept {
        return core_.bucket_count_ == 0 ? 0.0f : static_cast<f32>(core_.values_.size()) / static_cast<f32>(core_.bucket_count_);
    }

    [[nodiscard]] f32 max_load_factor() const noexcept { return core_.max_load_factor_; }

    void max_load_factor(f32 ml) noexcept { core_.set_max_load_factor(ml); }

    void reserve(usize n) noexcept { core_.reserve(n); }

    void rehash(usize n) noexcept { core_.rehash(n); }

    void clear() noexcept { core_.clear(); }

    [[nodiscard]] const Vec<K> &values() const noexcept [[clang::lifetimebound]] { return core_.values_; }

    [[nodiscard]] const hasher &hash_function() const noexcept { return core_.hasher_; }

    [[nodiscard]] const key_equal &key_eq() const noexcept { return core_.eq_; }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return find_impl(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] const_iterator find(const KArg &k) const noexcept [[clang::lifetimebound]] {
        return find_impl(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return core_.find_value_idx(k) != detail::kHashNotFound; }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] bool contains(const KArg &k) const noexcept {
        return core_.find_value_idx(k) != detail::kHashNotFound;
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return contains(k) ? 1 : 0; }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] usize count(const KArg &k) const noexcept {
        return contains(k) ? 1 : 0;
    }

    Pair<iterator, bool> insert(const K &k)
        requires(is_copy_constructible_v<K>)
    {
        return insert_impl(k);
    }

    Pair<iterator, bool> insert(K &&k) noexcept
        requires(is_move_constructible_v<K>)
    {
        return insert_impl(loia::move(k));
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&>)
    Pair<iterator, bool> insert(KArg &&k) {
        return insert_impl(loia::forward<KArg>(k));
    }

    iterator insert(const_iterator, const K &k)
        requires(is_copy_constructible_v<K>)
    {
        return insert(k).first;
    }

    iterator insert(const_iterator, K &&k) noexcept
        requires(is_move_constructible_v<K>)
    {
        return insert(loia::move(k)).first;
    }

    template <detail::HashInputIterator InputIt>
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            emplace(*first);
        }
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    Pair<iterator, bool> emplace(Args &&...args) {
        if constexpr (sizeof...(Args) == 1) {
            return emplace_single(loia::forward<Args>(args)...);
        } else {
            K key(loia::forward<Args>(args)...);
            return insert_impl(loia::move(key));
        }
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    iterator emplace_hint(const_iterator, Args &&...args) {
        return emplace(loia::forward<Args>(args)...).first;
    }

    usize erase(const K &k) noexcept { return core_.erase_by_key(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && !is_convertible_v<KArg &&, const_iterator>)
    usize erase(const KArg &k) noexcept {
        return core_.erase_by_key(k);
    }

    iterator erase(const_iterator pos) noexcept {
        detail::debug_assert(pos >= core_.values_.begin() && pos < core_.values_.end());
        const usize idx = static_cast<usize>(pos - core_.values_.begin());
        core_.erase_at_value_idx(idx);
        return core_.values_.begin() + idx;
    }

    iterator erase(const_iterator first, const_iterator last) noexcept {
        detail::debug_assert(first >= core_.values_.begin() && first <= last && last <= core_.values_.end());
        const usize idx_first = static_cast<usize>(first - core_.values_.begin());
        const usize idx_last = static_cast<usize>(last - core_.values_.begin());
        if (idx_first == idx_last) return core_.values_.begin() + idx_first;
        if (idx_first == 0 && idx_last == core_.values_.size()) {
            clear();
            return core_.values_.end();
        }
        for (usize i = idx_last; i > idx_first; --i) {
            core_.erase_at_value_idx(i - 1);
        }
        return core_.values_.begin() + idx_first;
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        usize erased = 0;
        for (usize i = core_.values_.size(); i > 0; --i) {
            const usize idx = i - 1;
            const K &elem = core_.values_[idx];
            if (static_cast<bool>(pred(elem))) {
                core_.erase_at_value_idx(idx);
                ++erased;
            }
        }
        return erased;
    }

    void swap(HashSet &other) noexcept(noexcept(core_.swap(other.core_))) { core_.swap(other.core_); }

    friend bool operator==(const HashSet &lhs, const HashSet &rhs) noexcept {
        if (lhs.size() != rhs.size()) return false;
        for (const auto &k : lhs.core_.values_) {
            if (!rhs.contains(k)) return false;
        }
        return true;
    }

    friend bool operator!=(const HashSet &lhs, const HashSet &rhs) noexcept { return !(lhs == rhs); }

private:
    template <class KArg>
    [[nodiscard]] const_iterator find_impl(const KArg &k) const noexcept {
        const usize idx = core_.find_value_idx(k);
        return idx == detail::kHashNotFound ? core_.values_.end() : (core_.values_.begin() + idx);
    }

    template <class Arg>
    Pair<iterator, bool> emplace_single(Arg &&arg) {
        if constexpr (SameAs<remove_cvref_t<Arg>, K> || detail::TransparentHashKey<K, Arg, H, Eq>) {
            return insert_impl(loia::forward<Arg>(arg));
        } else {
            K key(loia::forward<Arg>(arg));
            return insert_impl(loia::move(key));
        }
    }

    template <class KArg>
    Pair<iterator, bool> insert_impl(KArg &&k) {
        const u64 h = core_.mixed_hash(k);
        typename Core::ProbeResult spot{};
        if (core_.bucket_count_ > 0) {
            spot = core_.probe_key(k, h);
            if (spot.found) {
                return {core_.values_.begin() + core_.buckets_[spot.bucket_idx].value_idx, false};
            }
        }
        const bool need_grow = (core_.bucket_count_ == 0) || (core_.values_.size() + 1 > core_.max_bucket_load_);
        if (need_grow) {
            core_.ensure_bucket_capacity_for_one_more();
            spot = core_.find_insert_spot_for_new(h);
        }
        core_.values_.emplace_back(detail::forward_or_make_key<K>(loia::forward<KArg>(k)));
        const u32 new_idx = static_cast<u32>(core_.values_.size() - 1);
        core_.place_and_shift_up(detail::HashBucket{spot.dist_and_fp, new_idx}, spot.bucket_idx);
        return {core_.values_.begin() + new_idx, true};
    }

    Core core_{};
};

template <class K, class H, class Eq>
inline void swap(HashSet<K, H, Eq> &lhs, HashSet<K, H, Eq> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class V, class H = DefaultHash<K>, class Eq = DefaultEqual<K>>
class SegmentedHashMap {
    using Core = detail::SegmentedHashCore<K, Pair<K, V>, true, H, Eq>;

public:
    using key_type = K;
    using mapped_type = V;
    using value_type = Pair<K, V>;
    using size_type = usize;
    using difference_type = isize;
    using hasher = H;
    using key_equal = Eq;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = value_type *;
    using const_pointer = const value_type *;
    using iterator = typename Core::iterator;
    using const_iterator = typename Core::const_iterator;

    SegmentedHashMap() noexcept(is_nothrow_default_constructible_v<H> && is_nothrow_default_constructible_v<Eq>) = default;

    explicit SegmentedHashMap(usize bucket_count, const H &hash = H(), const Eq &eq = Eq()) : core_(bucket_count, hash, eq) {}

    template <detail::HashInputIterator InputIt>
    SegmentedHashMap(InputIt first, InputIt last, usize bucket_count = 0, const H &hash = H(), const Eq &eq = Eq())
        : core_(bucket_count, hash, eq) {
        insert(first, last);
    }

    template <usize N>
    SegmentedHashMap(const value_type (&arr)[N], const H &hash = H(), const Eq &eq = Eq()) : core_(0, hash, eq) {
        reserve(N);
        for (usize i = 0; i < N; ++i) {
            insert(arr[i]);
        }
    }

    SegmentedHashMap(const SegmentedHashMap &) = default;
    SegmentedHashMap(SegmentedHashMap &&) noexcept = default;
    SegmentedHashMap &operator=(const SegmentedHashMap &) = default;
    SegmentedHashMap &operator=(SegmentedHashMap &&) noexcept(is_nothrow_move_assignable_v<Core>) = default;
    ~SegmentedHashMap() noexcept = default;

    [[nodiscard]] static SegmentedHashMap from_span(Span<const value_type> s, const H &hash = H(), const Eq &eq = Eq()) {
        SegmentedHashMap m(0, hash, eq);
        m.reserve(s.size());
        for (const auto &v : s) {
            m.insert(v);
        }
        return m;
    }

    [[nodiscard]] iterator begin() noexcept [[clang::lifetimebound]] { return core_.begin(); }

    [[nodiscard]] const_iterator begin() const noexcept [[clang::lifetimebound]] { return core_.begin(); }

    [[nodiscard]] const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return core_.begin(); }

    [[nodiscard]] iterator end() noexcept [[clang::lifetimebound]] { return core_.end(); }

    [[nodiscard]] const_iterator end() const noexcept [[clang::lifetimebound]] { return core_.end(); }

    [[nodiscard]] const_iterator cend() const noexcept [[clang::lifetimebound]] { return core_.end(); }

    [[nodiscard]] bool empty() const noexcept { return core_.size_ == 0; }

    [[nodiscard]] usize size() const noexcept { return core_.size_; }

    [[nodiscard]] usize capacity() const noexcept { return core_.max_bucket_load_; }

    [[nodiscard]] usize bucket_count() const noexcept { return core_.bucket_count_; }

    [[nodiscard]] f32 load_factor() const noexcept {
        return core_.bucket_count_ == 0 ? 0.0f : static_cast<f32>(core_.size_) / static_cast<f32>(core_.bucket_count_);
    }

    [[nodiscard]] f32 max_load_factor() const noexcept { return core_.max_load_factor_; }

    void max_load_factor(f32 ml) noexcept { core_.set_max_load_factor(ml); }

    void reserve(usize n) noexcept { core_.reserve(n); }

    void rehash(usize n) noexcept { core_.rehash(n); }

    void clear() noexcept { core_.clear(); }

    [[nodiscard]] const hasher &hash_function() const noexcept { return core_.hasher_; }

    [[nodiscard]] const key_equal &key_eq() const noexcept { return core_.eq_; }

    [[nodiscard]] iterator find(const K &k) noexcept [[clang::lifetimebound]] { return find_impl(k); }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return find_impl(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] iterator find(const KArg &k) noexcept [[clang::lifetimebound]] {
        return find_impl(k);
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] const_iterator find(const KArg &k) const noexcept [[clang::lifetimebound]] {
        return find_impl(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return core_.find_slot_idx(k) != detail::kHashNotFound; }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] bool contains(const KArg &k) const noexcept {
        return core_.find_slot_idx(k) != detail::kHashNotFound;
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return contains(k) ? 1 : 0; }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] usize count(const KArg &k) const noexcept {
        return contains(k) ? 1 : 0;
    }

    [[nodiscard]] V &at(const K &k) noexcept [[clang::lifetimebound]] { return at_impl(k); }

    [[nodiscard]] const V &at(const K &k) const noexcept [[clang::lifetimebound]] { return at_impl(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] V &at(const KArg &k) noexcept [[clang::lifetimebound]] {
        return at_impl(k);
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] const V &at(const KArg &k) const noexcept [[clang::lifetimebound]] {
        return at_impl(k);
    }

    [[nodiscard]] Optional<V &> get(const K &k) noexcept [[clang::lifetimebound]] { return get_impl(k); }

    [[nodiscard]] Optional<const V &> get(const K &k) const noexcept [[clang::lifetimebound]] { return get_impl(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] Optional<V &> get(const KArg &k) noexcept [[clang::lifetimebound]] {
        return get_impl(k);
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] Optional<const V &> get(const KArg &k) const noexcept [[clang::lifetimebound]] {
        return get_impl(k);
    }

    V &operator[](const K &k) [[clang::lifetimebound]] requires(is_copy_constructible_v<K> &&is_default_constructible_v<V>) {
        return try_emplace(k).first->second;
    }

    V &operator[](K &&k) [[clang::lifetimebound]] requires(is_move_constructible_v<K> &&is_default_constructible_v<V>) {
        return try_emplace(loia::move(k)).first->second;
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&> && is_default_constructible_v<V>)
    V &operator[](KArg &&k) [[clang::lifetimebound]] {
        return try_emplace(loia::forward<KArg>(k)).first->second;
    }

    Pair<iterator, bool> insert(const value_type &val)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<V>)
    {
        return try_emplace_impl(val.first, val.second);
    }

    Pair<iterator, bool> insert(value_type &&val) noexcept
        requires(is_move_constructible_v<K> && is_move_constructible_v<V>)
    {
        return try_emplace_impl(loia::move(val.first), loia::move(val.second));
    }

    iterator insert(const_iterator, const value_type &val)
        requires(is_copy_constructible_v<K> && is_copy_constructible_v<V>)
    {
        return insert(val).first;
    }

    iterator insert(const_iterator, value_type &&val) noexcept
        requires(is_move_constructible_v<K> && is_move_constructible_v<V>)
    {
        return insert(loia::move(val)).first;
    }

    template <class P>
        requires(!SameAs<remove_cvref_t<P>, value_type> &&
                 (detail::HashPairConstructible<K, V, P> || is_constructible_v<value_type, P &&>) )
    Pair<iterator, bool> insert(P &&val) {
        return emplace_single_arg(loia::forward<P>(val));
    }

    template <detail::HashInputIterator InputIt>
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            emplace(*first);
        }
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    Pair<iterator, bool> emplace(KArg &&k, VArg &&v) {
        return emplace_pair_args(loia::forward<KArg>(k), loia::forward<VArg>(v));
    }

    template <class P>
        requires(detail::HashPairConstructible<K, V, P> || is_constructible_v<value_type, P &&>)
    Pair<iterator, bool> emplace(P &&p) {
        return emplace_single_arg(loia::forward<P>(p));
    }

    template <class... Args>
        requires(sizeof...(Args) != 1 && sizeof...(Args) != 2 && is_constructible_v<value_type, Args &&...>)
    Pair<iterator, bool> emplace(Args &&...args) {
        value_type tmp(loia::forward<Args>(args)...);
        return insert(loia::move(tmp));
    }

    template <class KArg, class VArg>
        requires(is_constructible_v<K, KArg &&> && is_constructible_v<V, VArg &&>)
    iterator emplace_hint(const_iterator, KArg &&k, VArg &&v) {
        return emplace_pair_args(loia::forward<KArg>(k), loia::forward<VArg>(v)).first;
    }

    template <class P>
        requires(detail::HashPairConstructible<K, V, P> || is_constructible_v<value_type, P &&>)
    iterator emplace_hint(const_iterator, P &&p) {
        return emplace_single_arg(loia::forward<P>(p)).first;
    }

    template <class... Args>
        requires(sizeof...(Args) != 1 && sizeof...(Args) != 2 && is_constructible_v<value_type, Args &&...>)
    iterator emplace_hint(const_iterator, Args &&...args) {
        return emplace(loia::forward<Args>(args)...).first;
    }

    template <class... Args>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(const K &k, Args &&...args) {
        return try_emplace_impl(k, loia::forward<Args>(args)...);
    }

    template <class... Args>
        requires(is_move_constructible_v<K> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(K &&k, Args &&...args) {
        return try_emplace_impl(loia::move(k), loia::forward<Args>(args)...);
    }

    template <class KArg, class... Args>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && !is_convertible_v<KArg &&, iterator> &&
                 !is_convertible_v<KArg &&, const_iterator> && is_constructible_v<K, KArg &&> && is_constructible_v<V, Args &&...>)
    Pair<iterator, bool> try_emplace(KArg &&k, Args &&...args) {
        return try_emplace_impl(loia::forward<KArg>(k), loia::forward<Args>(args)...);
    }

    template <class... Args>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator, const K &k, Args &&...args) {
        return try_emplace(k, loia::forward<Args>(args)...).first;
    }

    template <class... Args>
        requires(is_move_constructible_v<K> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator, K &&k, Args &&...args) {
        return try_emplace(loia::move(k), loia::forward<Args>(args)...).first;
    }

    template <class KArg, class... Args>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&> && is_constructible_v<V, Args &&...>)
    iterator try_emplace(const_iterator, KArg &&k, Args &&...args) {
        return try_emplace(loia::forward<KArg>(k), loia::forward<Args>(args)...).first;
    }

    template <class M>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(const K &k, M &&val) {
        return insert_or_assign_impl(k, loia::forward<M>(val));
    }

    template <class M>
        requires(is_move_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(K &&k, M &&val) {
        return insert_or_assign_impl(loia::move(k), loia::forward<M>(val));
    }

    template <class KArg, class M>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&> && is_constructible_v<V, M &&> &&
                 is_assignable_v<V &, M &&>)
    Pair<iterator, bool> insert_or_assign(KArg &&k, M &&val) {
        return insert_or_assign_impl(loia::forward<KArg>(k), loia::forward<M>(val));
    }

    template <class M>
        requires(is_copy_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator, const K &k, M &&val) {
        return insert_or_assign(k, loia::forward<M>(val)).first;
    }

    template <class M>
        requires(is_move_constructible_v<K> && is_constructible_v<V, M &&> && is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator, K &&k, M &&val) {
        return insert_or_assign(loia::move(k), loia::forward<M>(val)).first;
    }

    template <class KArg, class M>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&> && is_constructible_v<V, M &&> &&
                 is_assignable_v<V &, M &&>)
    iterator insert_or_assign(const_iterator, KArg &&k, M &&val) {
        return insert_or_assign(loia::forward<KArg>(k), loia::forward<M>(val)).first;
    }

    usize erase(const K &k) noexcept { return core_.erase_by_key(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && !is_convertible_v<KArg &&, iterator> &&
                 !is_convertible_v<KArg &&, const_iterator>)
    usize erase(const KArg &k) noexcept {
        return core_.erase_by_key(k);
    }

    iterator erase(iterator pos) noexcept { return core_.erase_at_iter(pos); }

    iterator erase(const_iterator pos) noexcept { return core_.erase_at_iter(pos); }

    iterator erase(const_iterator first, const_iterator last) noexcept { return core_.erase_range(first, last); }

    template <class Pred>
    usize erase_if(Pred pred) {
        usize erased = 0;
        for (auto it = begin(); it != end();) {
            if (static_cast<bool>(pred(*it))) {
                it = erase(it);
                ++erased;
            } else {
                ++it;
            }
        }
        return erased;
    }

    void swap(SegmentedHashMap &other) noexcept(noexcept(core_.swap(other.core_))) { core_.swap(other.core_); }

    friend bool operator==(const SegmentedHashMap &lhs, const SegmentedHashMap &rhs) noexcept
        requires(NothrowEqComparable<V>)
    {
        if (lhs.size() != rhs.size()) return false;
        for (const auto &kv : lhs) {
            const auto it = rhs.find(kv.first);
            if (it == rhs.end() || !static_cast<bool>(it->second == kv.second)) return false;
        }
        return true;
    }

    friend bool operator!=(const SegmentedHashMap &lhs, const SegmentedHashMap &rhs) noexcept
        requires(NothrowEqComparable<V>)
    {
        return !(lhs == rhs);
    }

private:
    template <class KArg>
    [[nodiscard]] iterator find_impl(const KArg &k) noexcept {
        const usize slot = core_.find_slot_idx(k);
        return slot == detail::kHashNotFound ? core_.end() : core_.make_iter_for_slot(static_cast<u32>(slot));
    }

    template <class KArg>
    [[nodiscard]] const_iterator find_impl(const KArg &k) const noexcept {
        const usize slot = core_.find_slot_idx(k);
        return slot == detail::kHashNotFound ? core_.end() : core_.make_citer_for_slot(static_cast<u32>(slot));
    }

    template <class KArg>
    [[nodiscard]] V &at_impl(const KArg &k) noexcept {
        const usize slot = core_.find_slot_idx(k);
        if (slot == detail::kHashNotFound) __builtin_trap();
        return core_.slot_ptr_by_idx(static_cast<u32>(slot))->second;
    }

    template <class KArg>
    [[nodiscard]] const V &at_impl(const KArg &k) const noexcept {
        const usize slot = core_.find_slot_idx(k);
        if (slot == detail::kHashNotFound) __builtin_trap();
        return core_.slot_ptr_by_idx(static_cast<u32>(slot))->second;
    }

    template <class KArg>
    [[nodiscard]] Optional<V &> get_impl(const KArg &k) noexcept {
        const usize slot = core_.find_slot_idx(k);
        if (slot == detail::kHashNotFound) return nullopt;
        return core_.slot_ptr_by_idx(static_cast<u32>(slot))->second;
    }

    template <class KArg>
    [[nodiscard]] Optional<const V &> get_impl(const KArg &k) const noexcept {
        const usize slot = core_.find_slot_idx(k);
        if (slot == detail::kHashNotFound) return nullopt;
        return core_.slot_ptr_by_idx(static_cast<u32>(slot))->second;
    }

    template <class A, class B>
    Pair<iterator, bool> emplace_pair_args(A &&a, B &&b) {
        if constexpr (SameAs<remove_cvref_t<A>, K> || detail::TransparentHashKey<K, A, H, Eq>) {
            return try_emplace_impl(loia::forward<A>(a), loia::forward<B>(b));
        } else {
            K key(loia::forward<A>(a));
            return try_emplace_impl(loia::move(key), loia::forward<B>(b));
        }
    }

    template <class P>
    Pair<iterator, bool> emplace_single_arg(P &&p) {
        if constexpr (detail::HashPairConstructible<K, V, P>) {
            if constexpr (is_lvalue_reference_v<P>) {
                return emplace_pair_args(p.first, p.second);
            } else {
                return emplace_pair_args(loia::move(p.first), loia::move(p.second));
            }
        } else {
            value_type tmp(loia::forward<P>(p));
            return insert(loia::move(tmp));
        }
    }

    template <class KArg, class... Args>
    Pair<iterator, bool> try_emplace_impl(KArg &&k, Args &&...args) {
        const u64 h = core_.mixed_hash(k);
        typename Core::ProbeResult spot{};
        if (core_.bucket_count_ > 0) {
            spot = core_.probe_key(k, h);
            if (spot.found) {
                return {core_.make_iter_for_slot(core_.buckets_[spot.bucket_idx].value_idx), false};
            }
        }
        const bool need_grow = (core_.bucket_count_ == 0) || (core_.size_ + 1 > core_.max_bucket_load_);
        if (need_grow) {
            core_.ensure_bucket_capacity_for_one_more();
            spot = core_.find_insert_spot_for_new(h);
        }
        const typename Core::SlotHandle sh = core_.acquire_slot();
        ::new (core_.segments_[sh.seg_idx]->raw_slot(sh.in_block), detail::PlacementTag{}) value_type{
            detail::forward_or_make_key<K>(loia::forward<KArg>(k)), detail::forward_or_make_mapped<V>(loia::forward<Args>(args)...)};
        core_.commit_slot(sh, spot.dist_and_fp, spot.bucket_idx);
        return {core_.make_iter_for_slot(sh.slot_idx), true};
    }

    template <class KArg, class M>
    Pair<iterator, bool> insert_or_assign_impl(KArg &&k, M &&val) {
        const u64 h = core_.mixed_hash(k);
        typename Core::ProbeResult spot{};
        if (core_.bucket_count_ > 0) {
            spot = core_.probe_key(k, h);
            if (spot.found) {
                const u32 slot = core_.buckets_[spot.bucket_idx].value_idx;
                core_.slot_ptr_by_idx(slot)->second = loia::forward<M>(val);
                return {core_.make_iter_for_slot(slot), false};
            }
        }
        const bool need_grow = (core_.bucket_count_ == 0) || (core_.size_ + 1 > core_.max_bucket_load_);
        if (need_grow) {
            core_.ensure_bucket_capacity_for_one_more();
            spot = core_.find_insert_spot_for_new(h);
        }
        const typename Core::SlotHandle sh = core_.acquire_slot();
        ::new (core_.segments_[sh.seg_idx]->raw_slot(sh.in_block), detail::PlacementTag{})
            value_type{detail::forward_or_make_key<K>(loia::forward<KArg>(k)), detail::forward_or_make_mapped<V>(loia::forward<M>(val))};
        core_.commit_slot(sh, spot.dist_and_fp, spot.bucket_idx);
        return {core_.make_iter_for_slot(sh.slot_idx), true};
    }

    Core core_{};
};

template <class K, class V, class H, class Eq>
inline void swap(SegmentedHashMap<K, V, H, Eq> &lhs, SegmentedHashMap<K, V, H, Eq> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class H = DefaultHash<K>, class Eq = DefaultEqual<K>>
class SegmentedHashSet {
    using Core = detail::SegmentedHashCore<K, K, false, H, Eq>;

public:
    using key_type = K;
    using value_type = K;
    using size_type = usize;
    using difference_type = isize;
    using hasher = H;
    using key_equal = Eq;
    using reference = const K &;
    using const_reference = const K &;
    using pointer = const K *;
    using const_pointer = const K *;
    using iterator = typename Core::const_iterator;
    using const_iterator = typename Core::const_iterator;

    SegmentedHashSet() noexcept(is_nothrow_default_constructible_v<H> && is_nothrow_default_constructible_v<Eq>) = default;

    explicit SegmentedHashSet(usize bucket_count, const H &hash = H(), const Eq &eq = Eq()) : core_(bucket_count, hash, eq) {}

    template <detail::HashInputIterator InputIt>
    SegmentedHashSet(InputIt first, InputIt last, usize bucket_count = 0, const H &hash = H(), const Eq &eq = Eq())
        : core_(bucket_count, hash, eq) {
        insert(first, last);
    }

    template <usize N>
    SegmentedHashSet(const K (&arr)[N], const H &hash = H(), const Eq &eq = Eq()) : core_(0, hash, eq) {
        reserve(N);
        for (usize i = 0; i < N; ++i) {
            insert(arr[i]);
        }
    }

    SegmentedHashSet(const SegmentedHashSet &) = default;
    SegmentedHashSet(SegmentedHashSet &&) noexcept = default;
    SegmentedHashSet &operator=(const SegmentedHashSet &) = default;
    SegmentedHashSet &operator=(SegmentedHashSet &&) noexcept(is_nothrow_move_assignable_v<Core>) = default;
    ~SegmentedHashSet() noexcept = default;

    [[nodiscard]] static SegmentedHashSet from_span(Span<const K> s, const H &hash = H(), const Eq &eq = Eq()) {
        SegmentedHashSet set(0, hash, eq);
        set.reserve(s.size());
        for (const auto &v : s) {
            set.insert(v);
        }
        return set;
    }

    [[nodiscard]] const_iterator begin() const noexcept [[clang::lifetimebound]] { return core_.begin(); }

    [[nodiscard]] const_iterator cbegin() const noexcept [[clang::lifetimebound]] { return core_.begin(); }

    [[nodiscard]] const_iterator end() const noexcept [[clang::lifetimebound]] { return core_.end(); }

    [[nodiscard]] const_iterator cend() const noexcept [[clang::lifetimebound]] { return core_.end(); }

    [[nodiscard]] bool empty() const noexcept { return core_.size_ == 0; }

    [[nodiscard]] usize size() const noexcept { return core_.size_; }

    [[nodiscard]] usize capacity() const noexcept { return core_.max_bucket_load_; }

    [[nodiscard]] usize bucket_count() const noexcept { return core_.bucket_count_; }

    [[nodiscard]] f32 load_factor() const noexcept {
        return core_.bucket_count_ == 0 ? 0.0f : static_cast<f32>(core_.size_) / static_cast<f32>(core_.bucket_count_);
    }

    [[nodiscard]] f32 max_load_factor() const noexcept { return core_.max_load_factor_; }

    void max_load_factor(f32 ml) noexcept { core_.set_max_load_factor(ml); }

    void reserve(usize n) noexcept { core_.reserve(n); }

    void rehash(usize n) noexcept { core_.rehash(n); }

    void clear() noexcept { core_.clear(); }

    [[nodiscard]] const hasher &hash_function() const noexcept { return core_.hasher_; }

    [[nodiscard]] const key_equal &key_eq() const noexcept { return core_.eq_; }

    [[nodiscard]] const_iterator find(const K &k) const noexcept [[clang::lifetimebound]] { return find_impl(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] const_iterator find(const KArg &k) const noexcept [[clang::lifetimebound]] {
        return find_impl(k);
    }

    [[nodiscard]] bool contains(const K &k) const noexcept { return core_.find_slot_idx(k) != detail::kHashNotFound; }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] bool contains(const KArg &k) const noexcept {
        return core_.find_slot_idx(k) != detail::kHashNotFound;
    }

    [[nodiscard]] usize count(const K &k) const noexcept { return contains(k) ? 1 : 0; }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq>)
    [[nodiscard]] usize count(const KArg &k) const noexcept {
        return contains(k) ? 1 : 0;
    }

    Pair<iterator, bool> insert(const K &k)
        requires(is_copy_constructible_v<K>)
    {
        return insert_impl(k);
    }

    Pair<iterator, bool> insert(K &&k) noexcept
        requires(is_move_constructible_v<K>)
    {
        return insert_impl(loia::move(k));
    }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && is_constructible_v<K, KArg &&>)
    Pair<iterator, bool> insert(KArg &&k) {
        return insert_impl(loia::forward<KArg>(k));
    }

    iterator insert(const_iterator, const K &k)
        requires(is_copy_constructible_v<K>)
    {
        return insert(k).first;
    }

    iterator insert(const_iterator, K &&k) noexcept
        requires(is_move_constructible_v<K>)
    {
        return insert(loia::move(k)).first;
    }

    template <detail::HashInputIterator InputIt>
    void insert(InputIt first, InputIt last) {
        for (; first != last; ++first) {
            emplace(*first);
        }
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    Pair<iterator, bool> emplace(Args &&...args) {
        if constexpr (sizeof...(Args) == 1) {
            return emplace_single(loia::forward<Args>(args)...);
        } else {
            K key(loia::forward<Args>(args)...);
            return insert_impl(loia::move(key));
        }
    }

    template <class... Args>
        requires(is_constructible_v<K, Args &&...>)
    iterator emplace_hint(const_iterator, Args &&...args) {
        return emplace(loia::forward<Args>(args)...).first;
    }

    usize erase(const K &k) noexcept { return core_.erase_by_key(k); }

    template <class KArg>
        requires(detail::TransparentHashKey<K, KArg, H, Eq> && !is_convertible_v<KArg &&, const_iterator>)
    usize erase(const KArg &k) noexcept {
        return core_.erase_by_key(k);
    }

    iterator erase(const_iterator pos) noexcept { return core_.erase_at_iter(pos); }

    iterator erase(const_iterator first, const_iterator last) noexcept {
        while (first != last) {
            first = core_.erase_at_iter(first);
        }
        return first;
    }

    template <class Pred>
    usize erase_if(Pred pred) {
        usize erased = 0;
        for (auto it = begin(); it != end();) {
            if (static_cast<bool>(pred(*it))) {
                it = erase(it);
                ++erased;
            } else {
                ++it;
            }
        }
        return erased;
    }

    void swap(SegmentedHashSet &other) noexcept(noexcept(core_.swap(other.core_))) { core_.swap(other.core_); }

    friend bool operator==(const SegmentedHashSet &lhs, const SegmentedHashSet &rhs) noexcept {
        if (lhs.size() != rhs.size()) return false;
        for (const auto &k : lhs) {
            if (!rhs.contains(k)) return false;
        }
        return true;
    }

    friend bool operator!=(const SegmentedHashSet &lhs, const SegmentedHashSet &rhs) noexcept { return !(lhs == rhs); }

private:
    template <class KArg>
    [[nodiscard]] const_iterator find_impl(const KArg &k) const noexcept {
        const usize slot = core_.find_slot_idx(k);
        return slot == detail::kHashNotFound ? core_.end() : core_.make_citer_for_slot(static_cast<u32>(slot));
    }

    template <class Arg>
    Pair<iterator, bool> emplace_single(Arg &&arg) {
        if constexpr (SameAs<remove_cvref_t<Arg>, K> || detail::TransparentHashKey<K, Arg, H, Eq>) {
            return insert_impl(loia::forward<Arg>(arg));
        } else {
            K key(loia::forward<Arg>(arg));
            return insert_impl(loia::move(key));
        }
    }

    template <class KArg>
    Pair<iterator, bool> insert_impl(KArg &&k) {
        const u64 h = core_.mixed_hash(k);
        typename Core::ProbeResult spot{};
        if (core_.bucket_count_ > 0) {
            spot = core_.probe_key(k, h);
            if (spot.found) {
                return {core_.make_citer_for_slot(core_.buckets_[spot.bucket_idx].value_idx), false};
            }
        }
        const bool need_grow = (core_.bucket_count_ == 0) || (core_.size_ + 1 > core_.max_bucket_load_);
        if (need_grow) {
            core_.ensure_bucket_capacity_for_one_more();
            spot = core_.find_insert_spot_for_new(h);
        }
        const typename Core::SlotHandle sh = core_.acquire_slot();
        loia::construct_at(static_cast<K *>(core_.segments_[sh.seg_idx]->raw_slot(sh.in_block)),
                           detail::forward_or_make_key<K>(loia::forward<KArg>(k)));
        core_.commit_slot(sh, spot.dist_and_fp, spot.bucket_idx);
        return {core_.make_citer_for_slot(sh.slot_idx), true};
    }

    Core core_{};
};

template <class K, class H, class Eq>
inline void swap(SegmentedHashSet<K, H, Eq> &lhs, SegmentedHashSet<K, H, Eq> &rhs) noexcept(noexcept(lhs.swap(rhs))) {
    lhs.swap(rhs);
}

template <class K, class V, class H, class Eq>
struct IsTriviallyRelocatable<HashMap<K, V, H, Eq>> : bool_constant<is_trivially_relocatable_v<H> && is_trivially_relocatable_v<Eq>> {};

template <class K, class H, class Eq>
struct IsTriviallyRelocatable<HashSet<K, H, Eq>> : bool_constant<is_trivially_relocatable_v<H> && is_trivially_relocatable_v<Eq>> {};

template <class K, class V, class H, class Eq>
struct IsTriviallyRelocatable<SegmentedHashMap<K, V, H, Eq>>
    : bool_constant<is_trivially_relocatable_v<H> && is_trivially_relocatable_v<Eq>> {};

template <class K, class H, class Eq>
struct IsTriviallyRelocatable<SegmentedHashSet<K, H, Eq>> : bool_constant<is_trivially_relocatable_v<H> && is_trivially_relocatable_v<Eq>> {
};

} // namespace loia

#undef LOIA_NO_UNIQUE_ADDRESS
