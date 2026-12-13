module;

#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(__SSE4_2__)
#include <nmmintrin.h>
#elif defined(__SSSE3__)
#include <tmmintrin.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

module loia.json;

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;
import loia.internal.charconv;

namespace loia {

namespace {

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "loia::json SWAR requires little-endian byte order");

using detail::charconv::eisel_lemire_f64;
using detail::charconv::kDigits100;
using detail::charconv::write_f64_to;
using detail::charconv::write_i64_to;
using detail::charconv::write_u64_to;

constexpr bool is_finite_f64(f64 v) noexcept { return ((__builtin_bit_cast(u64, v) >> 52) & 0x7FFULL) != 0x7FFULL; }

constexpr bool is_finite_f32(f32 v) noexcept { return ((__builtin_bit_cast(u32, v) >> 23) & 0xFFu) != 0xFFu; }

constexpr bool is_integral_f64(f64 d) noexcept {
    const u64 bits = __builtin_bit_cast(u64, d);
    const u64 abs_bits = bits & 0x7FFFFFFFFFFFFFFFULL;
    if (abs_bits == 0) return true;
    const u32 exp_bits = static_cast<u32>(abs_bits >> 52);
    if (exp_bits == 0x7FFu) return false;
    if (exp_bits < 1023u) return false;
    if (exp_bits >= 1075u) return true;
    const u32 frac_bits = 1075u - exp_bits;
    return (abs_bits & ((u64{1} << frac_bits) - 1ULL)) == 0;
}

constexpr char kLowerHex[] = "0123456789abcdef";

constexpr i8 kHexTable[256] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  -1, -1, -1, -1, -1, -1,
    -1, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

// Maps the char after '\' to its unescaped byte (0 = not a single-byte escape).
constexpr u8 kSimpleUnescape[256] = {
    0, 0, 0,    0, 0, 0, 0,    0, 0, 0, 0, 0, 0, 0, 0,    0,   0, 0, 0,    0, 0,    0, 0, 0, 0, 0, 0, 0, 0,    0, 0, 0,
    0, 0, '"',  0, 0, 0, 0,    0, 0, 0, 0, 0, 0, 0, 0,    '/', 0, 0, 0,    0, 0,    0, 0, 0, 0, 0, 0, 0, 0,    0, 0, 0,
    0, 0, 0,    0, 0, 0, 0,    0, 0, 0, 0, 0, 0, 0, 0,    0,   0, 0, 0,    0, 0,    0, 0, 0, 0, 0, 0, 0, '\\', 0, 0, 0,
    0, 0, '\b', 0, 0, 0, '\f', 0, 0, 0, 0, 0, 0, 0, '\n', 0,   0, 0, '\r', 0, '\t', 0, 0, 0, 0, 0, 0, 0, 0,    0, 0, 0,
};

// Maps a control/special ASCII byte to its 2-byte escape suffix (0 = emit \u00XX).
constexpr u8 kEscapeSuffix[128] = {
    0, 0, 0,   0, 0, 0, 0, 0, 'b', 't', 'n', 0, 'f', 'r', 0, 0,   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,    0, 0, 0,
    0, 0, '"', 0, 0, 0, 0, 0, 0,   0,   0,   0, 0,   0,   0, '/', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,    0, 0, 0,
    0, 0, 0,   0, 0, 0, 0, 0, 0,   0,   0,   0, 0,   0,   0, 0,   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, '\\', 0, 0, 0,
    0, 0, 0,   0, 0, 0, 0, 0, 0,   0,   0,   0, 0,   0,   0, 0,   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,    0, 0, 0,
};

constexpr u64 kRepeat01 = 0x0101010101010101ULL;
constexpr u64 kRepeat20 = 0x2020202020202020ULL;
constexpr u64 kRepeat80 = 0x8080808080808080ULL;
constexpr u64 kRepeatQuote = 0x2222222222222222ULL;
constexpr u64 kRepeatBackslash = 0x5C5C5C5C5C5C5C5CULL;
constexpr u64 kRepeatSpace = 0x2020202020202020ULL;

inline u64 load_u64_unaligned(const char *p) noexcept {
    u64 w = 0;
    __builtin_memcpy(&w, p, 8);
    return w;
}

inline bool parse_8_digits_swar(const char *p, u64 &out) noexcept {
    u64 val = load_u64_unaligned(p);
    if ((((val & 0xF0F0F0F0F0F0F0F0ULL) | (((val + 0x0606060606060606ULL) & 0xF0F0F0F0F0F0F0F0ULL) >> 4)) != 0x3333333333333333ULL)) {
        return false;
    }
    val = ((val & 0x0F0F0F0F0F0F0F0FULL) * 2561ULL) >> 8;
    val = ((val & 0x00FF00FF00FF00FFULL) * 6553601ULL) >> 16;
    out = ((val & 0x0000FFFF0000FFFFULL) * 42949672960001ULL) >> 32;
    return true;
}

constexpr u64 swar_has_zero(u64 x) noexcept { return (x - kRepeat01) & ~x & kRepeat80; }

constexpr u64 swar_has_byte(u64 w, u64 broadcast) noexcept { return swar_has_zero(w ^ broadcast); }

// Non-zero iff any byte in w is >= 0x80, < 0x20, '"', or '\\'.
// On little-endian, (__builtin_ctzll(mask) >> 3) is the exact index of the first such byte.
constexpr u64 swar_string_stop(u64 w) noexcept {
    const u64 high = w & kRepeat80;
    const u64 ctrl = (w - kRepeat20) & ~w & kRepeat80;
    const u64 quote = swar_has_byte(w, kRepeatQuote);
    const u64 bslash = swar_has_byte(w, kRepeatBackslash);
    return high | ctrl | quote | bslash;
}

constexpr bool is_ws(char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

constexpr bool is_digit(char c) noexcept { return static_cast<u8>(c - '0') < 10u; }

bool eq_i64_f64(i64 i, f64 d) noexcept {
    if (!is_integral_f64(d)) return false;
    if (d < -9223372036854775808.0 || d >= 9223372036854775808.0) return false;
    return static_cast<i64>(d) == i;
}

bool eq_u64_f64(u64 u, f64 d) noexcept {
    if (!is_integral_f64(d)) return false;
    if (d < 0.0 || d >= 18446744073709551616.0) return false;
    return static_cast<u64>(d) == u;
}

bool view_aliases_string(StrView sv, const String &s) noexcept {
    if (!sv.data() || sv.empty()) return false;
    const uptr lo = reinterpret_cast<uptr>(s.data());
    const uptr hi = lo + s.size() + 1;
    const uptr p_lo = reinterpret_cast<uptr>(sv.data());
    const uptr p_hi = p_lo + sv.size();
    return p_lo < hi && p_hi > lo;
}

void append_decimal_u64(StrBuf &out, u64 v) {
    char buf[24];
    char *end = write_u64_to(buf, v);
    out.append(buf, static_cast<usize>(end - buf));
}

usize next_pow2(usize n) noexcept {
    usize p = 1;
    while (p < n) p <<= 1;
    return p;
}

inline usize hash_slot(StrView key, usize mask) noexcept {
    u64 h = key.hash();
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33;
    return static_cast<usize>(h) & mask;
}

template <class Idx>
void dedup_hash_impl(Pair<String, Json> *data, usize &size) {
    constexpr Idx kEmpty = static_cast<Idx>(-1);
    const usize table_size = next_pow2(size) << 1;
    const usize mask = table_size - 1;
    SmallVec<Idx, 64> table = SmallVec<Idx, 64>::filled(table_size, kEmpty);

    usize write = 0;
    for (usize read = 0; read < size; ++read) {
        const StrView k = data[read].first.view();
        usize slot = hash_slot(k, mask);
        for (;;) {
            const Idx idx = table[slot];
            if (idx == kEmpty) {
                if (write != read) {
                    data[write] = loia::move(data[read]);
                }
                table[slot] = static_cast<Idx>(write);
                ++write;
                break;
            }
            if (data[idx].first.view() == k) {
                data[idx].second = loia::move(data[read].second);
                break;
            }
            slot = (slot + 1) & mask;
        }
    }
    if (write < size) {
        loia::destroy_n(data + write, size - write);
        size = write;
    }
}

template <class Idx>
void sort_keys_indexed_impl(Pair<String, Json> *&data, usize &size, usize &cap_and_flags, usize sorted_flag, usize cap_mask) {
    using Entry = Pair<String, Json>;
    SmallVec<Idx, 64> order;
    order.reserve(size);
    for (usize i = 0; i < size; ++i) {
        order.push_back(static_cast<Idx>(i));
    }
    loia::sort(order.begin(), order.end(), [data](Idx a, Idx b) noexcept {
        const int cmp = data[a].first.view().compare(data[b].first.view());
        return cmp != 0 ? (cmp < 0) : (a < b);
    });

    const usize cur_cap = cap_and_flags & cap_mask;
    void *mem = loia::alloc_bytes(cur_cap * sizeof(Entry), alignof(Entry));
    if (!mem) loia::oom_abort();
    Entry *new_data = static_cast<Entry *>(mem);

    usize out_i = 0;
    for (usize i = 0; i < size; ++i) {
        const usize src_i = static_cast<usize>(order[i]);
        if (i + 1 < size && data[src_i].first.view() == data[order[i + 1]].first.view()) {
            loia::destroy_at(data + src_i);
        } else {
            loia::construct_at(new_data + out_i, loia::move(data[src_i]));
            loia::destroy_at(data + src_i);
            ++out_i;
        }
    }
    loia::free_bytes(data, cur_cap * sizeof(Entry), alignof(Entry));
    data = new_data;
    size = out_i;
    cap_and_flags = cur_cap | sorted_flag;
}

bool objects_equal(const JsonObject &oa, const JsonObject &ob, bool order_sensitive) noexcept {
    const usize n = oa.size();
    if (n != ob.size()) return false;
    if (n == 0) return true;

    const auto *oa_data = oa.data();
    const auto *ob_data = ob.data();

    if (order_sensitive || (oa.is_sorted() && ob.is_sorted())) {
        for (usize i = 0; i < n; ++i) {
            if (oa_data[i].first != ob_data[i].first || !json_equal(oa_data[i].second, ob_data[i].second, order_sensitive)) {
                return false;
            }
        }
        return true;
    }

    if (n > 32 && n < 0x7FFFFFFFu) {
        const usize table_size = next_pow2(n) << 1;
        if (u32 *table = loia::alloc_array<u32>(table_size)) {
            auto free_guard = loia::make_defer([table, table_size]() noexcept { loia::free_array(table, table_size); });
            constexpr u32 kEmpty = 0xFFFFFFFFu;
            constexpr u32 kMatchedBit = 0x80000000u;
            const usize mask = table_size - 1;
            loia::mem_set(table, 0xFF, table_size * sizeof(u32));

            bool ob_has_dup = false;
            for (usize i = 0; i < n; ++i) {
                const StrView k = ob_data[i].first.view();
                usize slot = hash_slot(k, mask);
                for (;;) {
                    const u32 cur = table[slot];
                    if (cur == kEmpty) {
                        table[slot] = static_cast<u32>(i);
                        break;
                    }
                    if (ob_data[cur].first.view() == k) {
                        ob_has_dup = true;
                        break;
                    }
                    slot = (slot + 1) & mask;
                }
                if (ob_has_dup) break;
            }

            if (!ob_has_dup) {
                for (usize i = 0; i < n; ++i) {
                    const StrView k = oa_data[i].first.view();
                    usize slot = hash_slot(k, mask);
                    for (;;) {
                        const u32 cur = table[slot];
                        if (cur == kEmpty) return false;
                        const u32 idx = cur & ~kMatchedBit;
                        if (ob_data[idx].first.view() == k) {
                            if ((cur & kMatchedBit) != 0) return false;
                            table[slot] = idx | kMatchedBit;
                            if (!json_equal(oa_data[i].second, ob_data[idx].second, false)) return false;
                            break;
                        }
                        slot = (slot + 1) & mask;
                    }
                }
                return true;
            }
        }
    }

    SmallVec<u8, 64> matched = SmallVec<u8, 64>::filled(n, 0);
    if (ob.is_sorted()) {
        for (usize i = 0; i < n; ++i) {
            const auto it = ob.find(oa_data[i].first.view());
            if (it == ob.end()) return false;
            const usize j = static_cast<usize>(it - ob_data);
            if (matched[j] || !json_equal(oa_data[i].second, it->second, false)) return false;
            matched[j] = 1;
        }
        return true;
    }
    for (usize i = 0; i < n; ++i) {
        const StrView k = oa_data[i].first.view();
        bool found = false;
        for (usize j = 0; j < n; ++j) {
            if (!matched[j] && ob_data[j].first.view() == k && json_equal(oa_data[i].second, ob_data[j].second, false)) {
                matched[j] = 1;
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

} // namespace

bool is_valid_utf8(StrView text) noexcept { return utf8::is_valid(text); }

String repair_utf8(StrView text) noexcept { return utf8::replace_invalid(text); }

// --- Error diagnostics ---

StrView json_error_code_name(JsonErrorCode code) noexcept {
    switch (code) {
        case JsonErrorCode::None: return "None";
        case JsonErrorCode::UnexpectedEof: return "UnexpectedEof";
        case JsonErrorCode::UnexpectedChar: return "UnexpectedChar";
        case JsonErrorCode::TrailingContent: return "TrailingContent";
        case JsonErrorCode::InvalidSyntax: return "InvalidSyntax";
        case JsonErrorCode::InvalidString: return "InvalidString";
        case JsonErrorCode::InvalidEscape: return "InvalidEscape";
        case JsonErrorCode::InvalidSurrogate: return "InvalidSurrogate";
        case JsonErrorCode::InvalidUtf8: return "InvalidUtf8";
        case JsonErrorCode::InvalidNumber: return "InvalidNumber";
        case JsonErrorCode::NumberOutOfRange: return "NumberOutOfRange";
        case JsonErrorCode::DepthExceeded: return "DepthExceeded";
        case JsonErrorCode::ExpectedNull: return "ExpectedNull";
        case JsonErrorCode::ExpectedBool: return "ExpectedBool";
        case JsonErrorCode::ExpectedNumber: return "ExpectedNumber";
        case JsonErrorCode::ExpectedInt: return "ExpectedInt";
        case JsonErrorCode::ExpectedString: return "ExpectedString";
        case JsonErrorCode::ExpectedArray: return "ExpectedArray";
        case JsonErrorCode::ExpectedObject: return "ExpectedObject";
        case JsonErrorCode::MissingKey: return "MissingKey";
        case JsonErrorCode::UnknownKey: return "UnknownKey";
        case JsonErrorCode::DuplicateKey: return "DuplicateKey";
        case JsonErrorCode::ConstraintViolated: return "ConstraintViolated";
    }
    return "Unknown";
}

namespace {

struct JsonOffsetLocation {
    usize line = 1;
    usize col = 1;
    usize line_start = 0;
    usize line_end = 0;
    usize off = 0;
};

JsonOffsetLocation locate_offset(StrView input, usize offset) noexcept {
    const usize off = offset <= input.size() ? offset : input.size();
    usize line = 1;
    usize line_start = 0;
    for (usize i = 0; i < off; ++i) {
        if (input[i] == '\n') {
            ++line;
            line_start = i + 1;
        }
    }
    usize line_end = line_start;
    while (line_end < input.size() && input[line_end] != '\n') {
        ++line_end;
    }
    if (line_end > line_start && input[line_end - 1] == '\r') {
        --line_end;
    }
    return JsonOffsetLocation{line, (off - line_start) + 1, line_start, line_end, off};
}

void append_error_snippet(StrBuf &out, StrView input, const JsonOffsetLocation &loc) {
    const StrView full_line(input.data() + loc.line_start, loc.line_end - loc.line_start);
    const usize caret_raw = (loc.off - loc.line_start <= full_line.size()) ? (loc.off - loc.line_start) : full_line.size();

    constexpr usize kMaxLineDisplay = 160;
    constexpr usize kHalfWindow = 80;
    usize win_start = 0;
    usize win_end = full_line.size();
    bool clipped_left = false;
    bool clipped_right = false;
    if (full_line.size() > kMaxLineDisplay) {
        win_start = caret_raw > kHalfWindow ? (caret_raw - kHalfWindow) : 0;
        win_end = win_start + kMaxLineDisplay;
        if (win_end > full_line.size()) {
            win_end = full_line.size();
            win_start = win_end - kMaxLineDisplay;
        }
        clipped_left = win_start > 0;
        clipped_right = win_end < full_line.size();
    }

    out.push_back('\n');
    if (clipped_left) out.append("...");
    out.append(full_line.substr(win_start, win_end - win_start));
    if (clipped_right) out.append("...");
    out.push_back('\n');

    if (clipped_left) out.append("   ");
    for (usize i = win_start; i < caret_raw; ++i) {
        out.push_back(full_line[i] == '\t' ? '\t' : ' ');
    }
    out.push_back('^');
}

} // namespace

String format_json_error(const JsonError &err, StrView input) noexcept {
    const JsonOffsetLocation loc = locate_offset(input, err.offset);
    const StrView code_name = json_error_code_name(err.code);

    StrBuf out;
    if (err.detail.empty()) {
        format_to(out, "{}:{}: {}", loc.line, loc.col, code_name);
    } else {
        format_to(out, "{}:{}: {}: {}", loc.line, loc.col, code_name, err.detail);
    }
    append_error_snippet(out, input, loc);
    return out.take();
}

void JsonDecodeError::prepend_field(StrView name) noexcept {
    if (name.empty()) return;
    if (path.empty()) {
        path.assign(name);
        return;
    }
    const bool needs_dot = path[0] != '[';
    String next;
    next.reserve(name.size() + (needs_dot ? 1u : 0u) + path.size());
    next.append(name);
    if (needs_dot) next.push_back('.');
    next.append(path.view());
    path = loia::move(next);
}

void JsonDecodeError::prepend_index(usize index) noexcept {
    StrBuf buf;
    buf.push_back('[');
    append_decimal_u64(buf, static_cast<u64>(index));
    buf.push_back(']');
    if (!path.empty()) {
        if (path[0] != '[') buf.push_back('.');
        buf.append(path.view());
    }
    path = buf.take();
}

String format_json_error(const JsonDecodeError &err, StrView input) noexcept {
    const StrView code_name = json_error_code_name(err.code);
    StrBuf out;
    if (!input.empty()) {
        const JsonOffsetLocation loc = locate_offset(input, err.offset);
        format_to(out, "{}:{}: {}", loc.line, loc.col, code_name);
        if (!err.path.empty()) format_to(out, " at {}", err.path.view());
        if (!err.detail.empty()) format_to(out, ": {}", err.detail.view());
        append_error_snippet(out, input, loc);
    } else {
        out.append(code_name);
        if (!err.path.empty()) format_to(out, " at {}", err.path.view());
        if (!err.detail.empty()) format_to(out, ": {}", err.detail.view());
    }
    return out.take();
}

// --- Json DOM ---

Json::Json(const Json &other) noexcept : kind_(other.kind_) {
    switch (other.kind_) {
        case JsonKind::Null: break;
        case JsonKind::Bool: storage_.b = other.storage_.b; break;
        case JsonKind::Int: storage_.i = other.storage_.i; break;
        case JsonKind::Uint: storage_.u = other.storage_.u; break;
        case JsonKind::Double: storage_.d = other.storage_.d; break;
        case JsonKind::String: loia::construct_at(&storage_.s, other.storage_.s); break;
        case JsonKind::Array: loia::construct_at(&storage_.arr, other.storage_.arr); break;
        case JsonKind::Object: loia::construct_at(&storage_.obj, other.storage_.obj); break;
    }
}

void Json::move_init_from(Json &&other) noexcept {
    kind_ = other.kind_;
    switch (other.kind_) {
        case JsonKind::Null: break;
        case JsonKind::Bool: storage_.b = other.storage_.b; break;
        case JsonKind::Int: storage_.i = other.storage_.i; break;
        case JsonKind::Uint: storage_.u = other.storage_.u; break;
        case JsonKind::Double: storage_.d = other.storage_.d; break;
        case JsonKind::String:
            loia::construct_at(&storage_.s, loia::move(other.storage_.s));
            loia::destroy_at(&other.storage_.s);
            break;
        case JsonKind::Array:
            loia::construct_at(&storage_.arr, loia::move(other.storage_.arr));
            loia::destroy_at(&other.storage_.arr);
            break;
        case JsonKind::Object:
            loia::construct_at(&storage_.obj, loia::move(other.storage_.obj));
            loia::destroy_at(&other.storage_.obj);
            break;
    }
    other.kind_ = JsonKind::Null;
}

Json::Json(Json &&other) noexcept { move_init_from(loia::move(other)); }

void Json::destroy() noexcept {
    switch (kind_) {
        case JsonKind::String: loia::destroy_at(&storage_.s); break;
        case JsonKind::Array: loia::destroy_at(&storage_.arr); break;
        case JsonKind::Object: loia::destroy_at(&storage_.obj); break;
        case JsonKind::Null:
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: break;
    }
    kind_ = JsonKind::Null;
}

void Json::swap(Json &other) noexcept {
    if (this == &other) return;
    Json tmp(loia::move(*this));
    move_init_from(loia::move(other));
    other.move_init_from(loia::move(tmp));
}

Json *Json::find(StrView key) noexcept {
    if (kind_ != JsonKind::Object) return nullptr;
    return storage_.obj.find_value(key);
}

const Json *Json::find(StrView key) const noexcept {
    if (kind_ != JsonKind::Object) return nullptr;
    return storage_.obj.find_value(key);
}

usize Json::size() const noexcept {
    switch (kind_) {
        case JsonKind::String: return storage_.s.size();
        case JsonKind::Array: return storage_.arr.size();
        case JsonKind::Object: return storage_.obj.size();
        case JsonKind::Null:
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: return 0;
    }
    return 0;
}

bool Json::empty() const noexcept {
    switch (kind_) {
        case JsonKind::Null: return true;
        case JsonKind::String: return storage_.s.empty();
        case JsonKind::Array: return storage_.arr.empty();
        case JsonKind::Object: return storage_.obj.empty();
        case JsonKind::Bool:
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: return false;
    }
    return true;
}

// --- JsonArray ---

JsonArray::JsonArray(const JsonArray &other) noexcept {
    const usize n = other.size_;
    if (n == 0) return;
    void *mem = loia::alloc_bytes(n * sizeof(Json), alignof(Json));
    if (!mem) loia::oom_abort();
    Json *dst = static_cast<Json *>(mem);
    usize constructed = 0;
    auto guard = loia::make_defer([dst, n, &constructed]() noexcept {
        loia::destroy_n(dst, constructed);
        loia::free_bytes(dst, n * sizeof(Json), alignof(Json));
    });
    for (; constructed < n; ++constructed) {
        loia::construct_at(dst + constructed, other.data_[constructed]);
    }
    guard.dismiss();
    data_ = dst;
    size_ = n;
    cap_ = n;
}

void JsonArray::destroy_nonempty() noexcept {
    loia::destroy_n(data_, size_);
    loia::free_bytes(data_, cap_ * sizeof(Json), alignof(Json));
}

void JsonArray::clear() noexcept {
    if (size_ > 0) {
        loia::destroy_n(data_, size_);
        size_ = 0;
    }
}

usize JsonArray::grow_capacity(usize min_cap) const noexcept {
    constexpr usize kMax = max_size();
    if (min_cap > kMax) return 0;
    if (cap_ == 0) {
        constexpr usize kInit = 4;
        const usize c = min_cap > kInit ? min_cap : kInit;
        return c > kMax ? kMax : c;
    }
    const usize half = cap_ >> 1;
    usize grown = (half > kMax - cap_) ? kMax : (cap_ + half);
    if (grown < min_cap) grown = min_cap;
    return grown;
}

void JsonArray::reallocate_to(usize new_cap) noexcept {
    if (new_cap == 0 || new_cap > max_size()) loia::oom_abort();
    void *mem = loia::alloc_bytes(new_cap * sizeof(Json), alignof(Json));
    if (!mem) loia::oom_abort();
    Json *new_data = static_cast<Json *>(mem);
    for (usize i = 0; i < size_; ++i) {
        loia::construct_at(new_data + i, loia::move(data_[i]));
        loia::destroy_at(data_ + i);
    }
    if (data_) {
        loia::free_bytes(data_, cap_ * sizeof(Json), alignof(Json));
    }
    data_ = new_data;
    cap_ = new_cap;
}

void JsonArray::reserve(usize n) noexcept {
    if (n <= cap_) return;
    reallocate_to(grow_capacity(n));
}

void JsonArray::push_back(const Json &value) noexcept { loia::ignore = emplace_back(value); }

void JsonArray::push_back(Json &&value) noexcept { loia::ignore = emplace_back(loia::move(value)); }

void JsonArray::pop_back() noexcept {
    detail::debug_assert(size_ > 0);
    --size_;
    loia::destroy_at(data_ + size_);
}

bool operator==(const JsonArray &lhs, const JsonArray &rhs) noexcept {
    if (lhs.size() != rhs.size()) return false;
    for (usize i = 0; i < lhs.size(); ++i) {
        if (!json_equal(lhs[i], rhs[i], false)) return false;
    }
    return true;
}

// --- JsonObject ---

JsonObject::JsonObject(const JsonObject &other) noexcept : cap_and_flags_(other.cap_and_flags_ & kSortedFlag) {
    const usize n = other.size_;
    if (n == 0) return;
    void *mem = loia::alloc_bytes(n * sizeof(value_type), alignof(value_type));
    if (!mem) loia::oom_abort();
    value_type *dst = static_cast<value_type *>(mem);
    usize constructed = 0;
    auto guard = loia::make_defer([dst, n, &constructed]() noexcept {
        loia::destroy_n(dst, constructed);
        loia::free_bytes(dst, n * sizeof(value_type), alignof(value_type));
    });
    for (; constructed < n; ++constructed) {
        loia::construct_at(dst + constructed, other.data_[constructed]);
    }
    guard.dismiss();
    data_ = dst;
    size_ = n;
    cap_and_flags_ = n | (other.cap_and_flags_ & kSortedFlag);
}

void JsonObject::destroy_nonempty() noexcept {
    loia::destroy_n(data_, size_);
    loia::free_bytes(data_, capacity() * sizeof(value_type), alignof(value_type));
}

void JsonObject::clear() noexcept {
    if (size_ > 0) {
        loia::destroy_n(data_, size_);
        size_ = 0;
    }
}

usize JsonObject::grow_capacity(usize min_cap) const noexcept {
    constexpr usize kMax = max_size();
    if (min_cap > kMax) return 0;
    const usize cur = capacity();
    if (cur == 0) {
        constexpr usize kInit = 4;
        const usize c = min_cap > kInit ? min_cap : kInit;
        return c > kMax ? kMax : c;
    }
    const usize half = cur >> 1;
    usize grown = (half > kMax - cur) ? kMax : (cur + half);
    if (grown < min_cap) grown = min_cap;
    return grown;
}

void JsonObject::reallocate_to(usize new_cap) noexcept {
    if (new_cap == 0 || new_cap > max_size()) loia::oom_abort();
    const usize cur_cap = capacity();
    void *mem = loia::alloc_bytes(new_cap * sizeof(value_type), alignof(value_type));
    if (!mem) loia::oom_abort();
    value_type *new_data = static_cast<value_type *>(mem);
    for (usize i = 0; i < size_; ++i) {
        loia::construct_at(new_data + i, loia::move(data_[i]));
        loia::destroy_at(data_ + i);
    }
    if (data_) {
        loia::free_bytes(data_, cur_cap * sizeof(value_type), alignof(value_type));
    }
    data_ = new_data;
    cap_and_flags_ = (cap_and_flags_ & kSortedFlag) | new_cap;
}

void JsonObject::reserve(usize n) noexcept {
    if (n <= capacity()) return;
    reallocate_to(grow_capacity(n));
}

JsonObject::value_type *JsonObject::insert_at(usize idx, String key, Json value) noexcept {
    if (size_ == capacity()) {
        reallocate_to(grow_capacity(size_ + 1));
    }
    for (usize i = size_; i > idx; --i) {
        loia::construct_at(data_ + i, loia::move(data_[i - 1]));
        loia::destroy_at(data_ + i - 1);
    }
    value_type *slot = loia::construct_at(data_ + idx, value_type{loia::move(key), loia::move(value)});
    ++size_;
    return slot;
}

JsonObject::iterator JsonObject::find(StrView key) noexcept {
    if (is_sorted()) {
        iterator it =
            loia::lower_bound(begin(), end(), key, [](const value_type &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != end() && it->first.view() == key) return it;
        return end();
    }
    for (usize i = 0; i < size_; ++i) {
        if (data_[i].first.view() == key) return data_ + i;
    }
    return end();
}

JsonObject::const_iterator JsonObject::find(StrView key) const noexcept {
    if (is_sorted()) {
        const_iterator it =
            loia::lower_bound(begin(), end(), key, [](const value_type &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != end() && it->first.view() == key) return it;
        return end();
    }
    for (usize i = 0; i < size_; ++i) {
        if (data_[i].first.view() == key) return data_ + i;
    }
    return end();
}

Json &JsonObject::operator[](StrView key) noexcept {
    if (is_sorted()) {
        iterator it =
            loia::lower_bound(begin(), end(), key, [](const value_type &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != end() && it->first.view() == key) return it->second;
        const usize idx = static_cast<usize>(it - data_);
        // Copy key before possible reallocation (key may alias a string inside *this).
        String owned_key(key);
        return insert_at(idx, loia::move(owned_key), Json{})->second;
    }
    for (usize i = 0; i < size_; ++i) {
        if (data_[i].first.view() == key) return data_[i].second;
    }
    String owned_key(key);
    return insert_at(size_, loia::move(owned_key), Json{})->second;
}

Json &JsonObject::insert_or_assign(StrView key, Json value) noexcept {
    if (is_sorted()) {
        iterator it =
            loia::lower_bound(begin(), end(), key, [](const value_type &entry, StrView k) noexcept { return entry.first.view() < k; });
        if (it != end() && it->first.view() == key) {
            it->second = loia::move(value);
            return it->second;
        }
        const usize idx = static_cast<usize>(it - data_);
        String owned_key(key);
        return insert_at(idx, loia::move(owned_key), loia::move(value))->second;
    }
    for (usize i = 0; i < size_; ++i) {
        if (data_[i].first.view() == key) {
            data_[i].second = loia::move(value);
            return data_[i].second;
        }
    }
    String owned_key(key);
    return insert_at(size_, loia::move(owned_key), loia::move(value))->second;
}

bool JsonObject::erase(StrView key) noexcept {
    iterator it = find(key);
    if (it == end()) return false;
    const usize idx = static_cast<usize>(it - data_);
    loia::destroy_at(data_ + idx);
    for (usize i = idx + 1; i < size_; ++i) {
        loia::construct_at(data_ + i - 1, loia::move(data_[i]));
        loia::destroy_at(data_ + i);
    }
    --size_;
    return true;
}

void JsonObject::push_back(String key, Json value) noexcept {
    if (size_ == capacity()) {
        reallocate_to(grow_capacity(size_ + 1));
    }
    loia::construct_at(data_ + size_, value_type{loia::move(key), loia::move(value)});
    ++size_;
    cap_and_flags_ &= kCapMask;
}

void JsonObject::deduplicate() noexcept {
    if (size_ <= 1 || is_sorted()) return;
    if (size_ <= 16) {
        usize write = 0;
        for (usize read = 0; read < size_; ++read) {
            const StrView k = data_[read].first.view();
            usize existing = write;
            for (usize j = 0; j < write; ++j) {
                if (data_[j].first.view() == k) {
                    existing = j;
                    break;
                }
            }
            if (existing < write) {
                data_[existing].second = loia::move(data_[read].second);
            } else {
                if (write != read) {
                    data_[write] = loia::move(data_[read]);
                }
                ++write;
            }
        }
        if (write < size_) {
            loia::destroy_n(data_ + write, size_ - write);
            size_ = write;
        }
        return;
    }
    if (size_ < 0xFFFFFFFFu) {
        dedup_hash_impl<u32>(data_, size_);
    } else {
        dedup_hash_impl<usize>(data_, size_);
    }
}

void JsonObject::sort_keys() noexcept {
    if (size_ <= 1) {
        cap_and_flags_ |= kSortedFlag;
        return;
    }
    // Single-pass fast path: already strictly sorted and unique needs zero work and zero allocation.
    bool strictly_sorted = true;
    for (usize i = 1; i < size_; ++i) {
        if (!(data_[i - 1].first.view() < data_[i].first.view())) {
            strictly_sorted = false;
            break;
        }
    }
    if (strictly_sorted) {
        cap_and_flags_ |= kSortedFlag;
        return;
    }

    if (size_ <= 16) {
        loia::insertion_sort(data_, data_ + size_,
                             [](const value_type &a, const value_type &b) noexcept { return a.first.view() < b.first.view(); });
        usize write = 0;
        for (usize read = 0; read < size_; ++read) {
            if (read + 1 < size_ && data_[read].first == data_[read + 1].first) {
                continue;
            }
            if (write != read) {
                data_[write] = loia::move(data_[read]);
            }
            ++write;
        }
        if (write < size_) {
            loia::destroy_n(data_ + write, size_ - write);
            size_ = write;
        }
        cap_and_flags_ |= kSortedFlag;
        return;
    }

    if (size_ <= 0xFFFFFFFFu) {
        sort_keys_indexed_impl<u32>(data_, size_, cap_and_flags_, kSortedFlag, kCapMask);
    } else {
        sort_keys_indexed_impl<usize>(data_, size_, cap_and_flags_, kSortedFlag, kCapMask);
    }
}

bool operator==(const JsonObject &lhs, const JsonObject &rhs) noexcept { return objects_equal(lhs, rhs, false); }

bool json_equal(const Json &a, const Json &b, bool order_sensitive_objects) noexcept {
    if (a.is_number() && b.is_number()) {
        const JsonKind ka = a.kind_;
        const JsonKind kb = b.kind_;
        if (ka == kb) {
            if (ka == JsonKind::Int) return a.storage_.i == b.storage_.i;
            if (ka == JsonKind::Uint) return a.storage_.u == b.storage_.u;
            return a.storage_.d == b.storage_.d;
        }
        if (ka == JsonKind::Int && kb == JsonKind::Uint) {
            const i64 iv = a.storage_.i;
            return iv >= 0 && static_cast<u64>(iv) == b.storage_.u;
        }
        if (ka == JsonKind::Uint && kb == JsonKind::Int) {
            const i64 iv = b.storage_.i;
            return iv >= 0 && static_cast<u64>(iv) == a.storage_.u;
        }
        if (ka == JsonKind::Int && kb == JsonKind::Double) return eq_i64_f64(a.storage_.i, b.storage_.d);
        if (ka == JsonKind::Double && kb == JsonKind::Int) return eq_i64_f64(b.storage_.i, a.storage_.d);
        if (ka == JsonKind::Uint && kb == JsonKind::Double) return eq_u64_f64(a.storage_.u, b.storage_.d);
        return eq_u64_f64(b.storage_.u, a.storage_.d);
    }
    if (a.kind_ != b.kind_) return false;
    switch (a.kind_) {
        case JsonKind::Null: return true;
        case JsonKind::Bool: return a.storage_.b == b.storage_.b;
        case JsonKind::String: return a.storage_.s.view() == b.storage_.s.view();
        case JsonKind::Array: {
            const JsonArray &aa = a.storage_.arr;
            const JsonArray &ba = b.storage_.arr;
            if (aa.size() != ba.size()) return false;
            for (usize i = 0; i < aa.size(); ++i) {
                if (!json_equal(aa[i], ba[i], order_sensitive_objects)) return false;
            }
            return true;
        }
        case JsonKind::Object: return objects_equal(a.storage_.obj, b.storage_.obj, order_sensitive_objects);
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double: loia::unreachable();
    }
    return false;
}

// --- Bounded interior-window parsing helpers ---

namespace {

struct ByteLut {
    u8 t[256]{};

    constexpr u8 operator[](u8 i) const noexcept { return t[i]; }
};

// Matches scan_number_fast's exact non-continuing-number boundary rule (',', ']', '}', or <= 0x20).
constexpr ByteLut kNumFastDelim = []() consteval {
    ByteLut lut{};
    for (usize i = 0; i <= 0x20u; ++i) lut.t[i] = 1;
    lut.t[static_cast<u8>(',')] = 1;
    lut.t[static_cast<u8>(']')] = 1;
    lut.t[static_cast<u8>('}')] = 1;
    return lut;
}();

// Valid first byte immediately following ',' in an array (non-ws, not ']', not ',').
constexpr ByteLut kValidAfterArrayComma = []() consteval {
    ByteLut lut{};
    for (usize i = 0x21u; i < 256u; ++i) lut.t[i] = 1;
    lut.t[static_cast<u8>(',')] = 0;
    lut.t[static_cast<u8>(']')] = 0;
    return lut;
}();

constexpr u64 kPow10U64[16] = {
    1ULL,
    10ULL,
    100ULL,
    1000ULL,
    10000ULL,
    100000ULL,
    1000000ULL,
    10000000ULL,
    100000000ULL,
    1000000000ULL,
    10000000000ULL,
    100000000000ULL,
    1000000000000ULL,
    10000000000000ULL,
    100000000000000ULL,
    1000000000000000ULL,
};

inline u32 load_u32_unaligned(const char *p) noexcept {
    u32 w = 0;
    __builtin_memcpy(&w, p, 4);
    return w;
}

// Inline bounded equality check over [a, a+len) and [b, b+len) without calling CRT memcmp for short wire keys.
[[gnu::always_inline]] inline bool eq_bytes_fast(const char *a, const char *b, usize len) noexcept {
    if (len <= 16) [[likely]] {
        if (len >= 8) {
            return (load_u64_unaligned(a) == load_u64_unaligned(b)) && (load_u64_unaligned(a + len - 8) == load_u64_unaligned(b + len - 8));
        }
        if (len >= 4) {
            return (load_u32_unaligned(a) == load_u32_unaligned(b)) && (load_u32_unaligned(a + len - 4) == load_u32_unaligned(b + len - 4));
        }
        for (usize i = 0; i < len; ++i) {
            if (a[i] != b[i]) return false;
        }
        return true;
    }
    return __builtin_memcmp(a, b, len) == 0;
}

#if !defined(__SSE2__)
// Converts ASCII '0'..'9' bytes to 0..9 via XOR 0x30.
constexpr u64 swar_digit_xor(u64 w) noexcept { return w ^ 0x3030303030303030ULL; }

// Zero iff all 8 bytes of d = swar_digit_xor(w) are 0..9; otherwise (ctzll(mask) >> 3) is the exact
// index of the first non-digit. Carry-free through all leading digits (0x00..0x09 + 0x06 <= 0x0F).
constexpr u64 swar_nondigit_mask_from_d(u64 d) noexcept { return (d | (d + 0x0606060606060606ULL)) & 0xF0F0F0F0F0F0F0F0ULL; }

// Parses the lowest n digits (1 <= n <= 8) of d = swar_digit_xor(w) where bytes [0..n-1] are in 0..9.
[[gnu::always_inline]] inline u64 parse_n_digits_from_d(u64 d, u32 n) noexcept {
    u64 val = d << ((8u - n) * 8u);
    val = (val * 2561ULL) >> 8;
    val = ((val & 0x00FF00FF00FF00FFULL) * 6553601ULL) >> 16;
    return ((val & 0x0000FFFF0000FFFFULL) * 42949672960001ULL) >> 32;
}
#endif

[[gnu::noinline]] const char *skip_ws_ptr_slow(const char *p, const char *end) noexcept {
    if (p >= end || !is_ws(*p)) return p;
    ++p;
#if defined(__AVX2__)
    if (end - p >= 32 && static_cast<u8>(*p) <= 0x20u) {
        // Low nibbles of {' ', '\t', '\n', '\r'} = {0x0, 0x9, 0xA, 0xD} are unique; 0x00 maps to ' ' != 0x00,
        // and bytes >= 0x80 shuffle to 0x00 != byte, so v == pshufb(lut, v) is exact for all 256 byte values.
        const __m256i v_lut = _mm256_setr_epi8(' ', 0, 0, 0, 0, 0, 0, 0, 0, '\t', '\n', 0, 0, '\r', 0, 0, ' ', 0, 0, 0, 0, 0, 0, 0, 0, '\t',
                                               '\n', 0, 0, '\r', 0, 0);
        // Keep ctz outside the loop so LLVM does not fold p += 32 into a loop-carried tzcnt dependency.
        u32 hit = 0;
        while (end - p >= 32) {
            const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p));
            const __m256i ws = _mm256_cmpeq_epi8(v, _mm256_shuffle_epi8(v_lut, v));
            const u32 not_ws = ~static_cast<u32>(_mm256_movemask_epi8(ws));
            if (not_ws != 0u) {
                hit = not_ws;
                break;
            }
            p += 32;
        }
        if (hit != 0u) return p + static_cast<usize>(__builtin_ctz(hit));
    }
#endif
#if defined(__SSSE3__)
    if (end - p >= 16 && static_cast<u8>(*p) <= 0x20u) {
        const __m128i v_lut = _mm_setr_epi8(' ', 0, 0, 0, 0, 0, 0, 0, 0, '\t', '\n', 0, 0, '\r', 0, 0);
        unsigned hit = 0;
        while (end - p >= 16) {
            const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p));
            const __m128i ws = _mm_cmpeq_epi8(v, _mm_shuffle_epi8(v_lut, v));
            const unsigned not_ws = static_cast<unsigned>(~_mm_movemask_epi8(ws)) & 0xFFFFu;
            if (not_ws != 0u) {
                hit = not_ws;
                break;
            }
            p += 16;
        }
        if (hit != 0u) return p + static_cast<usize>(__builtin_ctz(hit));
    }
#elif defined(__SSE2__)
    if (end - p >= 16 && static_cast<u8>(*p) <= 0x20u) {
        const __m128i v_sp = _mm_set1_epi8(' ');
        const __m128i v_tb = _mm_set1_epi8('\t');
        const __m128i v_nl = _mm_set1_epi8('\n');
        const __m128i v_cr = _mm_set1_epi8('\r');
        unsigned hit = 0;
        while (end - p >= 16) {
            const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p));
            const __m128i ws = _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi8(v, v_sp), _mm_cmpeq_epi8(v, v_nl)),
                                            _mm_or_si128(_mm_cmpeq_epi8(v, v_tb), _mm_cmpeq_epi8(v, v_cr)));
            const unsigned not_ws = static_cast<unsigned>(~_mm_movemask_epi8(ws)) & 0xFFFFu;
            if (not_ws != 0u) {
                hit = not_ws;
                break;
            }
            p += 16;
        }
        if (hit != 0u) return p + static_cast<usize>(__builtin_ctz(hit));
    }
#elif defined(__aarch64__)
    if (end - p >= 16 && static_cast<u8>(*p) <= 0x20u) {
        const uint8x16_t v_sp = vdupq_n_u8(' ');
        const uint8x16_t v_tb = vdupq_n_u8('\t');
        const uint8x16_t v_nl = vdupq_n_u8('\n');
        const uint8x16_t v_cr = vdupq_n_u8('\r');
        while (end - p >= 16) {
            const uint8x16_t v = vld1q_u8(reinterpret_cast<const u8 *>(p));
            const uint8x16_t ws = vorrq_u8(vorrq_u8(vceqq_u8(v, v_sp), vceqq_u8(v, v_nl)), vorrq_u8(vceqq_u8(v, v_tb), vceqq_u8(v, v_cr)));
            if (vminvq_u8(ws) == 0) break;
            p += 16;
        }
    }
#endif
    while (p < end) {
        if (static_cast<u8>(*p) > 0x20u) break;
        if (end - p >= 8 && load_u64_unaligned(p) == kRepeatSpace) {
            p += 8;
            continue;
        }
        if (!is_ws(*p)) break;
        ++p;
    }
    return p;
}

inline void skip_ws_ptr(const char *&cur, const char *end) noexcept {
    if (cur < end && static_cast<u8>(*cur) <= 0x20u) [[unlikely]] {
        if (*cur == ' ') {
            ++cur;
            if (cur >= end || static_cast<u8>(*cur) > 0x20u) return;
        }
        cur = skip_ws_ptr_slow(cur, end);
    }
}

struct SsoStringScan {
    u64 w0;
    u64 w1;
    usize len; // 0..15 on unescaped ASCII hit, 16 on fallback
};

// Precondition: end - cur >= 17 and *cur == '"'. Reads at most cur[1..16].
[[gnu::always_inline]] inline SsoStringScan scan_sso_string_interior(const char *cur) noexcept {
    const char *const content = cur + 1;
    const u64 w0 = load_u64_unaligned(content);
    const u64 s0 = swar_string_stop(w0);
    if (s0 != 0) {
        const usize len = static_cast<usize>(__builtin_ctzll(s0)) >> 3;
        if (content[len] == '"') [[likely]] {
            return SsoStringScan{w0, 0, len};
        }
        return SsoStringScan{0, 0, 16};
    }
    const u64 w1 = load_u64_unaligned(content + 8);
    const u64 s1 = swar_string_stop(w1);
    if (s1 != 0) {
        const usize len1 = static_cast<usize>(__builtin_ctzll(s1)) >> 3;
        if (content[8 + len1] == '"') [[likely]] {
            return SsoStringScan{w0, w1, 8 + len1};
        }
    }
    return SsoStringScan{0, 0, 16};
}

// Precondition: end - cur >= 17 and *cur == '"'. Reads at most cur[1..16].
// Returns unescaped ASCII byte length in [0, 15], or 16 on fallback (>= 16B, escape, control char, or non-ASCII).
[[gnu::always_inline]] inline usize scan_short_string_len_interior(const char *cur) noexcept {
    const char *const content = cur + 1;
#if defined(__SSE2__)
    // Single 16B load + volatile XMM regs keeps Win64/SysV view fast paths completely frameless (zero GPR pushes/spills)
    // and avoids the 8B/16B branch misprediction on mixed-length keys.
    const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(content));
    const __m128i m = _mm_or_si128(_mm_cmplt_epi8(v, _mm_set1_epi8(0x20)),
                                   _mm_or_si128(_mm_cmpeq_epi8(v, _mm_set1_epi8('"')), _mm_cmpeq_epi8(v, _mm_set1_epi8('\\'))));
    const unsigned mask = static_cast<unsigned>(_mm_movemask_epi8(m));
    if (mask != 0u) [[likely]] {
        const usize len = static_cast<usize>(__builtin_ctz(mask));
        if (content[len] == '"') [[likely]] {
            return len;
        }
    }
    return 16;
#else
    const u64 s0 = swar_string_stop(load_u64_unaligned(content));
    if (s0 != 0) {
        const usize len = static_cast<usize>(__builtin_ctzll(s0)) >> 3;
        if (content[len] == '"') [[likely]] {
            return len;
        }
        return 16;
    }
    const u64 s1 = swar_string_stop(load_u64_unaligned(content + 8));
    if (s1 != 0) {
        const usize len1 = static_cast<usize>(__builtin_ctzll(s1)) >> 3;
        if (content[8 + len1] == '"') [[likely]] {
            return 8 + len1;
        }
    }
    return 16;
#endif
}

