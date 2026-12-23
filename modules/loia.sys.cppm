export module loia.sys;

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;
export import loia.io;

export namespace loia::process {

// Normal C runtime termination. Automatic objects on the stack are not destroyed.
[[noreturn]] void exit(i32 code) noexcept;

} // namespace loia::process

export namespace loia::path {

[[nodiscard]] bool is_valid_utf8(StrView text) noexcept;

// Pure lexical UTF-8 path operations (outputs use '/' generic separators).
[[nodiscard]] String to_generic(StrView path) noexcept;
[[nodiscard]] bool is_absolute(StrView path) noexcept;
[[nodiscard]] bool has_root_name(StrView path) noexcept;
[[nodiscard]] bool has_root_directory(StrView path) noexcept;

[[nodiscard]] String join(StrView base, StrView child) noexcept;
[[nodiscard]] String join(StrView a, StrView b, StrView c) noexcept;
[[nodiscard]] String join(Span<const StrView> parts) noexcept;

// Zero-allocation lexical slices (root fixpoint on parent; empty filename on trailing separator).
[[nodiscard]] StrView parent(StrView path) noexcept;
[[nodiscard]] StrView filename(StrView path) noexcept;
[[nodiscard]] StrView extension(StrView path) noexcept;
[[nodiscard]] StrView stem(StrView path) noexcept;

// Collapses '.' / '..' / duplicate separators and strips trailing '/' except root.
[[nodiscard]] String lexically_normal(StrView path) noexcept;
[[nodiscard]] String lexically_relative(StrView path, StrView base) noexcept;

// Component-wise lexical comparison (ASCII case-insensitive on Windows, exact on POSIX).
// Does not collapse '.' or '..' components; call lexically_normal first if normalization is desired.
[[nodiscard]] bool equal(StrView lhs, StrView rhs) noexcept;
[[nodiscard]] bool is_prefix(StrView prefix, StrView path) noexcept;

} // namespace loia::path

export namespace loia {
namespace io {

// A single short read is valid. Zero on a nonempty request indicates EOF.
IoResult<usize> read_stdin(Span<u8> buffer) noexcept;
IoResult<Vec<u8>> read_stdin_all(Optional<u64> max_bytes = nullopt) noexcept;

struct Stdin {
    IoResult<usize> read(Span<u8> buffer) noexcept { return read_stdin(buffer); }
};

using StdinReader = BufferedReader<Stdin>;

inline StdinReader stdin_reader() noexcept { return buffered(Stdin{}); }

inline auto stdin_reader(Span<u8> storage) noexcept { return buffered(Stdin{}, storage); }

// Direct unbuffered OS writes (bypassing C stdio buffering). On Windows, raw bytes
// are written without '\n' -> '\r\n' translation. On POSIX, callers writing to pipes
// should ignore SIGPIPE to observe IoErrorCode::BrokenPipe instead of signal termination.
IoResult<void> write_stdout(Span<const u8> bytes) noexcept;

inline IoResult<void> write_stdout(StrView text) noexcept { return write_stdout(text.as_bytes()); }

IoResult<void> write_stderr(Span<const u8> bytes) noexcept;

inline IoResult<void> write_stderr(StrView text) noexcept { return write_stderr(text.as_bytes()); }

// No-ops for loia::io (writes are unbuffered); these do not flush CRT stdout/stderr.
IoResult<void> flush_stdout() noexcept;
IoResult<void> flush_stderr() noexcept;

// Configures CRT stream mode (_O_BINARY) on Windows for interop with C stdio callers;
// no-ops on POSIX.
IoResult<void> set_stdout_binary() noexcept;
IoResult<void> set_stdin_binary() noexcept;

// Best-effort formatted writes that discard write errors (use write_stdout/write_stderr
// for checked writes).
template <class... Args>
inline void print(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8);
    loia::format_to(buf, fmt, args...);
    loia::ignore = write_stdout(buf.view());
}

template <class... Args>
inline void println(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8 + 1);
    loia::format_to(buf, fmt, args...);
    buf.push_back('\n');
    loia::ignore = write_stdout(buf.view());
}

inline void println() noexcept { loia::ignore = write_stdout(StrView("\n", 1)); }

template <class... Args>
inline void eprint(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8);
    loia::format_to(buf, fmt, args...);
    loia::ignore = write_stderr(buf.view());
}

template <class... Args>
inline void eprintln(FormatString<type_identity_t<Args>...> fmt, const Args &...args) {
    StrBuf buf;
    buf.reserve(fmt.str.size() + sizeof...(Args) * 8 + 1);
    loia::format_to(buf, fmt, args...);
    buf.push_back('\n');
    loia::ignore = write_stderr(buf.view());
}

inline void eprintln() noexcept { loia::ignore = write_stderr(StrView("\n", 1)); }

} // namespace io

using io::eprint;
using io::eprintln;
using io::print;
using io::println;

} // namespace loia

export namespace loia::env {

// All loia::env calls are internally synchronized; callers mutating the process
// environment directly via POSIX setenv/putenv must synchronize externally.
[[nodiscard]] Optional<String> get(StrView name) noexcept;
[[nodiscard]] bool has(StrView name) noexcept;
IoResult<void> set(StrView name, StrView value) noexcept;
IoResult<void> unset(StrView name) noexcept;

[[nodiscard]] IoResult<String> exe_path() noexcept;
[[nodiscard]] u64 current_pid() noexcept;

} // namespace loia::env

