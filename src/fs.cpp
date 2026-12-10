module;

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif
#else
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#endif

module loia.sys;

import loia.core;
import loia.mem;
import loia.text;
import loia.containers.seq;
import loia.internal.os_error;

namespace loia::path::detail {

void parse_root_raw(StrView path, usize &root_name_end, usize &root_end, bool &is_unc, bool &has_unc_share) noexcept;

} // namespace loia::path::detail

namespace loia::fs {
namespace {

constexpr bool is_sep(char c) noexcept {
#if defined(_WIN32)
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

#if defined(_WIN32)
constexpr bool is_wide_ascii_alpha(wchar_t c) noexcept { return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z'); }
#endif

bool has_nul(StrView s) noexcept { return s.contains('\0'); }

struct RootSpan {
    usize root_name_end = 0;
    usize root_end = 0;
    bool is_unc = false;
    bool has_unc_share = false;
};

RootSpan parse_root(StrView path) noexcept {
    RootSpan r;
    path::detail::parse_root_raw(path, r.root_name_end, r.root_end, r.is_unc, r.has_unc_share);
    return r;
}

// Strips trailing separators from non-root paths so symlink-sensitive APIs
// operate on the link itself rather than following ".../dir_link/" into its target.
StrView strip_non_root_trailing_seps(StrView path) noexcept {
    const RootSpan r = parse_root(path);
    while (path.size() > r.root_end && is_sep(path.back())) {
        path.remove_suffix(1);
    }
    return path;
}

Vec<StrView> split_components(StrView path, RootSpan &root) {
    root = parse_root(path);
    Vec<StrView> parts;
    usize i = root.root_end;
    while (i < path.size()) {
        while (i < path.size() && is_sep(path[i])) ++i;
        if (i >= path.size()) break;
        usize j = i;
        while (j < path.size() && !is_sep(path[j])) ++j;
        parts.push_back(path.substr(i, j - i));
        i = j;
    }
    return parts;
}

Atomic<u64> g_atomic_tmp_counter{0};

#if defined(_WIN32)

HANDLE to_os_handle(uptr raw) noexcept { return reinterpret_cast<HANDLE>(raw); }

uptr from_os_handle(HANDLE h) noexcept { return reinterpret_cast<uptr>(h); }

void close_raw_ignore(uptr raw) noexcept { CloseHandle(to_os_handle(raw)); }

bool is_win32_not_found(DWORD err) noexcept {
    return err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND || err == ERROR_INVALID_DRIVE || err == ERROR_BAD_NETPATH ||
           err == ERROR_BAD_NET_NAME;
}

struct WinHandle {
    HANDLE value = INVALID_HANDLE_VALUE;

    explicit WinHandle(HANDLE h) noexcept : value(h) {}

    ~WinHandle() noexcept {
        if (value != INVALID_HANDLE_VALUE && value != nullptr) CloseHandle(value);
    }

    WinHandle(const WinHandle &) = delete;
    WinHandle &operator=(const WinHandle &) = delete;
};

struct FindHandle {
    HANDLE value = INVALID_HANDLE_VALUE;

    explicit FindHandle(HANDLE h) noexcept : value(h) {}

    ~FindHandle() noexcept {
        if (value != INVALID_HANDLE_VALUE) FindClose(value);
    }

    FindHandle(const FindHandle &) = delete;
    FindHandle &operator=(const FindHandle &) = delete;
};

bool wide_starts_with(Span<const wchar_t> s, const wchar_t *prefix, usize prefix_len) noexcept {
    if (s.size() < prefix_len) return false;
    for (usize i = 0; i < prefix_len; ++i) {
        if (s[i] != prefix[i]) return false;
    }
    return true;
}

Vec<wchar_t> strip_trailing_sep_for_find(Span<const wchar_t> wpath) {
    usize len = wpath.size();
    while (len > 1 && wpath[len - 1] == L'\\') {
        if (len == 3 && wpath[1] == L':') break; // "C:\"
        if (len == 7 && wide_starts_with(Span<const wchar_t>(wpath.data(), len), L"\\\\?\\", 4) && wpath[5] == L':') {
            break; // "\\?\C:\"
        }
        --len;
    }
    Vec<wchar_t> out;
    out.reserve(len + 1);
    out.append_range(Span<const wchar_t>(wpath.data(), len));
    out.push_back(L'\0');
    return out;
}

void ensure_win32_extended_prefix(Vec<wchar_t> &w_z) {
    if (w_z.size() <= 1) return;
    usize len = w_z.size() - 1;
    if (len < 248) return;
    Span<const wchar_t> view(w_z.data(), len);
    if (wide_starts_with(view, L"\\\\?\\", 4) || wide_starts_with(view, L"\\\\.\\", 4)) return;
    // Win32 disables lexical normalization once '\\?\' is prepended, so resolve
    // relative segments / '.' / '..' / duplicate separators first via GetFullPathNameW.
    const DWORD needed = GetFullPathNameW(w_z.data(), 0, nullptr, nullptr);
    if (needed > 0) {
        Vec<wchar_t> full(static_cast<usize>(needed));
        const DWORD written = GetFullPathNameW(w_z.data(), needed, full.data(), nullptr);
        if (written > 0 && written < needed) {
            full.resize(static_cast<usize>(written) + 1);
            full[static_cast<usize>(written)] = L'\0';
            w_z = loia::move(full);
            len = static_cast<usize>(written);
            view = Span<const wchar_t>(w_z.data(), len);
        }
    }
    if (len < 248 || wide_starts_with(view, L"\\\\?\\", 4) || wide_starts_with(view, L"\\\\.\\", 4)) return;
    if (len >= 3 && is_wide_ascii_alpha(view[0]) && view[1] == L':' && view[2] == L'\\') {
        constexpr wchar_t kPrefix[4] = {L'\\', L'\\', L'?', L'\\'};
        Vec<wchar_t> prefixed;
        prefixed.reserve(4 + len + 1);
        prefixed.append_range(Span<const wchar_t>(kPrefix, 4));
        prefixed.append_range(view);
        prefixed.push_back(L'\0');
        w_z = loia::move(prefixed);
    } else if (len >= 2 && view[0] == L'\\' && view[1] == L'\\') {
        constexpr wchar_t kUncPrefix[8] = {L'\\', L'\\', L'?', L'\\', L'U', L'N', L'C', L'\\'};
        Vec<wchar_t> prefixed;
        prefixed.reserve(8 + (len - 2) + 1);
        prefixed.append_range(Span<const wchar_t>(kUncPrefix, 8));
        prefixed.append_range(view.subspan(2));
        prefixed.push_back(L'\0');
        w_z = loia::move(prefixed);
    }
}

bool is_reparse_symlink_tag(DWORD tag) noexcept { return tag == IO_REPARSE_TAG_SYMLINK || tag == IO_REPARSE_TAG_MOUNT_POINT; }

IoResult<bool> is_reparse_symlink_path(const WideString &wpath) {
    const Vec<wchar_t> probe = strip_trailing_sep_for_find(wpath.view());
    WIN32_FIND_DATAW fd{};
    const HANDLE h = FindFirstFileExW(probe.data(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) {
        return detail::make_win32_error(GetLastError(), "FindFirstFileExW failed");
    }
    FindClose(h);
    return (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_tag(fd.dwReserved0);
}

u32 perms_from_win32_attrs(DWORD attrs) noexcept {
    const bool dir = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool ro = (attrs & FILE_ATTRIBUTE_READONLY) != 0;
    if (dir) return ro ? 0555u : 0777u;
    return ro ? 0444u : 0666u;
}

i64 filetime_to_unix_sec(const FILETIME &ft) noexcept {
    ULARGE_INTEGER ui{};
    ui.LowPart = ft.dwLowDateTime;
    ui.HighPart = ft.dwHighDateTime;
    constexpr u64 kEpochDiff = 116444736000000000ULL;
    if (ui.QuadPart >= kEpochDiff) {
        return static_cast<i64>((ui.QuadPart - kEpochDiff) / 10000000ULL);
    }
    return -static_cast<i64>((kEpochDiff - ui.QuadPart + 9999999ULL) / 10000000ULL);
}

bool has_trailing_dot_or_space_component(Span<const wchar_t> path) noexcept {
    usize i = 0;
    while (i < path.size()) {
        while (i < path.size() && (path[i] == L'\\' || path[i] == L'/')) ++i;
        if (i >= path.size()) break;
        usize j = i;
        while (j < path.size() && path[j] != L'\\' && path[j] != L'/') ++j;
        const wchar_t last = path[j - 1];
        if (last == L'.' || last == L' ') return true;
        i = j;
    }
    return false;
}

Vec<wchar_t> strip_win32_device_prefix(Span<const wchar_t> path) {
    if (wide_starts_with(path, L"\\\\?\\UNC\\", 8) || wide_starts_with(path, L"\\??\\UNC\\", 8)) {
        const Span<const wchar_t> rest = path.subspan(8);
        if (!has_trailing_dot_or_space_component(rest)) {
            Vec<wchar_t> result;
            result.reserve(2 + rest.size());
            result.push_back(L'\\');
            result.push_back(L'\\');
            result.append_range(rest);
            return result;
        }
        return Vec<wchar_t>::from_span(path);
    }
    if (wide_starts_with(path, L"\\\\?\\", 4) || wide_starts_with(path, L"\\??\\", 4)) {
        const Span<const wchar_t> rest = path.subspan(4);
        if (rest.size() >= 3 && is_wide_ascii_alpha(rest[0]) && rest[1] == L':' && rest[2] == L'\\' &&
            !has_trailing_dot_or_space_component(rest.subspan(3))) {
            return Vec<wchar_t>::from_span(rest);
        }
        return Vec<wchar_t>::from_span(path);
    }
    return Vec<wchar_t>::from_span(path);
}

template <class T>
T read_pod(const u8 *p) noexcept {
    T v{};
    loia::mem_copy(&v, p, sizeof(T));
    return v;
}

Vec<wchar_t> make_relative_wide_target(Span<const wchar_t> s) {
    Vec<wchar_t> out;
    out.reserve(s.size() + 1);
    for (wchar_t ch : s) {
        out.push_back(ch == L'/' ? L'\\' : ch);
    }
    out.push_back(L'\0');
    return out;
}

struct WinDirChild {
    Vec<wchar_t> path_z;
    DWORD attrs = 0;
};

IoResult<u64> remove_all_win32_dir(const Vec<wchar_t> &dir_z) {
    // Open the directory without FILE_SHARE_DELETE and without following reparse points
    // so NTFS prevents another process from replacing it with a junction during descent.
    WinHandle pinned_dir(CreateFileW(dir_z.data(), FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                     OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (pinned_dir.value == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return u64{0};
        return detail::make_win32_error(err, "remove_all open directory failed");
    }
    FILE_BASIC_INFO basic{};
    if (!GetFileInformationByHandleEx(pinned_dir.value, FileBasicInfo, &basic, sizeof(basic))) {
        return detail::make_win32_error(GetLastError(), "remove_all inspect directory failed");
    }
    const bool is_reparse = (basic.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    const bool is_dir = (basic.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (is_reparse || !is_dir) {
        CloseHandle(pinned_dir.value);
        pinned_dir.value = INVALID_HANDLE_VALUE;
        const BOOL ok = is_dir ? RemoveDirectoryW(dir_z.data()) : DeleteFileW(dir_z.data());
        if (ok) return u64{1};
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return u64{0};
        return detail::make_win32_error(err, "remove_all failed");
    }

    const usize dir_len = dir_z.empty() ? 0 : (dir_z.size() - 1);
    Vec<wchar_t> pattern;
    pattern.reserve(dir_len + 3);
    pattern.append_range(Span<const wchar_t>(dir_z.data(), dir_len));
    if (dir_len > 0 && pattern.back() != L'\\') pattern.push_back(L'\\');
    pattern.push_back(L'*');
    pattern.push_back(L'\0');

    Vec<WinDirChild> children;
    {
        WIN32_FIND_DATAW fd{};
        const FindHandle handle(FindFirstFileExW(pattern.data(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0));
        if (handle.value == INVALID_HANDLE_VALUE) {
            const DWORD err = GetLastError();
            if (!is_win32_not_found(err)) {
                return detail::make_win32_error(err, "FindFirstFileExW failed");
            }
        } else {
            for (;;) {
                usize name_len = 0;
                while (fd.cFileName[name_len] != L'\0') ++name_len;
                const bool is_dot = (name_len == 1 && fd.cFileName[0] == L'.');
                const bool is_dotdot = (name_len == 2 && fd.cFileName[0] == L'.' && fd.cFileName[1] == L'.');
                if (!is_dot && !is_dotdot) {
                    Vec<wchar_t> child_z;
                    child_z.reserve(dir_len + 1 + name_len + 1);
                    child_z.append_range(Span<const wchar_t>(dir_z.data(), dir_len));
                    if (dir_len > 0 && child_z.back() != L'\\') child_z.push_back(L'\\');
                    child_z.append_range(Span<const wchar_t>(fd.cFileName, name_len));
                    child_z.push_back(L'\0');
                    ensure_win32_extended_prefix(child_z);
                    children.push_back(WinDirChild{loia::move(child_z), fd.dwFileAttributes});
                }
                if (!FindNextFileW(handle.value, &fd)) {
                    const DWORD err = GetLastError();
                    if (err == ERROR_NO_MORE_FILES) break;
                    return detail::make_win32_error(err, "FindNextFileW failed");
                }
            }
        }
    }

    u64 count = 0;
    for (const auto &child : children) {
        const bool child_is_dir = (child.attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const bool child_is_reparse = (child.attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        if (child_is_dir && !child_is_reparse) {
            auto sub = remove_all_win32_dir(child.path_z);
            if (!sub) return Unexpected(loia::move(sub.error()));
            count += *sub;
        } else {
            const BOOL ok = child_is_dir ? RemoveDirectoryW(child.path_z.data()) : DeleteFileW(child.path_z.data());
            if (ok) {
                ++count;
            } else {
                const DWORD err = GetLastError();
                if (!is_win32_not_found(err)) {
                    return detail::make_win32_error(err, "remove_all failed");
                }
            }
        }
    }

    CloseHandle(pinned_dir.value);
    pinned_dir.value = INVALID_HANDLE_VALUE;

    if (RemoveDirectoryW(dir_z.data())) {
        ++count;
    } else {
        const DWORD err = GetLastError();
        if (!is_win32_not_found(err)) {
            return detail::make_win32_error(err, "RemoveDirectoryW failed");
        }
    }
    return count;
}

#else

int to_os_fd(uptr raw) noexcept { return static_cast<int>(static_cast<iptr>(raw)); }

uptr from_os_fd(int fd) noexcept { return static_cast<uptr>(static_cast<iptr>(fd)); }

void close_raw_ignore(uptr raw) noexcept { ::close(to_os_fd(raw)); }

int open_retry_eintr(const char *path, int flags, mode_t mode) noexcept {
    for (;;) {
        const int fd = ::open(path, flags, mode);
        if (fd >= 0 || errno != EINTR) return fd;
    }
}

int openat_retry_eintr(int dirfd, const char *name, int flags) noexcept {
    for (;;) {
        const int fd = ::openat(dirfd, name, flags);
        if (fd >= 0 || errno != EINTR) return fd;
    }
}

struct FdGuard {
    int fd = -1;

    int close() noexcept {
        if (fd < 0) return 0;
        const int rc = ::close(fd);
        fd = -1;
        return rc;
    }

    ~FdGuard() { loia::ignore = close(); }
};

// Takes ownership of dir_fd and always closes it before returning.
IoResult<u64> remove_dir_contents_fd(int dir_fd) {
    DIR *dir = ::fdopendir(dir_fd);
    if (!dir) {
        const int err = errno;
        ::close(dir_fd);
        return detail::make_errno_error(err, "fdopendir failed");
    }

    struct DirGuard {
        DIR *d;

        ~DirGuard() {
            if (d) ::closedir(d);
        }
    } guard{dir};

    Vec<String> names;
    for (;;) {
        errno = 0;
        const struct dirent *ent = ::readdir(dir);
        if (!ent) {
            if (errno != 0) return detail::make_errno_error(errno, "readdir failed");
            break;
        }
        const StrView name(ent->d_name);
        if (name == "." || name == "..") continue;
        names.emplace_back(name);
    }

    const int dfd = ::dirfd(dir);
    u64 count = 0;
    for (const String &name : names) {
        struct stat st{};
        if (::fstatat(dfd, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
            if (errno == ENOENT) continue;
            return detail::make_errno_error(errno, "fstatat failed");
        }
        if (S_ISDIR(st.st_mode)) {
            const int sub_fd = openat_retry_eintr(dfd, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (sub_fd < 0) {
                if (errno == ENOENT) continue;
                if (errno == ELOOP || errno == ENOTDIR) {
                    if (::unlinkat(dfd, name.c_str(), 0) == 0) {
                        ++count;
                        continue;
                    }
                    if (errno == ENOENT) continue;
                    return detail::make_errno_error(errno, "unlinkat failed");
                }
                return detail::make_errno_error(errno, "openat failed");
            }
            auto sub = remove_dir_contents_fd(sub_fd);
            if (!sub) return Unexpected(loia::move(sub.error()));
            count += *sub;
            if (::unlinkat(dfd, name.c_str(), AT_REMOVEDIR) == 0) {
                ++count;
            } else if (errno != ENOENT) {
                return detail::make_errno_error(errno, "unlinkat failed");
            }
        } else {
            if (::unlinkat(dfd, name.c_str(), 0) == 0) {
                ++count;
            } else if (errno != ENOENT) {
                return detail::make_errno_error(errno, "unlinkat failed");
            }
        }
    }
    return count;
}

FileStatus status_from_stat(const struct stat &st) noexcept {
    FileStatus out;
    out.perms = static_cast<u32>(st.st_mode & 0777u);
    if (S_ISREG(st.st_mode)) {
        out.type = FileType::Regular;
    } else if (S_ISDIR(st.st_mode)) {
        out.type = FileType::Directory;
    } else if (S_ISLNK(st.st_mode)) {
        out.type = FileType::Symlink;
    } else {
        out.type = FileType::Other;
    }
    return out;
}

#endif

} // namespace

#if defined(_WIN32)

IoResult<WideString> to_wide(StrView utf8) noexcept {
    if (has_nul(utf8)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    if (utf8.empty()) return WideString{};
    if (utf8.size() > static_cast<usize>(max_value<int>())) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "path exceeds maximum length");
    }
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return detail::make_win32_error(GetLastError(), "invalid UTF-8 path");
    Vec<wchar_t> result(static_cast<usize>(needed) + 1);
    const int written =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), result.data(), needed);
    if (written <= 0) return detail::make_win32_error(GetLastError(), "invalid UTF-8 path");
    result.resize(static_cast<usize>(written) + 1);
    result[static_cast<usize>(written)] = L'\0';
    return WideString(loia::move(result));
}

IoResult<String> from_wide(Span<const wchar_t> wide) noexcept {
    for (wchar_t ch : wide) {
        if (ch == L'\0') {
            return detail::make_io_error(IoErrorCode::InvalidInput, "wide path contains NUL character");
        }
    }
    if (wide.empty()) return String{};
    if (wide.size() > static_cast<usize>(max_value<int>())) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "wide path exceeds maximum length");
    }
    const int needed =
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return detail::make_win32_error(GetLastError(), "path contains invalid UTF-16");
    String result = String::repeated('\0', static_cast<usize>(needed));
    const int written = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), static_cast<int>(wide.size()), result.data(),
                                            needed, nullptr, nullptr);
    if (written <= 0) return detail::make_win32_error(GetLastError(), "path contains invalid UTF-16");
    return result;
}

IoResult<String> from_wide_z(const wchar_t *wide) noexcept {
    if (wide == nullptr) return String{};
    usize len = 0;
    while (wide[len] != L'\0') ++len;
    return from_wide(Span<const wchar_t>(wide, len));
}

IoResult<WideString> to_native_wide(StrView utf8) noexcept {
    auto wide = to_wide(utf8);
    if (!wide) return Unexpected(loia::move(wide.error()));
    if (wide->empty()) return wide;
    const Span<const wchar_t> initial_view = wide->view();
    if (wide_starts_with(initial_view, L"\\\\?\\", 4) || wide_starts_with(initial_view, L"\\\\.\\", 4)) {
        return wide;
    }
    const usize len = wide->size();
    for (usize i = 0; i < len; ++i) {
        if (wide->buf_[i] == L'/') wide->buf_[i] = L'\\';
    }
    ensure_win32_extended_prefix(wide->buf_);
    return wide;
}

#endif

File::~File() noexcept {
    if (is_open()) {
        close_raw_ignore(handle_);
        handle_ = kInvalidHandle;
    }
}

File::File(File &&other) noexcept : handle_(loia::exchange(other.handle_, kInvalidHandle)) {}

File &File::operator=(File &&other) noexcept {
    if (this != &other) {
        if (is_open()) {
            close_raw_ignore(handle_);
        }
        handle_ = loia::exchange(other.handle_, kInvalidHandle);
    }
    return *this;
}

IoResult<File> File::open(StrView path, OpenMode mode) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    DWORD access = 0;
    DWORD disposition = 0;
    switch (mode) {
        case OpenMode::Read:
            access = GENERIC_READ;
            disposition = OPEN_EXISTING;
            break;
        case OpenMode::WriteTruncate:
            access = GENERIC_WRITE;
            disposition = CREATE_ALWAYS;
            break;
        case OpenMode::WriteAppend:
            // Grant append + flush without FILE_WRITE_DATA so every WriteFile atomically appends to EOF.
            access = FILE_GENERIC_WRITE & ~static_cast<DWORD>(FILE_WRITE_DATA);
            disposition = OPEN_ALWAYS;
            break;
        case OpenMode::CreateNew:
            access = GENERIC_WRITE;
            disposition = CREATE_NEW;
            break;
    }
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    const HANDLE h = CreateFileW(wpath->c_str(), access, share, nullptr, disposition, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return detail::make_win32_error(GetLastError(), "CreateFileW failed");
    }
    return File(from_os_handle(h));
#else
    const String input(path);
    int flags = O_CLOEXEC;
    switch (mode) {
        case OpenMode::Read: flags |= O_RDONLY; break;
        case OpenMode::WriteTruncate: flags |= O_WRONLY | O_CREAT | O_TRUNC; break;
        case OpenMode::WriteAppend: flags |= O_WRONLY | O_CREAT | O_APPEND; break;
        case OpenMode::CreateNew: flags |= O_WRONLY | O_CREAT | O_EXCL; break;
    }
    const int fd = open_retry_eintr(input.c_str(), flags, 0666u);
    if (fd < 0) return detail::make_errno_error(errno, "open failed");
    return File(from_os_fd(fd));
#endif
}

IoResult<usize> File::read(Span<u8> buffer) noexcept {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    if (buffer.empty()) return usize{0};
#if defined(_WIN32)
    constexpr usize kMaxChunk = 0x7FFFFFFFu;
    const DWORD to_read = static_cast<DWORD>(buffer.size() > kMaxChunk ? kMaxChunk : buffer.size());
    DWORD bytes_read = 0;
    if (!ReadFile(to_os_handle(handle_), buffer.data(), to_read, &bytes_read, nullptr)) {
        return detail::make_win32_error(GetLastError(), "ReadFile failed");
    }
    return static_cast<usize>(bytes_read);
#else
    constexpr usize kMaxChunk = 0x7FFFF000u;
    const usize to_read = buffer.size() > kMaxChunk ? kMaxChunk : buffer.size();
    const int fd = to_os_fd(handle_);
    for (;;) {
        const ssize_t n = ::read(fd, buffer.data(), to_read);
        if (n >= 0) return static_cast<usize>(n);
        if (errno == EINTR) continue;
        return detail::make_errno_error(errno, "read failed");
    }
#endif
}

IoResult<usize> File::read_full(Span<u8> buffer) noexcept {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    usize total = 0;
    while (total < buffer.size()) {
        auto n = read(buffer.subspan(total));
        if (!n) return Unexpected(loia::move(n.error()));
        if (*n == 0) break;
        total += *n;
    }
    return total;
}

IoResult<void> File::write_all(Span<const u8> data) noexcept {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    if (data.empty()) return {};
#if defined(_WIN32)
    constexpr usize kMaxChunk = 0x7FFFFFFFu;
    const HANDLE h = to_os_handle(handle_);
    usize offset = 0;
    while (offset < data.size()) {
        const usize rem = data.size() - offset;
        const DWORD to_write = static_cast<DWORD>(rem > kMaxChunk ? kMaxChunk : rem);
        DWORD written = 0;
        if (!WriteFile(h, data.data() + offset, to_write, &written, nullptr)) {
            return detail::make_win32_error(GetLastError(), "WriteFile failed");
        }
        if (written == 0) {
            return detail::make_io_error(IoErrorCode::Io, "WriteFile wrote 0 bytes");
        }
        offset += static_cast<usize>(written);
    }
    return {};
#else
    constexpr usize kMaxChunk = 0x7FFFF000u;
    const int fd = to_os_fd(handle_);
    usize offset = 0;
    while (offset < data.size()) {
        const usize rem = data.size() - offset;
        const usize to_write = rem > kMaxChunk ? kMaxChunk : rem;
        const ssize_t written = ::write(fd, data.data() + offset, to_write);
        if (written < 0) {
            if (errno == EINTR) continue;
            return detail::make_errno_error(errno, "write failed");
        }
        if (written == 0) {
            return detail::make_io_error(IoErrorCode::Io, "write returned 0 bytes");
        }
        offset += static_cast<usize>(written);
    }
    return {};
#endif
}

IoResult<void> File::seek(u64 offset) noexcept {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    if (offset > static_cast<u64>(max_value<i64>())) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "seek offset out of range");
    }
#if defined(_WIN32)
    LARGE_INTEGER pos{};
    pos.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(to_os_handle(handle_), pos, nullptr, FILE_BEGIN)) {
        return detail::make_win32_error(GetLastError(), "SetFilePointerEx failed");
    }
    return {};
#else
    if (::lseek(to_os_fd(handle_), static_cast<off_t>(offset), SEEK_SET) == static_cast<off_t>(-1)) {
        return detail::make_errno_error(errno, "lseek failed");
    }
    return {};
#endif
}

IoResult<u64> File::tell() const noexcept {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
#if defined(_WIN32)
    LARGE_INTEGER zero{};
    LARGE_INTEGER pos{};
    if (!SetFilePointerEx(to_os_handle(handle_), zero, &pos, FILE_CURRENT)) {
        return detail::make_win32_error(GetLastError(), "SetFilePointerEx failed");
    }
    return static_cast<u64>(pos.QuadPart);
#else
    const off_t pos = ::lseek(to_os_fd(handle_), 0, SEEK_CUR);
    if (pos == static_cast<off_t>(-1)) {
        return detail::make_errno_error(errno, "lseek failed");
    }
    return static_cast<u64>(pos);
#endif
}

IoResult<u64> File::size() const noexcept {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
#if defined(_WIN32)
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(to_os_handle(handle_), &sz)) {
        return detail::make_win32_error(GetLastError(), "GetFileSizeEx failed");
    }
    return static_cast<u64>(sz.QuadPart);
#else
    struct stat st{};
    if (::fstat(to_os_fd(handle_), &st) != 0) {
        return detail::make_errno_error(errno, "fstat failed");
    }
    if (S_ISDIR(st.st_mode)) {
        return detail::make_io_error(IoErrorCode::IsADirectory, "cannot query size of a directory");
    }
    if (!S_ISREG(st.st_mode)) {
        return detail::make_io_error(IoErrorCode::Unsupported, "not a regular file");
    }
    return static_cast<u64>(st.st_size);
#endif
}

IoResult<void> File::flush() noexcept {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
    return {};
}

IoResult<void> File::sync_data() noexcept {
    if (!is_open()) return detail::make_io_error(IoErrorCode::InvalidInput, "file is not open");
#if defined(_WIN32)
    if (!FlushFileBuffers(to_os_handle(handle_))) {
        return detail::make_win32_error(GetLastError(), "FlushFileBuffers failed");
    }
    return {};
#else
    const int fd = to_os_fd(handle_);
    for (;;) {
#if defined(__linux__)
        const int rc = ::fdatasync(fd);
#else
        const int rc = ::fsync(fd);
#endif
        if (rc == 0) return {};
        if (errno == EINTR) continue;
        return detail::make_errno_error(errno, "sync_data failed");
    }
#endif
}

IoResult<void> File::close() noexcept {
    if (!is_open()) return {};
    const uptr raw = loia::exchange(handle_, kInvalidHandle);
#if defined(_WIN32)
    if (!CloseHandle(to_os_handle(raw))) {
        return detail::make_win32_error(GetLastError(), "CloseHandle failed");
    }
    return {};
#else
    if (::close(to_os_fd(raw)) != 0) {
        if (errno == EINTR) return {};
        return detail::make_errno_error(errno, "close failed");
    }
    return {};
#endif
}

IoResult<String> current_path() noexcept {
#if defined(_WIN32)
    DWORD needed = GetCurrentDirectoryW(0, nullptr);
    if (needed == 0) return detail::make_win32_error(GetLastError(), "GetCurrentDirectoryW failed");
    for (;;) {
        Vec<wchar_t> buf(static_cast<usize>(needed));
        const DWORD written = GetCurrentDirectoryW(needed, buf.data());
        if (written == 0) return detail::make_win32_error(GetLastError(), "GetCurrentDirectoryW failed");
        if (written < needed) {
            auto utf8 = from_wide(Span<const wchar_t>(buf.data(), static_cast<usize>(written)));
            if (!utf8) return Unexpected(loia::move(utf8.error()));
            return path::to_generic(*utf8);
        }
        needed = written;
    }
#else
    Vec<char> buf(512);
    for (;;) {
        if (::getcwd(buf.data(), buf.size()) != nullptr) {
            return String(buf.data());
        }
        if (errno != ERANGE) return detail::make_errno_error(errno, "getcwd failed");
        if (buf.size() >= 1024u * 1024u) {
            return detail::make_io_error(IoErrorCode::FilenameTooLong, "current working directory path too long");
        }
        buf.resize(buf.size() * 2);
    }
#endif
}

IoResult<String> temp_directory_path() noexcept {
#if defined(_WIN32)
    Vec<wchar_t> buf(static_cast<usize>(MAX_PATH) + 2);
    usize written_len = 0;
    for (;;) {
        const DWORD len = GetTempPathW(static_cast<DWORD>(buf.size()), buf.data());
        if (len == 0) return detail::make_win32_error(GetLastError(), "GetTempPathW failed");
        if (len < buf.size()) {
            written_len = static_cast<usize>(len);
            break;
        }
        buf.resize(static_cast<usize>(len) + 1);
    }
    auto utf8 = from_wide(Span<const wchar_t>(buf.data(), written_len));
    if (!utf8) return Unexpected(loia::move(utf8.error()));
    String result = path::to_generic(*utf8);
    while (result.size() > 1 && result.back() == '/') {
        if (result.size() == 3 && result[1] == ':') break;
        result.pop_back();
    }
    return result;
#else
    constexpr StrView kVars[4] = {"TMPDIR", "TMP", "TEMP", "TEMPDIR"};
    for (StrView var : kVars) {
        if (auto val = env::get(var); val && !val->empty()) {
            String candidate = loia::move(*val);
            while (candidate.size() > 1 && candidate.back() == '/') candidate.pop_back();
            if (is_directory(candidate)) return candidate;
        }
    }
    if (is_directory("/tmp")) return String("/tmp");
    return detail::make_io_error(IoErrorCode::NotFound, "cannot locate temporary directory");
#endif
}

IoResult<String> absolute(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    DWORD needed = GetFullPathNameW(wpath->c_str(), 0, nullptr, nullptr);
    if (needed == 0) return detail::make_win32_error(GetLastError(), "GetFullPathNameW failed");
    for (;;) {
        Vec<wchar_t> buf(static_cast<usize>(needed));
        const DWORD written = GetFullPathNameW(wpath->c_str(), needed, buf.data(), nullptr);
        if (written == 0) return detail::make_win32_error(GetLastError(), "GetFullPathNameW failed");
        if (written < needed) {
            auto utf8 = from_wide(Span<const wchar_t>(buf.data(), static_cast<usize>(written)));
            if (!utf8) return Unexpected(loia::move(utf8.error()));
            return path::to_generic(*utf8);
        }
        needed = written;
    }
#else
    if (path::is_absolute(path)) return String(path);
    auto cwd = current_path();
    if (!cwd) return Unexpected(loia::move(cwd.error()));
    return path::join(*cwd, path);
#endif
}

IoResult<String> canonical(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                       FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) {
        return detail::make_win32_error(GetLastError(), "canonical failed");
    }
    DWORD needed = GetFinalPathNameByHandleW(handle.value, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (needed == 0) return detail::make_win32_error(GetLastError(), "GetFinalPathNameByHandleW failed");
    for (;;) {
        Vec<wchar_t> buf(static_cast<usize>(needed));
        const DWORD written = GetFinalPathNameByHandleW(handle.value, buf.data(), needed, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (written == 0) return detail::make_win32_error(GetLastError(), "GetFinalPathNameByHandleW failed");
        if (written < needed) {
            const Vec<wchar_t> stripped = strip_win32_device_prefix(Span<const wchar_t>(buf.data(), static_cast<usize>(written)));
            auto utf8 = from_wide(Span<const wchar_t>(stripped));
            if (!utf8) return Unexpected(loia::move(utf8.error()));
            return path::to_generic(*utf8);
        }
        needed = written;
    }
#else
    const String input(path);
    char *resolved = ::realpath(input.c_str(), nullptr);
    if (!resolved) return detail::make_errno_error(errno, "realpath failed");
    String out(resolved);
    ::free(resolved);
    return out;
#endif
}

IoResult<String> weakly_canonical(StrView path) noexcept {
    if (path.empty()) return String{};
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");

    // Build an un-normalized absolute path so symlinks are expanded before collapsing "..".
    String unnormalized;
#if defined(_WIN32)
    if (path::is_absolute(path)) {
        unnormalized = path::to_generic(path);
    } else if (path::has_root_name(path)) {
        const RootSpan r = parse_root(path);
        const String drive_dot = String(path.substr(0, r.root_name_end)) + ".";
        auto drive_cwd = absolute(drive_dot);
        if (!drive_cwd) return Unexpected(loia::move(drive_cwd.error()));
        unnormalized = path::join(*drive_cwd, path::to_generic(path.substr(r.root_end)));
    } else if (path::has_root_directory(path)) {
        auto cwd = current_path();
        if (!cwd) return Unexpected(loia::move(cwd.error()));
        const RootSpan cwd_root = parse_root(*cwd);
        unnormalized = String(cwd->view().substr(0, cwd_root.root_name_end)) + path::to_generic(path);
    } else {
        auto cwd = current_path();
        if (!cwd) return Unexpected(loia::move(cwd.error()));
        unnormalized = path::join(*cwd, path::to_generic(path));
    }
#else
    if (path::is_absolute(path)) {
        unnormalized.assign(path);
    } else {
        auto cwd = current_path();
        if (!cwd) return Unexpected(loia::move(cwd.error()));
        unnormalized = path::join(*cwd, path);
    }
#endif

    RootSpan root{};
    const auto parts = split_components(unnormalized, root);
    bool has_dotdot = false;
    for (StrView comp : parts) {
        if (comp == "..") {
            has_dotdot = true;
            break;
        }
    }
#if defined(_WIN32)
    // Win32 CreateFileW collapses ".." lexically before following symlinks, so skip the direct fast path when ".." is present.
    const bool allow_direct = !has_dotdot;
#else
    loia::ignore = has_dotdot;
    const bool allow_direct = true;
#endif
    if (allow_direct) {
        if (auto direct = canonical(unnormalized)) {
            return direct;
        } else if (direct.error().code != IoErrorCode::NotFound && direct.error().code != IoErrorCode::NotADirectory) {
            return Unexpected(loia::move(direct.error()));
        }
    }

    // Resolve existing components left-to-right so symlinks expand before any following "..".
    String result(unnormalized.view().substr(0, root.root_end));
    if (root.is_unc && root.has_unc_share && !result.ends_with('/')) {
        result.push_back('/');
    }
    bool scanning = true;
    if (auto canon_root = canonical(result)) {
        result = loia::move(*canon_root);
    } else if (canon_root.error().code == IoErrorCode::NotFound || canon_root.error().code == IoErrorCode::NotADirectory) {
        scanning = false;
    } else {
        return Unexpected(loia::move(canon_root.error()));
    }

    Vec<StrView> tail;
    for (StrView comp : parts) {
        if (scanning) {
            if (comp == ".") continue;
            if (comp == "..") {
                result = String(path::parent(result));
                continue;
            }
            const String candidate = path::join(result, comp);
            auto resolved = canonical(candidate);
            if (resolved) {
                result = loia::move(*resolved);
                continue;
            }
            if (resolved.error().code != IoErrorCode::NotFound && resolved.error().code != IoErrorCode::NotADirectory) {
                return Unexpected(loia::move(resolved.error()));
            }
            scanning = false;
        }
        tail.push_back(comp);
    }

    for (StrView comp : tail) {
        result = path::join(result, comp);
    }
    return path::lexically_normal(result);
}

IoResult<String> relative(StrView path, StrView base) noexcept {
    auto cp = weakly_canonical(path);
    if (!cp) return Unexpected(loia::move(cp.error()));
    auto cb = weakly_canonical(base);
    if (!cb) return Unexpected(loia::move(cb.error()));
    return path::lexically_relative(*cp, *cb);
}

IoResult<FileStatus> symlink_status(StrView path) noexcept {
    if (path.empty()) return FileStatus{FileType::NotFound, 0};
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->c_str(), GetFileExInfoStandard, &info)) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return FileStatus{FileType::NotFound, 0};
        return detail::make_win32_error(err, "GetFileAttributesExW failed");
    }
    const u32 perms = perms_from_win32_attrs(info.dwFileAttributes);
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        auto is_sym = is_reparse_symlink_path(*wpath);
        if (is_sym.is_err()) {
            if (is_sym.error().code == IoErrorCode::NotFound) return FileStatus{FileType::NotFound, 0};
            return Unexpected(loia::move(is_sym.error()));
        }
        if (*is_sym) return FileStatus{FileType::Symlink, perms};
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return FileStatus{FileType::Directory, perms};
    }
    return FileStatus{FileType::Regular, perms};
