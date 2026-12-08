#pragma once

#include "loia/optional.h"
#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

namespace detail {
struct StrBufAccess;
} // namespace detail

struct StrBuf {
    StrBuf() noexcept = default;

    explicit StrBuf(usize cap) noexcept { buf_.reserve(cap); }

    explicit StrBuf(String &&initial) noexcept : buf_(loia::move(initial)) {}

    void append(StrView sv) noexcept { buf_.append(sv); }

    void append(const char *s, usize n) noexcept { buf_.append(s, n); }

    void append(usize, char) = delete;

    void append_repeated(char ch, usize count) noexcept { buf_.append_repeated(ch, count); }

    void push_back(char ch) noexcept { buf_.push_back(ch); }

    [[nodiscard]] StrView view() const noexcept [[clang::lifetimebound]] { return buf_.view(); }

    [[nodiscard]] const String &str() const noexcept [[clang::lifetimebound]] { return buf_; }

    [[nodiscard]] String take() noexcept { return loia::move(buf_); }

    void clear() noexcept { buf_.clear(); }

    void reserve(usize cap) noexcept { buf_.reserve(cap); }

    [[nodiscard]] usize size() const noexcept { return buf_.size(); }

    [[nodiscard]] bool empty() const noexcept { return buf_.empty(); }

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

} // namespace loia
