#pragma once

#include "loia/bit.h"
#include "loia/optional.h"

namespace loia {

template <usize N>
struct BitSet {
    constexpr BitSet() noexcept = default;

    [[nodiscard]] static constexpr usize size() noexcept { return N; }

    [[nodiscard]] constexpr bool test(usize i) const noexcept {
        detail::debug_assert(i < N);
        return (words_[i / 64] & (u64{1} << (i % 64))) != 0;
    }

    [[nodiscard]] constexpr bool operator[](usize i) const noexcept { return test(i); }

    constexpr BitSet &set(usize i, bool v = true) noexcept {
        detail::debug_assert(i < N);
        const u64 mask = u64{1} << (i % 64);
        if (v)
            words_[i / 64] |= mask;
        else
            words_[i / 64] &= ~mask;
        return *this;
    }

    constexpr BitSet &set() noexcept {
        for (auto &word : words_) word = ~u64{0};
        words_[kWordCount - 1] = kLastMask;
        return *this;
    }

    constexpr BitSet &reset(usize i) noexcept { return set(i, false); }

    constexpr BitSet &reset() noexcept {
        for (auto &word : words_) word = 0;
        return *this;
    }

    constexpr BitSet &flip(usize i) noexcept {
        detail::debug_assert(i < N);
        words_[i / 64] ^= u64{1} << (i % 64);
        return *this;
    }

    constexpr BitSet &flip() noexcept {
        for (auto &word : words_) word = ~word;
        words_[kWordCount - 1] &= kLastMask;
        return *this;
    }

    [[nodiscard]] constexpr bool all() const noexcept {
        for (usize i = 0; i < kWordCount - 1; ++i) {
            if (words_[i] != ~u64{0}) return false;
        }
        return words_[kWordCount - 1] == kLastMask;
    }

    [[nodiscard]] constexpr bool any() const noexcept {
        for (u64 word : words_) {
            if (word != 0) return true;
        }
        return false;
    }

    [[nodiscard]] constexpr bool none() const noexcept { return !any(); }

    [[nodiscard]] constexpr usize count() const noexcept {
        usize result = 0;
        for (u64 word : words_) result += static_cast<usize>(loia::popcount(word));
        return result;
    }

    [[nodiscard]] constexpr Optional<usize> find_first() const noexcept { return find_from(0); }

    [[nodiscard]] constexpr Optional<usize> find_next(usize pos) const noexcept {
        if (N == 0 || pos >= N - 1) return {};
        return find_from(pos + 1);
    }

    constexpr BitSet &operator&=(const BitSet &other) noexcept {
        for (usize i = 0; i < kWordCount; ++i) words_[i] &= other.words_[i];
        return *this;
    }

    constexpr BitSet &operator|=(const BitSet &other) noexcept {
        for (usize i = 0; i < kWordCount; ++i) words_[i] |= other.words_[i];
        return *this;
    }

    constexpr BitSet &operator^=(const BitSet &other) noexcept {
        for (usize i = 0; i < kWordCount; ++i) words_[i] ^= other.words_[i];
        return *this;
    }

    [[nodiscard]] constexpr BitSet operator~() const noexcept {
        BitSet result = *this;
        result.flip();
        return result;
    }

    [[nodiscard]] friend constexpr BitSet operator&(BitSet lhs, const BitSet &rhs) noexcept {
        lhs &= rhs;
        return lhs;
    }

    [[nodiscard]] friend constexpr BitSet operator|(BitSet lhs, const BitSet &rhs) noexcept {
        lhs |= rhs;
        return lhs;
    }

    [[nodiscard]] friend constexpr BitSet operator^(BitSet lhs, const BitSet &rhs) noexcept {
        lhs ^= rhs;
        return lhs;
    }

    [[nodiscard]] friend constexpr bool operator==(const BitSet &, const BitSet &) noexcept = default;

    [[nodiscard]] friend constexpr bool operator!=(const BitSet &, const BitSet &) noexcept = default;

private:
    static constexpr usize kWordCount = N == 0 ? 1 : 1 + (N - 1) / 64;
    static constexpr u64 kLastMask = N == 0 ? 0 : ~u64{0} >> (63 - (N - 1) % 64);
    u64 words_[kWordCount]{};

    [[nodiscard]] constexpr Optional<usize> find_from(usize pos) const noexcept {
        usize i = pos / 64;
        u64 word = words_[i] & (~u64{0} << (pos % 64));
        while (word == 0) {
            if (++i == kWordCount) return {};
            word = words_[i];
        }
        return 64 * i + static_cast<usize>(loia::countr_zero(word));
    }
};

template <usize N>
struct IsTriviallyRelocatable<BitSet<N>> : true_type {};

} // namespace loia