#else
    const String input(path);
    struct stat st{};
    if (::lstat(input.c_str(), &st) != 0) {
        if (errno == ENOENT) return FileStatus{FileType::NotFound, 0};
        return detail::make_errno_error(errno, "lstat failed");
    }
    return status_from_stat(st);
#endif
}

IoResult<FileStatus> status(StrView path) noexcept {
    if (path.empty()) return FileStatus{FileType::NotFound, 0};
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->c_str(), GetFileExInfoStandard, &info)) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return FileStatus{FileType::NotFound, 0};
        return detail::make_win32_error(err, "GetFileAttributesExW failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        auto is_sym = is_reparse_symlink_path(*wpath);
        if (is_sym.is_err()) {
            if (is_sym.error().code == IoErrorCode::NotFound) return FileStatus{FileType::NotFound, 0};
            return Unexpected(loia::move(is_sym.error()));
        }
        if (*is_sym) {
            const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                               OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
            if (handle.value == INVALID_HANDLE_VALUE) {
                const DWORD err = GetLastError();
                if (is_win32_not_found(err) || err == ERROR_CANT_RESOLVE_FILENAME) {
                    return FileStatus{FileType::NotFound, 0};
                }
                return detail::make_win32_error(err, "status symlink follow failed");
            }
            BY_HANDLE_FILE_INFORMATION bhfi{};
            if (!GetFileInformationByHandle(handle.value, &bhfi)) {
                return detail::make_win32_error(GetLastError(), "GetFileInformationByHandle failed");
            }
            const u32 perms = perms_from_win32_attrs(bhfi.dwFileAttributes);
            return FileStatus{(bhfi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? FileType::Directory : FileType::Regular, perms};
        }
    }
    const u32 perms = perms_from_win32_attrs(info.dwFileAttributes);
    return FileStatus{(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? FileType::Directory : FileType::Regular, perms};
#else
    const String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) {
        if (errno == ENOENT) return FileStatus{FileType::NotFound, 0};
        return detail::make_errno_error(errno, "stat failed");
    }
    return status_from_stat(st);
#endif
}

