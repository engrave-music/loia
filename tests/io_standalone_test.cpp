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

void token_then_line(StrView text, usize chunk) {
    Chunked src{io::MemoryReader(text.as_bytes()), chunk};
    u8 storage[2];
    auto in = io::buffered_ref(src, storage);
    auto count = in.next<int>();
    check(count && *count && **count == 42);
    auto moved = move(in);
    expect(moved.next_line(), "ok");
    eof(moved.next_line());
}

void split_crlf() {
    Chunked src{io::MemoryReader(StrView("4\r\n\nx").as_bytes()), 2, 0, 2};
    auto in = io::buffered_ref(src);
    expect(in.next_token(), "4");
    check(src.reads == 1);
    check(in.fill_buf().error().code == IoErrorCode::WouldBlock);
    expect(in.next_line(), "");
    expect(in.next_line(), "x");
    auto direct = io::buffered(io::MemoryReader(StrView("2\r\nid=7\n").as_bytes()));
    expect(direct.next_token(), "2");
    auto row = direct.scan<int>("id={}");
    check(row && *row && get<0>(**row) == 7);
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

void typed() {
    Chunked src{io::MemoryReader(StrView("  27 256 7x false -2.5 abc").as_bytes()), 1};
    auto in = io::buffered_ref(src);
    auto id = in.next<u32>();
    check(id && *id && **id == 27);
    auto bad = in.next<u8>();
    check(!bad && bad.error().is<ScanError>() && bad.error().get<ScanError>().code == ScanErrorCode::Overflow);
    auto tail = in.next<int>();
    check(!tail && tail.error().get<ScanError>().code == ScanErrorCode::TrailingInput);
    auto flag = in.next<bool>();
    check(flag && flag->has_value() && !**flag);
    auto x = in.next<double>();
    check(x && *x && **x == -2.5);
    auto word = in.next<StrView>();
    check(word && *word && **word == "abc");
    auto end = in.next<int>();
    check(end && !*end);
}

void records() {
    Chunked src{io::MemoryReader(StrView("foo: 42\r\nbad\nbar: 7").as_bytes()), 2, 0, 2};
    u8 storage[8];
    auto in = io::buffered_ref(src, storage);
    auto interrupted = in.scan<StrView, int>("{}: {}");
    check(!interrupted && interrupted.error().is<IoError>() && interrupted.error().get<IoError>().code == IoErrorCode::WouldBlock);
    auto first = in.scan<StrView, int>("{}: {}");
    check(first && *first && get<0>(**first) == "foo" && get<1>(**first) == 42);
    auto bad = in.scan<StrView, int>("{}: {}");
    check(!bad && bad.error().is<ScanError>());
    auto last = in.scan<StrView, int>("{}: {}");
    check(last && *last && get<0>(**last) == "bar" && get<1>(**last) == 7);
    auto end = in.scan<int>("{}");
    check(end && !*end);

    auto large = io::buffered(io::MemoryReader(StrView("123456789").as_bytes()), storage);
    auto error = large.next<u64>();
    check(!error && error.error().get<IoError>().code == IoErrorCode::FileTooLarge);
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
    for (usize n = 1; n <= 4; ++n) {
        token_then_line("42\nok\n", n);
        token_then_line("42\r\nok\n", n);
        token_then_line("42\rok\n", n);
    }
    split_crlf();
    fixed();
    fragmented();
    typed();
    records();
    growth();
}
