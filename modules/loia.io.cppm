export module loia.io;

import loia.core;
import loia.containers.seq;
import loia.text;
export import loia.scan;
export import loia.sys.io_error;

export namespace loia::io {

using InputError = ErrorSet<IoError, ScanError>;

template <class T>
using InputResult = Expected<Optional<T>, InputError>;

// A short read is progress. Zero on a nonempty request means EOF.
template <class R>
concept Reader = requires(R &source, Span<u8> dst) {
    { source.read(dst) } noexcept -> SameAs<IoResult<usize>>;
};

class MemoryReader {
    Span<const u8> remaining_;

public:
    explicit MemoryReader(Span<const u8> bytes) noexcept : remaining_(bytes) {}

    IoResult<usize> read(Span<u8> dst) noexcept {
        const usize n = dst.size() < remaining_.size() ? dst.size() : remaining_.size();
        if (n) {
            loia::mem_copy(dst.data(), remaining_.data(), n);
            remaining_ = remaining_.subspan(n);
        }
        return n;
    }
};

} // namespace loia::io

namespace loia::detail {

struct RecordDelimiter {
    char byte;
    bool whitespace = false;

    bool matches(u8 c) const noexcept { return whitespace ? is_ascii_space(static_cast<char>(c)) : c == static_cast<u8>(byte); }

    usize find(Span<const u8> bytes) const noexcept {
        if (whitespace) {
            usize i = 0;
            while (i < bytes.size() && !matches(bytes[i])) ++i;
            return i;
        }
        const auto *p = static_cast<const u8 *>(loia::mem_chr(bytes.data(), static_cast<u8>(byte), bytes.size()));
        return p ? static_cast<usize>(p - bytes.data()) : bytes.size();
    }
};

} // namespace loia::detail

export namespace loia::io {

// Own R or borrow R&. The fixed form borrows the caller's storage too.
// All returned views expire on the next mutating operation, move or destruction.
template <Reader R, bool Fixed = false>
class BufferedReader {
    [[no_unique_address]] R source_;
    conditional_t<Fixed, Span<u8>, SmallVec<u8, 8192>> buffer_;
    usize first_ = 0;
    usize end_ = 0;
    bool eof_ = false;
    bool after_token_cr_ = false;
    Optional<u8> pending_;

    Span<const u8> unread() const noexcept { return {buffer_.data() + first_, end_ - first_}; }

    IoResult<usize> pull(Span<u8> dst) noexcept {
        auto n = source_.read(dst);
        if (!n) return Unexpected(loia::move(n.error()));
        if (*n > dst.size()) return Unexpected(IoError{.code = IoErrorCode::InvalidInput, .message = "invalid read count"});
        eof_ = *n == 0;
        return *n;
    }

    // Preserve the incomplete record across short reads and recoverable errors.
    IoResult<void> refill_once() noexcept {
        if (first_) {
            end_ -= first_;
            if (end_) loia::mem_move(buffer_.data(), buffer_.data() + first_, end_);
            first_ = 0;
        }
        if (end_ == buffer_.size()) {
            if constexpr (Fixed) {
                return Unexpected(IoError{.code = buffer_.empty() ? IoErrorCode::InvalidInput : IoErrorCode::FileTooLarge,
                                          .message = "buffer too small"});
            } else {
                if (end_ == buffer_.max_size() || !buffer_.try_reserve(end_ + 1))
                    return Unexpected(IoError{.code = IoErrorCode::OutOfMemory, .message = "out of memory"});
                buffer_.resize_for_overwrite(buffer_.capacity());
            }
        }
        if (pending_) {
            buffer_[end_++] = *pending_;
            pending_.reset();
            return {};
        }
        auto n = pull({buffer_.data() + end_, buffer_.size() - end_});
        if (!n) return Unexpected(loia::move(n.error()));
        end_ += *n;
        return {};
    }

    IoResult<void> refill() noexcept {
        auto result = refill_once();
        if (!result || !after_token_cr_) return result;
        // Defer the optional LF until the next read. A writer may wait for
        // a reply after a lone CR, and a short read may split a CRLF pair.
        after_token_cr_ = false;
        if (first_ != end_ && buffer_[first_] == '\n') {
            ++first_;
            if (first_ == end_) return refill_once();
        }
        return {};
    }

    IoResult<Optional<StrView>> record(detail::RecordDelimiter delim, bool strip_cr = false) noexcept {
        usize scanned = 0;
        for (;;) {
            const auto bytes = unread();
            const usize length = scanned + delim.find(bytes.subspan(scanned));
            const bool found = length < bytes.size();

            // A full record might still fit exactly. Probe for a delimiter or
            // EOF before growing, and retain the byte even if growth fails.
            if (!found && !eof_ && length && length == buffer_.size() && !pending_) {
                u8 byte;
                auto n = pull({&byte, 1});
                if (!n) return Unexpected(loia::move(n.error()));
                if (*n) pending_ = byte;
            }

            const bool at_probe = !found && pending_ && delim.matches(*pending_);
            if (found || at_probe || eof_) {
                if (!found && !at_probe && !length) return Optional<StrView>{};
                first_ += length + static_cast<usize>(found);
                if (delim.whitespace && (found || at_probe) && (found ? bytes[length] : *pending_) == '\r') {
                    if (first_ == end_)
                        after_token_cr_ = true;
                    else if (buffer_[first_] == '\n')
                        ++first_;
                }
                if (at_probe) pending_.reset();
                const bool cr = strip_cr && (found || at_probe) && length && bytes[length - 1] == '\r';
                return Optional<StrView>{StrView(reinterpret_cast<const char *>(bytes.data()), length - cr)};
            }
            scanned = length;
            auto result = refill();
            if (!result) return Unexpected(loia::move(result.error()));
        }
    }

public:
    explicit BufferedReader(R &&source) noexcept(is_nothrow_move_constructible_v<R>)
        requires(!Fixed)
        : source_(loia::forward<R>(source)) {
        buffer_.resize_for_overwrite(buffer_.capacity());
    }

