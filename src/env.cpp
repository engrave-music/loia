module;

#if defined(_WIN32)
#include <errno.h>
#include <stdlib.h>
#else
#include <errno.h>
#include <limits.h>
#include <stdlib.h>

#include <unistd.h>
#if defined(__APPLE__)
#include <stdint.h>

#include <mach-o/dyld.h>
#endif
#endif

module loia.sys;

import loia.core;
import loia.text;
import loia.containers.seq;
import loia.internal.os_error;
import loia.internal.win32;

namespace loia::process {

[[noreturn]] void exit(i32 code) noexcept { ::exit(code); }

} // namespace loia::process

namespace loia::env {

#if defined(_WIN32)
using namespace loia::win32;
#endif

namespace {

loia::Mutex<void> g_env_mutex;

constexpr bool is_valid_env_name(StrView name) noexcept { return !name.empty() && !name.contains('\0') && !name.contains('='); }

#if defined(_WIN32)

template <usize N>
bool utf8_to_wide(StrView utf8, SmallVec<wchar_t, N> &out, DWORD *win32_err = nullptr) noexcept {
    if (utf8.empty()) {
        if (!out.try_resize(1)) {
            if (win32_err) *win32_err = ERROR_OUTOFMEMORY;
            return false;
        }
        out[0] = L'\0';
        return true;
    }
    if (utf8.size() > static_cast<usize>(0x7fffffff)) {
        if (win32_err) *win32_err = ERROR_INVALID_PARAMETER;
        return false;
    }
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        if (win32_err) *win32_err = GetLastError();
        return false;
    }
    if (!out.try_resize(static_cast<usize>(needed) + 1)) {
        if (win32_err) *win32_err = ERROR_OUTOFMEMORY;
        return false;
    }
    const int written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
    if (written != needed) {
        if (win32_err) *win32_err = GetLastError();
        return false;
    }
    out[static_cast<usize>(needed)] = L'\0';
    return true;
}

bool wide_to_utf8(const wchar_t *wstr, usize wlen, String &out, DWORD *win32_err = nullptr) {
    if (wlen == 0) {
        out.clear();
        return true;
    }
    if (wlen > static_cast<usize>(0x7fffffff)) {
        if (win32_err) *win32_err = ERROR_INVALID_PARAMETER;
        return false;
    }
    const int needed = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wstr, static_cast<int>(wlen), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        if (win32_err) *win32_err = GetLastError();
        return false;
    }
    out.resize_for_overwrite(static_cast<usize>(needed));
    const int written =
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wstr, static_cast<int>(wlen), out.data(), needed, nullptr, nullptr);
    if (written != needed) {
        if (win32_err) *win32_err = GetLastError();
        out.clear();
        return false;
    }
    return true;
}

#else

bool to_cstr(StrView sv, SmallVec<char, 256> &out) noexcept {
    if (!out.try_resize(sv.size() + 1)) return false;
    if (!sv.empty()) {
        loia::mem_copy(out.data(), sv.data(), sv.size());
    }
    out[sv.size()] = '\0';
    return true;
}

#endif

} // namespace

#if defined(_WIN32)

Optional<String> get(StrView name) noexcept {
    if (!is_valid_env_name(name)) return nullopt;

    SmallVec<wchar_t, 128> wname;
    if (!utf8_to_wide(name, wname)) return nullopt;

    SmallVec<wchar_t, 256> buf;
    buf.resize_for_overwrite(256);

    const auto guard = g_env_mutex.lock();
    for (;;) {
        SetLastError(ERROR_SUCCESS);
        const DWORD cap = static_cast<DWORD>(buf.size());
        const DWORD rc = GetEnvironmentVariableW(wname.data(), buf.data(), cap);
        if (rc == 0) {
            const DWORD err = GetLastError();
            if (err != ERROR_SUCCESS) {
                return nullopt;
            }
            return String{};
        }
        if (rc < cap) {
            String out;
            if (!wide_to_utf8(buf.data(), static_cast<usize>(rc), out)) {
                return nullopt;
            }
            return out;
        }
        if (rc > static_cast<DWORD>(0x7ffffffeU)) {
            return nullopt;
        }
        buf.resize_for_overwrite(static_cast<usize>(rc) + 1);
    }
}

