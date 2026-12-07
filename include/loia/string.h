#pragma once

#include "loia/alloc.h"
#include "loia/str_view.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

namespace detail {
struct StringBufAccess;
} // namespace detail

struct String {
    static_assert(sizeof(usize) == 8, "loia::String 23-byte SSO requires a 64-bit platform");
    static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "loia::String SSO layout requires little-endian byte order");

    using value_type = char;
    using size_type = usize;
    using difference_type = isize;
    using reference = char &;
    using const_reference = const char &;
    using pointer = char *;
    using const_pointer = const char *;
    using iterator = char *;
    using const_iterator = const char *;

    static constexpr usize sso_capacity = 23;

    constexpr String() noexcept = default;

    String(nullptr_t) = delete;
    String(usize, char) = delete;

    constexpr String(const char *s) noexcept {
        if (!s) {
            set_short_empty();
            return;
        }
        init_from_bytes(s, cstr_len(s));
    }

    constexpr String(const char *s, usize n) noexcept { init_from_bytes(s, n); }

    constexpr explicit String(StrView sv) noexcept { init_from_bytes(sv.data(), sv.size()); }

    String(const String &other) noexcept {
        if (!other.is_long()) {
            loia::mem_copy(&rep_, &other.rep_, sizeof(Rep));
        } else {
            init_from_bytes(other.rep_.lng.ptr, other.rep_.lng.size);
        }
    }

    String &operator=(const String &other) noexcept {
        if (this == &other) return *this;
        assign(other.data(), other.size());
        return *this;
    }

    String(String &&other) noexcept {
        loia::mem_copy(&rep_, &other.rep_, sizeof(Rep));
        other.set_short_empty();
    }

    String &operator=(String &&other) noexcept {
        if (this == &other) return *this;
        if (is_long()) {
            destroy_long();
        }
        loia::mem_copy(&rep_, &other.rep_, sizeof(Rep));
        other.set_short_empty();
        return *this;
    }

    String &operator=(nullptr_t) = delete;

    String &operator=(const char *s) noexcept {
        if (!s) {
            clear();
            return *this;
        }
        return assign(s, __builtin_strlen(s));
    }

    String &operator=(StrView sv) noexcept { return assign(sv.data(), sv.size()); }

    constexpr ~String() noexcept {
        if (is_long()) {
            destroy_long();
        }
    }

    [[nodiscard]] static String with_capacity(usize cap) noexcept {
        String s;
        if (cap > sso_capacity) s.reserve(cap);
        return s;
    }

    [[nodiscard]] static String repeated(char ch, usize count) noexcept;

    [[nodiscard]] static constexpr usize max_size() noexcept { return (~kLongFlag) - 1; }

    [[nodiscard]] constexpr bool is_long() const noexcept {
        if consteval {
            return (static_cast<u8>(rep_.shrt.buf[23]) & 0x80u) != 0;
        } else {
            u8 tag = 0;
            __builtin_memcpy(&tag, reinterpret_cast<const unsigned char *>(&rep_) + 23, 1);
            return (tag & 0x80u) != 0;
        }
    }

    [[nodiscard]] constexpr const char *c_str() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr char *data() noexcept [[clang::lifetimebound]] { return is_long() ? rep_.lng.ptr : rep_.shrt.buf; }

    [[nodiscard]] constexpr const char *data() const noexcept [[clang::lifetimebound]] { return is_long() ? rep_.lng.ptr : rep_.shrt.buf; }

    [[nodiscard]] constexpr usize size() const noexcept { return is_long() ? rep_.lng.size : short_len(); }

    [[nodiscard]] constexpr usize length() const noexcept { return size(); }

    [[nodiscard]] constexpr usize capacity() const noexcept { return is_long() ? long_cap() : sso_capacity; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size() == 0; }

    [[nodiscard]] constexpr char *begin() noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr const char *begin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr char *end() noexcept [[clang::lifetimebound]] { return data() + size(); }

    [[nodiscard]] constexpr const char *end() const noexcept [[clang::lifetimebound]] { return data() + size(); }

    [[nodiscard]] constexpr const char *cbegin() const noexcept [[clang::lifetimebound]] { return data(); }

    [[nodiscard]] constexpr const char *cend() const noexcept [[clang::lifetimebound]] { return data() + size(); }

    [[nodiscard]] constexpr StrView view() const noexcept [[clang::lifetimebound]] { return StrView(data(), size()); }

    constexpr operator StrView() const noexcept [[clang::lifetimebound]] { return view(); }

    [[nodiscard]] constexpr Span<char> span() noexcept [[clang::lifetimebound]] { return Span<char>(data(), size()); }

    [[nodiscard]] constexpr Span<const char> span() const noexcept [[clang::lifetimebound]] { return Span<const char>(data(), size()); }

    [[nodiscard]] constexpr char &operator[](usize i) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size());
        return data()[i];
    }

    [[nodiscard]] constexpr const char &operator[](usize i) const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(i < size());
        return data()[i];
    }

    [[nodiscard]] constexpr Optional<char> get(usize i) const noexcept { return view().get(i); }

    [[nodiscard]] char &front() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(!empty());
        return data()[0];
    }

    [[nodiscard]] const char &front() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(!empty());
        return data()[0];
    }

    [[nodiscard]] char &back() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(!empty());
        return data()[size() - 1];
    }

    [[nodiscard]] const char &back() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(!empty());
        return data()[size() - 1];
    }

    constexpr void clear() noexcept { set_len(0); }

    [[nodiscard]] bool try_reserve(usize min_cap) noexcept {
        if (min_cap <= capacity()) return true;
        if (min_cap > max_size()) return false;
        const usize new_cap = grow_capacity(min_cap);
        return reallocate_to(new_cap);
    }

    void reserve(usize min_cap) noexcept {
        if (!try_reserve(min_cap)) loia::oom_abort();
    }

    void shrink_to_fit() noexcept;

    void resize(usize n, char ch = '\0') noexcept {
        const usize cur_len = size();
        if (n <= cur_len) {
            set_len(n);
            return;
        }
        if (n > capacity()) reserve(n);
        char *dst = data();
        loia::mem_set(dst + cur_len, static_cast<unsigned char>(ch), n - cur_len);
        set_len(n);
    }

    void resize_for_overwrite(usize n) noexcept {
        if (n > capacity()) reserve(n);
        set_len(n);
    }

    void push_back(char ch) noexcept {
        const usize cur_len = size();
        if (cur_len == capacity()) {
            if (cur_len >= max_size()) loia::oom_abort();
            reserve(cur_len + 1);
        }
        char *dst = data();
        dst[cur_len] = ch;
        set_len(cur_len + 1);
    }

    void pop_back() noexcept {
        const usize cur_len = size();
        detail::debug_assert(cur_len > 0);
        set_len(cur_len - 1);
    }

    String &append(const char *s, usize n) noexcept {
        if (n == 0) return *this;
        const usize cur_len = size();
        if (n > capacity() - cur_len) s = grow_for_write(s, cur_len, n);
        loia::mem_move(data() + cur_len, s, n);
        set_len(cur_len + n);
        return *this;
    }

    String &append(StrView sv) noexcept { return append(sv.data(), sv.size()); }

    String &append(usize, char) = delete;

    String &append_repeated(char ch, usize count) noexcept {
        if (count == 0) return *this;
        const usize cur_len = size();
        if (count > max_size() - cur_len) loia::oom_abort();
        const usize new_len = cur_len + count;
        if (new_len > capacity()) reserve(new_len);
        loia::mem_set(data() + cur_len, static_cast<unsigned char>(ch), count);
        set_len(new_len);
        return *this;
    }

    String &assign(const char *s, usize n) noexcept {
        if (n > capacity()) s = grow_for_write(s, 0, n);
        if (n != 0) loia::mem_move(data(), s, n);
        set_len(n);
        return *this;
    }

    String &assign(StrView sv) noexcept { return assign(sv.data(), sv.size()); }

    String &assign(usize, char) = delete;

    String &assign_repeated(char ch, usize count) noexcept {
        if (count == 0) {
            clear();
            return *this;
        }
        if (count > max_size()) loia::oom_abort();
        if (count > capacity()) reserve(count);
        loia::mem_set(data(), static_cast<unsigned char>(ch), count);
        set_len(count);
        return *this;
    }

    String &operator+=(StrView sv) noexcept { return append(sv.data(), sv.size()); }

    String &operator+=(char ch) noexcept {
        push_back(ch);
        return *this;
    }

    [[nodiscard]] String substr(usize pos) const noexcept {
        const StrView sub = view().substr(pos);
        return String(sub.data(), sub.size());
    }

    [[nodiscard]] String substr(usize pos, usize count) const noexcept {
        const StrView sub = view().substr(pos, count);
        return String(sub.data(), sub.size());
    }

    [[nodiscard]] bool starts_with(StrView prefix) const noexcept { return view().starts_with(prefix); }

    [[nodiscard]] bool starts_with(char c) const noexcept { return view().starts_with(c); }

    [[nodiscard]] bool ends_with(StrView suffix) const noexcept { return view().ends_with(suffix); }

    [[nodiscard]] bool ends_with(char c) const noexcept { return view().ends_with(c); }

    [[nodiscard]] bool contains(StrView sub) const noexcept { return view().contains(sub); }

    [[nodiscard]] bool contains(char c) const noexcept { return view().contains(c); }

    [[nodiscard]] Optional<usize> find(StrView needle, usize pos = 0) const noexcept { return view().find(needle, pos); }

    [[nodiscard]] Optional<usize> find(char c, usize pos = 0) const noexcept { return view().find(c, pos); }

    [[nodiscard]] Optional<usize> rfind(StrView needle) const noexcept { return view().rfind(needle); }

    [[nodiscard]] Optional<usize> rfind(StrView needle, usize pos) const noexcept { return view().rfind(needle, pos); }

    [[nodiscard]] Optional<usize> rfind(char c) const noexcept { return view().rfind(c); }

    [[nodiscard]] Optional<usize> rfind(char c, usize pos) const noexcept { return view().rfind(c, pos); }

    [[nodiscard]] Optional<usize> find_first_of(StrView chars, usize pos = 0) const noexcept { return view().find_first_of(chars, pos); }

    [[nodiscard]] Optional<usize> find_first_of(char c, usize pos = 0) const noexcept { return view().find_first_of(c, pos); }

    [[nodiscard]] Optional<usize> find_last_of(StrView chars) const noexcept { return view().find_last_of(chars); }

    [[nodiscard]] Optional<usize> find_last_of(StrView chars, usize pos) const noexcept { return view().find_last_of(chars, pos); }

    [[nodiscard]] Optional<usize> find_last_of(char c) const noexcept { return view().find_last_of(c); }

    [[nodiscard]] Optional<usize> find_last_of(char c, usize pos) const noexcept { return view().find_last_of(c, pos); }

    [[nodiscard]] Optional<usize> find_first_not_of(StrView chars, usize pos = 0) const noexcept {
        return view().find_first_not_of(chars, pos);
    }

    [[nodiscard]] Optional<usize> find_first_not_of(char c, usize pos = 0) const noexcept { return view().find_first_not_of(c, pos); }

    [[nodiscard]] Optional<usize> find_last_not_of(StrView chars) const noexcept { return view().find_last_not_of(chars); }

    [[nodiscard]] Optional<usize> find_last_not_of(StrView chars, usize pos) const noexcept { return view().find_last_not_of(chars, pos); }

    [[nodiscard]] Optional<usize> find_last_not_of(char c) const noexcept { return view().find_last_not_of(c); }

    [[nodiscard]] Optional<usize> find_last_not_of(char c, usize pos) const noexcept { return view().find_last_not_of(c, pos); }

    [[nodiscard]] u64 hash() const noexcept { return view().hash(); }

    void swap(String &other) noexcept {
        Rep tmp;
        loia::mem_copy(&tmp, &rep_, sizeof(Rep));
        loia::mem_copy(&rep_, &other.rep_, sizeof(Rep));
        loia::mem_copy(&other.rep_, &tmp, sizeof(Rep));
    }

    friend String operator+(const String &a, const String &b) noexcept { return concat(a.view(), b.view()); }

    friend String operator+(String &&a, const String &b) noexcept {
        a.append(b.view());
        return loia::move(a);
    }

    friend String operator+(const String &a, StrView b) noexcept { return concat(a.view(), b); }

    friend String operator+(String &&a, StrView b) noexcept {
        a.append(b);
        return loia::move(a);
    }

    friend String operator+(StrView a, const String &b) noexcept { return concat(a, b.view()); }

    friend String operator+(const String &a, const char *b) noexcept { return concat(a.view(), StrView(b)); }

    friend String operator+(String &&a, const char *b) noexcept {
        a.append(StrView(b));
        return loia::move(a);
    }

    friend String operator+(const char *a, const String &b) noexcept { return concat(StrView(a), b.view()); }

    friend String operator+(const String &a, char b) noexcept { return concat_char(a.view(), b); }

    friend String operator+(String &&a, char b) noexcept {
        a.push_back(b);
        return loia::move(a);
    }

    friend String operator+(char a, const String &b) noexcept { return concat_char_front(a, b.view()); }

    friend constexpr bool operator==(const String &a, const String &b) noexcept { return a.view() == b.view(); }

    friend constexpr bool operator==(const String &a, StrView b) noexcept { return a.view() == b; }

    friend constexpr bool operator==(StrView a, const String &b) noexcept { return a == b.view(); }

    friend constexpr bool operator==(const String &a, const char *b) noexcept { return a.view() == StrView(b); }

    friend constexpr bool operator==(const char *a, const String &b) noexcept { return StrView(a) == b.view(); }

    friend constexpr bool operator!=(const String &a, const String &b) noexcept { return !(a == b); }

    friend constexpr bool operator!=(const String &a, StrView b) noexcept { return !(a == b); }

    friend constexpr bool operator!=(StrView a, const String &b) noexcept { return !(a == b); }

    friend constexpr bool operator!=(const String &a, const char *b) noexcept { return !(a == b); }

    friend constexpr bool operator!=(const char *a, const String &b) noexcept { return !(a == b); }

    friend constexpr bool operator<(const String &a, const String &b) noexcept { return a.view() < b.view(); }

    friend constexpr bool operator<(const String &a, StrView b) noexcept { return a.view() < b; }

    friend constexpr bool operator<(StrView a, const String &b) noexcept { return a < b.view(); }

    friend constexpr bool operator<(const String &a, const char *b) noexcept { return a.view() < StrView(b); }

    friend constexpr bool operator<(const char *a, const String &b) noexcept { return StrView(a) < b.view(); }

    friend constexpr bool operator<=(const String &a, const String &b) noexcept { return a.view() <= b.view(); }

    friend constexpr bool operator<=(const String &a, StrView b) noexcept { return a.view() <= b; }

    friend constexpr bool operator<=(StrView a, const String &b) noexcept { return a <= b.view(); }

    friend constexpr bool operator<=(const String &a, const char *b) noexcept { return a.view() <= StrView(b); }

    friend constexpr bool operator<=(const char *a, const String &b) noexcept { return StrView(a) <= b.view(); }

    friend constexpr bool operator>(const String &a, const String &b) noexcept { return a.view() > b.view(); }

    friend constexpr bool operator>(const String &a, StrView b) noexcept { return a.view() > b; }

    friend constexpr bool operator>(StrView a, const String &b) noexcept { return a > b.view(); }

    friend constexpr bool operator>(const String &a, const char *b) noexcept { return a.view() > StrView(b); }

    friend constexpr bool operator>(const char *a, const String &b) noexcept { return StrView(a) > b.view(); }

    friend constexpr bool operator>=(const String &a, const String &b) noexcept { return a.view() >= b.view(); }

    friend constexpr bool operator>=(const String &a, StrView b) noexcept { return a.view() >= b; }

    friend constexpr bool operator>=(StrView a, const String &b) noexcept { return a >= b.view(); }

    friend constexpr bool operator>=(const String &a, const char *b) noexcept { return a.view() >= StrView(b); }

    friend constexpr bool operator>=(const char *a, const String &b) noexcept { return StrView(a) >= b.view(); }

