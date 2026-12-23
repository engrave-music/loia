// Deliberately links without loia.sys or the test framework.
import loia.core;
import loia.io;
import loia.text;

namespace {
using namespace loia;

struct Chunked {
    io::MemoryReader src;
    usize chunk;
    int reads = 0;
    int interrupt = -1;

    IoResult<usize> read(Span<u8> dst) noexcept {
        if (++reads == interrupt) return Unexpected(IoError{.code = IoErrorCode::WouldBlock, .message = "retry"});
        return src.read(dst.first(dst.size() < chunk ? dst.size() : chunk));
    }
};

using Input = io::BufferedReader<Chunked &>;
static_assert(io::Reader<Chunked> && io::Reader<Input>);
static_assert(!is_copy_constructible_v<Input> && is_nothrow_move_constructible_v<Input>);
static_assert(!SameAs<Input, io::BufferedReader<Chunked>>);
static_assert(sizeof(io::BufferedReader<Chunked &, true>) < 256);

void expect(IoResult<Optional<StrView>> value, StrView text) { check(value && *value && **value == text, "unexpected record"); }

void eof(IoResult<Optional<StrView>> value) { check(value && !*value, "expected EOF"); }

void boundaries(usize chunk) {
    Chunked src{io::MemoryReader(StrView(" \t42 -7\nabc\r\n\n,,foo,tail\r").as_bytes()), chunk};
    u8 storage[6];
    auto in = io::buffered_ref(src, storage);
    auto token = in.next_token();
    check(token && *token && from_chars<int>(**token).value_or(0) == 42);
    expect(in.next_token(), "-7");
    expect(in.next_line(), "abc");
    expect(in.next_line(), "");
    expect(in.read_until(','), "");
    expect(in.read_until(','), "");
    expect(in.read_until(','), "foo");
    expect(in.next_line(), "tail\r");
    eof(in.next_line());
    const int reads = src.reads;
    eof(in.next_token());
    check(src.reads == reads);
}

void fixed() {
    u8 buf[3];
    auto in = io::buffered(io::MemoryReader(StrView("abc,def ghi").as_bytes()), buf);
    expect(in.read_until(','), "abc");
    expect(in.next_token(), "def");
    expect(in.next_token(), "ghi");
    eof(in.next_line());
    auto too_long = io::buffered(io::MemoryReader(StrView("12345,ok").as_bytes()), buf);
    auto fail = too_long.read_until(',');
    check(!fail && fail.error().code == IoErrorCode::FileTooLarge);
    auto bytes = too_long.fill_buf();
    check(bytes && bytes->size() == 3 && (*bytes)[2] == '3');
    too_long.consume(3);
    expect(too_long.read_until(','), "45");
    expect(too_long.next_token(), "ok");
    auto retry = io::buffered(io::MemoryReader(StrView("123;ok").as_bytes()), buf);
    check(retry.next_line().error().code == IoErrorCode::FileTooLarge);
    auto moved = move(retry);
    eof(retry.next_line());
    expect(moved.read_until(';'), "123");
    expect(moved.next_line(), "ok");
    auto empty = io::buffered(io::MemoryReader({}), Span<u8>{});
    check(empty.next_line().error().code == IoErrorCode::InvalidInput);
}

void fragmented() {
    Chunked src{io::MemoryReader(StrView("hello\nworld").as_bytes()), 2, 0, 2};
    auto in = io::buffered_ref(src);
    auto blocked = in.next_line();
    check(!blocked && blocked.error().code == IoErrorCode::WouldBlock);
    expect(in.next_line(), "hello");
    auto bytes = in.fill_buf();
    check(bytes && bytes->size() == 2 && (*bytes)[0] == 'w');
    in.consume(1);
    auto moved = move(in);
    u8 out[4];
    check(moved.read(out).value_or(0) == 1 && out[0] == 'o');
    expect(moved.next_token(), "rld");
    eof(moved.next_token());
}

void growth() {
    static u8 data[20004];
    for (auto &c : data) c = 'x';
    data[20000] = '\n';
    data[20002] = 0;
    auto in = io::buffered(io::MemoryReader(data));
    auto line = in.next_line();
    check(line && *line && (**line).size() == 20000 && (**line)[19999] == 'x');
    auto moved = move(in);
    expect(moved.next_line(), StrView("x\0x", 3));
    eof(moved.next_line());
}
} // namespace

int main() {
    for (usize n = 1; n <= 8; ++n) boundaries(n);
    fixed();
    fragmented();
    growth();
}