bool has(StrView name) noexcept {
    if (!is_valid_env_name(name)) return false;

    SmallVec<wchar_t, 128> wname;
    if (!utf8_to_wide(name, wname)) return false;

    wchar_t probe = L'\0';
    const auto guard = g_env_mutex.lock();
    SetLastError(ERROR_SUCCESS);
    const DWORD rc = GetEnvironmentVariableW(wname.data(), &probe, 1);
    if (rc == 0) {
        return GetLastError() == ERROR_SUCCESS;
    }
    return true;
}

IoResult<void> set(StrView name, StrView value) noexcept {
    if (!is_valid_env_name(name) || value.contains('\0')) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "invalid environment variable name or value");
    }

    DWORD err = 0;
    SmallVec<wchar_t, 128> wname;
    if (!utf8_to_wide(name, wname, &err)) {
        return detail::make_win32_error(err, "env::set");
    }

    SmallVec<wchar_t, 256> wval;
    if (!utf8_to_wide(value, wval, &err)) {
        return detail::make_win32_error(err, "env::set");
    }

    const auto guard = g_env_mutex.lock();
    const usize wname_len = wname.size() - 1;
    const usize wval_len = wval.size() - 1;
    if (value.empty()) {
        // _wputenv_s(name, L"") clears any stale CRT entry and deletes the Win32 var,
        // so update CRT first and then set the empty string in Win32.
        if (wname_len < _MAX_ENV) {
            const errno_t crt_err = _wputenv_s(wname.data(), L"");
            if (crt_err != 0) {
                return detail::make_io_error(crt_err == ENOMEM ? IoErrorCode::OutOfMemory : IoErrorCode::InvalidInput, "env::set");
            }
        }
        if (!SetEnvironmentVariableW(wname.data(), L"")) {
            return detail::make_win32_error(GetLastError(), "env::set");
        }
        return {};
    }

    if (wname_len < _MAX_ENV && wval_len < _MAX_ENV) {
        const errno_t crt_err = _wputenv_s(wname.data(), wval.data());
        if (crt_err != 0) {
            return detail::make_io_error(crt_err == ENOMEM ? IoErrorCode::OutOfMemory : IoErrorCode::InvalidInput, "env::set");
        }
    }
    if (!SetEnvironmentVariableW(wname.data(), wval.data())) {
        return detail::make_win32_error(GetLastError(), "env::set");
    }
    return {};
}

IoResult<void> unset(StrView name) noexcept {
    if (!is_valid_env_name(name)) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "invalid environment variable name");
    }

    DWORD err = 0;
    SmallVec<wchar_t, 128> wname;
    if (!utf8_to_wide(name, wname, &err)) {
        return detail::make_win32_error(err, "env::unset");
    }

    const auto guard = g_env_mutex.lock();
    const usize wname_len = wname.size() - 1;
    if (wname_len < _MAX_ENV) {
        const errno_t crt_err = _wputenv_s(wname.data(), L"");
        if (crt_err != 0) {
            return detail::make_io_error(crt_err == ENOMEM ? IoErrorCode::OutOfMemory : IoErrorCode::InvalidInput, "env::unset");
        }
    }
    if (!SetEnvironmentVariableW(wname.data(), nullptr)) {
        const DWORD win_err = GetLastError();
        if (win_err != ERROR_ENVVAR_NOT_FOUND) {
            return detail::make_win32_error(win_err, "env::unset");
        }
    }
    return {};
}

IoResult<String> exe_path() noexcept {
    SmallVec<wchar_t, 512> buf;
    buf.resize_for_overwrite(512);

    for (;;) {
        const DWORD cap = static_cast<DWORD>(buf.size());
        SetLastError(ERROR_SUCCESS);
        const DWORD rc = GetModuleFileNameW(nullptr, buf.data(), cap);
        if (rc == 0) {
            return detail::make_win32_error(GetLastError(), "env::exe_path");
        }
        if (rc < cap) {
            String out;
            DWORD err = 0;
            if (!wide_to_utf8(buf.data(), static_cast<usize>(rc), out, &err)) {
                return detail::make_win32_error(err, "env::exe_path");
            }
            for (char &c : out) {
                if (c == '\\') c = '/';
            }
            return out;
        }
        if (buf.size() >= (usize{1} << 20)) {
            return detail::make_io_error(IoErrorCode::FilenameTooLong, "executable path exceeds limit");
        }
        buf.resize_for_overwrite(buf.size() * 2);
    }
}

