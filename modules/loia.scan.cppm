export module loia.scan;

import loia.core;
import loia.text;

export namespace loia {

template <class T>
concept Scannable = SameAs<T, remove_cv_t<T>> && (CharconvNumber<T> || SameAs<T, bool> || SameAs<T, char> || SameAs<T, StrView>);

enum class ScanErrorCode : u8 { LiteralMismatch, MissingField, InvalidValue, Overflow, Underflow, TrailingInput };

struct ScanError {
    ScanErrorCode code;
    usize offset; // Byte offset in the input, at the start of a failed field.
    usize field;  // Number of fields successfully matched.
};

namespace detail {

// One literal before each field, plus a final literal. Only the consteval
// format parser handles field syntax. The input cursor never reparses it.
struct ScanPart {
    StrView literal;
    char spec = 0;
};

template <Scannable T>
constexpr bool scan_spec_valid(char spec) noexcept {
    if (!spec) return true;
    if constexpr (CharconvInt<T>) return spec == 'd' || spec == 'x' || spec == 'X' || spec == 'o' || spec == 'b';
    if constexpr (CharconvFloat<T>) return spec == 'f' || spec == 'g';
    if constexpr (SameAs<T, StrView>) return spec == 's';
    if constexpr (SameAs<T, char>) return spec == 'c';
    return false;
}

template <Scannable... Ts>
consteval const char *parse_scan_pattern(StrView fmt, ScanPart (&parts)[sizeof...(Ts) + 1]) {
    usize start = 0, field = 0;
    for (usize i = 0; i < fmt.size();) {
        const char c = fmt[i++];
        if (c != '{' && c != '}') continue;
        if (i < fmt.size() && fmt[i] == c) {
            ++i;
            continue;
        }
        if (c == '}') return "unmatched closing brace in scan format";
        if (field == sizeof...(Ts)) return "too many scan fields";
        auto &part = parts[field++];
        part.literal = fmt.slice(start, i - 1);
        if (field > 1 && part.literal.empty()) return "separate adjacent scan fields with a literal or whitespace";
        if (i < fmt.size() && fmt[i] == ':') {
            ++i;
            if (i == fmt.size() || !fmt[i]) return "missing scan specifier";
            part.spec = fmt[i++];
        }
        if (i == fmt.size() || fmt[i++] != '}') return "invalid scan field";
        start = i;
    }
    if (field != sizeof...(Ts)) return "too few scan fields";
    parts[field].literal = fmt.substr(start);
    usize index = 0;
    if (!(scan_spec_valid<Ts>(parts[index++].spec) && ...)) return "scan specifier does not match field type";
    return nullptr;
}

template <Scannable... Ts>
consteval bool is_valid_scan_string(StrView fmt) {
    ScanPart parts[sizeof...(Ts) + 1]{};
    return !parse_scan_pattern<Ts...>(fmt, parts);
}

struct ScanCursor {
    StrView input;
    usize pos = 0;
    usize field = 0;
    ScanErrorCode code = ScanErrorCode::LiteralMismatch;

    bool fail(ScanErrorCode why) noexcept {
        code = why;
        return false;
    }

    bool match(StrView literal) noexcept {
        for (usize i = 0; i < literal.size(); ++i) {
            const char c = literal[i];
            if (is_ascii_space(c)) {
                if (pos == input.size() || !is_ascii_space(input[pos])) return fail(ScanErrorCode::LiteralMismatch);
                while (pos < input.size() && is_ascii_space(input[pos])) ++pos;
                while (i + 1 < literal.size() && is_ascii_space(literal[i + 1])) ++i;
            } else {
                if (pos == input.size() || input[pos] != c) return fail(ScanErrorCode::LiteralMismatch);
                ++pos;
                if (c == '{' || c == '}') ++i; // escaped brace
            }
        }
        return true;
    }

