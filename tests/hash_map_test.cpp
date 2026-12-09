#include <loia/hash_map.h>

#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <loia/box.h>
#include <loia/hash.h>
#include <loia/limits.h>
#include <loia/rng.h>
#include <loia/string.h>
#include <loia/test.h>
#include <loia/tuple.h>

namespace {

enum PlainColor { kRed = 1, kGreen = 2, kBlue = 3 };

enum class ScopedKind : loia::u16 { Alpha = 10, Beta = 20, Gamma = 30 };

struct ConstHash {
    using is_avalanching = void;

    [[nodiscard]] loia::u64 operator()(int) const noexcept { return 0x123456789abcdef0ULL; }
};

struct NonAvalanchingIdentityHash {
    [[nodiscard]] loia::u64 operator()(int x) const noexcept { return static_cast<loia::u64>(x); }
};

struct NonAvalanchingConstHash {
    [[nodiscard]] loia::u64 operator()(int) const noexcept { return 7; }
};

struct CountingStrKey {
    static inline int constructions = 0;

    loia::String value;

    CountingStrKey() = default;

    explicit CountingStrKey(loia::StrView sv) : value(sv) { ++constructions; }

    explicit CountingStrKey(const char *s) : value(s) { ++constructions; }

    CountingStrKey(const CountingStrKey &o) : value(o.value) { ++constructions; }

    CountingStrKey(CountingStrKey &&o) noexcept : value(loia::move(o.value)) {}

    CountingStrKey &operator=(const CountingStrKey &o) {
        value = o.value;
        return *this;
    }

    CountingStrKey &operator=(CountingStrKey &&o) noexcept {
        value = loia::move(o.value);
        return *this;
    }

    [[nodiscard]] const char *data() const noexcept { return value.data(); }

    [[nodiscard]] loia::usize size() const noexcept { return value.size(); }
};

struct TrackedObj {
    static inline int live = 0;
    static inline int copies = 0;
    static inline int moves = 0;

    static void reset() noexcept {
        live = 0;
        copies = 0;
        moves = 0;
    }

    int id = 0;
    loia::String tag{};

    TrackedObj() noexcept { ++live; }

    explicit TrackedObj(int i) : id(i) { ++live; }

    TrackedObj(int i, loia::StrView t) : id(i), tag(t) { ++live; }

    TrackedObj(const TrackedObj &o) : id(o.id), tag(o.tag) {
        ++live;
        ++copies;
    }

    TrackedObj(TrackedObj &&o) noexcept : id(o.id), tag(loia::move(o.tag)) {
        o.id = -1;
        ++live;
        ++moves;
    }

    TrackedObj &operator=(const TrackedObj &o) {
        id = o.id;
        tag = o.tag;
        ++copies;
        return *this;
    }

    TrackedObj &operator=(TrackedObj &&o) noexcept {
        id = o.id;
        tag = loia::move(o.tag);
        o.id = -1;
        ++moves;
        return *this;
    }

    ~TrackedObj() noexcept { --live; }

    friend bool operator==(const TrackedObj &a, const TrackedObj &b) noexcept { return a.id == b.id && a.tag == b.tag; }
};

struct NonMovableVal {
    int a = 0;
    int b = 0;

    NonMovableVal() noexcept = default;

    NonMovableVal(int x, int y) noexcept : a(x), b(y) {}

