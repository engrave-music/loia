module loia.text;

import loia.core;
import loia.alloc;

namespace loia {

String String::repeated(char ch, usize count) noexcept {
    String s;
    if (count == 0) return s;
    if (count <= sso_capacity) {
        loia::mem_set(s.rep_.shrt.buf, static_cast<unsigned char>(ch), count);
        s.set_short_len(count);
    } else {
        if (count > max_size()) loia::oom_abort();
        const usize cap = count > kMinHeapCap ? count : kMinHeapCap;
        char *p = static_cast<char *>(loia::alloc_bytes(cap + 1, 1));
        if (!p) loia::oom_abort();
        loia::mem_set(p, static_cast<unsigned char>(ch), count);
        p[count] = '\0';
        s.set_long(p, count, cap);
    }
    return s;
}

void String::shrink_to_fit() noexcept {
    if (!is_long()) return;
    const usize cur_len = rep_.lng.size;
    const usize cur_cap = long_cap();
    if (cur_len <= sso_capacity) {
        char *old_ptr = rep_.lng.ptr;
        loia::mem_copy(rep_.shrt.buf, old_ptr, cur_len);
        set_short_len(cur_len);
        loia::free_bytes(old_ptr, cur_cap + 1, 1);
        return;
    }
    if (cur_len < cur_cap) {
        void *p = loia::realloc_bytes(rep_.lng.ptr, cur_cap + 1, cur_len + 1, 1);
        if (p) {
            set_long(static_cast<char *>(p), cur_len, cur_len);
        }
    }
}

void String::destroy_long() noexcept { loia::free_bytes(rep_.lng.ptr, long_cap() + 1, 1); }

void String::init_long_from_bytes(const char *s, usize n) noexcept {
    if (n > max_size()) loia::oom_abort();
    const usize cap = n > kMinHeapCap ? n : kMinHeapCap;
    char *p = static_cast<char *>(loia::alloc_bytes(cap + 1, 1));
    if (!p) loia::oom_abort();
    loia::mem_copy(p, s, n);
    p[n] = '\0';
    set_long(p, n, cap);
}

usize String::grow_capacity(usize min_cap) const noexcept {
    if (!is_long()) {
        return min_cap > kMinHeapCap ? min_cap : kMinHeapCap;
    }
    const usize cur = long_cap();
    const usize half = cur >> 1;
    usize grown = (half > max_size() - cur) ? max_size() : (cur + half);
    if (grown < min_cap) grown = min_cap;
    return grown;
}

bool String::reallocate_to(usize new_cap) noexcept {
    if (!is_long()) {
        const usize cur_len = short_len();
        char *p = static_cast<char *>(loia::alloc_bytes(new_cap + 1, 1));
        if (!p) return false;
        loia::mem_copy(p, rep_.shrt.buf, cur_len + 1);
        set_long(p, cur_len, new_cap);
        return true;
    }
    const usize cur_cap = long_cap();
    void *p = loia::realloc_bytes(rep_.lng.ptr, cur_cap + 1, new_cap + 1, 1);
    if (!p) return false;
    rep_.lng.ptr = static_cast<char *>(p);
    rep_.lng.cap_with_flag = new_cap | kLongFlag;
    return true;
}

String String::concat(StrView a, StrView b) noexcept {
    const usize total = a.size() + b.size();
    if (total < a.size() || total > max_size()) loia::oom_abort();
    String out;
    if (total > sso_capacity) {
        const usize cap = total > kMinHeapCap ? total : kMinHeapCap;
        char *p = static_cast<char *>(loia::alloc_bytes(cap + 1, 1));
        if (!p) loia::oom_abort();
        loia::mem_copy(p, a.data(), a.size());
        loia::mem_copy(p + a.size(), b.data(), b.size());
        p[total] = '\0';
        out.set_long(p, total, cap);
        return out;
    }
    loia::mem_copy(out.rep_.shrt.buf, a.data(), a.size());
    loia::mem_copy(out.rep_.shrt.buf + a.size(), b.data(), b.size());
    out.set_short_len(total);
    return out;
}

void detail::StringBufAccess::grow(String &s, Cursor &c, usize need) noexcept {
    const usize cur_len = static_cast<usize>(c.pos - c.base);
    s.set_len(cur_len);
    if (need > String::max_size() - cur_len) loia::oom_abort();
    const usize min_cap = cur_len + need;
    const usize cur_cap = static_cast<usize>(c.end - c.base);
    usize new_cap = cur_cap < 128 ? 256 : (cur_cap > String::max_size() / 2 ? String::max_size() : cur_cap * 2);
    if (new_cap < min_cap) new_cap = min_cap;
    if (new_cap <= String::sso_capacity) new_cap = String::kMinHeapCap;
    if (!s.reallocate_to(new_cap)) loia::oom_abort();
    c.base = s.rep_.lng.ptr;
    c.pos = c.base + cur_len;
    c.end = c.base + s.long_cap();
}

const char *String::grow_for_write(const char *src, usize prefix, usize n) noexcept {
    if (n > max_size() - prefix) loia::oom_abort();
    const char *base = data();
    const bool aliases = aliases_range(src, base, base + size() + 1);
    const usize offset = aliases ? static_cast<usize>(src - base) : 0;
    reserve(prefix + n);
    return aliases ? data() + offset : src;
}

} // namespace loia
