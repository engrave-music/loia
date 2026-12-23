export module loia.random;

import loia.core;

export namespace loia {

[[nodiscard]] bool os_random_bytes(Span<u8> out) noexcept;

namespace detail {

[[nodiscard]] constexpr u64 mul128(u64 a, u64 b, u64 &hi) noexcept {
#if defined(__SIZEOF_INT128__)
    __extension__ using u128 = unsigned __int128;
    const u128 prod = static_cast<u128>(a) * static_cast<u128>(b);
    hi = static_cast<u64>(prod >> 64);
    return static_cast<u64>(prod);
#else
    const u64 a_lo = a & 0xFFFFFFFFULL;
    const u64 a_hi = a >> 32;
    const u64 b_lo = b & 0xFFFFFFFFULL;
    const u64 b_hi = b >> 32;
    const u64 p0 = a_lo * b_lo;
    const u64 p1 = a_lo * b_hi;
    const u64 p2 = a_hi * b_lo;
    const u64 p3 = a_hi * b_hi;
    const u64 mid = (p0 >> 32) + (p1 & 0xFFFFFFFFULL) + (p2 & 0xFFFFFFFFULL);
    hi = p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);
    return (p0 & 0xFFFFFFFFULL) | (mid << 32);
#endif
}

// Multiply-high rejection sampling on [0, bound). Requires bound > 0.
template <class Rng>
[[nodiscard]] constexpr u64 uniform_u64(Rng &rng, u64 bound) noexcept {
    detail::debug_assert(bound > 0);
    if (bound <= 1) return 0;

    u64 hi = 0;
    u64 lo = mul128(rng.next_u64(), bound, hi);
    if (lo < bound) {
        const u64 threshold = (u64{0} - bound) % bound;
        while (lo < threshold) {
            lo = mul128(rng.next_u64(), bound, hi);
        }
    }
    return hi;
}

} // namespace detail

struct SplitMix64 {
    u64 state = 0;

    constexpr SplitMix64() noexcept = default;

    constexpr explicit SplitMix64(u64 seed) noexcept : state(seed) {}

    [[nodiscard]] constexpr u64 next_u64() noexcept {
        u64 z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    [[nodiscard]] constexpr u32 next_u32() noexcept { return static_cast<u32>(next_u64() >> 32); }

    // Requires bound > 0. A bound of one consumes no random draw.
    [[nodiscard]] constexpr u64 uniform_u64(u64 bound) noexcept { return detail::uniform_u64(*this, bound); }
};

struct Xoshiro256 {
    u64 s[4]{};

    constexpr explicit Xoshiro256(u64 seed) noexcept {
        SplitMix64 sm(seed);
        s[0] = sm.next_u64();
        s[1] = sm.next_u64();
        s[2] = sm.next_u64();
        s[3] = sm.next_u64();
        ensure_nonzero();
    }

    constexpr explicit Xoshiro256(u64 s0, u64 s1, u64 s2, u64 s3) noexcept : s{s0, s1, s2, s3} { ensure_nonzero(); }

    [[nodiscard]] static Optional<Xoshiro256> from_os() noexcept {
        u8 buf[32]{};
        if (!os_random_bytes(Span<u8>(buf))) {
            return nullopt;
        }
        u64 raw[4]{};
        for (usize i = 0; i < 4; ++i) {
            u64 v = 0;
            for (usize b = 0; b < 8; ++b) {
                v |= static_cast<u64>(buf[i * 8 + b]) << (b * 8);
            }
            raw[i] = v;
        }
        return Xoshiro256(raw[0], raw[1], raw[2], raw[3]);
    }

    [[nodiscard]] constexpr u64 next_u64() noexcept {
        const u64 result = rotl(s[1] * 5ULL, 7) * 9ULL;
        const u64 t = s[1] << 17;

        s[2] ^= s[0];
        s[3] ^= s[1];
        s[1] ^= s[2];
        s[0] ^= s[3];

        s[2] ^= t;
        s[3] = rotl(s[3], 45);

        return result;
    }

    [[nodiscard]] constexpr u32 next_u32() noexcept { return static_cast<u32>(next_u64() >> 32); }

    [[nodiscard]] constexpr f64 next_f64() noexcept { return static_cast<f64>(next_u64() >> 11) * 0x1.0p-53; }

    [[nodiscard]] constexpr f32 next_f32() noexcept { return static_cast<f32>(next_u32() >> 8) * 0x1.0p-24f; }

    // Requires bound > 0. A bound of one consumes no random draw.
    [[nodiscard]] constexpr u64 uniform_u64(u64 bound) noexcept { return detail::uniform_u64(*this, bound); }

    // Returns a uniform i64 in the closed interval [lo, hi]. Requires lo <= hi.
    [[nodiscard]] constexpr i64 uniform_i64(i64 lo, i64 hi) noexcept {
        detail::debug_assert(lo <= hi);
        const u64 span = static_cast<u64>(hi) - static_cast<u64>(lo);
        if (span == static_cast<u64>(-1)) {
            return static_cast<i64>(next_u64());
        }
        const u64 offset = uniform_u64(span + 1ULL);
        return static_cast<i64>(static_cast<u64>(lo) + offset);
    }

    constexpr void fill_bytes(Span<u8> out) noexcept {
        usize i = 0;
        const usize n = out.size();
        while (i + 8 <= n) {
            const u64 v = next_u64();
            for (usize b = 0; b < 8; ++b) {
                out[i + b] = static_cast<u8>(v >> (b * 8));
            }
            i += 8;
        }
        if (i < n) {
            const u64 v = next_u64();
            for (usize b = 0; i < n; ++i, ++b) {
                out[i] = static_cast<u8>(v >> (b * 8));
            }
        }
    }

    constexpr void jump() noexcept {
        constexpr u64 kJump[4] = {
            0x180ec6d33cfd0abaULL,
            0xd5a61266f0c9392cULL,
            0xa9582618e03fc9aaULL,
            0x39abdc4529b1661cULL,
        };
        u64 s0 = 0;
        u64 s1 = 0;
        u64 s2 = 0;
        u64 s3 = 0;
        for (usize i = 0; i < 4; ++i) {
            for (int b = 0; b < 64; ++b) {
                if ((kJump[i] & (u64{1} << b)) != 0) {
                    s0 ^= s[0];
                    s1 ^= s[1];
                    s2 ^= s[2];
                    s3 ^= s[3];
                }
                loia::ignore = next_u64();
            }
        }
        s[0] = s0;
        s[1] = s1;
        s[2] = s2;
        s[3] = s3;
    }

private:
    [[nodiscard]] static constexpr u64 rotl(u64 x, int k) noexcept { return (x << k) | (x >> (64 - k)); }

    constexpr void ensure_nonzero() noexcept {
        if ((s[0] | s[1] | s[2] | s[3]) == 0) {
            SplitMix64 sm(0);
            s[0] = sm.next_u64();
            s[1] = sm.next_u64();
            s[2] = sm.next_u64();
            s[3] = sm.next_u64();
        }
    }
};

} // namespace loia