bool exists(StrView path) noexcept {
    const auto st = status(path);
    return st && st->exists();
}

bool is_regular_file(StrView path) noexcept {
    const auto st = status(path);
    return st && st->is_regular_file();
}

bool is_directory(StrView path) noexcept {
    const auto st = status(path);
    return st && st->is_directory();
}

bool is_symlink(StrView path) noexcept {
    const auto st = symlink_status(path);
    return st && st->is_symlink();
}

IoResult<u64> file_size(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->c_str(), GetFileExInfoStandard, &info)) {
        return detail::make_win32_error(GetLastError(), "file_size failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        auto is_sym = is_reparse_symlink_path(*wpath);
        if (is_sym.is_err()) return Unexpected(loia::move(is_sym.error()));
        if (*is_sym) {
            const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                               OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
            if (handle.value == INVALID_HANDLE_VALUE) return detail::make_win32_error(GetLastError(), "file_size failed");
            BY_HANDLE_FILE_INFORMATION bhfi{};
            if (!GetFileInformationByHandle(handle.value, &bhfi)) return detail::make_win32_error(GetLastError(), "file_size failed");
            if ((bhfi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                return detail::make_io_error(IoErrorCode::IsADirectory, "cannot query file_size of a directory");
            }
            return (static_cast<u64>(bhfi.nFileSizeHigh) << 32) | bhfi.nFileSizeLow;
        }
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return detail::make_io_error(IoErrorCode::IsADirectory, "cannot query file_size of a directory");
    }
    return (static_cast<u64>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
#else
    const String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return detail::make_errno_error(errno, "file_size failed");
    if (S_ISDIR(st.st_mode)) return detail::make_io_error(IoErrorCode::IsADirectory, "cannot query file_size of a directory");
    if (!S_ISREG(st.st_mode)) return detail::make_io_error(IoErrorCode::Unsupported, "not a regular file");
    return static_cast<u64>(st.st_size);
#endif
}

IoResult<u64> available_space(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto st = status(path);
    if (!st) return Unexpected(loia::move(st.error()));
    if (!st->exists()) return detail::make_io_error(IoErrorCode::NotFound, "path does not exist");
    String target(path);
    if (!st->is_directory()) {
        auto abs = absolute(path);
        if (!abs) return Unexpected(loia::move(abs.error()));
        target.assign(path::parent(*abs));
    }
    auto wpath = to_native_wide(target);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    ULARGE_INTEGER available{};
    if (!GetDiskFreeSpaceExW(wpath->c_str(), &available, nullptr, nullptr)) {
        return detail::make_win32_error(GetLastError(), "GetDiskFreeSpaceExW failed");
    }
    return static_cast<u64>(available.QuadPart);
#else
    const String input(path);
    struct statvfs sv{};
    if (::statvfs(input.c_str(), &sv) != 0) return detail::make_errno_error(errno, "statvfs failed");
    const u64 unit = sv.f_frsize != 0 ? static_cast<u64>(sv.f_frsize) : static_cast<u64>(sv.f_bsize);
    return static_cast<u64>(sv.f_bavail) * unit;
#endif
}

IoResult<i64> last_write_time_sec(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!GetFileAttributesExW(wpath->c_str(), GetFileExInfoStandard, &info)) {
        return detail::make_win32_error(GetLastError(), "last_write_time_sec failed");
    }
    if ((info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        auto is_sym = is_reparse_symlink_path(*wpath);
        if (is_sym.is_err()) return Unexpected(loia::move(is_sym.error()));
        if (*is_sym) {
            const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                               OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
            if (handle.value == INVALID_HANDLE_VALUE) return detail::make_win32_error(GetLastError(), "last_write_time_sec failed");
            BY_HANDLE_FILE_INFORMATION bhfi{};
            if (!GetFileInformationByHandle(handle.value, &bhfi)) {
                return detail::make_win32_error(GetLastError(), "last_write_time_sec failed");
            }
            return filetime_to_unix_sec(bhfi.ftLastWriteTime);
        }
    }
    return filetime_to_unix_sec(info.ftLastWriteTime);
#else
    const String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return detail::make_errno_error(errno, "stat failed");
    return static_cast<i64>(st.st_mtime);
#endif
}

IoResult<String> read_symlink(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                       FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) return detail::make_win32_error(GetLastError(), "read_symlink failed");
    alignas(8) u8 raw[MAXIMUM_REPARSE_DATA_BUFFER_SIZE]{};
    DWORD bytes = 0;
    if (!DeviceIoControl(handle.value, FSCTL_GET_REPARSE_POINT, nullptr, 0, raw, static_cast<DWORD>(sizeof(raw)), &bytes, nullptr)) {
        return detail::make_win32_error(GetLastError(), "FSCTL_GET_REPARSE_POINT failed");
    }
    if (bytes < 8) {
        return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
    }
    const u32 tag = read_pod<u32>(raw + 0);
    const u16 data_len = read_pod<u16>(raw + 4);
    const usize total_len = static_cast<usize>(bytes);
    if (static_cast<usize>(data_len) > total_len - 8) {
        return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
    }
    const usize payload_end = 8 + static_cast<usize>(data_len);

    const auto extract_wide = [&](usize path_buf_off, u16 off_bytes, u16 len_bytes) -> IoResult<Vec<wchar_t>> {
        if (path_buf_off > payload_end || (off_bytes % sizeof(wchar_t)) != 0 || (len_bytes % sizeof(wchar_t)) != 0) {
            return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
        }
        const usize avail = payload_end - path_buf_off;
        if (static_cast<usize>(off_bytes) > avail || static_cast<usize>(len_bytes) > avail - static_cast<usize>(off_bytes)) {
            return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
        }
        const usize count = static_cast<usize>(len_bytes) / sizeof(wchar_t);
        Vec<wchar_t> out(count);
        if (len_bytes > 0) {
            loia::mem_copy(out.data(), raw + path_buf_off + off_bytes, len_bytes);
        }
        return out;
    };

    Vec<wchar_t> target_wide;
    if (tag == IO_REPARSE_TAG_SYMLINK) {
        constexpr usize kSymlinkPathOffset = 20;
        if (payload_end < kSymlinkPathOffset) {
            return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
        }
        const u16 sub_off = read_pod<u16>(raw + 8);
        const u16 sub_len = read_pod<u16>(raw + 10);
        const u16 print_off = read_pod<u16>(raw + 12);
        const u16 print_len = read_pod<u16>(raw + 14);
        const u32 flags = read_pod<u32>(raw + 16);
        loia::ignore = flags;
        auto extracted =
            print_len > 0 ? extract_wide(kSymlinkPathOffset, print_off, print_len) : extract_wide(kSymlinkPathOffset, sub_off, sub_len);
        if (!extracted) return Unexpected(loia::move(extracted.error()));
        target_wide = loia::move(*extracted);
    } else if (tag == IO_REPARSE_TAG_MOUNT_POINT) {
        constexpr usize kMountPointPathOffset = 16;
        if (payload_end < kMountPointPathOffset) {
            return detail::make_io_error(IoErrorCode::Io, "malformed reparse point buffer");
        }
        const u16 sub_off = read_pod<u16>(raw + 8);
        const u16 sub_len = read_pod<u16>(raw + 10);
        const u16 print_off = read_pod<u16>(raw + 12);
        const u16 print_len = read_pod<u16>(raw + 14);
        auto extracted = print_len > 0 ? extract_wide(kMountPointPathOffset, print_off, print_len) :
                                         extract_wide(kMountPointPathOffset, sub_off, sub_len);
        if (!extracted) return Unexpected(loia::move(extracted.error()));
        target_wide = loia::move(*extracted);
    } else {
        return detail::make_io_error(IoErrorCode::InvalidInput, "not a symbolic link");
    }
    const Vec<wchar_t> stripped = strip_win32_device_prefix(Span<const wchar_t>(target_wide));
    auto utf8 = from_wide(Span<const wchar_t>(stripped));
    if (!utf8) return Unexpected(loia::move(utf8.error()));
    return path::to_generic(*utf8);
#else
    const String input(path);
    Vec<char> buf(512);
    for (;;) {
        const ssize_t n = ::readlink(input.c_str(), buf.data(), buf.size());
        if (n < 0) return detail::make_errno_error(errno, "readlink failed");
        if (static_cast<usize>(n) < buf.size()) {
            return String(buf.data(), static_cast<usize>(n));
        }
        if (buf.size() >= 1024u * 1024u) {
            return detail::make_io_error(IoErrorCode::FilenameTooLong, "symlink target too long");
        }
        buf.resize(buf.size() * 2);
    }
#endif
}

IoResult<Vec<DirEntry>> list_directory(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::NotFound, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    const String generic_dir = path::to_generic(path);
#if defined(_WIN32)
    auto wdir = to_native_wide(path);
    if (!wdir) return Unexpected(loia::move(wdir.error()));
    const usize dir_len = wdir->size();
    Vec<wchar_t> pattern;
    pattern.reserve(dir_len + 3);
    pattern.append_range(wdir->view());
    if (dir_len > 0 && pattern.back() != L'\\') pattern.push_back(L'\\');
    pattern.push_back(L'*');
    pattern.push_back(L'\0');

    WIN32_FIND_DATAW fd{};
    const FindHandle handle(FindFirstFileExW(pattern.data(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0));
    if (handle.value == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND) return Vec<DirEntry>{};
        return detail::make_win32_error(err, "FindFirstFileExW failed");
    }

    Vec<DirEntry> entries;
    for (;;) {
        usize name_len = 0;
        while (fd.cFileName[name_len] != L'\0') ++name_len;
        const bool is_dot = (name_len == 1 && fd.cFileName[0] == L'.');
        const bool is_dotdot = (name_len == 2 && fd.cFileName[0] == L'.' && fd.cFileName[1] == L'.');
        if (!is_dot && !is_dotdot) {
            auto name = from_wide(Span<const wchar_t>(fd.cFileName, name_len));
            if (!name) return Unexpected(loia::move(name.error()));
            FileType type = FileType::Regular;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && is_reparse_symlink_tag(fd.dwReserved0)) {
                type = FileType::Symlink;
            } else if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                type = FileType::Directory;
            }
            DirEntry entry;
            entry.path = path::join(generic_dir, *name);
            entry.name = loia::move(*name);
            entry.symlink_type = type;
            entries.push_back(loia::move(entry));
        }
        if (!FindNextFileW(handle.value, &fd)) {
            const DWORD err = GetLastError();
            if (err == ERROR_NO_MORE_FILES) break;
            return detail::make_win32_error(err, "FindNextFileW failed");
        }
    }
    return entries;
