#pragma once

#include "loia/optional.h"
#include "loia/span.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

class StrView {
public:
    using value_type = char;
    using size_type = usize;
    using difference_type = isize;
    using const_iterator = const char *;
    using iterator = const char *;

    constexpr StrView() noexcept = default;
    constexpr StrView(const StrView &) noexcept = default;
    constexpr StrView &operator=(const StrView &) noexcept = default;

    constexpr StrView(nullptr_t) = delete;

    constexpr StrView(const char *s [[clang::lifetimebound]], usize count) noexcept : data_(s), size_(count) {}

    constexpr StrView(const char *s [[clang::lifetimebound]]) noexcept : data_(s), size_(s ? cstr_len(s) : 0) {}

    // Zero-header interop with owning string/buffer types (std::string, std::vector<char>, etc.).
    template <class S>
        requires(!SameAs<remove_cvref_t<S>, StrView> && !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> &&
                 requires(const S &s) {
                     requires(SameAs<decltype(s.data()), const char *> || SameAs<decltype(s.data()), char *>);
                     { s.size() } -> Integral;
                 } && detail::OwningContiguousRange<S>)
    constexpr StrView(const S &s [[clang::lifetimebound]]) noexcept : data_(s.data()), size_(static_cast<usize>(s.size())) {}

    // Zero-header interop with non-owning views (std::string_view, Span<char>, etc.).
    template <class S>
        requires(!SameAs<remove_cvref_t<S>, StrView> && !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> &&
                 requires(const S &s) {
                     requires(SameAs<decltype(s.data()), const char *> || SameAs<decltype(s.data()), char *>);
                     { s.size() } -> Integral;
                 } && !detail::OwningContiguousRange<S>)
    constexpr StrView(const S &s) noexcept : data_(s.data()), size_(static_cast<usize>(s.size())) {}