// Return value: 1 = key parsed, 0 = closing '}' consumed, -1 = fall back to slow path (state untouched).
template <bool WithOffset>
[[gnu::always_inline]] inline int try_next_object_key_view_interior(StrView input, usize &pos, u32 &depth, bool &first, StrView &key,
                                                                    [[maybe_unused]] usize &key_start) noexcept {
    const char *cur = input.data() + pos;
    const char *const end = input.data() + input.size();
    if (cur >= end) [[unlikely]]
        return -1;
    char c = *cur;
    if (c == '}') {
    close_obj:
        pos = static_cast<usize>(cur - input.data()) + 1;
        if (depth > 0) --depth;
        first = false;
        if constexpr (WithOffset) key_start = 0;
        return 0;
    }
    if (c == ' ') [[unlikely]] {
        ++cur;
        if (cur >= end) return -1;
        c = *cur;
        if (c == '}') goto close_obj;
    }
    if (!first) {
        if (c != ',') [[unlikely]]
            return -1;
        ++cur;
        if (end - cur < 18) [[unlikely]]
            return -1;
        if (*cur != '"') [[unlikely]] {
            if (*cur != ' ' || end - cur < 19 || cur[1] != '"') return -1;
            ++cur;
        }
    } else {
        if (c != '"' || end - cur < 18) [[unlikely]]
            return -1;
    }
    const usize len = scan_short_string_len_interior(cur);
    if (len < 16 && cur[len + 2] == ':') [[likely]] {
        first = false;
        key = StrView(cur + 1, len);
        const usize quote_off = static_cast<usize>(cur - input.data());
        if constexpr (WithOffset) key_start = quote_off + 1;
        pos = quote_off + len + 3;
        return 1;
    }
    return -1;
}

// Precondition: end - cur >= 17, *cur == '"', and detail::StringBufAccess::is_short(out).
// Reads at most cur[1..16]; leaves cur and out untouched on fallback.
[[gnu::always_inline]] inline bool try_parse_sso_string_interior(const char *&cur, String &out) noexcept {
    const SsoStringScan scan = scan_sso_string_interior(cur);
    if (scan.len <= 7) {
        detail::StringBufAccess::assign_sso_u64(out, scan.w0, scan.len);
        cur += scan.len + 2;
        return true;
    }
    if (scan.len <= 15) {
        detail::StringBufAccess::assign_sso_u64x2(out, scan.w0, scan.w1, scan.len);
        cur += scan.len + 2;
        return true;
    }
    return false;
}

// Precondition: end - cur >= 17 and *cur == '"'. Reads at most cur[1..16]; leaves cur and opt untouched on fallback.
[[gnu::always_inline]] inline bool try_parse_opt_sso_string_interior(const char *&cur, Optional<String> &opt) noexcept {
    const SsoStringScan scan = scan_sso_string_interior(cur);
    if (scan.len <= 7) {
        String &s = opt.emplace();
        detail::StringBufAccess::assign_sso_u64(s, scan.w0, scan.len);
        cur += scan.len + 2;
        return true;
    }
    if (scan.len <= 15) {
        String &s = opt.emplace();
        detail::StringBufAccess::assign_sso_u64x2(s, scan.w0, scan.w1, scan.len);
        cur += scan.len + 2;
        return true;
    }
    return false;
}

// Precondition: end - cur >= 12 ('-' + 10 digits + 1 delimiter). Max byte read: cur[11].
[[gnu::always_inline]] inline bool try_parse_i32_interior(const char *&cur, i32 &out) noexcept {
    const char *q = cur;
    const bool neg = (*q == '-');
    q += neg;
    const u8 d0 = static_cast<u8>(*q - '0');
    if (d0 >= 10u) [[unlikely]]
        return false;
    u64 mag = d0;
    ++q;
    if (d0 == 0) {
        if (static_cast<u8>(*q - '0') < 10u) [[unlikely]]
            return false;
    } else {
        u8 d = static_cast<u8>(*q - '0');
        if (d < 10u) {
            mag = mag * 10ULL + d;
            ++q;
            d = static_cast<u8>(*q - '0');
            if (d < 10u) {
                mag = mag * 10ULL + d;
                ++q;
                d = static_cast<u8>(*q - '0');
                if (d < 10u) {
                    mag = mag * 10ULL + d;
                    ++q;
                    const char *const lim = cur + neg + 10;
                    while (q < lim) {
                        d = static_cast<u8>(*q - '0');
                        if (d >= 10u) break;
                        mag = mag * 10ULL + d;
                        ++q;
                    }
                }
            }
        }
    }
    if (!kNumFastDelim[static_cast<u8>(*q)]) [[unlikely]]
        return false;
    if (mag > (0x7FFFFFFFULL + static_cast<u64>(neg))) [[unlikely]]
        return false;
    cur = q;
    const u32 umag = static_cast<u32>(mag);
    out = static_cast<i32>((umag ^ (0u - static_cast<u32>(neg))) + static_cast<u32>(neg));
    return true;
}

// Precondition: end - cur >= 11 (10 digits + 1 delimiter). Max byte read: cur[10].
[[gnu::always_inline]] inline bool try_parse_u32_interior(const char *&cur, u32 &out) noexcept {
    const char *q = cur;
    const u8 d0 = static_cast<u8>(*q - '0');
    if (d0 >= 10u) [[unlikely]]
        return false;
    u64 mag = d0;
    ++q;
    if (d0 == 0) {
        if (static_cast<u8>(*q - '0') < 10u) [[unlikely]]
            return false;
    } else {
        u8 d = static_cast<u8>(*q - '0');
        if (d < 10u) {
            mag = mag * 10ULL + d;
            ++q;
            d = static_cast<u8>(*q - '0');
            if (d < 10u) {
                mag = mag * 10ULL + d;
                ++q;
                d = static_cast<u8>(*q - '0');
                if (d < 10u) {
                    mag = mag * 10ULL + d;
                    ++q;
                    const char *const lim = cur + 10;
                    while (q < lim) {
                        d = static_cast<u8>(*q - '0');
                        if (d >= 10u) break;
                        mag = mag * 10ULL + d;
                        ++q;
                    }
                }
            }
        }
    }
    if (!kNumFastDelim[static_cast<u8>(*q)]) [[unlikely]]
        return false;
    if (mag > 0xFFFFFFFFULL) [[unlikely]]
        return false;
    cur = q;
    out = static_cast<u32>(mag);
    return true;
}

#if defined(__SSSE3__)
// Sliding pshufb table: kRightAlign16[nd..nd+15] right-aligns nd bytes (1 <= nd <= 16) into lanes [16-nd..15]
// and zeros lanes [0..15-nd] via negative shuffle indices.
alignas(16) constexpr i8 kRightAlign16[32] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
};

// Reduces nd decimal digits (1 <= nd <= 16, each byte in 0..9 at dvec[0..nd-1]) branchlessly into u64.
[[gnu::always_inline]] inline u64 parse_1_to_16_digits_ssse3(__m128i dvec, u32 nd) noexcept {
    const __m128i mask = _mm_loadu_si128(reinterpret_cast<const __m128i *>(kRightAlign16 + nd));
    const __m128i aligned = _mm_shuffle_epi8(dvec, mask);
    const __m128i t16 = _mm_maddubs_epi16(aligned, _mm_set1_epi16(0x010A));
    const __m128i t32 = _mm_madd_epi16(t16, _mm_set1_epi32(0x00010064));
    const __m128i t8 = _mm_madd_epi16(_mm_packs_epi32(t32, t32), _mm_set1_epi32(0x00012710));
    const u64 packed = static_cast<u64>(_mm_cvtsi128_si64(t8));
    const u64 hi8 = static_cast<u32>(packed);
    const u64 lo8 = packed >> 32;
    return hi8 * 100000000ULL + lo8;
}
#elif defined(__SSE2__)
// Converts 8 decimal digits (bytes 0..7 in 0..9, right-aligned) in low 64 bits of v into u32 (0..99999999).
[[gnu::always_inline]] inline u32 parse_8_digits_sse2(u64 d_aligned) noexcept {
    const __m128i zero = _mm_setzero_si128();
    const __m128i t16 = _mm_unpacklo_epi8(_mm_cvtsi64_si128(static_cast<long long>(d_aligned)), zero);
    const __m128i p32 = _mm_madd_epi16(t16, _mm_set1_epi32(0x0001000A));
    const __m128i q32 = _mm_madd_epi16(_mm_packs_epi32(p32, p32), _mm_set1_epi32(0x00010064));
    const __m128i v32 = _mm_madd_epi16(_mm_packs_epi32(q32, q32), _mm_set1_epi32(0x00012710));
    return static_cast<u32>(_mm_cvtsi128_si32(v32));
}

// Converts two 8-digit blocks simultaneously in SSE2: low 8 bytes of dvec (exact 8 digits) and
// right-aligned hi_aligned (rem digits in 1..7), returning lo_val * 10^rem + hi_val.
[[gnu::always_inline]] inline u64 parse_9_to_15_digits_sse2(__m128i dvec, u32 rem) noexcept {
    const __m128i zero = _mm_setzero_si128();
    const u64 hi = static_cast<u64>(_mm_cvtsi128_si64(_mm_srli_si128(dvec, 8))) << ((8u - rem) * 8u);
    const __m128i lo16 = _mm_unpacklo_epi8(dvec, zero);
    const __m128i hi16 = _mm_unpacklo_epi8(_mm_cvtsi64_si128(static_cast<long long>(hi)), zero);
    const __m128i mul10 = _mm_set1_epi32(0x0001000A);
    const __m128i all_p = _mm_packs_epi32(_mm_madd_epi16(lo16, mul10), _mm_madd_epi16(hi16, mul10));
    const __m128i all_q = _mm_madd_epi16(all_p, _mm_set1_epi32(0x00010064));
    const __m128i both = _mm_madd_epi16(_mm_packs_epi32(all_q, all_q), _mm_set1_epi32(0x00012710));
    const u64 packed = static_cast<u64>(_mm_cvtsi128_si64(both));
    const u64 lo_val = static_cast<u32>(packed);
    const u64 hi_val = packed >> 32;
    return lo_val * kPow10U64[rem] + hi_val;
}
#endif

// Precondition: end - q >= 16. Reads at most q[0..15] (+ q[nd] <= q[15] when RequireDelim).
// Parses 1..15 JSON integer digits (enforcing no leading zero) in one 16-byte SIMD digit-span scan +
// SSSE3 pshufb/pmaddubsw/pmaddwd (or SSE2 pmaddwd / 2x 8B XOR-SWAR) reduction. Returns digit count 1..15
// and advances q past the digits on success; returns 0 (leaving q untouched) on >=16 digits, syntax error, or delim miss.
template <bool RequireDelim>
[[gnu::always_inline]] inline u32 scan_1_to_15_digits_interior(const char *&q, u64 &mag) noexcept {
#if defined(__SSE2__)
    const __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i *>(q)); // reads q[0..15]
    // Unsigned (byte - '0') >= 10 <=> signed (byte + (128 - '0')) > -119.
    const __m128i is_nondig =
        _mm_cmpgt_epi8(_mm_add_epi8(chunk, _mm_set1_epi8(static_cast<char>(128 - '0'))), _mm_set1_epi8(static_cast<char>(-119)));
    const unsigned non_dig = static_cast<unsigned>(_mm_movemask_epi8(is_nondig));
    if (non_dig == 0u) [[unlikely]]
        return 0u;                                           // >= 16 digits -> fallback
    const u32 nd = static_cast<u32>(__builtin_ctz(non_dig)); // 0..15
    if (nd == 0u) [[unlikely]]
        return 0u;
    if (static_cast<u8>(_mm_cvtsi128_si32(chunk)) == static_cast<u8>('0') && nd > 1u) [[unlikely]]
        return 0u;
    const char *const stop = q + nd; // stop <= q + 15
    if constexpr (RequireDelim) {
        if (!kNumFastDelim[static_cast<u8>(*stop)]) [[unlikely]]
            return 0u;
    }
    const __m128i dvec = _mm_sub_epi8(chunk, _mm_set1_epi8('0'));
#if defined(__SSSE3__)
    mag = parse_1_to_16_digits_ssse3(dvec, nd);
#else
    if (nd <= 8u) {
        const u64 lo = static_cast<u64>(_mm_cvtsi128_si64(dvec)) << ((8u - nd) * 8u);
        mag = parse_8_digits_sse2(lo);
    } else {
        mag = parse_9_to_15_digits_sse2(dvec, nd - 8u);
    }
#endif
    q = stop;
    return nd;
#else
    const u64 d0 = swar_digit_xor(load_u64_unaligned(q)); // reads q[0..7]
    const u64 m0 = swar_nondigit_mask_from_d(d0);
    u32 nd = 0;
    u64 val = 0;
    if (m0 != 0) {
        const u32 nd0 = static_cast<u32>(__builtin_ctzll(m0)) >> 3; // 0..7
        if (nd0 == 0u) [[unlikely]]
            return 0u;
        if (static_cast<u8>(d0) == 0u && nd0 > 1u) [[unlikely]]
            return 0u;
        val = parse_n_digits_from_d(d0, nd0);
        nd = nd0;
    } else {
        if (static_cast<u8>(d0) == 0u) [[unlikely]]
            return 0u;
        val = parse_n_digits_from_d(d0, 8u);
        const u64 d1 = swar_digit_xor(load_u64_unaligned(q + 8)); // reads q[8..15]
        const u64 m1 = swar_nondigit_mask_from_d(d1);
        if (m1 == 0) [[unlikely]]
            return 0u;                                              // >= 16 digits -> fallback
        const u32 nd1 = static_cast<u32>(__builtin_ctzll(m1)) >> 3; // 0..7
        if (nd1 != 0u) {
            val = val * kPow10U64[nd1] + parse_n_digits_from_d(d1, nd1);
        }
        nd = 8u + nd1;
    }
    const char *const stop = q + nd; // stop <= q + 15
    if constexpr (RequireDelim) {
        if (!kNumFastDelim[static_cast<u8>(*stop)]) [[unlikely]]
            return 0u;
    }
    mag = val;
    q = stop;
    return nd;
#endif
}

// Precondition: end - cur >= 21 (hoisted int64 interior window). Max byte read: cur[16] (cur[neg..neg+15]).
// >=16 digits fall back cleanly to Slow::run for exact INT64_MIN/MAX overflow handling.
[[gnu::always_inline]] inline bool try_parse_i64_interior(const char *&cur, i64 &out) noexcept {
    const char *q = cur;
    const bool neg = (*q == '-');
    q += neg; // end - q >= 20 >= 16
    u64 mag = 0;
    if (scan_1_to_15_digits_interior<true>(q, mag) == 0u) [[unlikely]]
        return false;
    cur = q;
    out = neg ? static_cast<i64>(0ULL - mag) : static_cast<i64>(mag);
    return true;
}

// Precondition: end - cur >= 21 (hoisted uint64 interior window). Max byte read: cur[15] (cur[0..15]).
[[gnu::always_inline]] inline bool try_parse_u64_interior(const char *&cur, u64 &out) noexcept {
    const char *q = cur;
    u64 mag = 0;
    if (scan_1_to_15_digits_interior<true>(q, mag) == 0u) [[unlikely]]
        return false;
    cur = q;
    out = mag;
    return true;
}

