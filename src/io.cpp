#include "loia/io.h"

#include "loia/assert.h"
#include "os_error_internal.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <errno.h>
#include <stdio.h>

#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <errno.h>

#include <unistd.h>
#endif

namespace loia::io {

namespace {

#if defined(_WIN32)

IoResult<void> write_handle(DWORD std_handle_id, Span<const u8> bytes) {
    if (bytes.empty()) return {};

    HANDLE h = GetStdHandle(std_handle_id);
    if (h == nullptr) {
        return detail::make_io_error(IoErrorCode::BrokenPipe, "standard handle is not attached");
    }
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        return detail::make_win32_error(err != 0 ? err : ERROR_INVALID_HANDLE, "io::write");
    }

    constexpr usize kMaxChunk = 0x7fffffffU;
    usize offset = 0;
    while (offset < bytes.size()) {
        const usize remaining = bytes.size() - offset;
        const DWORD chunk = static_cast<DWORD>(remaining > kMaxChunk ? kMaxChunk : remaining);
        DWORD written = 0;
        if (!WriteFile(h, bytes.data() + offset, chunk, &written, nullptr)) {
            return detail::make_win32_error(GetLastError(), "io::write");
        }
        if (written == 0) {
            return detail::make_io_error(IoErrorCode::Io, "WriteFile wrote 0 bytes");
        }
        offset += static_cast<usize>(written);
    }
    return {};
}

IoResult<void> set_fd_binary(FILE *stream, StrView context) {
    if (!stream) {
        return detail::make_io_error(IoErrorCode::BrokenPipe, context);
    }
    const int fd = _fileno(stream);
    if (fd < 0) {
        return detail::make_io_error(IoErrorCode::BrokenPipe, context);
    }
    if (_setmode(fd, _O_BINARY) == -1) {
        const int err = errno;
        const IoErrorCode code = (err == EBADF || err == EINVAL) ? IoErrorCode::InvalidInput : IoErrorCode::Io;
        return detail::make_io_error(code, context);
    }
    return {};
}

#else

IoResult<void> write_fd(int fd, Span<const u8> bytes) {
    if (bytes.empty()) return {};

    usize offset = 0;
    while (offset < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.data() + offset, bytes.size() - offset);
        if (n < 0) {
            if (errno == EINTR) continue;
            return detail::make_errno_error(errno, "io::write");
        }
        if (n == 0) {
            return detail::make_io_error(IoErrorCode::Io, "write returned 0 bytes");
        }
        offset += static_cast<usize>(n);
    }
    return {};
}

#endif

} // namespace

#if defined(_WIN32)

IoResult<void> write_stdout(Span<const u8> bytes) noexcept { return write_handle(STD_OUTPUT_HANDLE, bytes); }

IoResult<void> write_stderr(Span<const u8> bytes) noexcept { return write_handle(STD_ERROR_HANDLE, bytes); }

IoResult<void> flush_stdout() noexcept { return {}; }

IoResult<void> flush_stderr() noexcept { return {}; }

IoResult<void> set_stdout_binary() noexcept { return set_fd_binary(stdout, "io::set_stdout_binary"); }

IoResult<void> set_stdin_binary() noexcept { return set_fd_binary(stdin, "io::set_stdin_binary"); }

#else

IoResult<void> write_stdout(Span<const u8> bytes) noexcept { return write_fd(STDOUT_FILENO, bytes); }

IoResult<void> write_stderr(Span<const u8> bytes) noexcept { return write_fd(STDERR_FILENO, bytes); }

IoResult<void> flush_stdout() noexcept { return {}; }

IoResult<void> flush_stderr() noexcept { return {}; }

IoResult<void> set_stdout_binary() noexcept { return {}; }

IoResult<void> set_stdin_binary() noexcept { return {}; }

#endif

} // namespace loia::io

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

} // namespace

[[noreturn]] void panic(StrView msg) noexcept {
    constexpr StrView kPrefix = "loia panic: ";
    const bool needs_nl = msg.empty() || msg[msg.size() - 1] != '\n';
    const usize total = kPrefix.size() + msg.size() + (needs_nl ? 1u : 0u);

    char stack_buf[512];
    if (total <= sizeof(stack_buf)) {
        usize pos = 0;
        __builtin_memcpy(stack_buf + pos, kPrefix.data(), kPrefix.size());
        pos += kPrefix.size();
        if (!msg.empty()) {
            __builtin_memcpy(stack_buf + pos, msg.data(), msg.size());
            pos += msg.size();
        }
        if (needs_nl) {
            stack_buf[pos++] = '\n';
        }
        raw_write_stderr_best_effort(stack_buf, pos);
    } else {
        raw_write_stderr_best_effort(kPrefix.data(), kPrefix.size());
        if (!msg.empty()) {
            raw_write_stderr_best_effort(msg.data(), msg.size());
        }
        if (needs_nl) {
            raw_write_stderr_best_effort("\n", 1);
        }
    }
    __builtin_trap();
}

namespace detail {

[[noreturn]] void panic_cstr(const char *msg) noexcept { panic(StrView(msg ? msg : "")); }

} // namespace detail

namespace macro_rt {

[[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept {
    constexpr StrView kPrefix = "loia assert failed: ";
    const StrView f = file ? StrView(file) : StrView("<unknown>");
    const StrView e = expr ? StrView(expr) : StrView("<expr>");

    char line_buf[24];
    usize line_len = 0;
    {
        unsigned int u = line < 0 ? 0u - static_cast<unsigned int>(line) : static_cast<unsigned int>(line);
        char rev[24];
        usize n = 0;
        do {
            rev[n++] = static_cast<char>('0' + (u % 10u));
            u /= 10u;
        } while (u != 0u);
        if (line < 0) {
            line_buf[line_len++] = '-';
        }
        while (n > 0u) {
            line_buf[line_len++] = rev[--n];
        }
    }

    // "loia assert failed: " + file + ":" + line + ": " + expr + "\n"
    const usize total = kPrefix.size() + f.size() + 1u + line_len + 2u + e.size() + 1u;
    char stack_buf[512];
    if (total <= sizeof(stack_buf)) {
        usize pos = 0;
        __builtin_memcpy(stack_buf + pos, kPrefix.data(), kPrefix.size());
        pos += kPrefix.size();
        __builtin_memcpy(stack_buf + pos, f.data(), f.size());
        pos += f.size();
        stack_buf[pos++] = ':';
        __builtin_memcpy(stack_buf + pos, line_buf, line_len);
        pos += line_len;
        stack_buf[pos++] = ':';
        stack_buf[pos++] = ' ';
        __builtin_memcpy(stack_buf + pos, e.data(), e.size());
        pos += e.size();
        stack_buf[pos++] = '\n';
        raw_write_stderr_best_effort(stack_buf, pos);
    } else {
        raw_write_stderr_best_effort(kPrefix.data(), kPrefix.size());
        raw_write_stderr_best_effort(f.data(), f.size());
        raw_write_stderr_best_effort(":", 1u);
        raw_write_stderr_best_effort(line_buf, line_len);
        raw_write_stderr_best_effort(": ", 2u);
        raw_write_stderr_best_effort(e.data(), e.size());
        raw_write_stderr_best_effort("\n", 1u);
    }
    __builtin_trap();
}

} // namespace macro_rt

namespace detail {

[[noreturn]] void assert_fail(const char *expr, const char *file, int line) noexcept { macro_rt::assert_fail(expr, file, line); }

} // namespace detail

} // namespace loia
