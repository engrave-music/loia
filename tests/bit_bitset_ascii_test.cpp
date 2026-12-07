#include <bit>
#include <iterator>

#include <gtest/gtest.h>
#include <loia/ascii.h>
#include <loia/bit.h>
#include <loia/bitset.h>
#include <loia/btree.h>
#include <loia/limits.h>
#include <loia/math.h>
#include <loia/ring.h>
#include <loia/utility.h>

namespace {

template <class T>
concept HasPopcount = requires(T x) { loia::popcount(x); };

static_assert(!HasPopcount<bool> && !HasPopcount<char> && !HasPopcount<signed char> && !HasPopcount<int> && !HasPopcount<char8_t> &&
              !HasPopcount<char16_t> && !HasPopcount<char32_t> && !HasPopcount<wchar_t>);

template <class T>
constexpr bool bit_edges() {
    constexpr int width = sizeof(T) * 8;
    constexpr T ones = static_cast<T>(~T{0});
    constexpr T top = T{1} << (width - 1);
    if (loia::popcount(T{0}) != 0 || loia::popcount(ones) != width || loia::countr_zero(T{0}) != width ||
        loia::countl_zero(T{0}) != width || loia::countr_one(ones) != width || loia::countl_one(ones) != width)
        return false;
    if (loia::bit_width(T{0}) != 0 || loia::has_single_bit(T{0}) || loia::bit_floor(T{0}) != 0 || loia::bit_ceil(T{0}) != 1 ||
        loia::bit_floor(ones) != top || loia::bit_ceil(ones) != 0)
        return false;
    for (int i = 0; i < width; ++i) {
        const T bit = static_cast<T>(T{1} << i);
        if (!loia::has_single_bit(bit) || loia::countl_zero(bit) != width - 1 - i || loia::countr_zero(bit) != i ||
            loia::bit_width(bit) != i + 1 || loia::bit_ceil(bit) != bit || loia::bit_floor(bit) != bit)
            return false;
    }
    return true;
}

static_assert(bit_edges<unsigned char>() && bit_edges<unsigned short>() && bit_edges<unsigned int>() && bit_edges<unsigned long>() &&
              bit_edges<unsigned long long>());
static_assert(loia::Endian::Little != loia::Endian::Big &&
              ((loia::Endian::Native == loia::Endian::Little) == (std::endian::native == std::endian::little)));
static_assert(loia::byteswap(loia::u8{0x81}) == 0x81 && loia::byteswap(loia::i8{-7}) == -7);
static_assert(loia::byteswap(loia::u16{0xabcd}) == 0xcdab && loia::byteswap(loia::i16{0x0080}) == -32768);
static_assert(loia::byteswap(loia::u32{0x12345678}) == 0x78563412 &&
              loia::byteswap(loia::i32{-128}) == static_cast<loia::i32>(0x80ffffffu));
static_assert(loia::byteswap(loia::u64{0x0123456789abcdef}) == 0xefcdab8967452301 &&
              loia::byteswap(loia::i64{-128}) == static_cast<loia::i64>(0x80ffffffffffffffull));

template <class T>
void check_rotations(T x) {
    const int shifts[] = {loia::min_value<int>(), -153, -65, -64, -32, -1, 0, 1, 31, 32, 63, 64, 65, 153, loia::max_value<int>()};
    for (int s : shifts) {
        EXPECT_EQ(loia::rotl(x, s), std::rotl(x, s));
        EXPECT_EQ(loia::rotr(x, s), std::rotr(x, s));
    }
}

TEST(BitTest, RotationsAndNarrowIntegerPromotions) {
    for (unsigned i = 0; i < 256; ++i) {
        const auto x = static_cast<loia::u8>(i);
        EXPECT_EQ(loia::popcount(x), std::popcount(x));
        EXPECT_EQ(loia::countr_one(x), std::countr_one(x));
        EXPECT_EQ(loia::countl_one(x), std::countl_one(x));
        EXPECT_EQ(loia::bit_floor(x), std::bit_floor(x));
        const auto ceiling = i <= 128 ? std::bit_ceil(x) : loia::u8{0};
        EXPECT_EQ(loia::bit_ceil(x), ceiling);
        check_rotations(x);
    }
    check_rotations(loia::u16{0x8ab1});
    check_rotations(loia::u32{0x8abc0123});
    check_rotations(loia::u64{0x8abc01234567fed9});
}

template <loia::usize N>
constexpr bool bitset_edges() {
    using Bits = loia::BitSet<N>;
    static_assert(loia::is_trivially_copyable_v<Bits> && loia::TriviallyRelocatable<Bits>);
    Bits b;
    if (b.size() != N || !b.none() || b.any() || b.all() != (N == 0) || b.find_first().has_value()) return false;
    const Bits full = ~b;
    if (!full.all() || full.count() != N || b.set() != full || !b.flip().none() || ~full != b) return false;
    if (b.flip() != full || b.find_next(N).has_value() || b.find_next(loia::max_value<loia::usize>()).has_value()) return false;
    if constexpr (N > 0) {
        if (!b[N - 1] || !b.test(0) || b.find_first().value() != 0 || b.find_next(N - 1).has_value()) return false;
        if (b.reset(0).all()) return false;
        b.reset().set(N - 1);
        if (b.find_first().value() != N - 1 || b.count() != 1 || (~b).count() != N - 1) return false;
        if (!b.flip(N - 1).none() || b.set(N - 1, true).set(N - 1, false).any()) return false;
    }
    return true;
}

static_assert(bitset_edges<0>() && bitset_edges<1>() && bitset_edges<64>() && bitset_edges<65>() && bitset_edges<130>());

TEST(BitSetTest, WordScanningAndBitwiseOperations) {
    using Bits = loia::BitSet<130>;
    Bits left, right;
    left.set(0).set(63).set(64).set(129);
    right.set(63).set(65).set(128);
    EXPECT_EQ(left & right, Bits().set(63));
    EXPECT_EQ(left ^ right, Bits().set(0).set(64).set(65).set(128).set(129));
    const auto both = left | right;
    const loia::usize expected[] = {0, 63, 64, 65, 128, 129};
    auto found = both.find_first();
    for (loia::usize pos : expected) {
        ASSERT_TRUE(found.has_value());
        EXPECT_EQ(*found, pos);
        found = both.find_next(*found);
    }
    EXPECT_FALSE(found.has_value());
    EXPECT_EQ(left.find_next(100).value(), 129u);
    left.reset(63).reset(64);
    EXPECT_EQ(left.find_next(0).value(), 129u);
    left ^= left;
    EXPECT_TRUE(left.none());
    EXPECT_EQ(right.count(), 3u);
    EXPECT_EQ((~right).count(), 127u);
}

TEST(AsciiTest, AllByteValues) {
    for (int i = 0; i < 256; ++i) {
        SCOPED_TRACE(i);
        const char c = static_cast<char>(i);
        const bool lower = i >= 'a' && i <= 'z';
        const bool upper = i >= 'A' && i <= 'Z';
        const bool digit = i >= '0' && i <= '9';
        const bool graph = i >= 33 && i <= 126;
        const int hex = digit ? i - '0' : (upper && i <= 'F') ? i - 'A' + 10 : (lower && i <= 'f') ? i - 'a' + 10 : -1;
        EXPECT_EQ(loia::is_ascii(c), i < 128);
        EXPECT_EQ(loia::is_ascii_space(c), i == 32 || (i >= 9 && i <= 13));
        EXPECT_EQ(loia::is_ascii_digit(c), digit);
        EXPECT_EQ(loia::is_ascii_xdigit(c), hex != -1);
        EXPECT_EQ(loia::ascii_hex_value(c), hex);
        EXPECT_EQ(loia::is_ascii_alpha(c), lower || upper);
        EXPECT_EQ(loia::is_ascii_alnum(c), lower || upper || digit);
        EXPECT_EQ(loia::is_ascii_lower(c), lower);
        EXPECT_EQ(loia::is_ascii_upper(c), upper);
        EXPECT_EQ(loia::is_ascii_graph(c), graph);
        EXPECT_EQ(loia::is_ascii_print(c), graph || i == 32);
        EXPECT_EQ(loia::is_ascii_punct(c), graph && !(lower || upper || digit));
        EXPECT_EQ(loia::is_ascii_cntrl(c), i < 32 || i == 127);
        EXPECT_EQ(loia::to_ascii_lower(c), upper ? static_cast<char>(i + 32) : c);
        EXPECT_EQ(loia::to_ascii_upper(c), lower ? static_cast<char>(i - 32) : c);
    }
}

static_assert(loia::ascii_iequal(nullptr, nullptr, 0));
static_assert(loia::ascii_iequal("Ab\0Z\xff", "aB\0z\xff", 5));
static_assert(!loia::ascii_iequal("Ab\0Z", "aB\0y", 4) && !loia::ascii_iequal("\xff", "\xdf", 1));

using PtrReverse = loia::ReverseIterator<int *>;
using ConstReverse = loia::ReverseIterator<const int *>;
using TreeReverse = loia::ReverseIterator<loia::BTreeSet<int>::iterator>;
static_assert(std::random_access_iterator<PtrReverse> && std::random_access_iterator<ConstReverse>);
static_assert(std::random_access_iterator<loia::ReverseIterator<loia::Ring<int>::Iterator>>);
static_assert(std::bidirectional_iterator<TreeReverse> && !std::random_access_iterator<TreeReverse>);

static_assert([] {
    int values[] = {11, 22, 33, 44};
    PtrReverse it(values + 4);
    const ConstReverse first = it;
    const ConstReverse end(values);
    if (it.base() != values + 4 || it.operator->() != values + 3 || first == end || it != first || end - it != 4 || it - end != -4)
        return false;
    if (!(*it++ == 44 && *it == 33 && *it-- == 33 && *it == 44)) return false;
    if (*(2 + it) != 22 || it[3] != 11 || *(end - 2) != 22) return false;
    it += 3;
    it -= 1;
    *it = 99;
    return values[1] == 99 && first < it && it > first && it <= end && end >= it && first <= first && it >= it;
}());

TEST(ReverseIteratorTest, ClassIterators) {
    loia::BTreeSet<int> tree({4, 1, 9});
    TreeReverse it(tree.end());
    EXPECT_EQ(*it++, 9);
    EXPECT_EQ(*it.operator->(), 4);
    EXPECT_EQ(*++it, 1);
    EXPECT_EQ(++it, TreeReverse(tree.begin()));
    EXPECT_EQ(*--it, 1);

    loia::Ring<int> ring;
    ring.push_back(4);
    ring.push_back(8);
    loia::ReverseIterator last(ring.end());
    const loia::ReverseIterator<loia::Ring<int>::ConstIterator> end(ring.cbegin());
    EXPECT_EQ(end - last, 2);
    EXPECT_LT(last, end);
    last[1] = 5;
    EXPECT_EQ(ring.front(), 5);
    EXPECT_EQ(last.operator->(), &ring.back());
}

template <class T>
concept CanAsConst = requires(T &&x) { loia::as_const(loia::forward<T>(x)); };

static_assert(CanAsConst<int &> && !CanAsConst<int> && !CanAsConst<const int>);
static_assert(loia::SameAs<decltype(loia::as_const(loia::declval<int &>())), const int &>);
static_assert(loia::cstr_len("") == 0 && loia::cstr_len("abc\0tail") == 3);

TEST(UtilityTest, ByteRangesAndObjectAccess) {
    loia::u8 bytes[] = {0x80, 0, 0xff, 0xff};
    const loia::u8 other[] = {0x80, 0, 0x7f, 0xff};
    EXPECT_EQ(loia::mem_cmp(nullptr, nullptr, 0), 0);
    EXPECT_EQ(loia::mem_cmp(bytes, other, 2), 0);
    EXPECT_GT(loia::mem_cmp(bytes, other, 3), 0);
    EXPECT_LT(loia::mem_cmp(other, bytes, 4), 0);
    EXPECT_EQ(loia::mem_chr(bytes, -1, 4), bytes + 2);
    EXPECT_EQ(loia::mem_chr(other, 0x1ff, 4), other + 3);
    EXPECT_EQ(loia::mem_chr(bytes, 0xff, 2), nullptr);
    EXPECT_EQ(loia::mem_chr(static_cast<void *>(nullptr), 42, 0), nullptr);
    EXPECT_EQ(loia::mem_chr(static_cast<const void *>(nullptr), 42, 0), nullptr);
    char s[] = "abcd";
    s[2] = '\0';
    EXPECT_EQ(loia::cstr_len(s), 2u);

    struct Item {
        const int value;
    };

    Item item{1};
    Item *p = &item;
    loia::construct_at(p, Item{9});
    EXPECT_EQ(loia::launder(p)->value, 9);
    EXPECT_EQ(&loia::as_const(item), p);
}

static_assert(loia::SameAs<decltype(loia::lrint(1.0f)), long> && loia::SameAs<decltype(loia::llrint(1.0)), long long>);
static_assert(loia::SameAs<decltype(loia::nearbyint(1.0f)), float> && loia::SameAs<decltype(loia::nearbyint(1)), double>);
static_assert(loia::SameAs<decltype(loia::sinh(1.0f)), float> && loia::SameAs<decltype(loia::cosh(1)), double>);
static_assert(loia::is_normal(-1.0f) && loia::is_normal(2) && !loia::is_normal(0) && !loia::is_normal(-0.0));
static_assert(!loia::is_normal(loia::bit_cast<float>(loia::u32{1})) && !loia::is_normal(loia::quiet_nan<double>()) &&
              !loia::is_normal(loia::infinity<float>()));

TEST(MathTest, RoundingAndHyperbolicFunctions) {
    EXPECT_EQ(loia::lrint(2.5f), 2L);
    EXPECT_EQ(loia::lrint(-3.5), -4L);
    EXPECT_EQ(loia::lrint(17), 17L);
    EXPECT_EQ(loia::llrint(-2.5f), -2LL);
    EXPECT_EQ(loia::llrint(4294967296.75), 4294967297LL);
    EXPECT_EQ(loia::llrint(-17), -17LL);
    EXPECT_TRUE(loia::signbit(loia::nearbyint(-0.25f)));
    EXPECT_EQ(loia::nearbyint(4.5), 4.0);
    EXPECT_EQ(loia::nearbyint(17), 17.0);

    EXPECT_NEAR(loia::sinh(-1.0f), -1.1752012f, 1e-6f);
    EXPECT_NEAR(loia::sinh(1.0), 1.1752011936438014, 1e-14);
    EXPECT_EQ(loia::sinh(0), 0.0);
    EXPECT_NEAR(loia::cosh(-1.0f), 1.5430806f, 1e-6f);
    EXPECT_NEAR(loia::cosh(1.0), 1.5430806348152437, 1e-14);
    EXPECT_EQ(loia::cosh(0), 1.0);
    EXPECT_NEAR(loia::tanh(-1.0f), -0.7615942f, 1e-6f);
    EXPECT_NEAR(loia::tanh(1.0), 0.7615941559557649, 1e-14);
    EXPECT_EQ(loia::tanh(0), 0.0);
}

} // namespace