// Precondition: end - q >= 4 (so after consuming '.', end - q >= 3 -> q[0..1] are in-bounds), total_digits <= 19.
// Parses optional fractional part (1-digit fast exit, 2..15-digit SSE2 / 2x8B SWAR, bounded scalar tail) and
// optional exponent (requiring end - q >= 5), verifies delimiter when q < end, and converts via pure-integer
// rounding-mode-independent eisel_lemire_f64. Advances q on success; returns false on any fallback case.
[[gnu::always_inline]] inline bool parse_frac_and_exp_interior(const char *&q, const char *end, u64 mantissa, i32 total_digits, bool neg,
                                                               f64 &out) noexcept {
    i64 exp10 = 0;
    if (*q == '.') {
        ++q; // end - q >= 3
        const u8 f0 = static_cast<u8>(*q - '0');
        if (f0 >= 10u) [[unlikely]]
            return false;
        if (static_cast<u8>(q[1] - '0') >= 10u) {
            if (total_digits >= 19) [[unlikely]]
                return false;
            mantissa = mantissa * 10ULL + f0;
            exp10 = -1;
            ++q;
            goto after_frac;
        }
#if defined(__SSE2__)
        if (total_digits <= 4 && end - q >= 16) [[likely]] {
            const __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i *>(q)); // reads q[0..15] < end
            const __m128i is_nondig =
                _mm_cmpgt_epi8(_mm_add_epi8(chunk, _mm_set1_epi8(static_cast<char>(128 - '0'))), _mm_set1_epi8(static_cast<char>(-119)));
            const unsigned non_dig = static_cast<unsigned>(_mm_movemask_epi8(is_nondig));
            const __m128i dvec = _mm_sub_epi8(chunk, _mm_set1_epi8('0'));
            if (non_dig != 0u) [[likely]] {
                const u32 nd = static_cast<u32>(__builtin_ctz(non_dig)); // 2..15 (q[0], q[1] are digits)
#if defined(__SSSE3__)
                const u64 frac = parse_1_to_16_digits_ssse3(dvec, nd);
#else
                u64 frac;
                if (nd <= 8u) {
                    const u64 lo = static_cast<u64>(_mm_cvtsi128_si64(dvec)) << ((8u - nd) * 8u);
                    frac = parse_8_digits_sse2(lo);
                } else {
                    frac = parse_9_to_15_digits_sse2(dvec, nd - 8u);
                }
#endif
                mantissa = mantissa * kPow10U64[nd] + frac; // total_digits + nd <= 19 < 2^64
                exp10 = -static_cast<i64>(nd);
                q += nd;
                goto after_frac;
            }
#if defined(__SSSE3__)
            if (total_digits <= 3) {
                const u64 frac = parse_1_to_16_digits_ssse3(dvec, 16u);
                mantissa = mantissa * 10000000000000000ULL + frac; // total_digits + 16 <= 19 < 2^64
                total_digits += 16;
                exp10 = -16;
                q += 16;
            } else {
                // total_digits == 4 and >= 16 fractional digits => >= 20 total digits -> fallback.
                return false;
            }
#endif
        }
#else
        if (total_digits <= 11 && end - q >= 8) [[likely]] {
            const u64 dw0 = swar_digit_xor(load_u64_unaligned(q));
            const u64 m0 = swar_nondigit_mask_from_d(dw0);
            if (m0 != 0) {
                const u32 nd0 = static_cast<u32>(__builtin_ctzll(m0)) >> 3; // 2..7
                mantissa = mantissa * kPow10U64[nd0] + parse_n_digits_from_d(dw0, nd0);
                exp10 = -static_cast<i64>(nd0);
                q += nd0;
                goto after_frac;
            }
            mantissa = mantissa * 100000000ULL + parse_n_digits_from_d(dw0, 8u);
            total_digits += 8;
            exp10 = -8;
            q += 8;
            if (total_digits <= 11 && end - q >= 8) {
                const u64 dw1 = swar_digit_xor(load_u64_unaligned(q));
                const u64 m1 = swar_nondigit_mask_from_d(dw1);
                if (m1 != 0) {
                    const u32 nd1 = static_cast<u32>(__builtin_ctzll(m1)) >> 3; // 0..7
                    if (nd1 != 0) {
                        mantissa = mantissa * kPow10U64[nd1] + parse_n_digits_from_d(dw1, nd1);
                        exp10 -= static_cast<i64>(nd1);
                        q += nd1;
                    }
                    goto after_frac;
                }
                mantissa = mantissa * 100000000ULL + parse_n_digits_from_d(dw1, 8u);
                total_digits += 8;
                exp10 = -16;
                q += 8;
            }
        }
#endif
        while (q < end) {
            const u8 d = static_cast<u8>(*q - '0');
            if (d >= 10u) break;
            if (total_digits >= 19) [[unlikely]]
                return false;
            mantissa = mantissa * 10ULL + d;
            ++total_digits;
            --exp10;
            ++q;
        }
    }

after_frac:
    if (q < end) {
        if (*q == 'e' || *q == 'E') {
            ++q;
            // Require >= 5 bytes for optional sign + up to 3 exponent digits + 1 non-digit stop check.
            if (end - q < 5) [[unlikely]]
                return false;
            const bool exp_neg = (*q == '-');
            q += (exp_neg || (*q == '+')); // end - q >= 4
            const u8 e0 = static_cast<u8>(*q - '0');
            if (e0 >= 10u) [[unlikely]]
                return false;
            i64 exp_val = e0;
            ++q; // end - q >= 3
            u8 ed = static_cast<u8>(*q - '0');
            if (ed < 10u) {
                exp_val = exp_val * 10 + ed;
                ++q; // end - q >= 2
                ed = static_cast<u8>(*q - '0');
                if (ed < 10u) {
                    exp_val = exp_val * 10 + ed;
                    ++q; // end - q >= 1
                    if (static_cast<u8>(*q - '0') < 10u) [[unlikely]]
                        return false;
                }
            }
            exp10 += exp_neg ? -exp_val : exp_val;
        }
        if (q < end && !kNumFastDelim[static_cast<u8>(*q)]) [[unlikely]]
            return false;
    }

    return eisel_lemire_f64(mantissa, exp10, neg, out);
}

// Precondition: end - cur >= 24.
// Dedicated pointer-based f64 parser with SSE2/SWAR fractional parsing and pure-integer Eisel-Lemire conversion.
// Every sub-step past the initial integer scan explicitly checks remaining slack (end - q >= 16 / >= 8 / >= 5 / q < end).
// Returns false leaving cur untouched on any fallback case (near EOF, >19 digits, >=4 exp digits, subnormal/ambiguous, or syntax error).
[[gnu::always_inline]] inline bool try_parse_f64_interior(const char *&cur, const char *end, f64 &out) noexcept {
    const char *q = cur;
    const bool neg = (*q == '-');
    q += neg; // end - q >= 23
    const u8 d0 = static_cast<u8>(*q - '0');
    if (d0 >= 10u) [[unlikely]]
        return false;

    u64 mantissa = 0;
    i32 total_digits = 0;

    if (d0 == 0) {
        ++q; // end - q >= 22
        if (static_cast<u8>(*q - '0') < 10u) [[unlikely]]
            return false;
    } else {
        mantissa = d0;
        ++q; // end - q >= 22
        total_digits = 1;
        u8 d = static_cast<u8>(*q - '0');
        if (d < 10u) {
            mantissa = mantissa * 10ULL + d;
            ++q;
            total_digits = 2;
            d = static_cast<u8>(*q - '0');
            if (d < 10u) {
                mantissa = mantissa * 10ULL + d;
                ++q;
                total_digits = 3;
                d = static_cast<u8>(*q - '0');
                if (d < 10u) {
                    mantissa = mantissa * 10ULL + d;
                    ++q;
                    total_digits = 4;
                    // Up to 15 more integer digits (total <= 19); reads at most cur[neg+19] <= cur[20] < end.
#if defined(__clang__)
#pragma clang loop unroll(disable)
#endif
                    while (total_digits < 19 && (d = static_cast<u8>(*q - '0')) < 10u) {
                        mantissa = mantissa * 10ULL + d;
                        ++q;
                        ++total_digits;
                    }
                    if (total_digits == 19 && static_cast<u8>(*q - '0') < 10u) [[unlikely]]
                        return false;
                }
            }
        }
    }

    // Invariant: q <= cur + neg + 19 <= cur + 20, so end - q >= 4.
    if (!parse_frac_and_exp_interior(q, end, mantissa, total_digits, neg, out)) [[unlikely]]
        return false;
    cur = q;
    return true;
}

struct FastDomNumber {
    enum class Kind : u8 { None = 0, Int, Double };
    Kind kind = Kind::None;

    union {
        i64 i;
        f64 d;
    } val{};
};

// Precondition: end - cur >= 24.
// Unified interior-window DOM number parser: returns Int directly on integer delimiter (<=15 digits),
// or continues seamlessly into SSE2/SWAR fractional scan + exponent + Eisel-Lemire for Double.
[[gnu::always_inline]] inline FastDomNumber try_parse_dom_number_interior(const char *&cur, const char *end) noexcept {
    FastDomNumber res{};
    const char *q = cur;
    const bool neg = (*q == '-');
    q += neg; // end - q >= 23 >= 16
    u64 mantissa = 0;
    const u32 nd = scan_1_to_15_digits_interior<false>(q, mantissa);
    if (nd == 0u) [[unlikely]]
        return res;

    // Invariant: q <= cur + neg + 15 <= cur + 16, so end - q >= 8 >= 4.
    const char next_ch = *q;
    if (kNumFastDelim[static_cast<u8>(next_ch)]) {
        // nd <= 15 => mantissa <= 999,999,999,999,999 < INT64_MAX; always fits in Int.
        cur = q;
        res.kind = FastDomNumber::Kind::Int;
        res.val.i = neg ? static_cast<i64>(0ULL - mantissa) : static_cast<i64>(mantissa);
        return res;
    }
    if (next_ch != '.' && next_ch != 'e' && next_ch != 'E') [[unlikely]]
        return res;

    // Leading '0' carries zero significant integer digits (no-leading-zero rule guarantees mantissa == 0 iff single '0').
    const i32 total_digits = (mantissa == 0ULL) ? 0 : static_cast<i32>(nd);
    f64 dv = 0.0;
    if (!parse_frac_and_exp_interior(q, end, mantissa, total_digits, neg, dv)) [[unlikely]]
        return res;
    cur = q;
    res.kind = FastDomNumber::Kind::Double;
    res.val.d = dv;
    return res;
}

struct ArraySepResult {
    const char *next;
    const char *err_msg;
    int status; // 1 = comma consumed (more elements), 0 = ']' consumed, -1 = error
    JsonErrorCode err_code;
};

// Shared cold array-separator slow path for read_dom, decode_vec_text_fast, and decode_vec_nested_text.
// Takes cur by value so hot array loops keep cur in a register without taking its address.
[[gnu::noinline]] ArraySepResult advance_array_sep_slow(const char *cur, const char *end) noexcept {
    skip_ws_ptr(cur, end);
    if (cur >= end) return {cur, "unterminated array", -1, JsonErrorCode::UnexpectedEof};
    if (*cur == ']') return {cur + 1, nullptr, 0, JsonErrorCode::None};
    if (*cur != ',') return {cur, "expected ',' or ']' in array", -1, JsonErrorCode::UnexpectedChar};
    ++cur;
    skip_ws_ptr(cur, end);
    if (cur >= end) return {cur, "unterminated array after ','", -1, JsonErrorCode::UnexpectedEof};
    if (*cur == ']') return {cur, "trailing comma in array", -1, JsonErrorCode::UnexpectedChar};
    if (*cur == ',') return {cur, "unexpected ',' in array", -1, JsonErrorCode::UnexpectedChar};
    return {cur, nullptr, 1, JsonErrorCode::None};
}

[[gnu::noinline]] ArraySepResult advance_object_sep_slow(const char *cur, const char *end) noexcept {
    skip_ws_ptr(cur, end);
    if (cur >= end) return {cur, "unterminated object", -1, JsonErrorCode::UnexpectedEof};
    if (*cur == '}') return {cur + 1, nullptr, 0, JsonErrorCode::None};
    if (*cur != ',') return {cur, "expected ',' or '}' in object", -1, JsonErrorCode::UnexpectedChar};
    ++cur;
    skip_ws_ptr(cur, end);
    if (cur >= end) return {cur, "unterminated object after ','", -1, JsonErrorCode::UnexpectedEof};
    if (*cur == '}') return {cur, "trailing comma in object", -1, JsonErrorCode::UnexpectedChar};
    return {cur, nullptr, 1, JsonErrorCode::None};
}

[[gnu::noinline]] ArraySepResult advance_colon_slow(const char *cur, const char *end) noexcept {
    skip_ws_ptr(cur, end);
    if (cur >= end) return {cur, "expected ':' after object key", -1, JsonErrorCode::UnexpectedEof};
    if (*cur != ':') return {cur, "expected ':' after object key", -1, JsonErrorCode::UnexpectedChar};
    return {cur + 1, nullptr, 1, JsonErrorCode::None};
}

} // namespace

// --- JsonReader ---

JsonReader::JsonReader(StrView input, JsonReadOptions opts) noexcept : input_(input), opts_(opts) {
    if (opts_.allow_bom && input_.size() >= 3 && static_cast<u8>(input_[0]) == 0xEFu && static_cast<u8>(input_[1]) == 0xBBu &&
        static_cast<u8>(input_[2]) == 0xBFu) {
        pos_ = 3;
    }
}

void JsonReader::skip_ws() noexcept {
    const char *const p = input_.data();
    const char *cur = p + pos_;
    const char *const end = p + input_.size();
    skip_ws_ptr(cur, end);
    pos_ = static_cast<usize>(cur - p);
}

bool JsonReader::expect_eof() noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ < input_.size()) {
        fail_here(JsonErrorCode::TrailingContent, "unexpected trailing content");
        return false;
    }
    return true;
}

JsonToken JsonReader::peek() noexcept {
    if (has_error()) return JsonToken::Invalid;
    skip_ws();
    if (pos_ >= input_.size()) return JsonToken::Eof;
    const char c = input_[pos_];
    if (c == 'n') return JsonToken::Null;
    if (c == 't' || c == 'f') return JsonToken::Bool;
    if (c == '-' || is_digit(c)) return JsonToken::Number;
    if (c == '"') return JsonToken::String;
    if (c == '[') return JsonToken::ArrayStart;
    if (c == '{') return JsonToken::ObjectStart;
    return JsonToken::Invalid;
}

bool JsonReader::match_literal(StrView lit, JsonErrorCode wrong_start, StrView expected_msg) noexcept {
    if (has_error()) return false;
    skip_ws();
    if (pos_ >= input_.size()) {
        fail_here(JsonErrorCode::UnexpectedEof, expected_msg);
        return false;
    }
    if (input_[pos_] != lit[0]) {
        fail_here(wrong_start, expected_msg);
        return false;
    }
    for (usize i = 1; i < lit.size(); ++i) {
        if (pos_ + i >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, input_.size(), "truncated literal");
            return false;
        }
        if (input_[pos_ + i] != lit[i]) {
            fail(JsonErrorCode::InvalidSyntax, pos_, "invalid literal");
            return false;
        }
    }
    pos_ += lit.size();
    return true;
}

bool JsonReader::read_null() noexcept { return match_literal("null", JsonErrorCode::ExpectedNull, "expected null"); }

bool JsonReader::read_bool(bool &out) noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        const usize i = pos_;
        if (n - i >= 5) [[likely]] {
            const char c = p[i];
            if (c == 't' && __builtin_memcmp(p + i, "true", 4) == 0) {
                pos_ = i + 4;
                out = true;
                return true;
            }
            if (c == 'f' && __builtin_memcmp(p + i, "false", 5) == 0) {
                pos_ = i + 5;
                out = false;
                return true;
            }
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, bool &out_v) noexcept {
            if (r.has_error()) return false;
            r.skip_ws();
            const char *const p = r.input_.data();
            const usize n = r.input_.size();
            if (r.pos_ >= n) {
                r.fail_here(JsonErrorCode::UnexpectedEof, "expected boolean");
                return false;
            }
            if (p[r.pos_] == 't') {
                if (n - r.pos_ >= 4 && __builtin_memcmp(p + r.pos_, "true", 4) == 0) [[likely]] {
                    r.pos_ += 4;
                    out_v = true;
                    return true;
                }
                if (!r.match_literal("true", JsonErrorCode::ExpectedBool, "expected boolean")) return false;
                out_v = true;
                return true;
            }
            if (p[r.pos_] == 'f') {
                if (n - r.pos_ >= 5 && __builtin_memcmp(p + r.pos_, "false", 5) == 0) [[likely]] {
                    r.pos_ += 5;
                    out_v = false;
                    return true;
                }
                if (!r.match_literal("false", JsonErrorCode::ExpectedBool, "expected boolean")) return false;
                out_v = false;
                return true;
            }
            r.fail_here(JsonErrorCode::ExpectedBool, "expected boolean");
            return false;
        }
    };

    return Slow::run(*this, out);
}

bool JsonReader::scan_number_fast(ParsedNumber &num, JsonErrorCode wrong_start) noexcept {
    if (has_error()) [[unlikely]]
        return false;
    const char *const p = input_.data();
    const usize n = input_.size();
    if (pos_ < n && static_cast<u8>(p[pos_]) <= 0x20u) skip_ws();
    usize i = pos_;
    if (i >= n) [[unlikely]] {
        fail_here(JsonErrorCode::UnexpectedEof, "expected number");
        return false;
    }
    const usize start = i;
    const char first = p[i];
    if (first != '-' && !is_digit(first)) [[unlikely]] {
        if (first == '"' || first == 't' || first == 'f' || first == 'n' || first == '[' || first == '{') {
            fail(wrong_start, start, "expected number");
            return false;
        }
        fail(JsonErrorCode::InvalidNumber, start, "invalid number");
        return false;
    }

    bool has_minus = false;
    if (first == '-') {
        has_minus = true;
        ++i;
        if (i >= n || !is_digit(p[i])) [[unlikely]] {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "expected digit after '-'");
            return false;
        }
    }

    u64 mag = 0;
    bool mag_overflow = false;
    u64 f_mantissa = 0;
    i32 f_sig = 0;
    i64 f_exp10 = 0;
    bool f_truncated = false;
    constexpr i64 kExpClamp = 1000000000LL;

    if (p[i] == '0') {
        ++i;
        if (i < n && is_digit(p[i])) [[unlikely]] {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "leading zero in number");
            return false;
        }
    } else {
        const usize int_start = i;
        while (i + 8 <= n && (i - int_start) <= 11) {
            u64 chunk = 0;
            if (!parse_8_digits_swar(p + i, chunk)) break;
            mag = mag * 100000000ULL + chunk;
            i += 8;
        }
        while (i < n && is_digit(p[i])) {
            const u64 d = static_cast<u64>(p[i] - '0');
            if ((i - int_start) < 19) {
                mag = mag * 10ULL + d;
            } else {
                if (f_sig == 0) {
                    f_mantissa = mag;
                    f_sig = 19;
                }
                constexpr u64 kMaxDiv10 = 1844674407370955161ULL;
                constexpr u64 kMaxMod10 = 5ULL;
                if (!mag_overflow) {
                    if (mag > kMaxDiv10 || (mag == kMaxDiv10 && d > kMaxMod10)) {
                        mag_overflow = true;
                    } else {
                        mag = mag * 10ULL + d;
                    }
                }
                if (f_exp10 < kExpClamp) {
                    ++f_exp10;
                } else {
                    f_truncated = true;
                }
                if (d != 0) f_truncated = true;
            }
            ++i;
        }
        if (f_sig == 0) {
            const usize nd = i - int_start;
            f_mantissa = mag;
            f_sig = static_cast<i32>(nd);
        }
    }

    bool has_frac = false;
    if (i < n && p[i] == '.') {
        has_frac = true;
        ++i;
        if (i >= n || !is_digit(p[i])) [[unlikely]] {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "expected digit after '.'");
            return false;
        }
        while (i < n && is_digit(p[i])) {
            const u64 d = static_cast<u64>(p[i] - '0');
            if (f_sig == 0) {
                if (f_exp10 > -kExpClamp) {
                    --f_exp10;
                } else {
                    f_truncated = true;
                }
                if (d != 0) {
                    f_mantissa = d;
                    f_sig = 1;
                }
            } else if (f_sig < 19) {
                f_mantissa = f_mantissa * 10ULL + d;
                ++f_sig;
                if (f_exp10 > -kExpClamp) {
                    --f_exp10;
                } else {
                    f_truncated = true;
                }
            } else if (d != 0) {
                f_truncated = true;
            }
            ++i;
        }
    }

    bool has_exp = false;
    if (i < n && (p[i] == 'e' || p[i] == 'E')) {
        has_exp = true;
        ++i;
        bool exp_neg = false;
        if (i < n && (p[i] == '+' || p[i] == '-')) {
            exp_neg = (p[i] == '-');
            ++i;
        }
        if (i >= n || !is_digit(p[i])) [[unlikely]] {
            pos_ = i;
            fail(JsonErrorCode::InvalidNumber, start, "expected digit in exponent");
            return false;
        }
        i64 exp_val = 0;
        while (i < n && is_digit(p[i])) {
            if (exp_val < kExpClamp) {
                exp_val = exp_val * 10LL + static_cast<i64>(p[i] - '0');
            } else {
                f_truncated = true;
            }
            ++i;
        }
        f_exp10 += exp_neg ? -exp_val : exp_val;
    }

    if (i < n) {
        const char next = p[i];
        if (next != ',' && next != ']' && next != '}' && static_cast<u8>(next) > 0x20u) [[unlikely]] {
            if (next == '.' || next == 'e' || next == 'E' || next == 'x' || next == 'X' || next == '_' || is_digit(next)) {
                pos_ = i;
                fail(JsonErrorCode::InvalidNumber, start, "malformed number");
                return false;
            }
        }
    }

    pos_ = i;
    num.span = NumberSpan{start, i, has_minus, has_frac, has_exp};
    num.mag = mag;
    num.f_mantissa = f_mantissa;
    num.f_exp10 = f_exp10;
    num.mag_overflow = mag_overflow;
    num.f_truncated = f_truncated;
    return true;
}

bool JsonReader::parse_f64_span(const NumberSpan &span, f64 &out) noexcept {
    const char *begin_p = input_.data() + span.start;
    const char *end_p = input_.data() + span.end;
    const Expected<f64, ParseNumError> res = detail::charconv::parse_f64_exact_decimal(begin_p, end_p);
    if (res.has_value()) {
        out = *res;
        return true;
    }
    if (res.error() == ParseNumError::Underflow) {
        out = span.has_minus ? -0.0 : 0.0;
        return true;
    }
    if (res.error() == ParseNumError::Overflow) {
        fail(JsonErrorCode::NumberOutOfRange, span.start, "floating-point overflow");
        return false;
    }
    fail(JsonErrorCode::InvalidNumber, span.start, "invalid floating-point number");
    return false;
}

bool JsonReader::read_i64(i64 &out) noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        const usize i = pos_;
        if (n - i >= 21) [[likely]] {
            const char *cur = p + i;
            if (try_parse_i64_interior(cur, out)) [[likely]] {
                pos_ = static_cast<usize>(cur - p);
                return true;
            }
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, i64 &out_v) noexcept {
            if (r.has_error()) return false;
            r.skip_ws();
            const char *const p = r.input_.data();
            const usize n = r.input_.size();
            if (n - r.pos_ >= 21) {
                const char *cur = p + r.pos_;
                if (try_parse_i64_interior(cur, out_v)) {
                    r.pos_ = static_cast<usize>(cur - p);
                    return true;
                }
            }
            ParsedNumber num{};
            if (!r.scan_number_fast(num, JsonErrorCode::ExpectedInt)) return false;
            if (num.span.has_frac || num.span.has_exp) {
                r.fail(JsonErrorCode::ExpectedInt, num.span.start, "expected integer");
                return false;
            }
            constexpr u64 kI64Max = 0x7FFFFFFFFFFFFFFFULL;
            constexpr u64 kI64MinMag = 0x8000000000000000ULL;
            if (num.mag_overflow || (num.span.has_minus ? (num.mag > kI64MinMag) : (num.mag > kI64Max))) {
                r.fail(JsonErrorCode::NumberOutOfRange, num.span.start, "integer out of i64 range");
                return false;
            }
            out_v = num.span.has_minus ? static_cast<i64>(0ULL - num.mag) : static_cast<i64>(num.mag);
            return true;
        }
    };

    return Slow::run(*this, out);
}

bool JsonReader::read_u64(u64 &out) noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        const usize i = pos_;
        if (n - i >= 21) [[likely]] {
            const char *cur = p + i;
            if (try_parse_u64_interior(cur, out)) [[likely]] {
                pos_ = static_cast<usize>(cur - p);
                return true;
            }
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, u64 &out_v) noexcept {
            if (r.has_error()) return false;
            r.skip_ws();
            const char *const p = r.input_.data();
            const usize n = r.input_.size();
            if (n - r.pos_ >= 21) {
                const char *cur = p + r.pos_;
                if (try_parse_u64_interior(cur, out_v)) {
                    r.pos_ = static_cast<usize>(cur - p);
                    return true;
                }
            }
            ParsedNumber num{};
            if (!r.scan_number_fast(num, JsonErrorCode::ExpectedInt)) return false;
            if (num.span.has_frac || num.span.has_exp) {
                r.fail(JsonErrorCode::ExpectedInt, num.span.start, "expected unsigned integer");
                return false;
            }
            if (num.span.has_minus) {
                r.fail(JsonErrorCode::NumberOutOfRange, num.span.start, "negative integer out of u64 range");
                return false;
            }
            if (num.mag_overflow) {
                r.fail(JsonErrorCode::NumberOutOfRange, num.span.start, "integer out of u64 range");
                return false;
            }
            out_v = num.mag;
            return true;
        }
    };

    return Slow::run(*this, out);
}

bool JsonReader::read_int(int &out) noexcept {
    if constexpr (sizeof(int) == 4) {
        if (!has_error()) [[likely]] {
            const char *const p = input_.data();
            const usize n = input_.size();
            const usize i = pos_;
            if (n - i >= 12) [[likely]] {
                const char *cur = p + i;
                i32 val = 0;
                if (try_parse_i32_interior(cur, val)) [[likely]] {
                    pos_ = static_cast<usize>(cur - p);
                    out = static_cast<int>(val);
                    return true;
                }
            }
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, int &out_v) noexcept {
            if (r.has_error()) return false;
            r.skip_ws();
            const usize start = r.pos_;
            i64 val = 0;
            if (!r.read_i64(val)) return false;
            if (val < detail::charconv_signed_min<int>() || val > detail::charconv_signed_max<int>()) [[unlikely]] {
                r.fail(JsonErrorCode::NumberOutOfRange, start, "integer out of int range");
                return false;
            }
            out_v = static_cast<int>(val);
            return true;
        }
    };

    return Slow::run(*this, out);
}

bool JsonReader::read_f64(f64 &out) noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        usize i = pos_;
        if (i < n && p[i] == ' ') [[unlikely]]
            ++i;
        if (n - i >= 24) [[likely]] {
            const char *cur = p + i;
            if (try_parse_f64_interior(cur, p + n, out)) [[likely]] {
                pos_ = static_cast<usize>(cur - p);
                return true;
            }
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, f64 &out_v) noexcept {
            if (r.has_error()) return false;
            r.skip_ws();
            const char *const p = r.input_.data();
            const usize n = r.input_.size();
            if (n - r.pos_ >= 24) {
                const char *cur = p + r.pos_;
                if (try_parse_f64_interior(cur, p + n, out_v)) {
                    r.pos_ = static_cast<usize>(cur - p);
                    return true;
                }
            }
            ParsedNumber num{};
            if (!r.scan_number_fast(num, JsonErrorCode::ExpectedNumber)) return false;
            if (!num.f_truncated && eisel_lemire_f64(num.f_mantissa, num.f_exp10, num.span.has_minus, out_v)) [[likely]] {
                return true;
            }
            return r.parse_f64_span(num.span, out_v);
        }
    };

    return Slow::run(*this, out);
}

bool JsonReader::parse_hex4(usize esc_pos, u32 &out) noexcept {
    if (pos_ + 4 > input_.size()) [[unlikely]] {
        fail(JsonErrorCode::UnexpectedEof, esc_pos, "truncated \\u escape");
        return false;
    }
    const char *const q = input_.data() + pos_;
    const i8 h0 = kHexTable[static_cast<u8>(q[0])];
    const i8 h1 = kHexTable[static_cast<u8>(q[1])];
    const i8 h2 = kHexTable[static_cast<u8>(q[2])];
    const i8 h3 = kHexTable[static_cast<u8>(q[3])];
    if ((h0 | h1 | h2 | h3) < 0) [[unlikely]] {
        fail(JsonErrorCode::InvalidEscape, esc_pos, "invalid hex digit in \\u escape");
        return false;
    }
    pos_ += 4;
    out = (static_cast<u32>(h0) << 12) | (static_cast<u32>(h1) << 8) | (static_cast<u32>(h2) << 4) | static_cast<u32>(h3);
    return true;
}

