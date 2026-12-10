module;

#if defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

module loia.text;

import loia.core;
import loia.mem;

namespace loia::utf8 {

namespace {

usize ascii_prefix(const char *p, usize n) noexcept {
    usize i = 0;
#if defined(__SSE2__)
    while (n - i >= 16) {
        const auto bytes = _mm_loadu_si128(reinterpret_cast<const __m128i_u *>(p + i));
        const unsigned high = static_cast<unsigned>(_mm_movemask_epi8(bytes));
        if (high != 0) return i + static_cast<usize>(__builtin_ctz(high));
        i += 16;
    }
#elif defined(__ARM_NEON)
    while (n - i >= 16) {
        const uint8x16_t bytes = vld1q_u8(reinterpret_cast<const u8 *>(p + i));
        // Folding the halves also works on NEON targets without horizontal max.
        const uint8x8_t halves = vmax_u8(vget_low_u8(bytes), vget_high_u8(bytes));
        if (vget_lane_u64(vreinterpret_u64_u8(halves), 0) & 0x8080808080808080ULL) break;
        i += 16;
    }
#endif
    while (n - i >= sizeof(u64)) {
        u64 word;
        __builtin_memcpy(&word, p + i, sizeof(word));
        const u64 high = word & 0x8080808080808080ULL;
        if (high != 0) {
            static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__);
            return i + (static_cast<usize>(__builtin_ctzll(high)) >> 3);
        }
        i += sizeof(word);
    }
    while (i < n && static_cast<u8>(p[i]) < 0x80) ++i;
    return i;
}

} // namespace

Decoded decode_prev(StrView s, usize end_offset) noexcept {
    const StrView prefix = s.substr(0, end_offset);
    const usize end = prefix.size();
    if (end == 0) return {};
    usize start = end - 1;
    while (start > 0 && end - start < 4 && (static_cast<u8>(prefix[start]) & 0xC0) == 0x80) --start;
    const Decoded d = decode_next(prefix, start);
    if (d.len == end - start) return d;
    // The last byte was a continuation beyond the candidate lead's valid prefix.
    return {0xFFFD, 1, false};
}

Optional<usize> find_invalid(StrView s) noexcept {
    for (usize i = 0; i < s.size();) {
        if (static_cast<u8>(s[i]) < 0x80) {
            i += ascii_prefix(s.data() + i, s.size() - i);
            if (i == s.size()) break;
        }
        const Decoded d = decode_next(s, i);
        if (!d.valid) return i;
        i += d.len;
    }
    return nullopt;
}

bool is_valid(StrView s) noexcept { return !find_invalid(s); }

void append(String &out, char32_t cp) noexcept {
    char bytes[4];
    u8 len = encode(cp, bytes);
    if (len == 0) len = encode(0xFFFD, bytes);
    out.append(bytes, len);
}

void append(StrBuf &out, char32_t cp) noexcept { append(detail::StrBufAccess::buffer(out), cp); }

String replace_invalid(StrView s) noexcept {
    auto bad = find_invalid(s);
    if (!bad) return String(s);

    String out = String::with_capacity(s.size());
    do {
        out.append(s.substr(0, *bad));
        append(out, 0xFFFD);
        s = s.substr(*bad + decode_next(s, *bad).len);
        bad = find_invalid(s);
    } while (bad);
    out.append(s);
    return out;
}

usize codepoint_count(StrView s) noexcept {
    usize count = 0;
    for (usize i = 0; i < s.size();) {
        if (static_cast<u8>(s[i]) < 0x80) {
            const usize n = ascii_prefix(s.data() + i, s.size() - i);
            count += n;
            i += n;
        } else {
            i += decode_next(s, i).len;
            ++count;
        }
    }
    return count;
}

usize byte_offset_for_codepoint(StrView s, usize cp_index) noexcept {
    usize i = 0;
    while (cp_index != 0 && i < s.size()) {
        if (static_cast<u8>(s[i]) < 0x80) {
            const usize available = s.size() - i;
            const usize n = ascii_prefix(s.data() + i, cp_index < available ? cp_index : available);
            cp_index -= n;
            i += n;
        } else {
            i += decode_next(s, i).len;
            --cp_index;
        }
    }
    return i;
}

} // namespace loia::utf8
