module;

#if defined(_WIN32)
#include <io.h>

#include <errno.h>
#include <stdio.h>

#include <fcntl.h>
#else
#include <errno.h>

#include <unistd.h>
#endif

module loia.sys;

import loia.core;
import loia.text;
import loia.containers.seq;
import loia.internal.os_error;
import loia.internal.win32;

namespace loia::io {

#if defined(_WIN32)
using namespace loia::win32;
#endif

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

IoResult<usize> read_stdin(Span<u8> buffer) noexcept {
    if (buffer.empty()) return usize{0};
    const usize count = buffer.size() > 0x7ffff000u ? 0x7ffff000u : buffer.size();
#if defined(_WIN32)
    const HANDLE handle = GetStdHandle(STD_INPUT_HANDLE);
    if (!handle) return detail::make_io_error(IoErrorCode::BrokenPipe, "stdin is not attached");
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        return detail::make_win32_error(error ? error : ERROR_INVALID_HANDLE, "io::read_stdin");
    }
    DWORD n = 0;
    if (!ReadFile(handle, buffer.data(), static_cast<DWORD>(count), &n, nullptr)) {
        const DWORD error = GetLastError();
        if (error == ERROR_BROKEN_PIPE || error == ERROR_HANDLE_EOF) return usize{0};
        return detail::make_win32_error(error, "io::read_stdin");
    }
    return static_cast<usize>(n);
#else
    for (;;) {
        const ssize_t n = ::read(STDIN_FILENO, buffer.data(), count);
        if (n >= 0) return static_cast<usize>(n);
        if (errno != EINTR) return detail::make_errno_error(errno, "io::read_stdin");
    }
#endif
}

IoResult<Vec<u8>> read_stdin_all(Optional<u64> max_bytes) noexcept {
    Vec<u8> bytes;
    u8 chunk[8192];
    for (;;) {
        // Read at most one byte past the limit to distinguish exact fit from overflow.
        usize count = sizeof(chunk);
        if (max_bytes && *max_bytes - bytes.size() < count) count = static_cast<usize>(*max_bytes - bytes.size()) + 1;
        auto n = read_stdin({chunk, count});
        if (!n) return Unexpected(loia::move(n.error()));
        if (!*n) return bytes;
        if ((max_bytes && *n > *max_bytes - bytes.size()) || *n > bytes.max_size() - bytes.size())
            return detail::make_io_error(IoErrorCode::FileTooLarge, "stdin exceeds limit");
        if (!bytes.try_reserve(bytes.size() + *n)) return Unexpected(IoError{.code = IoErrorCode::OutOfMemory, .message = "out of memory"});
        bytes.append_range({chunk, *n});
    }
}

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