export namespace loia::fs {

enum class FileType : u8 {
    None,
    NotFound,
    Regular,
    Directory,
    Symlink,
    Other,
};

struct FileStatus {
    FileType type = FileType::None;
    // POSIX mode bits (st_mode & 0777u); synthetic 0444/0666 (or 0555/0777 for dirs) on Windows.
    u32 perms = 0;

    [[nodiscard]] constexpr bool exists() const noexcept { return type != FileType::None && type != FileType::NotFound; }

    [[nodiscard]] constexpr bool is_regular_file() const noexcept { return type == FileType::Regular; }

    [[nodiscard]] constexpr bool is_directory() const noexcept { return type == FileType::Directory; }

    [[nodiscard]] constexpr bool is_symlink() const noexcept { return type == FileType::Symlink; }

    [[nodiscard]] constexpr bool is_writable_perm() const noexcept { return (perms & 0222u) != 0; }
};

struct DirEntry {
    using trivially_relocatable_self = DirEntry;

    String name;
    String path;
    FileType symlink_type = FileType::None;
};

enum class OpenMode : u8 {
    Read,
    WriteTruncate,
    WriteAppend,
    CreateNew,
};

class File {
public:
    File() noexcept = default;
    ~File() noexcept;
    File(File &&other) noexcept;
    File &operator=(File &&other) noexcept;
    File(const File &) = delete;
    File &operator=(const File &) = delete;

    static IoResult<File> open(StrView path, OpenMode mode) noexcept;

    [[nodiscard]] inline bool is_open() const noexcept { return handle_ != kInvalidHandle; }

    [[nodiscard]] inline explicit operator bool() const noexcept { return is_open(); }

    // Performs a single OS read; may return fewer bytes than buffer.size() before EOF (0 indicates EOF).
    IoResult<usize> read(Span<u8> buffer) noexcept;
    // Loops until buffer.size() bytes are read or EOF (< buffer.size() only on EOF; 0 if already at EOF).
    IoResult<usize> read_full(Span<u8> buffer) noexcept;
    IoResult<void> write_all(Span<const u8> data) noexcept;
    IoResult<void> seek(u64 offset) noexcept;
    [[nodiscard]] IoResult<u64> tell() const noexcept;
    [[nodiscard]] IoResult<u64> size() const noexcept;
    IoResult<void> flush() noexcept;
    IoResult<void> sync_data() noexcept;
    IoResult<void> close() noexcept;

private:
    static constexpr uptr kInvalidHandle = ~uptr{0};

    explicit File(uptr handle) noexcept : handle_(handle) {}

    uptr handle_ = kInvalidHandle;
};

// Path resolution (all returned paths are UTF-8 with '/' separators).
IoResult<String> current_path() noexcept;
IoResult<String> temp_directory_path() noexcept;
IoResult<String> absolute(StrView path) noexcept;
IoResult<String> canonical(StrView path) noexcept;
IoResult<String> weakly_canonical(StrView path) noexcept;
IoResult<String> relative(StrView path, StrView base) noexcept;

// Metadata queries. Missing paths return FileStatus{FileType::NotFound, 0}.
// Note: traversing through a non-directory parent component returns NotADirectory on POSIX (ENOTDIR)
// and FileType::NotFound on Windows (ERROR_PATH_NOT_FOUND).
IoResult<FileStatus> status(StrView path) noexcept;
IoResult<FileStatus> symlink_status(StrView path) noexcept;

[[nodiscard]] bool exists(StrView path) noexcept;
[[nodiscard]] bool is_regular_file(StrView path) noexcept;
[[nodiscard]] bool is_directory(StrView path) noexcept;
[[nodiscard]] bool is_symlink(StrView path) noexcept;

IoResult<u64> file_size(StrView path) noexcept;
IoResult<u64> available_space(StrView path) noexcept;
IoResult<i64> last_write_time_sec(StrView path) noexcept;
IoResult<String> read_symlink(StrView path) noexcept;
IoResult<bool> is_empty_directory(StrView path) noexcept;
IoResult<Vec<DirEntry>> list_directory(StrView path) noexcept;

// Filesystem mutations.
// create_directory returns true if newly created, false if already an existing directory.
IoResult<bool> create_directory(StrView path) noexcept;
IoResult<bool> create_directories(StrView path) noexcept;
IoResult<void> create_symlink(StrView target, StrView link_path, bool target_is_directory = false) noexcept;
// remove returns false (not an error) if path did not exist.
// Read-only attributes/permissions are not auto-cleared by remove or remove_all.
IoResult<bool> remove(StrView path) noexcept;
// remove_all never follows symlinks (even with a trailing separator); returns removed count (0 if missing).
IoResult<u64> remove_all(StrView path) noexcept;
IoResult<void> rename(StrView from, StrView to) noexcept;
IoResult<void> copy_file(StrView from, StrView to, bool overwrite = false) noexcept;
IoResult<void> resize_file(StrView path, u64 size) noexcept;
IoResult<void> set_read_only(StrView path, bool read_only) noexcept;
IoResult<void> set_permissions_all(StrView path) noexcept;

// Whole-file I/O helpers.
// read_file_string/read_file_bytes fail with IoErrorCode::FileTooLarge if the file exceeds *max_bytes.
IoResult<String> read_file_string(StrView path, Optional<u64> max_bytes = nullopt) noexcept;
IoResult<Vec<u8>> read_file_bytes(StrView path, Optional<u64> max_bytes = nullopt) noexcept;
IoResult<void> write_file_bytes(StrView path, Span<const u8> data) noexcept;
IoResult<void> write_file_string(StrView path, StrView data) noexcept;
// Atomically replaces path via a same-directory temp file and rename.
// Replaces symlinks directly (does not write through them).
// POSIX: creates temp with mode 0600, preserving an existing regular destination's mode bits on overwrite
// (new files keep 0600). Windows: inherits parent directory ACL unless the caller adjusts ACLs separately.
IoResult<void> write_file_atomic(StrView path, Span<const u8> data) noexcept;

#if defined(_WIN32)
// Owning NUL-terminated UTF-16 string without <string>; size()/view()/end() exclude the trailing NUL.
struct WideString {
    using trivially_relocatable_self = WideString;
    using value_type = wchar_t;