    [[nodiscard]] constexpr const char *data() const noexcept { return data_; }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize length() const noexcept { return size_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr const char *begin() const noexcept { return data_; }

    [[nodiscard]] constexpr const char *end() const noexcept { return data_ + size_; }

    [[nodiscard]] constexpr char front() const noexcept {
        detail::debug_assert(size_ > 0);
        return data_[0];
    }

    [[nodiscard]] constexpr char back() const noexcept {
        detail::debug_assert(size_ > 0);
        return data_[size_ - 1];
    }

    [[nodiscard]] constexpr char operator[](usize i) const noexcept {
        detail::debug_assert(i < size_);
        return data_[i];
    }

    [[nodiscard]] constexpr Optional<char> get(usize i) const noexcept {
        if (i >= size_) return nullopt;
        return data_[i];
    }

    [[nodiscard]] Span<const u8> as_bytes() const noexcept { return Span<const u8>(reinterpret_cast<const u8 *>(data_), size_); }

    constexpr void remove_prefix(usize n) noexcept {
        if (n > size_) n = size_;
        data_ += n;
        size_ -= n;
    }

    constexpr void remove_suffix(usize n) noexcept {
        if (n > size_) n = size_;
        size_ -= n;
    }

    [[nodiscard]] constexpr StrView substr(usize pos) const noexcept {
        detail::debug_assert(pos <= size_);
        if (pos >= size_) return StrView(data_ + size_, 0);
        return StrView(data_ + pos, size_ - pos);
    }

    [[nodiscard]] constexpr StrView substr(usize pos, usize count) const noexcept {
        detail::debug_assert(pos <= size_);
        if (pos >= size_) return StrView(data_ + size_, 0);
        const usize avail = size_ - pos;
        return StrView(data_ + pos, count < avail ? count : avail);
    }

    [[nodiscard]] constexpr StrView slice(usize begin, usize end) const noexcept {
        detail::debug_assert(begin <= end && end <= size_);
        return StrView(data_ + begin, end - begin);
    }

    [[nodiscard]] constexpr Optional<StrView> strip_prefix(StrView prefix) const noexcept {
        if (!starts_with(prefix)) return nullopt;
        return StrView(data_ + prefix.size_, size_ - prefix.size_);
    }

    [[nodiscard]] constexpr Optional<StrView> strip_prefix(char c) const noexcept {
        if (!starts_with(c)) return nullopt;
        return StrView(data_ + 1, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<StrView> strip_suffix(StrView suffix) const noexcept {
        if (!ends_with(suffix)) return nullopt;
        return StrView(data_, size_ - suffix.size_);
    }

    [[nodiscard]] constexpr Optional<StrView> strip_suffix(char c) const noexcept {
        if (!ends_with(c)) return nullopt;
        return StrView(data_, size_ - 1);
    }

    [[nodiscard]] constexpr StrView trim_start() const noexcept {
        usize i = 0;
        while (i < size_ && is_ascii_space(data_[i])) ++i;
        return StrView(data_ + i, size_ - i);
    }

    [[nodiscard]] constexpr StrView trim_start(StrView chars) const noexcept { return substr(find_first_not_of(chars).value_or(size_)); }

    [[nodiscard]] constexpr StrView trim_end() const noexcept {
        usize n = size_;
        while (n > 0 && is_ascii_space(data_[n - 1])) --n;
        return StrView(data_, n);
    }

    [[nodiscard]] constexpr StrView trim_end(StrView chars) const noexcept {
        const auto last = find_last_not_of(chars);
        return StrView(data_, last ? *last + 1 : 0);
    }

    [[nodiscard]] constexpr StrView trim() const noexcept { return trim_start().trim_end(); }

    [[nodiscard]] constexpr StrView trim(StrView chars) const noexcept { return trim_start(chars).trim_end(chars); }

    [[nodiscard]] constexpr Optional<Pair<StrView, StrView>> split_once(char delim) const noexcept {
        const Optional<usize> pos = find(delim);
        if (!pos.has_value()) return nullopt;
        const usize i = *pos;
        return Pair<StrView, StrView>{StrView(data_, i), StrView(data_ + i + 1, size_ - i - 1)};
    }

    [[nodiscard]] constexpr Optional<Pair<StrView, StrView>> split_once(StrView delim) const noexcept {
        const Optional<usize> pos = find(delim);
        if (!pos.has_value()) return nullopt;
        const usize i = *pos;
        return Pair<StrView, StrView>{StrView(data_, i), StrView(data_ + i + delim.size_, size_ - i - delim.size_)};
    }

    [[nodiscard]] constexpr Optional<Pair<StrView, StrView>> rsplit_once(char delim) const noexcept {
        const Optional<usize> pos = rfind(delim);
        if (!pos.has_value()) return nullopt;
        const usize i = *pos;
        return Pair<StrView, StrView>{StrView(data_, i), StrView(data_ + i + 1, size_ - i - 1)};
    }

    [[nodiscard]] constexpr Optional<Pair<StrView, StrView>> rsplit_once(StrView delim) const noexcept {
        const Optional<usize> pos = rfind(delim);
        if (!pos.has_value()) return nullopt;
        const usize i = *pos;
        return Pair<StrView, StrView>{StrView(data_, i), StrView(data_ + i + delim.size_, size_ - i - delim.size_)};
    }

    constexpr void swap(StrView &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(size_, other.size_);
    }

    [[nodiscard]] constexpr int compare(StrView other) const noexcept {
        const usize n = size_ < other.size_ ? size_ : other.size_;
        if consteval {
            for (usize i = 0; i < n; ++i) {
                const auto a = static_cast<u8>(data_[i]);
                const auto b = static_cast<u8>(other.data_[i]);
                if (a != b) return a < b ? -1 : 1;
            }
        } else {
            if (n != 0) {
                const int order = __builtin_memcmp(data_, other.data_, n);
                if (order != 0) return order < 0 ? -1 : 1;
            }
        }
        return (size_ > other.size_) - (size_ < other.size_);
    }

    [[nodiscard]] constexpr bool starts_with(StrView prefix) const noexcept {
        if (prefix.size_ > size_) return false;
        return equal_bytes(data_, prefix.data_, prefix.size_);
    }

    [[nodiscard]] constexpr bool starts_with(char c) const noexcept { return size_ > 0 && data_[0] == c; }

    [[nodiscard]] constexpr bool ends_with(StrView suffix) const noexcept {
        if (suffix.size_ > size_) return false;
        return equal_bytes(data_ + (size_ - suffix.size_), suffix.data_, suffix.size_);
    }

    [[nodiscard]] constexpr bool ends_with(char c) const noexcept { return size_ > 0 && data_[size_ - 1] == c; }

    [[nodiscard]] constexpr bool contains(StrView sub) const noexcept { return find(sub).has_value(); }

    [[nodiscard]] constexpr bool contains(char c) const noexcept { return find(c).has_value(); }

    [[nodiscard]] constexpr Optional<usize> find(char c, usize pos = 0) const noexcept {
        if (pos >= size_) return nullopt;
        if consteval {
            for (usize i = pos; i < size_; ++i) {
                if (data_[i] == c) return i;
            }
        } else {
            const auto *hit = static_cast<const char *>(__builtin_memchr(data_ + pos, static_cast<unsigned char>(c), size_ - pos));
            if (hit) return static_cast<usize>(hit - data_);
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find(StrView needle, usize pos = 0) const noexcept {
        if (pos > size_) return nullopt;
        if (needle.size_ == 0) return pos;
        if (needle.size_ > size_ - pos) return nullopt;
        const usize limit = size_ - needle.size_;
        const char first = needle.data_[0];
        if !consteval {
            if (needle.size_ == 1) return find(first, pos);
            const usize tail = needle.size_ - 1;
            while (pos <= limit) {
                const auto *hit = static_cast<const char *>(__builtin_memchr(data_ + pos, static_cast<u8>(first), limit - pos + 1));
                if (!hit) return nullopt;
                const usize i = static_cast<usize>(hit - data_);
                if (hit[tail] == needle.data_[tail] && equal_bytes(hit + 1, needle.data_ + 1, tail - 1)) return i;
                pos = i + 1;
            }
            return nullopt;
        }
        for (usize i = pos; i <= limit; ++i) {
            if (data_[i] == first && equal_bytes(data_ + i + 1, needle.data_ + 1, needle.size_ - 1)) {
                return i;
            }
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> rfind(char c) const noexcept {
        if (size_ == 0) return nullopt;
        return rfind(c, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<usize> rfind(char c, usize pos) const noexcept {
        if (size_ == 0) return nullopt;
        usize i = pos < size_ ? pos : size_ - 1;
        for (;;) {
            if (data_[i] == c) return i;
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> rfind(StrView needle) const noexcept { return rfind(needle, size_); }

    [[nodiscard]] constexpr Optional<usize> rfind(StrView needle, usize pos) const noexcept {
        if (needle.size_ == 0) return pos < size_ ? pos : size_;
        if (needle.size_ > size_) return nullopt;
        const usize max_start = size_ - needle.size_;
        usize i = pos < max_start ? pos : max_start;
        const char first = needle.data_[0];
        for (;;) {
            if (data_[i] == first && equal_bytes(data_ + i + 1, needle.data_ + 1, needle.size_ - 1)) {
                return i;
            }
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_first_of(char c, usize pos = 0) const noexcept { return find(c, pos); }

    [[nodiscard]] constexpr Optional<usize> find_first_of(StrView chars, usize pos = 0) const noexcept {
        if (pos >= size_) return nullopt;
        if (chars.empty()) return nullopt;
        if (chars.size_ == 1) return find_first_of(chars[0], pos);
        const ByteSet set(chars);
        for (usize i = pos; i < size_; ++i) {
            if (set.contains(data_[i])) return i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_last_of(char c) const noexcept { return rfind(c); }

    [[nodiscard]] constexpr Optional<usize> find_last_of(char c, usize pos) const noexcept { return rfind(c, pos); }

    [[nodiscard]] constexpr Optional<usize> find_last_of(StrView chars) const noexcept {
        if (size_ == 0 || chars.size_ == 0) return nullopt;
        return find_last_of(chars, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<usize> find_last_of(StrView chars, usize pos) const noexcept {
        if (size_ == 0) return nullopt;
        if (chars.empty()) return nullopt;
        if (chars.size_ == 1) return find_last_of(chars[0], pos);
        const ByteSet set(chars);
        usize i = pos < size_ ? pos : size_ - 1;
        for (;;) {
            if (set.contains(data_[i])) return i;
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_first_not_of(char c, usize pos = 0) const noexcept {
        for (usize i = pos; i < size_; ++i) {
            if (data_[i] != c) return i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_first_not_of(StrView chars, usize pos = 0) const noexcept {
        if (pos >= size_) return nullopt;
        if (chars.empty()) return pos;
        if (chars.size_ == 1) return find_first_not_of(chars[0], pos);
        const ByteSet set(chars);
        for (usize i = pos; i < size_; ++i) {
            if (!set.contains(data_[i])) return i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_last_not_of(char c) const noexcept {
        if (size_ == 0) return nullopt;
        return find_last_not_of(c, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<usize> find_last_not_of(char c, usize pos) const noexcept {
        if (size_ == 0) return nullopt;
        usize i = pos < size_ ? pos : size_ - 1;
        for (;;) {
            if (data_[i] != c) return i;
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr Optional<usize> find_last_not_of(StrView chars) const noexcept {
        if (size_ == 0) return nullopt;
        return find_last_not_of(chars, size_ - 1);
    }

    [[nodiscard]] constexpr Optional<usize> find_last_not_of(StrView chars, usize pos) const noexcept {
        if (size_ == 0) return nullopt;
        if (chars.empty()) return pos < size_ ? pos : size_ - 1;
        if (chars.size_ == 1) return find_last_not_of(chars[0], pos);
        const ByteSet set(chars);
        usize i = pos < size_ ? pos : size_ - 1;
        for (;;) {
            if (!set.contains(data_[i])) return i;
            if (i == 0) break;
            --i;
        }
        return nullopt;
    }

    [[nodiscard]] constexpr u64 hash() const noexcept {
        u64 h = 14695981039346656037ULL;
        for (usize i = 0; i < size_; ++i) {
            h ^= static_cast<u8>(data_[i]);
            h *= 1099511628211ULL;
        }
        return h;
    }

    friend constexpr bool operator==(StrView lhs, StrView rhs) noexcept {
        return lhs.size_ == rhs.size_ && equal_bytes(lhs.data_, rhs.data_, lhs.size_);
    }

    friend constexpr bool operator!=(StrView lhs, StrView rhs) noexcept { return !(lhs == rhs); }

    friend constexpr bool operator<(StrView lhs, StrView rhs) noexcept { return lhs.compare(rhs) < 0; }

    friend constexpr bool operator<=(StrView lhs, StrView rhs) noexcept { return lhs.compare(rhs) <= 0; }

    friend constexpr bool operator>(StrView lhs, StrView rhs) noexcept { return lhs.compare(rhs) > 0; }

    friend constexpr bool operator>=(StrView lhs, StrView rhs) noexcept { return lhs.compare(rhs) >= 0; }

private:
    struct ByteSet {
        u64 words[4]{};

        constexpr explicit ByteSet(StrView chars) noexcept {
            for (char ch : chars) {
                const u8 b = static_cast<u8>(ch);
                words[b >> 6] |= u64{1} << (b & 63);
            }
        }

        constexpr bool contains(char ch) const noexcept {
            const u8 b = static_cast<u8>(ch);
            return (words[b >> 6] & (u64{1} << (b & 63))) != 0;
        }
    };

    static constexpr bool is_ascii_space(char c) noexcept {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
    }

    static constexpr usize cstr_len(const char *s) noexcept {
        if consteval {
            usize n = 0;
            while (s[n] != '\0') ++n;
            return n;
        } else {
            return __builtin_strlen(s);
        }
    }

    static constexpr bool equal_bytes(const char *a, const char *b, usize n) noexcept {
        if (n == 0) return true;
        if consteval {
            for (usize i = 0; i < n; ++i) {
                if (a[i] != b[i]) return false;
            }
            return true;
        } else {
            return __builtin_memcmp(a, b, n) == 0;
        }
    }

    const char *data_ = nullptr;
    usize size_ = 0;
};

constexpr void swap(StrView &lhs, StrView &rhs) noexcept { lhs.swap(rhs); }

[[nodiscard]] constexpr u64 fnv1a_64(StrView s) noexcept { return s.hash(); }

} // namespace loia