    NonMovableVal(const NonMovableVal &) = delete;
    NonMovableVal(NonMovableVal &&) = delete;
    NonMovableVal &operator=(const NonMovableVal &) = delete;
    NonMovableVal &operator=(NonMovableVal &&) = delete;
};

struct DerivedHashMap : loia::HashMap<int, loia::String> {
    using Base = loia::HashMap<int, loia::String>;
    using Base::Base;
};

struct RecursiveDenseNode {
    int label = 0;
    loia::HashMap<int, loia::Box<RecursiveDenseNode>> children{};
};

struct RecursiveSegmentedNode {
    int label = 0;
    loia::SegmentedHashMap<int, loia::Box<RecursiveSegmentedNode>> children{};
};

// Static trait & API verification.
static_assert(loia::is_avalanching_v<loia::Hash<int>>);
static_assert(loia::is_avalanching_v<loia::Hash<loia::String>>);
static_assert(loia::is_avalanching_v<loia::TransparentStrHash>);
static_assert(!loia::is_avalanching_v<NonAvalanchingIdentityHash>);
static_assert(loia::is_transparent_v<loia::TransparentStrHash>);
static_assert(loia::is_transparent_v<loia::TransparentStrEqual>);
static_assert(loia::is_transparent_v<loia::EqualTo<>>);
static_assert(!loia::is_transparent_v<loia::EqualTo<int>>);
static_assert(loia::SameAs<loia::DefaultHash<loia::String>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultEqual<loia::String>, loia::TransparentStrEqual>);
static_assert(loia::SameAs<loia::DefaultHash<loia::StrView>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultHash<std::string>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultHash<std::string_view>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultHash<CountingStrKey>, loia::TransparentStrHash>);
static_assert(loia::SameAs<loia::DefaultHash<int>, loia::Hash<int>>);
static_assert(loia::SameAs<loia::DefaultHash<const char *>, loia::Hash<const char *>>);

static_assert(loia::TriviallyRelocatable<loia::HashMap<int, loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::HashSet<loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::SegmentedHashMap<int, loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::SegmentedHashSet<loia::String>>);
static_assert(!loia::is_copy_constructible_v<loia::HashMap<int, loia::Box<int>>>);
static_assert(!loia::is_copy_assignable_v<loia::HashMap<int, loia::Box<int>>>);
static_assert(!loia::is_copy_constructible_v<loia::SegmentedHashMap<int, loia::Box<int>>>);
static_assert(!loia::is_copy_assignable_v<loia::SegmentedHashMap<int, loia::Box<int>>>);
static_assert(loia::is_convertible_v<loia::HashMap<int, int>::iterator, loia::HashMap<int, int>::const_iterator>);
static_assert(loia::is_convertible_v<loia::SegmentedHashMap<int, int>::iterator, loia::SegmentedHashMap<int, int>::const_iterator>);
static_assert(requires { typename loia::HashMap<int, int>::hasher; });
static_assert(requires { typename loia::HashSet<int>::hasher; });
static_assert(requires { typename loia::SegmentedHashMap<int, int>::hasher; });
static_assert(requires { typename loia::SegmentedHashSet<int>::hasher; });

// Constrained emplace / try_emplace / insert_or_assign must reject C-style const_cast conversions.
template <class Map, class KArg, class VArg>
concept CanEmplace2 = requires(Map &m, KArg k, VArg v) { m.emplace(k, v); };

template <class Map, class KArg, class VArg>
concept CanEmplaceHint2 = requires(Map &m, KArg k, VArg v) { m.emplace_hint(m.cbegin(), k, v); };

template <class Map, class KArg, class VArg>
concept CanTryEmplace = requires(Map &m, KArg k, VArg v) { m.try_emplace(k, v); };

template <class Map, class KArg, class VArg>
concept CanInsertOrAssign = requires(Map &m, KArg k, VArg v) { m.insert_or_assign(k, v); };

template <class Container, class Arg>
concept CanInsert1 = requires(Container &c, Arg a) { c.insert(a); };

template <class Container, class Arg>
concept CanEmplace1 = requires(Container &c, Arg a) { c.emplace(a); };

static_assert(!CanEmplace2<loia::HashMap<int, int *>, int, const int *>);
static_assert(!CanEmplaceHint2<loia::HashMap<int, int *>, int, const int *>);
static_assert(!CanTryEmplace<loia::HashMap<int, int *>, int, const int *>);
static_assert(!CanInsertOrAssign<loia::HashMap<int, int *>, int, const int *>);
static_assert(!CanInsert1<loia::HashMap<int, int *>, loia::Pair<int, const int *>>);
static_assert(!CanEmplace1<loia::HashMap<int, int *>, loia::Pair<int, const int *>>);
static_assert(!CanEmplace2<loia::HashMap<int *, int>, const int *, int>);
static_assert(!CanEmplace1<loia::HashSet<int *>, const int *>);
static_assert(!CanEmplace2<loia::SegmentedHashMap<int, int *>, int, const int *>);
static_assert(!CanEmplaceHint2<loia::SegmentedHashMap<int, int *>, int, const int *>);
static_assert(!CanTryEmplace<loia::SegmentedHashMap<int, int *>, int, const int *>);
static_assert(!CanInsertOrAssign<loia::SegmentedHashMap<int, int *>, int, const int *>);
static_assert(!CanEmplace1<loia::SegmentedHashSet<int *>, const int *>);

static_assert(CanEmplace2<loia::HashMap<int, int *>, int, int *>);
static_assert(CanEmplace2<loia::HashMap<int, const int *>, int, int *>);
static_assert(CanTryEmplace<loia::HashMap<int, int *>, int, loia::nullptr_t>);
static_assert(CanInsertOrAssign<loia::HashMap<int, int *>, int, int *>);
static_assert(CanEmplace2<loia::SegmentedHashMap<int, int *>, int, int *>);

static_assert(loia::is_nothrow_move_constructible_v<loia::HashMap<int, int>>);
static_assert(loia::is_nothrow_move_assignable_v<loia::HashMap<int, int>>);
static_assert(loia::is_nothrow_move_constructible_v<loia::SegmentedHashMap<int, int>>);
static_assert(loia::is_nothrow_move_assignable_v<loia::SegmentedHashMap<int, int>>);

constexpr loia::u64 kConstexprHash = loia::hash_combine(loia::hash_u64(1), loia::hash_u64(2));
static_assert(kConstexprHash != loia::hash_combine(loia::hash_u64(2), loia::hash_u64(1)));
static_assert(loia::Hash<int>{}(0) == loia::hash_u64(0));
static_assert(loia::Hash<loia::f32>{}(-0.0f) == loia::Hash<loia::f32>{}(+0.0f));
static_assert(loia::Hash<loia::f64>{}(-0.0) == loia::Hash<loia::f64>{}(+0.0));

TEST("HashTest/BytesLengthBoundariesAndAvalanche") {
    const loia::u64 h_null_empty = loia::hash_bytes(nullptr, 0);
    const loia::u64 h_ptr_empty = loia::hash_bytes("abc", 0);
    CHECK(h_null_empty == h_ptr_empty);
    CHECK(h_null_empty != loia::hash_bytes(nullptr, 0, 12345ULL));

    // Distinct hashes across all length buckets (0..260).
    loia::HashSet<loia::u64> seen;
    std::vector<loia::u8> buf(260);
    for (loia::usize i = 0; i < buf.size(); ++i) {
        buf[i] = static_cast<loia::u8>((i * 37 + 11) & 0xff);
    }
    for (loia::usize len = 0; len <= 260; ++len) {
        const loia::u64 h = loia::hash_bytes(len == 0 ? nullptr : buf.data(), len);
        CHECK(seen.insert(h).second, "Collision at len={}", len);
    }

    // Single-bit flip avalanche check across short, medium, and long inputs.
    const loia::usize test_lens[] = {1, 3, 4, 8, 16, 17, 32, 48, 49, 96, 150};
    for (loia::usize len : test_lens) {
        std::vector<loia::u8> data(len, 0x5a);
        const loia::u64 base = loia::hash_bytes(data.data(), len);
        int total_flipped_bits = 0;
        const int trials = 16;
        for (int t = 0; t < trials; ++t) {
            const loia::usize byte_idx = static_cast<loia::usize>(t) % len;
            const loia::u8 bit = static_cast<loia::u8>(1U << (t & 7));
            data[byte_idx] ^= bit;
            const loia::u64 flipped = loia::hash_bytes(data.data(), len);
            data[byte_idx] ^= bit;
            CHECK(base != flipped);
            total_flipped_bits += __builtin_popcountll(base ^ flipped);
        }
        const double avg_bits = static_cast<double>(total_flipped_bits) / static_cast<double>(trials);
        CHECK(avg_bits > 20.0, "Weak avalanche at len={}", len);
        CHECK(avg_bits < 44.0, "Biased avalanche at len={}", len);
    }
}

TEST("HashTest/SpecializationsAndFloats") {
    // Integrals & enums.
    CHECK(loia::Hash<bool>{}(true) != loia::Hash<bool>{}(false));
    CHECK(loia::Hash<char>{}('a') != loia::Hash<char>{}('b'));
    CHECK(loia::Hash<char8_t>{}(u8'a') != loia::Hash<char8_t>{}(u8'b'));
    CHECK(loia::Hash<char16_t>{}(u'a') != loia::Hash<char16_t>{}(u'b'));
    CHECK(loia::Hash<char32_t>{}(U'a') != loia::Hash<char32_t>{}(U'b'));
    CHECK(loia::Hash<wchar_t>{}(L'a') != loia::Hash<wchar_t>{}(L'b'));
    CHECK(loia::Hash<loia::i64>{}(-1) != loia::Hash<loia::i64>{}(1));
    CHECK(loia::Hash<PlainColor>{}(kRed) != loia::Hash<PlainColor>{}(kBlue));
    CHECK(loia::Hash<ScopedKind>{}(ScopedKind::Alpha) != loia::Hash<ScopedKind>{}(ScopedKind::Gamma));

    // Pointers (including const void * and const T *).
    int x = 1;
    int y = 2;
    const void *px = &x;
    const void *py = &y;
    CHECK(loia::Hash<const void *>{}(px) != loia::Hash<const void *>{}(py));
    CHECK(loia::Hash<int *>{}(nullptr) == loia::Hash<loia::nullptr_t>{}(nullptr));

    // Floats: -0.0 == +0.0, canonical NaN.
    CHECK(loia::Hash<loia::f32>{}(-0.0f) == loia::Hash<loia::f32>{}(0.0f));
    CHECK(loia::Hash<loia::f64>{}(-0.0) == loia::Hash<loia::f64>{}(0.0));
    const loia::f32 nan32_a = loia::bit_cast<loia::f32>(0x7fc00001U);
    const loia::f32 nan32_b = loia::bit_cast<loia::f32>(0xffc01234U);
    CHECK(loia::Hash<loia::f32>{}(nan32_a) == loia::Hash<loia::f32>{}(nan32_b));
    const loia::f64 nan64_a = loia::bit_cast<loia::f64>(0x7ff8000000000001ULL);
    const loia::f64 nan64_b = loia::bit_cast<loia::f64>(0xfff8123456789abcULL);
    CHECK(loia::Hash<loia::f64>{}(nan64_a) == loia::Hash<loia::f64>{}(nan64_b));
    CHECK(loia::Hash<loia::f64>{}(1.0) != loia::Hash<loia::f64>{}(2.0));

    // Strings (loia + std duck-typed).
    const loia::String ls("engrave");
    const loia::StrView lsv("engrave");
    const std::string ss("engrave");
    const std::string_view ssv("engrave");
    const loia::u64 h = loia::Hash<loia::String>{}(ls);
    CHECK(h == loia::Hash<loia::StrView>{}(lsv));
    CHECK(h == loia::Hash<std::string>{}(ss));
    CHECK(h == loia::Hash<std::string_view>{}(ssv));
    CHECK(h == loia::TransparentStrHash{}("engrave"));
    CHECK(loia::TransparentStrHash{}(static_cast<const char *>(nullptr)) == loia::TransparentStrHash{}(""));

    // Pair & Tuple.
    const loia::Pair<int, int> p12{1, 2};
    const loia::Pair<int, int> p21{2, 1};
    CHECK((loia::Hash<loia::Pair<int, int>>{}(p12)) != (loia::Hash<loia::Pair<int, int>>{}(p21)));
    const loia::Pair<loia::String, int> ps{loia::String("k"), 9};
    CHECK((loia::Hash<loia::Pair<loia::String, int>>{}(ps)) !=
          (loia::Hash<loia::Pair<loia::String, int>>{}(loia::Pair{loia::String("k"), 10})));

    const auto t0 = loia::Tuple<>{};
    CHECK(loia::Hash<loia::Tuple<>>{}(t0) == loia::hash_u64(0));
    const auto t1 = loia::make_tuple(1, loia::String("abc"), 3.5);
    const auto t2 = loia::make_tuple(1, loia::String("abd"), 3.5);
    CHECK(loia::Hash<decltype(t1)>{}(t1) != loia::Hash<decltype(t2)>{}(t2));
}

TEST("HashMapTest/EmptyAndBasicOperations") {
    loia::HashMap<int, int> m;
    CHECK(m.empty());
    CHECK(m.size() == 0U);
    CHECK(m.bucket_count() == 0U);
    CHECK_NEAR(m.load_factor(), 0.0f, 1e-5f);
    CHECK(m.begin() == m.end());
    CHECK(m.cbegin() == m.cend());
    CHECK(m.find(42) == m.end());
    CHECK(!m.contains(42));
    CHECK(m.count(42) == 0U);
    CHECK(!m.get(42).has_value());
    CHECK(m.erase(42) == 0U);
    m.clear();
    m.rehash(0);
    CHECK(m.bucket_count() == 0U);

    auto [it1, ok1] = m.insert({1, 10});
    CHECK(ok1);
    CHECK(it1->first == 1);
    CHECK(it1->second == 10);
    CHECK(m.size() == 1U);
    CHECK(!m.empty());

    auto [it1_dup, ok1_dup] = m.insert({1, 99});
    CHECK(!ok1_dup);
    CHECK(it1_dup->second == 10);

    // Hinted insert (matching MuseScore score.cpp:158 pattern).
    auto it2 = m.insert(m.begin(), {2, 20});
    CHECK(it2->first == 2);
    CHECK(it2->second == 20);
    CHECK(m.size() == 2U);

    // operator[], at, get (mutable and const).
    m[3] = 30;
    CHECK(m.at(3) == 30);
    m.at(3) = 33;
    auto g = m.get(3);
    REQUIRE(g.has_value());
    *g = 35;
    CHECK(m.at(3) == 35);

    const auto &cm = m;
    CHECK(cm.at(3) == 35);
    CHECK(cm.get(3).has_value());
    CHECK(*cm.get(3) == 35);
    CHECK(!cm.get(999).has_value());
    CHECK((m.find(3) != cm.cend()));
    CHECK(std::distance(cm.cbegin(), cm.cend()) == 3);

    // Structured bindings & values() dense access.
    int key_sum = 0;
    int val_sum = 0;
    for (auto &[k, v] : m) {
        key_sum += k;
        val_sum += v;
    }
    CHECK(key_sum == 6);
    CHECK(val_sum == 65);
    CHECK(m.values().size() == 3U);

    // Range ctor, fixed-array ctor, from_span, and std::pair range interop.
    const loia::Pair<int, int> arr[] = {{10, 100}, {20, 200}, {10, 999}};
    loia::HashMap<int, int> from_arr(arr);
    CHECK(from_arr.size() == 2U);
    CHECK(from_arr.at(10) == 100);
    CHECK(from_arr.at(20) == 200);

    auto from_sp = loia::HashMap<int, int>::from_span(arr);
    CHECK(from_sp == from_arr);

    std::unordered_map<int, int> std_m = {{5, 50}, {6, 60}, {7, 70}};
    loia::HashMap<int, int> from_std(std_m.begin(), std_m.end());
    CHECK(from_std.size() == 3U);
    CHECK(from_std.at(5) == 50);
    CHECK(from_std.at(6) == 60);
    CHECK(from_std.at(7) == 70);
}

TEST("HashMapTest/TransparentStringLookupZeroAllocations", loia::test::Serial) {
    CountingStrKey::constructions = 0;
    loia::HashMap<CountingStrKey, int> m;
    m.try_emplace(CountingStrKey("alpha"), 1);
    m.try_emplace(CountingStrKey("beta"), 2);
    m.try_emplace(CountingStrKey("gamma_long_heap_string_over_sso_limit"), 3);
    const int after_insert = CountingStrKey::constructions;

    // Lookups via StrView, const char *, std::string_view, std::string MUST construct zero keys.
    CHECK(m.contains(loia::StrView("alpha")));
    CHECK(m.contains("beta"));
    CHECK(m.contains(std::string_view("gamma_long_heap_string_over_sso_limit")));
    CHECK(m.contains(std::string("alpha")));
    CHECK(!m.contains(loia::StrView("missing")));
    CHECK(m.find(loia::StrView("beta"))->second == 2);
    CHECK(m.count("gamma_long_heap_string_over_sso_limit") == 1U);
    CHECK(m.at(loia::StrView("alpha")) == 1);
    CHECK(*m.get(std::string_view("beta")) == 2);

    // Existing-key try_emplace / insert_or_assign / operator[] construct zero keys.
    CHECK(!m.try_emplace(loia::StrView("alpha"), 99).second);
    CHECK(m.at("alpha") == 1);
    CHECK(!m.insert_or_assign(loia::StrView("beta"), 22).second);
    CHECK(m.at("beta") == 22);
    CHECK(m[loia::StrView("alpha")] == 1);

    // Transparent erase constructs zero keys.
    CHECK(m.erase(loia::StrView("beta")) == 1U);
    CHECK(m.erase("missing") == 0U);
    CHECK(CountingStrKey::constructions == after_insert);

    // Inserting a NEW key via StrView constructs exactly 1 key.
    CHECK(m.try_emplace(loia::StrView("delta"), 4).second);
    CHECK(CountingStrKey::constructions == after_insert + 1);
    CHECK(m.at("delta") == 4);

    // Also verify loia::String key with StrView / std::string_view / const char *.
    loia::HashMap<loia::String, int> sm;
    sm.try_emplace(loia::StrView("one"), 1);
    sm.insert_or_assign("two", 2);
    sm[loia::StrView("three")] = 3;
    CHECK(sm.at(std::string_view("one")) == 1);
    CHECK(sm.at(std::string("two")) == 2);
    CHECK(sm.at("three") == 3);
    CHECK(sm.erase(loia::StrView("two")) == 1U);
    CHECK(!sm.contains("two"));
}

TEST("HashMapTest/AdversarialCollisionsAndCustomHashers") {
    // Adversarial constant hash WITH is_avalanching.
    loia::HashMap<int, int, ConstHash> cm;
    for (int i = 0; i < 300; ++i) {
        CHECK(cm.emplace(i, i * 3).second);
    }
    CHECK(cm.size() == 300U);
    for (int i = 0; i < 300; ++i) {
        CHECK(cm.at(i) == i * 3);
    }
    for (int i = 0; i < 300; i += 2) {
        CHECK(cm.erase(i) == 1U);
    }
    CHECK(cm.size() == 150U);
    for (int i = 0; i < 300; ++i) {
        if (i % 2 == 0) {
            CHECK(!cm.contains(i));
        } else {
            CHECK(cm.at(i) == i * 3);
        }
    }

    // Non-avalanching identity hash (automatically mixed through hash_u64).
    loia::HashMap<int, int, NonAvalanchingIdentityHash> idm;
    for (int i = 0; i < 500; ++i) {
        idm[i * 4096] = i; // powers of two would cluster terribly without mixing
    }
    for (int i = 0; i < 500; ++i) {
        CHECK(idm.at(i * 4096) == i);
    }

    // Non-avalanching constant hash (still 100% colliding after mixing).
    loia::HashMap<int, int, NonAvalanchingConstHash> ncm;
    for (int i = 0; i < 150; ++i) {
        ncm.insert_or_assign(i, i + 1);
    }
    for (int i = 0; i < 150; ++i) {
        CHECK(ncm.at(i) == i + 1);
    }

    // Stateless lambda custom hasher (default-constructed, matching write470_spanners.cpp).
    auto lambda_hash = [](int v) noexcept { return loia::hash_u64(static_cast<loia::u64>(v) ^ 0x99ULL); };
    loia::HashMap<int, int, decltype(lambda_hash)> lm;
    lm.emplace(1, 11);
    lm.emplace(2, 22);
    CHECK(lm.at(1) == 11);
    CHECK(lm.at(2) == 22);

    // Public inheritance (matching ElementMap).
    DerivedHashMap dm;
    dm.emplace(7, loia::String("seven"));
    CHECK(dm.at(7) == "seven");
}

TEST("HashMapTest/MoveOnlyTryEmplaceLifecycleAndEraseVariants", loia::test::Serial) {
    // Move-only Box<int> values; try_emplace MUST NOT move from value if key exists.
    loia::HashMap<loia::String, loia::Box<int>> bm;
    auto b1 = loia::make_box<int>(100);
    auto [it1, ins1] = bm.try_emplace("k1", loia::move(b1));
    CHECK(ins1);
    CHECK(*it1->second == 100);

    auto b2 = loia::make_box<int>(200);
    auto [it2, ins2] = bm.try_emplace("k1", loia::move(b2));
    CHECK(!ins2);
    CHECK(*it2->second == 100);
    // b2 was NOT moved from because key existed!
    CHECK(*b2 == 200);

    bm.insert_or_assign("k1", loia::move(b2));
    CHECK(*bm.at("k1") == 200);

    for (int i = 0; i < 100; ++i) {
        loia::String k("key_");
        k.push_back(static_cast<char>('a' + (i % 26)));
        k.push_back(static_cast<char>('0' + (i / 26)));
        bm.try_emplace(loia::move(k), loia::make_box<int>(i));
    }
    CHECK(bm.size() == 101U);

    // Destructor & copy/move lifecycle verification.
    TrackedObj::reset();
    {
        loia::HashMap<int, TrackedObj> tm;
        for (int i = 0; i < 64; ++i) {
            tm.try_emplace(i, i, loia::StrView("long_tag_string_past_sso_boundary_0123456789"));
        }
        CHECK(TrackedObj::live == 64);

        loia::HashMap<int, TrackedObj> copy_tm(tm);
        CHECK(TrackedObj::live == 128);
        CHECK(TrackedObj::copies == 64);
        CHECK(copy_tm == tm);

        const int moves_before = TrackedObj::moves;
        loia::HashMap<int, TrackedObj> move_tm(loia::move(copy_tm));
        CHECK(copy_tm.empty());
        CHECK(TrackedObj::live == 128);
        CHECK(TrackedObj::moves == moves_before);

        // Erase by iterator while iterating.
        for (auto it = move_tm.begin(); it != move_tm.end();) {
            if (it->first % 3 == 0) {
                it = move_tm.erase(it);
            } else {
                ++it;
            }
        }
        CHECK(move_tm.size() == 42U);

        // Erase by const_iterator range (middle slice).
        const loia::usize before_range = move_tm.size();
        auto r_first = move_tm.cbegin() + 5;
        auto r_last = move_tm.cbegin() + 15;
        auto r_ret = move_tm.erase(r_first, r_last);
        CHECK(move_tm.size() == before_range - 10);
        CHECK(r_ret == move_tm.begin() + 5);

        // erase_if.
        const loia::usize removed = tm.erase_if([](const auto &kv) { return kv.first >= 32; });
        CHECK(removed == 32U);
        CHECK(tm.size() == 32U);

        tm.clear();
        CHECK(tm.size() == 0U);
        CHECK(TrackedObj::live == static_cast<int>(move_tm.size()));
    }
    CHECK(TrackedObj::live == 0);
}

TEST("HashMapTest/AliasingAndSelfContainedAssignment") {
    // Aliasing insert_or_assign across repeated rehashes (int values & heap String values).
    loia::HashMap<int, int> im;
    im.emplace(0, 777);
    for (int i = 1; i <= 500; ++i) {
        im.insert_or_assign(i, im.at(0));
    }
    CHECK(im.size() == 501U);
    for (int i = 0; i <= 500; ++i) {
        CHECK(im.at(i) == 777);
    }

    loia::HashMap<loia::String, loia::String> sm;
    sm.emplace(loia::String("seed_key_long_heap_allocated_0123456789"), loia::String("seed_value_long_heap_allocated_0123456789"));
    for (int i = 0; i < 300; ++i) {
        loia::String k("k_long_heap_allocated_prefix_");
        k.push_back(static_cast<char>('0' + (i / 100)));
        k.push_back(static_cast<char>('0' + ((i / 10) % 10)));
        k.push_back(static_cast<char>('0' + (i % 10)));
        const loia::String &aliased_val = sm.at("seed_key_long_heap_allocated_0123456789");
        sm.insert_or_assign(loia::move(k), aliased_val);
    }
    CHECK(sm.size() == 301U);
    CHECK(sm.at("k_long_heap_allocated_prefix_299") == "seed_value_long_heap_allocated_0123456789");

    // Aliasing StrView key & value pointing into existing map storage across rehash.
    loia::HashMap<loia::String, loia::String> svm;
    svm.emplace(loia::String("base"), loia::String("abcdefghijklmnopqrstuvwxyz0123456789"));
    for (loia::usize len = 1; len <= 36; ++len) {
        const loia::StrView key_slice = svm.at("base").view().substr(0, len);
        const loia::StrView val_slice = svm.at("base").view();
        svm.insert_or_assign(key_slice, val_slice);
    }
    CHECK(svm.size() == 37U);
    CHECK(svm.at("abcdef") == "abcdefghijklmnopqrstuvwxyz0123456789");

    // Self-contained copy & move assignment (child lives inside parent map).
    {
        loia::HashMap<int, loia::String> a;
        a.emplace(1, loia::String("one"));
        a.emplace(2, loia::String("two"));
        const auto &a_ref = a;
        a = a_ref; // self copy assignment
        CHECK(a.size() == 2U);
        CHECK(a.at(1) == "one");
    }
    {
        auto root = loia::make_box<RecursiveDenseNode>();
        root->label = 1;
        auto child = loia::make_box<RecursiveDenseNode>();
        child->label = 2;
        auto grand = loia::make_box<RecursiveDenseNode>();
        grand->label = 3;
        child->children.emplace(30, loia::move(grand));
        root->children.emplace(20, loia::move(child));
        // Move-assign child's map into root's map while child lives inside root->children!
        root->children = loia::move(root->children.at(20)->children);
        CHECK(root->children.size() == 1U);
        CHECK(root->children.contains(30));
        CHECK(root->children.at(30)->label == 3);
    }

    // Order-independent equality.
    loia::HashMap<int, int> fwd;
    loia::HashMap<int, int> rev;
    for (int i = 0; i < 100; ++i) fwd.emplace(i, i * 7);
    for (int i = 99; i >= 0; --i) rev.emplace(i, i * 7);
    CHECK(fwd == rev);
    rev.at(50) = -1;
    CHECK(fwd != rev);
}

TEST("HashSetTest/BasicTransparentAndErase") {
    loia::HashSet<loia::String> s;
    CHECK(s.empty());
    CHECK(s.insert("alpha").second);
    CHECK(!s.insert(loia::StrView("alpha")).second);
    CHECK(s.emplace("beta_long_string_past_sso_limit").second);
    CHECK(s.contains(std::string_view("beta_long_string_past_sso_limit")));
    CHECK(s.count("alpha") == 1U);
    CHECK(s.values().size() == 2U);

    const loia::String arr[] = {loia::String("beta_long_string_past_sso_limit"), loia::String("alpha")};
    loia::HashSet<loia::String> s2(arr);
    CHECK(s == s2);
    CHECK(std::distance(s.cbegin(), s.cend()) == 2);

    auto it = s.insert(s.cbegin(), loia::String("gamma"));
    CHECK(*it == "gamma");
    CHECK(s.erase(loia::StrView("alpha")) == 1U);
    CHECK(s.erase_if([](const loia::String &k) { return k == "gamma"; }) == 1U);
    CHECK(s.size() == 1U);
    CHECK(s.contains("beta_long_string_past_sso_limit"));
}

TEST("HashMapTest/RandomizedDifferentialFuzz20k") {
    loia::Xoshiro256 rng(0x5eed123456789abcULL);
    loia::HashMap<int, int> got;
    std::unordered_map<int, int> ref;
    loia::HashSet<int> got_set;
    std::unordered_set<int> ref_set;

    constexpr int kKeyRange = 400;
    for (int step = 0; step < 20000; ++step) {
        const int op = static_cast<int>(rng.uniform_u64(10));
        const int k = static_cast<int>(rng.uniform_u64(kKeyRange));
        const int v = static_cast<int>(rng.next_u64() & 0xffffU);

        if (op < 3) {
            auto [it_g, ok_g] = got.try_emplace(k, v);
            auto [it_r, ok_r] = ref.try_emplace(k, v);
            REQUIRE(ok_g == ok_r);
            REQUIRE(it_g->second == it_r->second);
            REQUIRE(got_set.insert(k).second == ref_set.insert(k).second);
        } else if (op < 5) {
            auto [it_g, ok_g] = got.insert_or_assign(k, v);
            auto [it_r, ok_r] = ref.insert_or_assign(k, v);
            REQUIRE(ok_g == ok_r);
            REQUIRE(it_g->second == it_r->second);
        } else if (op == 5) {
            got[k] = v;
            ref[k] = v;
        } else if (op < 8) {
            REQUIRE(got.erase(k) == ref.erase(k));
            REQUIRE(got_set.erase(k) == ref_set.erase(k));
        } else if (op == 8) {
            auto it_g = got.find(k);
            auto it_r = ref.find(k);
            REQUIRE((it_g == got.end()) == (it_r == ref.end()));
            if (it_g != got.end()) {
                REQUIRE(it_g->second == it_r->second);
            }
            REQUIRE(got_set.contains(k) == ref_set.contains(k));
        } else {
            if (step % 2000 == 0) {
                got.rehash(static_cast<loia::usize>(rng.uniform_u64(64)));
            } else if (step % 3500 == 0) {
                got.clear();
                ref.clear();
                got_set.clear();
                ref_set.clear();
            } else if (!got.empty()) {
                const int target_k = got.begin()->first;
                got.erase(got.begin());
                ref.erase(target_k);
            }
        }
        REQUIRE(got.size() == ref.size());
        REQUIRE(got_set.size() == ref_set.size());
    }

    REQUIRE(got.size() == ref.size());
    for (const auto &[k, v] : ref) {
        REQUIRE(got.contains(k));
        REQUIRE(got.at(k) == v);
    }
    for (const auto &k : ref_set) {
        REQUIRE(got_set.contains(k));
    }
}

TEST("SegmentedHashMapTest/PointerAndReferenceStabilityAcross10kOps") {
    loia::SegmentedHashMap<int, loia::String> m;
    std::unordered_map<int, const loia::String *> val_ptrs;
    std::unordered_map<int, const loia::Pair<int, loia::String> *> entry_ptrs;

    // Insert 12,000 entries across ~188 segments and many bucket rehashes.
    for (int i = 0; i < 12000; ++i) {
        loia::String val("value_payload_");
        val.push_back(static_cast<char>('a' + (i % 26)));
        val.push_back(static_cast<char>('0' + ((i / 26) % 10)));
        auto [it, inserted] = m.emplace(i, loia::move(val));
        REQUIRE(inserted);
        val_ptrs[i] = &it->second;
        entry_ptrs[i] = &(*it);
    }
    CHECK(m.size() == 12000U);

    // Erase half of them (all even keys) — surviving odd keys MUST NOT MOVE.
    for (int i = 0; i < 12000; i += 2) {
        REQUIRE(m.erase(i) == 1U);
        val_ptrs.erase(i);
        entry_ptrs.erase(i);
    }
    CHECK(m.size() == 6000U);

    // Insert 6,000 more entries (reusing freelist slots AND allocating new segments).
    for (int i = 20000; i < 26000; ++i) {
        auto [it, inserted] = m.try_emplace(i, "new_entry_after_erase");
        REQUIRE(inserted);
        val_ptrs[i] = &it->second;
        entry_ptrs[i] = &(*it);
    }
    CHECK(m.size() == 12000U);

    // Verify EVERY surviving pointer & entry address is identical!
    for (const auto &[k, expected_ptr] : val_ptrs) {
        auto it = m.find(k);
        REQUIRE(it != m.end());
        CHECK(&it->second == expected_ptr, "Value address moved for key={}", k);
        CHECK(&(*it) == entry_ptrs.at(k), "Entry address moved for key={}", k);
    }
}

TEST("SegmentedHashMapTest/SparseSegmentIterationNonMovableCopyMoveAndClear", loia::test::Serial) {
    // Non-movable values constructed directly in place inside segments.
    loia::SegmentedHashMap<int, NonMovableVal> nm;
    for (int i = 0; i < 200; ++i) {
        auto [it, ok] = nm.try_emplace(i, i, i * 10);
        REQUIRE(ok);
        CHECK(it->second.a == i);
        CHECK(it->second.b == i * 10);
    }
    CHECK(nm.size() == 200U);

    // Sparse segment traversal: create 5 segments (320 entries), empty segments 0, 2, 4 completely,
    // leave 2 entries in segment 1 and 1 entry in segment 3.
    loia::SegmentedHashMap<int, int> sparse;
    for (int i = 0; i < 320; ++i) {
        sparse.emplace(i, i * 2);
    }
    for (int i = 0; i < 320; ++i) {
        if (i != 70 && i != 127 && i != 200) {
            REQUIRE(sparse.erase(i) == 1U);
        }
    }
    CHECK(sparse.size() == 3U);
    CHECK(std::distance(sparse.cbegin(), sparse.cend()) == 3);

    int seen_count = 0;
    int seen_sum = 0;
    for (auto it = sparse.begin(); it != sparse.end(); ++it) {
        CHECK((it != sparse.cend()));
        seen_sum += it->first;
        ++seen_count;
    }
    CHECK(seen_count == 3);
    CHECK(seen_sum == 70 + 127 + 200);

    // Postfix increment & erase(it) advancing through sparse segments.
    auto it = sparse.begin();
    auto old_it = it++;
    CHECK(old_it != it);
    sparse.erase(sparse.cbegin(), sparse.cend());
    CHECK(sparse.empty());
    CHECK(sparse.begin() == sparse.end());

    // Move-only Box<int> + lifecycle tracking + copy/move/clear/reuse.
    TrackedObj::reset();
    {
        loia::SegmentedHashMap<loia::String, TrackedObj> sm;
        for (int i = 0; i < 150; ++i) {
            loia::String k("seg_key_");
            k.push_back(static_cast<char>('0' + (i / 100)));
            k.push_back(static_cast<char>('0' + ((i / 10) % 10)));
            k.push_back(static_cast<char>('0' + (i % 10)));
            sm.try_emplace(loia::move(k), i, loia::StrView("tracked_payload_past_sso_limit"));
        }
        CHECK(TrackedObj::live == 150);

        // Transparent lookup.
        CHECK(sm.contains(loia::StrView("seg_key_042")));
        CHECK(sm.at("seg_key_042").id == 42);

        // Copy & order-independent equality.
        loia::SegmentedHashMap<loia::String, TrackedObj> copy_sm(sm);
        CHECK(copy_sm == sm);
        CHECK(TrackedObj::live == 300);

        // Copy assignment & self-assignment.
        const auto &copy_ref = copy_sm;
        copy_sm = copy_ref;
        CHECK(copy_sm.size() == 150U);

        // Clear & reuse.
        sm.clear();
        CHECK(sm.empty());
        CHECK(sm.begin() == sm.end());
        CHECK(TrackedObj::live == 150);

        sm.try_emplace(loia::StrView("reused"), 999, loia::StrView("fresh"));
        CHECK(sm.size() == 1U);
        CHECK(sm.at("reused").id == 999);

        // Move constructor & move assignment.
        loia::SegmentedHashMap<loia::String, TrackedObj> moved(loia::move(sm));
        CHECK(sm.empty());
        CHECK(moved.size() == 1U);
        CHECK(moved.at("reused").id == 999);
    }
    CHECK(TrackedObj::live == 0);

    // Self-contained move assignment on SegmentedHashMap.
    {
        auto root = loia::make_box<RecursiveSegmentedNode>();
        root->label = 1;
        auto child = loia::make_box<RecursiveSegmentedNode>();
        child->label = 2;
        auto grand = loia::make_box<RecursiveSegmentedNode>();
        grand->label = 3;
        child->children.emplace(30, loia::move(grand));
        root->children.emplace(20, loia::move(child));
        root->children = loia::move(root->children.at(20)->children);
        CHECK(root->children.size() == 1U);
        CHECK(root->children.at(30)->label == 3);
    }
}

TEST("SegmentedHashSetTest/PointerStabilityTransparentAndErase") {
    loia::SegmentedHashSet<loia::String> s;
    std::unordered_map<std::string, const loia::String *> ptrs;

    for (int i = 0; i < 500; ++i) {
        std::string key = "seg_set_key_" + std::to_string(i);
        auto [it, ok] = s.emplace(loia::StrView(key));
        REQUIRE(ok);
        ptrs[key] = &(*it);
    }
    CHECK(s.size() == 500U);

    // Erase evens via erase_if.
    const loia::usize erased = s.erase_if([](const loia::String &k) {
        const char last = k.back();
        return (last - '0') % 2 == 0;
    });
    CHECK(erased == 250U);

    for (int i = 1; i < 500; i += 2) {
        std::string key = "seg_set_key_" + std::to_string(i);
        auto it = s.find(std::string_view(key));
        REQUIRE(it != s.end());
        CHECK(&(*it) == ptrs.at(key));
    }

    loia::SegmentedHashSet<loia::String> s_copy(s);
    CHECK(s == s_copy);
    CHECK(std::distance(s.cbegin(), s.cend()) == 250);
}

TEST("SegmentedHashMapTest/RandomizedDifferentialFuzz20kWithStability") {
    loia::Xoshiro256 rng(0x9876543210fedcbaULL);
    loia::SegmentedHashMap<int, int> got;
    std::unordered_map<int, int> ref;
    std::unordered_map<int, const int *> ptrs;
    loia::SegmentedHashSet<int> got_set;
    std::unordered_set<int> ref_set;

    constexpr int kKeyRange = 500;
    for (int step = 0; step < 20000; ++step) {
        const int op = static_cast<int>(rng.uniform_u64(10));
        const int k = static_cast<int>(rng.uniform_u64(kKeyRange));
        const int v = static_cast<int>(rng.next_u64() & 0xffffU);

        if (op < 3) {
            auto [it_g, ok_g] = got.try_emplace(k, v);
            auto [it_r, ok_r] = ref.try_emplace(k, v);
            REQUIRE(ok_g == ok_r);
            REQUIRE(it_g->second == it_r->second);
            if (ok_g) {
                ptrs[k] = &it_g->second;
            } else {
                REQUIRE(&it_g->second == ptrs.at(k));
            }
            REQUIRE(got_set.insert(k).second == ref_set.insert(k).second);
        } else if (op < 5) {
            auto [it_g, ok_g] = got.insert_or_assign(k, v);
            auto [it_r, ok_r] = ref.insert_or_assign(k, v);
            REQUIRE(ok_g == ok_r);
            REQUIRE(it_g->second == it_r->second);
            if (ok_g) {
                ptrs[k] = &it_g->second;
            } else {
                REQUIRE(&it_g->second == ptrs.at(k));
            }
        } else if (op == 5) {
            const bool existed = ref.contains(k);
            got[k] = v;
            ref[k] = v;
            if (!existed) {
                ptrs[k] = &got.at(k);
            } else {
                REQUIRE(&got.at(k) == ptrs.at(k));
            }
        } else if (op < 8) {
            REQUIRE(got.erase(k) == ref.erase(k));
            ptrs.erase(k);
            REQUIRE(got_set.erase(k) == ref_set.erase(k));
        } else if (op == 8) {
            auto it_g = got.find(k);
            auto it_r = ref.find(k);
            REQUIRE((it_g == got.end()) == (it_r == ref.end()));
            if (it_g != got.end()) {
                REQUIRE(it_g->second == it_r->second);
                REQUIRE(&it_g->second == ptrs.at(k));
            }
            REQUIRE(got_set.contains(k) == ref_set.contains(k));
        } else {
            if (step % 2500 == 0) {
                got.rehash(static_cast<loia::usize>(rng.uniform_u64(128)));
            } else if (step % 4000 == 0) {
                got.clear();
                ref.clear();
                ptrs.clear();
                got_set.clear();
                ref_set.clear();
            } else if (!got.empty()) {
                const int target_k = got.begin()->first;
                got.erase(got.begin());
                ref.erase(target_k);
                ptrs.erase(target_k);
            }
        }
        REQUIRE(got.size() == ref.size());
        REQUIRE(got_set.size() == ref_set.size());
    }

    REQUIRE(got.size() == ref.size());
    for (const auto &[k, v] : ref) {
        REQUIRE(got.contains(k));
        REQUIRE(got.at(k) == v);
        REQUIRE(&got.at(k) == ptrs.at(k));
    }
    for (const auto &k : ref_set) {
        REQUIRE(got_set.contains(k));
    }
}

TEST("HashMapTest/NanLoadFactorAndBareSubscript") {
    // Bare operator[] without using return value must not warn under -Werror.
    loia::HashMap<int, int> m;
    m[42];
    CHECK(m.contains(42));
    CHECK(m.at(42) == 0);

    loia::SegmentedHashMap<int, int> sm;
    sm[42];
    CHECK(sm.contains(42));
    CHECK(sm.at(42) == 0);

    // Stateless lambda hasher move-assignment compiles and is noexcept.
    auto lambda_hash = [](int v) noexcept { return loia::hash_u64(static_cast<loia::u64>(v) ^ 0x55ULL); };
    using LambdaMap = loia::HashMap<int, int, decltype(lambda_hash)>;
    static_assert(loia::is_nothrow_move_constructible_v<LambdaMap>);
    static_assert(loia::is_nothrow_move_assignable_v<LambdaMap>);
    LambdaMap lm1;
    LambdaMap lm2;
    lm1.emplace(1, 10);
    lm2 = loia::move(lm1);
    CHECK(lm2.at(1) == 10);

    // NaN and out-of-range load factors must never invoke float-to-int UB.
    const loia::f32 nan_f = loia::quiet_nan<loia::f32>();
    const loia::f32 inf_f = loia::infinity<loia::f32>();
    m.max_load_factor(nan_f);
    CHECK_NEAR(m.max_load_factor(), 0.8f, 1e-5f);
    m.max_load_factor(-nan_f);
    CHECK_NEAR(m.max_load_factor(), 0.8f, 1e-5f);
    m.max_load_factor(-inf_f);
    CHECK_NEAR(m.max_load_factor(), 0.05f, 1e-5f);
    m.max_load_factor(inf_f);
    CHECK_NEAR(m.max_load_factor(), 0.95f, 1e-5f);
    m.max_load_factor(nan_f);
    CHECK_NEAR(m.max_load_factor(), 0.8f, 1e-5f);
    for (int i = 0; i < 64; ++i) {
        m.insert_or_assign(i, i * 2);
    }
    CHECK(m.size() == 64U);
    CHECK(m.at(63) == 126);

    sm.max_load_factor(nan_f);
    CHECK_NEAR(sm.max_load_factor(), 0.8f, 1e-5f);
    sm.max_load_factor(-1.0f);
    CHECK_NEAR(sm.max_load_factor(), 0.05f, 1e-5f);
    sm.max_load_factor(2.0f);
    CHECK_NEAR(sm.max_load_factor(), 0.95f, 1e-5f);
    sm.max_load_factor(nan_f);
    CHECK_NEAR(sm.max_load_factor(), 0.8f, 1e-5f);
    for (int i = 0; i < 64; ++i) {
        sm.insert_or_assign(i, i * 3);
    }
    CHECK(sm.size() == 64U);
    CHECK(sm.at(63) == 189);

    loia::HashMap<int, int> empty_m;
    empty_m.max_load_factor(nan_f);
    CHECK_NEAR(empty_m.max_load_factor(), 0.8f, 1e-5f);
    empty_m.emplace(1, 2);
    CHECK(empty_m.at(1) == 2);
}

namespace {

struct ThrowingHash {
    [[nodiscard]] loia::u64 operator()(int x) const { return loia::hash_u64(static_cast<loia::u64>(x)); }
};

struct ThrowingU64Proxy {
    loia::u64 value = 0;

