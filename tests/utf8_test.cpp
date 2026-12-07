#include <loia/utf8.h>

#include <initializer_list>
#include <memory>
#include <ranges>

#include <gtest/gtest.h>
#include <loia/fmt.h>

namespace {

using namespace loia;
using namespace loia::utf8;

static_assert(std::ranges::forward_range<Codepoints>);
static_assert(is_scalar(0x10FFFF) && !is_scalar(0xD800));

void expect_step(Decoded got, Decoded want) {
    EXPECT_EQ(got.cp, want.cp);
    EXPECT_EQ(got.len, want.len);
    EXPECT_EQ(got.valid, want.valid);
}

// The fixture boundaries are independent of both traversal directions.
void expect_steps(StrView s, std::initializer_list<Decoded> steps) {
    ASSERT_EQ(codepoint_count(s), steps.size());
    auto range = codepoints(s);
    auto it = range.begin();
    Optional<usize> first_invalid;
    usize pos = 0;
    usize index = 0;
    for (Decoded want : steps) {
        SCOPED_TRACE(pos);
        ASSERT_NE(it, range.end());
        const auto point = *it++;
        EXPECT_EQ(point.pos, pos);
        expect_step({point.cp, point.len, point.valid}, want);
        expect_step(decode_next(s, pos), want);
        EXPECT_EQ(byte_offset_for_codepoint(s, index++), pos);
        if (!want.valid && !first_invalid) first_invalid = pos;
        pos += want.len;
        ASSERT_LE(pos, s.size());
        expect_step(decode_prev(s, pos), want);
    }
    EXPECT_EQ(pos, s.size());
    EXPECT_EQ(it, range.end());
    EXPECT_EQ(find_invalid(s), first_invalid);
    EXPECT_EQ(is_valid(s), !first_invalid);
    EXPECT_EQ(byte_offset_for_codepoint(s, index), s.size());
    EXPECT_EQ(byte_offset_for_codepoint(s, ~usize{0}), s.size());
    expect_step(decode_next(s, s.size()), {});
    expect_step(decode_next(s, ~usize{0}), {});
    expect_step(decode_prev(s, 0), {});
}

TEST(Utf8, ScalarBoundaryBytes) {
    struct Case {
        char32_t cp;
        StrView bytes;
    };

    const Case cases[] = {
        {0, StrView("\0", 1)},
        {0x7F, "\x7F"},
        {0x80, "\xC2\x80"},
        {0x7FF, "\xDF\xBF"},
        {0x800, "\xE0\xA0\x80"},
        {0xD7FF, "\xED\x9F\xBF"},
        {0xE000, "\xEE\x80\x80"},
        {0xFFFD, "\xEF\xBF\xBD"},
        {0xFFFF, "\xEF\xBF\xBF"},
        {0x10000, "\xF0\x90\x80\x80"},
        {0x10FFFF, "\xF4\x8F\xBF\xBF"},
    };
    for (const auto &[cp, bytes] : cases) {
        SCOPED_TRACE(static_cast<u32>(cp));
        char out[4]{};
        EXPECT_TRUE(is_scalar(cp));
        const u8 len = encode(cp, out);
        ASSERT_EQ(len, bytes.size());
        EXPECT_EQ(StrView(out, len), bytes);
        expect_steps(bytes, {{cp, len, true}});
        EXPECT_EQ(replace_invalid(bytes).view(), bytes);
        String s(">");
        StrBuf buf;
        buf.append(">");
        append(s, cp);
        append(buf, cp);
        const String expected = ">" + String(bytes);
        EXPECT_EQ(s, expected);
        EXPECT_EQ(buf.view(), expected.view());
    }
}

TEST(Utf8, NonScalarOutput) {
    const auto check = [](char32_t cp) {
        char bytes[4] = {'a', 'b', 'c', 'd'};
        EXPECT_FALSE(is_scalar(cp));
        EXPECT_EQ(encode(cp, bytes), 0);
        EXPECT_EQ(StrView(bytes, 4), "abcd");
        String s;
        StrBuf buf;
        append(s, cp);
        append(buf, cp);
        EXPECT_EQ(s, "\xEF\xBF\xBD");
        EXPECT_EQ(buf.view(), "\xEF\xBF\xBD");
    };
    for (char32_t cp = 0xD800; cp <= 0xDFFF; ++cp) check(cp);
    check(0x110000);
    check(0xFFFFFFFF);
}

constexpr Decoded bad1{0xFFFD, 1, false};
constexpr Decoded bad2{0xFFFD, 2, false};
constexpr Decoded bad3{0xFFFD, 3, false};

TEST(Utf8, MaximalSubparts) {
    // Unicode Standard §3.9.4, Tables 3-8 through 3-11.
    expect_steps("\xC0\xAF\xE0\x80\xBF\xF0\x81\x82"
                 "A",
                 {bad1, bad1, bad1, bad1, bad1, bad1, bad1, bad1, {U'A', 1, true}});
    expect_steps("\xED\xA0\x80\xED\xBF\xBF\xED\xAF"
                 "A",
                 {bad1, bad1, bad1, bad1, bad1, bad1, bad1, bad1, {U'A', 1, true}});
    expect_steps("\xF4\x91\x92\x93\xFF"
                 "A\x80\xBF"
                 "B",
                 {bad1, bad1, bad1, bad1, bad1, {U'A', 1, true}, bad1, bad1, {U'B', 1, true}});
    expect_steps("\xE1\x80\xE2\xF0\x91\x92\xF1\xBF"
                 "A",
                 {bad2, bad1, bad3, bad2, {U'A', 1, true}});

    expect_steps("\xC1\xBF\xF5\x80\x80\x80\x80", {bad1, bad1, bad1, bad1, bad1, bad1, bad1});
    expect_steps("\xF0\x9F\x92", {bad3});
    expect_steps("\xED\x9F", {bad2});
    expect_steps("\xC2", {bad1});
    expect_steps("\xC2\xA2\x80\x81\x82\x83", {{0xA2, 2, true}, bad1, bad1, bad1, bad1});
}

TEST(Utf8, MixedInputWithEmbeddedNul) {
    constexpr char bytes[] = "A\0\xE2\x82\xC2\xA2\xFF\xEF\xBF\xBD\xF0\x9F\x8E\xB5";
    constexpr StrView repaired("A\0\xEF\xBF\xBD\xC2\xA2\xEF\xBF\xBD\xEF\xBF\xBD\xF0\x9F\x8E\xB5", 17);
    const StrView s(bytes, sizeof(bytes) - 1);
    expect_steps(s, {{U'A', 1, true}, {0, 1, true}, bad2, {0xA2, 2, true}, bad1, {0xFFFD, 3, true}, {0x1F3B5, 4, true}});
    EXPECT_EQ(replace_invalid(s).view(), repaired);
    expect_step(decode_prev(s, ~usize{0}), {0x1F3B5, 4, true});
    expect_step(decode_prev(s, s.size() - 1), bad3);
    expect_step(decode_prev(s, s.size() - 2), bad2);
    expect_step(decode_prev(s, s.size() - 3), bad1);
}

TEST(Utf8, EmptyViews) {
    expect_steps({}, {});
    expect_steps("", {});
    EXPECT_TRUE(replace_invalid({}).empty());
    expect_step(decode_prev({}, ~usize{0}), {});
}

TEST(Utf8, AsciiScanAcrossUnalignedWordsAndTails) {
    for (usize size = 0; size <= 64; ++size) {
        for (usize start = 0; start < 8; ++start) {
            auto storage = std::make_unique<char[]>(start + size);
            char *bytes = storage.get() + start;
            for (usize i = 0; i < size; ++i) bytes[i] = static_cast<char>(i);
            const StrView s(bytes, size);
            ASSERT_TRUE(is_valid(s));
            for (usize i = 0; i < size; ++i) {
                bytes[i] = '\x80';
                ASSERT_EQ(find_invalid(s), i) << "size=" << size << " start=" << start;
                bytes[i] = static_cast<char>(i);
            }
        }
    }
}

TEST(Utf8, MaximalSubpartsAcrossVectorBoundaries) {
    for (usize prefix = 13; prefix <= 33; ++prefix) {
        String bytes = String::repeated('a', prefix);
        bytes.append("\xF0\x9F\x92"
                     "x\x80\xF0\x9F\x8E\xB5");
        bytes.append_repeated('z', 33);
        const StrView view = bytes.view();
        EXPECT_EQ(find_invalid(view), prefix);
        EXPECT_EQ(codepoint_count(view), prefix + 4 + 33);
        for (usize i = 0; i <= prefix; ++i) EXPECT_EQ(byte_offset_for_codepoint(view, i), i);
        EXPECT_EQ(byte_offset_for_codepoint(view, prefix + 1), prefix + 3);
        EXPECT_EQ(byte_offset_for_codepoint(view, prefix + 2), prefix + 4);
        EXPECT_EQ(byte_offset_for_codepoint(view, prefix + 3), prefix + 5);
        for (usize i = 0; i <= 33; ++i) EXPECT_EQ(byte_offset_for_codepoint(view, prefix + 4 + i), prefix + 9 + i);
        EXPECT_EQ(byte_offset_for_codepoint(view, ~usize{0}), view.size());
    }
}

} // namespace
