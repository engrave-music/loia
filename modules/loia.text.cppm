export module loia.text;

import loia.core;
import loia.alloc;

export namespace loia {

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

    inline String(const String &other) noexcept {
        if (!other.is_long()) {
            loia::mem_copy(&rep_, &other.rep_, sizeof(Rep));
        } else {
            init_from_bytes(other.rep_.lng.ptr, other.rep_.lng.size);
        }
    }

    inline String &operator=(const String &other) noexcept {
        if (this == &other) return *this;
        assign(other.data(), other.size());
        return *this;
    }

    inline String(String &&other) noexcept {
        loia::mem_copy(&rep_, &other.rep_, sizeof(Rep));
        other.set_short_empty();
    }

    inline String &operator=(String &&other) noexcept {
        if (this == &other) return *this;
        if (is_long()) {
            destroy_long();
        }
        loia::mem_copy(&rep_, &other.rep_, sizeof(Rep));
        other.set_short_empty();
        return *this;
    }

    String &operator=(nullptr_t) = delete;

    inline String &operator=(const char *s) noexcept {
        if (!s) {
            clear();
            return *this;
        }
        return assign(s, __builtin_strlen(s));
    }

    inline String &operator=(StrView sv) noexcept { return assign(sv.data(), sv.size()); }

    constexpr ~String() noexcept {
        if (is_long()) {
            destroy_long();
        }
    }

    [[nodiscard]] static inline String with_capacity(usize cap) noexcept {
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

    [[nodiscard]] inline char &front() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(!empty());
        return data()[0];
    }