#else
    const String input(path);
    DIR *dir = ::opendir(input.c_str());
    if (!dir) return detail::make_errno_error(errno, "opendir failed");

    struct DirGuard {
        DIR *d;

        ~DirGuard() {
            if (d) ::closedir(d);
        }
    } guard{dir};

    Vec<DirEntry> entries;
    for (;;) {
        errno = 0;
        const struct dirent *ent = ::readdir(dir);
        if (!ent) {
            if (errno != 0) return detail::make_errno_error(errno, "readdir failed");
            break;
        }
        const StrView name(ent->d_name);
        if (name == "." || name == "..") continue;
        DirEntry entry;
        entry.name.assign(name);
        entry.path = path::join(generic_dir, name);
#if defined(DT_UNKNOWN)
        switch (ent->d_type) {
            case DT_REG: entry.symlink_type = FileType::Regular; break;
            case DT_DIR: entry.symlink_type = FileType::Directory; break;
            case DT_LNK: entry.symlink_type = FileType::Symlink; break;
            case DT_UNKNOWN: {
                auto st = symlink_status(entry.path);
                if (!st) return Unexpected(loia::move(st.error()));
                entry.symlink_type = st->type;
                break;
            }
            default: entry.symlink_type = FileType::Other; break;
        }
#else
        auto st = symlink_status(entry.path);
        if (!st) return Unexpected(loia::move(st.error()));
        entry.symlink_type = st->type;
#endif
        entries.push_back(loia::move(entry));
    }
    return entries;