#if defined(__AVX2__)
// Scans [p + i, p + n) at 64 B/iter (2x32B AVX2) + 32 B tail until hitting '"', '\\', < 0x20, or >= 0x80.
// Outlined so scan_string_chunk's short-string path stays within Win64 volatile ymm0..ymm5 (zero XMM spills),
// and ctz stays out of the loop body so LLVM cannot fold i += 64 into a loop-carried tzcnt dependency.
// Precondition: i <= n. Every 32B load is guarded by n - i >= 64 (for +0/+32) or n - i >= 32 (for +0).
[[gnu::noinline]] static usize scan_ascii_bulk_avx2(const char *p, usize n, usize i) noexcept {
    const __m256i v20 = _mm256_set1_epi8(0x20);
    const __m256i vq = _mm256_set1_epi8('"');
    const __m256i vb = _mm256_set1_epi8('\\');
    while (n - i >= 64) {
        const __m256i v0 = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + i));
        const __m256i v1 = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + i + 32));
        const __m256i m0 =
            _mm256_or_si256(_mm256_cmpgt_epi8(v20, v0), _mm256_or_si256(_mm256_cmpeq_epi8(v0, vq), _mm256_cmpeq_epi8(v0, vb)));
        const __m256i m1 =
            _mm256_or_si256(_mm256_cmpgt_epi8(v20, v1), _mm256_or_si256(_mm256_cmpeq_epi8(v1, vq), _mm256_cmpeq_epi8(v1, vb)));
        if (_mm256_movemask_epi8(_mm256_or_si256(m0, m1)) != 0) [[unlikely]] {
            u32 hit = static_cast<u32>(_mm256_movemask_epi8(m0));
            if (hit == 0u) {
                i += 32;
                hit = static_cast<u32>(_mm256_movemask_epi8(m1));
            }
            return i + static_cast<usize>(__builtin_ctz(hit));
        }
        i += 64;
    }
    if (n - i >= 32) {
        const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + i));
        const __m256i m = _mm256_or_si256(_mm256_cmpgt_epi8(v20, v), _mm256_or_si256(_mm256_cmpeq_epi8(v, vq), _mm256_cmpeq_epi8(v, vb)));
        const u32 hit = static_cast<u32>(_mm256_movemask_epi8(m));
        if (hit != 0u) return i + static_cast<usize>(__builtin_ctz(hit));
        i += 32;
    }
    return i;
}
#elif defined(__SSE2__)
// Scans [p + i, p + n) at 32 B/iter (2x16B SSE2) + 16 B tail until hitting '"', '\\', < 0x20, or >= 0x80.
// Precondition: i <= n. Every 16B load is guarded by n - i >= 32 (for +0/+16) or n - i >= 16 (for +0).
[[gnu::noinline]] static usize scan_ascii_bulk_sse2(const char *p, usize n, usize i) noexcept {
    const __m128i v20 = _mm_set1_epi8(0x20);
    const __m128i vq = _mm_set1_epi8('"');
    const __m128i vb = _mm_set1_epi8('\\');
    while (n - i >= 32) {
        const __m128i v0 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + i));
        const __m128i v1 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + i + 16));
        const __m128i m0 = _mm_or_si128(_mm_cmplt_epi8(v0, v20), _mm_or_si128(_mm_cmpeq_epi8(v0, vq), _mm_cmpeq_epi8(v0, vb)));
        const __m128i m1 = _mm_or_si128(_mm_cmplt_epi8(v1, v20), _mm_or_si128(_mm_cmpeq_epi8(v1, vq), _mm_cmpeq_epi8(v1, vb)));
        if (_mm_movemask_epi8(_mm_or_si128(m0, m1)) != 0) [[unlikely]] {
            unsigned hit = static_cast<unsigned>(_mm_movemask_epi8(m0));
            if (hit == 0u) {
                i += 16;
                hit = static_cast<unsigned>(_mm_movemask_epi8(m1));
            }
            return i + static_cast<usize>(__builtin_ctz(hit));
        }
        i += 32;
    }
    if (n - i >= 16) {
        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + i));
        const __m128i m = _mm_or_si128(_mm_cmplt_epi8(v, v20), _mm_or_si128(_mm_cmpeq_epi8(v, vq), _mm_cmpeq_epi8(v, vb)));
        const unsigned hit = static_cast<unsigned>(_mm_movemask_epi8(m));
        if (hit != 0u) return i + static_cast<usize>(__builtin_ctz(hit));
        i += 16;
    }
    return i;
}
#endif

bool JsonReader::scan_string_chunk(usize quote_pos) noexcept {
    const char *const p = input_.data();
    const usize n = input_.size();
    usize i = pos_;
    for (;;) {
#if defined(__AVX2__)
        if (n - i >= 32) {
            const __m256i v20 = _mm256_set1_epi8(0x20);
            const __m256i vq = _mm256_set1_epi8('"');
            const __m256i vb = _mm256_set1_epi8('\\');
            const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + i));
            // Signed (0x20 > v) matches control chars (< 0x20) and non-ASCII bytes (>= 0x80).
            const __m256i m =
                _mm256_or_si256(_mm256_cmpgt_epi8(v20, v), _mm256_or_si256(_mm256_cmpeq_epi8(v, vq), _mm256_cmpeq_epi8(v, vb)));
            const u32 mask = static_cast<u32>(_mm256_movemask_epi8(m));
            if (mask != 0u) [[likely]] {
                i += static_cast<usize>(__builtin_ctz(mask));
                goto check_scalar;
            }
            i += 32;
            if (n - i >= 32) {
                i = scan_ascii_bulk_avx2(p, n, i);
                if (n - i >= 32) goto check_scalar;
            }
        }
#elif defined(__SSE2__)
        if (n - i >= 16) {
            const __m128i v20 = _mm_set1_epi8(0x20);
            const __m128i vq = _mm_set1_epi8('"');
            const __m128i vb = _mm_set1_epi8('\\');
            const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + i));
            const __m128i m = _mm_or_si128(_mm_cmplt_epi8(v, v20), _mm_or_si128(_mm_cmpeq_epi8(v, vq), _mm_cmpeq_epi8(v, vb)));
            const unsigned mask = static_cast<unsigned>(_mm_movemask_epi8(m));
            if (mask != 0u) [[likely]] {
                i += static_cast<usize>(__builtin_ctz(mask));
                goto check_scalar;
            }
            i += 16;
            if (n - i >= 16) {
                i = scan_ascii_bulk_sse2(p, n, i);
                if (n - i >= 16) goto check_scalar;
            }
        }
#elif defined(__aarch64__)
        if (n - i >= 16) {
            const int8x16_t v20 = vdupq_n_s8(0x20);
            const uint8x16_t vq = vdupq_n_u8('"');
            const uint8x16_t vb = vdupq_n_u8('\\');
            while (n - i >= 16) {
                const uint8x16_t v = vld1q_u8(reinterpret_cast<const u8 *>(p + i));
                const uint8x16_t m = vorrq_u8(vcltq_s8(vreinterpretq_s8_u8(v), v20), vorrq_u8(vceqq_u8(v, vq), vceqq_u8(v, vb)));
                if (vmaxvq_u8(m) != 0) break;
                i += 16;
            }
        }
#endif
        while (n - i >= 8) {
            const u64 stop = swar_string_stop(load_u64_unaligned(p + i));
            if (stop != 0) {
                i += static_cast<usize>(__builtin_ctzll(stop)) >> 3;
                break;
            }
            i += 8;
        }
#if defined(__SSE2__)
    check_scalar:
#endif
        while (i < n) {
            const u8 c = static_cast<u8>(p[i]);
            if (c == '"' || c == '\\') {
                pos_ = i;
                return true;
            }
            if (c < 0x20u) [[unlikely]] {
                pos_ = i;
                fail(JsonErrorCode::InvalidString, i, "unescaped control character in string");
                return false;
            }
            if (c >= 0x80u) {
                if (opts_.validate_utf8) {
                    // Tight consecutive UTF-8 run avoids bouncing back to SIMD per multibyte codepoint.
                    do {
                        const auto decoded = utf8::decode_next(input_, i);
                        if (!decoded.valid) [[unlikely]] {
                            pos_ = i;
                            fail(JsonErrorCode::InvalidUtf8, i, "invalid UTF-8 in string");
                            return false;
                        }
                        i += decoded.len;
                    } while (i < n && static_cast<u8>(p[i]) >= 0x80u);
                } else {
                    do {
                        ++i;
                    } while (i < n && static_cast<u8>(p[i]) >= 0x80u);
                }
                if (n - i >= 16 && static_cast<u8>(p[i]) >= 0x20u && p[i] != '"' && p[i] != '\\') break;
                continue;
            }
            ++i;
        }
        if (i >= n) [[unlikely]] {
            pos_ = i;
            fail(JsonErrorCode::UnexpectedEof, quote_pos, "unterminated string");
            return false;
        }
    }
}

[[gnu::noinline]] bool JsonReader::unescape_string_tail(usize quote_pos, usize content_start, String &out) noexcept {
    const char *const p = input_.data();
    const usize n = input_.size();
    out.clear();
    char stage[512];
    char *dst = stage;
    char *const stage_end = stage + sizeof(stage);
    auto flush_stage = [&]() {
        if (dst > stage) {
            out.append(stage, static_cast<usize>(dst - stage));
            dst = stage;
        }
    };
    auto append_chunk = [&](const char *src, usize len) {
        if (len == 0) return;
        if (static_cast<usize>(stage_end - dst) >= len) {
            __builtin_memcpy(dst, src, len);
            dst += len;
        } else {
            flush_stage();
            out.append(src, len);
        }
    };

    usize chunk_start = content_start;
    for (;;) {
        if (pos_ > chunk_start) {
            append_chunk(p + chunk_start, pos_ - chunk_start);
        }

        if (p[pos_] == '"') {
            ++pos_;
            if (out.empty()) {
                const usize len = static_cast<usize>(dst - stage);
                if (detail::StringBufAccess::is_short(out) && len <= String::sso_capacity) {
                    detail::StringBufAccess::assign_sso_memmove(out, stage, len);
                } else {
                    out.assign(stage, len);
                }
            } else {
                flush_stage();
            }
            return true;
        }

        const usize esc_pos = pos_;
        ++pos_;
        if (pos_ >= n) [[unlikely]] {
            fail(JsonErrorCode::UnexpectedEof, esc_pos, "unterminated escape sequence");
            return false;
        }
        const u8 esc = static_cast<u8>(p[pos_++]);
        const u8 simple = kSimpleUnescape[esc];
        if (simple != 0) {
            if (dst == stage_end) flush_stage();
            *dst++ = static_cast<char>(simple);
        } else if (esc == 'u') {
            u32 cp = 0;
            if (!parse_hex4(esc_pos, cp)) return false;

            if (cp >= 0xD800u && cp <= 0xDBFFu) {
                if (pos_ + 2 > n || p[pos_] != '\\' || p[pos_ + 1] != 'u') [[unlikely]] {
                    fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired high surrogate");
                    return false;
                }
                const usize low_esc_pos = pos_;
                pos_ += 2;
                u32 low = 0;
                if (!parse_hex4(low_esc_pos, low)) return false;
                if (low < 0xDC00u || low > 0xDFFFu) [[unlikely]] {
                    fail(JsonErrorCode::InvalidSurrogate, esc_pos, "high surrogate not followed by low surrogate");
                    return false;
                }
                cp = 0x10000u + ((cp - 0xD800u) << 10) + (low - 0xDC00u);
            } else if (cp >= 0xDC00u && cp <= 0xDFFFu) [[unlikely]] {
                fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired low surrogate");
                return false;
            }
            if (static_cast<usize>(stage_end - dst) < 4) flush_stage();
            dst += utf8::encode(cp, dst);
        } else {
            fail(JsonErrorCode::InvalidEscape, esc_pos, "unknown escape sequence");
            return false;
        }

        chunk_start = pos_;
        if (!scan_string_chunk(quote_pos)) return false;
    }
}

bool JsonReader::read_string(String &out) noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        const usize i = pos_;
        if (detail::StringBufAccess::is_short(out) && n - i >= 17 && p[i] == '"') [[likely]] {
            const char *cur = p + i;
            if (try_parse_sso_string_interior(cur, out)) [[likely]] {
                pos_ = static_cast<usize>(cur - p);
                return true;
            }
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, String &out_s) {
            if (r.has_error()) [[unlikely]]
                return false;
            const char *const p = r.input_.data();
            const usize n = r.input_.size();
            if (r.pos_ < n && static_cast<u8>(p[r.pos_]) <= 0x20u) r.skip_ws();
            if (r.pos_ >= n) [[unlikely]] {
                r.fail_here(JsonErrorCode::UnexpectedEof, "expected string");
                return false;
            }
            if (p[r.pos_] != '"') [[unlikely]] {
                r.fail_here(JsonErrorCode::ExpectedString, "expected string");
                return false;
            }

            if (detail::StringBufAccess::is_short(out_s) && n - r.pos_ >= 17) [[likely]] {
                const char *cur = p + r.pos_;
                if (try_parse_sso_string_interior(cur, out_s)) [[likely]] {
                    r.pos_ = static_cast<usize>(cur - p);
                    return true;
                }
            }

            const usize quote_pos = r.pos_;
            ++r.pos_;
            const usize content_start = r.pos_;

            // Single-pass scan validates UTF-8 and control characters inline; escape-free strings copy once.
            if (!r.scan_string_chunk(quote_pos)) return false;
            if (p[r.pos_] == '"') [[likely]] {
                const usize len = r.pos_ - content_start;
                ++r.pos_;
                if (detail::StringBufAccess::is_short(out_s) && len <= String::sso_capacity) [[likely]] {
                    detail::StringBufAccess::assign_sso_memmove(out_s, p + content_start, len);
                } else {
                    out_s.assign(p + content_start, len);
                }
                return true;
            }

            return r.unescape_string_tail(quote_pos, content_start, out_s);
        }
    };

    return Slow::run(*this, out);
}

bool JsonReader::read_string_view(StrView &out, String &scratch) noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        usize i = pos_;
        if (n - i >= 17) [[likely]] {
            if (p[i] != '"') [[unlikely]] {
                if (p[i] != ' ' || n - i < 18 || p[i + 1] != '"') goto slow;
                ++i;
            }
            const usize len = scan_short_string_len_interior(p + i);
            if (len < 16) [[likely]] {
                out = StrView(p + i + 1, len);
                pos_ = i + len + 2;
                return true;
            }
        }
    }

slow:

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, StrView &out_v, String &scratch_s) {
            if (r.has_error()) [[unlikely]]
                return false;
            const char *const p = r.input_.data();
            const usize n = r.input_.size();
            if (r.pos_ < n && static_cast<u8>(p[r.pos_]) <= 0x20u) r.skip_ws();
            if (r.pos_ >= n) [[unlikely]] {
                r.fail_here(JsonErrorCode::UnexpectedEof, "expected string");
                return false;
            }
            if (p[r.pos_] != '"') [[unlikely]] {
                r.fail_here(JsonErrorCode::ExpectedString, "expected string");
                return false;
            }
            if (n - r.pos_ >= 17) [[likely]] {
                const usize len = scan_short_string_len_interior(p + r.pos_);
                if (len < 16) [[likely]] {
                    out_v = StrView(p + r.pos_ + 1, len);
                    r.pos_ += len + 2;
                    return true;
                }
            }
            const usize quote_pos = r.pos_;
            ++r.pos_;
            const usize content_start = r.pos_;
            if (!r.scan_string_chunk(quote_pos)) return false;
            if (p[r.pos_] == '"') [[likely]] {
                out_v = StrView(p + content_start, r.pos_ - content_start);
                ++r.pos_;
                return true;
            }
            if (!r.unescape_string_tail(quote_pos, content_start, scratch_s)) return false;
            out_v = scratch_s.view();
            return true;
        }
    };

    return Slow::run(*this, out, scratch);
}

bool JsonReader::skip_string() noexcept {
    if (has_error()) return false;
    if (pos_ >= input_.size() || input_[pos_] != '"') {
        fail_here(JsonErrorCode::ExpectedString, "expected string");
        return false;
    }
    const usize quote_pos = pos_;
    ++pos_;

    for (;;) {
        if (!scan_string_chunk(quote_pos)) return false;
        if (input_[pos_] == '"') {
            ++pos_;
            return true;
        }

        const usize esc_pos = pos_;
        ++pos_;
        if (pos_ >= input_.size()) {
            fail(JsonErrorCode::UnexpectedEof, esc_pos, "unterminated escape sequence");
            return false;
        }
        const char esc = input_[pos_++];
        switch (esc) {
            case '"':
            case '\\':
            case '/':
            case 'b':
            case 'f':
            case 'n':
            case 'r':
            case 't': break;
            case 'u': {
                u32 cp = 0;
                if (!parse_hex4(esc_pos, cp)) return false;
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    if (pos_ + 2 > input_.size() || input_[pos_] != '\\' || input_[pos_ + 1] != 'u') {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired high surrogate");
                        return false;
                    }
                    const usize low_esc_pos = pos_;
                    pos_ += 2;
                    u32 low = 0;
                    if (!parse_hex4(low_esc_pos, low)) return false;
                    if (low < 0xDC00u || low > 0xDFFFu) {
                        fail(JsonErrorCode::InvalidSurrogate, esc_pos, "high surrogate not followed by low surrogate");
                        return false;
                    }
                } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                    fail(JsonErrorCode::InvalidSurrogate, esc_pos, "unpaired low surrogate");
                    return false;
                }
                break;
            }
            default: fail(JsonErrorCode::InvalidEscape, esc_pos, "unknown escape sequence"); return false;
        }
    }
}

bool JsonReader::begin_array() noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        usize i = pos_;
        if (i < n && p[i] == ' ') [[unlikely]]
            ++i;
        if (i < n && p[i] == '[' && depth_ < opts_.max_depth) [[likely]] {
            ++depth_;
            pos_ = i + 1;
            return true;
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r) noexcept {
            if (r.has_error()) return false;
            r.skip_ws();
            if (r.pos_ >= r.input_.size()) {
                r.fail_here(JsonErrorCode::UnexpectedEof, "expected '['");
                return false;
            }
            if (r.input_[r.pos_] != '[') {
                r.fail_here(JsonErrorCode::ExpectedArray, "expected '['");
                return false;
            }
            if (r.depth_ >= r.opts_.max_depth) {
                r.fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
                return false;
            }
            ++r.depth_;
            ++r.pos_;
            return true;
        }
    };

    return Slow::run(*this);
}

bool JsonReader::next_array_elem(bool &first) noexcept {
    if (!has_error() && !first) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        const usize i = pos_;
        if (n - i >= 2 && p[i] == ',' && kValidAfterArrayComma[static_cast<u8>(p[i + 1])]) [[likely]] {
            pos_ = i + 1;
            return true;
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, bool &first_v) noexcept {
            if (r.has_error()) [[unlikely]]
                return false;
            const char *const p = r.input_.data();
            const usize n = r.input_.size();
            const char *cur = p + r.pos_;
            const char *const end = p + n;
            skip_ws_ptr(cur, end);
            r.pos_ = static_cast<usize>(cur - p);
            if (cur >= end) [[unlikely]] {
                r.fail_here(JsonErrorCode::UnexpectedEof, "unterminated array");
                return false;
            }
            if (*cur == ']') {
                ++r.pos_;
                if (r.depth_ > 0) --r.depth_;
                first_v = false;
                return false;
            }
            if (first_v) {
                if (*cur == ',') [[unlikely]] {
                    r.fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
                    return false;
                }
                first_v = false;
                return true;
            }
            if (*cur != ',') [[unlikely]] {
                r.fail_here(JsonErrorCode::UnexpectedChar, "expected ',' or ']' in array");
                return false;
            }
            ++cur;
            skip_ws_ptr(cur, end);
            r.pos_ = static_cast<usize>(cur - p);
            if (cur >= end) [[unlikely]] {
                r.fail_here(JsonErrorCode::UnexpectedEof, "unterminated array after ','");
                return false;
            }
            if (*cur == ']') [[unlikely]] {
                r.fail_here(JsonErrorCode::UnexpectedChar, "trailing comma in array");
                return false;
            }
            if (*cur == ',') [[unlikely]] {
                r.fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' in array");
                return false;
            }
            return true;
        }
    };

    return Slow::run(*this, first);
}

bool JsonReader::begin_object() noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        usize i = pos_;
        if (i < n && p[i] == ' ') [[unlikely]]
            ++i;
        if (i < n && p[i] == '{' && depth_ < opts_.max_depth) [[likely]] {
            ++depth_;
            pos_ = i + 1;
            return true;
        }
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r) noexcept {
            if (r.has_error()) return false;
            r.skip_ws();
            if (r.pos_ >= r.input_.size()) {
                r.fail_here(JsonErrorCode::UnexpectedEof, "expected '{'");
                return false;
            }
            if (r.input_[r.pos_] != '{') {
                r.fail_here(JsonErrorCode::ExpectedObject, "expected '{'");
                return false;
            }
            if (r.depth_ >= r.opts_.max_depth) {
                r.fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
                return false;
            }
            ++r.depth_;
            ++r.pos_;
            return true;
        }
    };

    return Slow::run(*this);
}

bool JsonReader::next_object_key(bool &first, String &key) noexcept {
    if (!has_error()) [[likely]] {
        const char *const p = input_.data();
        const usize n = input_.size();
        const usize i = pos_;
        if (i < n) [[likely]] {
            const char c = p[i];
            if (c == '}') {
                pos_ = i + 1;
                if (depth_ > 0) --depth_;
                first = false;
                return false;
            }
            const char *cur = p + i;
            if (!first) {
                if (c == ',' && n - i >= 19 && cur[1] == '"' && detail::StringBufAccess::is_short(key)) [[likely]] {
                    const char *q = cur + 1;
                    if (try_parse_sso_string_interior(q, key) && *q == ':') [[likely]] {
                        pos_ = static_cast<usize>(q - p) + 1;
                        return true;
                    }
                }
            } else if (c == '"' && n - i >= 18 && detail::StringBufAccess::is_short(key)) [[likely]] {
                const char *q = cur;
                if (try_parse_sso_string_interior(q, key) && *q == ':') [[likely]] {
                    first = false;
                    pos_ = static_cast<usize>(q - p) + 1;
                    return true;
                }
            }
        }
    }
    usize ignored_start = 0;
    return next_object_key_with_offset(first, key, ignored_start);
}

bool JsonReader::next_object_key_with_offset(bool &first, String &key, usize &key_start) noexcept {
    key_start = 0;
    if (has_error()) [[unlikely]]
        return false;
    const char *const p = input_.data();
    const char *cur = p + pos_;
    const char *const end = p + input_.size();
    skip_ws_ptr(cur, end);
    if (cur >= end) [[unlikely]] {
        pos_ = static_cast<usize>(cur - p);
        fail_here(JsonErrorCode::UnexpectedEof, "unterminated object");
        return false;
    }
    if (*cur == '}') {
        pos_ = static_cast<usize>(cur - p) + 1;
        if (depth_ > 0) --depth_;
        first = false;
        return false;
    }
    if (first) {
        first = false;
    } else {
        if (*cur != ',') [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedChar, "expected ',' or '}' in object");
            return false;
        }
        ++cur;
        skip_ws_ptr(cur, end);
        if (cur >= end) [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated object after ','");
            return false;
        }
        if (*cur == '}') [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedChar, "trailing comma in object");
            return false;
        }
    }
    if (*cur != '"') [[unlikely]] {
        pos_ = static_cast<usize>(cur - p);
        fail_here(JsonErrorCode::ExpectedString, "expected object key string");
        return false;
    }
    key_start = static_cast<usize>(cur - p) + 1;
    // Fast path for <=15B unescaped ASCII key immediately followed by ':' (17B string + 1B ':' = 18B).
    if (detail::StringBufAccess::is_short(key) && end - cur >= 18) [[likely]] {
        const char *q = cur;
        if (try_parse_sso_string_interior(q, key)) [[likely]] {
            if (*q == ':') [[likely]] {
                pos_ = static_cast<usize>(q - p) + 1;
                return true;
            }
            cur = q;
            skip_ws_ptr(cur, end);
            pos_ = static_cast<usize>(cur - p);
            if (cur >= end) [[unlikely]] {
                fail_here(JsonErrorCode::UnexpectedEof, "expected ':' after object key");
                return false;
            }
            if (*cur != ':') [[unlikely]] {
                fail_here(JsonErrorCode::UnexpectedChar, "expected ':' after object key");
                return false;
            }
            ++pos_;
            return true;
        }
    }
    pos_ = static_cast<usize>(cur - p);
    if (!read_string(key)) return false;
    cur = p + pos_;
    skip_ws_ptr(cur, end);
    pos_ = static_cast<usize>(cur - p);
    if (cur >= end) [[unlikely]] {
        fail_here(JsonErrorCode::UnexpectedEof, "expected ':' after object key");
        return false;
    }
    if (*cur != ':') [[unlikely]] {
        fail_here(JsonErrorCode::UnexpectedChar, "expected ':' after object key");
        return false;
    }
    ++pos_;
    return true;
}

[[gnu::noinline]] bool JsonReader::next_object_key_view_slow(bool &first, StrView &key, usize &key_start, String &scratch) noexcept {
    key_start = 0;
    if (has_error()) [[unlikely]]
        return false;
    const char *const p = input_.data();
    const char *cur = p + pos_;
    const char *const end = p + input_.size();
    skip_ws_ptr(cur, end);
    if (cur >= end) [[unlikely]] {
        pos_ = static_cast<usize>(cur - p);
        fail_here(JsonErrorCode::UnexpectedEof, "unterminated object");
        return false;
    }
    if (*cur == '}') {
        pos_ = static_cast<usize>(cur - p) + 1;
        if (depth_ > 0) --depth_;
        first = false;
        return false;
    }
    if (first) {
        first = false;
    } else {
        if (*cur != ',') [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedChar, "expected ',' or '}' in object");
            return false;
        }
        ++cur;
        skip_ws_ptr(cur, end);
        if (cur >= end) [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated object after ','");
            return false;
        }
        if (*cur == '}') [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedChar, "trailing comma in object");
            return false;
        }
    }
    if (*cur != '"') [[unlikely]] {
        pos_ = static_cast<usize>(cur - p);
        fail_here(JsonErrorCode::ExpectedString, "expected object key string");
        return false;
    }
    key_start = static_cast<usize>(cur - p) + 1;
    if (end - cur >= 18) [[likely]] {
        const usize len = scan_short_string_len_interior(cur);
        if (len < 16) [[likely]] {
            key = StrView(cur + 1, len);
            const char *const q = cur + len + 2;
            if (*q == ':') [[likely]] {
                pos_ = static_cast<usize>(q - p) + 1;
                return true;
            }
            cur = q;
            goto check_colon;
        }
    }
    {
        const usize quote_pos = static_cast<usize>(cur - p);
        pos_ = quote_pos + 1;
        const usize content_start = pos_;
        if (!scan_string_chunk(quote_pos)) return false;
        if (p[pos_] == '"') [[likely]] {
            key = StrView(p + content_start, pos_ - content_start);
            ++pos_;
        } else {
            if (!unescape_string_tail(quote_pos, content_start, scratch)) return false;
            key = scratch.view();
        }
        cur = p + pos_;
    }
check_colon:
    if (cur < end && *cur == ':') [[likely]] {
        pos_ = static_cast<usize>(cur - p) + 1;
        return true;
    }
    const ArraySepResult col = advance_colon_slow(cur, end);
    pos_ = static_cast<usize>(col.next - p);
    if (col.status < 0) [[unlikely]] {
        fail_here(col.err_code, col.err_msg);
        return false;
    }
    return true;
}

bool JsonReader::next_object_key_view(bool &first, StrView &key, String &scratch) noexcept {
    if (!has_error()) [[likely]] {
        usize unused_start = 0;
        const int rc = try_next_object_key_view_interior<false>(input_, pos_, depth_, first, key, unused_start);
        if (rc >= 0) [[likely]]
            return rc != 0;
    }

    struct Slow {
        [[gnu::noinline]] static bool run(JsonReader &r, bool &first_v, StrView &key_v, String &scratch_s) {
            usize ignored_start = 0;
            return r.next_object_key_view_slow(first_v, key_v, ignored_start, scratch_s);
        }
    };

    return Slow::run(*this, first, key, scratch);
}

bool JsonReader::next_object_key_view_with_offset(bool &first, StrView &key, usize &key_start, String &scratch) noexcept {
    if (!has_error()) [[likely]] {
        const int rc = try_next_object_key_view_interior<true>(input_, pos_, depth_, first, key, key_start);
        if (rc >= 0) [[likely]]
            return rc != 0;
    }
    return next_object_key_view_slow(first, key, key_start, scratch);
}

bool JsonReader::skip_value() noexcept {
    if (has_error()) return false;
    const char *const p = input_.data();
    const usize n = input_.size();
    const char *const end = p + n;
    auto ws = [&]() noexcept {
        const char *cur = p + pos_;
        skip_ws_ptr(cur, end);
        pos_ = static_cast<usize>(cur - p);
    };
    // Frame byte: bit 0 = Object(1)/Array(0), bit 1 = has_elements.
    SmallVec<u8, 64> stack;
    bool expecting_value = true;
    for (;;) {
        if (expecting_value) {
            ws();
            if (pos_ >= n) {
                fail_here(JsonErrorCode::UnexpectedEof, "expected JSON value");
                return false;
            }
            const char c = p[pos_];
            if (c == '[') {
                if (depth_ >= opts_.max_depth) {
                    fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
                    return false;
                }
                ++depth_;
                ++pos_;
                stack.push_back(0x00u);
                expecting_value = false;
            } else if (c == '{') {
                if (depth_ >= opts_.max_depth) {
                    fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
                    return false;
                }
                ++depth_;
                ++pos_;
                stack.push_back(0x01u);
                expecting_value = false;
            } else if (c == '"') {
                if (!skip_string()) return false;
                expecting_value = false;
            } else if (c == 'n') {
                if (!read_null()) return false;
                expecting_value = false;
            } else if (c == 't' || c == 'f') {
                bool ignored = false;
                if (!read_bool(ignored)) return false;
                expecting_value = false;
            } else if (c == '-' || is_digit(c)) {
                ParsedNumber num{};
                if (!scan_number_fast(num, JsonErrorCode::InvalidNumber)) return false;
                expecting_value = false;
            } else if (c == '+' || c == '.' || c == 'N' || c == 'I') {
                fail_here(JsonErrorCode::InvalidNumber, "invalid number");
                return false;
            } else {
                fail_here(JsonErrorCode::UnexpectedChar, "unexpected character while parsing value");
                return false;
            }
        }

        if (stack.empty()) return true;

        ws();
        if (pos_ >= n) {
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated container");
            return false;
        }
        u8 &top = stack.back();
        const bool is_obj = (top & 0x01u) != 0;
        const bool is_first = (top & 0x02u) == 0;
        const char close = is_obj ? '}' : ']';

        if (p[pos_] == close) {
            ++pos_;
            if (depth_ > 0) --depth_;
            stack.pop_back();
            continue;
        }
        if (!is_first) {
            if (p[pos_] != ',') {
                fail_here(JsonErrorCode::UnexpectedChar, is_obj ? "expected ',' or '}' in object" : "expected ',' or ']' in array");
                return false;
            }
            ++pos_;
            ws();
            if (pos_ >= n) {
                fail_here(JsonErrorCode::UnexpectedEof, "unterminated container after ','");
                return false;
            }
            if (p[pos_] == close) {
                fail_here(JsonErrorCode::UnexpectedChar, is_obj ? "trailing comma in object" : "trailing comma in array");
                return false;
            }
        } else {
            if (!is_obj && p[pos_] == ',') {
                fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
                return false;
            }
            top |= 0x02u;
        }
        if (is_obj) {
            if (p[pos_] != '"') {
                fail_here(JsonErrorCode::ExpectedString, "expected object key string");
                return false;
            }
            if (!skip_string()) return false;
            ws();
            if (pos_ >= n) {
                fail_here(JsonErrorCode::UnexpectedEof, "expected ':' after object key");
                return false;
            }
            if (p[pos_] != ':') {
                fail_here(JsonErrorCode::UnexpectedChar, "expected ':' after object key");
                return false;
            }
            ++pos_;
        }
        expecting_value = true;
    }
}

bool JsonReader::read_raw_value(StrView &out) noexcept {
    if (has_error()) return false;
    skip_ws();
    const usize start = pos_;
    if (!skip_value()) return false;
    out = StrView(input_.data() + start, pos_ - start);
    return true;
}