private:
    static constexpr usize kMinHeapCap = 32;
    static constexpr usize kLongFlag = static_cast<usize>(1) << 63;

    struct Long {
        char *ptr;
        usize size;
        usize cap_with_flag;
    };

    struct Short {
        char buf[24];
    };

    union Rep {
        Short shrt;
        Long lng;

        constexpr Rep() noexcept : shrt{} { shrt.buf[23] = static_cast<char>(sso_capacity); }
    };

    static bool aliases_range(const void *p, const char *lo_ptr, const char *hi_ptr) noexcept {
        if (!p || lo_ptr == hi_ptr) return false;
        const uptr addr = reinterpret_cast<uptr>(p);
        return addr >= reinterpret_cast<uptr>(lo_ptr) && addr < reinterpret_cast<uptr>(hi_ptr);
    }

    [[nodiscard]] constexpr usize short_len() const noexcept {
        return sso_capacity - static_cast<usize>(static_cast<u8>(rep_.shrt.buf[23]));
    }

    [[nodiscard]] constexpr usize long_cap() const noexcept { return rep_.lng.cap_with_flag & ~kLongFlag; }

    const char *grow_for_write(const char *src, usize prefix, usize n) noexcept;

    void destroy_long() noexcept;

    static constexpr usize cstr_len(const char *s) noexcept {
        if consteval {
            usize n = 0;
            while (s[n] != '\0') ++n;
            return n;
        } else {
            return __builtin_strlen(s);
        }
    }

    constexpr void set_short_empty() noexcept {
        rep_.shrt.buf[0] = '\0';
        rep_.shrt.buf[23] = static_cast<char>(sso_capacity);
    }

    constexpr void set_short_len(usize len) noexcept {
        rep_.shrt.buf[len] = '\0';
        rep_.shrt.buf[23] = static_cast<char>(sso_capacity - len);
    }

    void set_long(char *ptr, usize len, usize cap) noexcept {
        rep_.lng.ptr = ptr;
        rep_.lng.size = len;
        rep_.lng.cap_with_flag = cap | kLongFlag;
    }

    constexpr void set_len(usize len) noexcept {
        if (is_long()) {
            rep_.lng.size = len;
            rep_.lng.ptr[len] = '\0';
        } else {
            set_short_len(len);
        }
    }

    constexpr void init_from_bytes(const char *s, usize n) noexcept {
        if (n == 0) {
            set_short_empty();
            return;
        }
        if (n <= sso_capacity) {
            if consteval {
                for (usize i = 0; i < n; ++i) {
                    rep_.shrt.buf[i] = s[i];
                }
            } else {
                loia::mem_copy(rep_.shrt.buf, s, n);
            }
            set_short_len(n);
            return;
        }
        init_long_from_bytes(s, n);
    }

    void init_long_from_bytes(const char *s, usize n) noexcept;

    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept;

    [[nodiscard]] bool reallocate_to(usize new_cap) noexcept;

    [[nodiscard]] static String concat(StrView a, StrView b) noexcept;

    [[nodiscard]] static String concat_char(StrView a, char b) noexcept { return concat(a, StrView(&b, 1)); }

    [[nodiscard]] static String concat_char_front(char a, StrView b) noexcept { return concat(StrView(&a, 1), b); }

    friend struct detail::StringBufAccess;
    Rep rep_{};
};