#endif
}

IoResult<bool> is_empty_directory(StrView path) noexcept {
    auto entries = list_directory(path);
    if (!entries) return Unexpected(loia::move(entries.error()));
    return entries->empty();
}

IoResult<bool> create_directory(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    if (CreateDirectoryW(wpath->c_str(), nullptr)) return true;
    const DWORD err = GetLastError();
    if (err == ERROR_ALREADY_EXISTS) {
        auto st = status(path);
        if (st && st->is_directory()) return false;
        return detail::make_io_error(IoErrorCode::AlreadyExists, "path already exists and is not a directory");
    }
    return detail::make_win32_error(err, "CreateDirectoryW failed");
#else
    const String input(path);
    if (::mkdir(input.c_str(), 0777u) == 0) return true;
    if (errno == EEXIST) {
        auto st = status(path);
        if (st && st->is_directory()) return false;
        return detail::make_io_error(IoErrorCode::AlreadyExists, "path already exists and is not a directory");
    }
    return detail::make_errno_error(errno, "mkdir failed");
#endif
}

IoResult<bool> create_directories(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");

    auto st = status(path);
    if (!st) return Unexpected(loia::move(st.error()));
    if (st->is_directory()) return false;
    if (st->exists()) return detail::make_io_error(IoErrorCode::AlreadyExists, "path exists and is not a directory");

    // Trim trailing separators (except root) before recursing up parents.
    String trimmed = path::to_generic(path);
    const RootSpan r = parse_root(trimmed);
    while (trimmed.size() > r.root_end && trimmed.back() == '/') trimmed.pop_back();
    if (trimmed.size() <= r.root_end) {
        return detail::make_io_error(IoErrorCode::NotFound, "root directory does not exist");
    }

    const StrView parent = path::parent(trimmed);
    if (!parent.empty() && parent != trimmed) {
        auto parent_res = create_directories(parent);
        if (!parent_res.is_ok()) return Unexpected(loia::move(parent_res.error()));
    }
    return create_directory(trimmed);
}