    WideString() noexcept = default;

    [[nodiscard]] inline const wchar_t *c_str() const noexcept { return buf_.empty() ? L"" : buf_.data(); }

    [[nodiscard]] inline const wchar_t *data() const noexcept { return c_str(); }

    [[nodiscard]] inline usize size() const noexcept { return buf_.empty() ? 0 : (buf_.size() - 1); }

    [[nodiscard]] inline bool empty() const noexcept { return size() == 0; }

    [[nodiscard]] inline Span<const wchar_t> view() const noexcept { return {data(), size()}; }

    [[nodiscard]] inline wchar_t operator[](usize i) const noexcept {
        detail::debug_assert(i < size());
        return data()[i];
    }

    [[nodiscard]] inline wchar_t back() const noexcept {
        detail::debug_assert(!empty());
        return data()[size() - 1];
    }

    [[nodiscard]] inline const wchar_t *begin() const noexcept { return data(); }

    [[nodiscard]] inline const wchar_t *end() const noexcept { return data() + size(); }

private:
    inline explicit WideString(Vec<wchar_t> null_terminated) noexcept : buf_(loia::move(null_terminated)) {}

    friend IoResult<WideString> to_wide(StrView utf8) noexcept;
    friend IoResult<WideString> to_native_wide(StrView utf8) noexcept;

    Vec<wchar_t> buf_;
};

// Strict UTF-8 <-> UTF-16 conversions rejecting embedded NUL and unpaired surrogates.
IoResult<WideString> to_wide(StrView utf8) noexcept;
IoResult<WideString> to_native_wide(StrView utf8) noexcept;
IoResult<String> from_wide(Span<const wchar_t> wide) noexcept;
IoResult<String> from_wide_z(const wchar_t *wide) noexcept;
#endif

} // namespace loia::fs

export namespace loia::io {
using FileReader = BufferedReader<fs::File>;
} // namespace loia::io

export namespace loia {

struct CondVar;
struct Thread;
class StopSource;

template <class T = void>
class Mutex;

template <class T = void>
class [[nodiscard]] MutexGuard;

namespace detail {

class RawMutex {
public:
#if defined(_WIN32) || defined(__linux__)
    constexpr RawMutex() noexcept = default;
#else
    RawMutex() noexcept;
#endif
#if defined(_WIN32)
    ~RawMutex() noexcept = default;
#else
    ~RawMutex() noexcept;
#endif

    RawMutex(const RawMutex &) = delete;
    RawMutex &operator=(const RawMutex &) = delete;
    RawMutex(RawMutex &&) = delete;
    RawMutex &operator=(RawMutex &&) = delete;

    void lock() noexcept;
    [[nodiscard]] bool try_lock() noexcept;
    void unlock() noexcept;

private:
    friend struct loia::CondVar;
#if defined(_WIN32)
    alignas(8) unsigned char storage_[8]{};
#elif defined(__linux__) && defined(__x86_64__)
    alignas(8) unsigned char storage_[40]{};
#else
    alignas(8) unsigned char storage_[64]{};
#endif
};

struct StopState;

struct StopWaiter {
    StopWaiter *prev = nullptr;
    StopWaiter *next = nullptr;
    RawMutex *inner_mu = nullptr;
    loia::CondVar *cv = nullptr;
    bool linked = false;
    bool notifying = false;
};

[[nodiscard]] StopState *make_stop_state() noexcept;
[[nodiscard]] StopState *try_make_stop_state() noexcept;
void stop_state_retain(StopState *state) noexcept;
void stop_state_release(StopState *state) noexcept;
[[nodiscard]] bool stop_state_request_stop(StopState *state) noexcept;
[[nodiscard]] bool stop_state_is_requested(const StopState *state) noexcept;
[[nodiscard]] bool stop_state_register_waiter(StopState *state, StopWaiter *waiter) noexcept;
void stop_state_unregister_waiter(StopState *state, StopWaiter *waiter) noexcept;

void call_once_slow(u32 &state, void (*fn)(void *), void *ctx);

template <class T, class Pred>
consteval bool is_condvar_pred() noexcept {
    if constexpr (is_void_v<T>) {
        return Invocable<Pred &>;
    } else {
        return Invocable<Pred &, const T &> || Invocable<Pred &>;
    }
}

template <class T, class Pred>
concept CondVarPred = is_condvar_pred<T, Pred>();

} // namespace detail

struct StopToken {
    constexpr StopToken() noexcept = default;

