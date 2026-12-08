#pragma once

#include "loia/fmt.h"
#include "loia/io_error.h"
#include "loia/span.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/types.h"
#include "loia/utility.h"

namespace loia {
namespace io {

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

// Writes a diagnostic message directly to unbuffered stderr without heap allocation
// and terminates the process cleanly (safe under OOM and -fno-exceptions).
[[noreturn]] void panic(StrView msg) noexcept;

} // namespace loia
