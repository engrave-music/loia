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
#include <string.h>
#endif

module loia.internal.os_error;

import loia.core;
import loia.text;
import loia.sys.io_error;

namespace loia::detail {

Unexpected<IoError> make_io_error(IoErrorCode code, StrView message, i32 os_error) {
    String msg = message.empty() ? String(io_error_code_name(code)) : String(message);
    return Unexpected<IoError>(IoError{code, os_error, loia::move(msg)});
}

#if defined(_WIN32)

IoErrorCode map_win32_error(u32 err) noexcept {
    switch (err) {
        case ERROR_SUCCESS: return IoErrorCode::Ok;
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_DRIVE:
        case ERROR_BAD_NETPATH:
        case ERROR_BAD_NET_NAME:
        case ERROR_ENVVAR_NOT_FOUND: return IoErrorCode::NotFound;
        case ERROR_DIRECTORY: return IoErrorCode::NotADirectory;
        case ERROR_ACCESS_DENIED:
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
        case ERROR_PRIVILEGE_NOT_HELD:
        case ERROR_WRITE_PROTECT: return IoErrorCode::PermissionDenied;
        case ERROR_ALREADY_EXISTS:
        case ERROR_FILE_EXISTS: return IoErrorCode::AlreadyExists;
        case ERROR_DIR_NOT_EMPTY: return IoErrorCode::DirectoryNotEmpty;
        case ERROR_INVALID_NAME:
        case ERROR_INVALID_PARAMETER:
        case ERROR_BAD_PATHNAME: return IoErrorCode::InvalidInput;
        case ERROR_FILENAME_EXCED_RANGE: return IoErrorCode::FilenameTooLong;
        case ERROR_FILE_TOO_LARGE: return IoErrorCode::FileTooLarge;
        case ERROR_NO_UNICODE_TRANSLATION: return IoErrorCode::InvalidUtf8;
        case ERROR_NOT_SAME_DEVICE: return IoErrorCode::CrossDevice;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL: return IoErrorCode::NoSpace;
        case ERROR_TOO_MANY_OPEN_FILES: return IoErrorCode::TooManyOpenFiles;
        case ERROR_CANT_RESOLVE_FILENAME: return IoErrorCode::TooManySymlinks;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY: return IoErrorCode::OutOfMemory;
        case ERROR_BROKEN_PIPE:
        case ERROR_PIPE_NOT_CONNECTED:
        case ERROR_NO_DATA: return IoErrorCode::BrokenPipe;
        case ERROR_OPERATION_ABORTED: return IoErrorCode::Interrupted;
        case ERROR_SEM_TIMEOUT:
        case WAIT_TIMEOUT: return IoErrorCode::TimedOut;
        case ERROR_BUSY: return IoErrorCode::Busy;
        case ERROR_NOT_SUPPORTED:
        case ERROR_CALL_NOT_IMPLEMENTED: return IoErrorCode::Unsupported;
        case ERROR_READ_FAULT:
        case ERROR_WRITE_FAULT:
        case ERROR_CRC:
        case ERROR_IO_DEVICE: return IoErrorCode::Io;
        default: return IoErrorCode::Other;
    }
}

String format_win32_message(u32 err) {
    wchar_t *buf = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
    DWORD len = FormatMessageW(flags, nullptr, static_cast<DWORD>(err), MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US),
                               reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    if (len == 0 || buf == nullptr) {
        if (buf != nullptr) {
            LocalFree(buf);
            buf = nullptr;
        }
        len = FormatMessageW(flags, nullptr, static_cast<DWORD>(err), MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                             reinterpret_cast<LPWSTR>(&buf), 0, nullptr);
    }
    if (len == 0 || buf == nullptr) {
        return loia::format("Win32 error {}", err);
    }
    usize wlen = static_cast<usize>(len);
    while (wlen > 0 && (buf[wlen - 1] == L'\r' || buf[wlen - 1] == L'\n' || buf[wlen - 1] == L' ')) {
        --wlen;
    }
    String out;
    if (wlen > 0) {
        const int needed = WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(wlen), nullptr, 0, nullptr, nullptr);
        if (needed > 0) {
            out = String::repeated('\0', static_cast<usize>(needed));
            const int written = WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(wlen), out.data(), needed, nullptr, nullptr);
            if (written <= 0) {
                out.clear();
            }
        }
    }
    LocalFree(buf);
    if (out.empty()) {
        return loia::format("Win32 error {}", err);
    }
    return out;
}