    [[nodiscard]] inline const char &front() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(!empty());
        return data()[0];
    }

    [[nodiscard]] inline char &back() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(!empty());
        return data()[size() - 1];
    }

    [[nodiscard]] inline const char &back() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(!empty());
        return data()[size() - 1];
    }

    constexpr void clear() noexcept { set_len(0); }

    [[nodiscard]] inline bool try_reserve(usize min_cap) noexcept {
        if (min_cap <= capacity()) return true;
        if (min_cap > max_size()) return false;
        const usize new_cap = grow_capacity(min_cap);
        return reallocate_to(new_cap);
    }

    inline void reserve(usize min_cap) noexcept {
        if (!try_reserve(min_cap)) loia::oom_abort();
    }

    void shrink_to_fit() noexcept;

    inline void resize(usize n, char ch = '\0') noexcept {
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

    inline void resize_for_overwrite(usize n) noexcept {
        if (n > capacity()) reserve(n);
        set_len(n);
    }

    inline void push_back(char ch) noexcept {
        const usize cur_len = size();
        if (cur_len == capacity()) {
            if (cur_len >= max_size()) loia::oom_abort();
            reserve(cur_len + 1);
        }
        char *dst = data();
        dst[cur_len] = ch;
        set_len(cur_len + 1);
    }

    inline void pop_back() noexcept {
        const usize cur_len = size();
        detail::debug_assert(cur_len > 0);
        set_len(cur_len - 1);
    }

    inline String &append(const char *s, usize n) noexcept {
        if (n == 0) return *this;
        const usize cur_len = size();
        if (n > capacity() - cur_len) s = grow_for_write(s, cur_len, n);
        loia::mem_move(data() + cur_len, s, n);
        set_len(cur_len + n);
        return *this;
    }

    inline String &append(StrView sv) noexcept { return append(sv.data(), sv.size()); }

    String &append(usize, char) = delete;

    inline String &append_repeated(char ch, usize count) noexcept {
        if (count == 0) return *this;
        const usize cur_len = size();
        if (count > max_size() - cur_len) loia::oom_abort();
        const usize new_len = cur_len + count;
        if (new_len > capacity()) reserve(new_len);
        loia::mem_set(data() + cur_len, static_cast<unsigned char>(ch), count);
        set_len(new_len);
        return *this;
    }

    inline String &assign(const char *s, usize n) noexcept {
        if (n > capacity()) s = grow_for_write(s, 0, n);
        if (n != 0) loia::mem_move(data(), s, n);
        set_len(n);
        return *this;
    }

    inline String &assign(StrView sv) noexcept { return assign(sv.data(), sv.size()); }

    String &assign(usize, char) = delete;

    inline String &assign_repeated(char ch, usize count) noexcept {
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

    inline String &operator+=(StrView sv) noexcept { return append(sv.data(), sv.size()); }

    inline String &operator+=(char ch) noexcept {
        push_back(ch);
        return *this;
    }

    [[nodiscard]] inline String substr(usize pos) const noexcept {
        const StrView sub = view().substr(pos);
        return String(sub.data(), sub.size());
    }

    [[nodiscard]] inline String substr(usize pos, usize count) const noexcept {
        const StrView sub = view().substr(pos, count);
        return String(sub.data(), sub.size());
    }

    [[nodiscard]] inline bool starts_with(StrView prefix) const noexcept { return view().starts_with(prefix); }

    [[nodiscard]] inline bool starts_with(char c) const noexcept { return view().starts_with(c); }

    [[nodiscard]] inline bool ends_with(StrView suffix) const noexcept { return view().ends_with(suffix); }

    [[nodiscard]] inline bool ends_with(char c) const noexcept { return view().ends_with(c); }

    [[nodiscard]] inline bool contains(StrView sub) const noexcept { return view().contains(sub); }

    [[nodiscard]] inline bool contains(char c) const noexcept { return view().contains(c); }

    [[nodiscard]] inline Optional<usize> find(StrView needle, usize pos = 0) const noexcept { return view().find(needle, pos); }

    [[nodiscard]] inline Optional<usize> find(char c, usize pos = 0) const noexcept { return view().find(c, pos); }

    [[nodiscard]] inline Optional<usize> rfind(StrView needle) const noexcept { return view().rfind(needle); }

    [[nodiscard]] inline Optional<usize> rfind(StrView needle, usize pos) const noexcept { return view().rfind(needle, pos); }

    [[nodiscard]] inline Optional<usize> rfind(char c) const noexcept { return view().rfind(c); }

    [[nodiscard]] inline Optional<usize> rfind(char c, usize pos) const noexcept { return view().rfind(c, pos); }

    [[nodiscard]] inline Optional<usize> find_first_of(StrView chars, usize pos = 0) const noexcept {
        return view().find_first_of(chars, pos);
    }

    [[nodiscard]] inline Optional<usize> find_first_of(char c, usize pos = 0) const noexcept { return view().find_first_of(c, pos); }

    [[nodiscard]] inline Optional<usize> find_last_of(StrView chars) const noexcept { return view().find_last_of(chars); }

    [[nodiscard]] inline Optional<usize> find_last_of(StrView chars, usize pos) const noexcept { return view().find_last_of(chars, pos); }

    [[nodiscard]] inline Optional<usize> find_last_of(char c) const noexcept { return view().find_last_of(c); }

    [[nodiscard]] inline Optional<usize> find_last_of(char c, usize pos) const noexcept { return view().find_last_of(c, pos); }

    [[nodiscard]] inline Optional<usize> find_first_not_of(StrView chars, usize pos = 0) const noexcept {
        return view().find_first_not_of(chars, pos);
    }

    [[nodiscard]] inline Optional<usize> find_first_not_of(char c, usize pos = 0) const noexcept {
        return view().find_first_not_of(c, pos);
    }

    [[nodiscard]] inline Optional<usize> find_last_not_of(StrView chars) const noexcept { return view().find_last_not_of(chars); }

    [[nodiscard]] inline Optional<usize> find_last_not_of(StrView chars, usize pos) const noexcept {
        return view().find_last_not_of(chars, pos);
    }

    [[nodiscard]] inline Optional<usize> find_last_not_of(char c) const noexcept { return view().find_last_not_of(c); }

    [[nodiscard]] inline Optional<usize> find_last_not_of(char c, usize pos) const noexcept { return view().find_last_not_of(c, pos); }

    [[nodiscard]] inline u64 hash() const noexcept { return view().hash(); }

    inline void swap(String &other) noexcept {
        Rep tmp;
        loia::mem_copy(&tmp, &rep_, sizeof(Rep));
        loia::mem_copy(&rep_, &other.rep_, sizeof(Rep));
        loia::mem_copy(&other.rep_, &tmp, sizeof(Rep));
    }

    friend inline String operator+(const String &a, const String &b) noexcept { return concat(a.view(), b.view()); }

    friend inline String operator+(String &&a, const String &b) noexcept {
        a.append(b.view());
        return loia::move(a);
    }

    friend inline String operator+(const String &a, StrView b) noexcept { return concat(a.view(), b); }

    friend inline String operator+(String &&a, StrView b) noexcept {
        a.append(b);
        return loia::move(a);
    }

    friend inline String operator+(StrView a, const String &b) noexcept { return concat(a, b.view()); }

    friend inline String operator+(const String &a, const char *b) noexcept { return concat(a.view(), StrView(b)); }

    friend inline String operator+(String &&a, const char *b) noexcept {
        a.append(StrView(b));
        return loia::move(a);
    }

    friend inline String operator+(const char *a, const String &b) noexcept { return concat(StrView(a), b.view()); }

    friend inline String operator+(const String &a, char b) noexcept { return concat_char(a.view(), b); }

    friend inline String operator+(String &&a, char b) noexcept {
        a.push_back(b);
        return loia::move(a);
    }

    friend inline String operator+(char a, const String &b) noexcept { return concat_char_front(a, b.view()); }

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

    static inline bool aliases_range(const void *p, const char *lo_ptr, const char *hi_ptr) noexcept {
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

    inline void set_long(char *ptr, usize len, usize cap) noexcept {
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

    [[nodiscard]] static inline String concat_char(StrView a, char b) noexcept { return concat(a, StrView(&b, 1)); }

    [[nodiscard]] static inline String concat_char_front(char a, StrView b) noexcept { return concat(StrView(&a, 1), b); }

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

export namespace loia {

namespace detail {
struct StrBufAccess;
} // namespace detail

struct StrBuf {
    StrBuf() noexcept = default;

    inline explicit StrBuf(usize cap) noexcept { buf_.reserve(cap); }

    inline explicit StrBuf(String &&initial) noexcept : buf_(loia::move(initial)) {}

    inline void append(StrView sv) noexcept { buf_.append(sv); }

    inline void append(const char *s, usize n) noexcept { buf_.append(s, n); }

    void append(usize, char) = delete;

    inline void append_repeated(char ch, usize count) noexcept { buf_.append_repeated(ch, count); }

    inline void push_back(char ch) noexcept { buf_.push_back(ch); }

    [[nodiscard]] inline StrView view() const noexcept [[clang::lifetimebound]] { return buf_.view(); }

    [[nodiscard]] inline const String &str() const noexcept [[clang::lifetimebound]] { return buf_; }

    [[nodiscard]] inline String take() noexcept { return loia::move(buf_); }

    inline void clear() noexcept { buf_.clear(); }

    inline void reserve(usize cap) noexcept { buf_.reserve(cap); }

    [[nodiscard]] inline usize size() const noexcept { return buf_.size(); }

    [[nodiscard]] inline bool empty() const noexcept { return buf_.empty(); }

private:
    friend struct detail::StrBufAccess;
    String buf_{};
};

namespace detail {

struct StrBufAccess {
    static inline String &buffer(StrBuf &b) noexcept { return b.buf_; }
};

} // namespace detail

template <>
struct IsTriviallyRelocatable<StrBuf> : true_type {};

struct FormatSpec {
    char fill = ' ';
    char align = '\0';     // '\0', '<', '>', '^'
    char sign = '\0';      // '\0', '+', '-', ' '
    bool alt = false;      // '#'
    bool zero_pad = false; // '0'
    u16 width = 0;
    i16 precision = -1; // -1 = unset
    char type = '\0';   // '\0', 'd', 'x', 'X', 'o', 'b', 'B', 'f', 'F', 'e', 'E', 'g', 'G', 's', 'p', 'c'
};

template <class T>
struct Formatter;

namespace detail {

template <class T>
concept HasCustomFormatter = requires(StrBuf &out, const T &val, const FormatSpec &spec) { Formatter<T>::format(out, val, spec); };

struct FormatArg {
    enum class Kind : u8 {
        Bool,
        Char,
        I64,
        U64,
        F32,
        F64,
        Str,
        Ptr,
        Custom,
    };

    struct CustomRef {
        const void *ptr;
        void (*fn)(StrBuf &, const void *, const FormatSpec &);
    };

    Kind kind;

    union {
        bool b;
        char c;
        i64 i;
        u64 u;
        f32 f32_val;
        f64 f64_val;
        StrView s;
        const void *p;
        CustomRef custom;
    };

    constexpr FormatArg() noexcept : kind(Kind::Ptr), p(nullptr) {}

    [[nodiscard]] static constexpr FormatArg from_bool(bool v) noexcept { return FormatArg(BoolTag{}, v); }

    [[nodiscard]] static constexpr FormatArg from_char(char v) noexcept { return FormatArg(CharTag{}, v); }

    [[nodiscard]] static constexpr FormatArg from_i64(i64 v) noexcept { return FormatArg(I64Tag{}, v); }

    [[nodiscard]] static constexpr FormatArg from_u64(u64 v) noexcept { return FormatArg(U64Tag{}, v); }

    [[nodiscard]] static constexpr FormatArg from_f32(f32 v) noexcept { return FormatArg(F32Tag{}, v); }

    [[nodiscard]] static constexpr FormatArg from_f64(f64 v) noexcept { return FormatArg(F64Tag{}, v); }

    [[nodiscard]] static constexpr FormatArg from_str(StrView v) noexcept { return FormatArg(StrTag{}, v); }

    [[nodiscard]] static constexpr FormatArg from_ptr(const void *v) noexcept { return FormatArg(PtrTag{}, v); }

    [[nodiscard]] static constexpr FormatArg from_custom(CustomRef v) noexcept { return FormatArg(CustomTag{}, v); }

private:
    struct BoolTag {};

    struct CharTag {};

    struct I64Tag {};

    struct U64Tag {};

    struct F32Tag {};

    struct F64Tag {};

    struct StrTag {};

    struct PtrTag {};

    struct CustomTag {};

    constexpr FormatArg(BoolTag, bool v) noexcept : kind(Kind::Bool), b(v) {}

    constexpr FormatArg(CharTag, char v) noexcept : kind(Kind::Char), c(v) {}

    constexpr FormatArg(I64Tag, i64 v) noexcept : kind(Kind::I64), i(v) {}

    constexpr FormatArg(U64Tag, u64 v) noexcept : kind(Kind::U64), u(v) {}

    constexpr FormatArg(F32Tag, f32 v) noexcept : kind(Kind::F32), f32_val(v) {}

    constexpr FormatArg(F64Tag, f64 v) noexcept : kind(Kind::F64), f64_val(v) {}

    constexpr FormatArg(StrTag, StrView v) noexcept : kind(Kind::Str), s(v) {}

    constexpr FormatArg(PtrTag, const void *v) noexcept : kind(Kind::Ptr), p(v) {}

    constexpr FormatArg(CustomTag, CustomRef v) noexcept : kind(Kind::Custom), custom(v) {}
};

template <class T>
consteval FormatArg::Kind classify_format_arg() noexcept {
    using U = remove_cvref_t<T>;
    if constexpr (HasCustomFormatter<U>) {
        return FormatArg::Kind::Custom;
    } else if constexpr (SameAs<U, bool>) {
        return FormatArg::Kind::Bool;
    } else if constexpr (SameAs<U, char>) {
        return FormatArg::Kind::Char;
    } else if constexpr (Integral<U>) {
        if constexpr (is_signed_v<U>) {
            return FormatArg::Kind::I64;
        } else {
            return FormatArg::Kind::U64;
        }
    } else if constexpr (SameAs<U, f32>) {
        return FormatArg::Kind::F32;
    } else if constexpr (FloatingPoint<U>) {
        return FormatArg::Kind::F64;
    } else if constexpr (SameAs<U, nullptr_t>) {
        return FormatArg::Kind::Ptr;
    } else if constexpr (SameAs<U, const char *> || SameAs<U, char *>) {
        return FormatArg::Kind::Str;
    } else if constexpr (is_bounded_array_v<U> && SameAs<remove_cv_t<remove_extent_t<U>>, char>) {
        return FormatArg::Kind::Str;
    } else if constexpr (SameAs<U, StrView> || SameAs<U, String> || is_convertible_v<const U &, StrView>) {
        return FormatArg::Kind::Str;
    } else if constexpr (SameAs<U, const void *> || SameAs<U, void *>) {
        return FormatArg::Kind::Ptr;
    } else {
        static_assert(always_false_v<U>, "Type is not formattable; specialize loia::Formatter<T>");
        return FormatArg::Kind::Custom;
    }
}

constexpr bool is_align_char(char c) noexcept { return c == '<' || c == '>' || c == '^'; }

constexpr bool is_digit_char(char c) noexcept { return c >= '0' && c <= '9'; }

constexpr bool is_valid_format_type(char c) noexcept {
    switch (c) {
        case 'd':
        case 'x':
        case 'X':
        case 'o':
        case 'b':
        case 'B':
        case 'f':
        case 'F':
        case 'e':
        case 'E':
        case 'g':
        case 'G':
        case 's':
        case 'p':
        case 'c': return true;
        default: return false;
    }
}

constexpr bool parse_format_spec(StrView spec, FormatSpec &out) noexcept {
    out = FormatSpec{};
    const usize n = spec.size();
    usize pos = 0;
    if (n == 0) return true;

    // [fill]align
    if (pos + 1 < n && is_align_char(spec[pos + 1])) {
        if (spec[pos] == '{' || spec[pos] == '}') return false;
        out.fill = spec[pos];
        out.align = spec[pos + 1];
        pos += 2;
    } else if (pos < n && is_align_char(spec[pos])) {
        out.align = spec[pos];
        pos += 1;
    }

    // [sign]
    if (pos < n && (spec[pos] == '+' || spec[pos] == '-' || spec[pos] == ' ')) {
        out.sign = spec[pos];
        pos += 1;
    }

    // [#]
    if (pos < n && spec[pos] == '#') {
        out.alt = true;
        pos += 1;
    }

    // [0]
    if (pos < n && spec[pos] == '0') {
        out.zero_pad = true;
        pos += 1;
    }

    // [width]
    if (pos < n && spec[pos] >= '1' && spec[pos] <= '9') {
        u32 w = 0;
        while (pos < n && is_digit_char(spec[pos])) {
            w = w * 10u + static_cast<u32>(spec[pos] - '0');
            if (w > 65535u) return false;
            pos += 1;
        }
        out.width = static_cast<u16>(w);
    }

    // [.precision]
    if (pos < n && spec[pos] == '.') {
        pos += 1;
        if (pos >= n || !is_digit_char(spec[pos])) return false;
        u32 p = 0;
        while (pos < n && is_digit_char(spec[pos])) {
            p = p * 10u + static_cast<u32>(spec[pos] - '0');
            if (p > 32767u) return false;
            pos += 1;
        }
        out.precision = static_cast<i16>(p);
    }

    // [type]
    if (pos < n) {
        if (!is_valid_format_type(spec[pos])) return false;
        out.type = spec[pos];
        pos += 1;
    }

    return pos == n;
}

constexpr const char *validate_spec_for_kind(const FormatSpec &spec, FormatArg::Kind kind) noexcept {
    switch (kind) {
        case FormatArg::Kind::Custom: return nullptr;
        case FormatArg::Kind::I64:
        case FormatArg::Kind::U64: {
            if (spec.precision >= 0) {
                return "precision is not allowed for integer arguments";
            }
            if (spec.type == 'c') {
                if (spec.sign != '\0' || spec.alt || spec.zero_pad) {
                    return "sign, '#', and '0' are not allowed with 'c' presentation";
                }
                return nullptr;
            }
            switch (spec.type) {
                case '\0':
                case 'd':
                case 'x':
                case 'X':
                case 'o':
                case 'b':
                case 'B': return nullptr;
                default: return "invalid presentation type for integer argument";
            }
        }
        case FormatArg::Kind::F32:
        case FormatArg::Kind::F64: {
            switch (spec.type) {
                case '\0':
                case 'f':
                case 'F':
                case 'e':
                case 'E':
                case 'g':
                case 'G': return nullptr;
                default: return "invalid presentation type for floating-point argument";
            }
        }
        case FormatArg::Kind::Str: {
            if (spec.type != '\0' && spec.type != 's') {
                return "invalid presentation type for string argument";
            }
            if (spec.sign != '\0' || spec.alt || spec.zero_pad) {
                return "sign, '#', and '0' are not allowed for string arguments";
            }
            return nullptr;
        }
        case FormatArg::Kind::Bool: {
            if (spec.type != '\0' && spec.type != 's') {
                return "invalid presentation type for bool argument";
            }
            if (spec.sign != '\0' || spec.alt || spec.zero_pad) {
                return "sign, '#', and '0' are not allowed for bool arguments";
            }
            if (spec.precision >= 0) {
                return "precision is not allowed for bool arguments";
            }
            return nullptr;
        }
        case FormatArg::Kind::Char: {
            if (spec.type != '\0' && spec.type != 'c') {
                return "invalid presentation type for char argument";
            }
            if (spec.sign != '\0' || spec.alt || spec.zero_pad) {
                return "sign, '#', and '0' are not allowed for char arguments";
            }
            if (spec.precision >= 0) {
                return "precision is not allowed for char arguments";
            }
            return nullptr;
        }
        case FormatArg::Kind::Ptr: {
            if (spec.type != '\0' && spec.type != 'p') {
                return "invalid presentation type for pointer argument";
            }
            if (spec.sign != '\0' || spec.alt || spec.zero_pad) {
                return "sign, '#', and '0' are not allowed for pointer arguments";
            }
            if (spec.precision >= 0) {
                return "precision is not allowed for pointer arguments";
            }
            return nullptr;
        }
    }
    return "unknown format argument kind";
}

constexpr const char *validate_format_string_err(StrView fmt, const FormatArg::Kind *kinds, usize arg_count) noexcept {
    const usize n = fmt.size();
    usize i = 0;
    usize placeholders = 0;

    while (i < n) {
        const char c = fmt[i];
        if (c == '{') {
            if (i + 1 < n && fmt[i + 1] == '{') {
                i += 2;
                continue;
            }
            ++i;
            bool has_spec = false;
            usize spec_start = i;
            if (i < n && fmt[i] == ':') {
                has_spec = true;
                ++i;
                spec_start = i;
            } else if (i < n && fmt[i] != '}') {
                return "unexpected characters before ':' or '}' in format string";
            }
            while (i < n && fmt[i] != '}') {
                if (fmt[i] == '{') {
                    return "unescaped '{' inside format spec";
                }
                ++i;
            }
            if (i >= n) {
                return "unmatched '{' in format string";
            }
            if (placeholders >= arg_count) {
                return "format placeholder count exceeds argument count";
            }
            if (has_spec) {
                FormatSpec parsed{};
                if (!parse_format_spec(fmt.substr(spec_start, i - spec_start), parsed)) {
                    return "malformed format specification";
                }
                if (const char *spec_err = validate_spec_for_kind(parsed, kinds[placeholders])) {
                    return spec_err;
                }
            }
            ++placeholders;
            ++i;
        } else if (c == '}') {
            if (i + 1 < n && fmt[i + 1] == '}') {
                i += 2;
                continue;
            }
            return "unmatched '}' in format string";
        } else {
            ++i;
        }
    }

    if (placeholders != arg_count) {
        return "format placeholder count does not match argument count";
    }
    return nullptr;
}

template <class... Args>
consteval bool is_valid_format_string(StrView fmt) noexcept {
    if constexpr (sizeof...(Args) == 0) {
        return validate_format_string_err(fmt, nullptr, 0) == nullptr;
    } else {
        constexpr FormatArg::Kind kinds[sizeof...(Args)] = {classify_format_arg<Args>()...};
        return validate_format_string_err(fmt, kinds, sizeof...(Args)) == nullptr;
    }
}

template <class T>
[[nodiscard]] inline FormatArg make_format_arg(const T &val) noexcept {
    using U = remove_cv_t<T>;
    if constexpr (HasCustomFormatter<U>) {
        return FormatArg::from_custom({
            static_cast<const void *>(loia::addressof(val)),
            [](StrBuf &out, const void *ptr, const FormatSpec &spec) { Formatter<U>::format(out, *static_cast<const U *>(ptr), spec); },
        });
    } else if constexpr (SameAs<U, bool>) {
        return FormatArg::from_bool(val);
    } else if constexpr (SameAs<U, char>) {
        return FormatArg::from_char(val);
    } else if constexpr (Integral<U>) {
        if constexpr (is_signed_v<U>) {
            return FormatArg::from_i64(static_cast<i64>(val));
        } else {
            return FormatArg::from_u64(static_cast<u64>(val));
        }
    } else if constexpr (SameAs<U, f32>) {
        return FormatArg::from_f32(val);
    } else if constexpr (FloatingPoint<U>) {
        return FormatArg::from_f64(static_cast<f64>(val));
    } else if constexpr (SameAs<U, nullptr_t>) {
        return FormatArg::from_ptr(nullptr);
    } else if constexpr (SameAs<U, const char *> || SameAs<U, char *>) {
        return FormatArg::from_str(StrView(val));
    } else if constexpr (is_bounded_array_v<U> && SameAs<remove_cv_t<remove_extent_t<U>>, char>) {
        return FormatArg::from_str(StrView(static_cast<const char *>(val)));
    } else if constexpr (SameAs<U, StrView>) {
        return FormatArg::from_str(val);
    } else if constexpr (SameAs<U, String>) {
        return FormatArg::from_str(val.view());
    } else if constexpr (is_convertible_v<const U &, StrView>) {
        return FormatArg::from_str(static_cast<StrView>(val));
    } else if constexpr (SameAs<U, const void *> || SameAs<U, void *>) {
        return FormatArg::from_ptr(val);
    } else {
        static_assert(always_false_v<U>, "Type is not formattable; specialize loia::Formatter<T>");
        return FormatArg{};
    }
}

void vformat_to(StrBuf &out, StrView fmt, Span<const FormatArg> args);
void vformat_to(String &out, StrView fmt, Span<const FormatArg> args);
[[nodiscard]] Optional<StrView> vformat_to(Span<char> buf, StrView fmt, Span<const FormatArg> args);

} // namespace detail

template <class... Args>
struct FormatString {
    StrView str;

    template <usize N>
    consteval FormatString(const char (&lit)[N]) : str(lit, N > 0 && lit[N - 1] == '\0' ? N - 1 : N) {
        check(str);
    }

    consteval FormatString(StrView sv) : str(sv) { check(str); }

private:
    static consteval void check(StrView sv) {
        if constexpr (sizeof...(Args) == 0) {
            if (const char *err = detail::validate_format_string_err(sv, nullptr, 0)) {
                loia::consteval_fail(err);
            }
        } else {
            constexpr detail::FormatArg::Kind kinds[sizeof...(Args)] = {detail::classify_format_arg<Args>()...};
            if (const char *err = detail::validate_format_string_err(sv, kinds, sizeof...(Args))) {
                loia::consteval_fail(err);
            }
        }
    }
};

template <class... Args>
inline void format_to(StrBuf &out, FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    if constexpr (sizeof...(Args) == 0) {
        detail::vformat_to(out, fmt.str, Span<const detail::FormatArg>());
    } else {
        const detail::FormatArg arg_arr[sizeof...(Args)] = {detail::make_format_arg(args)...};
        detail::vformat_to(out, fmt.str, Span<const detail::FormatArg>(arg_arr, sizeof...(Args)));
    }
}

template <class... Args>
inline void format_to(String &out, FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    if constexpr (sizeof...(Args) == 0) {
        detail::vformat_to(out, fmt.str, Span<const detail::FormatArg>());
    } else {
        const detail::FormatArg arg_arr[sizeof...(Args)] = {detail::make_format_arg(args)...};
        detail::vformat_to(out, fmt.str, Span<const detail::FormatArg>(arg_arr, sizeof...(Args)));
    }
}

template <class... Args>
[[nodiscard]] inline Optional<StrView> format_to(Span<char> buf, FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    if constexpr (sizeof...(Args) == 0) {
        return detail::vformat_to(buf, fmt.str, Span<const detail::FormatArg>());
    } else {
        const detail::FormatArg arg_arr[sizeof...(Args)] = {detail::make_format_arg(args)...};
        return detail::vformat_to(buf, fmt.str, Span<const detail::FormatArg>(arg_arr, sizeof...(Args)));
    }
}

template <class... Args>
[[nodiscard]] inline String format(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8);
    format_to(buf, fmt, args...);
    return buf.take();
}

template <>
struct Formatter<CivilDateTime> {
    static void format(StrBuf &out, const CivilDateTime &date, const FormatSpec &) {
        format_to(out, "{:04}-{:02}-{:02} {:02}:{:02}:{:02}", date.year, date.month, date.day, date.hour, date.minute, date.second);
    }
};

template <>
struct Formatter<SourceLocation> {
    static void format(StrBuf &out, const SourceLocation &loc, const FormatSpec &) {
        if (!loc.valid()) {
            out.append("<unknown>");
            return;
        }
        format_to(out, "{}:{}", StrView(loc.file_name()), loc.line());
        if (loc.column()) format_to(out, ":{}", loc.column());
    }
};

} // namespace loia

export namespace loia::utf8 {

struct Decoded {
    char32_t cp;
    u8 len;
    bool valid;
};

[[nodiscard]] constexpr bool is_scalar(char32_t cp) noexcept { return cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF); }

// An ill-formed maximal subpart consumes 1..3 bytes and yields U+FFFD.
// At or past the end the result is {0, 0, false}.
[[nodiscard]] constexpr Decoded decode_next(StrView s, usize byte_offset = 0) noexcept {
    if (byte_offset >= s.size()) return {};
    const char *p = s.data() + byte_offset;
    const u8 lead = static_cast<u8>(p[0]);
    if (lead < 0x80) return {lead, 1, true};
    if (lead < 0xC2 || lead > 0xF4) return {0xFFFD, 1, false};

    const usize available = s.size() - byte_offset;
    if (available < 2) return {0xFFFD, 1, false};
    const u8 second = static_cast<u8>(p[1]);
    // The exceptional second-byte bounds exclude overlongs, surrogates, and values above U+10FFFF.
    const u8 low = lead == 0xE0 ? 0xA0 : lead == 0xF0 ? 0x90 : 0x80;
    const u8 high = lead == 0xED ? 0x9F : lead == 0xF4 ? 0x8F : 0xBF;
    if (second < low || second > high) return {0xFFFD, 1, false};

    const u8 width = lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
    char32_t cp = ((lead & (0x7Fu >> width)) << 6) | (second & 0x3Fu);
    for (u8 len = 2; len < width; ++len) {
        if (len >= available) return {0xFFFD, len, false};
        const u8 next = static_cast<u8>(p[len]);
        if ((next & 0xC0) != 0x80) return {0xFFFD, len, false};
        cp = (cp << 6) | (next & 0x3F);
    }
    return {cp, width, true};
}

// Decodes the last maximal subpart of the prefix ending at min(end_offset, s.size()).
// An empty prefix yields {0, 0, false}.
[[nodiscard]] Decoded decode_prev(StrView s, usize end_offset) noexcept;

// Returns the starting byte offset of the first ill-formed subpart, or nullopt.
[[nodiscard]] Optional<usize> find_invalid(StrView s) noexcept;
[[nodiscard]] bool is_valid(StrView s) noexcept;

// Writes 1..4 bytes. A non-scalar leaves out untouched and returns zero.
[[nodiscard]] constexpr u8 encode(char32_t cp, char out[4]) noexcept {
    if (!is_scalar(cp)) return 0;
    if (cp <= 0x7F) {
        out[0] = static_cast<char>(cp);
        return 1;
    }
    if (cp <= 0x7FF) {
        out[0] = static_cast<char>(0xC0 | (cp >> 6));
        out[1] = static_cast<char>(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp <= 0xFFFF) {
        out[0] = static_cast<char>(0xE0 | (cp >> 12));
        out[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out[2] = static_cast<char>(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = static_cast<char>(0xF0 | (cp >> 18));
    out[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out[3] = static_cast<char>(0x80 | (cp & 0x3F));
    return 4;
}

// Both sinks append U+FFFD for a non-scalar.
void append(String &out, char32_t cp) noexcept;
void append(StrBuf &out, char32_t cp) noexcept;

[[nodiscard]] String replace_invalid(StrView s) noexcept;
[[nodiscard]] usize codepoint_count(StrView s) noexcept;
// Each maximal ill-formed subpart counts as one codepoint. Out-of-range indices map to s.size().
[[nodiscard]] usize byte_offset_for_codepoint(StrView s, usize cp_index) noexcept;

struct Codepoint {
    char32_t cp;
    usize pos;
    u8 len;
    bool valid;
};

// Borrows the bytes of s for the lifetime of iteration.
class Codepoints {
public:
    class Iterator {
    public:
        using value_type = Codepoint;
        using difference_type = isize;

        constexpr Iterator() noexcept = default;

        [[nodiscard]] constexpr Codepoint operator*() const noexcept { return {decoded_.cp, pos_, decoded_.len, decoded_.valid}; }

        constexpr Iterator &operator++() noexcept {
            pos_ += decoded_.len;
            decoded_ = decode_next(s_, pos_);
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            auto prev = *this;
            ++*this;
            return prev;
        }

        [[nodiscard]] constexpr bool operator==(const Iterator &other) const noexcept {
            return s_.data() == other.s_.data() && pos_ == other.pos_ && s_.size() == other.s_.size();
        }

    private:
        friend class Codepoints;

        constexpr Iterator(StrView s, usize pos) noexcept : s_(s), pos_(pos), decoded_(decode_next(s, pos)) {}

        StrView s_;
        usize pos_ = 0;
        Decoded decoded_{};
    };

    explicit constexpr Codepoints(StrView s) noexcept : s_(s) {}

    [[nodiscard]] constexpr Iterator begin() const noexcept { return Iterator(s_, 0); }

    [[nodiscard]] constexpr Iterator end() const noexcept { return Iterator(s_, s_.size()); }

private:
    StrView s_;
};

[[nodiscard]] constexpr Codepoints codepoints(StrView s) noexcept { return Codepoints(s); }

} // namespace loia::utf8

export namespace loia {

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

// Out-of-line exact decimal parse/format helpers defined in src/charconv.cpp
// (shared with src/fmt.cpp and src/json.cpp via `import loia.text;`).
export namespace loia::detail::charconv {

[[nodiscard]] Expected<f64, ParseNumError> parse_f64_exact_decimal(const char *first, const char *last) noexcept;
[[nodiscard]] Expected<f32, ParseNumError> parse_f32_exact_decimal(const char *first, const char *last) noexcept;

[[nodiscard]] Optional<StrView> write_f64_formatted(Span<char> buf, f64 abs_val, FloatFormat fmt, int precision, bool uppercase,
                                                    bool alternate_form) noexcept;
void append_f64_formatted(StrBuf &out, f64 abs_val, FloatFormat fmt, int precision, bool uppercase, bool alternate_form);

} // namespace loia::detail::charconv