    inline StopToken(const StopToken &other) noexcept : state_(other.state_) {
        if (state_) detail::stop_state_retain(state_);
    }

    inline StopToken(StopToken &&other) noexcept : state_(loia::exchange(other.state_, nullptr)) {}

    inline StopToken &operator=(const StopToken &other) noexcept {
        if (this != loia::addressof(other)) {
            if (other.state_) detail::stop_state_retain(other.state_);
            if (state_) detail::stop_state_release(state_);
            state_ = other.state_;
        }
        return *this;
    }

    inline StopToken &operator=(StopToken &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (state_) detail::stop_state_release(state_);
            state_ = loia::exchange(other.state_, nullptr);
        }
        return *this;
    }

    inline ~StopToken() noexcept {
        if (state_) detail::stop_state_release(state_);
    }

    [[nodiscard]] inline bool stop_requested() const noexcept { return state_ != nullptr && detail::stop_state_is_requested(state_); }

    [[nodiscard]] inline bool stop_possible() const noexcept { return state_ != nullptr; }

    inline void swap(StopToken &other) noexcept { loia::swap(state_, other.state_); }

    friend bool operator==(const StopToken &a, const StopToken &b) noexcept = default;
    friend bool operator!=(const StopToken &a, const StopToken &b) noexcept = default;

private:
    friend class StopSource;
    friend struct Thread;
    friend struct CondVar;

    inline explicit StopToken(detail::StopState *state) noexcept : state_(state) {
        if (state_) detail::stop_state_retain(state_);
    }

    detail::StopState *state_ = nullptr;
};

inline void swap(StopToken &lhs, StopToken &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<StopToken> : true_type {};

class StopSource {
public:
    StopSource() noexcept : state_(detail::make_stop_state()) {}

    [[nodiscard]] static Optional<StopSource> try_create() noexcept {
        detail::StopState *state = detail::try_make_stop_state();
        if (!state) return nullopt;
        return StopSource(state);
    }

    [[nodiscard]] static constexpr StopSource none() noexcept { return StopSource(nullptr); }

    inline StopSource(const StopSource &other) noexcept : state_(other.state_) {
        if (state_) detail::stop_state_retain(state_);
    }

    inline StopSource(StopSource &&other) noexcept : state_(loia::exchange(other.state_, nullptr)) {}

    inline StopSource &operator=(const StopSource &other) noexcept {
        if (this != loia::addressof(other)) {
            if (other.state_) detail::stop_state_retain(other.state_);
            if (state_) detail::stop_state_release(state_);
            state_ = other.state_;
        }
        return *this;
    }

    inline StopSource &operator=(StopSource &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (state_) detail::stop_state_release(state_);
            state_ = loia::exchange(other.state_, nullptr);
        }
        return *this;
    }

    inline ~StopSource() noexcept {
        if (state_) detail::stop_state_release(state_);
    }

    inline bool request_stop() noexcept { return state_ != nullptr && detail::stop_state_request_stop(state_); }

    [[nodiscard]] inline bool stop_requested() const noexcept { return state_ != nullptr && detail::stop_state_is_requested(state_); }

    [[nodiscard]] inline bool stop_possible() const noexcept { return state_ != nullptr; }

    [[nodiscard]] inline StopToken get_token() const noexcept { return StopToken(state_); }

    inline void swap(StopSource &other) noexcept { loia::swap(state_, other.state_); }

    friend bool operator==(const StopSource &a, const StopSource &b) noexcept = default;
    friend bool operator!=(const StopSource &a, const StopSource &b) noexcept = default;

private:
    friend struct Thread;

    constexpr explicit StopSource(detail::StopState *state) noexcept : state_(state) {}

    detail::StopState *state_ = nullptr;
};

inline void swap(StopSource &lhs, StopSource &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<StopSource> : true_type {};

template <class T>
class Mutex {
    static_assert(!is_reference_v<T>, "loia::Mutex cannot hold a reference type");

public:
    constexpr Mutex() noexcept(is_nothrow_default_constructible_v<T>)
        requires(is_default_constructible_v<T>)
        : value_() {}

    template <class... Args>
        requires(sizeof...(Args) > 0 && !(sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, Mutex> && ...)) &&
                 is_constructible_v<T, Args...>)
    constexpr explicit Mutex(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) : value_(loia::forward<Args>(args)...) {}

    ~Mutex() = default;

    Mutex(const Mutex &) = delete;
    Mutex &operator=(const Mutex &) = delete;
    Mutex(Mutex &&) = delete;
    Mutex &operator=(Mutex &&) = delete;

    [[nodiscard]] MutexGuard<T> lock() noexcept [[clang::lifetimebound]];
    [[nodiscard]] Optional<MutexGuard<T>> try_lock() noexcept [[clang::lifetimebound]];

    [[nodiscard]] T &get_mut() noexcept [[clang::lifetimebound]] { return value_; }

    [[nodiscard]] constexpr T into_inner() && noexcept(is_nothrow_move_constructible_v<T>)
        requires(is_move_constructible_v<T>)
    {
        return loia::move(value_);
    }

private:
    friend class MutexGuard<T>;
    friend struct CondVar;

    detail::RawMutex raw_{};
    T value_;
};