u64 current_pid() noexcept { return static_cast<u64>(GetCurrentProcessId()); }

#else

Optional<String> get(StrView name) noexcept {
    if (!is_valid_env_name(name)) return nullopt;

    SmallVec<char, 256> cname;
    if (!to_cstr(name, cname)) return nullopt;

    const auto guard = g_env_mutex.lock();
    const char *val = ::getenv(cname.data());
    if (!val) return nullopt;
    return String(val);
}

bool has(StrView name) noexcept {
    if (!is_valid_env_name(name)) return false;

    SmallVec<char, 256> cname;
    if (!to_cstr(name, cname)) return false;

    const auto guard = g_env_mutex.lock();
    return ::getenv(cname.data()) != nullptr;
}

IoResult<void> set(StrView name, StrView value) noexcept {
    if (!is_valid_env_name(name) || value.contains('\0')) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "invalid environment variable name or value");
    }

    SmallVec<char, 256> cname;
    SmallVec<char, 256> cval;
    if (!to_cstr(name, cname) || !to_cstr(value, cval)) {
        return detail::make_io_error(IoErrorCode::OutOfMemory, "env::set out of memory");
    }

    const auto guard = g_env_mutex.lock();
    if (::setenv(cname.data(), cval.data(), 1) != 0) {
        return detail::make_errno_error(errno, "env::set");
    }
    return {};
}

IoResult<void> unset(StrView name) noexcept {
    if (!is_valid_env_name(name)) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "invalid environment variable name");
    }

    SmallVec<char, 256> cname;
    if (!to_cstr(name, cname)) {
        return detail::make_io_error(IoErrorCode::OutOfMemory, "env::unset out of memory");
    }

    const auto guard = g_env_mutex.lock();
    if (::unsetenv(cname.data()) != 0) {
        return detail::make_errno_error(errno, "env::unset");
    }
    return {};
}

IoResult<String> exe_path() noexcept {
#if defined(__linux__)
    SmallVec<char, 512> buf;
    buf.resize_for_overwrite(512);

    for (;;) {
        const ssize_t n = ::readlink("/proc/self/exe", buf.data(), buf.size());
        if (n < 0) {
            if (errno == EINTR) continue;
            return detail::make_errno_error(errno, "env::exe_path");
        }
        if (static_cast<usize>(n) < buf.size()) {
            return String(buf.data(), static_cast<usize>(n));
        }
        if (buf.size() >= (usize{1} << 20)) {
            return detail::make_io_error(IoErrorCode::FilenameTooLong, "executable path exceeds limit");
        }
        buf.resize_for_overwrite(buf.size() * 2);
    }
#elif defined(__APPLE__)
    SmallVec<char, 512> buf;
    buf.resize_for_overwrite(512);
    uint32_t size = static_cast<uint32_t>(buf.size());
    if (_NSGetExecutablePath(buf.data(), &size) == 0) {
        return String(buf.data());
    }
    if (size == 0 || static_cast<usize>(size) > (usize{1} << 20)) {
        return detail::make_io_error(IoErrorCode::FilenameTooLong, "executable path exceeds limit");
    }
    buf.resize_for_overwrite(static_cast<usize>(size));
    if (_NSGetExecutablePath(buf.data(), &size) == 0) {
        return String(buf.data());
    }
    return detail::make_io_error(IoErrorCode::Io, "_NSGetExecutablePath failed");
#else
    return detail::make_io_error(IoErrorCode::Unsupported, "exe_path not supported on this platform");
#endif
}

u64 current_pid() noexcept { return static_cast<u64>(::getpid()); }

#endif

} // namespace loia::env
