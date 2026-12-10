module loia.sys;

import loia.core;
import loia.mem;
import loia.text;
import loia.containers.seq;

namespace loia::path {
namespace {

constexpr bool is_sep(char c) noexcept {
#if defined(_WIN32)
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

#if defined(_WIN32)
constexpr bool is_ascii_alpha(char c) noexcept { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

constexpr char ascii_lower(char c) noexcept { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
#endif

} // namespace

namespace detail {

// Shared internal root-geometry parser consumed by path.cpp and fs.cpp.
//   [0, root_name_end)        = root_name ("C:" or "//server/share")
//   [root_name_end, root_end) = root_directory ("/" or "\\")
void parse_root_raw(StrView path, usize &root_name_end, usize &root_end, bool &is_unc, bool &has_unc_share) noexcept {
    root_name_end = 0;
    root_end = 0;
    is_unc = false;
    has_unc_share = false;
#if defined(_WIN32)
    if (path.size() >= 2 && is_ascii_alpha(path[0]) && path[1] == ':') {
        root_name_end = 2;
        root_end = 2;
        if (path.size() > 2 && is_sep(path[2])) {
            root_end = 3;
            while (root_end < path.size() && is_sep(path[root_end])) ++root_end;
        }
        return;
    }
    if (path.size() >= 2 && is_sep(path[0]) && is_sep(path[1]) && (path.size() == 2 || !is_sep(path[2]))) {
        // UNC root name: "//server/share" (or "\\server\\share"), followed by optional root directory "/".
        usize i = 2;
        while (i < path.size() && !is_sep(path[i])) ++i;
        is_unc = true;
        usize after_server_sep = i;
        while (after_server_sep < path.size() && is_sep(path[after_server_sep])) ++after_server_sep;
        if (i > 2 && after_server_sep > i && after_server_sep < path.size()) {
            usize share_end = after_server_sep;
            while (share_end < path.size() && !is_sep(path[share_end])) ++share_end;
            root_name_end = share_end;
            root_end = share_end;
            has_unc_share = true;
            if (share_end < path.size() && is_sep(path[share_end])) {
                root_end = share_end + 1;
                while (root_end < path.size() && is_sep(path[root_end])) ++root_end;
            }
        } else {
            root_name_end = i;
            root_end = after_server_sep;
        }
        return;
    }
    if (!path.empty() && is_sep(path[0])) {
        root_end = 1;
        while (root_end < path.size() && is_sep(path[root_end])) ++root_end;
        return;
    }
#else
    if (!path.empty() && path[0] == '/') {
        root_end = 1;
        while (root_end < path.size() && path[root_end] == '/') ++root_end;
    }
#endif
}

} // namespace detail

namespace {

struct RootSpan {
    usize root_name_end = 0;
    usize root_end = 0;
    bool is_unc = false;
    bool has_unc_share = false;
};

RootSpan parse_root(StrView path) noexcept {
    RootSpan r;
    detail::parse_root_raw(path, r.root_name_end, r.root_end, r.is_unc, r.has_unc_share);
    return r;
}

bool component_equal(StrView a, StrView b) noexcept {
#if defined(_WIN32)
    if (a.size() != b.size()) return false;
    for (usize i = 0; i < a.size(); ++i) {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) return false;
    }
    return true;
#else
    return a == b;
#endif
}

bool roots_equal(StrView p1, const RootSpan &r1, StrView p2, const RootSpan &r2) noexcept {
    if (r1.is_unc != r2.is_unc) return false;
    if (r1.is_unc) {
        if (r1.has_unc_share != r2.has_unc_share) return false;
        const auto split_unc = [](StrView s) noexcept -> Pair<StrView, StrView> {
            usize i = 2;
            while (i < s.size() && !is_sep(s[i])) ++i;
            const StrView server = s.substr(2, i - 2);
            while (i < s.size() && is_sep(s[i])) ++i;
            return {server, s.substr(i)};
        };
        const auto [s1, sh1] = split_unc(p1.substr(0, r1.root_name_end));
        const auto [s2, sh2] = split_unc(p2.substr(0, r2.root_name_end));
        return component_equal(s1, s2) && component_equal(sh1, sh2);
    }
    const StrView rn1 = p1.substr(0, r1.root_name_end);
    const StrView rn2 = p2.substr(0, r2.root_name_end);
    const bool rd1 = r1.root_end > r1.root_name_end;
    const bool rd2 = r2.root_end > r2.root_name_end;
    return component_equal(rn1, rn2) && rd1 == rd2;
}

struct ComponentCursor {
    StrView path;
    usize pos = 0;

    bool next(StrView &out) noexcept {
        while (pos < path.size() && is_sep(path[pos])) ++pos;
        if (pos >= path.size()) return false;
        const usize start = pos;
        while (pos < path.size() && !is_sep(path[pos])) ++pos;
        out = path.substr(start, pos - start);
        return true;
    }
};

Vec<StrView> split_components(StrView path, RootSpan &root) {
    root = parse_root(path);
    Vec<StrView> parts;
    ComponentCursor cursor{path, root.root_end};
    StrView comp;
    while (cursor.next(comp)) {
        parts.push_back(comp);
    }
    return parts;
}

} // namespace

bool is_valid_utf8(StrView text) noexcept {
    const auto *data = reinterpret_cast<const unsigned char *>(text.data());
    const usize n = text.size();
    for (usize i = 0; i < n;) {
        const unsigned char b0 = data[i];
        if (b0 <= 0x7Fu) {
            ++i;
            continue;
        }
        if (b0 >= 0xC2u && b0 <= 0xDFu) {
            if (i + 1 >= n || (data[i + 1] & 0xC0u) != 0x80u) return false;
            i += 2;
            continue;
        }
        if (b0 >= 0xE0u && b0 <= 0xEFu) {
            if (i + 2 >= n) return false;
            const unsigned char b1 = data[i + 1];
            const unsigned char b2 = data[i + 2];
            if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return false;
            if (b0 == 0xE0u && b1 < 0xA0u) return false;  // overlong
            if (b0 == 0xEDu && b1 >= 0xA0u) return false; // UTF-16 surrogates
            i += 3;
            continue;
        }
        if (b0 >= 0xF0u && b0 <= 0xF4u) {
            if (i + 3 >= n) return false;
            const unsigned char b1 = data[i + 1];
            const unsigned char b2 = data[i + 2];
            const unsigned char b3 = data[i + 3];
            if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return false;
            if (b0 == 0xF0u && b1 < 0x90u) return false; // overlong
            if (b0 == 0xF4u && b1 > 0x8Fu) return false; // > U+10FFFF
            i += 4;
            continue;
        }
        return false;
    }
    return true;
}

String to_generic(StrView path) noexcept {
    String result(path);
#if defined(_WIN32)
    for (char &c : result) {
        if (c == '\\') c = '/';
    }
#endif
    return result;
}

bool is_absolute(StrView path) noexcept {
    const RootSpan r = parse_root(path);
#if defined(_WIN32)
    return r.is_unc ? r.has_unc_share : (r.root_name_end > 0 && r.root_end > r.root_name_end);
#else
    return r.root_end > 0;
#endif
}

bool has_root_name(StrView path) noexcept { return parse_root(path).root_name_end > 0; }

bool has_root_directory(StrView path) noexcept {
    const RootSpan r = parse_root(path);
    return r.root_end > r.root_name_end;
}

String join(StrView base, StrView child) noexcept {
    if (child.empty()) return String(base);
    if (base.empty() || is_absolute(child)) return String(child);
#if defined(_WIN32)
    if (has_root_name(child)) return String(child);
    if (has_root_directory(child)) {
        const RootSpan base_root = parse_root(base);
        if (base_root.root_name_end > 0) {
            String result(base.substr(0, base_root.root_name_end));
            result.append(child);
            return result;
        }
        return String(child);
    }
#endif
    String result;
    result.reserve(base.size() + 1 + child.size());
    result.append(base);
#if defined(_WIN32)
    const bool needs_sep = !is_sep(result.back()) && !(result.size() == 2 && is_ascii_alpha(result[0]) && result[1] == ':');
#else
    const bool needs_sep = !is_sep(result.back());
#endif
    if (needs_sep) result.push_back('/');
    result.append(child);
    return result;
}

String join(StrView a, StrView b, StrView c) noexcept { return join(join(a, b), c); }

String join(Span<const StrView> parts) noexcept {
    if (parts.empty()) return {};
    String result(parts[0]);
    for (usize i = 1; i < parts.size(); ++i) {
        result = join(result, parts[i]);
    }
    return result;
}

StrView parent(StrView path) noexcept {
    if (path.empty()) return {};
    const RootSpan r = parse_root(path);
    if (r.root_end == path.size()) return path; // Root fixpoint ("/", "C:/", "C:", "//server/share/").
    usize end = path.size();
    if (is_sep(path[end - 1])) {
        // Trailing separator: strip the trailing separators (matches std::filesystem::path::parent_path).
        while (end > r.root_end && is_sep(path[end - 1])) --end;
        return path.substr(0, end);
    }
    // Strip final filename component.
    while (end > r.root_end && !is_sep(path[end - 1])) --end;
    if (end == r.root_end) {
        return path.substr(0, r.root_end);
    }
    // Strip separator(s) preceding the removed filename.
    while (end > r.root_end && is_sep(path[end - 1])) --end;
    return path.substr(0, end);
}

StrView filename(StrView path) noexcept {
    if (path.empty()) return {};
    const RootSpan r = parse_root(path);
    if (r.root_end == path.size()) return {};
    if (is_sep(path.back())) return {};
    usize pos = path.size();
    while (pos > r.root_end && !is_sep(path[pos - 1])) --pos;
    return path.substr(pos);
}

StrView extension(StrView path) noexcept {
    const StrView fn = filename(path);
    if (fn.empty() || fn == "." || fn == "..") return {};
    const auto dot = fn.rfind('.');
    if (!dot || *dot == 0) return {};
    return fn.substr(*dot);
}

StrView stem(StrView path) noexcept {
    const StrView fn = filename(path);
    const StrView ext = extension(path);
    return fn.substr(0, fn.size() - ext.size());
}

String lexically_normal(StrView path) noexcept {
    if (path.empty()) return {};
    const String generic = to_generic(path);
    const RootSpan r = parse_root(generic);
    const StrView root_name = generic.view().substr(0, r.root_name_end);
    const bool has_root_dir = r.root_end > r.root_name_end;

    Vec<StrView> components;
    usize i = r.root_end;
    while (i < generic.size()) {
        while (i < generic.size() && generic[i] == '/') ++i;
        if (i >= generic.size()) break;
        usize j = i;
        while (j < generic.size() && generic[j] != '/') ++j;
        const StrView part = generic.view().substr(i, j - i);
        i = j;
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            if (!components.empty() && components.back() != "..") {
                components.pop_back();
            } else if (!has_root_dir && !r.is_unc) {
                components.push_back(part);
            }
        } else {
            components.push_back(part);
        }
    }

    String result;
    result.reserve(generic.size());
    if (r.is_unc && r.has_unc_share) {
        usize s_end = 2;
        while (s_end < r.root_name_end && generic[s_end] != '/') ++s_end;
        usize sh_start = s_end;
        while (sh_start < r.root_name_end && generic[sh_start] == '/') ++sh_start;
        result.append("//");
        result.append(generic.view().substr(2, s_end - 2));
        result.push_back('/');
        result.append(generic.view().substr(sh_start, r.root_name_end - sh_start));
        if (!components.empty()) result.push_back('/');
    } else {
        result.append(root_name);
        if (has_root_dir) result.push_back('/');
    }
    for (usize k = 0; k < components.size(); ++k) {
        if (k > 0) result.push_back('/');
        result.append(components[k]);
    }
    if (result.empty()) return ".";
    return result;
}

String lexically_relative(StrView path, StrView base) noexcept {
    const String norm_p = lexically_normal(path);
    const String norm_b = lexically_normal(base);
    RootSpan rp{};
    RootSpan rb{};
    const auto cp = split_components(norm_p, rp);
    const auto cb = split_components(norm_b, rb);
    if (!roots_equal(norm_p, rp, norm_b, rb)) return {};

    usize common = 0;
    while (common < cp.size() && common < cb.size() && component_equal(cp[common], cb[common])) {
        ++common;
    }

    // Check for unresolvable ".." in remaining base.
    int up = 0;
    for (usize i = common; i < cb.size(); ++i) {
        if (cb[i] == "..") {
            --up;
        } else if (cb[i] != ".") {
            ++up;
        }
    }
    if (up < 0) return {};

    String result;
    for (int k = 0; k < up; ++k) {
        if (!result.empty()) result.push_back('/');
        result.append("..");
    }
    for (usize i = common; i < cp.size(); ++i) {
        if (cp[i] == ".") continue;
        if (!result.empty()) result.push_back('/');
        result.append(cp[i]);
    }
    if (result.empty()) return ".";
    return result;
}

bool is_prefix(StrView prefix, StrView path) noexcept {
    const RootSpan rp = parse_root(prefix);
    const RootSpan rt = parse_root(path);
    if (!roots_equal(prefix, rp, path, rt)) return false;
    ComponentCursor cp{prefix, rp.root_end};
    ComponentCursor ct{path, rt.root_end};
    StrView a;
    StrView b;
    while (cp.next(a)) {
        if (!ct.next(b)) return false;
        if (!component_equal(a, b)) return false;
    }
    return true;
}

bool equal(StrView lhs, StrView rhs) noexcept {
    const RootSpan rl = parse_root(lhs);
    const RootSpan rr = parse_root(rhs);
    if (!roots_equal(lhs, rl, rhs, rr)) return false;
    ComponentCursor cl{lhs, rl.root_end};
    ComponentCursor cr{rhs, rr.root_end};
    StrView a;
    StrView b;
    for (;;) {
        const bool hl = cl.next(a);
        const bool hr = cr.next(b);
        if (hl != hr) return false;
        if (!hl) return true;
        if (!component_equal(a, b)) return false;
    }
}

} // namespace loia::path
