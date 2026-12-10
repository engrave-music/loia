// Pure depfile parsing, path normalization, and candidate pruning logic for depprune.
// Shared between depprune.cpp and depprune_test.cpp.

#pragma once

#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace depprune {

inline bool starts_with(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

inline bool is_drive_segment(std::string_view seg) {
    return seg.size() == 2 && seg[1] == ':' && ((seg[0] >= 'a' && seg[0] <= 'z') || (seg[0] >= 'A' && seg[0] <= 'Z'));
}

// Returns true if `s` contains any non-ASCII byte (>= 0x80). On case-insensitive
// filesystems (Windows NTFS), ASCII-only folding cannot equate non-ASCII case
// variants (e.g. 'É' vs 'é'), so non-ASCII candidates are conservatively kept.
inline bool has_non_ascii(std::string_view s) {
    for (unsigned char ch : s) {
        if (ch >= 0x80) return true;
    }
    return false;
}

// Lexically normalizes a path for comparison: '/' separators, optional ASCII
// case folding (Windows), stripped extended-length '\\?\' prefix, resolved '.'
// and '..' segments, and stripped `cwd` prefix when `cwd` is non-empty.
// `cwd` must already be normalized with the same `case_insensitive` setting.
inline std::string normalize_path(std::string_view raw, std::string_view cwd, bool case_insensitive) {
    std::string p(raw);
    for (char &c : p) {
        if (c == '\\') c = '/';
        if (case_insensitive && c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    if (p.size() >= 6 && p.compare(0, 4, "//?/") == 0 && is_drive_segment(std::string_view(p).substr(4, 2))) {
        p.erase(0, 4);
    }

    bool absolute = !p.empty() && p[0] == '/';
    std::vector<std::string_view> parts;
    std::string_view rest(p);
    while (!rest.empty()) {
        size_t slash = rest.find('/');
        std::string_view seg = rest.substr(0, slash);
        rest = slash == std::string_view::npos ? std::string_view() : rest.substr(slash + 1);
        if (seg.empty() || seg == ".") continue;
        if (seg == "..") {
            if (!parts.empty() && parts.back() != "..") {
                if (parts.size() == 1 && is_drive_segment(parts[0])) continue;
                parts.pop_back();
            } else if (!absolute) {
                parts.push_back(seg);
            }
            continue;
        }
        parts.push_back(seg);
    }

    std::string out = absolute ? "/" : "";
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i != 0) out.push_back('/');
        out.append(parts[i]);
    }

    if (!cwd.empty()) {
        if (cwd == "/") {
            if (out.size() > 1 && out[0] == '/') out.erase(0, 1);
        } else if (out.size() > cwd.size() && out.compare(0, cwd.size(), cwd) == 0 && out[cwd.size()] == '/') {
            out.erase(0, cwd.size() + 1);
        }
    }
    return out;
}

// Parses a Make-style dependency file as written by Clang (-MD/-MF).
// Returns false if it does not look like a valid depfile (missing target or
// zero prerequisites). Targets (tokens ending in ':') are skipped.
inline bool parse_depfile(std::string_view text, std::string_view cwd, bool case_insensitive, std::unordered_set<std::string> &deps) {
    std::string token;
    bool saw_target = false;
    auto flush = [&] {
        if (token.empty()) return;
        if (token.back() == ':') {
            saw_target = true;
        } else if (saw_target) {
            deps.insert(normalize_path(token, cwd, case_insensitive));
        }
        token.clear();
    };

    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c == '\\' && i + 1 < text.size()) {
            char next = text[i + 1];
            if (next == '\n') {
                ++i;
                flush();
                continue;
            }
            if (next == '\r' && i + 2 < text.size() && text[i + 2] == '\n') {
                i += 2;
                flush();
                continue;
            }
            if (next == ' ' || next == '#' || next == '\\' || next == ':') {
                token.push_back(next);
                ++i;
                continue;
            }
            token.push_back(c);
            continue;
        }
        if (c == '$' && i + 1 < text.size() && text[i + 1] == '$') {
            token.push_back('$');
            ++i;
            continue;
        }
        if (c == ':' && !token.empty() &&
            (i + 1 == text.size() || text[i + 1] == ' ' || text[i + 1] == '\t' || text[i + 1] == '\r' || text[i + 1] == '\n')) {
            token.push_back(':');
            flush();
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            flush();
            continue;
        }
        token.push_back(c);
    }
    flush();
    return saw_target && !deps.empty();
}

// Splits text into non-empty lines, stripping trailing '\r'.
inline std::vector<std::string> split_nonempty_lines(std::string_view text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string_view::npos) end = text.size();
        std::string_view line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (!line.empty()) lines.emplace_back(line);
        start = end == std::string_view::npos ? text.size() : end + 1;
    }
    return lines;
}

// Computes unused candidates from a Make-style depfile. Fails open (returns empty)
// if the depfile fails to parse.
// `keep_if_used` contains `(trigger_path, dependent_path)` pairs: if `trigger_path`
// is present in the depfile, `dependent_path` is treated as used as well (e.g. an
// unembedded module's `.cppm`/headers stay staged whenever its `.pcm` was loaded).
inline bool select_unused_from_depfile(std::string_view depfile_text, std::string_view cwd, bool case_insensitive,
                                       const std::vector<std::string> &candidates, std::vector<std::string> &unused_out,
                                       const std::vector<std::pair<std::string, std::string>> &keep_if_used = {}) {
    unused_out.clear();
    std::unordered_set<std::string> deps;
    if (!parse_depfile(depfile_text, cwd, case_insensitive, deps)) return false;
    for (const auto &kv : keep_if_used) {
        if ((case_insensitive && has_non_ascii(kv.first)) || deps.find(normalize_path(kv.first, cwd, case_insensitive)) != deps.end()) {
            deps.insert(normalize_path(kv.second, cwd, case_insensitive));
        }
    }
    for (const std::string &c : candidates) {
        if (case_insensitive && has_non_ascii(c)) continue;
        if (deps.find(normalize_path(c, cwd, case_insensitive)) == deps.end()) {
            unused_out.push_back(c);
        }
    }
    return true;
}

// Filters an upstream unused-inputs list down to `candidates`, preserving
// candidate spelling.
inline void filter_unused_candidates(std::string_view upstream_text, std::string_view cwd, bool case_insensitive,
                                     const std::vector<std::string> &candidates, std::vector<std::string> &unused_out) {
    unused_out.clear();
    std::unordered_set<std::string> upstream;
    for (const std::string &line : split_nonempty_lines(upstream_text)) {
        upstream.insert(normalize_path(line, cwd, case_insensitive));
    }
    for (const std::string &c : candidates) {
        if (case_insensitive && has_non_ascii(c)) continue;
        if (upstream.find(normalize_path(c, cwd, case_insensitive)) != upstream.end()) {
            unused_out.push_back(c);
        }
    }
}

} // namespace depprune