template <>
class Mutex<void> {
public:
    constexpr Mutex() noexcept = default;
    ~Mutex() = default;

    Mutex(const Mutex &) = delete;
    Mutex &operator=(const Mutex &) = delete;
    Mutex(Mutex &&) = delete;
    Mutex &operator=(Mutex &&) = delete;

    [[nodiscard]] MutexGuard<void> lock() noexcept [[clang::lifetimebound]];
    [[nodiscard]] Optional<MutexGuard<void>> try_lock() noexcept [[clang::lifetimebound]];

private:
    friend class MutexGuard<void>;
    friend struct CondVar;

    detail::RawMutex raw_{};
};

template <class T>
class [[nodiscard]] MutexGuard {
public:
    MutexGuard(const MutexGuard &) = delete;
    MutexGuard &operator=(const MutexGuard &) = delete;

    MutexGuard(MutexGuard &&other) noexcept : mutex_(loia::exchange(other.mutex_, nullptr)) {}

    MutexGuard &operator=(MutexGuard &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (mutex_ != nullptr) {
                mutex_->raw_.unlock();
            }
            mutex_ = loia::exchange(other.mutex_, nullptr);
        }
        return *this;
    }

    ~MutexGuard() noexcept {
        if (mutex_ != nullptr) {
            mutex_->raw_.unlock();
        }
    }

    void unlock() noexcept {
        detail::debug_assert(mutex_ != nullptr);
        if (mutex_ != nullptr) {
            mutex_->raw_.unlock();
            mutex_ = nullptr;
        }
    }

    [[nodiscard]] T &operator*() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return mutex_->value_;
    }

    [[nodiscard]] const T &operator*() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return mutex_->value_;
    }

    [[nodiscard]] T *operator->() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return loia::addressof(mutex_->value_);
    }

    [[nodiscard]] const T *operator->() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return loia::addressof(mutex_->value_);
    }

    [[nodiscard]] T *get() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return loia::addressof(mutex_->value_);
    }

    [[nodiscard]] const T *get() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return loia::addressof(mutex_->value_);
    }

private:
    friend class Mutex<T>;
    friend struct CondVar;

    explicit MutexGuard(Mutex<T> *m) noexcept : mutex_(m) {}

    [[nodiscard]] inline detail::RawMutex *raw_mutex() const noexcept { return mutex_ ? loia::addressof(mutex_->raw_) : nullptr; }

    Mutex<T> *mutex_ = nullptr;
};

template <>
class [[nodiscard]] MutexGuard<void> {
public:
    MutexGuard(const MutexGuard &) = delete;
    MutexGuard &operator=(const MutexGuard &) = delete;

    inline MutexGuard(MutexGuard &&other) noexcept : mutex_(loia::exchange(other.mutex_, nullptr)) {}

    inline MutexGuard &operator=(MutexGuard &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (mutex_ != nullptr) {
                mutex_->raw_.unlock();
            }
            mutex_ = loia::exchange(other.mutex_, nullptr);
        }
        return *this;
    }

    inline ~MutexGuard() noexcept {
        if (mutex_ != nullptr) {
            mutex_->raw_.unlock();
        }
    }

    inline void unlock() noexcept {
        detail::debug_assert(mutex_ != nullptr);
        if (mutex_ != nullptr) {
            mutex_->raw_.unlock();
            mutex_ = nullptr;
        }
    }

private:
    friend class Mutex<void>;
    friend struct CondVar;

    inline explicit MutexGuard(Mutex<void> *m) noexcept : mutex_(m) {}

    [[nodiscard]] inline detail::RawMutex *raw_mutex() const noexcept { return mutex_ ? loia::addressof(mutex_->raw_) : nullptr; }

    Mutex<void> *mutex_ = nullptr;
};

template <class T>
[[nodiscard]] inline MutexGuard<T> Mutex<T>::lock() noexcept [[clang::lifetimebound]] {
    raw_.lock();
    return MutexGuard<T>(this);
}

template <class T>
[[nodiscard]] inline Optional<MutexGuard<T>> Mutex<T>::try_lock() noexcept [[clang::lifetimebound]] {
    if (!raw_.try_lock()) return nullopt;
    return MutexGuard<T>(this);
}

[[nodiscard]] inline MutexGuard<void> Mutex<void>::lock() noexcept [[clang::lifetimebound]] {
    raw_.lock();
    return MutexGuard<void>(this);
}

[[nodiscard]] inline Optional<MutexGuard<void>> Mutex<void>::try_lock() noexcept [[clang::lifetimebound]] {
    if (!raw_.try_lock()) return nullopt;
    return MutexGuard<void>(this);
}

template <class T>
struct IsTriviallyRelocatable<MutexGuard<T>> : true_type {};

struct CondVar {
    CondVar() noexcept;
    ~CondVar() noexcept;