    operator loia::u64() const { return value; }
};

struct ThrowingU64ConvertHash {
    [[nodiscard]] ThrowingU64Proxy operator()(int x) const noexcept { return {loia::hash_u64(static_cast<loia::u64>(x))}; }
};

struct ExplicitThrowingU64Proxy {
    loia::u64 value = 0;

    operator int() const noexcept { return static_cast<int>(value); }

    explicit operator loia::u64() const { return value; }
};

struct ExplicitThrowingU64Hash {
    [[nodiscard]] ExplicitThrowingU64Proxy operator()(int x) const noexcept { return {loia::hash_u64(static_cast<loia::u64>(x))}; }
};

struct ThrowingKeyEq {
    [[nodiscard]] bool operator()(int a, int b) const { return a == b; }
};

static_assert(!loia::NothrowHasher<const ThrowingHash, const int &>);
static_assert(!loia::NothrowHasher<const ThrowingU64ConvertHash, const int &>);
static_assert(!loia::NothrowHasher<const ExplicitThrowingU64Hash, const int &>);
static_assert(!loia::NothrowBinaryPredicate<const ThrowingKeyEq, const int &>);

static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().find(1)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().contains(1)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().count(1)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().at(1)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().get(1)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().reserve(16)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().rehash(16)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().max_load_factor(0.75f)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().erase(1)));
static_assert(noexcept(loia::declval<loia::HashMap<int, int> &>().insert(loia::Pair<int, int>{1, 2})));
static_assert(noexcept(loia::declval<loia::SegmentedHashMap<int, int> &>().find(1)));
static_assert(noexcept(loia::declval<loia::SegmentedHashMap<int, int> &>().reserve(16)));
static_assert(noexcept(loia::declval<loia::SegmentedHashMap<int, int> &>().rehash(16)));
static_assert(noexcept(loia::declval<loia::SegmentedHashMap<int, int> &>().erase(1)));
static_assert(noexcept(loia::declval<loia::HashSet<int> &>().insert(1)));
static_assert(noexcept(loia::declval<loia::SegmentedHashSet<int> &>().insert(1)));