    template <Scannable T>
    bool take(T &out, const ScanPart *parts) noexcept {
        const auto &part = parts[field];
        if (!match(part.literal)) return false;
        if (pos == input.size()) return fail(ScanErrorCode::MissingField);
        const StrView rest = input.substr(pos);
        if constexpr (CharconvNumber<T>) {
            auto parsed = [&] {
                if constexpr (CharconvInt<T>) {
                    const int radix = part.spec == 'b' ? 2 : part.spec == 'o' ? 8 : (part.spec == 'x' || part.spec == 'X') ? 16 : 10;
                    return loia::from_chars_prefix<T>(rest, radix);
                } else {
                    return loia::from_chars_prefix<T>(rest);
                }
            }();
            if (!parsed) {
                switch (parsed.error()) {
                    case ParseNumError::Overflow: return fail(ScanErrorCode::Overflow);
                    case ParseNumError::Underflow: return fail(ScanErrorCode::Underflow);
                    case ParseNumError::Invalid: return fail(ScanErrorCode::InvalidValue);
                }
            }
            out = parsed->value;
            pos = input.size() - parsed->rest.size();
        } else if constexpr (SameAs<T, char>) {
            out = input[pos++];
        } else if constexpr (SameAs<T, bool>) {
            if (rest.starts_with("true"))
                out = true;
            else if (rest.starts_with("false"))
                out = false;
            else
                return fail(ScanErrorCode::InvalidValue);
            pos += out ? 4 : 5;
        } else {
            // Borrow one nonempty word. A following literal can terminate
            // it before whitespace, e.g. the colon in "{}: {}".
            const auto next = parts[field + 1].literal;
            usize n = 0;
            while (n < rest.size() && !is_ascii_space(rest[n])) {
                if (!next.empty() && rest[n] == next[0]) {
                    // A partial separator can be part of the word, as in "a-b->7".
                    auto probe = *this;
                    probe.pos += n;
                    if (probe.match(next)) break;
                }
                ++n;
            }
            if (!n) return fail(ScanErrorCode::MissingField);
            out = rest.substr(0, n);
            pos += n;
        }
        ++field;
        return true;
    }
};

} // namespace detail

template <Scannable... Ts>
class ScanString {
    detail::ScanPart parts_[sizeof...(Ts) + 1]{};

public:
    template <usize N>
    consteval ScanString(const char (&fmt)[N]) : ScanString(StrView(fmt, N && !fmt[N - 1] ? N - 1 : N)) {}

    consteval ScanString(StrView fmt) {
        if (const char *err = detail::parse_scan_pattern<Ts...>(fmt, parts_)) loia::consteval_fail(err);
    }

    [[nodiscard]] constexpr const detail::ScanPart *parts() const noexcept { return parts_; }
};

template <Scannable... Ts>
[[nodiscard]] Expected<Parsed<Tuple<Ts...>>, ScanError> scan_prefix(StrView input, const ScanString<type_identity_t<Ts>...> &fmt) noexcept {
    detail::ScanCursor cursor{input};
    Tuple<Ts...> values{};
    const bool ok = [&]<usize... Is>(IndexSeq<Is...>) {
        return (cursor.take(loia::get<Is>(values), fmt.parts()) && ...);
    }(MakeIndexSeq<sizeof...(Ts)>{});
    if (!ok || !cursor.match(fmt.parts()[sizeof...(Ts)].literal)) return Unexpected(ScanError{cursor.code, cursor.pos, cursor.field});
    return Parsed<Tuple<Ts...>>{values, input.substr(cursor.pos)};
}

template <Scannable... Ts>
[[nodiscard]] Expected<Tuple<Ts...>, ScanError> scan(StrView input, const ScanString<type_identity_t<Ts>...> &fmt) noexcept {
    auto parsed = loia::scan_prefix<Ts...>(input, fmt);
    if (!parsed) return Unexpected(parsed.error());
    if (!parsed->rest.empty())
        return Unexpected(ScanError{ScanErrorCode::TrailingInput, input.size() - parsed->rest.size(), sizeof...(Ts)});
    return parsed->value;
}

} // namespace loia