    CondVar(const CondVar &) = delete;
    CondVar &operator=(const CondVar &) = delete;
    CondVar(CondVar &&) = delete;
    CondVar &operator=(CondVar &&) = delete;

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    void wait(MutexGuard<T> &guard, Pred pred) {
        detail::RawMutex *const user_mu = guard.raw_mutex();
        detail::debug_assert(user_mu != nullptr);
        while (!eval_pred(guard, pred)) {
            inner_mu_.lock();
            user_mu->unlock();
            wait_raw(inner_mu_);
            inner_mu_.unlock();
            user_mu->lock();
        }
    }

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait_for(MutexGuard<T> &guard, Duration timeout, Pred pred) {
        detail::debug_assert(guard.raw_mutex() != nullptr);
        if (timeout.as_ns() <= 0) {
            return eval_pred(guard, pred);
        }
        return wait_until(guard, deadline_from_timeout(timeout), loia::move(pred));
    }

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait_until(MutexGuard<T> &guard, TimePoint deadline, Pred pred) {
        detail::RawMutex *const user_mu = guard.raw_mutex();
        detail::debug_assert(user_mu != nullptr);
        while (!eval_pred(guard, pred)) {
            inner_mu_.lock();
            user_mu->unlock();
            const bool woke = wait_until_raw(inner_mu_, deadline);
            inner_mu_.unlock();
            user_mu->lock();
            if (!woke) {
                return eval_pred(guard, pred);
            }
        }
        return true;
    }

    // Takes StopToken by value so StopState stays retained for the entire wait + unregistration
    // even if another thread mutates or destroys the caller's token storage while parked.
    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait(MutexGuard<T> &guard, StopToken stop, Pred pred) {
        detail::RawMutex *const user_mu = guard.raw_mutex();
        detail::debug_assert(user_mu != nullptr);
        if (eval_pred(guard, pred)) {
            return true;
        }
        if (!stop.stop_possible()) {
            wait(guard, loia::move(pred));
            return true;
        }
        detail::StopState *const state = stop.state_;
        detail::StopWaiter waiter{};
        waiter.inner_mu = loia::addressof(inner_mu_);
        waiter.cv = this;
        if (!detail::stop_state_register_waiter(state, &waiter)) {
            return false;
        }
        auto unregister = loia::make_defer([state, &waiter]() noexcept { detail::stop_state_unregister_waiter(state, &waiter); });
        for (;;) {
            inner_mu_.lock();
            if (detail::stop_state_is_requested(state)) {
                inner_mu_.unlock();
                return false;
            }
            user_mu->unlock();
            wait_raw(inner_mu_);
            inner_mu_.unlock();
            user_mu->lock();
            if (eval_pred(guard, pred)) {
                return true;
            }
        }
    }

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait_for(MutexGuard<T> &guard, StopToken stop, Duration timeout, Pred pred) {
        detail::debug_assert(guard.raw_mutex() != nullptr);
        if (timeout.as_ns() <= 0) {
            return eval_pred(guard, pred);
        }
        return wait_until(guard, loia::move(stop), deadline_from_timeout(timeout), loia::move(pred));
    }

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait_until(MutexGuard<T> &guard, StopToken stop, TimePoint deadline, Pred pred) {
        detail::RawMutex *const user_mu = guard.raw_mutex();
        detail::debug_assert(user_mu != nullptr);
        if (eval_pred(guard, pred)) {
            return true;
        }
        if (!stop.stop_possible()) {
            return wait_until(guard, deadline, loia::move(pred));
        }
        detail::StopState *const state = stop.state_;
        detail::StopWaiter waiter{};
        waiter.inner_mu = loia::addressof(inner_mu_);
        waiter.cv = this;
        if (!detail::stop_state_register_waiter(state, &waiter)) {
            return false;
        }
        auto unregister = loia::make_defer([state, &waiter]() noexcept { detail::stop_state_unregister_waiter(state, &waiter); });
        for (;;) {
            inner_mu_.lock();
            if (detail::stop_state_is_requested(state)) {
                inner_mu_.unlock();
                return false;
            }
            user_mu->unlock();
            const bool woke = wait_until_raw(inner_mu_, deadline);
            inner_mu_.unlock();
            user_mu->lock();
            if (eval_pred(guard, pred)) {
                return true;
            }
            if (!woke) {
                return false;
            }
        }
    }

    void notify_one() noexcept;
    void notify_all() noexcept;

private:
    friend bool detail::stop_state_request_stop(detail::StopState *state) noexcept;
    friend void detail::stop_state_unregister_waiter(detail::StopState *state, detail::StopWaiter *waiter) noexcept;

    void wait_raw(detail::RawMutex &mu) noexcept;
    [[nodiscard]] bool wait_until_raw(detail::RawMutex &mu, TimePoint deadline) noexcept;
    void notify_all_raw() noexcept;

    [[nodiscard]] static TimePoint deadline_from_timeout(Duration timeout) noexcept {
        const i64 now_ns = SteadyClock::now().since_epoch().as_ns();
        const i64 add_ns = timeout.as_ns();
        constexpr i64 kMaxI64 = static_cast<i64>((~u64(0)) >> 1);
        return TimePoint(add_ns > kMaxI64 - now_ns ? kMaxI64 : now_ns + add_ns);
    }