bool JsonReader::read_dom(Json &out) noexcept {
    if (has_error()) [[unlikely]]
        return false;
    const char *const p = input_.data();
    const char *cur = p + pos_;
    const char *const end = p + input_.size();
    skip_ws_ptr(cur, end);
    pos_ = static_cast<usize>(cur - p);
    if (cur >= end) [[unlikely]] {
        fail_here(JsonErrorCode::UnexpectedEof, "expected JSON value");
        return false;
    }
    const char c = *cur;
    if (c == 'n') {
        if (end - cur >= 4 && __builtin_memcmp(cur, "null", 4) == 0) [[likely]] {
            pos_ = static_cast<usize>(cur - p) + 4;
            out = Json(nullptr);
            return true;
        }
        if (!read_null()) return false;
        out = Json(nullptr);
        return true;
    }
    if (c == 't' || c == 'f') {
        bool b = false;
        if (!read_bool(b)) return false;
        out = Json(b);
        return true;
    }
    if (c == '"') {
        String s;
        if (end - cur >= 17 && try_parse_sso_string_interior(cur, s)) [[likely]] {
            pos_ = static_cast<usize>(cur - p);
            out = Json(loia::move(s));
            return true;
        }
        if (!read_string(s)) return false;
        out = Json(loia::move(s));
        return true;
    }
    if (c == '-' || is_digit(c)) {
        struct TopNum {
            [[gnu::noinline]] static bool run(JsonReader &r, const char *p, const char *cur, const char *end, Json &out_v) {
                if (end - cur >= 24) [[likely]] {
                    const FastDomNumber dn = try_parse_dom_number_interior(cur, end);
                    if (dn.kind != FastDomNumber::Kind::None) [[likely]] {
                        r.pos_ = static_cast<usize>(cur - p);
                        if (dn.kind == FastDomNumber::Kind::Int) {
                            out_v = Json(dn.val.i);
                        } else {
                            out_v = Json(dn.val.d);
                        }
                        return true;
                    }
                }
                ParsedNumber num{};
                if (!r.scan_number_fast(num, JsonErrorCode::InvalidNumber)) return false;
                if (!num.span.has_frac && !num.span.has_exp && !num.mag_overflow) {
                    constexpr u64 kI64Max = 0x7FFFFFFFFFFFFFFFULL;
                    constexpr u64 kI64MinMag = 0x8000000000000000ULL;
                    if (num.span.has_minus) {
                        if (num.mag <= kI64MinMag) {
                            out_v = Json(static_cast<i64>(0ULL - num.mag));
                            return true;
                        }
                    } else {
                        if (num.mag <= kI64Max) {
                            out_v = Json(static_cast<i64>(num.mag));
                            return true;
                        }
                        out_v = Json(num.mag);
                        return true;
                    }
                }
                f64 dv = 0.0;
                if (!num.f_truncated && eisel_lemire_f64(num.f_mantissa, num.f_exp10, num.span.has_minus, dv)) [[likely]] {
                    out_v = Json(dv);
                    return true;
                }
                if (!r.parse_f64_span(num.span, dv)) return false;
                out_v = Json(dv);
                return true;
            }
        };

        return TopNum::run(*this, p, cur, end, out);
    }
    if (c == '[') {
        if (depth_ >= opts_.max_depth) [[unlikely]] {
            fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
            return false;
        }
        ++depth_;
        ++cur;
        skip_ws_ptr(cur, end);
        if (cur >= end) [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated array");
            return false;
        }
        JsonArray arr;
        if (*cur == ']') {
            pos_ = static_cast<usize>(cur - p) + 1;
            if (depth_ > 0) --depth_;
            out = Json(loia::move(arr));
            return true;
        }
        if (*cur == ',') [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
            return false;
        }
        for (;;) {
            const char ch = *cur;
            if (ch == '-' || is_digit(ch)) {
                if (end - cur >= 24) [[likely]] {
                    const FastDomNumber dn = try_parse_dom_number_interior(cur, end);
                    if (dn.kind != FastDomNumber::Kind::None) [[likely]] {
                        if (dn.kind == FastDomNumber::Kind::Int) {
                            loia::ignore = arr.emplace_back(static_cast<i64>(dn.val.i));
                        } else {
                            loia::ignore = arr.emplace_back(static_cast<f64>(dn.val.d));
                        }
                        goto dom_arr_sep;
                    }
                }
            } else if (ch == '"') {
                if (end - cur >= 17) [[likely]] {
                    String s;
                    if (try_parse_sso_string_interior(cur, s)) [[likely]] {
                        loia::ignore = arr.emplace_back(loia::move(s));
                        goto dom_arr_sep;
                    }
                }
            } else if (ch == 't') {
                if (end - cur >= 4 && __builtin_memcmp(cur, "true", 4) == 0) [[likely]] {
                    cur += 4;
                    loia::ignore = arr.emplace_back(true);
                    goto dom_arr_sep;
                }
            } else if (ch == 'f') {
                if (end - cur >= 5 && __builtin_memcmp(cur, "false", 5) == 0) [[likely]] {
                    cur += 5;
                    loia::ignore = arr.emplace_back(false);
                    goto dom_arr_sep;
                }
            } else if (ch == 'n') {
                if (end - cur >= 4 && __builtin_memcmp(cur, "null", 4) == 0) [[likely]] {
                    cur += 4;
                    loia::ignore = arr.emplace_back(nullptr);
                    goto dom_arr_sep;
                }
            }
            {
                pos_ = static_cast<usize>(cur - p);
                Json &slot = arr.emplace_back();
                if (!read_dom(slot)) return false;
                cur = p + pos_;
            }
        dom_arr_sep:
            if (end - cur >= 2 && *cur == ',' && kValidAfterArrayComma[static_cast<u8>(cur[1])]) [[likely]] {
                ++cur;
                continue;
            }
            const ArraySepResult sep = advance_array_sep_slow(cur, end);
            cur = sep.next;
            if (sep.status > 0) continue;
            pos_ = static_cast<usize>(cur - p);
            if (sep.status == 0) {
                if (depth_ > 0) --depth_;
                break;
            }
            fail_here(sep.err_code, sep.err_msg);
            return false;
        }
        out = Json(loia::move(arr));
        return true;
    }
    if (c == '{') {
        if (depth_ >= opts_.max_depth) [[unlikely]] {
            fail_here(JsonErrorCode::DepthExceeded, "maximum nesting depth exceeded");
            return false;
        }
        ++depth_;
        ++cur;
        skip_ws_ptr(cur, end);
        if (cur >= end) [[unlikely]] {
            pos_ = static_cast<usize>(cur - p);
            fail_here(JsonErrorCode::UnexpectedEof, "unterminated object");
            return false;
        }
        JsonObject obj;
        if (*cur == '}') {
            pos_ = static_cast<usize>(cur - p) + 1;
            if (depth_ > 0) --depth_;
            if (opts_.sort_keys) obj.sort_keys();
            out = Json(loia::move(obj));
            return true;
        }
        String key;
        for (;;) {
            if (*cur != '"') [[unlikely]] {
                pos_ = static_cast<usize>(cur - p);
                fail_here(JsonErrorCode::ExpectedString, "expected object key string");
                return false;
            }
            if (detail::StringBufAccess::is_short(key) && end - cur >= 18 && try_parse_sso_string_interior(cur, key)) [[likely]] {
                if (*cur == ':') [[likely]] {
                    ++cur;
                    goto dom_after_colon;
                }
            } else {
                pos_ = static_cast<usize>(cur - p);
                if (!read_string(key)) return false;
                cur = p + pos_;
                if (cur < end && *cur == ':') [[likely]] {
                    ++cur;
                    goto dom_after_colon;
                }
            }
            {
                const ArraySepResult col = advance_colon_slow(cur, end);
                if (col.status < 0) [[unlikely]] {
                    pos_ = static_cast<usize>(col.next - p);
                    fail_here(col.err_code, col.err_msg);
                    return false;
                }
                cur = col.next;
            }
        dom_after_colon:
            skip_ws_ptr(cur, end);
            if (cur >= end) [[unlikely]] {
                pos_ = static_cast<usize>(cur - p);
                fail_here(JsonErrorCode::UnexpectedEof, "expected JSON value");
                return false;
            }
            const char ch = *cur;
            if (ch == '-' || is_digit(ch)) {
                if (end - cur >= 24) [[likely]] {
                    const FastDomNumber dn = try_parse_dom_number_interior(cur, end);
                    if (dn.kind != FastDomNumber::Kind::None) [[likely]] {
                        if (dn.kind == FastDomNumber::Kind::Int) {
                            obj.push_back(loia::move(key), Json(dn.val.i));
                        } else {
                            obj.push_back(loia::move(key), Json(dn.val.d));
                        }
                        goto dom_obj_sep;
                    }
                }
            } else if (ch == '"') {
                if (end - cur >= 17) [[likely]] {
                    String s;
                    if (try_parse_sso_string_interior(cur, s)) [[likely]] {
                        obj.push_back(loia::move(key), Json(loia::move(s)));
                        goto dom_obj_sep;
                    }
                }
            } else if (ch == 't') {
                if (end - cur >= 4 && __builtin_memcmp(cur, "true", 4) == 0) [[likely]] {
                    cur += 4;
                    obj.push_back(loia::move(key), Json(true));
                    goto dom_obj_sep;
                }
            } else if (ch == 'f') {
                if (end - cur >= 5 && __builtin_memcmp(cur, "false", 5) == 0) [[likely]] {
                    cur += 5;
                    obj.push_back(loia::move(key), Json(false));
                    goto dom_obj_sep;
                }
            } else if (ch == 'n') {
                if (end - cur >= 4 && __builtin_memcmp(cur, "null", 4) == 0) [[likely]] {
                    cur += 4;
                    obj.push_back(loia::move(key), Json(nullptr));
                    goto dom_obj_sep;
                }
            }
            {
                pos_ = static_cast<usize>(cur - p);
                Json val;
                if (!read_dom(val)) return false;
                obj.push_back(loia::move(key), loia::move(val));
                cur = p + pos_;
            }
        dom_obj_sep:
            if (end - cur >= 2 && *cur == ',' && cur[1] == '"') [[likely]] {
                ++cur;
                continue;
            }
            const ArraySepResult sep = advance_object_sep_slow(cur, end);
            cur = sep.next;
            if (sep.status > 0) continue;
            pos_ = static_cast<usize>(cur - p);
            if (sep.status == 0) {
                if (depth_ > 0) --depth_;
                break;
            }
            fail_here(sep.err_code, sep.err_msg);
            return false;
        }
        if (opts_.sort_keys) {
            obj.sort_keys();
        } else {
            obj.deduplicate();
        }
        out = Json(loia::move(obj));
        return true;
    }
    if (c == '+' || c == '.' || c == 'N' || c == 'I') {
        fail_here(JsonErrorCode::InvalidNumber, "invalid number");
        return false;
    }
    fail_here(JsonErrorCode::UnexpectedChar, "unexpected character while parsing value");
    return false;
}

// --- Fast cursor & reflection runtime internals ---

namespace detail {

struct JsonFastAccess {
    [[gnu::noinline]] static void session_enter(JsonWriter &w) noexcept {
        if (!w.cur_.pos) w.attach_cursor();
        ++w.fast_depth_;
    }

    [[gnu::noinline]] static void session_exit(JsonWriter &w) noexcept {
        --w.fast_depth_;
        if (w.fast_depth_ == 0 && w.cur_.pos) {
            // Keep output synced so view() const is purely read-only, and clear cur_ so direct StrBuf fast paths never see a stale cursor.
            StringBufAccess::sync(StrBufAccess::buffer(*w.out_), w.cur_);
            w.cur_ = {};
        }
    }

    struct WriterSession {
        JsonWriter &w;

        explicit WriterSession(JsonWriter &writer) noexcept : w(writer) { session_enter(w); }

        ~WriterSession() noexcept { session_exit(w); }
    };

    // Suspends an active cursor session around user callbacks (JsonCodec::write) so nested writes
    // and direct external StrBuf observations/mutations cannot leave a dangling cursor.
    struct SuspendSession {
        JsonWriter &w;
        u32 saved_depth = 0;

        explicit SuspendSession(JsonWriter &writer) noexcept : w(writer) {
            detach(w);
            saved_depth = loia::exchange(w.fast_depth_, 0);
        }

        ~SuspendSession() noexcept {
            detach(w);
            w.fast_depth_ = saved_depth;
            if (saved_depth > 0) {
                w.attach_cursor();
            }
        }
    };

    static inline void detach(JsonWriter &w) noexcept {
        if (w.cur_.pos) {
            StringBufAccess::sync(StrBufAccess::buffer(*w.out_), w.cur_);
            w.cur_ = {};
        }
    }

    static inline void ensure_space(JsonWriter &w, usize need) {
        if (static_cast<usize>(w.cur_.end - w.cur_.pos) < need) [[unlikely]] {
            w.grow_cursor(need);
        }
    }

    static inline void put_char(JsonWriter &w, char ch) {
        ensure_space(w, 1);
        *w.cur_.pos++ = ch;
    }

    static inline void put_bytes(JsonWriter &w, const char *s, usize n) {
        if (n == 0) return;
        ensure_space(w, n);
        __builtin_memcpy(w.cur_.pos, s, n);
        w.cur_.pos += n;
    }

    static inline void put_repeat(JsonWriter &w, usize count, char ch) {
        if (count == 0) return;
        ensure_space(w, count);
        loia::mem_set(w.cur_.pos, static_cast<unsigned char>(ch), count);
        w.cur_.pos += count;
    }

    static inline bool aliases_output(const JsonWriter &w, StrView sv) noexcept {
        if (!sv.data() || sv.empty()) return false;
        if (w.cur_.pos) {
            const uptr lo = reinterpret_cast<uptr>(w.cur_.base);
            const uptr hi = reinterpret_cast<uptr>(w.cur_.pos) + 1;
            const uptr p_lo = reinterpret_cast<uptr>(sv.data());
            const uptr p_hi = p_lo + sv.size();
            return p_lo < hi && p_hi > lo;
        }
        return view_aliases_string(sv, w.out_->str());
    }

    static inline void write_indent_cur(JsonWriter &w, usize depth) {
        if (w.opts_.indent > 0 && depth > 0) {
            put_repeat(w, depth * static_cast<usize>(w.opts_.indent), ' ');
        }
    }

    static inline void before_value_cur(JsonWriter &w) {
        if (w.stack_.empty()) return;
        if ((w.stack_.back() & 0x01u) != 0) {
            detail::debug_assert(w.after_key_);
        }
        if (w.after_key_) {
            w.after_key_ = false;
            return;
        }
        u8 &top = w.stack_.back();
        if ((top & 0x02u) != 0) {
            put_char(w, ',');
            if (w.opts_.indent >= 0) {
                put_char(w, '\n');
                write_indent_cur(w, w.stack_.size());
            }
        } else {
            top |= 0x02u;
            if (w.opts_.indent >= 0) {
                put_char(w, '\n');
                write_indent_cur(w, w.stack_.size());
            }
        }
    }

    static inline void put_char_nl_indent(JsonWriter &w, char ch, usize spaces) {
        if (spaces <= 16) [[likely]] {
            ensure_space(w, 18);
            char *dst = w.cur_.pos;
            dst[0] = ch;
            dst[1] = '\n';
            __builtin_memcpy(dst + 2, &kRepeatSpace, 8);
            __builtin_memcpy(dst + 10, &kRepeatSpace, 8);
            w.cur_.pos = dst + 2 + spaces;
            return;
        }
        ensure_space(w, 2 + spaces);
        char *dst = w.cur_.pos;
        dst[0] = ch;
        dst[1] = '\n';
        loia::mem_set(dst + 2, ' ', spaces);
        w.cur_.pos = dst + 2 + spaces;
    }

    static inline void put_nl_indent_char(JsonWriter &w, usize spaces, char ch) {
        if (spaces <= 16) [[likely]] {
            ensure_space(w, 18);
            char *dst = w.cur_.pos;
            dst[0] = '\n';
            __builtin_memcpy(dst + 1, &kRepeatSpace, 8);
            __builtin_memcpy(dst + 9, &kRepeatSpace, 8);
            dst[1 + spaces] = ch;
            w.cur_.pos = dst + 2 + spaces;
            return;
        }
        ensure_space(w, 2 + spaces);
        char *dst = w.cur_.pos;
        dst[0] = '\n';
        loia::mem_set(dst + 1, ' ', spaces);
        dst[1 + spaces] = ch;
        w.cur_.pos = dst + 2 + spaces;
    }

    static inline char *write_ascii_escape_to(char *dst, u8 c) noexcept {
        const u8 esc = kEscapeSuffix[c];
        if (esc != 0) [[likely]] {
            dst[0] = '\\';
            dst[1] = static_cast<char>(esc);
            return dst + 2;
        }
        dst[0] = '\\';
        dst[1] = 'u';
        dst[2] = '0';
        dst[3] = '0';
        dst[4] = kLowerHex[c >> 4];
        dst[5] = kLowerHex[c & 0x0Fu];
        return dst + 6;
    }

    static usize write_utf8_run_cur(JsonWriter &w, const char *p, usize n, usize i, char *dst) {
        char *cur_end = w.cur_.end;
        do {
            const auto decoded = utf8::decode_next(StrView(p, n), i);
            if (decoded.valid) [[likely]] {
                if (decoded.len == 3)
                    __builtin_memcpy(dst, p + i, 3);
                else if (decoded.len == 2)
                    __builtin_memcpy(dst, p + i, 2);
                else
                    __builtin_memcpy(dst, p + i, 4);
                dst += decoded.len;
            } else {
                if (static_cast<usize>(cur_end - dst) < (n - i - decoded.len) + 4) [[unlikely]] {
                    w.cur_.pos = dst;
                    ensure_space(w, (n - i - decoded.len) + 64);
                    dst = w.cur_.pos;
                    cur_end = w.cur_.end;
                }
                dst += utf8::encode(0xFFFD, dst);
            }
            i += decoded.len;
        } while (i < n && static_cast<u8>(p[i]) >= 0x80u);
        w.cur_.pos = dst;
        return i;
    }

    static void write_escaped_string_cur(JsonWriter &w, StrView s) {
        const char *const p = s.data();
        const usize n = s.size();
        const bool esc_slash = w.opts_.escape_slash;
        const bool esc_del = w.opts_.escape_del;
        const bool repair = w.opts_.repair_invalid_utf8;

        ensure_space(w, n + 2);
        char *dst = w.cur_.pos;
        char *cur_end = w.cur_.end;
        *dst++ = '"';

        usize i = 0;
        if (!esc_slash && !esc_del) [[likely]] {
            // Single-pass copy-while-scanning fast path; maintains invariant: cur_end - dst >= (n - i) + 1.
#if defined(__AVX2__)
            if (n >= 32) {
                const __m256i v20_256 = _mm256_set1_epi8(0x20);
                const __m256i vq_256 = _mm256_set1_epi8('"');
                const __m256i vb_256 = _mm256_set1_epi8('\\');
                while (i < n) {
                    u32 mask = 0;
                    __m256i vchunk;
                    while (i + 64 <= n) {
                        const __m256i v0 = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + i));
                        const __m256i v1 = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + i + 32));
                        const __m256i m0 = _mm256_or_si256(_mm256_cmpgt_epi8(v20_256, v0),
                                                           _mm256_or_si256(_mm256_cmpeq_epi8(v0, vq_256), _mm256_cmpeq_epi8(v0, vb_256)));
                        const __m256i m1 = _mm256_or_si256(_mm256_cmpgt_epi8(v20_256, v1),
                                                           _mm256_or_si256(_mm256_cmpeq_epi8(v1, vq_256), _mm256_cmpeq_epi8(v1, vb_256)));
                        if (_mm256_movemask_epi8(_mm256_or_si256(m0, m1)) == 0) [[likely]] {
                            _mm256_storeu_si256(reinterpret_cast<__m256i *>(dst), v0);
                            _mm256_storeu_si256(reinterpret_cast<__m256i *>(dst + 32), v1);
                            i += 64;
                            dst += 64;
                            continue;
                        }
                        mask = static_cast<u32>(_mm256_movemask_epi8(m0));
                        if (mask != 0) {
                            vchunk = v0;
                        } else {
                            _mm256_storeu_si256(reinterpret_cast<__m256i *>(dst), v0);
                            i += 32;
                            dst += 32;
                            vchunk = v1;
                            mask = static_cast<u32>(_mm256_movemask_epi8(m1));
                        }
                        goto drain_avx2_chunk;
                    }
                    while (i + 32 <= n) {
                        const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + i));
                        const __m256i m = _mm256_or_si256(_mm256_cmpgt_epi8(v20_256, v),
                                                          _mm256_or_si256(_mm256_cmpeq_epi8(v, vq_256), _mm256_cmpeq_epi8(v, vb_256)));
                        mask = static_cast<u32>(_mm256_movemask_epi8(m));
                        if (mask == 0) [[likely]] {
                            _mm256_storeu_si256(reinterpret_cast<__m256i *>(dst), v);
                            i += 32;
                            dst += 32;
                            continue;
                        }
                        vchunk = v;
                        goto drain_avx2_chunk;
                    }
                    break;

                drain_avx2_chunk:
                    _mm256_storeu_si256(reinterpret_cast<__m256i *>(dst), vchunk);
                    const usize chunk_start = i;
                    const usize chunk_end = i + 32;
                    unsigned bit = static_cast<unsigned>(__builtin_ctz(mask));
                    dst += bit;
                    i += bit;
                    for (;;) {
                        const usize target = chunk_start + bit;
                        while (i < target) {
                            *dst++ = p[i++];
                        }
                        const u8 c = static_cast<u8>(p[i]);
                        if (c < 0x80u) [[likely]] {
                            if (static_cast<usize>(cur_end - dst) < (n - i) + 7) [[unlikely]] {
                                w.cur_.pos = dst;
                                ensure_space(w, (n - i) + 64);
                                dst = w.cur_.pos;
                                cur_end = w.cur_.end;
                            }
                            dst = write_ascii_escape_to(dst, c);
                            ++i;
                            mask &= mask - 1u;
                        } else if (!repair) {
                            do {
                                *dst++ = p[i++];
                            } while (i < n && static_cast<u8>(p[i]) >= 0x80u);
                            if (i >= chunk_end) break;
                            mask &= ~((u32{1} << static_cast<unsigned>(i - chunk_start)) - 1u);
                        } else {
                            i = write_utf8_run_cur(w, p, n, i, dst);
                            dst = w.cur_.pos;
                            cur_end = w.cur_.end;
                            if (i >= chunk_end) break;
                            mask &= ~((u32{1} << static_cast<unsigned>(i - chunk_start)) - 1u);
                        }
                        if (mask == 0) break;
                        bit = static_cast<unsigned>(__builtin_ctz(mask));
                    }
                    while (i < chunk_end) {
                        *dst++ = p[i++];
                    }
                }
            }
#endif
#if defined(__SSE2__)
            if (i + 16 <= n) {
                const __m128i v20 = _mm_set1_epi8(0x20);
                const __m128i vq = _mm_set1_epi8('"');
                const __m128i vb = _mm_set1_epi8('\\');
                while (i < n) {
                    unsigned mask = 0;
                    __m128i vchunk;
#if !defined(__AVX2__)
                    while (i + 32 <= n) {
                        const __m128i v0 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + i));
                        const __m128i v1 = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + i + 16));
                        const __m128i m0 =
                            _mm_or_si128(_mm_cmplt_epi8(v0, v20), _mm_or_si128(_mm_cmpeq_epi8(v0, vq), _mm_cmpeq_epi8(v0, vb)));
                        const __m128i m1 =
                            _mm_or_si128(_mm_cmplt_epi8(v1, v20), _mm_or_si128(_mm_cmpeq_epi8(v1, vq), _mm_cmpeq_epi8(v1, vb)));
                        if (_mm_movemask_epi8(_mm_or_si128(m0, m1)) == 0) [[likely]] {
                            _mm_storeu_si128(reinterpret_cast<__m128i *>(dst), v0);
                            _mm_storeu_si128(reinterpret_cast<__m128i *>(dst + 16), v1);
                            i += 32;
                            dst += 32;
                            continue;
                        }
                        mask = static_cast<unsigned>(_mm_movemask_epi8(m0));
                        if (mask != 0) {
                            vchunk = v0;
                        } else {
                            _mm_storeu_si128(reinterpret_cast<__m128i *>(dst), v0);
                            i += 16;
                            dst += 16;
                            vchunk = v1;
                            mask = static_cast<unsigned>(_mm_movemask_epi8(m1));
                        }
                        goto drain_sse2_chunk;
                    }
#endif
                    while (i + 16 <= n) {
                        const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p + i));
                        const __m128i m = _mm_or_si128(_mm_cmplt_epi8(v, v20), _mm_or_si128(_mm_cmpeq_epi8(v, vq), _mm_cmpeq_epi8(v, vb)));
                        mask = static_cast<unsigned>(_mm_movemask_epi8(m));
                        if (mask == 0) [[likely]] {
                            _mm_storeu_si128(reinterpret_cast<__m128i *>(dst), v);
                            i += 16;
                            dst += 16;
                            continue;
                        }
                        vchunk = v;
                        goto drain_sse2_chunk;
                    }
                    break;

                drain_sse2_chunk:
                    _mm_storeu_si128(reinterpret_cast<__m128i *>(dst), vchunk);
                    const usize chunk_start = i;
                    const usize chunk_end = i + 16;
                    unsigned bit = static_cast<unsigned>(__builtin_ctz(mask));
                    dst += bit;
                    i += bit;
                    for (;;) {
                        const usize target = chunk_start + bit;
                        while (i < target) {
                            *dst++ = p[i++];
                        }
                        const u8 c = static_cast<u8>(p[i]);
                        if (c < 0x80u) [[likely]] {
                            if (static_cast<usize>(cur_end - dst) < (n - i) + 7) [[unlikely]] {
                                w.cur_.pos = dst;
                                ensure_space(w, (n - i) + 64);
                                dst = w.cur_.pos;
                                cur_end = w.cur_.end;
                            }
                            dst = write_ascii_escape_to(dst, c);
                            ++i;
                            mask &= mask - 1u;
                        } else if (!repair) {
                            do {
                                *dst++ = p[i++];
                            } while (i < n && static_cast<u8>(p[i]) >= 0x80u);
                            if (i >= chunk_end) break;
                            mask &= ~((1u << static_cast<unsigned>(i - chunk_start)) - 1u);
                        } else {
                            i = write_utf8_run_cur(w, p, n, i, dst);
                            dst = w.cur_.pos;
                            cur_end = w.cur_.end;
                            if (i >= chunk_end) break;
                            mask &= ~((1u << static_cast<unsigned>(i - chunk_start)) - 1u);
                        }
                        if (mask == 0) break;
                        bit = static_cast<unsigned>(__builtin_ctz(mask));
                    }
                    while (i < chunk_end) {
                        *dst++ = p[i++];
                    }
                }
            }
#elif defined(__aarch64__)
            const int8x16_t v20 = vdupq_n_s8(0x20);
            const uint8x16_t vq = vdupq_n_u8('"');
            const uint8x16_t vb = vdupq_n_u8('\\');