IoResult<void> create_symlink(StrView target, StrView link_path, bool target_is_directory) noexcept {
    if (target.empty() || link_path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty symlink path");
    if (has_nul(target) || has_nul(link_path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    WideString abs_wtarget;
    Vec<wchar_t> rel_wtarget;
    const wchar_t *wtarget_ptr = nullptr;
    if (path::is_absolute(target)) {
        auto wt = to_native_wide(target);
        if (!wt) return Unexpected(loia::move(wt.error()));
        abs_wtarget = loia::move(*wt);
        wtarget_ptr = abs_wtarget.c_str();
    } else {
        auto wt = to_wide(target);
        if (!wt) return Unexpected(loia::move(wt.error()));
        rel_wtarget = make_relative_wide_target(wt->view());
        wtarget_ptr = rel_wtarget.data();
    }
    auto wlink = to_native_wide(link_path);
    if (!wlink) return Unexpected(loia::move(wlink.error()));
    const DWORD base_flags = target_is_directory ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0;
    if (CreateSymbolicLinkW(wlink->c_str(), wtarget_ptr, base_flags | SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
        return {};
    }
    const DWORD err = GetLastError();
    if (err == ERROR_INVALID_PARAMETER && CreateSymbolicLinkW(wlink->c_str(), wtarget_ptr, base_flags)) {
        return {};
    }
    return detail::make_win32_error(err, "CreateSymbolicLinkW failed");
#else
    loia::ignore = target_is_directory;
    const String t(target);
    const String l(link_path);
    if (::symlink(t.c_str(), l.c_str()) != 0) return detail::make_errno_error(errno, "symlink failed");
    return {};
#endif
}

IoResult<bool> remove(StrView path) noexcept {
    if (path.empty()) return false;
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const DWORD attrs = GetFileAttributesW(wpath->c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return false;
        return detail::make_win32_error(err, "remove failed");
    }
    const BOOL ok = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0 ? RemoveDirectoryW(wpath->c_str()) : DeleteFileW(wpath->c_str());
    if (ok) return true;
    const DWORD err = GetLastError();
    if (is_win32_not_found(err)) return false;
    return detail::make_win32_error(err, "remove failed");
#else
    const String input(path);
    if (::unlink(input.c_str()) == 0) return true;
    if (errno == ENOENT) return false;
    if (errno == EISDIR || errno == EPERM) {
        if (::rmdir(input.c_str()) == 0) return true;
        if (errno == ENOENT) return false;
    }
    return detail::make_errno_error(errno, "remove failed");
#endif
}

IoResult<u64> remove_all(StrView path) noexcept {
    if (path.empty()) return u64{0};
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    path = strip_non_root_trailing_seps(path);
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const DWORD attrs = GetFileAttributesW(wpath->c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        const DWORD err = GetLastError();
        if (is_win32_not_found(err)) return u64{0};
        return detail::make_win32_error(err, "remove_all failed");
    }
    const bool is_dir = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool is_reparse = (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    if (is_dir && !is_reparse) {
        Vec<wchar_t> dir_z;
        dir_z.reserve(wpath->size() + 1);
        dir_z.append_range(wpath->view());
        dir_z.push_back(L'\0');
        return remove_all_win32_dir(dir_z);
    }
    const BOOL ok = is_dir ? RemoveDirectoryW(wpath->c_str()) : DeleteFileW(wpath->c_str());
    if (ok) return u64{1};
    const DWORD err = GetLastError();
    if (is_win32_not_found(err)) return u64{0};
    return detail::make_win32_error(err, "remove_all failed");
#else
    const String input(path);
    struct stat st{};
    if (::lstat(input.c_str(), &st) != 0) {
        if (errno == ENOENT) return u64{0};
        return detail::make_errno_error(errno, "lstat failed");
    }
    if (!S_ISDIR(st.st_mode)) {
        if (::unlink(input.c_str()) == 0) return u64{1};
        if (errno == ENOENT) return u64{0};
        return detail::make_errno_error(errno, "unlink failed");
    }
    const int root_fd = open_retry_eintr(input.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC, 0);
    if (root_fd < 0) {
        if (errno == ENOENT) return u64{0};
        if (errno == ELOOP || errno == ENOTDIR) {
            if (::unlink(input.c_str()) == 0) return u64{1};
            if (errno == ENOENT) return u64{0};
            return detail::make_errno_error(errno, "unlink failed");
        }
        return detail::make_errno_error(errno, "open failed");
    }
    auto sub = remove_dir_contents_fd(root_fd);
    if (!sub) return Unexpected(loia::move(sub.error()));
    u64 count = *sub;
    if (::rmdir(input.c_str()) == 0) {
        ++count;
    } else if (errno != ENOENT) {
        return detail::make_errno_error(errno, "rmdir failed");
    }
    return count;
#endif
}

IoResult<void> rename(StrView from, StrView to) noexcept {
    if (from.empty() || to.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(from) || has_nul(to)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wfrom = to_native_wide(from);
    if (!wfrom) return Unexpected(loia::move(wfrom.error()));
    auto wto = to_native_wide(to);
    if (!wto) return Unexpected(loia::move(wto.error()));
    constexpr int kMaxAttempts = 5;
    DWORD err = ERROR_SUCCESS;
    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        if (MoveFileExW(wfrom->c_str(), wto->c_str(), MOVEFILE_REPLACE_EXISTING)) {
            return {};
        }
        err = GetLastError();
        if (err != ERROR_SHARING_VIOLATION) break;
        if (attempt + 1 < kMaxAttempts) {
            Sleep(static_cast<DWORD>(1u << attempt));
        }
    }
    return detail::make_win32_error(err, "MoveFileExW failed");
#else
    const String src(from);
    const String dst(to);
    if (::rename(src.c_str(), dst.c_str()) != 0) return detail::make_errno_error(errno, "rename failed");
    return {};
#endif
}

IoResult<void> copy_file(StrView from, StrView to, bool overwrite) noexcept {
    if (from.empty() || to.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(from) || has_nul(to)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wfrom = to_native_wide(from);
    if (!wfrom) return Unexpected(loia::move(wfrom.error()));
    auto wto = to_native_wide(to);
    if (!wto) return Unexpected(loia::move(wto.error()));
    if (!CopyFileW(wfrom->c_str(), wto->c_str(), overwrite ? FALSE : TRUE)) {
        return detail::make_win32_error(GetLastError(), "CopyFileW failed");
    }
    return {};
#else
    const String src(from);
    const String dst(to);
    const int in_fd = open_retry_eintr(src.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK, 0);
    if (in_fd < 0) return detail::make_errno_error(errno, "copy_file open source failed");
    FdGuard in_guard{in_fd};

    struct stat in_st{};
    if (::fstat(in_fd, &in_st) != 0) return detail::make_errno_error(errno, "copy_file stat source failed");
    if (!S_ISREG(in_st.st_mode)) {
        return detail::make_io_error(S_ISDIR(in_st.st_mode) ? IoErrorCode::IsADirectory : IoErrorCode::Unsupported,
                                     "copy_file source is not a regular file");
    }

    // Try O_CREAT | O_EXCL first so we know whether we created dst (for safe error cleanup),
    // and open existing targets with O_NONBLOCK without O_TRUNC so FIFOs cannot hang and self-copy cannot truncate.
    bool created_new = false;
    int out_fd = -1;
    for (int attempt = 0; attempt < 4; ++attempt) {
        out_fd = open_retry_eintr(dst.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NONBLOCK, in_st.st_mode & 0777u);
        if (out_fd >= 0) {
            created_new = true;
            break;
        }
        if (errno == EEXIST && overwrite) {
            out_fd = open_retry_eintr(dst.c_str(), O_WRONLY | O_CLOEXEC | O_NONBLOCK, 0);
            if (out_fd >= 0) {
                created_new = false;
                break;
            }
            if (errno == ENOENT) continue; // Concurrently unlinked; retry O_CREAT | O_EXCL.
        }
        return detail::make_errno_error(errno, "copy_file open destination failed");
    }
    if (out_fd < 0) return detail::make_errno_error(errno, "copy_file open destination failed");
    FdGuard out_guard{out_fd};

    struct stat dst_st{};
    if (::fstat(out_fd, &dst_st) != 0) return detail::make_errno_error(errno, "copy_file stat destination failed");
    if (!S_ISREG(dst_st.st_mode)) {
        return detail::make_io_error(S_ISDIR(dst_st.st_mode) ? IoErrorCode::IsADirectory : IoErrorCode::Unsupported,
                                     "copy_file destination is not a regular file");
    }
    if (in_st.st_dev == dst_st.st_dev && in_st.st_ino == dst_st.st_ino) {
        return detail::make_io_error(IoErrorCode::AlreadyExists, "copy_file source and destination are the same file");
    }

    const auto cleanup_created_dst = [&]() noexcept {
        loia::ignore = out_guard.close();
        if (created_new) {
            struct stat cur{};
            if (::lstat(dst.c_str(), &cur) == 0 && cur.st_dev == dst_st.st_dev && cur.st_ino == dst_st.st_ino) {
                ::unlink(dst.c_str());
            }
        }
    };

    if (!created_new) {
        for (;;) {
            if (::ftruncate(out_fd, 0) == 0) break;
            if (errno == EINTR) continue;
            return detail::make_errno_error(errno, "copy_file truncate destination failed");
        }
    }

    Array<u8, 65536> buf{};
    for (;;) {
        const ssize_t n = ::read(in_fd, buf.data(), buf.size());
        if (n < 0) {
            if (errno == EINTR) continue;
            const int err = errno;
            cleanup_created_dst();
            return detail::make_errno_error(err, "copy_file read failed");
        }
        if (n == 0) break;
        usize off = 0;
        while (off < static_cast<usize>(n)) {
            const ssize_t w = ::write(out_fd, buf.data() + off, static_cast<usize>(n) - off);
            if (w < 0) {
                if (errno == EINTR) continue;
                const int err = errno;
                cleanup_created_dst();
                return detail::make_errno_error(err, "copy_file write failed");
            }
            if (w == 0) {
                cleanup_created_dst();
                return detail::make_io_error(IoErrorCode::Io, "copy_file wrote 0 bytes");
            }
            off += static_cast<usize>(w);
        }
    }
    if (out_guard.close() != 0 && errno != EINTR) {
        const int err = errno;
        cleanup_created_dst();
        return detail::make_errno_error(err, "copy_file close failed");
    }
    return {};
#endif
}

IoResult<void> resize_file(StrView path, u64 size) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    if (size > static_cast<u64>(max_value<i64>())) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "resize_file size out of range");
    }
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const WinHandle handle(CreateFileW(wpath->c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                       FILE_ATTRIBUTE_NORMAL, nullptr));
    if (handle.value == INVALID_HANDLE_VALUE) return detail::make_win32_error(GetLastError(), "resize_file open failed");
    LARGE_INTEGER pos{};
    pos.QuadPart = static_cast<LONGLONG>(size);
    if (!SetFilePointerEx(handle.value, pos, nullptr, FILE_BEGIN)) {
        return detail::make_win32_error(GetLastError(), "SetFilePointerEx failed");
    }
    if (!SetEndOfFile(handle.value)) {
        return detail::make_win32_error(GetLastError(), "SetEndOfFile failed");
    }
    return {};
#else
    const String input(path);
    for (;;) {
        if (::truncate(input.c_str(), static_cast<off_t>(size)) == 0) return {};
        if (errno == EINTR) continue;
        return detail::make_errno_error(errno, "truncate failed");
    }
#endif
}

IoResult<void> set_read_only(StrView path, bool read_only) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    auto wpath = to_native_wide(path);
    if (!wpath) return Unexpected(loia::move(wpath.error()));
    const DWORD attrs = GetFileAttributesW(wpath->c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) return detail::make_win32_error(GetLastError(), "GetFileAttributesW failed");
    const DWORD next = read_only ? (attrs | FILE_ATTRIBUTE_READONLY) : (attrs & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
    if (next != attrs && !SetFileAttributesW(wpath->c_str(), next)) {
        return detail::make_win32_error(GetLastError(), "SetFileAttributesW failed");
    }
    return {};
#else
    const String input(path);
    struct stat st{};
    if (::stat(input.c_str(), &st) != 0) return detail::make_errno_error(errno, "stat failed");
    mode_t mode = st.st_mode & 07777u;
    if (read_only) {
        mode &= ~static_cast<mode_t>(0222u);
    } else {
        mode |= static_cast<mode_t>(0200u);
    }
    if (::chmod(input.c_str(), mode) != 0) return detail::make_errno_error(errno, "chmod failed");
    return {};
#endif
}

IoResult<void> set_permissions_all(StrView path) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
#if defined(_WIN32)
    return set_read_only(path, false);
#else
    const String input(path);
    if (::chmod(input.c_str(), 0777u) != 0) return detail::make_errno_error(errno, "chmod failed");
    return {};
#endif
}

IoResult<String> read_file_string(StrView path, Optional<u64> max_bytes) noexcept {
    auto file = File::open(path, OpenMode::Read);
    if (!file) return Unexpected(loia::move(file.error()));
    String result;
    if (auto sz = file->size()) {
        if (max_bytes && *sz > *max_bytes) {
            return detail::make_io_error(IoErrorCode::FileTooLarge, "file exceeds maximum read limit");
        }
        if (*sz <= static_cast<u64>(max_value<usize>())) {
            result.reserve(static_cast<usize>(*sz));
        }
    }
    Array<u8, 65536> buf{};
    for (;;) {
        auto n = file->read(buf);
        if (!n) return Unexpected(loia::move(n.error()));
        if (*n == 0) break;
        if (max_bytes && (*n > *max_bytes || result.size() > *max_bytes - *n)) {
            return detail::make_io_error(IoErrorCode::FileTooLarge, "file exceeds maximum read limit");
        }
        result.append(reinterpret_cast<const char *>(buf.data()), *n);
    }
    return result;
}

IoResult<Vec<u8>> read_file_bytes(StrView path, Optional<u64> max_bytes) noexcept {
    auto file = File::open(path, OpenMode::Read);
    if (!file) return Unexpected(loia::move(file.error()));
    Vec<u8> result;
    if (auto sz = file->size()) {
        if (max_bytes && *sz > *max_bytes) {
            return detail::make_io_error(IoErrorCode::FileTooLarge, "file exceeds maximum read limit");
        }
        if (*sz <= static_cast<u64>(max_value<usize>())) {
            result.reserve(static_cast<usize>(*sz));
        }
    }
    Array<u8, 65536> buf{};
    for (;;) {
        auto n = file->read(buf);
        if (!n) return Unexpected(loia::move(n.error()));
        if (*n == 0) break;
        if (max_bytes && (*n > *max_bytes || result.size() > *max_bytes - *n)) {
            return detail::make_io_error(IoErrorCode::FileTooLarge, "file exceeds maximum read limit");
        }
        result.append_range(Span<const u8>(buf.data(), *n));
    }
    return result;
}

IoResult<void> write_file_bytes(StrView path, Span<const u8> data) noexcept {
    auto file = File::open(path, OpenMode::WriteTruncate);
    if (!file) return Unexpected(loia::move(file.error()));
    if (auto ok = file->write_all(data); !ok) return Unexpected(loia::move(ok.error()));
    return file->close();
}

IoResult<void> write_file_string(StrView path, StrView data) noexcept {
    return write_file_bytes(path, Span<const u8>(reinterpret_cast<const u8 *>(data.data()), data.size()));
}

IoResult<void> write_file_atomic(StrView path, Span<const u8> data) noexcept {
    if (path.empty()) return detail::make_io_error(IoErrorCode::InvalidInput, "empty path");
    if (has_nul(path)) return detail::make_io_error(IoErrorCode::InvalidInput, "path contains NUL byte");
    if (path::filename(path).empty()) {
        return detail::make_io_error(IoErrorCode::InvalidInput, "atomic write target has no filename");
    }

    const StrView dir = path::parent(path);
    const u64 seq = g_atomic_tmp_counter.fetch_add(1, MemoryOrder::Relaxed);
    const u64 fallback_seed = seq ^ (env::current_pid() * 0x9E3779B97F4A7C15ULL) ^ reinterpret_cast<uptr>(&dir);
    Xoshiro256 rng = Xoshiro256::from_os().value_or(Xoshiro256(fallback_seed));

#if defined(_WIN32)
    // Resolve destination to a full Win32 path for FileRenameInfo (lexical only; does not follow symlinks).
    const bool is_device_path = path.starts_with("\\\\?\\") || path.starts_with("\\\\.\\");
    auto abs_dst = is_device_path ? IoResult<String>(String(path)) : absolute(path);
    if (!abs_dst) return Unexpected(loia::move(abs_dst.error()));
    auto dst_wpath = to_native_wide(*abs_dst);
    if (!dst_wpath) return Unexpected(loia::move(dst_wpath.error()));

    HANDLE h = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 64; ++attempt) {
        const String candidate_name = loia::format(".loia-tmp-{:016x}-{:08x}", rng.next_u64(), rng.next_u32());
        const String candidate = path::join(dir, candidate_name);
        auto tmp_wpath = to_native_wide(candidate);
        if (!tmp_wpath) return Unexpected(loia::move(tmp_wpath.error()));
        const HANDLE opened =
            CreateFileW(tmp_wpath->c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (opened != INVALID_HANDLE_VALUE) {
            h = opened;
            break;
        }
        const DWORD err = GetLastError();
        if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) {
            return detail::make_win32_error(err, "write_file_atomic create temp failed");
        }
    }
    if (h == INVALID_HANDLE_VALUE) {
        return detail::make_io_error(IoErrorCode::AlreadyExists, "failed to allocate unique temporary file");
    }

    bool delete_on_close = true;
    auto handle_guard = loia::make_defer([&]() noexcept {
        if (h != INVALID_HANDLE_VALUE) {
            if (delete_on_close) {
                FILE_DISPOSITION_INFO disp{};
                disp.DeleteFile = TRUE;
                SetFileInformationByHandle(h, FileDispositionInfo, &disp, sizeof(disp));
            }
            CloseHandle(h);
            h = INVALID_HANDLE_VALUE;
        }
    });

    constexpr usize kMaxChunk = 0x7FFFFFFFu;
    usize offset = 0;
    while (offset < data.size()) {
        const usize rem = data.size() - offset;
        const DWORD to_write = static_cast<DWORD>(rem > kMaxChunk ? kMaxChunk : rem);
        DWORD written = 0;
        if (!WriteFile(h, data.data() + offset, to_write, &written, nullptr)) {
            return detail::make_win32_error(GetLastError(), "write_file_atomic WriteFile failed");
        }
        if (written == 0) {
            return detail::make_io_error(IoErrorCode::Io, "write_file_atomic wrote 0 bytes");
        }
        offset += static_cast<usize>(written);
    }

    if (!FlushFileBuffers(h)) {
        return detail::make_win32_error(GetLastError(), "write_file_atomic FlushFileBuffers failed");
    }

    const usize name_bytes = dst_wpath->size() * sizeof(wchar_t);
    if (name_bytes > static_cast<usize>(max_value<DWORD>())) {
        return detail::make_io_error(IoErrorCode::FilenameTooLong, "destination path too long");
    }
    constexpr usize kFileNameOff = __builtin_offsetof(FILE_RENAME_INFO, FileName);
    const usize min_size = kFileNameOff + name_bytes + sizeof(wchar_t);
    const usize buf_bytes = min_size > sizeof(FILE_RENAME_INFO) ? min_size : sizeof(FILE_RENAME_INFO);
    static_assert(alignof(FILE_RENAME_INFO) <= alignof(u64));
    Vec<u64> rename_buf((buf_bytes + sizeof(u64) - 1) / sizeof(u64));
    FILE_RENAME_INFO hdr{};
    hdr.ReplaceIfExists = TRUE;
    hdr.RootDirectory = nullptr;
    hdr.FileNameLength = static_cast<DWORD>(name_bytes);
    loia::mem_copy(rename_buf.data(), &hdr, kFileNameOff);
    loia::mem_copy(reinterpret_cast<u8 *>(rename_buf.data()) + kFileNameOff, dst_wpath->c_str(), name_bytes + sizeof(wchar_t));

    constexpr int kMaxRenameAttempts = 5;
    DWORD rename_err = ERROR_SUCCESS;
    bool renamed = false;
    for (int attempt = 0; attempt < kMaxRenameAttempts; ++attempt) {
        if (SetFileInformationByHandle(h, FileRenameInfo, rename_buf.data(), static_cast<DWORD>(buf_bytes))) {
            renamed = true;
            break;
        }
        rename_err = GetLastError();
        if (rename_err != ERROR_SHARING_VIOLATION) break;
        if (attempt + 1 < kMaxRenameAttempts) {
            Sleep(static_cast<DWORD>(1u << attempt));
        }
    }
    if (!renamed) {
        return detail::make_win32_error(rename_err, "write_file_atomic FileRenameInfo failed");
    }

    delete_on_close = false;
    const HANDLE closing = h;
    h = INVALID_HANDLE_VALUE;
    if (!CloseHandle(closing)) {
        return detail::make_win32_error(GetLastError(), "write_file_atomic CloseHandle failed");
    }
    return {};
#else
    String tmp_path;
    int fd = -1;
    for (int attempt = 0; attempt < 64; ++attempt) {
        const String candidate_name = loia::format(".loia-tmp-{:016x}-{:08x}", rng.next_u64(), rng.next_u32());
        String candidate = path::join(dir, candidate_name);
        const int opened = open_retry_eintr(candidate.c_str(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600u);
        if (opened >= 0) {
            tmp_path = loia::move(candidate);
            fd = opened;
            break;
        }
        if (errno != EEXIST) {
            return detail::make_errno_error(errno, "write_file_atomic create temp failed");
        }
    }
    if (fd < 0) {
        return detail::make_io_error(IoErrorCode::AlreadyExists, "failed to allocate unique temporary file");
    }

    struct stat tmp_st{};
    const bool have_tmp_id = (::fstat(fd, &tmp_st) == 0);
    const int fstat_err = have_tmp_id ? 0 : errno;

    auto cleanup = loia::make_defer([&]() noexcept {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
        if (!tmp_path.empty() && have_tmp_id) {
            struct stat cur{};
            if (::lstat(tmp_path.c_str(), &cur) == 0 && cur.st_dev == tmp_st.st_dev && cur.st_ino == tmp_st.st_ino) {
                ::unlink(tmp_path.c_str());
            }
        }
    });
    if (!have_tmp_id) {
        return detail::make_errno_error(fstat_err, "write_file_atomic fstat temp failed");
    }

    constexpr usize kMaxChunk = 0x7FFFF000u;
    usize offset = 0;
    while (offset < data.size()) {
        const usize rem = data.size() - offset;
        const usize to_write = rem > kMaxChunk ? kMaxChunk : rem;
        const ssize_t written = ::write(fd, data.data() + offset, to_write);
        if (written < 0) {
            if (errno == EINTR) continue;
            return detail::make_errno_error(errno, "write_file_atomic write failed");
        }
        if (written == 0) {
            return detail::make_io_error(IoErrorCode::Io, "write_file_atomic wrote 0 bytes");
        }
        offset += static_cast<usize>(written);
    }

    const String dst_path(path);
    struct stat dst_st{};
    if (::lstat(dst_path.c_str(), &dst_st) == 0 && S_ISREG(dst_st.st_mode)) {
        const mode_t dst_mode = dst_st.st_mode & 0777u;
        if (dst_mode != (tmp_st.st_mode & 0777u)) {
            for (;;) {
                if (::fchmod(fd, dst_mode) == 0) break;
                if (errno == EINTR) continue;
                return detail::make_errno_error(errno, "write_file_atomic fchmod failed");
            }
        }
    }

    for (;;) {
        if (::fsync(fd) == 0) break;
        if (errno == EINTR) continue;
        return detail::make_errno_error(errno, "write_file_atomic fsync failed");
    }

    const int close_fd = fd;
    fd = -1;
    if (::close(close_fd) != 0 && errno != EINTR) {
        return detail::make_errno_error(errno, "write_file_atomic close failed");
    }

    if (::rename(tmp_path.c_str(), dst_path.c_str()) != 0) {
        return detail::make_errno_error(errno, "write_file_atomic rename failed");
    }
    cleanup.dismiss();

    // Best-effort parent directory fsync for crash durability.
    const String parent_dir = dir.empty() ? String(".") : String(dir);
    const int dir_fd = open_retry_eintr(parent_dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC, 0);
    if (dir_fd >= 0) {
        while (::fsync(dir_fd) != 0 && errno == EINTR) {}
        ::close(dir_fd);
    }
    return {};
#endif
}

} // namespace loia::fs
