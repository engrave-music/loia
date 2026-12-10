module;

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>

#include <errno.h>
#include <stdio.h>

#include <fcntl.h>
#include <windows.h>
#else
#include <errno.h>

#include <unistd.h>
#endif

module loia.sys;

import loia.core;
import loia.text;
import loia.internal.os_error;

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