#endif
            while (i < n) {
#if defined(__aarch64__)
                while (i + 16 <= n) {
                    const uint8x16_t v = vld1q_u8(reinterpret_cast<const u8 *>(p + i));
                    vst1q_u8(reinterpret_cast<u8 *>(dst), v);
                    const uint8x16_t m = vorrq_u8(vcltq_s8(vreinterpretq_s8_u8(v), v20), vorrq_u8(vceqq_u8(v, vq), vceqq_u8(v, vb)));
                    if (vmaxvq_u8(m) == 0) [[likely]] {
                        i += 16;
                        dst += 16;
                        continue;
                    }
                    break;
                }
#endif
                while (i + 8 <= n) {
                    const u64 word = load_u64_unaligned(p + i);
                    __builtin_memcpy(dst, &word, 8);
                    const u64 stop = swar_string_stop(word);
                    if (stop == 0) [[likely]] {
                        i += 8;
                        dst += 8;
                        continue;
                    }
                    const usize adv = static_cast<usize>(__builtin_ctzll(stop)) >> 3;
                    i += adv;
                    dst += adv;
                    goto handle_special_default;
                }
                while (i < n) {
                    const u8 c = static_cast<u8>(p[i]);
                    if (c >= 0x20u && c < 0x80u && c != '"' && c != '\\') [[likely]] {
                        *dst++ = static_cast<char>(c);
                        ++i;
                        continue;
                    }
                    goto handle_special_default;
                }
                break;

            handle_special_default:
                const u8 c = static_cast<u8>(p[i]);
                if (c >= 0x80u) {
                    if (!repair) {
                        do {
                            *dst++ = p[i++];
                        } while (i < n && static_cast<u8>(p[i]) >= 0x80u);
                        continue;
                    }
                    i = write_utf8_run_cur(w, p, n, i, dst);
                    dst = w.cur_.pos;
                    cur_end = w.cur_.end;
                    continue;
                }
                if (static_cast<usize>(cur_end - dst) < (n - i) + 7) [[unlikely]] {
                    w.cur_.pos = dst;
                    ensure_space(w, (n - i) + 64);
                    dst = w.cur_.pos;
                    cur_end = w.cur_.end;
                }
                dst = write_ascii_escape_to(dst, c);
                ++i;
            }
            *dst++ = '"';
            w.cur_.pos = dst;
            return;
        }

        // Slow option path (escape_slash or escape_del enabled).
        while (i < n) {
            const u8 c = static_cast<u8>(p[i]);
            if (c >= 0x20u && c < 0x80u && c != '"' && c != '\\' && (c != '/' || !esc_slash) && (c != 0x7Fu || !esc_del)) {
                *dst++ = static_cast<char>(c);
                ++i;
                continue;
            }
            if (c >= 0x80u) {
                if (!repair) {
                    *dst++ = static_cast<char>(c);
                    ++i;
                    continue;
                }
                i = write_utf8_run_cur(w, p, n, i, dst);
                dst = w.cur_.pos;
                cur_end = w.cur_.end;
                continue;
            }
            if (static_cast<usize>(cur_end - dst) < (n - i) + 7) {
                w.cur_.pos = dst;
                ensure_space(w, (n - i) + 64);
                dst = w.cur_.pos;
                cur_end = w.cur_.end;
            }
            dst = write_ascii_escape_to(dst, c);
            ++i;
        }
        *dst++ = '"';
        w.cur_.pos = dst;
    }

    [[gnu::always_inline]] static inline void sync_known_long(String &buf, char *base_p, char *dst) noexcept {
        if (!buf.is_long() || buf.data() != base_p) __builtin_unreachable();
        StringBufAccess::sync(buf, StringBufAccess::Cursor{base_p, dst, nullptr});
    }

    [[gnu::always_inline]] static inline char *write_u32_lt10000_to(char *dst, u32 uv) noexcept {
        if (uv < 10u) [[likely]] {
            *dst = static_cast<char>('0' + uv);
            return dst + 1;
        }
        if (uv < 100u) [[likely]] {
            const u32 idx = uv * 2u;
            __builtin_memcpy(dst, kDigits100 + idx, 2);
            return dst + 2;
        }
        const u32 hi = uv / 100u;
        const u32 lo = (uv % 100u) * 2u;
        if (hi >= 10u) {
            const u32 hidx = hi * 2u;
            __builtin_memcpy(dst, kDigits100 + hidx, 2);
            __builtin_memcpy(dst + 2, kDigits100 + lo, 2);
            return dst + 4;
        }
        dst[0] = static_cast<char>('0' + hi);
        __builtin_memcpy(dst + 1, kDigits100 + lo, 2);
        return dst + 3;
    }

    // Compact-mode prefix emitter for direct StrBuf fast paths (caller guarantees >= 1 spare byte for ',').
    [[gnu::always_inline]] static inline char *before_value_compact(JsonWriter &w, char *dst) noexcept {
        if (w.after_key_) [[likely]] {
            if (!w.stack_.empty()) [[likely]] {
                w.after_key_ = false;
            }
            return dst;
        }
        if (!w.stack_.empty()) {
            u8 &top = w.stack_.back();
            detail::debug_assert((top & 0x01u) == 0);
            if ((top & 0x02u) != 0) {
                *dst++ = ',';
            } else {
                top |= 0x02u;
            }
        }
        return dst;
    }

    [[gnu::noinline]] static void finish_u64_large(String &buf, char *base_p, char *dst, u64 uv) noexcept {
        dst = write_u64_to(dst, uv);
        sync_known_long(buf, base_p, dst);
    }

    [[gnu::noinline]] static void finish_f64_zmij(String &buf, char *base_p, char *dst, f64 v) noexcept {
        if (!is_finite_f64(v)) [[unlikely]] {
            __builtin_memcpy(dst, "null", 4);
            dst += 4;
        } else {
            dst = detail::charconv::zmij::write_f64(dst, v);
        }
        sync_known_long(buf, base_p, dst);
    }

    [[gnu::noinline]] static void write_literal_slow(JsonWriter &w, const char *lit, usize n) {
        WriterSession sess(w);
        before_value_cur(w);
        put_bytes(w, lit, n);
    }

    [[gnu::noinline]] static void write_i64_slow(JsonWriter &w, i64 v) {
        WriterSession sess(w);
        before_value_cur(w);
        write_i64_cur(w, v);
    }

    [[gnu::noinline]] static void write_u64_slow(JsonWriter &w, u64 v) {
        WriterSession sess(w);
        before_value_cur(w);
        write_u64_cur(w, v);
    }

    [[gnu::noinline]] static void write_f64_slow(JsonWriter &w, f64 v) {
        WriterSession sess(w);
        before_value_cur(w);
        write_f64_cur(w, v);
    }

    [[gnu::noinline]] static void write_string_aliased(JsonWriter &w, const char *p, usize n) {
        String copy(p, n);
        write_string_slow(w, copy.data(), copy.size());
    }

    [[gnu::noinline]] static void write_string_slow(JsonWriter &w, const char *p, usize n) {
        const StrView s(p, n);
        if (aliases_output(w, s)) [[unlikely]] {
            write_string_aliased(w, p, n);
            return;
        }
        WriterSession sess(w);
        before_value_cur(w);
        write_escaped_string_cur(w, s);
    }

    [[gnu::noinline]] static void write_raw_aliased(JsonWriter &w, const char *p, usize n) {
        String copy(p, n);
        write_raw_slow(w, copy.data(), copy.size());
    }

    [[gnu::noinline]] static void write_raw_slow(JsonWriter &w, const char *p, usize n) {
        const StrView raw_json(p, n);
        if (aliases_output(w, raw_json)) [[unlikely]] {
            write_raw_aliased(w, p, n);
            return;
        }
        WriterSession sess(w);
        before_value_cur(w);
        put_bytes(w, p, n);
    }

    [[gnu::noinline]] static void begin_container_slow(JsonWriter &w, char ch, u8 frame) {
        WriterSession sess(w);
        before_value_cur(w);
        put_char(w, ch);
        w.stack_.push_back(frame);
    }

    [[gnu::noinline]] static void end_container_slow(JsonWriter &w, char ch) {
        WriterSession sess(w);
        if (ch == '}') w.after_key_ = false;
        if (!w.stack_.empty()) {
            const u8 top = w.stack_.back();
            w.stack_.pop_back();
            if (w.opts_.indent >= 0 && (top & 0x02u) != 0) {
                put_char(w, '\n');
                write_indent_cur(w, w.stack_.size());
            }
        }
        put_char(w, ch);
    }

    [[gnu::noinline]] static void key_aliased(JsonWriter &w, const char *p, usize n) {
        String copy(p, n);
        key_slow(w, copy.data(), copy.size());
    }

    [[gnu::noinline]] static void key_slow(JsonWriter &w, const char *p, usize n) {
        const StrView k(p, n);
        if (aliases_output(w, k)) [[unlikely]] {
            key_aliased(w, p, n);
            return;
        }
        WriterSession sess(w);
        if (!w.stack_.empty()) {
            u8 &top = w.stack_.back();
            if ((top & 0x02u) != 0) {
                put_char(w, ',');
                if (w.opts_.indent >= 0) {
                    put_char(w, '\n');
                    write_indent_cur(w, w.stack_.size());
                }
            } else {
                top |= 0x02u;
                if (w.opts_.indent >= 0) {
                    put_char(w, '\n');
                    write_indent_cur(w, w.stack_.size());
                }
            }
        }
        write_escaped_string_cur(w, k);
        put_char(w, ':');
        if (w.opts_.indent >= 0) {
            put_char(w, ' ');
        }
        w.after_key_ = true;
    }

    // Fast compact emitter for short unescaped ASCII keys/strings (0..15B).
    // Validates input FIRST (before loading buf/stack pointers) using one shared 128-bit SSE2 check on x86-64
    // (<= 3 volatile XMMs, fits in Win64 volatile GPRs -> zero callee-saved pushes).
    // Since clean ASCII cannot contain '\0' at buf[len] and no reallocation occurs (cap - len >= n + overhead),
    // any slice of view() is strictly disjoint from dst.
    template <bool IsKey>
    [[gnu::always_inline]] static inline bool try_emit_short_str_compact(JsonWriter &w, const char *p, usize n) noexcept {
        if (n > 15) [[unlikely]]
            return false;

        if (n > 0) [[likely]] {
#if defined(__SSE2__)
            __m128i v;
            if (n >= 4) [[likely]] {
                if (n <= 7) [[likely]] {
                    u32 a = 0;
                    u32 b = 0;
                    __builtin_memcpy(&a, p, 4);
                    __builtin_memcpy(&b, p + n - 4, 4);
                    const u64 combined = static_cast<u64>(a) | (static_cast<u64>(b) << 32);
                    v = _mm_set1_epi64x(static_cast<long long>(combined));
                } else {
                    const u64 w0 = load_u64_unaligned(p);
                    const u64 w1 = load_u64_unaligned(p + n - 8);
                    v = _mm_set_epi64x(static_cast<long long>(w1), static_cast<long long>(w0));
                }
            } else {
                const u32 c0 = static_cast<u8>(p[0]);
                const u32 c1 = static_cast<u8>(p[n >> 1]);
                const u32 c2 = static_cast<u8>(p[n - 1]);
                const u32 packed = c0 | (c1 << 8) | (c2 << 16) | 0x20000000u;
                v = _mm_set1_epi32(static_cast<int>(packed));
            }
            const __m128i m = _mm_or_si128(_mm_cmplt_epi8(v, _mm_set1_epi8(0x20)),
                                           _mm_or_si128(_mm_cmpeq_epi8(v, _mm_set1_epi8('"')), _mm_cmpeq_epi8(v, _mm_set1_epi8('\\'))));
            if (_mm_movemask_epi8(m) != 0) [[unlikely]]
                return false;
#else
            if (n >= 4) [[likely]] {
                if (n <= 7) [[likely]] {
                    u32 a = 0;
                    u32 b = 0;
                    __builtin_memcpy(&a, p, 4);
                    __builtin_memcpy(&b, p + n - 4, 4);
                    if (swar_string_stop(static_cast<u64>(a) | (static_cast<u64>(b) << 32)) != 0) [[unlikely]]
                        return false;
                } else {
                    const u64 w0 = load_u64_unaligned(p);
                    const u64 w1 = load_u64_unaligned(p + n - 8);
                    if ((swar_string_stop(w0) | swar_string_stop(w1)) != 0) [[unlikely]]
                        return false;
                }
            } else {
                const u64 c0 = static_cast<u8>(p[0]);
                const u64 c1 = static_cast<u8>(p[n >> 1]);
                const u64 c2 = static_cast<u8>(p[n - 1]);
                if (swar_string_stop(c0 | (c1 << 8) | (c2 << 16) | 0x2020202020000000ULL) != 0) [[unlikely]]
                    return false;
            }
#endif
        }

        String &buf = StrBufAccess::buffer(*w.out_);
        if (!buf.is_long()) [[unlikely]]
            return false;
        char *const base_p = buf.data();
        const usize len = buf.size();
        const usize cap = buf.capacity();
        constexpr usize kOverhead = IsKey ? 4u : 3u;
        if (cap - len < n + kOverhead) [[unlikely]]
            return false;

        char *dst = base_p + len;
        if constexpr (IsKey) {
            if (!w.stack_.empty()) [[likely]] {
                u8 &top = w.stack_.back();
                if ((top & 0x02u) != 0) {
                    *dst++ = ',';
                } else {
                    top |= 0x02u;
                }
            }
        } else {
            dst = before_value_compact(w, dst);
        }
        *dst++ = '"';

        if (n >= 4) [[likely]] {
            if (n <= 7) [[likely]] {
                u32 a = 0;
                u32 b = 0;
                __builtin_memcpy(&a, p, 4);
                __builtin_memcpy(&b, p + n - 4, 4);
                __builtin_memcpy(dst, &a, 4);
                __builtin_memcpy(dst + n - 4, &b, 4);
            } else {
                const u64 w0 = load_u64_unaligned(p);
                const u64 w1 = load_u64_unaligned(p + n - 8);
                __builtin_memcpy(dst, &w0, 8);
                __builtin_memcpy(dst + n - 8, &w1, 8);
            }
            dst += n;
        } else if (n > 0) [[likely]] {
            dst[0] = p[0];
            dst[n >> 1] = p[n >> 1];
            dst[n - 1] = p[n - 1];
            dst += n;
        }

        if constexpr (IsKey) {
            dst[0] = '"';
            dst[1] = ':';
            dst += 2;
            w.after_key_ = true;
        } else {
            *dst++ = '"';
        }
        sync_known_long(buf, base_p, dst);
        return true;
    }

    static inline void write_f64_cur(JsonWriter &w, f64 v) {
        if (!is_finite_f64(v)) [[unlikely]] {
            ensure_space(w, 4);
            __builtin_memcpy(w.cur_.pos, "null", 4);
            w.cur_.pos += 4;
            return;
        }
        ensure_space(w, detail::charconv::zmij::kDoubleBufferSize);
        w.cur_.pos = write_f64_to(w.cur_.pos, v);
    }

    static inline void write_bool_cur(JsonWriter &w, bool v) {
        ensure_space(w, 5);
        if (v) {
            __builtin_memcpy(w.cur_.pos, "true", 4);
            w.cur_.pos += 4;
        } else {
            __builtin_memcpy(w.cur_.pos, "false", 5);
            w.cur_.pos += 5;
        }
    }

    static inline void write_i64_cur(JsonWriter &w, i64 v) {
        ensure_space(w, 24);
        w.cur_.pos = write_i64_to(w.cur_.pos, v);
    }

    static inline void write_u64_cur(JsonWriter &w, u64 v) {
        ensure_space(w, 24);
        w.cur_.pos = write_u64_to(w.cur_.pos, v);
    }

    template <bool Pretty>
    static void write_dom_object_sorted(JsonWriter &w, const JsonObject::value_type *entries, usize sz, [[maybe_unused]] usize child_indent,
                                        [[maybe_unused]] usize indent_step) {
        SmallVec<usize, 16> order;
        order.reserve(sz);
        for (usize i = 0; i < sz; ++i) {
            order.push_back(i);
        }
        loia::sort(order.begin(), order.end(), [entries](usize a, usize b) noexcept {
            const int cmp = entries[a].first.view().compare(entries[b].first.view());
            return cmp != 0 ? (cmp < 0) : (a < b);
        });
        for (usize i = 0; i < sz; ++i) {
            const auto &entry = entries[order[i]];
            if constexpr (Pretty) {
                if (i != 0) put_char_nl_indent(w, ',', child_indent);
                write_escaped_string_cur(w, entry.first.view());
                put_bytes(w, ": ", 2);
                write_dom_pretty(w, entry.second, child_indent, indent_step);
            } else {
                if (i != 0) put_char(w, ',');
                write_escaped_string_cur(w, entry.first.view());
                put_char(w, ':');
                write_dom_compact(w, entry.second);
            }
        }
    }

    static void write_dom_compact(JsonWriter &w, const Json &value) {
        switch (value.kind()) {
            case JsonKind::Null:
                ensure_space(w, 4);
                __builtin_memcpy(w.cur_.pos, "null", 4);
                w.cur_.pos += 4;
                return;
            case JsonKind::Bool: write_bool_cur(w, value.bool_or()); return;
            case JsonKind::Int: write_i64_cur(w, value.i64_or()); return;
            case JsonKind::Uint: write_u64_cur(w, value.u64_or()); return;
            case JsonKind::Double: write_f64_cur(w, value.f64_or()); return;
            case JsonKind::String: write_escaped_string_cur(w, value.str_or()); return;
            case JsonKind::Array: {
                put_char(w, '[');
                const Span<const Json> elems = value.elements();
                for (usize i = 0; i < elems.size(); ++i) {
                    if (i != 0) put_char(w, ',');
                    write_dom_compact(w, elems[i]);
                }
                put_char(w, ']');
                return;
            }
            case JsonKind::Object: {
                put_char(w, '{');
                const JsonObject &obj = *value.try_object();
                const auto *entries = obj.data();
                const usize sz = obj.size();
                if (w.opts_.sort_keys && !obj.is_sorted() && sz > 1) {
                    write_dom_object_sorted<false>(w, entries, sz, 0, 0);
                } else {
                    for (usize i = 0; i < sz; ++i) {
                        if (i != 0) put_char(w, ',');
                        write_escaped_string_cur(w, entries[i].first.view());
                        put_char(w, ':');
                        write_dom_compact(w, entries[i].second);
                    }
                }
                put_char(w, '}');
                return;
            }
        }
    }

    static void write_dom_pretty(JsonWriter &w, const Json &value, usize cur_indent, usize indent_step) {
        switch (value.kind()) {
            case JsonKind::Null:
                ensure_space(w, 4);
                __builtin_memcpy(w.cur_.pos, "null", 4);
                w.cur_.pos += 4;
                return;
            case JsonKind::Bool: write_bool_cur(w, value.bool_or()); return;
            case JsonKind::Int: write_i64_cur(w, value.i64_or()); return;
            case JsonKind::Uint: write_u64_cur(w, value.u64_or()); return;
            case JsonKind::Double: write_f64_cur(w, value.f64_or()); return;
            case JsonKind::String: write_escaped_string_cur(w, value.str_or()); return;
            case JsonKind::Array: {
                const Span<const Json> elems = value.elements();
                if (elems.empty()) {
                    put_bytes(w, "[]", 2);
                    return;
                }
                const usize child_indent = cur_indent + indent_step;
                put_char_nl_indent(w, '[', child_indent);
                for (usize i = 0; i < elems.size(); ++i) {
                    if (i != 0) put_char_nl_indent(w, ',', child_indent);
                    write_dom_pretty(w, elems[i], child_indent, indent_step);
                }
                put_nl_indent_char(w, cur_indent, ']');
                return;
            }
            case JsonKind::Object: {
                const JsonObject &obj = *value.try_object();
                if (obj.empty()) {
                    put_bytes(w, "{}", 2);
                    return;
                }
                const usize child_indent = cur_indent + indent_step;
                put_char_nl_indent(w, '{', child_indent);
                const auto *entries = obj.data();
                const usize sz = obj.size();
                if (w.opts_.sort_keys && !obj.is_sorted() && sz > 1) {
                    write_dom_object_sorted<true>(w, entries, sz, child_indent, indent_step);
                } else {
                    for (usize i = 0; i < sz; ++i) {
                        if (i != 0) put_char_nl_indent(w, ',', child_indent);
                        write_escaped_string_cur(w, entries[i].first.view());
                        put_bytes(w, ": ", 2);
                        write_dom_pretty(w, entries[i].second, child_indent, indent_step);
                    }
                }
                put_nl_indent_char(w, cur_indent, '}');
                return;
            }
        }
    }

    static constexpr usize kMaxSpeculativeReserve = usize{4} << 20;

    static inline usize est_json_node_o1(const Json &v, usize indent_extra) noexcept {
        switch (v.kind()) {
            case JsonKind::Null:
            case JsonKind::Bool: return 5;
            case JsonKind::Int:
            case JsonKind::Uint: return 6;
            case JsonKind::Double: return 14;
            case JsonKind::String: {
                const usize len = v.str_or().size();
                return len >= kMaxSpeculativeReserve - 2 ? kMaxSpeculativeReserve : (len + 2);
            }
            case JsonKind::Array: {
                const Span<const Json> elems = v.elements();
                if (elems.empty()) return 2;
                const usize elem_est =
                    elems[0].is_string() ?
                        (elems[0].str_or().size() >= kMaxSpeculativeReserve - 3 ? kMaxSpeculativeReserve : elems[0].str_or().size() + 3) :
                        10;
                const usize per = (elem_est > kMaxSpeculativeReserve - indent_extra) ? kMaxSpeculativeReserve : (elem_est + indent_extra);
                if (elems.size() > (kMaxSpeculativeReserve - 2) / per) return kMaxSpeculativeReserve;
                return 2 + elems.size() * per;
            }
            case JsonKind::Object: {
                const JsonObject &obj = *v.try_object();
                if (obj.empty()) return 2;
                const auto &e0 = obj.data()[0];
                usize val_est = 12;
                if (e0.second.is_object()) {
                    const usize sub_sz = e0.second.try_object()->size();
                    val_est = (sub_sz > (kMaxSpeculativeReserve - 2) / 16) ? kMaxSpeculativeReserve : (2 + sub_sz * 16);
                } else if (e0.second.is_array()) {
                    const usize sub_sz = e0.second.elements().size();
                    val_est = (sub_sz > (kMaxSpeculativeReserve - 2) / 8) ? kMaxSpeculativeReserve : (2 + sub_sz * 8);
                }
                const usize overhead = 4 + indent_extra;
                if (val_est >= kMaxSpeculativeReserve - overhead) return kMaxSpeculativeReserve;
                const usize key_len = e0.first.size();
                const usize per =
                    (key_len >= kMaxSpeculativeReserve - val_est - overhead) ? kMaxSpeculativeReserve : (key_len + overhead + val_est);
                if (obj.size() > (kMaxSpeculativeReserve - 2) / per) return kMaxSpeculativeReserve;
                return 2 + obj.size() * per;
            }
        }
        return 8;
    }

    static inline void pre_reserve_dom(StrBuf &out, const Json &value, JsonWriteOptions opts) {
        const usize indent_step = (opts.indent >= 0) ? (static_cast<usize>(opts.indent) <= 64 ? static_cast<usize>(opts.indent) : 64) : 0;
        const usize indent_extra = (opts.indent >= 0) ? (2 + indent_step) : 0;
        usize est = 0;
        switch (value.kind()) {
            case JsonKind::String: {
                const usize n = value.str_or().size();
                if (n + 2 > String::sso_capacity) {
                    est = (n <= String::max_size() - 64) ? (n + 64) : (n + 2);
                }
                break;
            }
            case JsonKind::Array: {
                const Span<const Json> elems = value.elements();
                const usize n = elems.size();
                if (n == 0) break;
                const usize samples = n < 4 ? n : 4;
                usize sample_sum = 0;
                for (usize k = 0; k < samples; ++k) {
                    const usize idx = (n < 4) ? k : ((k * (n - 1)) / 3);
                    sample_sum += est_json_node_o1(elems[idx], indent_extra) + 1 + indent_extra;
                }
                const usize avg = (sample_sum + samples - 1) / samples;
                est = (n <= (kMaxSpeculativeReserve - 4) / avg) ? (4 + n * avg) : kMaxSpeculativeReserve;
                if (est <= 64 && n < 4) est = 0;
                break;
            }
            case JsonKind::Object: {
                const JsonObject &obj = *value.try_object();
                const usize n = obj.size();
                if (n == 0) break;
                const auto *entries = obj.data();
                const usize samples = n < 4 ? n : 4;
                usize sample_sum = 0;
                for (usize k = 0; k < samples; ++k) {
                    const usize idx = (n < 4) ? k : ((k * (n - 1)) / 3);
                    const usize klen =
                        entries[idx].first.size() < kMaxSpeculativeReserve ? entries[idx].first.size() : kMaxSpeculativeReserve;
                    sample_sum += klen + 4 + est_json_node_o1(entries[idx].second, indent_extra) + indent_extra;
                }
                const usize avg = (sample_sum + samples - 1) / samples;
                est = (n <= (kMaxSpeculativeReserve - 4) / avg) ? (4 + n * avg) : kMaxSpeculativeReserve;
                if (est <= 64 && n < 4) est = 0;
                break;
            }
            default: break;
        }
        if (est > 0) {
            const usize cur_sz = out.size();
            const usize target = (est <= String::max_size() - cur_sz) ? (cur_sz + est) : String::max_size();
            out.reserve(target);
        }
    }

    static inline void skip_ws_fast(JsonReader &r) noexcept {
        if (r.pos_ < r.input_.size() && static_cast<u8>(r.input_[r.pos_]) <= 0x20u) {
            r.skip_ws();
        }
    }

    enum class ArrayOpenStatus : u8 { Error = 0, Empty = 1, HasElements = 2 };

    [[gnu::noinline]] static ArrayOpenStatus open_array_text_fast(JsonReader &r, const char *&cur_io, const char *end) noexcept;
    [[gnu::noinline]] static bool fail_vec_elem_text(JsonReader &r, JsonDecodeError &err, usize idx);
    template <class T, class FastElemFn, class SlowElemFn>
    [[gnu::noinline]] static bool decode_vec_text_fast(JsonReader &r, Vec<T> &vec, JsonDecodeError &err, FastElemFn &&fast_elem,
                                                       SlowElemFn &&slow_elem);
    static bool decode_vec_nested_text(JsonReader &r, const char *&cur_io, const char *end, const JsonFieldDesc &f, void *member,
                                       JsonDecodeError &err);
    [[gnu::noinline]] static bool decode_direct_text_opt_field(JsonReader &r, const JsonFieldDesc &f, unsigned char *member,
                                                               JsonDecodeError &err);
    [[gnu::noinline]] static bool decode_direct_text_field_impl(JsonReader &r, const JsonFieldDesc &f, void *obj, JsonDecodeError &err);
    template <bool Wide>
    static bool decode_object_text_body(JsonReader &r, const char *&cur_io, const char *end, const JsonObjectDesc &desc, void *obj,
                                        JsonDecodeError &err, usize obj_start);
    static bool decode_object_text_impl(JsonReader &r, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err);
    static bool decode_object_dom_impl(JsonRef ref, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err);
    template <bool Compact>
    static void encode_object_impl(JsonWriter &w, const JsonObjectDesc &desc, const void *obj);
    static void encode_object_entry(JsonWriter &w, const JsonObjectDesc &desc, const void *obj);
};

} // namespace detail

// --- JsonWriter ---

void JsonWriter::attach_cursor() noexcept { cur_ = detail::StringBufAccess::attach(detail::StrBufAccess::buffer(*out_)); }

void JsonWriter::grow_cursor(usize need) noexcept { detail::StringBufAccess::grow(detail::StrBufAccess::buffer(*out_), cur_, need); }

void JsonWriter::write_null() noexcept {
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= 5) [[likely]] {
                char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                __builtin_memcpy(dst, "null", 4);
                dst += 4;
                detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                return;
            }
        }
    }
    detail::JsonFastAccess::write_literal_slow(*this, "null", 4);
}

void JsonWriter::write_bool(bool v) noexcept {
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= 6) [[likely]] {
                char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                if (v) {
                    __builtin_memcpy(dst, "true", 4);
                    dst += 4;
                } else {
                    __builtin_memcpy(dst, "false", 5);
                    dst += 5;
                }
                detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                return;
            }
        }
    }
    detail::JsonFastAccess::write_literal_slow(*this, v ? "true" : "false", v ? 4 : 5);
}

void JsonWriter::write_i64(i64 v) noexcept {
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= 24) [[likely]] {
                char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                u64 uv = static_cast<u64>(v);
                if (v < 0) {
                    *dst++ = '-';
                    uv = 0ULL - uv;
                }
                if (uv < 10000ULL) [[likely]] {
                    dst = detail::JsonFastAccess::write_u32_lt10000_to(dst, static_cast<u32>(uv));
                    detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                    return;
                }
                detail::JsonFastAccess::finish_u64_large(buf, base_p, dst, uv);
                return;
            }
        }
    }
    detail::JsonFastAccess::write_i64_slow(*this, v);
}

void JsonWriter::write_u64(u64 v) noexcept {
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= 24) [[likely]] {
                char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                if (v < 10000ULL) [[likely]] {
                    dst = detail::JsonFastAccess::write_u32_lt10000_to(dst, static_cast<u32>(v));
                    detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                    return;
                }
                detail::JsonFastAccess::finish_u64_large(buf, base_p, dst, v);
                return;
            }
        }
    }
    detail::JsonFastAccess::write_u64_slow(*this, v);
}

void JsonWriter::write_int(int v) noexcept {
    if constexpr (sizeof(int) == 4) {
        if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
            String &buf = detail::StrBufAccess::buffer(*out_);
            if (buf.is_long()) [[likely]] {
                char *const base_p = buf.data();
                const usize len = buf.size();
                const usize cap = buf.capacity();
                if (cap - len >= 16) [[likely]] {
                    char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                    u32 uv = static_cast<u32>(v);
                    if (v < 0) {
                        *dst++ = '-';
                        uv = 0u - uv;
                    }
                    if (uv < 10000u) [[likely]] {
                        dst = detail::JsonFastAccess::write_u32_lt10000_to(dst, uv);
                        detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                        return;
                    }
                    detail::JsonFastAccess::finish_u64_large(buf, base_p, dst, static_cast<u64>(uv));
                    return;
                }
            }
        }
    }
    detail::JsonFastAccess::write_i64_slow(*this, static_cast<i64>(v));
}

void JsonWriter::write_f64(f64 v) noexcept {
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= detail::charconv::zmij::kDoubleBufferSize + 1) [[likely]] {
                char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                const u64 bits = __builtin_bit_cast(u64, v);
                if (bits == 0) {
                    *dst++ = '0';
                    detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                    return;
                }
                const u64 abs_bits = bits & 0x7FFFFFFFFFFFFFFFULL;
                const u32 exp_bits = static_cast<u32>(abs_bits >> 52);
                if (static_cast<u32>(exp_bits - 1023u) <= 19u) {
                    const u32 shift = 1075u - exp_bits;
                    const u64 full_sig = (u64{1} << 52) | (abs_bits & ((u64{1} << 52) - 1u));
                    if ((full_sig & ((u64{1} << shift) - 1u)) == 0) {
                        const u64 iv = full_sig >> shift;
                        if (iv < 10000ULL) [[likely]] {
                            if ((bits >> 63) != 0) *dst++ = '-';
                            dst = detail::JsonFastAccess::write_u32_lt10000_to(dst, static_cast<u32>(iv));
                            detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                            return;
                        }
                        if (iv < 1000000ULL) {
                            if ((bits >> 63) != 0) *dst++ = '-';
                            detail::JsonFastAccess::finish_u64_large(buf, base_p, dst, iv);
                            return;
                        }
                    }
                }
                detail::JsonFastAccess::finish_f64_zmij(buf, base_p, dst, v);
                return;
            }
        }
    }
    detail::JsonFastAccess::write_f64_slow(*this, v);
}

void JsonWriter::write_string(StrView s) noexcept {
    const char *const p = s.data();
    const usize n = s.size();
    const u32 flags =
        (~static_cast<u32>(opts_.indent) >> 31) | static_cast<u32>(opts_.escape_slash) | static_cast<u32>(opts_.escape_del) | fast_depth_;
    if (flags == 0) [[likely]] {
        if (detail::JsonFastAccess::try_emit_short_str_compact<false>(*this, p, n)) [[likely]] {
            return;
        }
    }
    detail::JsonFastAccess::write_string_slow(*this, p, n);
}

void JsonWriter::write_raw(StrView raw_json) noexcept {
    const char *const p = raw_json.data();
    const usize n = raw_json.size();
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= n + 1 && !view_aliases_string(raw_json, buf)) [[likely]] {
                char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                if (n > 0) {
                    __builtin_memcpy(dst, p, n);
                    dst += n;
                }
                detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                return;
            }
        }
    }
    detail::JsonFastAccess::write_raw_slow(*this, p, n);
}

void JsonWriter::begin_array() noexcept {
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0 && stack_.size() < stack_.capacity()) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= 2) [[likely]] {
                char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                *dst++ = '[';
                detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                static constexpr u8 kArrFrame = 0x00u;
                (void) stack_.try_push_back(kArrFrame);
                return;
            }
        }
    }
    detail::JsonFastAccess::begin_container_slow(*this, '[', 0x00u);
}

void JsonWriter::end_array() noexcept {
    detail::debug_assert(!stack_.empty() && (stack_.back() & 0x01u) == 0);
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= 1) [[likely]] {
                if (!stack_.empty()) [[likely]] {
                    stack_.pop_back();
                }
                char *dst = base_p + len;
                *dst++ = ']';
                detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                return;
            }
        }
    }
    detail::JsonFastAccess::end_container_slow(*this, ']');
}

void JsonWriter::begin_object() noexcept {
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0 && stack_.size() < stack_.capacity()) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= 2) [[likely]] {
                char *dst = detail::JsonFastAccess::before_value_compact(*this, base_p + len);
                *dst++ = '{';
                detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                static constexpr u8 kObjFrame = 0x01u;
                (void) stack_.try_push_back(kObjFrame);
                return;
            }
        }
    }
    detail::JsonFastAccess::begin_container_slow(*this, '{', 0x01u);
}

void JsonWriter::key(StrView k) noexcept {
    detail::debug_assert(!stack_.empty() && (stack_.back() & 0x01u) != 0 && !after_key_);
    const char *const p = k.data();
    const usize n = k.size();
    const u32 flags =
        (~static_cast<u32>(opts_.indent) >> 31) | static_cast<u32>(opts_.escape_slash) | static_cast<u32>(opts_.escape_del) | fast_depth_;
    if (flags == 0) [[likely]] {
        if (detail::JsonFastAccess::try_emit_short_str_compact<true>(*this, p, n)) [[likely]] {
            return;
        }
    }
    detail::JsonFastAccess::key_slow(*this, p, n);
}

void JsonWriter::end_object() noexcept {
    detail::debug_assert(!stack_.empty() && (stack_.back() & 0x01u) != 0 && !after_key_);
    if (((~static_cast<u32>(opts_.indent) >> 31) | fast_depth_) == 0) [[likely]] {
        String &buf = detail::StrBufAccess::buffer(*out_);
        if (buf.is_long()) [[likely]] {
            char *const base_p = buf.data();
            const usize len = buf.size();
            const usize cap = buf.capacity();
            if (cap - len >= 1) [[likely]] {
                after_key_ = false;
                if (!stack_.empty()) [[likely]] {
                    stack_.pop_back();
                }
                char *dst = base_p + len;
                *dst++ = '}';
                detail::JsonFastAccess::sync_known_long(buf, base_p, dst);
                return;
            }
        }
    }
    detail::JsonFastAccess::end_container_slow(*this, '}');
}