    BufferedReader(R &&source, Span<u8> storage) noexcept(is_nothrow_move_constructible_v<R>)
        requires(Fixed)
        : source_(loia::forward<R>(source)), buffer_(storage) {}

    BufferedReader(const BufferedReader &) = delete;
    BufferedReader &operator=(const BufferedReader &) = delete;

    BufferedReader(BufferedReader &&other) noexcept(is_nothrow_move_constructible_v<R>)
        : source_(loia::forward<R>(other.source_)), buffer_(loia::move(other.buffer_)), first_(loia::exchange(other.first_, 0)),
          end_(loia::exchange(other.end_, 0)), eof_(loia::exchange(other.eof_, true)),
          after_token_cr_(loia::exchange(other.after_token_cr_, false)), pending_(loia::exchange(other.pending_, nullopt)) {}

    [[nodiscard]] IoResult<Span<const u8>> fill_buf() noexcept [[clang::lifetimebound]] {
        if (first_ == end_ && !eof_) {
            auto result = refill();
            if (!result) return Unexpected(loia::move(result.error()));
        }
        return unread();
    }

    void consume(usize count) noexcept {
        loia::check(count <= end_ - first_, "BufferedReader::consume exceeds buffered bytes");
        first_ += count;
    }

    IoResult<usize> read(Span<u8> dst) noexcept {
        if (dst.empty()) return usize{0};
        auto bytes = fill_buf();
        if (!bytes) return Unexpected(loia::move(bytes.error()));
        const usize n = dst.size() < bytes->size() ? dst.size() : bytes->size();
        if (n) loia::mem_copy(dst.data(), bytes->data(), n);
        consume(n);
        return n;
    }

    [[nodiscard]] IoResult<Optional<StrView>> read_until(char delimiter) noexcept [[clang::lifetimebound]] { return record({delimiter}); }

    [[nodiscard]] IoResult<Optional<StrView>> next_line() noexcept [[clang::lifetimebound]] { return record({'\n'}, true); }

    [[nodiscard]] IoResult<Optional<StrView>> next_token() noexcept [[clang::lifetimebound]] {
        for (;;) {
            auto bytes = fill_buf();
            if (!bytes) return Unexpected(loia::move(bytes.error()));
            if (bytes->empty()) return Optional<StrView>{};
            usize i = 0;
            while (i < bytes->size() && is_ascii_space(static_cast<char>((*bytes)[i]))) ++i;
            consume(i);
            if (i < bytes->size()) return record({0, true});
        }
    }

    // A bad token is consumed. The next call starts at the following token.
    template <Scannable T>
    [[nodiscard]] InputResult<T> next() noexcept {
        auto token = next_token();
        if (!token) return Unexpected(InputError(loia::move(token.error())));
        if (!*token) return Optional<T>{};
        auto parsed = loia::scan<T>(**token, "{}");
        if (!parsed) return Unexpected(InputError(parsed.error()));
        return Optional<T>{loia::get<0>(*parsed)};
    }

    // One line per attempt, including on a format mismatch. Any StrView
    // fields borrow that same line until the reader is advanced.
    template <Scannable... Ts>
    [[nodiscard]] InputResult<Tuple<Ts...>> scan(const ScanString<type_identity_t<Ts>...> &fmt) noexcept {
        auto line = next_line();
        if (!line) return Unexpected(InputError(loia::move(line.error())));
        if (!*line) return Optional<Tuple<Ts...>>{};
        auto parsed = loia::scan<Ts...>(**line, fmt);
        if (!parsed) return Unexpected(InputError(parsed.error()));
        return Optional<Tuple<Ts...>>{*parsed};
    }
};

template <Reader R>
    requires(!is_reference_v<R>)
auto buffered(R &&source) noexcept(is_nothrow_move_constructible_v<R>) {
    return BufferedReader<R>(loia::move(source));
}

template <Reader R>
    requires(!is_reference_v<R>)
auto buffered(R &&source, Span<u8> storage) noexcept(is_nothrow_move_constructible_v<R>) {
    return BufferedReader<R, true>(loia::move(source), storage);
}

template <Reader R>
auto buffered_ref(R &source [[clang::lifetimebound]]) noexcept {
    return BufferedReader<R &>(source);
}

template <Reader R>
auto buffered_ref(R &source [[clang::lifetimebound]], Span<u8> storage) noexcept {
    return BufferedReader<R &, true>(source, storage);
}

} // namespace loia::io