namespace detail {

struct StringBufAccess {
    struct Cursor {
        char *base = nullptr;
        char *pos = nullptr;
        char *end = nullptr;
    };

    static inline Cursor attach(String &s) noexcept {
        if (s.is_long()) {
            char *const base_p = s.rep_.lng.ptr;
            return Cursor{base_p, base_p + s.rep_.lng.size, base_p + s.long_cap()};
        }
        char *const base_p = s.rep_.shrt.buf;
        return Cursor{base_p, base_p + s.short_len(), base_p + String::sso_capacity};
    }

    static inline void sync(String &s, const Cursor &c) noexcept {
        if (c.pos) {
            s.set_len(static_cast<usize>(c.pos - c.base));
        }
    }

    static void grow(String &s, Cursor &c, usize need) noexcept;

    static inline bool is_short(const String &s) noexcept { return !s.is_long(); }

    static inline void assign_sso_u64(String &s, u64 w0, usize len) noexcept {
        __builtin_memcpy(s.rep_.shrt.buf, &w0, 8);
        s.set_short_len(len);
    }

    static inline void assign_sso_u64x2(String &s, u64 w0, u64 w1, usize len) noexcept {
        __builtin_memcpy(s.rep_.shrt.buf, &w0, 8);
        __builtin_memcpy(s.rep_.shrt.buf + 8, &w1, 8);
        s.set_short_len(len);
    }

    static inline void assign_sso_memmove(String &s, const char *src, usize len) noexcept {
        if (len > 0) __builtin_memmove(s.rep_.shrt.buf, src, len);
        s.set_short_len(len);
    }
};

} // namespace detail

inline void swap(String &lhs, String &rhs) noexcept { lhs.swap(rhs); }

static_assert(sizeof(String) == 24, "loia::String must be exactly 24 bytes on 64-bit platforms");

template <>
struct IsTriviallyRelocatable<String> : true_type {};

} // namespace loia
