module;

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <errno.h>

#include <unistd.h>
#endif

module loia.core;

namespace loia {

namespace {

// Raw, zero-allocation best-effort write to stderr for panic paths.
// Never constructs IoError or invokes FormatMessageW / strerror_r / allocator.
void raw_write_stderr_best_effort(const char *data, usize len) noexcept {
    if (len == 0) return;
#if defined(_WIN32)
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h == nullptr || h == INVALID_HANDLE_VALUE) return;
    usize offset = 0;
    while (offset < len) {
        const usize remaining = len - offset;
        const DWORD chunk = static_cast<DWORD>(remaining > 0x7fffffffU ? 0x7fffffffU : remaining);
        DWORD written = 0;
        if (!WriteFile(h, data + offset, chunk, &written, nullptr) || written == 0) {
            return;
        }
        offset += static_cast<usize>(written);
    }
#else
    usize offset = 0;
    while (offset < len) {
        const ssize_t n = ::write(STDERR_FILENO, data + offset, len - offset);
        if (n < 0) {
            if (errno == EINTR) continue;
            return;
        }
        if (n == 0) return;
        offset += static_cast<usize>(n);
    }
#endif
}

// Small diagnostics use a single write. Stream arbitrarily long names and
// messages without truncation, heap allocation, or a dependency on loia.text.
struct Diagnostic {
    char bytes[512];
    usize used = 0;

    void flush() noexcept {
        raw_write_stderr_best_effort(bytes, used);
        used = 0;
    }

    void append(StrView s) noexcept {
        if (s.empty()) return;
        if (s.size() > sizeof(bytes) - used) flush();
        if (s.size() > sizeof(bytes)) {
            raw_write_stderr_best_effort(s.data(), s.size());
            return;
        }
        __builtin_memcpy(bytes + used, s.data(), s.size());
        used += s.size();
    }

    void number(u32 n) noexcept {
        char digits[10];
        usize pos = sizeof(digits);
        do {
            digits[--pos] = static_cast<char>('0' + n % 10);
            n /= 10;
        } while (n);
        append(StrView(digits + pos, sizeof(digits) - pos));
    }

    void location(SourceLocation loc) noexcept {
        append(loc.file_name());
        append(":");
        number(loc.line());
        if (loc.column()) {
            append(":");
            number(loc.column());
        }
        if (*loc.function_name()) {
            append(" (");
            append(loc.function_name());
            append(")");
        }
    }
};

void report(StrView prefix, StrView msg, SourceLocation loc) noexcept {
    Diagnostic out;
    out.append(prefix);
    out.append(msg);
    if (msg.empty() || msg[msg.size() - 1] != '\n') out.append("\n");
    if (loc.valid()) {
        out.append("  at ");
        out.location(loc);
        out.append("\n");
    }
    out.flush();
}

} // namespace

[[noreturn]] void panic(StrView msg, SourceLocation loc) noexcept {
    report("loia panic: ", msg, loc);
    __builtin_trap();
}

[[noreturn]] void abort(StrView msg, SourceLocation loc) noexcept {
    report(msg.empty() ? "loia abort" : "loia abort: ", msg, loc);
    __builtin_trap();
}

namespace detail {

[[noreturn]] void panic_cstr(const char *msg, SourceLocation loc) noexcept { panic(StrView(msg ? msg : ""), loc); }

void report_oom(SourceLocation loc) noexcept { report("loia oom: ", "out of memory", loc); }

} // namespace detail

} // namespace loia

extern "C++" {

namespace loia::macro_rt {

[[noreturn]] void assert_fail_at(const char *expr, SourceLocation loc) noexcept {
    Diagnostic out;
    out.append("loia assert failed: ");
    if (loc.valid()) {
        out.location(loc);
    } else {
        out.append("<unknown>");
    }
    out.append(": ");
    out.append(expr ? expr : "<expr>");
    out.append("\n");
    out.flush();
    __builtin_trap();
}

[[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept {
    assert_fail_at(expr, SourceLocation(file ? file : "<unknown>", "", line > 0 ? static_cast<u32>(line) : 0));
}

} // namespace loia::macro_rt

namespace loia::detail {

[[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept { ::loia::macro_rt::assert_fail(expr, file, line); }

} // namespace loia::detail

} // extern "C++"
