module loia.text;

import loia.core;
import loia.mem;
import loia.internal.charconv;

namespace loia {

namespace {

struct BoundedSpanSink {
    char *data = nullptr;
    usize cap = 0;
    usize len = 0;
    bool overflow = false;

    void append(StrView sv) noexcept { append(sv.data(), sv.size()); }

    void append(const char *s, usize n) noexcept {
        if (n == 0) return;
        if (!overflow && n <= cap - len) {
            __builtin_memcpy(data + len, s, n);
            len += n;
        } else {
            overflow = true;
        }
    }

    void append_repeated(char ch, usize count) noexcept {
        if (count == 0) return;
        if (!overflow && count <= cap - len) {
            __builtin_memset(data + len, static_cast<unsigned char>(ch), count);
            len += count;
        } else {
            overflow = true;
        }
    }

    void push_back(char ch) noexcept {
        if (!overflow && len < cap) {
            data[len++] = ch;
        } else {
            overflow = true;
        }
    }
};

void emit_custom(StrBuf &out, const detail::FormatArg::CustomRef &custom, const FormatSpec &spec) { custom.fn(out, custom.ptr, spec); }

void emit_custom(BoundedSpanSink &out, const detail::FormatArg::CustomRef &custom, const FormatSpec &spec) {
    if (out.overflow) return;
    StrBuf tmp;
    custom.fn(tmp, custom.ptr, spec);
    out.append(tmp.view());
}

void emit_f64_formatted_body(StrBuf &out, double abs_val, FloatFormat ff, int prec, bool upper, bool alt) {
    detail::charconv::append_f64_formatted(out, abs_val, ff, prec, upper, alt);
}

void emit_f64_formatted_body(BoundedSpanSink &out, double abs_val, FloatFormat ff, int prec, bool upper, bool alt) {
    if (out.overflow) return;
    if (out.len >= out.cap) {
        out.overflow = true;
        return;
    }
    const Optional<StrView> written =
        detail::charconv::write_f64_formatted(Span<char>(out.data + out.len, out.cap - out.len), abs_val, ff, prec, upper, alt);
    if (!written.has_value()) {
        out.overflow = true;
    } else {
        out.len += written->size();
    }
}

template <class Sink>
void emit_aligned(Sink &out, StrView prefix, StrView body, const FormatSpec &spec, bool default_right, bool allow_zero_pad) {
    const usize content_len = prefix.size() + body.size();
    const usize width = static_cast<usize>(spec.width);
    if (width <= content_len) {
        out.append(prefix);
        out.append(body);
        return;
    }

    const usize pad = width - content_len;
    if (spec.align != '\0') {
        if (spec.align == '<') {
            out.append(prefix);
            out.append(body);
            out.append_repeated(spec.fill, pad);
        } else if (spec.align == '>') {
            out.append_repeated(spec.fill, pad);
            out.append(prefix);
            out.append(body);
        } else { // '^'
            const usize left_pad = pad / 2;
            const usize right_pad = pad - left_pad;
            out.append_repeated(spec.fill, left_pad);
            out.append(prefix);
            out.append(body);
            out.append_repeated(spec.fill, right_pad);
        }
        return;
    }

    if (spec.zero_pad && allow_zero_pad) {
        out.append(prefix);
        out.append_repeated('0', pad);
        out.append(body);
        return;
    }

    if (default_right) {
        out.append_repeated(spec.fill, pad);
        out.append(prefix);
        out.append(body);
    } else {
        out.append(prefix);
        out.append(body);
        out.append_repeated(spec.fill, pad);
    }
}

template <unsigned Shift>
char *write_power_of_two(char *end, u64 v, const char *digits) noexcept {
    do {
        *--end = digits[v & ((1u << Shift) - 1)];
        v >>= Shift;
    } while (v != 0);
    return end;
}

char *write_decimal(char *end, u64 v) noexcept {
    while (v >= 100) {
        const usize pair = static_cast<usize>(v % 100) * 2;
        end -= 2;
        __builtin_memcpy(end, detail::charconv::kDigits100 + pair, 2);
        v /= 100;
    }
    if (v < 10) {
        *--end = static_cast<char>('0' + v);
    } else {
        end -= 2;
        __builtin_memcpy(end, detail::charconv::kDigits100 + v * 2, 2);
    }
    return end;
}

template <class Sink>
void format_uint_impl(Sink &out, u64 mag, bool neg, const FormatSpec &spec) {
    u32 radix = 10;
    bool upper = false;
    switch (spec.type) {
        case 'b': radix = 2; break;
        case 'B':
            radix = 2;
            upper = true;
            break;
        case 'o': radix = 8; break;
        case 'x': radix = 16; break;
        case 'X':
            radix = 16;
            upper = true;
            break;
        default: radix = 10; break;
    }

    char prefix_buf[4];
    usize prefix_len = 0;
    if (neg) {
        prefix_buf[prefix_len++] = '-';
    } else if (spec.sign == '+') {
        prefix_buf[prefix_len++] = '+';
    } else if (spec.sign == ' ') {
        prefix_buf[prefix_len++] = ' ';
    }

    if (spec.alt) {
        if (radix == 16) {
            prefix_buf[prefix_len++] = '0';
            prefix_buf[prefix_len++] = upper ? 'X' : 'x';
        } else if (radix == 2) {
            prefix_buf[prefix_len++] = '0';
            prefix_buf[prefix_len++] = upper ? 'B' : 'b';
        } else if (radix == 8 && mag != 0) {
            prefix_buf[prefix_len++] = '0';
        }
    }

    const char *digits_table = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char digits_buf[64];
    char *const end = digits_buf + sizeof(digits_buf);
    char *begin;
    switch (radix) {
        case 16: begin = write_power_of_two<4>(end, mag, digits_table); break;
        case 8: begin = write_power_of_two<3>(end, mag, digits_table); break;
        case 2: begin = write_power_of_two<1>(end, mag, digits_table); break;
        default: begin = write_decimal(end, mag); break;
    }
    emit_aligned(out, StrView(prefix_buf, prefix_len), StrView(begin, static_cast<usize>(end - begin)), spec, true, true);
}

template <class Sink>
void format_i64(Sink &out, i64 val, const FormatSpec &spec) {
    if (spec.type == 'c') {
        const char ch = static_cast<char>(val);
        emit_aligned(out, StrView(), StrView(&ch, 1), spec, false, false);
        return;
    }
    const bool neg = val < 0;
    // Unsigned negation avoids signed overflow UB for INT64_MIN.
    const u64 mag = neg ? (0ULL - static_cast<u64>(val)) : static_cast<u64>(val);
    format_uint_impl(out, mag, neg, spec);
}

template <class Sink>
void format_u64(Sink &out, u64 val, const FormatSpec &spec) {
    if (spec.type == 'c') {
        const char ch = static_cast<char>(val);
        emit_aligned(out, StrView(), StrView(&ch, 1), spec, false, false);
        return;
    }
    format_uint_impl(out, val, false, spec);
}

template <class Sink>
void format_bool(Sink &out, bool val, const FormatSpec &spec) {
    const StrView text = val ? StrView("true") : StrView("false");
    emit_aligned(out, StrView(), text, spec, false, false);
}

template <class Sink>
void format_char(Sink &out, char val, const FormatSpec &spec) {
    emit_aligned(out, StrView(), StrView(&val, 1), spec, false, false);
}

template <class Sink>
void format_str(Sink &out, StrView sv, const FormatSpec &spec) {
    if (spec.precision >= 0 && static_cast<usize>(spec.precision) < sv.size()) {
        sv = sv.substr(0, static_cast<usize>(spec.precision));
    }
    emit_aligned(out, StrView(), sv, spec, false, false);
}

template <class Sink>
void format_ptr(Sink &out, const void *ptr, const FormatSpec &spec) {
    const uptr addr = reinterpret_cast<uptr>(ptr);
    const char *digits_table = "0123456789abcdef";
    char digits_buf[20];
    usize pos = sizeof(digits_buf);
    if (addr == 0) {
        digits_buf[--pos] = '0';
    } else {
        uptr v = addr;
        while (v != 0) {
            digits_buf[--pos] = digits_table[v & 0xFU];
            v >>= 4;
        }
    }
    emit_aligned(out, StrView("0x"), StrView(digits_buf + pos, sizeof(digits_buf) - pos), spec, true, false);
}

template <class Sink>
void emit_shortest_float_body(Sink &out, StrView prefix, StrView raw, const FormatSpec &spec) {
    if (spec.alt && !raw.find('.').has_value()) {
        char alt_buf[kMaxFloatChars + 2];
        const Optional<usize> exp_pos = raw.find('e');
        if (!exp_pos.has_value()) {
            __builtin_memcpy(alt_buf, raw.data(), raw.size());
            alt_buf[raw.size()] = '.';
            emit_aligned(out, prefix, StrView(alt_buf, raw.size() + 1), spec, true, true);
        } else {
            const usize ep = *exp_pos;
            __builtin_memcpy(alt_buf, raw.data(), ep);
            alt_buf[ep] = '.';
            __builtin_memcpy(alt_buf + ep + 1, raw.data() + ep, raw.size() - ep);
            emit_aligned(out, prefix, StrView(alt_buf, raw.size() + 1), spec, true, true);
        }
        return;
    }
    emit_aligned(out, prefix, raw, spec, true, true);
}

template <class Sink>
void format_f64(Sink &out, double val, const FormatSpec &spec) {
    const u64 bits = __builtin_bit_cast(u64, val);
    const bool neg = (bits >> 63) != 0;
    const u32 exp_bits = static_cast<u32>((bits >> 52) & 0x7FFULL);
    const u64 sig_bits = bits & ((u64{1} << 52) - 1ULL);
    const bool upper = spec.type == 'F' || spec.type == 'E' || spec.type == 'G';

    char prefix_buf[2];
    usize prefix_len = 0;
    if (neg) {
        prefix_buf[prefix_len++] = '-';
    } else if (spec.sign == '+') {
        prefix_buf[prefix_len++] = '+';
    } else if (spec.sign == ' ') {
        prefix_buf[prefix_len++] = ' ';
    }
    const StrView prefix(prefix_buf, prefix_len);

    if (exp_bits == 0x7FFu) {
        if (sig_bits != 0) {
            emit_aligned(out, prefix, upper ? StrView("NAN") : StrView("nan"), spec, true, false);
        } else {
            emit_aligned(out, prefix, upper ? StrView("INF") : StrView("inf"), spec, true, false);
        }
        return;
    }

    const double abs_val = __builtin_bit_cast(double, bits & 0x7FFFFFFFFFFFFFFFULL);
    const bool has_float_type =
        spec.type == 'f' || spec.type == 'F' || spec.type == 'e' || spec.type == 'E' || spec.type == 'g' || spec.type == 'G';

    if (!has_float_type && spec.precision < 0) {
        // Shortest round-trip general formatting via Zmij f64.
        char stack_buf[kMaxFloatChars];
        char *end_written = detail::charconv::write_f64_to(stack_buf, abs_val);
        emit_shortest_float_body(out, prefix, StrView(stack_buf, static_cast<usize>(end_written - stack_buf)), spec);
        return;
    }

    FloatFormat ff = FloatFormat::General;
    int prec = 6;
    switch (spec.type) {
        case 'f':
        case 'F':
            ff = FloatFormat::Fixed;
            prec = spec.precision >= 0 ? static_cast<int>(spec.precision) : 6;
            break;
        case 'e':
        case 'E':
            ff = FloatFormat::Scientific;
            prec = spec.precision >= 0 ? static_cast<int>(spec.precision) : 6;
            break;
        default:
            ff = FloatFormat::General;
            prec = spec.precision >= 0 ? (spec.precision == 0 ? 1 : static_cast<int>(spec.precision)) : 6;
            break;
    }

    if (spec.width == 0) {
        out.append(prefix);
        emit_f64_formatted_body(out, abs_val, ff, prec, upper, spec.alt);
        return;
    }

    char stack_buf[128];
    const Optional<StrView> fit =
        detail::charconv::write_f64_formatted(Span<char>(stack_buf, sizeof(stack_buf)), abs_val, ff, prec, upper, spec.alt);
    if (fit.has_value()) {
        emit_aligned(out, prefix, *fit, spec, true, true);
        return;
    }
    StrBuf heap_body;
    detail::charconv::append_f64_formatted(heap_body, abs_val, ff, prec, upper, spec.alt);
    emit_aligned(out, prefix, heap_body.view(), spec, true, true);
}

template <class Sink>
void format_f32(Sink &out, f32 val, const FormatSpec &spec) {
    const bool has_float_type =
        spec.type == 'f' || spec.type == 'F' || spec.type == 'e' || spec.type == 'E' || spec.type == 'g' || spec.type == 'G';
    if (has_float_type || spec.precision >= 0) {
        // Explicit precision/type formats the exact real value; binary32 -> binary64 widening is lossless.
        format_f64(out, static_cast<f64>(val), spec);
        return;
    }

    const u32 bits = __builtin_bit_cast(u32, val);
    const bool neg = (bits >> 31) != 0;
    const u32 exp_bits = (bits >> 23) & 0xFFu;
    const u32 sig_bits = bits & ((u32{1} << 23) - 1u);

    char prefix_buf[2];
    usize prefix_len = 0;
    if (neg) {
        prefix_buf[prefix_len++] = '-';
    } else if (spec.sign == '+') {
        prefix_buf[prefix_len++] = '+';
    } else if (spec.sign == ' ') {
        prefix_buf[prefix_len++] = ' ';
    }
    const StrView prefix(prefix_buf, prefix_len);

    if (exp_bits == 0xFFu) {
        if (sig_bits != 0) {
            emit_aligned(out, prefix, StrView("nan"), spec, true, false);
        } else {
            emit_aligned(out, prefix, StrView("inf"), spec, true, false);
        }
        return;
    }

    // Shortest round-trip binary32 formatting via Zmij f32 (e.g. 0.1f -> "0.1").
    const f32 abs_val = __builtin_bit_cast(f32, bits & 0x7FFFFFFFu);
    char stack_buf[kMaxFloatChars];
    char *end_written = detail::charconv::write_f32_to(stack_buf, abs_val);
    emit_shortest_float_body(out, prefix, StrView(stack_buf, static_cast<usize>(end_written - stack_buf)), spec);
}

template <class Sink>
void format_arg(Sink &out, const detail::FormatArg &arg, const FormatSpec &spec) {
    switch (arg.kind) {
        case detail::FormatArg::Kind::Bool: format_bool(out, arg.b, spec); break;
        case detail::FormatArg::Kind::Char: format_char(out, arg.c, spec); break;
        case detail::FormatArg::Kind::I64: format_i64(out, arg.i, spec); break;
        case detail::FormatArg::Kind::U64: format_u64(out, arg.u, spec); break;
        case detail::FormatArg::Kind::F32: format_f32(out, arg.f32_val, spec); break;
        case detail::FormatArg::Kind::F64: format_f64(out, arg.f64_val, spec); break;
        case detail::FormatArg::Kind::Str: format_str(out, arg.s, spec); break;
        case detail::FormatArg::Kind::Ptr: format_ptr(out, arg.p, spec); break;
        case detail::FormatArg::Kind::Custom: emit_custom(out, arg.custom, spec); break;
    }
}

bool range_aliases_memory(const char *p, usize len, uptr lo, uptr hi) noexcept {
    if (!p) return false;
    const uptr p_lo = reinterpret_cast<uptr>(p);
    if (len == 0) return p_lo >= lo && p_lo < hi;
    const uptr p_hi = p_lo + len;
    return p_lo < hi && p_hi > lo;
}

bool args_alias_string(const String &out, const void *out_obj, StrView fmt, Span<const detail::FormatArg> args) noexcept {
    const uptr lo = reinterpret_cast<uptr>(out.data());
    const uptr hi = lo + out.size() + 1; // NUL-inclusive
    if (range_aliases_memory(fmt.data(), fmt.size(), lo, hi)) return true;
    for (const detail::FormatArg &arg : args) {
        if (arg.kind == detail::FormatArg::Kind::Str) {
            if (range_aliases_memory(arg.s.data(), arg.s.size(), lo, hi)) return true;
        } else if (arg.kind == detail::FormatArg::Kind::Custom) {
            if (arg.custom.ptr == static_cast<const void *>(loia::addressof(out)) || arg.custom.ptr == out_obj) return true;
        }
    }
    return false;
}

bool args_alias_span(Span<char> buf, StrView fmt, Span<const detail::FormatArg> args) noexcept {
    if (buf.empty()) return false;
    const uptr lo = reinterpret_cast<uptr>(buf.data());
    const uptr hi = lo + buf.size();
    if (range_aliases_memory(fmt.data(), fmt.size(), lo, hi)) return true;
    for (const detail::FormatArg &arg : args) {
        if (arg.kind == detail::FormatArg::Kind::Str) {
            if (range_aliases_memory(arg.s.data(), arg.s.size(), lo, hi)) return true;
        } else if (arg.kind == detail::FormatArg::Kind::Custom) {
            // A custom Formatter<T> may indirectly reference bytes inside buf (e.g. a C-string member),
            // so always stage output in a temporary StrBuf before copying into buf.
            return true;
        }
    }
    return false;
}

template <class Sink>
void vformat_to_unaliased(Sink &out, StrView fmt, Span<const detail::FormatArg> args) {
    const usize n = fmt.size();
    usize i = 0;
    usize lit_start = 0;
    usize arg_idx = 0;

    auto flush_literal = [&](usize end) {
        if (end > lit_start) {
            out.append(fmt.substr(lit_start, end - lit_start));
        }
    };

    while (i < n) {
        const char c = fmt[i];
        if (c == '{') {
            if (i + 1 < n && fmt[i + 1] == '{') {
                flush_literal(i + 1);
                i += 2;
                lit_start = i;
                continue;
            }
            flush_literal(i);
            ++i;
            bool has_spec = false;
            usize spec_start = i;
            if (i < n && fmt[i] == ':') {
                has_spec = true;
                ++i;
                spec_start = i;
            }
            while (i < n && fmt[i] != '}') {
                ++i;
            }
            FormatSpec spec{};
            if (has_spec) {
                detail::parse_format_spec(fmt.substr(spec_start, i - spec_start), spec);
            }
            if (arg_idx < args.size()) {
                format_arg(out, args[arg_idx], spec);
                ++arg_idx;
            }
            if (i < n) {
                ++i;
            }
            lit_start = i;
        } else if (c == '}') {
            if (i + 1 < n && fmt[i + 1] == '}') {
                flush_literal(i + 1);
                i += 2;
                lit_start = i;
                continue;
            }
            ++i;
        } else {
            ++i;
        }
    }

    flush_literal(n);
}

} // namespace

namespace detail {

void vformat_to(StrBuf &out, StrView fmt, Span<const FormatArg> args) {
    if (args_alias_string(out.str(), static_cast<const void *>(loia::addressof(out)), fmt, args)) {
        StrBuf tmp;
        tmp.reserve(fmt.size() + args.size() * 8);
        vformat_to_unaliased(tmp, fmt, args);
        out.append(tmp.view());
        return;
    }
    vformat_to_unaliased(out, fmt, args);
}

void vformat_to(String &out, StrView fmt, Span<const FormatArg> args) {
    if (args_alias_string(out, static_cast<const void *>(loia::addressof(out)), fmt, args)) {
        StrBuf tmp;
        tmp.reserve(fmt.size() + args.size() * 8);
        vformat_to_unaliased(tmp, fmt, args);
        out.append(tmp.view());
        return;
    }
    StrBuf buf(loia::move(out));
    auto restore = make_defer([&]() noexcept { out = buf.take(); });
    vformat_to_unaliased(buf, fmt, args);
}

Optional<StrView> vformat_to(Span<char> buf, StrView fmt, Span<const FormatArg> args) {
    if (args_alias_span(buf, fmt, args)) {
        StrBuf tmp;
        tmp.reserve(fmt.size() + args.size() * 8);
        vformat_to_unaliased(tmp, fmt, args);
        if (tmp.size() > buf.size()) return nullopt;
        if (!tmp.empty()) {
            __builtin_memcpy(buf.data(), tmp.str().data(), tmp.size());
        }
        return StrView(buf.data(), tmp.size());
    }
    BoundedSpanSink sink{buf.data(), buf.size()};
    vformat_to_unaliased(sink, fmt, args);
    if (sink.overflow) return nullopt;
    return StrView(buf.data(), sink.len);
}

} // namespace detail

} // namespace loia