void JsonWriter::write_dom(const Json &value) noexcept {
    if (!cur_.pos && stack_.empty()) {
        detail::JsonFastAccess::pre_reserve_dom(*out_, value, opts_);
    }
    detail::JsonFastAccess::WriterSession sess(*this);
    detail::JsonFastAccess::before_value_cur(*this);
    if (opts_.indent < 0) {
        detail::JsonFastAccess::write_dom_compact(*this, value);
    } else {
        const usize step = static_cast<usize>(opts_.indent);
        detail::JsonFastAccess::write_dom_pretty(*this, value, stack_.size() * step, step);
    }
}

// --- Free helpers ---

Expected<Json, JsonError> parse_json(StrView input, JsonReadOptions opts) noexcept {
    JsonReader reader(input, opts);
    Json value;
    if (!reader.read_dom(value) || !reader.expect_eof()) {
        return Unexpected(reader.error());
    }
    return value;
}

String dump_json(const Json &value, JsonWriteOptions opts) noexcept {
    JsonWriter writer(opts);
    writer.write_dom(value);
    return writer.take();
}

// --- Table-driven reflection runtime ---

namespace detail {

namespace {

void populate_from_reader(const JsonReader &r, JsonDecodeError &err) {
    const JsonError &re = r.error();
    if (re) {
        err.code = re.code;
        err.offset = re.offset;
        err.detail.assign(re.detail);
    } else {
        err.code = JsonErrorCode::InvalidSyntax;
        err.offset = r.offset();
        err.detail.assign("invalid JSON");
    }
}

bool is_ignored_key(Span<const StrView> ignored_keys, StrView key) noexcept {
    for (StrView ig : ignored_keys) {
        if (ig == key) return true;
    }
    return false;
}

usize find_field_with_hint(Span<const JsonFieldDesc> fields, StrView key, usize &hint) noexcept {
    const usize n = fields.size();
    if (n == 0) return 0;
    for (usize step = 0; step < n; ++step) {
        const usize idx = (hint + step < n) ? (hint + step) : (hint + step - n);
        const JsonFieldDesc &f = fields[idx];
        if ((f.flags & kFieldSkip) == 0 && f.name == key) {
            hint = (idx + 1 < n) ? (idx + 1) : 0;
            return idx;
        }
    }
    return n;
}

} // namespace

namespace {

[[gnu::noinline]] bool decode_text_i64(JsonReader &r, i64 &out) noexcept { return r.read_i64(out); }

[[gnu::noinline]] bool decode_text_u64(JsonReader &r, u64 &out) noexcept { return r.read_u64(out); }

[[gnu::noinline]] bool decode_text_u32(JsonReader &r, u32 &out, JsonDecodeError &err) noexcept {
    JsonFastAccess::skip_ws_fast(r);
    const usize start = r.offset();
    u64 v = 0;
    if (!decode_text_u64(r, v)) return false;
    if (v > 0xFFFFFFFFULL) {
        err.code = JsonErrorCode::NumberOutOfRange;
        err.offset = start;
        err.detail.assign("unsigned integer out of range");
        return false;
    }
    out = static_cast<u32>(v);
    return true;
}

[[gnu::noinline]] bool decode_text_f32(JsonReader &r, f32 &out, JsonDecodeError &err) noexcept {
    JsonFastAccess::skip_ws_fast(r);
    const usize start = r.offset();
    f64 v = 0.0;
    if (!r.read_f64(v)) return false;
    if (!is_finite_f64(v)) {
        err.code = JsonErrorCode::NumberOutOfRange;
        err.offset = start;
        err.detail.assign("non-finite floating-point value");
        return false;
    }
    const f32 narrowed = static_cast<f32>(v);
    if (!is_finite_f32(narrowed)) {
        err.code = JsonErrorCode::NumberOutOfRange;
        err.offset = start;
        err.detail.assign("floating-point value out of range");
        return false;
    }
    out = narrowed;
    return true;
}

[[gnu::noinline]] bool decode_text_f64(JsonReader &r, f64 &out, JsonDecodeError &err) noexcept {
    JsonFastAccess::skip_ws_fast(r);
    const usize start = r.offset();
    f64 v = 0.0;
    if (!r.read_f64(v)) return false;
    if (!is_finite_f64(v)) {
        err.code = JsonErrorCode::NumberOutOfRange;
        err.offset = start;
        err.detail.assign("non-finite floating-point value");
        return false;
    }
    out = v;
    return true;
}

inline bool decode_dom_bool(JsonRef ref, bool &out, JsonDecodeError &err) {
    if (const Optional<bool> v = ref.try_bool(); v.has_value()) {
        out = *v;
        return true;
    }
    err.code = JsonErrorCode::ExpectedBool;
    err.offset = 0;
    err.detail.assign("expected boolean");
    return false;
}

template <class IntT>
inline bool decode_dom_int(JsonRef ref, IntT &out, JsonDecodeError &err) {
    if (const Optional<IntT> v = ref.try_int<IntT>()) {
        out = *v;
        return true;
    }
    err.code = (ref.is_int() || ref.is_uint()) ? JsonErrorCode::NumberOutOfRange : JsonErrorCode::ExpectedInt;
    err.offset = 0;
    err.detail.assign(err.code == JsonErrorCode::NumberOutOfRange ? "integer out of range" : "expected integer");
    return false;
}

inline bool decode_dom_f32(JsonRef ref, f32 &out, JsonDecodeError &err) {
    const Optional<f64> v = ref.try_f64();
    if (!v) {
        err.code = JsonErrorCode::ExpectedNumber;
        err.offset = 0;
        err.detail.assign("expected number");
        return false;
    }
    if (!is_finite_f64(*v) || !is_finite_f32(static_cast<f32>(*v))) {
        err.code = JsonErrorCode::NumberOutOfRange;
        err.offset = 0;
        err.detail.assign("floating-point value out of range");
        return false;
    }
    out = static_cast<f32>(*v);
    return true;
}

inline bool decode_dom_f64(JsonRef ref, f64 &out, JsonDecodeError &err) {
    const Optional<f64> v = ref.try_f64();
    if (!v) {
        err.code = JsonErrorCode::ExpectedNumber;
        err.offset = 0;
        err.detail.assign("expected number");
        return false;
    }
    if (!is_finite_f64(*v)) {
        err.code = JsonErrorCode::NumberOutOfRange;
        err.offset = 0;
        err.detail.assign("non-finite floating-point value");
        return false;
    }
    out = *v;
    return true;
}

inline bool decode_dom_string(JsonRef ref, String &out, JsonDecodeError &err) {
    const Optional<StrView> v = ref.try_str();
    if (!v) {
        err.code = JsonErrorCode::ExpectedString;
        err.offset = 0;
        err.detail.assign("expected string");
        return false;
    }
    out.assign(*v);
    return true;
}

template <class T, class ReadFn>
inline bool decode_dom_opt(JsonRef ref, Optional<T> &opt, bool reject_null, JsonErrorCode null_code, StrView null_msg, JsonDecodeError &err,
                           ReadFn &&read_elem) {
    if (ref.is_missing()) {
        opt.reset();
        return true;
    }
    if (ref.is_null()) {
        if (reject_null) {
            err.code = null_code;
            err.offset = 0;
            err.detail.assign(null_msg);
            return false;
        }
        opt.reset();
        return true;
    }
    T v{};
    if (!read_elem(v)) return false;
    opt.emplace(loia::move(v));
    return true;
}

template <class T, class ReadFn>
inline bool decode_dom_vec(JsonRef ref, Vec<T> &vec, JsonDecodeError &err, ReadFn &&read_elem) {
    if (!ref.is_array()) {
        err.code = JsonErrorCode::ExpectedArray;
        err.offset = 0;
        err.detail.assign("expected array");
        return false;
    }
    vec.clear();
    const Span<const Json> elems = ref.elements();
    vec.reserve(elems.size());
    for (usize i = 0; i < elems.size(); ++i) {
        T &elem = vec.emplace_back();
        if (!read_elem(JsonRef(elems[i]), elem)) {
            err.prepend_index(i);
            return false;
        }
    }
    return true;
}

bool decode_direct_dom_field(JsonRef ref, const JsonFieldDesc &f, void *obj, JsonDecodeError &err) {
    unsigned char *member = static_cast<unsigned char *>(obj) + f.offset;
    const bool reject_null = (f.flags & kFieldRejectNull) != 0;
    switch (f.kind) {
        case JsonFieldKind::Bool: return decode_dom_bool(ref, *reinterpret_cast<bool *>(member), err);
        case JsonFieldKind::I32: return decode_dom_int(ref, *reinterpret_cast<i32 *>(member), err);
        case JsonFieldKind::I64: return decode_dom_int(ref, *reinterpret_cast<i64 *>(member), err);
        case JsonFieldKind::U32: return decode_dom_int(ref, *reinterpret_cast<u32 *>(member), err);
        case JsonFieldKind::U64: return decode_dom_int(ref, *reinterpret_cast<u64 *>(member), err);
        case JsonFieldKind::F32: return decode_dom_f32(ref, *reinterpret_cast<f32 *>(member), err);
        case JsonFieldKind::F64: return decode_dom_f64(ref, *reinterpret_cast<f64 *>(member), err);
        case JsonFieldKind::LoiaString: return decode_dom_string(ref, *reinterpret_cast<String *>(member), err);
        case JsonFieldKind::OptBool:
            return decode_dom_opt(ref, *reinterpret_cast<Optional<bool> *>(member), reject_null, JsonErrorCode::ExpectedBool,
                                  "expected boolean", err, [&](bool &v) { return decode_dom_bool(ref, v, err); });
        case JsonFieldKind::OptI32:
            return decode_dom_opt(ref, *reinterpret_cast<Optional<i32> *>(member), reject_null, JsonErrorCode::ExpectedInt,
                                  "expected integer", err, [&](i32 &v) { return decode_dom_int(ref, v, err); });
        case JsonFieldKind::OptI64:
            return decode_dom_opt(ref, *reinterpret_cast<Optional<i64> *>(member), reject_null, JsonErrorCode::ExpectedInt,
                                  "expected integer", err, [&](i64 &v) { return decode_dom_int(ref, v, err); });
        case JsonFieldKind::OptU32:
            return decode_dom_opt(ref, *reinterpret_cast<Optional<u32> *>(member), reject_null, JsonErrorCode::ExpectedInt,
                                  "expected integer", err, [&](u32 &v) { return decode_dom_int(ref, v, err); });
        case JsonFieldKind::OptU64:
            return decode_dom_opt(ref, *reinterpret_cast<Optional<u64> *>(member), reject_null, JsonErrorCode::ExpectedInt,
                                  "expected integer", err, [&](u64 &v) { return decode_dom_int(ref, v, err); });
        case JsonFieldKind::OptF32:
            return decode_dom_opt(ref, *reinterpret_cast<Optional<f32> *>(member), reject_null, JsonErrorCode::ExpectedNumber,
                                  "expected number", err, [&](f32 &v) { return decode_dom_f32(ref, v, err); });
        case JsonFieldKind::OptF64:
            return decode_dom_opt(ref, *reinterpret_cast<Optional<f64> *>(member), reject_null, JsonErrorCode::ExpectedNumber,
                                  "expected number", err, [&](f64 &v) { return decode_dom_f64(ref, v, err); });
        case JsonFieldKind::OptLoiaString:
            return decode_dom_opt(ref, *reinterpret_cast<Optional<String> *>(member), reject_null, JsonErrorCode::ExpectedString,
                                  "expected string", err, [&](String &v) { return decode_dom_string(ref, v, err); });
        case JsonFieldKind::VecI32:
            return decode_dom_vec(ref, *reinterpret_cast<Vec<i32> *>(member), err,
                                  [&](JsonRef er, i32 &v) { return decode_dom_int(er, v, err); });
        case JsonFieldKind::VecI64:
            return decode_dom_vec(ref, *reinterpret_cast<Vec<i64> *>(member), err,
                                  [&](JsonRef er, i64 &v) { return decode_dom_int(er, v, err); });
        case JsonFieldKind::VecF64:
            return decode_dom_vec(ref, *reinterpret_cast<Vec<f64> *>(member), err,
                                  [&](JsonRef er, f64 &v) { return decode_dom_f64(er, v, err); });
        case JsonFieldKind::VecLoiaString:
            return decode_dom_vec(ref, *reinterpret_cast<Vec<String> *>(member), err,
                                  [&](JsonRef er, String &v) { return decode_dom_string(er, v, err); });
        case JsonFieldKind::NestedObject: return JsonFastAccess::decode_object_dom_impl(ref, *f.sub.ptr, member, err);
        case JsonFieldKind::OptNestedObject: {
            if (ref.is_missing()) {
                f.mutate_fn(member, true);
                return true;
            }
            if (ref.is_null()) {
                if (reject_null) {
                    err.code = JsonErrorCode::ExpectedObject;
                    err.offset = 0;
                    err.detail.assign("expected JSON object");
                    return false;
                }
                f.mutate_fn(member, true);
                return true;
            }
            void *inner = f.mutate_fn(member, false);
            if (!JsonFastAccess::decode_object_dom_impl(ref, *f.sub.ptr, inner, err)) {
                f.mutate_fn(member, true);
                return false;
            }
            return true;
        }
        case JsonFieldKind::VecNestedObject: {
            if (!ref.is_array()) {
                err.code = JsonErrorCode::ExpectedArray;
                err.offset = 0;
                err.detail.assign("expected array");
                return false;
            }
            f.mutate_fn(member, true);
            const JsonObjectDesc &elem_desc = *f.sub.fn();
            const Span<const Json> elems = ref.elements();
            for (usize i = 0; i < elems.size(); ++i) {
                void *elem = f.mutate_fn(member, false);
                if (!JsonFastAccess::decode_object_dom_impl(JsonRef(elems[i]), elem_desc, elem, err)) {
                    err.prepend_index(i);
                    return false;
                }
            }
            return true;
        }
        case JsonFieldKind::Custom: loia::unreachable();
    }
    return false;
}

} // namespace

JsonFastAccess::ArrayOpenStatus JsonFastAccess::open_array_text_fast(JsonReader &r, const char *&cur_io, const char *end) noexcept {
    if (r.has_error()) [[unlikely]]
        return ArrayOpenStatus::Error;
    const char *const p = r.input_.data();
    const char *cur = cur_io;
    skip_ws_ptr(cur, end);
    if (cur >= end || *cur != '[' || r.depth_ >= r.opts_.max_depth) [[unlikely]] {
        r.pos_ = static_cast<usize>(cur - p);
        (void) r.begin_array();
        return ArrayOpenStatus::Error;
    }
    ++r.depth_;
    ++cur;
    skip_ws_ptr(cur, end);
    if (cur >= end) [[unlikely]] {
        r.pos_ = static_cast<usize>(cur - p);
        r.fail_here(JsonErrorCode::UnexpectedEof, "unterminated array");
        return ArrayOpenStatus::Error;
    }
    if (*cur == ']') {
        r.pos_ = static_cast<usize>(cur - p) + 1;
        if (r.depth_ > 0) --r.depth_;
        cur_io = cur + 1;
        return ArrayOpenStatus::Empty;
    }
    if (*cur == ',') [[unlikely]] {
        r.pos_ = static_cast<usize>(cur - p);
        r.fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
        return ArrayOpenStatus::Error;
    }
    cur_io = cur;
    return ArrayOpenStatus::HasElements;
}

bool JsonFastAccess::fail_vec_elem_text(JsonReader &r, JsonDecodeError &err, usize idx) {
    if (!err) populate_from_reader(r, err);
    err.prepend_index(idx);
    return false;
}

template <class T, class FastElemFn, class SlowElemFn>
bool JsonFastAccess::decode_vec_text_fast(JsonReader &r, Vec<T> &vec, JsonDecodeError &err, FastElemFn &&fast_elem,
                                          SlowElemFn &&slow_elem) {
    vec.clear();
    const char *const p = r.input_.data();
    const char *cur = p + r.pos_;
    const char *const end = p + r.input_.size();
    const ArrayOpenStatus open = open_array_text_fast(r, cur, end);
    if (open != ArrayOpenStatus::HasElements) {
        return open == ArrayOpenStatus::Empty;
    }

    usize idx = 0;
    for (;;) {
        if (!fast_elem(cur, end, vec)) {
            r.pos_ = static_cast<usize>(cur - p);
            T &elem = vec.emplace_back();
            if (!slow_elem(elem)) {
                return fail_vec_elem_text(r, err, idx);
            }
            cur = p + r.pos_;
        }
        ++idx;
        if (end - cur >= 2 && *cur == ',' && kValidAfterArrayComma[static_cast<u8>(cur[1])]) [[likely]] {
            ++cur;
            continue;
        }
        const ArraySepResult sep = advance_array_sep_slow(cur, end);
        cur = sep.next;
        if (sep.status > 0) continue;
        r.pos_ = static_cast<usize>(cur - p);
        if (sep.status == 0) {
            if (r.depth_ > 0) --r.depth_;
            return true;
        }
        r.fail_here(sep.err_code, sep.err_msg);
        return false;
    }
}

bool JsonFastAccess::decode_vec_nested_text(JsonReader &r, const char *&cur_io, const char *end, const JsonFieldDesc &f, void *member,
                                            JsonDecodeError &err) {
    f.mutate_fn(member, true);
    if (r.has_error()) [[unlikely]]
        return false;
    const char *const p = r.input_.data();
    const char *cur = cur_io;
    skip_ws_ptr(cur, end);
    if (cur >= end || *cur != '[' || r.depth_ >= r.opts_.max_depth) [[unlikely]] {
        r.pos_ = static_cast<usize>(cur - p);
        return r.begin_array();
    }
    ++r.depth_;
    ++cur;
    skip_ws_ptr(cur, end);
    if (cur >= end) [[unlikely]] {
        r.pos_ = static_cast<usize>(cur - p);
        r.fail_here(JsonErrorCode::UnexpectedEof, "unterminated array");
        return false;
    }
    if (*cur == ']') {
        ++cur;
        if (r.depth_ > 0) --r.depth_;
        cur_io = cur;
        return true;
    }
    if (*cur == ',') [[unlikely]] {
        r.pos_ = static_cast<usize>(cur - p);
        r.fail_here(JsonErrorCode::UnexpectedChar, "unexpected ',' at start of array");
        return false;
    }

    const JsonObjectDesc &elem_desc = *f.sub.fn();
    const bool elem_wide = elem_desc.fields.size() > 64;
    usize idx = 0;
    for (;;) {
        void *elem = f.mutate_fn(member, false);
        if (!elem_wide && cur < end && *cur == '{' && r.depth_ < r.opts_.max_depth) [[likely]] {
            const usize elem_start = static_cast<usize>(cur - p);
            ++r.depth_;
            ++cur;
            cur_io = cur;
            if (!decode_object_text_body<false>(r, cur_io, end, elem_desc, elem, err, elem_start)) [[unlikely]] {
                err.prepend_index(idx);
                return false;
            }
            cur = cur_io;
        } else {
            r.pos_ = static_cast<usize>(cur - p);
            if (!decode_object_text_impl(r, elem_desc, elem, err)) {
                err.prepend_index(idx);
                return false;
            }
            cur = p + r.pos_;
        }
        ++idx;
        if (end - cur >= 2 && *cur == ',' && cur[1] == '{') [[likely]] {
            ++cur;
            continue;
        }
        const ArraySepResult sep = advance_array_sep_slow(cur, end);
        cur = sep.next;
        if (sep.status > 0) continue;
        if (sep.status == 0) {
            if (r.depth_ > 0) --r.depth_;
            cur_io = cur;
            return true;
        }
        r.pos_ = static_cast<usize>(cur - p);
        r.fail_here(sep.err_code, sep.err_msg);
        return false;
    }
}

bool JsonFastAccess::decode_direct_text_opt_field(JsonReader &r, const JsonFieldDesc &f, unsigned char *member, JsonDecodeError &err) {
    skip_ws_fast(r);
    const StrView in = r.input();
    if (r.offset() < in.size() && in[r.offset()] == 'n') {
        if ((f.flags & kFieldRejectNull) != 0) {
            err.offset = r.offset();
            switch (f.kind) {
                case JsonFieldKind::OptBool:
                    err.code = JsonErrorCode::ExpectedBool;
                    err.detail.assign("expected boolean");
                    return false;
                case JsonFieldKind::OptI32:
                case JsonFieldKind::OptI64:
                case JsonFieldKind::OptU32:
                case JsonFieldKind::OptU64:
                    err.code = JsonErrorCode::ExpectedInt;
                    err.detail.assign("expected integer");
                    return false;
                case JsonFieldKind::OptF32:
                case JsonFieldKind::OptF64:
                    err.code = JsonErrorCode::ExpectedNumber;
                    err.detail.assign("expected number");
                    return false;
                case JsonFieldKind::OptLoiaString:
                    err.code = JsonErrorCode::ExpectedString;
                    err.detail.assign("expected string");
                    return false;
                case JsonFieldKind::OptNestedObject:
                    err.code = JsonErrorCode::ExpectedObject;
                    err.detail.assign("expected JSON object");
                    return false;
                default: loia::unreachable();
            }
        }
        if (!r.read_null()) return false;
        switch (f.kind) {
            case JsonFieldKind::OptBool: reinterpret_cast<Optional<bool> *>(member)->reset(); return true;
            case JsonFieldKind::OptI32: reinterpret_cast<Optional<i32> *>(member)->reset(); return true;
            case JsonFieldKind::OptI64: reinterpret_cast<Optional<i64> *>(member)->reset(); return true;
            case JsonFieldKind::OptU32: reinterpret_cast<Optional<u32> *>(member)->reset(); return true;
            case JsonFieldKind::OptU64: reinterpret_cast<Optional<u64> *>(member)->reset(); return true;
            case JsonFieldKind::OptF32: reinterpret_cast<Optional<f32> *>(member)->reset(); return true;
            case JsonFieldKind::OptF64: reinterpret_cast<Optional<f64> *>(member)->reset(); return true;
            case JsonFieldKind::OptLoiaString: reinterpret_cast<Optional<String> *>(member)->reset(); return true;
            case JsonFieldKind::OptNestedObject: f.mutate_fn(member, true); return true;
            default: loia::unreachable();
        }
    }
    switch (f.kind) {
        case JsonFieldKind::OptBool: {
            bool v{};
            if (!r.read_bool(v)) return false;
            reinterpret_cast<Optional<bool> *>(member)->emplace(v);
            return true;
        }
        case JsonFieldKind::OptI32: {
            i32 v{};
            if (!r.read_int(v)) return false;
            reinterpret_cast<Optional<i32> *>(member)->emplace(v);
            return true;
        }
        case JsonFieldKind::OptI64: {
            i64 v{};
            if (!decode_text_i64(r, v)) return false;
            reinterpret_cast<Optional<i64> *>(member)->emplace(v);
            return true;
        }
        case JsonFieldKind::OptU32: {
            u32 v{};
            if (!decode_text_u32(r, v, err)) return false;
            reinterpret_cast<Optional<u32> *>(member)->emplace(v);
            return true;
        }
        case JsonFieldKind::OptU64: {
            u64 v{};
            if (!decode_text_u64(r, v)) return false;
            reinterpret_cast<Optional<u64> *>(member)->emplace(v);
            return true;
        }
        case JsonFieldKind::OptF32: {
            f32 v{};
            if (!decode_text_f32(r, v, err)) return false;
            reinterpret_cast<Optional<f32> *>(member)->emplace(v);
            return true;
        }
        case JsonFieldKind::OptF64: {
            f64 v{};
            if (!decode_text_f64(r, v, err)) return false;
            reinterpret_cast<Optional<f64> *>(member)->emplace(v);
            return true;
        }
        case JsonFieldKind::OptLoiaString: {
            auto &opt = *reinterpret_cast<Optional<String> *>(member);
            String &s = opt.emplace();
            if (!r.read_string(s)) {
                opt.reset();
                return false;
            }
            return true;
        }
        case JsonFieldKind::OptNestedObject: {
            void *inner = f.mutate_fn(member, false);
            if (!decode_object_text_impl(r, *f.sub.ptr, inner, err)) {
                f.mutate_fn(member, true);
                return false;
            }
            return true;
        }
        default: loia::unreachable();
    }
}

bool JsonFastAccess::decode_direct_text_field_impl(JsonReader &r, const JsonFieldDesc &f, void *obj, JsonDecodeError &err) {
    unsigned char *member = static_cast<unsigned char *>(obj) + f.offset;
    switch (f.kind) {
        case JsonFieldKind::Bool: return r.read_bool(*reinterpret_cast<bool *>(member));
        case JsonFieldKind::I32: return r.read_int(*reinterpret_cast<i32 *>(member));
        case JsonFieldKind::I64: return decode_text_i64(r, *reinterpret_cast<i64 *>(member));
        case JsonFieldKind::U32: return decode_text_u32(r, *reinterpret_cast<u32 *>(member), err);
        case JsonFieldKind::U64: return decode_text_u64(r, *reinterpret_cast<u64 *>(member));
        case JsonFieldKind::F32: return decode_text_f32(r, *reinterpret_cast<f32 *>(member), err);
        case JsonFieldKind::F64: return decode_text_f64(r, *reinterpret_cast<f64 *>(member), err);
        case JsonFieldKind::LoiaString: return r.read_string(*reinterpret_cast<String *>(member));
        case JsonFieldKind::OptBool:
        case JsonFieldKind::OptI32:
        case JsonFieldKind::OptI64:
        case JsonFieldKind::OptU32:
        case JsonFieldKind::OptU64:
        case JsonFieldKind::OptF32:
        case JsonFieldKind::OptF64:
        case JsonFieldKind::OptLoiaString:
        case JsonFieldKind::OptNestedObject: return decode_direct_text_opt_field(r, f, member, err);
        case JsonFieldKind::VecI32:
            return decode_vec_text_fast(
                r, *reinterpret_cast<Vec<i32> *>(member), err,
                [](const char *&cur, const char *end, Vec<i32> &vec) noexcept -> bool {
                    i32 v = 0;
                    if (end - cur >= 12 && try_parse_i32_interior(cur, v)) [[likely]] {
                        vec.push_back(v);
                        return true;
                    }
                    return false;
                },
                [&](i32 &v) { return r.read_int(v); });
        case JsonFieldKind::VecI64:
            return decode_vec_text_fast(
                r, *reinterpret_cast<Vec<i64> *>(member), err,
                [](const char *&cur, const char *end, Vec<i64> &vec) noexcept -> bool {
                    i64 v = 0;
                    if (end - cur >= 21 && try_parse_i64_interior(cur, v)) [[likely]] {
                        vec.push_back(v);
                        return true;
                    }
                    return false;
                },
                [&](i64 &v) { return decode_text_i64(r, v); });
        case JsonFieldKind::VecF64:
            return decode_vec_text_fast(
                r, *reinterpret_cast<Vec<f64> *>(member), err,
                [](const char *&cur, const char *end, Vec<f64> &vec) noexcept -> bool {
                    f64 v = 0.0;
                    if (end - cur >= 24 && try_parse_f64_interior(cur, end, v)) [[likely]] {
                        vec.push_back(v);
                        return true;
                    }
                    return false;
                },
                [&](f64 &v) { return decode_text_f64(r, v, err); });
        case JsonFieldKind::VecLoiaString:
            return decode_vec_text_fast(
                r, *reinterpret_cast<Vec<String> *>(member), err,
                [](const char *&cur, const char *end, Vec<String> &vec) -> bool {
                    if (end - cur >= 17 && *cur == '"') [[likely]] {
                        String s;
                        if (try_parse_sso_string_interior(cur, s)) [[likely]] {
                            vec.push_back(loia::move(s));
                            return true;
                        }
                    }
                    return false;
                },
                [&](String &v) { return r.read_string(v); });
        case JsonFieldKind::NestedObject: return decode_object_text_impl(r, *f.sub.ptr, member, err);
        case JsonFieldKind::VecNestedObject: {
            const char *const p = r.input_.data();
            const char *cur = p + r.pos_;
            const char *const end = p + r.input_.size();
            const bool ok = decode_vec_nested_text(r, cur, end, f, member, err);
            if (ok) r.pos_ = static_cast<usize>(cur - p);
            return ok;
        }
        case JsonFieldKind::Custom: loia::unreachable();
    }
    return false;
}

template <bool Wide>
bool JsonFastAccess::decode_object_text_body(JsonReader &r, const char *&cur_io, const char *end, const JsonObjectDesc &desc, void *obj,
                                             JsonDecodeError &err, usize obj_start) {
    const char *const p = r.input_.data();
    const char *cur = cur_io;
    const JsonFieldDesc *const fields = desc.fields.data();
    const usize n = desc.fields.size();

    // Return code from out-of-line fallback key lookup: 0 = end of object (or error), 1 = skipped unknown key (continue), 2 = found field.
    struct KeyFallback {
        [[gnu::noinline]] static int run(JsonReader &reader, const JsonObjectDesc &d, bool &first_v, usize &hint_v, usize &found_v,
                                         usize &key_start_v, JsonDecodeError &e) {
            String scratch_key;
            StrView key_view{};
            if (!reader.next_object_key_view_with_offset(first_v, key_view, key_start_v, scratch_key)) return 0;
            found_v = find_field_with_hint(d.fields, key_view, hint_v);
            if (found_v == d.fields.size()) {
                if (d.allow_unknown || is_ignored_key(d.ignored_keys, key_view)) {
                    if (!reader.skip_value()) {
                        populate_from_reader(reader, e);
                        e.prepend_field(key_view);
                        return -1;
                    }
                    return 1;
                }
                e.code = JsonErrorCode::UnknownKey;
                e.offset = key_start_v;
                e.detail.assign("unknown key");
                e.prepend_field(key_view);
                return -1;
            }
            return 2;
        }
    };

    struct ConstTagCheck {
        [[gnu::noinline]] static bool run(JsonReader &reader, const JsonFieldDesc &fd, JsonDecodeError &e) {
            skip_ws_fast(reader);
            const usize val_start = reader.pos_;
            String scratch_val;
            StrView actual_view{};
            if (!reader.read_string_view(actual_view, scratch_val)) {
                populate_from_reader(reader, e);
                e.prepend_field(fd.name);
                return false;
            }
            if (actual_view != fd.const_value) {
                e.code = JsonErrorCode::ConstraintViolated;
                e.offset = val_start;
                e.detail.assign("constant tag mismatch");
                e.prepend_field(fd.name);
                return false;
            }
            return true;
        }
    };

    u64 seen_inline = 0;
    conditional_t<Wide, SmallVec<u64, 4>, u8> seen_words{};
    if constexpr (Wide) {
        seen_words.resize((n + 63) / 64, 0);
    }
    auto is_seen = [&](usize idx) noexcept -> bool {
        if constexpr (!Wide) {
            return (seen_inline & (u64{1} << idx)) != 0;
        } else {
            return (seen_words[idx >> 6] & (u64{1} << (idx & 63))) != 0;
        }
    };
    auto mark_seen = [&](usize idx) noexcept {
        if constexpr (!Wide) {
            seen_inline |= (u64{1} << idx);
        } else {
            seen_words[idx >> 6] |= (u64{1} << (idx & 63));
        }
    };

    usize hint = 0;
    bool first = true;

    for (;;) {
        usize found = n;
        usize key_start = 0;

        if constexpr (!Wide) {
            skip_ws_ptr(cur, end);
            if (cur < end && *cur == '}') {
                ++cur;
                if (r.depth_ > 0) --r.depth_;
                break;
            }
            // Speculative in-order wire-key match (also peeks past up to 3 omitted optional/defaultable fields).
            if (hint < n) {
                usize probe = hint;
                const usize skip_comma = first ? 1u : 0u;
                const usize name_off = first ? 1u : 2u;
                for (usize tries = 0; tries < 4 && probe < n; ++tries, ++probe) {
                    const JsonFieldDesc &cand = fields[probe];
                    if ((cand.flags & kFieldSkip) != 0) continue;
                    if ((cand.flags & kFieldSimpleKey) != 0) {
                        const char *const lit = cand.wire_key.data() + skip_comma;
                        const usize lit_len = cand.wire_key.size() - skip_comma;
                        if (end - cur >= static_cast<isize>(lit_len) && cur[name_off] == lit[name_off] &&
                            eq_bytes_fast(cur, lit, lit_len)) {
                            key_start = static_cast<usize>(cur - p) + name_off;
                            cur += lit_len;
                            first = false;
                            found = probe;
                            hint = (probe + 1 < n) ? (probe + 1) : 0;
                            break;
                        }
                    }
                    if ((cand.flags & (kFieldOptional | kFieldNullable | kFieldDefaultable)) == 0) break;
                }
            }
        }

        if (found == n) [[unlikely]] {
            r.pos_ = static_cast<usize>(cur - p);
            const int status = KeyFallback::run(r, desc, first, hint, found, key_start, err);
            cur = p + r.pos_;
            if (status < 0) return false;
            if (status == 0) break;
            if (status == 1) continue;
        }

        const JsonFieldDesc &f = fields[found];
        const bool was_seen = is_seen(found);
        if (was_seen && !desc.allow_duplicate) [[unlikely]] {
            r.pos_ = static_cast<usize>(cur - p);
            err.code = JsonErrorCode::DuplicateKey;
            err.offset = key_start;
            err.detail.assign("duplicate key");
            err.prepend_field(f.name);
            return false;
        }
        mark_seen(found);

        if ((f.flags & kFieldConstTag) != 0) [[unlikely]] {
            r.pos_ = static_cast<usize>(cur - p);
            if (!ConstTagCheck::run(r, f, err)) return false;
            cur = p + r.pos_;
            continue;
        }

        if constexpr (!Wide) {
            skip_ws_ptr(cur, end);
            unsigned char *const member = static_cast<unsigned char *>(obj) + f.offset;
            switch (f.kind) {
                case JsonFieldKind::LoiaString: {
                    String &s = *reinterpret_cast<String *>(member);
                    if (end - cur >= 17 && *cur == '"' && detail::StringBufAccess::is_short(s) && try_parse_sso_string_interior(cur, s))
                        [[likely]] {
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::I32: {
                    if (end - cur >= 12 && try_parse_i32_interior(cur, *reinterpret_cast<i32 *>(member))) [[likely]] {
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::Bool: {
                    if (end - cur >= 5) [[likely]] {
                        if (*cur == 't' && __builtin_memcmp(cur, "true", 4) == 0) {
                            *reinterpret_cast<bool *>(member) = true;
                            cur += 4;
                            continue;
                        }
                        if (*cur == 'f' && __builtin_memcmp(cur, "false", 5) == 0) {
                            *reinterpret_cast<bool *>(member) = false;
                            cur += 5;
                            continue;
                        }
                    }
                    break;
                }
                case JsonFieldKind::F64: {
                    if (end - cur >= 24 && try_parse_f64_interior(cur, end, *reinterpret_cast<f64 *>(member))) [[likely]] {
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::I64: {
                    if (end - cur >= 21 && try_parse_i64_interior(cur, *reinterpret_cast<i64 *>(member))) [[likely]] {
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::U64: {
                    if (end - cur >= 21 && try_parse_u64_interior(cur, *reinterpret_cast<u64 *>(member))) [[likely]] {
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::U32: {
                    if (end - cur >= 11 && try_parse_u32_interior(cur, *reinterpret_cast<u32 *>(member))) [[likely]] {
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::OptLoiaString: {
                    if (end - cur >= 17 && *cur == '"' &&
                        try_parse_opt_sso_string_interior(cur, *reinterpret_cast<Optional<String> *>(member))) [[likely]] {
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::OptI32: {
                    i32 v = 0;
                    if (end - cur >= 12 && *cur != 'n' && try_parse_i32_interior(cur, v)) [[likely]] {
                        reinterpret_cast<Optional<i32> *>(member)->emplace(v);
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::OptBool: {
                    if (end - cur >= 5) [[likely]] {
                        if (*cur == 't' && __builtin_memcmp(cur, "true", 4) == 0) {
                            reinterpret_cast<Optional<bool> *>(member)->emplace(true);
                            cur += 4;
                            continue;
                        }
                        if (*cur == 'f' && __builtin_memcmp(cur, "false", 5) == 0) {
                            reinterpret_cast<Optional<bool> *>(member)->emplace(false);
                            cur += 5;
                            continue;
                        }
                    }
                    break;
                }
                case JsonFieldKind::NestedObject: {
                    if (!was_seen && cur < end && *cur == '{' && r.depth_ < r.opts_.max_depth && f.sub.ptr->fields.size() <= 64)
                        [[likely]] {
                        const usize sub_start = static_cast<usize>(cur - p);
                        ++r.depth_;
                        ++cur;
                        cur_io = cur;
                        const bool ok = decode_object_text_body<false>(r, cur_io, end, *f.sub.ptr, member, err, sub_start);
                        cur = cur_io;
                        if (!ok) [[unlikely]] {
                            if (!err) populate_from_reader(r, err);
                            err.prepend_field(f.name);
                            return false;
                        }
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::OptNestedObject: {
                    if (cur < end && *cur == '{' && r.depth_ < r.opts_.max_depth && f.sub.ptr->fields.size() <= 64) [[likely]] {
                        void *inner = f.mutate_fn(member, false);
                        const usize sub_start = static_cast<usize>(cur - p);
                        ++r.depth_;
                        ++cur;
                        cur_io = cur;
                        const bool ok = decode_object_text_body<false>(r, cur_io, end, *f.sub.ptr, inner, err, sub_start);
                        cur = cur_io;
                        if (!ok) [[unlikely]] {
                            f.mutate_fn(member, true);
                            if (!err) populate_from_reader(r, err);
                            err.prepend_field(f.name);
                            return false;
                        }
                        continue;
                    }
                    break;
                }
                case JsonFieldKind::VecNestedObject: {
                    cur_io = cur;
                    const bool ok = decode_vec_nested_text(r, cur_io, end, f, member, err);
                    cur = cur_io;
                    if (!ok) [[unlikely]] {
                        if (!err) populate_from_reader(r, err);
                        err.prepend_field(f.name);
                        return false;
                    }
                    continue;
                }
                default: break;
            }
        }

        r.pos_ = static_cast<usize>(cur - p);
        const bool ok = (f.kind != JsonFieldKind::Custom && (f.kind != JsonFieldKind::NestedObject || !was_seen)) ?
                            decode_direct_text_field_impl(r, f, obj, err) :
                            f.read_text(r, obj, err);
        cur = p + r.pos_;
        if (!ok) [[unlikely]] {
            if (!err) populate_from_reader(r, err);
            err.prepend_field(f.name);
            return false;
        }
    }

    if (r.has_error()) [[unlikely]] {
        r.pos_ = static_cast<usize>(cur - p);
        populate_from_reader(r, err);
        return false;
    }

    if constexpr (!Wide) {
        if (desc.has_required_mask) {
            const u64 missing = desc.required_mask & ~seen_inline;
            if (missing != 0) [[unlikely]] {
                r.pos_ = static_cast<usize>(cur - p);
                const usize idx = static_cast<usize>(__builtin_ctzll(missing));
                err.code = JsonErrorCode::MissingKey;
                err.offset = obj_start;
                err.detail.assign("missing required key");
                err.prepend_field(fields[idx].name);
                return false;
            }
        } else {
            for (usize i = 0; i < n; ++i) {
                const JsonFieldDesc &f = fields[i];
                if ((f.flags & kFieldSkip) == 0 && (f.flags & kFieldRequired) != 0 && !is_seen(i)) {
                    r.pos_ = static_cast<usize>(cur - p);
                    err.code = JsonErrorCode::MissingKey;
                    err.offset = obj_start;
                    err.detail.assign("missing required key");
                    err.prepend_field(f.name);
                    return false;
                }
            }
        }
    } else {
        for (usize i = 0; i < n; ++i) {
            const JsonFieldDesc &f = fields[i];
            if ((f.flags & kFieldSkip) == 0 && (f.flags & kFieldRequired) != 0 && !is_seen(i)) {
                r.pos_ = static_cast<usize>(cur - p);
                err.code = JsonErrorCode::MissingKey;
                err.offset = obj_start;
                err.detail.assign("missing required key");
                err.prepend_field(f.name);
                return false;
            }
        }
    }

    if (desc.validate && !desc.validate(obj, err)) {
        r.pos_ = static_cast<usize>(cur - p);
        if (!err) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = obj_start;
            err.detail.assign("validation failed");
        } else if (err.offset == 0) {
            err.offset = obj_start;
        }
        return false;
    }

    cur_io = cur;
    return true;
}

bool JsonFastAccess::decode_object_text_impl(JsonReader &r, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err) {
    if (r.has_error()) [[unlikely]] {
        populate_from_reader(r, err);
        return false;
    }
    const char *const p = r.input_.data();
    const char *cur = p + r.pos_;
    const char *const end = p + r.input_.size();
    skip_ws_ptr(cur, end);
    const usize obj_start = static_cast<usize>(cur - p);
    if (cur >= end || *cur != '{' || r.depth_ >= r.opts_.max_depth) [[unlikely]] {
        r.pos_ = obj_start;
        if (!r.begin_object()) {
            populate_from_reader(r, err);
            return false;
        }
        cur = p + r.pos_;
    } else {
        ++r.depth_;
        ++cur;
    }

    const bool ok = (desc.fields.size() > 64) ? decode_object_text_body<true>(r, cur, end, desc, obj, err, obj_start) :
                                                decode_object_text_body<false>(r, cur, end, desc, obj, err, obj_start);
    if (ok) r.pos_ = static_cast<usize>(cur - p);
    return ok;
}

bool JsonFastAccess::decode_object_dom_impl(JsonRef ref, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err) {
    if (!ref.is_object()) {
        err.code = JsonErrorCode::ExpectedObject;
        err.offset = 0;
        err.detail.assign("expected JSON object");
        return false;
    }

    const JsonFieldDesc *const fields = desc.fields.data();
    const usize n = desc.fields.size();
    u64 seen_inline = 0;
    SmallVec<u64, 4> seen_words;
    if (n > 64) {
        seen_words.resize((n + 63) / 64, 0);
    }
    auto is_seen = [&](usize idx) noexcept -> bool {
        if (n <= 64) return (seen_inline & (u64{1} << idx)) != 0;
        return (seen_words[idx >> 6] & (u64{1} << (idx & 63))) != 0;
    };
    auto mark_seen = [&](usize idx) noexcept {
        if (n <= 64) {
            seen_inline |= (u64{1} << idx);
        } else {
            seen_words[idx >> 6] |= (u64{1} << (idx & 63));
        }
    };

    usize hint = 0;
    for (const auto &[k, v] : ref.members()) {
        const usize found = find_field_with_hint(desc.fields, k.view(), hint);
        if (found == n) {
            if (desc.allow_unknown || is_ignored_key(desc.ignored_keys, k.view())) {
                continue;
            }
            err.code = JsonErrorCode::UnknownKey;
            err.offset = 0;
            err.detail.assign("unknown key");
            err.prepend_field(k.view());
            return false;
        }

        const JsonFieldDesc &f = fields[found];
        const bool was_seen = is_seen(found);
        if (was_seen && !desc.allow_duplicate) {
            err.code = JsonErrorCode::DuplicateKey;
            err.offset = 0;
            err.detail.assign("duplicate key");
            err.prepend_field(f.name);
            return false;
        }
        mark_seen(found);

        if ((f.flags & kFieldConstTag) != 0) {
            const Optional<StrView> actual = v.try_str();
            if (!actual) {
                err.code = JsonErrorCode::ExpectedString;
                err.offset = 0;
                err.detail.assign("expected string");
                err.prepend_field(f.name);
                return false;
            }
            if (*actual != f.const_value) {
                err.code = JsonErrorCode::ConstraintViolated;
                err.offset = 0;
                err.detail.assign("constant tag mismatch");
                err.prepend_field(f.name);
                return false;
            }
            continue;
        }

        bool ok = false;
        if (f.kind != JsonFieldKind::Custom && (f.kind != JsonFieldKind::NestedObject || !was_seen)) {
            ok = decode_direct_dom_field(JsonRef(v), f, obj, err);
        } else {
            ok = f.read_dom(JsonRef(v), obj, err);
        }
        if (!ok) {
            if (!err) {
                err.code = JsonErrorCode::InvalidSyntax;
                err.offset = 0;
                err.detail.assign("field decode failed");
            }
            err.prepend_field(f.name);
            return false;
        }
    }

    if (desc.has_required_mask && n <= 64) {
        const u64 missing = desc.required_mask & ~seen_inline;
        if (missing != 0) {
            const usize idx = static_cast<usize>(__builtin_ctzll(missing));
            err.code = JsonErrorCode::MissingKey;
            err.offset = 0;
            err.detail.assign("missing required key");
            err.prepend_field(fields[idx].name);
            return false;
        }
    } else {
        for (usize i = 0; i < n; ++i) {
            const JsonFieldDesc &f = fields[i];
            if ((f.flags & kFieldSkip) == 0 && (f.flags & kFieldRequired) != 0 && !is_seen(i)) {
                err.code = JsonErrorCode::MissingKey;
                err.offset = 0;
                err.detail.assign("missing required key");
                err.prepend_field(f.name);
                return false;
            }
        }
    }

    if (desc.validate && !desc.validate(obj, err)) {
        if (!err) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = 0;
            err.detail.assign("validation failed");
        }
        return false;
    }

    return true;
}

template <bool Compact>
void JsonFastAccess::encode_object_impl(JsonWriter &w, const JsonObjectDesc &desc, const void *obj) {
    if constexpr (Compact) {
        put_char(w, '{');
    } else {
        w.begin_object();
    }
    const JsonFieldDesc *const fields = desc.fields.data();
    const usize n = desc.fields.size();
    const unsigned char *const base_p = static_cast<const unsigned char *>(obj);
    bool has_any = false;

    auto emit_key = [&](const JsonFieldDesc &f) {
        if constexpr (Compact) {
            if ((f.flags & kFieldSimpleKey) != 0) [[likely]] {
                const char *src = f.wire_key.data() + (has_any ? 0 : 1);
                const usize len = f.wire_key.size() - (has_any ? 0 : 1);
                ensure_space(w, len + 32);
                __builtin_memcpy(w.cur_.pos, src, len);
                w.cur_.pos += len;
            } else {
                if (has_any) put_char(w, ',');
                write_escaped_string_cur(w, f.name);
                put_char(w, ':');
            }
            has_any = true;
        } else {
            w.key(f.name);
        }
    };

    auto emit_null = [&](const JsonFieldDesc &f) {
        emit_key(f);
        if constexpr (Compact) {
            ensure_space(w, 4);
            __builtin_memcpy(w.cur_.pos, "null", 4);
            w.cur_.pos += 4;
        } else {
            w.write_null();
        }
    };

    auto emit_null_if_configured = [&](const JsonFieldDesc &f) {
        if ((f.flags & kFieldOptional) != 0 && (f.flags & kFieldEmitNull) != 0) emit_null(f);
    };

    auto emit_bool = [&](bool v) {
        if constexpr (Compact) {
            write_bool_cur(w, v);
        } else {
            w.write_bool(v);
        }
    };
    auto emit_i64 = [&](i64 v) {
        if constexpr (Compact) {
            write_i64_cur(w, v);
        } else {
            w.write_i64(v);
        }
    };
    auto emit_u64 = [&](u64 v) {
        if constexpr (Compact) {
            write_u64_cur(w, v);
        } else {
            w.write_u64(v);
        }
    };
    auto emit_f64 = [&](f64 v) {
        if constexpr (Compact) {
            write_f64_cur(w, v);
        } else {
            w.write_f64(v);
        }
    };
    auto emit_str = [&](StrView sv) {
        if constexpr (Compact) {
            write_escaped_string_cur(w, sv);
        } else {
            w.write_string(sv);
        }
    };

    auto emit_opt = [&]<class T, class EmitVal>(const JsonFieldDesc &f, const Optional<T> &opt, EmitVal &&emit_val) {
        if (!opt.has_value()) {
            emit_null_if_configured(f);
            return;
        }
        emit_key(f);
        emit_val(*opt);
    };

    auto emit_vec = [&]<class T, class EmitElem>(const JsonFieldDesc &f, const Vec<T> &vec, EmitElem &&emit_elem) {
        emit_key(f);
        if constexpr (Compact) {
            put_char(w, '[');
            for (usize i = 0; i < vec.size(); ++i) {
                if (i != 0) put_char(w, ',');
                emit_elem(vec[i]);
            }
            put_char(w, ']');
        } else {
            w.begin_array();
            for (const T &elem : vec) emit_elem(elem);
            w.end_array();
        }
    };

    SmallVec<JsonDefaultAction, 32> actions;
    if (w.opts_.skip_defaults && desc.mark_defaults) {
        actions.resize(n, JsonDefaultAction::Write);
        desc.mark_defaults(obj, Span<JsonDefaultAction>(actions.data(), n));
    }

    auto emit_field = [&](usize index) {
        const JsonFieldDesc &f = fields[index];
        if (!actions.empty()) {
            if (actions[index] == JsonDefaultAction::Omit) return;
            if (actions[index] == JsonDefaultAction::EmitNull) return emit_null(f);
        }
        if ((f.flags & kFieldSkip) != 0) return;
        if ((f.flags & kFieldConstTag) != 0) {
            emit_key(f);
            emit_str(f.const_value);
            return;
        }
        const unsigned char *member = base_p + f.offset;
        switch (f.kind) {
            case JsonFieldKind::Bool:
                emit_key(f);
                emit_bool(*reinterpret_cast<const bool *>(member));
                return;
            case JsonFieldKind::I32:
                emit_key(f);
                emit_i64(static_cast<i64>(*reinterpret_cast<const i32 *>(member)));
                return;
            case JsonFieldKind::I64:
                emit_key(f);
                emit_i64(*reinterpret_cast<const i64 *>(member));
                return;
            case JsonFieldKind::U32:
                emit_key(f);
                emit_u64(static_cast<u64>(*reinterpret_cast<const u32 *>(member)));
                return;
            case JsonFieldKind::U64:
                emit_key(f);
                emit_u64(*reinterpret_cast<const u64 *>(member));
                return;
            case JsonFieldKind::F32:
                emit_key(f);
                emit_f64(static_cast<f64>(*reinterpret_cast<const f32 *>(member)));
                return;
            case JsonFieldKind::F64:
                emit_key(f);
                emit_f64(*reinterpret_cast<const f64 *>(member));
                return;
            case JsonFieldKind::LoiaString:
                emit_key(f);
                emit_str(reinterpret_cast<const String *>(member)->view());
                return;
            case JsonFieldKind::OptBool: emit_opt(f, *reinterpret_cast<const Optional<bool> *>(member), emit_bool); return;
            case JsonFieldKind::OptI32:
                emit_opt(f, *reinterpret_cast<const Optional<i32> *>(member), [&](i32 v) { emit_i64(static_cast<i64>(v)); });
                return;
            case JsonFieldKind::OptI64: emit_opt(f, *reinterpret_cast<const Optional<i64> *>(member), emit_i64); return;
            case JsonFieldKind::OptU32:
                emit_opt(f, *reinterpret_cast<const Optional<u32> *>(member), [&](u32 v) { emit_u64(static_cast<u64>(v)); });
                return;
            case JsonFieldKind::OptU64: emit_opt(f, *reinterpret_cast<const Optional<u64> *>(member), emit_u64); return;
            case JsonFieldKind::OptF32:
                emit_opt(f, *reinterpret_cast<const Optional<f32> *>(member), [&](f32 v) { emit_f64(static_cast<f64>(v)); });
                return;
            case JsonFieldKind::OptF64: emit_opt(f, *reinterpret_cast<const Optional<f64> *>(member), emit_f64); return;
            case JsonFieldKind::OptLoiaString:
                emit_opt(f, *reinterpret_cast<const Optional<String> *>(member), [&](const String &s) { emit_str(s.view()); });
                return;
            case JsonFieldKind::NestedObject:
                emit_key(f);
                encode_object_impl<Compact>(w, *f.sub.ptr, member);
                return;
            case JsonFieldKind::OptNestedObject: {
                bool engaged = false;
                __builtin_memcpy(&engaged, member + f.aux, sizeof(bool));
                if (!engaged) {
                    emit_null_if_configured(f);
                    return;
                }
                emit_key(f);
                encode_object_impl<Compact>(w, *f.sub.ptr, member);
                return;
            }
            case JsonFieldKind::VecNestedObject: {
                const void *data_ptr = nullptr;
                usize count = 0;
                __builtin_memcpy(&data_ptr, member, sizeof(const void *));
                __builtin_memcpy(&count, member + sizeof(const void *), sizeof(usize));
                emit_key(f);
                if constexpr (Compact) {
                    put_char(w, '[');
                } else {
                    w.begin_array();
                }
                if (count > 0) {
                    const JsonObjectDesc &elem_desc = *f.sub.fn();
                    const unsigned char *elem_p = static_cast<const unsigned char *>(data_ptr);
                    const usize stride = f.aux;
                    for (usize i = 0; i < count; ++i) {
                        if constexpr (Compact) {
                            if (i != 0) put_char(w, ',');
                        }
                        encode_object_impl<Compact>(w, elem_desc, elem_p + i * stride);
                    }
                }
                if constexpr (Compact) {
                    put_char(w, ']');
                } else {
                    w.end_array();
                }
                return;
            }
            case JsonFieldKind::VecI32:
                emit_vec(f, *reinterpret_cast<const Vec<i32> *>(member), [&](i32 v) { emit_i64(static_cast<i64>(v)); });
                return;
            case JsonFieldKind::VecI64: emit_vec(f, *reinterpret_cast<const Vec<i64> *>(member), emit_i64); return;
            case JsonFieldKind::VecF64: emit_vec(f, *reinterpret_cast<const Vec<f64> *>(member), emit_f64); return;
            case JsonFieldKind::VecLoiaString:
                emit_vec(f, *reinterpret_cast<const Vec<String> *>(member), [&](const String &s) { emit_str(s.view()); });
                return;
            case JsonFieldKind::Custom: {
                if ((f.flags & (kFieldOptional | kFieldNullable)) != 0) {
                    if (f.is_present && !f.is_present(obj)) {
                        emit_null_if_configured(f);
                        return;
                    }
                }
                emit_key(f);
                if constexpr (Compact) {
                    w.stack_.push_back(0x03u);
                    w.after_key_ = true;
                    auto stack_guard = loia::make_defer([&]() noexcept {
                        w.after_key_ = false;
                        w.stack_.pop_back();
                    });
                    SuspendSession susp(w);
                    f.write(w, obj);
                } else {
                    SuspendSession susp(w);
                    f.write(w, obj);
                }
                return;
            }
        }
    };

    if ((desc.sort_output || w.opts_.sort_keys) && n > 1) {
        SmallVec<usize, 32> order;
        order.reserve(n);
        for (usize i = 0; i < n; ++i) order.push_back(i);
        loia::sort(order.begin(), order.end(), [&](usize a, usize b) noexcept {
            const int cmp = fields[a].name.compare(fields[b].name);
            return cmp != 0 ? (cmp < 0) : (a < b);
        });
        for (usize idx : order) emit_field(idx);
    } else {
        for (usize i = 0; i < n; ++i) emit_field(i);
    }
    if constexpr (Compact) {
        put_char(w, '}');
    } else {
        w.end_object();
    }
}

void JsonFastAccess::encode_object_entry(JsonWriter &w, const JsonObjectDesc &desc, const void *obj) {
    WriterSession sess(w);
    if (w.opts_.indent < 0) {
        before_value_cur(w);
        encode_object_impl<true>(w, desc, obj);
    } else {
        encode_object_impl<false>(w, desc, obj);
    }
}

bool decode_object_text(JsonReader &r, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err) {
    return JsonFastAccess::decode_object_text_impl(r, desc, obj, err);
}

bool decode_object_dom(JsonRef ref, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err) {
    return JsonFastAccess::decode_object_dom_impl(ref, desc, obj, err);
}

void encode_object(JsonWriter &w, const JsonObjectDesc &desc, const void *obj) { JsonFastAccess::encode_object_entry(w, desc, obj); }

bool decode_tagged_text(JsonReader &r, StrView tag_key, Span<const StrView> tags, Optional<usize> default_idx,
                        bool (*decode_alt)(usize idx, JsonReader &sub, void *var, JsonDecodeError &err), void *var, JsonDecodeError &err,
                        bool allow_duplicate) {
    if (r.has_error()) {
        populate_from_reader(r, err);
        return false;
    }
    r.skip_ws();
    const usize obj_start = r.offset();
    if (obj_start >= r.input().size()) {
        r.fail_here(JsonErrorCode::UnexpectedEof, "expected '{'");
        populate_from_reader(r, err);
        return false;
    }
    if (r.input()[obj_start] != '{') {
        r.fail_here(JsonErrorCode::ExpectedObject, "expected '{'");
        populate_from_reader(r, err);
        return false;
    }

    StrView raw;
    if (!r.read_raw_value(raw)) {
        populate_from_reader(r, err);
        return false;
    }

    JsonReadOptions sub_opts = r.options();
    sub_opts.allow_bom = false;
    JsonReader scan(raw, sub_opts);
    if (!scan.begin_object()) {
        populate_from_reader(scan, err);
        err.offset += obj_start;
        return false;
    }

    bool found_tag = false;
    bool tag_is_null = false;
    String tag_val;
    usize tag_val_offset = 0;
    String key;
    bool first = true;
    usize key_start = 0;
    while (scan.next_object_key_with_offset(first, key, key_start)) {
        if (key.view() == tag_key) {
            if (found_tag && !allow_duplicate) {
                err.code = JsonErrorCode::DuplicateKey;
                err.offset = obj_start + key_start;
                err.detail.assign("duplicate tag key");
                err.prepend_field(tag_key);
                return false;
            }
            scan.skip_ws();
            tag_val_offset = scan.offset();
            const JsonToken tok = scan.peek();
            if (tok == JsonToken::Null) {
                if (!scan.read_null()) {
                    populate_from_reader(scan, err);
                    err.offset += obj_start;
                    return false;
                }
                found_tag = true;
                tag_is_null = true;
                tag_val.clear();
            } else if (tok == JsonToken::String) {
                if (!scan.read_string(tag_val)) {
                    populate_from_reader(scan, err);
                    err.offset += obj_start;
                    return false;
                }
                found_tag = true;
                tag_is_null = false;
            } else {
                err.code = JsonErrorCode::ExpectedString;
                err.offset = obj_start + tag_val_offset;
                err.detail.assign("expected string tag value");
                err.prepend_field(tag_key);
                return false;
            }
            continue;
        }
        if (!scan.skip_value()) {
            populate_from_reader(scan, err);
            err.offset += obj_start;
            return false;
        }
    }
    if (scan.has_error()) {
        populate_from_reader(scan, err);
        err.offset += obj_start;
        return false;
    }

    usize alt_idx = tags.size();
    if (!found_tag || tag_is_null) {
        if (default_idx.has_value()) {
            alt_idx = *default_idx;
        } else {
            err.code = found_tag ? JsonErrorCode::ExpectedString : JsonErrorCode::MissingKey;
            err.offset = found_tag ? (obj_start + tag_val_offset) : obj_start;
            err.detail.assign(found_tag ? "expected string tag value" : "missing tag key");
            err.prepend_field(tag_key);
            return false;
        }
    } else {
        for (usize i = 0; i < tags.size(); ++i) {
            if (default_idx.has_value() && *default_idx == i && tags[i].empty()) continue;
            if (tags[i] == tag_val.view()) {
                alt_idx = i;
                break;
            }
        }
        if (alt_idx == tags.size()) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = obj_start + tag_val_offset;
            err.detail.assign("unknown tag value");
            err.prepend_field(tag_key);
            return false;
        }
    }

    JsonReader sub(raw, sub_opts);
    if (!decode_alt(alt_idx, sub, var, err)) {
        if (!err) populate_from_reader(sub, err);
        err.offset += obj_start;
        return false;
    }
    if (!sub.expect_eof()) {
        populate_from_reader(sub, err);
        err.offset += obj_start;
        return false;
    }
    return true;
}

bool decode_tagged_dom(JsonRef ref, StrView tag_key, Span<const StrView> tags, Optional<usize> default_idx,
                       bool (*decode_alt)(usize idx, JsonRef sub, void *var, JsonDecodeError &err), void *var, JsonDecodeError &err,
                       bool allow_duplicate) {
    if (!ref.is_object()) {
        err.code = JsonErrorCode::ExpectedObject;
        err.offset = 0;
        err.detail.assign("expected JSON object");
        return false;
    }

    bool found_tag = false;
    bool tag_is_null = false;
    StrView tag_val{};
    for (const auto &[k, v] : ref.members()) {
        if (k.view() != tag_key) continue;
        if (found_tag && !allow_duplicate) {
            err.code = JsonErrorCode::DuplicateKey;
            err.offset = 0;
            err.detail.assign("duplicate tag key");
            err.prepend_field(tag_key);
            return false;
        }
        if (v.is_null()) {
            found_tag = true;
            tag_is_null = true;
            tag_val = {};
        } else if (const Optional<StrView> tv = v.try_str()) {
            found_tag = true;
            tag_is_null = false;
            tag_val = *tv;
        } else {
            err.code = JsonErrorCode::ExpectedString;
            err.offset = 0;
            err.detail.assign("expected string tag value");
            err.prepend_field(tag_key);
            return false;
        }
    }

    usize alt_idx = tags.size();
    if (!found_tag || tag_is_null) {
        if (default_idx.has_value()) {
            alt_idx = *default_idx;
        } else {
            err.code = found_tag ? JsonErrorCode::ExpectedString : JsonErrorCode::MissingKey;
            err.offset = 0;
            err.detail.assign(found_tag ? "expected string tag value" : "missing tag key");
            err.prepend_field(tag_key);
            return false;
        }
    } else {
        for (usize i = 0; i < tags.size(); ++i) {
            if (default_idx.has_value() && *default_idx == i && tags[i].empty()) continue;
            if (tags[i] == tag_val) {
                alt_idx = i;
                break;
            }
        }
        if (alt_idx == tags.size()) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = 0;
            err.detail.assign("unknown tag value");
            err.prepend_field(tag_key);
            return false;
        }
    }

    if (!decode_alt(alt_idx, ref, var, err)) {
        if (!err) {
            err.code = JsonErrorCode::InvalidSyntax;
            err.offset = 0;
            err.detail.assign("tagged variant decode failed");
        }
        return false;
    }
    return true;
}

} // namespace detail

} // namespace loia