    template <class T, class Pred>
    [[nodiscard]] static bool eval_pred(const MutexGuard<T> &guard, Pred &pred) {
        if constexpr (!is_void_v<T>) {
            if constexpr (Invocable<Pred &, const T &>) {
                return static_cast<bool>(loia::invoke(pred, *guard));
            } else {
                return static_cast<bool>(loia::invoke(pred));
            }
        } else {
            return static_cast<bool>(loia::invoke(pred));
        }
    }

    // Internal leaf mutex (C++20 condition_variable_any design): never acquires any other lock while held,
    // so stop_source.request_stop() can wake parked waiters without ever touching a user mutex.
    detail::RawMutex inner_mu_{};
#if defined(_WIN32)
    alignas(8) unsigned char storage_[8]{};
#elif defined(__linux__) && defined(__x86_64__)
    alignas(8) unsigned char storage_[48]{};
#else
    alignas(8) unsigned char storage_[64]{};
#endif
};

struct OnceFlag {
    constexpr OnceFlag() noexcept = default;

    OnceFlag(const OnceFlag &) = delete;
    OnceFlag &operator=(const OnceFlag &) = delete;
    OnceFlag(OnceFlag &&) = delete;
    OnceFlag &operator=(OnceFlag &&) = delete;

private:
    template <class Fn, class... Args>
        requires(is_invocable_v<Fn, Args...>)
    friend void call_once(OnceFlag &flag, Fn &&fn, Args &&...args);

    // 0 = uninitialized, 1 = running, 2 = completed.
    u32 state_ = 0;
};

template <class Fn, class... Args>
    requires(is_invocable_v<Fn, Args...>)
void call_once(OnceFlag &flag, Fn &&fn, Args &&...args) {
    if (__atomic_load_n(&flag.state_, __ATOMIC_ACQUIRE) == 2u) {
        return;
    }
    auto thunk = [&]() { loia::invoke(loia::forward<Fn>(fn), loia::forward<Args>(args)...); };
    using Thunk = decltype(thunk);
    detail::call_once_slow(flag.state_, [](void *ctx) { (*static_cast<Thunk *>(ctx))(); }, static_cast<void *>(loia::addressof(thunk)));
}

} // namespace loia

export namespace loia {

struct ThreadId {
    constexpr ThreadId() noexcept = default;

    constexpr explicit ThreadId(u64 value) noexcept : value_(value) {}

    [[nodiscard]] constexpr u64 raw() const noexcept { return value_; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return value_ != 0; }

    friend constexpr bool operator==(ThreadId a, ThreadId b) noexcept = default;
    friend constexpr bool operator!=(ThreadId a, ThreadId b) noexcept = default;

    friend constexpr bool operator<(ThreadId a, ThreadId b) noexcept { return a.value_ < b.value_; }

    friend constexpr bool operator<=(ThreadId a, ThreadId b) noexcept { return a.value_ <= b.value_; }

    friend constexpr bool operator>(ThreadId a, ThreadId b) noexcept { return a.value_ > b.value_; }

    friend constexpr bool operator>=(ThreadId a, ThreadId b) noexcept { return a.value_ >= b.value_; }

private:
    u64 value_ = 0;
};

namespace detail {

struct ThreadTask {
    void (*run)(ThreadTask *) noexcept = nullptr;
};

struct ThreadStartResult {
    u64 handle = 0;
    ThreadId id{};
    bool started = false;
};

ThreadStartResult thread_spawn(ThreadTask *task) noexcept;
[[nodiscard]] bool thread_spawn_detached(ThreadTask *task) noexcept;
void thread_join(u64 handle) noexcept;
u32 thread_hardware_concurrency() noexcept;

template <class Fn, bool TakesStopToken>
struct ThreadPayload : ThreadTask {
    Fn fn;
    StopToken token;

    template <class F>
    ThreadPayload(F &&f, StopToken tok) : ThreadTask{&ThreadPayload::trampoline}, fn(loia::forward<F>(f)), token(loia::move(tok)) {}