Unexpected<IoError> make_win32_error(u32 err, StrView context) {
    String msg = format_win32_message(err);
    if (!context.empty()) {
        msg = loia::format("{}: {}", context, msg);
    }
    const IoErrorCode mapped = err == 0 ? IoErrorCode::Other : map_win32_error(err);
    return Unexpected<IoError>(IoError{mapped, static_cast<i32>(err), loia::move(msg)});
}

#else

IoErrorCode map_errno(int err) noexcept {
    switch (err) {
        case 0: return IoErrorCode::Ok;
        case ENOENT: return IoErrorCode::NotFound;
        case EACCES:
        case EPERM:
        case EROFS: return IoErrorCode::PermissionDenied;
        case EEXIST: return IoErrorCode::AlreadyExists;
        case ENOTDIR: return IoErrorCode::NotADirectory;
        case EISDIR: return IoErrorCode::IsADirectory;
        case ENOTEMPTY: return IoErrorCode::DirectoryNotEmpty;
        case EINVAL: return IoErrorCode::InvalidInput;
        case EILSEQ: return IoErrorCode::InvalidUtf8;
        case EXDEV: return IoErrorCode::CrossDevice;
        case ENOSPC:
#if defined(EDQUOT)
        case EDQUOT:
#endif
            return IoErrorCode::NoSpace;
        case EMFILE:
        case ENFILE: return IoErrorCode::TooManyOpenFiles;
        case ELOOP: return IoErrorCode::TooManySymlinks;
        case ENAMETOOLONG: return IoErrorCode::FilenameTooLong;
        case EFBIG: return IoErrorCode::FileTooLarge;
        case ENOMEM: return IoErrorCode::OutOfMemory;
        case EPIPE: return IoErrorCode::BrokenPipe;
        case EINTR: return IoErrorCode::Interrupted;
        case ETIMEDOUT: return IoErrorCode::TimedOut;
        case EAGAIN:
#if defined(EWOULDBLOCK) && EWOULDBLOCK != EAGAIN
        case EWOULDBLOCK:
#endif
            return IoErrorCode::WouldBlock;
        case EBUSY: return IoErrorCode::Busy;
        case ENOTSUP:
#if defined(EOPNOTSUPP) && EOPNOTSUPP != ENOTSUP
        case EOPNOTSUPP:
#endif
        case ENOSYS: return IoErrorCode::Unsupported;
        case EIO: return IoErrorCode::Io;
        default: return IoErrorCode::Other;
    }
}

namespace {

// Handles both XSI (int) and GNU (char*) strerror_r overloads cleanly.
template <class Fn>
StrView call_strerror_r(Fn fn, int err, char *buf, usize size) noexcept {
    using Ret = decltype(fn(err, buf, size));
    if constexpr (SameAs<Ret, char *>) {
        char *res = fn(err, buf, size);
        return res != nullptr ? StrView(res) : StrView{};
    } else {
        return fn(err, buf, size) == 0 ? StrView(buf) : StrView{};
    }
}

} // namespace

String format_errno_message(int err) {
    char buf[256] = {};
    const StrView msg = call_strerror_r(&::strerror_r, err, buf, sizeof(buf));
    if (!msg.empty()) {
        return String(msg);
    }
    return loia::format("errno {}", err);
}

Unexpected<IoError> make_errno_error(int err, StrView context) {
    String msg = format_errno_message(err);
    if (!context.empty()) {
        msg = loia::format("{}: {}", context, msg);
    }
    const IoErrorCode mapped = err == 0 ? IoErrorCode::Other : map_errno(err);
    return Unexpected<IoError>(IoError{mapped, static_cast<i32>(err), loia::move(msg)});
}

#endif

} // namespace loia::detail

namespace loia {

extern "C++" IoError io_error_from_os(i32 os_error, StrView context) noexcept {
#if defined(_WIN32)
    return detail::make_win32_error(static_cast<u32>(os_error), context).error();
#else
    return detail::make_errno_error(static_cast<int>(os_error), context).error();
#endif
}

} // namespace loia
