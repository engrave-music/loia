export module loia.sys.io_error;

import loia.core;
import loia.text;

export namespace loia {

enum class IoErrorCode : u8 {
    Ok = 0,
    NotFound,
    PermissionDenied,
    AlreadyExists,
    NotADirectory,
    IsADirectory,
    DirectoryNotEmpty,
    InvalidInput,
    InvalidUtf8,
    CrossDevice,
    NoSpace,
    TooManyOpenFiles,
    TooManySymlinks,
    FilenameTooLong,
    FileTooLarge,
    OutOfMemory,
    BrokenPipe,
    Interrupted,
    TimedOut,
    WouldBlock,
    Busy,
    Unsupported,
    Io,
    Other,
};

constexpr StrView io_error_code_name(IoErrorCode code) noexcept {
    switch (code) {
        case IoErrorCode::Ok: return "ok";
        case IoErrorCode::NotFound: return "not_found";
        case IoErrorCode::PermissionDenied: return "permission_denied";
        case IoErrorCode::AlreadyExists: return "already_exists";
        case IoErrorCode::NotADirectory: return "not_a_directory";
        case IoErrorCode::IsADirectory: return "is_a_directory";
        case IoErrorCode::DirectoryNotEmpty: return "directory_not_empty";
        case IoErrorCode::InvalidInput: return "invalid_input";
        case IoErrorCode::InvalidUtf8: return "invalid_utf8";
        case IoErrorCode::CrossDevice: return "cross_device";
        case IoErrorCode::NoSpace: return "no_space";
        case IoErrorCode::TooManyOpenFiles: return "too_many_open_files";
        case IoErrorCode::TooManySymlinks: return "too_many_symlinks";
        case IoErrorCode::FilenameTooLong: return "filename_too_long";
        case IoErrorCode::FileTooLarge: return "file_too_large";
        case IoErrorCode::OutOfMemory: return "out_of_memory";
        case IoErrorCode::BrokenPipe: return "broken_pipe";
        case IoErrorCode::Interrupted: return "interrupted";
        case IoErrorCode::TimedOut: return "timed_out";
        case IoErrorCode::WouldBlock: return "would_block";
        case IoErrorCode::Busy: return "busy";
        case IoErrorCode::Unsupported: return "unsupported";
        case IoErrorCode::Io: return "io_error";
        case IoErrorCode::Other: return "other";
    }
    return "other";
}

struct IoError {
    using trivially_relocatable_self = IoError;

    IoErrorCode code = IoErrorCode::Other;
    i32 os_error = 0;
    String message;

    constexpr bool operator==(const IoError &) const noexcept = default;
};

template <class T>
using IoResult = Expected<T, IoError>;

// Converts a platform OS error code (Win32 GetLastError() on Windows, POSIX errno elsewhere)
// into a mapped IoError with human-readable message text.
extern "C++" IoError io_error_from_os(i32 os_error, StrView context = {}) noexcept;

} // namespace loia