    static void trampoline(ThreadTask *base_task) noexcept {
        auto *self = static_cast<ThreadPayload *>(base_task);
        if constexpr (TakesStopToken) {
            loia::invoke(loia::move(self->fn), loia::move(self->token));
        } else {
            loia::invoke(loia::move(self->fn));
        }
        loia::destroy_at(self);
        loia::free_bytes(self, sizeof(ThreadPayload), alignof(ThreadPayload));
    }
};

} // namespace detail

namespace this_thread {

[[nodiscard]] ThreadId id() noexcept;
void sleep_for(Duration d) noexcept;
void yield() noexcept;

} // namespace this_thread

struct Thread {
    constexpr Thread() noexcept = default;

    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && Invocable<decay_t<Fn>, StopToken>)
    explicit Thread(Fn &&fn) {
        if (!try_start<decay_t<Fn>, true>(loia::forward<Fn>(fn))) {
            loia::oom_abort();
        }
    }

    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && !Invocable<decay_t<Fn>, StopToken> && Invocable<decay_t<Fn>>)
    explicit Thread(Fn &&fn) {
        if (!try_start<decay_t<Fn>, false>(loia::forward<Fn>(fn))) {
            loia::oom_abort();
        }
    }

    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && Invocable<decay_t<Fn>, StopToken>)
    [[nodiscard]] static Optional<Thread> try_spawn(Fn &&fn) {
        Optional<Thread> opt(in_place);
        if (!opt->try_start<decay_t<Fn>, true>(loia::forward<Fn>(fn))) {
            return nullopt;
        }
        return opt;
    }

    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && !Invocable<decay_t<Fn>, StopToken> && Invocable<decay_t<Fn>>)
    [[nodiscard]] static Optional<Thread> try_spawn(Fn &&fn) {
        Optional<Thread> opt(in_place);
        if (!opt->try_start<decay_t<Fn>, false>(loia::forward<Fn>(fn))) {
            return nullopt;
        }
        return opt;
    }

    // Explicit fire-and-forget factory for detached threads (e.g. exit watchdogs).
    // Returns true if the OS thread was spawned; false on allocation or OS spawn failure.
    template <class Fn>
        requires(!SameAs<remove_cvref_t<Fn>, Thread> && Invocable<decay_t<Fn>>)
    [[nodiscard]] static bool spawn_detached(Fn &&fn) {
        using Payload = detail::ThreadPayload<decay_t<Fn>, false>;
        void *mem = loia::alloc_bytes(sizeof(Payload), alignof(Payload));
        if (!mem) return false;
        auto alloc_guard = loia::make_defer([&]() noexcept { loia::free_bytes(mem, sizeof(Payload), alignof(Payload)); });
        auto *payload = loia::construct_at(static_cast<Payload *>(mem), loia::forward<Fn>(fn), StopToken{});
        alloc_guard.dismiss();

        if (!detail::thread_spawn_detached(payload)) {
            loia::destroy_at(payload);
            loia::free_bytes(payload, sizeof(Payload), alignof(Payload));
            return false;
        }
        return true;
    }

    Thread(const Thread &) = delete;
    Thread &operator=(const Thread &) = delete;

    inline Thread(Thread &&other) noexcept
        : handle_(loia::exchange(other.handle_, 0)), id_(loia::exchange(other.id_, ThreadId{})),
          stop_source_(loia::exchange(other.stop_source_, StopSource::none())), joinable_(loia::exchange(other.joinable_, false)) {}

    inline Thread &operator=(Thread &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (joinable_) {
                request_stop();
                join();
            }
            handle_ = loia::exchange(other.handle_, 0);
            id_ = loia::exchange(other.id_, ThreadId{});
            stop_source_ = loia::exchange(other.stop_source_, StopSource::none());
            joinable_ = loia::exchange(other.joinable_, false);
        }
        return *this;
    }

    inline ~Thread() noexcept {
        if (joinable_) {
            request_stop();
            join();
        }
    }

    [[nodiscard]] inline bool joinable() const noexcept { return joinable_; }

    void join() noexcept {
        if (!joinable_) return;
        detail::debug_assert(id_ != this_thread::id());
        detail::thread_join(handle_);
        handle_ = 0;
        id_ = ThreadId{};
        joinable_ = false;
    }

    inline bool request_stop() noexcept { return stop_source_.request_stop(); }

    [[nodiscard]] inline StopToken get_stop_token() const noexcept { return stop_source_.get_token(); }

    [[nodiscard]] inline ThreadId id() const noexcept { return id_; }

    [[nodiscard]] inline u64 native_handle() const noexcept { return handle_; }

    inline void swap(Thread &other) noexcept {
        loia::swap(handle_, other.handle_);
        loia::swap(id_, other.id_);
        loia::swap(stop_source_, other.stop_source_);
        loia::swap(joinable_, other.joinable_);
    }

    [[nodiscard]] static u32 hardware_concurrency() noexcept { return detail::thread_hardware_concurrency(); }

private:
    template <class DecayedFn, bool TakesStopToken, class F>
    [[nodiscard]] bool try_start(F &&fn) {
        using Payload = detail::ThreadPayload<DecayedFn, TakesStopToken>;
        StopSource src = StopSource::none();
        if constexpr (TakesStopToken) {
            Optional<StopSource> created = StopSource::try_create();
            if (!created.has_value()) return false;
            src = loia::move(*created);
        }

        void *mem = loia::alloc_bytes(sizeof(Payload), alignof(Payload));
        if (!mem) {
            return false;
        }
        auto alloc_guard = loia::make_defer([&]() noexcept { loia::free_bytes(mem, sizeof(Payload), alignof(Payload)); });
        StopToken child_token = TakesStopToken ? src.get_token() : StopToken{};
        auto *payload = loia::construct_at(static_cast<Payload *>(mem), loia::forward<F>(fn), loia::move(child_token));
        alloc_guard.dismiss();

        const detail::ThreadStartResult res = detail::thread_spawn(payload);
        if (!res.started) {
            loia::destroy_at(payload);
            loia::free_bytes(payload, sizeof(Payload), alignof(Payload));
            return false;
        }
        stop_source_ = loia::move(src);
        handle_ = res.handle;
        id_ = res.id;
        joinable_ = true;
        return true;
    }

    u64 handle_ = 0;
    ThreadId id_{};
    StopSource stop_source_{StopSource::none()};
    bool joinable_ = false;
};

inline void swap(Thread &lhs, Thread &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<Thread> : true_type {};

} // namespace loia