#if defined(__cpp_exceptions)
struct SeededThrowingSwapHash {
    loia::u64 seed = 0;

    [[nodiscard]] loia::u64 operator()(int x) const noexcept { return loia::hash_u64(static_cast<loia::u64>(x) ^ seed); }

    friend void swap(SeededThrowingSwapHash &a, SeededThrowingSwapHash &b) { loia::swap(a.seed, b.seed); }
};

struct ThrowingSwapKeyEq {
    int tag = 0;

    [[nodiscard]] bool operator()(int a, int b) const noexcept { return a == b; }

    friend void swap(ThrowingSwapKeyEq &, ThrowingSwapKeyEq &) { throw 31; }
};

TEST("HashMapTest/ThrowingKeyEqSwapRestoresHasherAndPreservesLookups") {
    {
        loia::HashSet<int, SeededThrowingSwapHash, ThrowingSwapKeyEq> a(0, SeededThrowingSwapHash{0x1111ULL}, ThrowingSwapKeyEq{1});
        loia::HashSet<int, SeededThrowingSwapHash, ThrowingSwapKeyEq> b(0, SeededThrowingSwapHash{0x9999ULL}, ThrowingSwapKeyEq{2});
        for (int i = 0; i < 32; ++i) {
            a.insert(i);
            b.insert(i + 100);
        }
        CHECK_THROWS(a.swap(b), int);
        CHECK(a.hash_function().seed == 0x1111ULL);
        CHECK(b.hash_function().seed == 0x9999ULL);
        for (int i = 0; i < 32; ++i) {
            CHECK(a.contains(i));
            CHECK(!a.contains(i + 100));
            CHECK(b.contains(i + 100));
            CHECK(!b.contains(i));
        }
    }
    {
        loia::SegmentedHashSet<int, SeededThrowingSwapHash, ThrowingSwapKeyEq> a(0, SeededThrowingSwapHash{0x2222ULL},
                                                                                 ThrowingSwapKeyEq{1});
        loia::SegmentedHashSet<int, SeededThrowingSwapHash, ThrowingSwapKeyEq> b(0, SeededThrowingSwapHash{0x8888ULL},
                                                                                 ThrowingSwapKeyEq{2});
        for (int i = 0; i < 32; ++i) {
            a.insert(i);
            b.insert(i + 100);
        }
        CHECK_THROWS(a.swap(b), int);
        CHECK(a.hash_function().seed == 0x2222ULL);
        CHECK(b.hash_function().seed == 0x8888ULL);
        for (int i = 0; i < 32; ++i) {
            CHECK(a.contains(i));
            CHECK(!a.contains(i + 100));
            CHECK(b.contains(i + 100));
            CHECK(!b.contains(i));
        }
    }
}
#endif

} // namespace

} // namespace
