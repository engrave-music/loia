#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/error_set.h>
#include <loia/expected.h>
#include <loia/string.h>
#include <loia/tuple.h>
#include <loia/variant.h>
#include <loia/vec.h>

namespace {

struct EmptyA {
    friend constexpr bool operator==(EmptyA, EmptyA) noexcept { return true; }

    friend constexpr bool operator<(EmptyA, EmptyA) noexcept { return false; }
};

struct EmptyB {};

struct Tracked {
    static inline int alive = 0;
    static inline int copies = 0;
    static inline int moves = 0;
    static inline int dtors = 0;

    int value;

    explicit Tracked(int v = 0) noexcept : value(v) { ++alive; }

    Tracked(const Tracked &o) : value(o.value) {
        ++alive;
        ++copies;
    }

    Tracked(Tracked &&o) noexcept : value(loia::exchange(o.value, -1)) {
        ++alive;
        ++moves;
    }

    Tracked &operator=(const Tracked &o) {
        value = o.value;
        ++copies;
        return *this;
    }

    Tracked &operator=(Tracked &&o) noexcept {
        value = loia::exchange(o.value, -1);
        ++moves;
        return *this;
    }

    ~Tracked() noexcept {
        --alive;
        ++dtors;
    }

    friend bool operator==(const Tracked &a, const Tracked &b) noexcept { return a.value == b.value; }

    friend bool operator<(const Tracked &a, const Tracked &b) noexcept { return a.value < b.value; }

    static void reset() noexcept {
        alive = 0;
        copies = 0;
        moves = 0;
        dtors = 0;
    }
};

struct NonRelocatable {
    int x = 0;
    NonRelocatable *self = this;

    NonRelocatable() noexcept : x(0), self(this) {}

    explicit NonRelocatable(int v) noexcept : x(v), self(this) {}

    NonRelocatable(const NonRelocatable &o) noexcept : x(o.x), self(this) {}

    NonRelocatable(NonRelocatable &&o) noexcept : x(o.x), self(this) {}

    NonRelocatable &operator=(const NonRelocatable &o) noexcept {
        x = o.x;
        return *this;
    }

    NonRelocatable &operator=(NonRelocatable &&o) noexcept {
        x = o.x;
        return *this;
    }

    ~NonRelocatable() noexcept = default;
};

struct NoDefault {
    int v;

    NoDefault() = delete;

    constexpr explicit NoDefault(int x) noexcept : v(x) {}

    friend constexpr bool operator==(NoDefault a, NoDefault b) noexcept { return a.v == b.v; }

    friend constexpr bool operator<(NoDefault a, NoDefault b) noexcept { return a.v < b.v; }
};

struct Immovable {
    int a;
    int b;

    constexpr Immovable(int x, int y) noexcept : a(x), b(y) {}

    Immovable(const Immovable &) = delete;
    Immovable(Immovable &&) = delete;
    Immovable &operator=(const Immovable &) = delete;
    Immovable &operator=(Immovable &&) = delete;
};

struct ExplicitDefault {
    int v = 9;

    constexpr explicit ExplicitDefault() noexcept = default;
};

template <loia::usize N>
struct TagAlt {
    int payload = static_cast<int>(N);

    constexpr TagAlt() noexcept = default;

    constexpr explicit TagAlt(int p) noexcept : payload(p) {}

    friend constexpr bool operator==(TagAlt a, TagAlt b) noexcept { return a.payload == b.payload; }

    friend constexpr bool operator<(TagAlt a, TagAlt b) noexcept { return a.payload < b.payload; }
};

template <class Seq>
struct MakeBigVariant;

template <loia::usize... Is>
struct MakeBigVariant<loia::IndexSeq<Is...>> {
    using type = loia::Variant<TagAlt<Is>...>;
};

using Variant48 = typename MakeBigVariant<loia::MakeIndexSeq<48>>::type;
using Variant64 = typename MakeBigVariant<loia::MakeIndexSeq<64>>::type;

struct CopyNode;

struct CopyBox {
    CopyNode *ptr = nullptr;

    CopyBox() noexcept = default;

    explicit CopyBox(CopyNode *p) noexcept : ptr(p) {}

    CopyBox(const CopyBox &o);

    CopyBox(CopyBox &&o) noexcept : ptr(loia::exchange(o.ptr, nullptr)) {}

    CopyBox &operator=(const CopyBox &o);

    CopyBox &operator=(CopyBox &&o) noexcept;

    ~CopyBox() noexcept;
};

using CopyVar = loia::Variant<loia::String, CopyBox>;

struct CopyNode {
    CopyVar child;
};

CopyBox::CopyBox(const CopyBox &o) {
    if (o.ptr != nullptr) {
        ptr = static_cast<CopyNode *>(loia::alloc_bytes(sizeof(CopyNode), alignof(CopyNode)));
        loia::construct_at(ptr, *o.ptr);
    }
}

CopyBox &CopyBox::operator=(const CopyBox &o) {
    if (this != &o) {
        CopyBox tmp(o);
        loia::swap(ptr, tmp.ptr);
    }
    return *this;
}

CopyBox &CopyBox::operator=(CopyBox &&o) noexcept {
    if (this != &o) {
        CopyNode *old = loia::exchange(ptr, loia::exchange(o.ptr, nullptr));
        if (old != nullptr) {
            loia::destroy_at(old);
            loia::free_bytes(old, sizeof(CopyNode), alignof(CopyNode));
        }
    }
    return *this;
}

CopyBox::~CopyBox() noexcept {
    if (ptr != nullptr) {
        loia::destroy_at(ptr);
        loia::free_bytes(ptr, sizeof(CopyNode), alignof(CopyNode));
    }
}

CopyBox make_copy_box(CopyVar child) {
    auto *p = static_cast<CopyNode *>(loia::alloc_bytes(sizeof(CopyNode), alignof(CopyNode)));
    loia::construct_at(p, CopyNode{loia::move(child)});
    return CopyBox(p);
}

// Static assertions for Variant traits and constexpr behavior.
static_assert(loia::variant_size_v<loia::Variant<int, double, char>> == 3);
static_assert(loia::variant_size_v<const loia::Variant<int, double>> == 2);
static_assert(loia::SameAs<loia::variant_alternative_t<0, loia::Variant<int, double>>, int>);
static_assert(loia::SameAs<loia::variant_alternative_t<1, const loia::Variant<int, double>>, const double>);

static_assert(sizeof(loia::Variant<loia::u8, char>) == 2);
static_assert(loia::is_trivially_copyable_v<loia::Variant<int, double, loia::Monostate>>);
static_assert(loia::is_trivially_destructible_v<loia::Variant<int, double, loia::Monostate>>);
static_assert(!loia::is_trivially_destructible_v<loia::Variant<int, loia::String>>);
static_assert(!loia::is_default_constructible_v<loia::Variant<NoDefault, int>>);
static_assert(loia::is_default_constructible_v<loia::Variant<loia::Monostate, NoDefault>>);
static_assert(!loia::is_copy_constructible_v<loia::Variant<int, loia::Box<int>>>);
static_assert(loia::is_move_constructible_v<loia::Variant<int, loia::Box<int>>>);
static_assert(!loia::is_copy_assignable_v<loia::Variant<int, loia::Box<int>>>);
static_assert(loia::is_move_assignable_v<loia::Variant<int, loia::Box<int>>>);

// Converting ctor constraints (P0608R3 non-narrowing & duplicate rejection).
static_assert(loia::is_constructible_v<loia::Variant<bool, loia::String>, const char *>);
static_assert(!loia::is_constructible_v<loia::Variant<int, int>, int>);
static_assert(!loia::is_constructible_v<loia::Variant<int, float>, double>);
static_assert(!loia::is_constructible_v<loia::Variant<bool, double>, const char *>);

// TriviallyRelocatable for Variant.
static_assert(loia::TriviallyRelocatable<loia::Variant<int, double, loia::Monostate>>);
static_assert(loia::TriviallyRelocatable<loia::Variant<int, loia::String, loia::Vec<int>, loia::Box<int>>>);
static_assert(!loia::TriviallyRelocatable<NonRelocatable>);
static_assert(!loia::TriviallyRelocatable<loia::Variant<int, NonRelocatable>>);

// Constexpr Variant evaluation.
constexpr int test_constexpr_variant() {
    loia::Variant<int, double, loia::Monostate> v;
    if (v.index() != 0 || !v.is<int>() || v.as<int>() != 0) return -1;
    v = 3.5;
    if (v.index() != 1 || !loia::holds_alternative<double>(v)) return -2;
    v.emplace<2>();
    if (v.index() != 2 || !v.is<loia::Monostate>()) return -3;
    v.emplace<int>(42);
    auto v2 = v;
    if (!(v == v2) || (v < v2)) return -4;
    const int res = loia::visit(loia::Overloaded{
                                    [](int x) { return x * 2; },
                                    [](double) { return 1; },
                                    [](loia::Monostate) { return 0; },
                                },
                                v2);
    return res;
}

static_assert(test_constexpr_variant() == 84);

// Constexpr Variant<int, double> switching from index 0 to index 1 and back.
constexpr bool test_constexpr_variant_index_switch() {
    loia::Variant<int, double> v(42);
    if (v.index() != 0 || loia::get<0>(v) != 42 || loia::get<int>(v) != 42) return false;
    v = 3.5;
    if (v.index() != 1 || loia::get<1>(v) != 3.5 || loia::get<double>(v) != 3.5) return false;
    v = 7;
    if (v.index() != 0 || loia::get<0>(v) != 7) return false;
    v.emplace<1>(2.25);
    if (v.index() != 1 || loia::get<1>(v) != 2.25) return false;
    v.emplace<0>(99);
    if (v.index() != 0 || loia::get<0>(v) != 99) return false;
    loia::Variant<int, double> other(1.5);
    v.swap(other);
    if (v.index() != 1 || loia::get<1>(v) != 1.5) return false;
    if (other.index() != 0 || loia::get<0>(other) != 99) return false;
    return true;
}

static_assert(test_constexpr_variant_index_switch());

// Visit return-type and reference-lifetime safety checks.
template <class Visitor, class... Vars>
concept CanVisit = requires(Visitor &&vis, Vars &&...vars) { loia::visit(loia::forward<Visitor>(vis), loia::forward<Vars>(vars)...); };

template <class R, class Visitor, class... Vars>
concept CanVisitR = requires(Visitor &&vis, Vars &&...vars) { loia::visit<R>(loia::forward<Visitor>(vis), loia::forward<Vars>(vars)...); };

struct UniformIntVisitor {
    int operator()(int x) const { return x; }

    int operator()(double d) const { return static_cast<int>(d); }
};

struct MismatchedArithVisitor {
    int operator()(int x) const { return x; }

    double operator()(double d) const { return d; }
};

struct MismatchedRefValVisitor {
    const int &operator()(const int &x) const { return x; }

    int operator()(double d) const { return static_cast<int>(d); }
};

struct MismatchedCvRefVisitor {
    int &operator()(int &x) const { return x; }

    const int &operator()(double) const {
        static constexpr int kZero = 0;
        return kZero;
    }
};

struct UniformConstRefVisitor {
    const int &operator()(const int &x) const { return x; }

    const int &operator()(const double &) const {
        static constexpr int kZero = 0;
        return kZero;
    }
};

struct MismatchedVoidVisitor {
    void operator()(int) const {}

    int operator()(double) const { return 1; }
};

struct RefBindingVisitor {
    int &operator()(int &x) const { return x; }

    double &operator()(double &d) const { return d; }
};

struct MultiMismatchVisitor {
    int operator()(int a, int b) const { return a + b; }

    int operator()(int a, double) const { return a; }

    int operator()(double, int b) const { return b; }

    double operator()(double a, double b) const { return a + b; }
};

struct MultiRefVisitor {
    double &operator()(int, double &d) const { return d; }

    int &operator()(int &a, int) const { return a; }

    double &operator()(double &a, int) const { return a; }

    double &operator()(double &a, double) const { return a; }
};

struct ZeroArgPrvalueVisitor {
    int operator()() const { return 7; }
};

static_assert(CanVisit<UniformIntVisitor, loia::Variant<int, double> &>);
static_assert(CanVisit<UniformConstRefVisitor, const loia::Variant<int, double> &>);
static_assert(!CanVisit<MismatchedArithVisitor, loia::Variant<int, double> &>);
static_assert(!CanVisit<MismatchedRefValVisitor, const loia::Variant<int, double> &>);
static_assert(!CanVisit<MismatchedCvRefVisitor, loia::Variant<int, double> &>);
static_assert(!CanVisit<MismatchedVoidVisitor, loia::Variant<int, double> &>);
static_assert(!CanVisit<MultiMismatchVisitor, loia::Variant<int, double> &, loia::Variant<int, double> &>);

static_assert(CanVisitR<double, MismatchedArithVisitor, loia::Variant<int, double> &>);
static_assert(CanVisitR<void, MismatchedArithVisitor, loia::Variant<int, double> &>);
static_assert(CanVisitR<const int &, UniformConstRefVisitor, const loia::Variant<int, double> &>);
static_assert(!CanVisitR<const double &, RefBindingVisitor, loia::Variant<int, double> &>);
static_assert(!CanVisitR<const int &, UniformIntVisitor, loia::Variant<int, double> &>);
static_assert(!CanVisitR<const double &, MultiRefVisitor, loia::Variant<int, double> &, loia::Variant<int, double> &>);
static_assert(!CanVisitR<const double &, ZeroArgPrvalueVisitor>);
static_assert(CanVisitR<double, ZeroArgPrvalueVisitor>);

// Static assertions for Tuple traits, EBO/no_unique_address compression, and constexpr behavior.
static_assert(sizeof(loia::Tuple<>) == 1);
static_assert(loia::tuple_size_v<loia::Tuple<>> == 0);
static_assert(loia::tuple_size_v<loia::Tuple<int, double, char>> == 3);
static_assert(loia::tuple_size_v<const loia::Tuple<int, double>> == 2);
static_assert(loia::SameAs<loia::tuple_element_t<0, loia::Tuple<int, double>>, int>);
static_assert(loia::SameAs<loia::tuple_element_t<1, const loia::Tuple<int, double>>, const double>);

static_assert(sizeof(loia::Tuple<EmptyA, int>) == sizeof(int));
static_assert(sizeof(loia::Tuple<int, EmptyA>) == sizeof(int));
static_assert(sizeof(loia::Tuple<EmptyA, EmptyB, int>) == sizeof(int));
static_assert(sizeof(loia::Tuple<int, EmptyA, EmptyB>) == sizeof(int));
static_assert(sizeof(loia::Tuple<EmptyA, EmptyA>) <= 2);

static_assert(loia::is_trivially_copyable_v<loia::Tuple<>>);
static_assert(loia::is_trivially_copyable_v<loia::Tuple<int, double, EmptyA>>);
static_assert(!loia::is_copy_constructible_v<loia::Tuple<int, loia::Box<int>>>);
static_assert(loia::is_move_constructible_v<loia::Tuple<int, loia::Box<int>>>);
static_assert(!loia::is_copy_assignable_v<loia::Tuple<int, loia::Box<int>>>);
static_assert(loia::is_move_assignable_v<loia::Tuple<int, loia::Box<int>>>);
static_assert(loia::is_default_constructible_v<loia::Tuple<ExplicitDefault>>);
static_assert(!loia::is_convertible_v<loia::Tuple<>, loia::Tuple<ExplicitDefault>>);

static_assert(loia::TriviallyRelocatable<loia::Tuple<>>);
static_assert(loia::TriviallyRelocatable<loia::Tuple<int, loia::String, loia::Box<int>, loia::Vec<int>>>);
static_assert(!loia::TriviallyRelocatable<loia::Tuple<int, NonRelocatable>>);
static_assert(!loia::TriviallyRelocatable<loia::Tuple<int &>>);

template <class T, class TupleT>
concept CanGetByType = requires(TupleT &t) { loia::get<T>(t); };

static_assert(CanGetByType<int, loia::Tuple<int, double>>);
static_assert(!CanGetByType<int, loia::Tuple<int, int>>);

// Tuple rejects dangling reference conversions from temporaries.
static_assert(!loia::is_constructible_v<loia::Tuple<const double &>, int &>);
static_assert(!loia::is_constructible_v<loia::Tuple<const double &>, const int &>);
static_assert(!loia::is_constructible_v<loia::Tuple<const double &>, int>);
static_assert(!loia::is_constructible_v<loia::Tuple<int, const double &>, int, int &>);
static_assert(!loia::is_constructible_v<loia::Tuple<const double &>, loia::Tuple<int>>);
static_assert(!loia::is_constructible_v<loia::Tuple<const double &>, loia::Tuple<int> &>);
static_assert(!loia::is_constructible_v<loia::Tuple<const double &>, const loia::Tuple<int> &>);
static_assert(!loia::is_constructible_v<loia::Tuple<double &&>, int &>);
static_assert(!loia::is_constructible_v<loia::Tuple<double &&>, int &&>);

static_assert(loia::is_constructible_v<loia::Tuple<const double &>, double &>);
static_assert(loia::is_constructible_v<loia::Tuple<const double &>, const double &>);
static_assert(loia::is_constructible_v<loia::Tuple<const double &>, loia::Tuple<double> &>);
static_assert(loia::is_constructible_v<loia::Tuple<const double &>, const loia::Tuple<double> &>);
static_assert(loia::is_constructible_v<loia::Tuple<int &&>, int &&>);

constexpr int test_constexpr_tuple() {
    auto t1 = loia::make_tuple(10, 20);
    auto t2 = loia::make_tuple(30);
    auto cat = loia::tuple_cat(loia::Tuple<>{}, t1, t2);
    const int sum = loia::apply([](int a, int b, int c) { return a + b + c; }, cat);
    int x = 0;
    int y = 0;
    loia::tie(x, loia::ignore, y) = cat;
    return sum + x + y;
}

static_assert(test_constexpr_tuple() == 100);

} // namespace

// ============================================================================
// Variant Tests
// ============================================================================

TEST(VariantTest, MonostateAndDefaultConstruction) {
    loia::Monostate m1{};
    loia::Monostate m2{};
    EXPECT_TRUE(m1 == m2);
    EXPECT_FALSE(m1 != m2);
    EXPECT_FALSE(m1 < m2);
    EXPECT_TRUE(m1 <= m2);
    EXPECT_FALSE(m1 > m2);
    EXPECT_TRUE(m1 >= m2);

    loia::Variant<loia::Monostate, NoDefault> v;
    EXPECT_EQ(v.index(), 0u);
    EXPECT_TRUE(v.is<loia::Monostate>());
    EXPECT_TRUE(loia::holds_alternative<loia::Monostate>(v));
    EXPECT_FALSE(v.is<NoDefault>());
    EXPECT_EQ(v.get_if<NoDefault>(), nullptr);
    EXPECT_NE(v.get_if<loia::Monostate>(), nullptr);

    v.emplace<NoDefault>(77);
    EXPECT_EQ(v.index(), 1u);
    EXPECT_TRUE(v.is<NoDefault>());
    EXPECT_EQ(v.as<NoDefault>().v, 77);
    EXPECT_EQ(loia::get<NoDefault>(v).v, 77);
    EXPECT_EQ(loia::get<1>(v).v, 77);

    loia::Variant<loia::Monostate, NoDefault> v_other(loia::in_place_type<NoDefault>, 88);
    EXPECT_TRUE(v < v_other);
    EXPECT_FALSE(v == v_other);
}

TEST(VariantTest, ConvertingConstructionAndAssignment) {
    loia::Variant<bool, loia::String, int> v1("hello");
    EXPECT_EQ(v1.index(), 1u);
    EXPECT_TRUE(v1.is<loia::String>());
    EXPECT_EQ(v1.as<loia::String>().view(), "hello");

    loia::Variant<bool, loia::String, int> v2(true);
    EXPECT_EQ(v2.index(), 0u);
    EXPECT_TRUE(v2.as<bool>());

    loia::Variant<bool, loia::String, int> v3(123);
    EXPECT_EQ(v3.index(), 2u);
    EXPECT_EQ(v3.as<int>(), 123);

    v3 = "world";
    EXPECT_EQ(v3.index(), 1u);
    EXPECT_EQ(v3.as<loia::String>().view(), "world");

    v3 = "updated";
    EXPECT_EQ(v3.index(), 1u);
    EXPECT_EQ(v3.as<loia::String>().view(), "updated");

    v3 = false;
    EXPECT_EQ(v3.index(), 0u);
    EXPECT_FALSE(v3.as<bool>());
}

TEST(VariantTest, InPlaceConstructorsAndEmplace) {
    loia::Variant<Immovable, loia::String, int> v(loia::in_place_type<Immovable>, 3, 4);
    EXPECT_EQ(v.index(), 0u);
    EXPECT_EQ(v.as<Immovable>().a, 3);
    EXPECT_EQ(v.as<Immovable>().b, 4);

    loia::String &s = v.emplace<loia::String>("abc", 3);
    EXPECT_EQ(s.view(), "abc");
    EXPECT_EQ(v.index(), 1u);

    Immovable &imm = v.emplace<0>(10, 20);
    EXPECT_EQ(imm.a, 10);
    EXPECT_EQ(imm.b, 20);
    EXPECT_EQ(v.index(), 0u);

    // Duplicate types via index APIs.
    loia::Variant<int, int> dup(loia::in_place_index<1>, 55);
    EXPECT_EQ(dup.index(), 1u);
    EXPECT_EQ(loia::get<1>(dup), 55);
    EXPECT_EQ(loia::get_if<0>(&dup), nullptr);
    ASSERT_NE(loia::get_if<1>(&dup), nullptr);
    EXPECT_EQ(*loia::get_if<1>(&dup), 55);

    dup.emplace<0>(99);
    EXPECT_EQ(dup.index(), 0u);
    EXPECT_EQ(loia::get<0>(dup), 99);
}

TEST(VariantTest, NonTrivialAndMoveOnlyTypes) {
    loia::Variant<int, loia::Box<int>, loia::String, loia::Vec<int>> v(loia::make_box<int>(42));
    EXPECT_EQ(v.index(), 1u);
    EXPECT_TRUE(v.is<loia::Box<int>>());
    EXPECT_EQ(*v.as<loia::Box<int>>(), 42);

    auto v2 = loia::move(v);
    EXPECT_EQ(v2.index(), 1u);
    EXPECT_EQ(*v2.as<loia::Box<int>>(), 42);

    loia::Vec<int> vec;
    vec.push_back(1);
    vec.push_back(2);
    vec.push_back(3);
    v2 = loia::move(vec);
    EXPECT_EQ(v2.index(), 3u);
    EXPECT_EQ(v2.as<loia::Vec<int>>().size(), 3u);
    EXPECT_EQ(v2.as<loia::Vec<int>>()[2], 3);

    // Move value out via rvalue as<T>() and get<T>().
    v2 = loia::make_box<int>(999);
    loia::Box<int> extracted = loia::move(v2).as<loia::Box<int>>();
    EXPECT_EQ(*extracted, 999);

    v2 = loia::make_box<int>(777);
    loia::Box<int> extracted2 = loia::get<loia::Box<int>>(loia::move(v2));
    EXPECT_EQ(*extracted2, 777);
}

TEST(VariantTest, GetAndGetIfRefQualifiersAndNullptr) {
    loia::Variant<int, loia::String> v(loia::in_place_type<loia::String>, "hello");
    const auto &cv = v;

    EXPECT_EQ(loia::get_if<int>(static_cast<loia::Variant<int, loia::String> *>(nullptr)), nullptr);
    EXPECT_EQ(loia::get_if<0>(static_cast<const loia::Variant<int, loia::String> *>(nullptr)), nullptr);
    EXPECT_EQ(loia::get_if<int>(&v), nullptr);
    EXPECT_EQ(loia::get_if<0>(&cv), nullptr);
    ASSERT_NE(loia::get_if<loia::String>(&v), nullptr);
    ASSERT_NE(loia::get_if<1>(&cv), nullptr);
    EXPECT_EQ(loia::get_if<loia::String>(&v)->view(), "hello");
    EXPECT_EQ(v.get_if<loia::String>()->view(), "hello");
    EXPECT_EQ(cv.get_if<loia::String>()->view(), "hello");
    EXPECT_EQ(cv.get_if<int>(), nullptr);

    static_assert(loia::SameAs<decltype(loia::get<1>(v)), loia::String &>);
    static_assert(loia::SameAs<decltype(loia::get<1>(cv)), const loia::String &>);
    static_assert(loia::SameAs<decltype(loia::get<1>(loia::move(v))), loia::String &&>);
    static_assert(loia::SameAs<decltype(loia::get<1>(loia::move(cv))), const loia::String &&>);
    static_assert(loia::SameAs<decltype(v.as<loia::String>()), loia::String &>);
    static_assert(loia::SameAs<decltype(cv.as<loia::String>()), const loia::String &>);
    static_assert(loia::SameAs<decltype(loia::move(v).as<loia::String>()), loia::String &&>);
    static_assert(loia::SameAs<decltype(loia::move(cv).as<loia::String>()), const loia::String &&>);

    EXPECT_EQ(loia::get<loia::String>(cv).view(), "hello");
    EXPECT_EQ(cv.as<loia::String>().view(), "hello");
}

TEST(VariantTest, DestructorCountsAndSelfAssignment) {
    Tracked::reset();
    {
        loia::Variant<Tracked, loia::String, int> v(loia::in_place_type<Tracked>, 10);
        EXPECT_EQ(Tracked::alive, 1);

        // Copy self-assignment.
        const auto &self_ref = v;
        v = self_ref;
        EXPECT_EQ(Tracked::alive, 1);
        EXPECT_EQ(Tracked::copies, 0);
        EXPECT_EQ(v.as<Tracked>().value, 10);

        // Move self-assignment.
        auto &mut_ref = v;
        v = loia::move(mut_ref);
        EXPECT_EQ(Tracked::alive, 1);
        EXPECT_EQ(Tracked::moves, 0);
        EXPECT_EQ(v.as<Tracked>().value, 10);

        // Switch away destroys Tracked.
        v = loia::String("switch");
        EXPECT_EQ(Tracked::alive, 0);
        EXPECT_EQ(Tracked::dtors, 1);

        // Emplace Tracked again.
        v.emplace<Tracked>(20);
        EXPECT_EQ(Tracked::alive, 1);

        // Copy-assign from another variant holding same alternative.
        loia::Variant<Tracked, loia::String, int> v2(loia::in_place_type<Tracked>, 30);
        EXPECT_EQ(Tracked::alive, 2);
        v = v2;
        EXPECT_EQ(Tracked::alive, 2);
        EXPECT_EQ(Tracked::copies, 1);
        EXPECT_EQ(v.as<Tracked>().value, 30);

        // Copy-assign from different alternative.
        loia::Variant<Tracked, loia::String, int> v3(42);
        v = v3;
        EXPECT_EQ(Tracked::alive, 1);
        EXPECT_EQ(v.as<int>(), 42);

        // Move-assign from different alternative (stages temporary before destroying old alternative).
        const int moves_before = Tracked::moves;
        v = loia::move(v2);
        EXPECT_EQ(Tracked::alive, 2);
        EXPECT_EQ(Tracked::moves, moves_before + 2);
        EXPECT_EQ(v.as<Tracked>().value, 30);
        EXPECT_TRUE(v == v);
        EXPECT_FALSE(v < v);
    }
    EXPECT_EQ(Tracked::alive, 0);
}

TEST(VariantTest, AliasingSafeAlternativeReplacement) {
    // 1. Converting assignment from a reference owned by the active Box alternative.
    {
        loia::Variant<int, loia::Box<int>> v(loia::make_box<int>(42));
        v = *v.as<loia::Box<int>>();
        EXPECT_TRUE(v.is<int>());
        EXPECT_EQ(v.as<int>(), 42);
    }

    // 2. Converting move-assignment and emplace from a member inside the active alternative.
    {
        struct Inner {
            loia::String payload;
            int id;
        };

        struct Outer {
            loia::String tag;
            Inner in;
        };

        loia::Variant<Outer, Inner> v1(
            loia::in_place_type<Outer>,
            Outer{loia::String("outer-tag-heap-buffer-padding"), Inner{loia::String("inner-payload-long-heap-allocated-string"), 77}});
        v1 = loia::move(v1.as<Outer>().in);
        EXPECT_TRUE(v1.is<Inner>());
        EXPECT_EQ(v1.as<Inner>().id, 77);
        EXPECT_EQ(v1.as<Inner>().payload.view(), "inner-payload-long-heap-allocated-string");

        loia::Variant<Outer, Inner> v2(
            loia::in_place_type<Outer>,
            Outer{loia::String("outer-tag-heap-buffer-padding"), Inner{loia::String("emplaced-inner-long-heap-allocated-string"), 88}});
        v2.emplace<Inner>(loia::move(v2.as<Outer>().in));
        EXPECT_TRUE(v2.is<Inner>());
        EXPECT_EQ(v2.as<Inner>().id, 88);
        EXPECT_EQ(v2.as<Inner>().payload.view(), "emplaced-inner-long-heap-allocated-string");
    }

    // 3. Self-contained cross-index and same-index copy variant assignment.
    {
        CopyVar v(make_copy_box(CopyVar(loia::String("copied-from-owned-child-heap-string"))));
        v = v.as<CopyBox>().ptr->child;
        EXPECT_TRUE(v.is<loia::String>());
        EXPECT_EQ(v.as<loia::String>().view(), "copied-from-owned-child-heap-string");

        CopyVar nested(make_copy_box(CopyVar(make_copy_box(CopyVar(loia::String("nested-same-index-copy-heap-string"))))));
        nested = nested.as<CopyBox>().ptr->child;
        EXPECT_TRUE(nested.is<CopyBox>());
        EXPECT_TRUE(nested.as<CopyBox>().ptr->child.is<loia::String>());
        EXPECT_EQ(nested.as<CopyBox>().ptr->child.as<loia::String>().view(), "nested-same-index-copy-heap-string");
    }

    // 4. Self-contained cross-index and same-index move variant assignment.
    {
        struct MoveNode;
        using MoveVar = loia::Variant<loia::String, loia::Box<MoveNode>>;

        struct MoveNode {
            MoveVar child;
        };

        MoveVar v(loia::make_box<MoveNode>(MoveNode{MoveVar(loia::String("moved-from-owned-box-heap-string"))}));
        v = loia::move(v.as<loia::Box<MoveNode>>()->child);
        EXPECT_TRUE(v.is<loia::String>());
        EXPECT_EQ(v.as<loia::String>().view(), "moved-from-owned-box-heap-string");

        MoveVar nested(loia::make_box<MoveNode>(
            MoveNode{MoveVar(loia::make_box<MoveNode>(MoveNode{MoveVar(loia::String("nested-same-index-move-heap-string"))}))}));
        nested = loia::move(nested.as<loia::Box<MoveNode>>()->child);
        EXPECT_TRUE(nested.is<loia::Box<MoveNode>>());
        EXPECT_TRUE(nested.as<loia::Box<MoveNode>>()->child.is<loia::String>());
        EXPECT_EQ(nested.as<loia::Box<MoveNode>>()->child.as<loia::String>().view(), "nested-same-index-move-heap-string");
    }
}

TEST(VariantTest, Swap) {
    Tracked::reset();
    {
        loia::Variant<Tracked, loia::String> a(loia::in_place_type<Tracked>, 1);
        loia::Variant<Tracked, loia::String> b(loia::in_place_type<Tracked>, 2);
        a.swap(b);
        EXPECT_EQ(a.as<Tracked>().value, 2);
        EXPECT_EQ(b.as<Tracked>().value, 1);

        loia::Variant<Tracked, loia::String> c(loia::String("swap-me"));
        loia::swap(a, c);
        EXPECT_TRUE(a.is<loia::String>());
        EXPECT_EQ(a.as<loia::String>().view(), "swap-me");
        EXPECT_TRUE(c.is<Tracked>());
        EXPECT_EQ(c.as<Tracked>().value, 2);

        // Self-swap.
        a.swap(a);
        EXPECT_EQ(a.as<loia::String>().view(), "swap-me");
    }
    EXPECT_EQ(Tracked::alive, 0);

    // Move-only swap.
    loia::Variant<int, loia::Box<int>> m1(loia::make_box<int>(10));
    loia::Variant<int, loia::Box<int>> m2(20);
    loia::swap(m1, m2);
    EXPECT_TRUE(m1.is<int>());
    EXPECT_EQ(m1.as<int>(), 20);
    EXPECT_TRUE(m2.is<loia::Box<int>>());
    EXPECT_EQ(*m2.as<loia::Box<int>>(), 10);
}

TEST(VariantTest, Comparisons) {
    loia::Variant<int, loia::String> a(10);
    loia::Variant<int, loia::String> b(20);
    loia::Variant<int, loia::String> c(loia::String("aaa"));
    loia::Variant<int, loia::String> d(loia::String("bbb"));

    EXPECT_TRUE(a == a);
    EXPECT_TRUE(a != b);
    EXPECT_TRUE(a < b);
    EXPECT_TRUE(a <= b);
    EXPECT_TRUE(b > a);
    EXPECT_TRUE(b >= a);

    // Index ordering: index 0 < index 1.
    EXPECT_TRUE(b < c);
    EXPECT_TRUE(c > b);
    EXPECT_TRUE(b != c);
    EXPECT_TRUE(c < d);
    EXPECT_TRUE(d > c);
}

TEST(VariantTest, SingleAndMultiVisitWithOverloaded) {
    loia::Variant<int, double, loia::String> v(loia::String("hi"));
    const int r1 = loia::visit(loia::Overloaded{
                                   [](int x) { return x; },
                                   [](double d) { return static_cast<int>(d); },
                                   [](const loia::String &s) { return static_cast<int>(s.size()) * 10; },
                               },
                               v);
    EXPECT_EQ(r1, 20);

    // Void visitor mutating variant in-place.
    v = 5;
    loia::visit(loia::Overloaded{
                    [](int &x) { x += 7; },
                    [](double &d) { d += 1.0; },
                    [](loia::String &s) { s.append("!"); },
                },
                v);
    EXPECT_EQ(v.as<int>(), 12);

    // Explicit return type visit<R>.
    const double r_conv = loia::visit<double>(
        [](const auto &x) {
            if constexpr (loia::SameAs<loia::remove_cvref_t<decltype(x)>, loia::String>) {
                return static_cast<double>(x.size());
            } else {
                return x;
            }
        },
        v);
    EXPECT_DOUBLE_EQ(r_conv, 12.0);

    // Multi-variant visit (2 variants).
    loia::Variant<int, loia::String> lhs(10);
    loia::Variant<int, loia::String> rhs(loia::String("abc"));
    const int r2 = loia::visit(loia::Overloaded{
                                   [](int a, int b) { return a + b; },
                                   [](int a, const loia::String &b) { return a * static_cast<int>(b.size()); },
                                   [](const loia::String &a, int b) { return static_cast<int>(a.size()) - b; },
                                   [](const loia::String &a, const loia::String &b) { return static_cast<int>(a.size() + b.size()); },
                               },
                               lhs, rhs);
    EXPECT_EQ(r2, 30);

    // Multi-variant visit (3 variants, including rvalue Box<int>).
    loia::Variant<int, loia::Box<int>> mv1(loia::make_box<int>(7));
    loia::Variant<int, double> mv2(3);
    loia::Variant<int, char> mv3('A');
    const int r3 = loia::visit(
        [](auto &&a, auto &&b, auto &&c) -> int {
            int va = 0;
            if constexpr (loia::SameAs<loia::remove_cvref_t<decltype(a)>, loia::Box<int>>) {
                loia::Box<int> owned = loia::move(a);
                va = *owned;
            } else {
                va = a;
            }
            return va + static_cast<int>(b) + static_cast<int>(c);
        },
        loia::move(mv1), mv2, mv3);
    EXPECT_EQ(r3, 7 + 3 + static_cast<int>('A'));

    // Zero-variant visit.
    EXPECT_EQ(loia::visit([]() { return 99; }), 99);
}

TEST(VariantTest, LargeVariant48And64Alternatives) {
    Variant48 v48(loia::in_place_index<47>, 470);
    EXPECT_EQ(v48.index(), 47u);
    EXPECT_TRUE(v48.is<TagAlt<47>>());
    EXPECT_EQ(v48.as<TagAlt<47>>().payload, 470);

    const int visited48 = loia::visit([](const auto &alt) { return alt.payload; }, v48);
    EXPECT_EQ(visited48, 470);

    v48.emplace<32>(320);
    EXPECT_EQ(v48.index(), 32u);
    EXPECT_EQ(loia::visit([](const auto &alt) { return alt.payload; }, v48), 320);

    v48.emplace<0>(11);
    EXPECT_EQ(v48.index(), 0u);
    EXPECT_EQ(loia::visit([](const auto &alt) { return alt.payload; }, v48), 11);

    // Test 64-alternative variant across every chunk boundary (0, 31, 32, 63).
    Variant64 v64;
    EXPECT_EQ(v64.index(), 0u);
    EXPECT_EQ(loia::visit([](const auto &alt) { return alt.payload; }, v64), 0);

    v64.emplace<31>(311);
    EXPECT_EQ(loia::visit([](const auto &alt) { return alt.payload; }, v64), 311);

    v64.emplace<32>(322);
    EXPECT_EQ(loia::visit([](const auto &alt) { return alt.payload; }, v64), 322);

    v64.emplace<63>(633);
    EXPECT_EQ(v64.index(), 63u);
    EXPECT_EQ(loia::get<TagAlt<63>>(v64).payload, 633);
    EXPECT_EQ(loia::visit([](const auto &alt) { return alt.payload; }, v64), 633);

    Variant64 copy64 = v64;
    EXPECT_TRUE(copy64 == v64);
    copy64.emplace<15>(155);
    EXPECT_TRUE(copy64 < v64);
}

#if defined(__cpp_exceptions)
struct ThrowOnCtorNothrowMove {
    static inline bool should_throw_ctor = false;
    static inline bool should_throw_copy = false;
    static inline int alive = 0;

    int value = 0;

    explicit ThrowOnCtorNothrowMove(int v) : value(v) {
        if (should_throw_ctor) throw 1;
        ++alive;
    }

    ThrowOnCtorNothrowMove(const ThrowOnCtorNothrowMove &o) : value(o.value) {
        if (should_throw_copy) throw 2;
        ++alive;
    }

    ThrowOnCtorNothrowMove(ThrowOnCtorNothrowMove &&o) noexcept : value(o.value) { ++alive; }

    ThrowOnCtorNothrowMove &operator=(const ThrowOnCtorNothrowMove &o) {
        if (should_throw_copy) throw 3;
        value = o.value;
        return *this;
    }

    ThrowOnCtorNothrowMove &operator=(ThrowOnCtorNothrowMove &&o) noexcept {
        value = o.value;
        return *this;
    }

    ~ThrowOnCtorNothrowMove() noexcept { --alive; }

    static void reset() noexcept {
        should_throw_ctor = false;
        should_throw_copy = false;
        alive = 0;
    }
};

TEST(VariantTest, StrongExceptionSafetyNeverValueless) {
    ThrowOnCtorNothrowMove::reset();
    {
        loia::Variant<int, ThrowOnCtorNothrowMove> v(123);
        // Throwing constructor before move-in preserves previous alternative (strong guarantee).
        ThrowOnCtorNothrowMove::should_throw_ctor = true;
        EXPECT_THROW(v.emplace<ThrowOnCtorNothrowMove>(99), int);
        EXPECT_EQ(v.index(), 0u);
        EXPECT_EQ(v.as<int>(), 123);
        EXPECT_EQ(ThrowOnCtorNothrowMove::alive, 0);

        // Throwing copy assignment across alternatives preserves previous alternative.
        ThrowOnCtorNothrowMove::should_throw_ctor = false;
        loia::Variant<int, ThrowOnCtorNothrowMove> rhs(loia::in_place_type<ThrowOnCtorNothrowMove>, 77);
        ThrowOnCtorNothrowMove::should_throw_copy = true;
        EXPECT_THROW(v = rhs, int);
        EXPECT_EQ(v.index(), 0u);
        EXPECT_EQ(v.as<int>(), 123);
        EXPECT_EQ(ThrowOnCtorNothrowMove::alive, 1);

        // Successful move-assignment is unconditionally noexcept.
        static_assert(noexcept(v = loia::move(rhs)));
        v = loia::move(rhs);
        EXPECT_EQ(v.index(), 1u);
        EXPECT_EQ(v.as<ThrowOnCtorNothrowMove>().value, 77);
    }
    EXPECT_EQ(ThrowOnCtorNothrowMove::alive, 0);
}
#endif

// ============================================================================
// Tuple Tests
// ============================================================================

TEST(TupleTest, EmptyTuple) {
    loia::Tuple<> a;
    loia::Tuple<> b;
    EXPECT_EQ(sizeof(a), 1u);
    EXPECT_TRUE(a == b);
    EXPECT_FALSE(a != b);
    EXPECT_FALSE(a < b);
    EXPECT_TRUE(a <= b);
    EXPECT_FALSE(a > b);
    EXPECT_TRUE(a >= b);
    a.swap(b);
    loia::swap(a, b);
}

TEST(TupleTest, ConstructionDuplicateTypesAndGet) {
    loia::Tuple<int, int, double> t(10, 20, 3.5);
    EXPECT_EQ(loia::get<0>(t), 10);
    EXPECT_EQ(loia::get<1>(t), 20);
    EXPECT_DOUBLE_EQ(loia::get<2>(t), 3.5);
    EXPECT_DOUBLE_EQ(loia::get<double>(t), 3.5);

    loia::get<0>(t) = 11;
    loia::get<double>(t) = 7.25;
    EXPECT_EQ(loia::get<0>(t), 11);
    EXPECT_DOUBLE_EQ(loia::get<2>(t), 7.25);

    const auto &ct = t;
    static_assert(loia::SameAs<decltype(loia::get<0>(t)), int &>);
    static_assert(loia::SameAs<decltype(loia::get<0>(ct)), const int &>);
    static_assert(loia::SameAs<decltype(loia::get<0>(loia::move(t))), int &&>);
    static_assert(loia::SameAs<decltype(loia::get<0>(loia::move(ct))), const int &&>);
    EXPECT_EQ(loia::get<1>(ct), 20);

    // Converting constructor & assignment.
    loia::Tuple<long long, double, double> conv(t);
    EXPECT_EQ(loia::get<0>(conv), 11LL);
    EXPECT_DOUBLE_EQ(loia::get<1>(conv), 20.0);
    EXPECT_DOUBLE_EQ(loia::get<2>(conv), 7.25);

    loia::Tuple<short, short, float> small(1, 2, 0.5f);
    conv = small;
    EXPECT_EQ(loia::get<0>(conv), 1LL);
    EXPECT_DOUBLE_EQ(loia::get<1>(conv), 2.0);
    EXPECT_DOUBLE_EQ(loia::get<2>(conv), 0.5);
}

TEST(TupleTest, EmptyCompressionAndMoveOnlyAndDestructors) {
    Tracked::reset();
    {
        loia::Tuple<EmptyA, loia::Box<int>, Tracked, loia::String> t(EmptyA{}, loia::make_box<int>(88), Tracked(5), loia::String("ok"));
        EXPECT_EQ(Tracked::alive, 1);
        EXPECT_EQ(*loia::get<loia::Box<int>>(t), 88);
        EXPECT_EQ(loia::get<Tracked>(t).value, 5);
        EXPECT_EQ(loia::get<loia::String>(t).view(), "ok");

        auto t2 = loia::move(t);
        EXPECT_EQ(*loia::get<1>(t2), 88);
        EXPECT_EQ(loia::get<2>(t2).value, 5);
        EXPECT_EQ(loia::get<3>(t2).view(), "ok");

        loia::Box<int> moved_box = loia::get<loia::Box<int>>(loia::move(t2));
        EXPECT_EQ(*moved_box, 88);
    }
    EXPECT_EQ(Tracked::alive, 0);
}

TEST(TupleTest, MakeTupleTieAndForwardAsTuple) {
    auto t = loia::make_tuple(1, 2.5, loia::String("abc"));
    static_assert(loia::SameAs<decltype(t), loia::Tuple<int, double, loia::String>>);
    EXPECT_EQ(loia::get<0>(t), 1);
    EXPECT_DOUBLE_EQ(loia::get<1>(t), 2.5);
    EXPECT_EQ(loia::get<2>(t).view(), "abc");

    int a = 0;
    loia::String s;
    loia::tie(a, loia::ignore, s) = t;
    EXPECT_EQ(a, 1);
    EXPECT_EQ(s.view(), "abc");

    int x = 10;
    int y = 20;
    int u = 1;
    int v = 2;
    loia::tie(u, v) = loia::tie(x, y);
    EXPECT_EQ(u, 10);
    EXPECT_EQ(v, 20);

    // forward_as_tuple preserves lvalue & rvalue references.
    int lv = 7;
    auto box_src = loia::make_box<int>(99);
    auto fwd = loia::forward_as_tuple(lv, loia::move(box_src));
    static_assert(loia::SameAs<decltype(fwd), loia::Tuple<int &, loia::Box<int> &&>>);
    EXPECT_EQ(&loia::get<0>(fwd), &lv);
    loia::Box<int> b = loia::get<1>(loia::move(fwd));
    EXPECT_EQ(*b, 99);
}

TEST(TupleTest, TupleCat) {
    auto empty = loia::tuple_cat();
    static_assert(loia::SameAs<decltype(empty), loia::Tuple<>>);

    auto t1 = loia::make_tuple(1, loia::String("one"));
    auto t2 = loia::Tuple<loia::Box<int>>(loia::make_box<int>(42));
    int ref_val = 5;
    auto t3 = loia::tie(ref_val);

    auto joined = loia::tuple_cat(loia::Tuple<>{}, t1, loia::Tuple<>{}, loia::move(t2), t3, loia::Tuple<>{});
    static_assert(loia::SameAs<decltype(joined), loia::Tuple<int, loia::String, loia::Box<int>, int &>>);
    EXPECT_EQ(loia::get<0>(joined), 1);
    EXPECT_EQ(loia::get<1>(joined).view(), "one");
    EXPECT_EQ(*loia::get<2>(joined), 42);
    EXPECT_EQ(&loia::get<3>(joined), &ref_val);
    loia::get<3>(joined) = 99;
    EXPECT_EQ(ref_val, 99);
}

TEST(TupleTest, ApplyMakeFromTupleSwapAndComparisons) {
    struct Adder {
        int base;

        int sum(int a, int b) const noexcept { return base + a + b; }
    };

    Adder adder{100};
    EXPECT_EQ(loia::apply(&Adder::sum, loia::make_tuple(&adder, 20, 3)), 123);

    auto box_tuple = loia::Tuple<loia::Box<int>, int>(loia::make_box<int>(30), 12);
    EXPECT_EQ(loia::apply([](loia::Box<int> b, int x) { return *b + x; }, loia::move(box_tuple)), 42);

    struct Point {
        int x;
        int y;

        constexpr Point(int a, int b) noexcept : x(a), y(b) {}
    };

    const Point p = loia::make_from_tuple<Point>(loia::make_tuple(3, 4));
    EXPECT_EQ(p.x, 3);
    EXPECT_EQ(p.y, 4);

    auto s1 = loia::make_tuple(1, loia::String("alpha"));
    auto s2 = loia::make_tuple(2, loia::String("beta"));
    loia::swap(s1, s2);
    EXPECT_EQ(loia::get<0>(s1), 2);
    EXPECT_EQ(loia::get<1>(s1).view(), "beta");
    EXPECT_EQ(loia::get<0>(s2), 1);
    EXPECT_EQ(loia::get<1>(s2).view(), "alpha");

    EXPECT_TRUE(s2 < s1);
    EXPECT_TRUE(s2 <= s1);
    EXPECT_TRUE(s1 > s2);
    EXPECT_TRUE(s1 >= s2);
    EXPECT_TRUE(s1 != s2);

    // Heterogeneous comparison.
    auto h1 = loia::make_tuple(1, 2.0);
    auto h2 = loia::make_tuple(1L, 3.0f);
    EXPECT_TRUE(h1 < h2);
    EXPECT_TRUE(h1 != h2);
    loia::get<1>(h1) = 3.0;
    EXPECT_TRUE(h1 == h2);

    auto e1 = loia::make_tuple(EmptyA{}, 1);
    auto e2 = loia::make_tuple(EmptyA{}, 2);
    EXPECT_TRUE(e1 < e2);
    EXPECT_FALSE(e1 == e2);
}

namespace {

struct ErrNotFound {
    friend constexpr bool operator==(ErrNotFound, ErrNotFound) noexcept { return true; }

    friend constexpr bool operator<(ErrNotFound, ErrNotFound) noexcept { return false; }
};

struct ErrTimeout {
    friend constexpr bool operator==(ErrTimeout, ErrTimeout) noexcept { return true; }

    friend constexpr bool operator<(ErrTimeout, ErrTimeout) noexcept { return false; }
};

struct ErrDenied {
    friend constexpr bool operator==(ErrDenied, ErrDenied) noexcept { return true; }

    friend constexpr bool operator<(ErrDenied, ErrDenied) noexcept { return false; }
};

struct ErrWithCode {
    int code = 0;

    friend constexpr bool operator==(ErrWithCode a, ErrWithCode b) noexcept { return a.code == b.code; }

    friend constexpr bool operator<(ErrWithCode a, ErrWithCode b) noexcept { return a.code < b.code; }
};

struct ErrMoveOnly {
    loia::Box<int> payload;

    explicit ErrMoveOnly(int v) : payload(loia::make_box<int>(v)) {}

    ErrMoveOnly(const ErrMoveOnly &) = delete;
    ErrMoveOnly &operator=(const ErrMoveOnly &) = delete;
    ErrMoveOnly(ErrMoveOnly &&) noexcept = default;
    ErrMoveOnly &operator=(ErrMoveOnly &&) noexcept = default;
};

template <loia::usize N>
struct EmptyTagAlt {};

template <class Seq>
struct MakeEmptyVariant;

template <loia::usize... Is>
struct MakeEmptyVariant<loia::IndexSeq<Is...>> {
    using type = loia::Variant<EmptyTagAlt<Is>...>;
};

using EmptyVariant256 = typename MakeEmptyVariant<loia::MakeIndexSeq<256>>::type;
using Variant128 = typename MakeBigVariant<loia::MakeIndexSeq<128>>::type;

// Layout and niche guarantees across Windows MSVC ABI and Linux Itanium ABI.
static_assert(sizeof(loia::Variant<int>) == sizeof(int));
static_assert(sizeof(loia::Variant<int, loia::Never>) == sizeof(int));
static_assert(sizeof(loia::Variant<loia::Never, int>) == sizeof(int));
static_assert(sizeof(loia::Variant<loia::Monostate, EmptyA, EmptyB>) == 1);
static_assert(sizeof(loia::Variant<loia::Monostate, loia::Monostate>) == 1);
static_assert(sizeof(loia::Variant<void, void>) == 1);
static_assert(sizeof(loia::Variant<void, loia::Monostate, EmptyA>) == 1);
static_assert(sizeof(EmptyVariant256) == 1);
static_assert(sizeof(loia::Variant<int &, loia::Monostate>) == sizeof(void *));
static_assert(sizeof(loia::Variant<loia::Monostate, int &>) == sizeof(void *));
static_assert(sizeof(loia::Variant<int &, void>) == sizeof(void *));
static_assert(sizeof(loia::Variant<void, int &>) == sizeof(void *));
static_assert(sizeof(loia::Variant<int &, loia::Monostate, loia::Never>) == sizeof(void *));
static_assert(sizeof(loia::ErrorSet<ErrNotFound, ErrTimeout, ErrDenied>) == 1);

static_assert(loia::is_nothrow_move_constructible_v<loia::Variant<int, double>>);
static_assert(loia::is_nothrow_move_constructible_v<loia::Variant<int, loia::String>>);
static_assert(loia::is_nothrow_move_assignable_v<loia::Variant<int, loia::String>>);
static_assert(loia::is_trivially_copyable_v<loia::Variant<int &, loia::Monostate>>);
static_assert(loia::is_trivially_copyable_v<loia::Variant<loia::Monostate, EmptyA, EmptyB>>);
static_assert(loia::is_trivially_copyable_v<loia::Variant<int, loia::Never>>);
static_assert(loia::is_trivially_relocatable_v<loia::Variant<int &, loia::String, void, loia::Never>>);
static_assert(loia::is_trivially_relocatable_v<loia::ErrorSet<ErrNotFound, ErrWithCode, loia::Box<int>>>);
static_assert(!loia::is_trivially_relocatable_v<loia::ErrorSet<ErrNotFound, ErrWithCode, ErrMoveOnly>>);

// Temporary binding to reference alternatives is rejected at compile time.
static_assert(!loia::is_constructible_v<loia::Variant<int &, loia::Monostate>, int>);
static_assert(!loia::is_constructible_v<loia::Variant<const int &, loia::Monostate>, int>);
static_assert(!loia::is_constructible_v<loia::Variant<loia::Never, int>>);
static_assert(!loia::is_constructible_v<loia::Variant<int, loia::Never>, loia::InPlaceIndexT<1>>);

static_assert(loia::SameAs<loia::ErrorSetUnion<loia::ErrorSet<ErrNotFound, ErrTimeout>, loia::ErrorSet<ErrTimeout, ErrDenied>, ErrWithCode>,
                           loia::ErrorSet<ErrNotFound, ErrTimeout, ErrDenied, ErrWithCode>>);

} // namespace

TEST(VariantImprovementsTest, ReferenceVoidNeverAndNiches) {
    // Pointer-niche Variant<int &, Monostate> and Variant<void, int &>.
    int a = 10;
    int b = 25;
    loia::Variant<loia::Monostate, int &> vref;
    EXPECT_EQ(vref.index(), 0u);
    EXPECT_TRUE(vref.holds<loia::Monostate>());
    EXPECT_EQ(vref.get_if<int &>(), nullptr);

    vref = a;
    EXPECT_EQ(vref.index(), 1u);
    EXPECT_TRUE(vref.holds<int &>());
    ASSERT_NE(vref.get_if<int &>(), nullptr);
    EXPECT_EQ(vref.get_if<int &>(), &a);
    EXPECT_EQ(&vref.get<int &>(), &a);
    vref.get<1>() = 15;
    EXPECT_EQ(a, 15);

    // Rebinding reference alternative does not mutate old referent.
    vref = b;
    EXPECT_EQ(a, 15);
    EXPECT_EQ(&loia::unsafe_get<1>(vref), &b);
    loia::unsafe_get<int &>(vref) = 30;
    EXPECT_EQ(b, 30);

    // Const Variant<..., int &> still yields mutable int & (reference semantics).
    const auto &cvref = vref;
    cvref.get<int &>() = 35;
    EXPECT_EQ(b, 35);

    // Swap pointer-niche variants.
    loia::Variant<loia::Monostate, int &> vempty;
    loia::swap(vref, vempty);
    EXPECT_TRUE(vref.is<0>());
    EXPECT_TRUE(vempty.is<1>());
    EXPECT_EQ(&vempty.as<1>(), &b);

    // Non-niche mixed reference + non-trivial object Variant.
    loia::Variant<int &, loia::String, void> mixed(loia::in_place_type<void>);
    EXPECT_EQ(mixed.index(), 2u);
    EXPECT_TRUE(mixed.holds<void>());
    mixed.get<void>();
    mixed.emplace<loia::String>("hello");
    EXPECT_EQ(mixed.get<loia::String>().view(), "hello");
    mixed.emplace<int &>(a);
    EXPECT_EQ(&mixed.get<0>(), &a);
    mixed.emplace<void>();
    EXPECT_EQ(mixed.index(), 2u);

    // Visiting void passes loia::Void.
    const int visited = mixed.visit(loia::Overloaded{
        [](int &x) { return x; },
        [](const loia::String &s) { return static_cast<int>(s.size()); },
        [](loia::Void) { return -7; },
    });
    EXPECT_EQ(visited, -7);

    // Variant<Never, int> never requires a Never branch in visitors.
    loia::Variant<loia::Never, int> infallible(loia::in_place_index<1>, 42);
    EXPECT_EQ(infallible.index(), 1u);
    EXPECT_EQ(infallible.visit([](int x) { return x * 2; }), 84);
    EXPECT_EQ(infallible.visit_with_index([](int x, auto info) {
        static_assert(info.index == 1);
        static_assert(loia::SameAs<typename decltype(info)::alternative_type, int>);
        return x + static_cast<int>(info);
    }),
              43);
}

TEST(VariantImprovementsTest, VisitWithIndexAndLargeBinaryTree) {
    // Member & free visit_with_index with both deduced and explicit return types.
    loia::Variant<int, double, loia::String> v(loia::String("abc"));
    const loia::usize seen = loia::visit_with_index(
        [](const auto &val, auto info) -> loia::usize {
            constexpr loia::usize kIdx = info;
            if constexpr (kIdx == 2) {
                return kIdx * 100 + val.size();
            } else {
                (void) val;
                return kIdx * 100;
            }
        },
        v);
    EXPECT_EQ(seen, 203u);

    const long explicit_r = v.visit_with_index<long>([](const auto &, auto info) { return static_cast<int>(info.index + 10); });
    EXPECT_EQ(explicit_r, 12L);

    // Lockstep same-index check using visit_with_index + unsafe_get.
    loia::Variant<int, double, loia::String> v2(loia::String("xyz"));
    const bool same_and_eq = v.visit_with_index([&](const auto &lhs, auto info) -> bool {
        if (v2.index() != info.index) return false;
        return lhs == loia::unsafe_get<info.index>(v2);
    });
    EXPECT_FALSE(same_and_eq);
    v2 = loia::String("abc");
    const bool same_and_eq2 = v.visit_with_index([&](const auto &lhs, auto info) -> bool {
        if (v2.index() != info.index) return false;
        return lhs == loia::unsafe_get<info.index>(v2);
    });
    EXPECT_TRUE(same_and_eq2);

    // 128-alternative payload variant (binary-tree union depth 7) and 256-alternative 1-byte empty variant.
    Variant128 big(loia::in_place_index<127>, 999);
    EXPECT_EQ(big.index(), 127u);
    EXPECT_EQ(big.get<127>().payload, 999);
    const int big_sum = big.visit_with_index([](const auto &alt, auto info) { return alt.payload + static_cast<int>(info.index); });
    EXPECT_EQ(big_sum, 1126);
    big.emplace<63>(500);
    EXPECT_EQ(big.index(), 63u);
    EXPECT_EQ(loia::unsafe_get<63>(big).payload, 500);

    EmptyVariant256 ev(loia::in_place_index<255>);
    EXPECT_EQ(ev.index(), 255u);
    EXPECT_EQ(ev.visit_with_index([](const auto &, auto info) { return info.index; }), 255u);
    ev.emplace<0>();
    EXPECT_EQ(ev.index(), 0u);

    // Constexpr evaluation of empty-mode, ptr-niche, void, Never, and visit_with_index.
    constexpr int kConstRes = []() constexpr {
        loia::Variant<loia::Monostate, EmptyA, EmptyB> e(loia::in_place_index<2>);
        loia::Variant<void, int> vi(loia::in_place_index<0>);
        vi.emplace<1>(20);
        int local = 7;
        loia::Variant<int &, loia::Monostate> refv(local);
        refv.get<0>() += 3;
        return static_cast<int>(e.index()) + vi.get<1>() + local;
    }();
    static_assert(kConstRes == 32);
    EXPECT_EQ(kConstRes, 32);
}

TEST(ErrorSetTest, SubsetWideningAndExpectedIntegration) {
    using AllErr = loia::ErrorSet<ErrNotFound, ErrTimeout, ErrDenied, ErrWithCode>;
    using SubErr = loia::ErrorSet<ErrDenied, ErrNotFound>;

    // Single error -> ErrorSet, and subset/reordered ErrorSet -> superset ErrorSet.
    AllErr e1 = ErrTimeout{};
    EXPECT_TRUE(e1.holds<ErrTimeout>());
    EXPECT_EQ(e1, ErrTimeout{});
    EXPECT_NE(e1, ErrDenied{});
    EXPECT_TRUE(AllErr(ErrNotFound{}) < e1);
    EXPECT_TRUE(AllErr(ErrWithCode{1}) < AllErr(ErrWithCode{2}));
    EXPECT_TRUE(AllErr(ErrWithCode{2}) == AllErr(ErrWithCode{2}));
    EXPECT_TRUE(AllErr(ErrNotFound{}) == AllErr(ErrNotFound{}));

    SubErr sub = ErrDenied{};
    AllErr widened = sub;
    EXPECT_TRUE(widened.holds<ErrDenied>());
    EXPECT_EQ(widened.index(), 2u);

    sub = ErrNotFound{};
    widened = sub;
    EXPECT_TRUE(widened.holds<ErrNotFound>());
    EXPECT_EQ(widened.index(), 0u);

    // Payload error propagation inside Expected<int, ErrorSet<...>>.
    auto step_parse = [](bool fail) -> loia::Expected<int, ErrWithCode> {
        if (fail) return loia::err(ErrWithCode{42});
        return 10;
    };
    auto step_auth = [](int v, bool fail) -> loia::Expected<int, SubErr> {
        if (fail) return loia::err(SubErr(ErrDenied{}));
        return v * 2;
    };
    auto pipeline = [&](bool fail_parse, bool fail_auth) -> loia::Expected<int, AllErr> {
        auto r1 = step_parse(fail_parse);
        if (r1.is_err()) return r1;
        auto r2 = step_auth(*r1, fail_auth);
        if (r2.is_err()) return r2;
        return *r2;
    };

    auto ok_res = pipeline(false, false);
    ASSERT_TRUE(ok_res.is_ok());
    EXPECT_EQ(*ok_res, 20);

    auto parse_err = pipeline(true, false);
    ASSERT_TRUE(parse_err.is_err());
    ASSERT_TRUE(parse_err.error().holds<ErrWithCode>());
    EXPECT_EQ(parse_err.error().get<ErrWithCode>().code, 42);

    auto auth_err = pipeline(false, true);
    ASSERT_TRUE(auth_err.is_err());
    EXPECT_TRUE(auth_err.error().holds<ErrDenied>());

    // Move-only error payloads widen cleanly by move.
    loia::ErrorSet<ErrMoveOnly> small_mo(ErrMoveOnly(77));
    loia::ErrorSet<ErrNotFound, ErrMoveOnly> wide_mo = loia::move(small_mo);
    ASSERT_TRUE(wide_mo.holds<ErrMoveOnly>());
    EXPECT_EQ(*wide_mo.get<ErrMoveOnly>().payload, 77);
}

namespace {

struct ThrowingCopyOnFlag {
#if defined(__cpp_exceptions)
    static inline bool throw_copy = false;
#endif
    int v = 0;

    explicit ThrowingCopyOnFlag(int x) noexcept : v(x) {}

    ThrowingCopyOnFlag(const ThrowingCopyOnFlag &o) : v(o.v) {
#if defined(__cpp_exceptions)
        if (throw_copy) throw 99;
#endif
    }

    ThrowingCopyOnFlag &operator=(const ThrowingCopyOnFlag &o) {
#if defined(__cpp_exceptions)
        if (throw_copy) throw 99;
#endif
        v = o.v;
        return *this;
    }

    ThrowingCopyOnFlag(ThrowingCopyOnFlag &&o) noexcept : v(o.v) {}

    ThrowingCopyOnFlag &operator=(ThrowingCopyOnFlag &&o) noexcept {
        v = o.v;
        return *this;
    }
};

struct ObservableEmpty {
    static inline const void *last_ctor_this = nullptr;
    static inline int assign_calls = 0;
    static inline int swap_calls = 0;
#if defined(__cpp_exceptions)
    static inline bool throw_on_int_ctor = false;
#endif

    ObservableEmpty() noexcept = default;
    ObservableEmpty(const ObservableEmpty &) noexcept = default;
    ObservableEmpty(ObservableEmpty &&) noexcept = default;
    ObservableEmpty &operator=(const ObservableEmpty &) noexcept = default;
    ObservableEmpty &operator=(ObservableEmpty &&) noexcept = default;
    ~ObservableEmpty() noexcept = default;

    explicit ObservableEmpty(int) {
#if defined(__cpp_exceptions)
        if (throw_on_int_ctor) throw 77;
#endif
        last_ctor_this = this;
    }

    ObservableEmpty &operator=(int) noexcept {
        ++assign_calls;
        return *this;
    }

    friend void swap(ObservableEmpty &, ObservableEmpty &) noexcept { ++swap_calls; }

    static void reset() noexcept {
        last_ctor_this = nullptr;
        assign_calls = 0;
        swap_calls = 0;
#if defined(__cpp_exceptions)
        throw_on_int_ctor = false;
#endif
    }
};

template <class V, class F>
concept CanMemberVisit = requires(V &&v, F &&f) { loia::forward<V>(v).visit(loia::forward<F>(f)); };

// Member visit and ErrorSet::visit reject incomplete visitors via SFINAE constraints.
static_assert(!CanMemberVisit<loia::Variant<int, loia::String> &, decltype([](int) {})>);
static_assert(!CanMemberVisit<loia::ErrorSet<ErrNotFound, ErrTimeout> &, decltype([](ErrNotFound) {})>);

} // namespace

TEST(VariantReviewRegressionsTest, VoidRefVisitObservableEmptyAndErrorSetSafety) {
    // Visiting Variant<void> returns lvalue const Void & bound to loia::void_v (never a dangling temporary).
    static constexpr loia::Variant<void> vv(loia::in_place_index<0>);
    const loia::Void &vr1 = vv.visit([](const loia::Void &x) noexcept -> const loia::Void & { return x; });
    const loia::Void &vr2 = vv.visit_with_index([](const loia::Void &x, auto) noexcept -> const loia::Void & { return x; });
    EXPECT_EQ(&vr1, &loia::void_v);
    EXPECT_EQ(&vr2, &loia::void_v);

    // Observable empty: active assignment invokes operator=(int) (not throwing ctor), and swap invokes ADL swap.
    ObservableEmpty::reset();
    {
        loia::Variant<ObservableEmpty, void> v1(loia::in_place_index<0>, 1);
        EXPECT_EQ(ObservableEmpty::last_ctor_this, &v1.get<0>());

#if defined(__cpp_exceptions)
        ObservableEmpty::throw_on_int_ctor = true;
#endif
        loia::Variant<ObservableEmpty, void> v2(loia::in_place_index<0>);
        v2.as<0>() = 5;
        EXPECT_EQ(ObservableEmpty::assign_calls, 1);

        // Assigning to Variant<ObservableEmpty, int> when ObservableEmpty is active uses operator=.
        loia::Variant<ObservableEmpty, void> v3(loia::in_place_index<0>);
        loia::swap(v1, v3);
        EXPECT_EQ(ObservableEmpty::swap_calls, 1);
    }

    // ErrorSet<const int> -> ErrorSet<const int, int> preserves exact index 0.
    {
        loia::ErrorSet<const int> src(loia::in_place_index<0>, 7);
        loia::ErrorSet<const int, int> dst = src;
        EXPECT_EQ(dst.index(), 0u);
        EXPECT_EQ(dst.get<0>(), 7);
    }

    // ErrorSet::operator= propagates throwing copy in noexcept and throws instead of terminating.
    {
        loia::ErrorSet<int, ThrowingCopyOnFlag> es(1);
        ThrowingCopyOnFlag src(5);
        static_assert(!noexcept(es = src));
#if defined(__cpp_exceptions)
        ThrowingCopyOnFlag::throw_copy = true;
        EXPECT_THROW(es = src, int);
        EXPECT_TRUE(es.holds<int>());
        EXPECT_EQ(es.get<int>(), 1);
        ThrowingCopyOnFlag::throw_copy = false;
#endif
        es = src;
        ASSERT_TRUE(es.holds<ThrowingCopyOnFlag>());
        EXPECT_EQ(es.get<ThrowingCopyOnFlag>().v, 5);
    }

    // Nothrow comparison contract: vocabulary/sum types require noexcept == and < and are unconditionally noexcept.
    {
        struct ThrowingCmp {
            int v = 0;

            bool operator==(const ThrowingCmp &b) const { return v == b.v; }

            bool operator<(const ThrowingCmp &b) const { return v < b.v; }
        };

        struct ThrowingBoolProxy {
            operator bool() const { return true; }
        };

        struct ThrowingProxyCmp {
            ThrowingBoolProxy operator==(const ThrowingProxyCmp &) const noexcept { return {}; }

            ThrowingBoolProxy operator<(const ThrowingProxyCmp &) const noexcept { return {}; }
        };

        auto has_eq = []<class T>(loia::type_identity<T>) consteval { return requires(const T &a, const T &b) { a == b; }; };
        auto has_lt = []<class T>(loia::type_identity<T>) consteval { return requires(const T &a, const T &b) { a < b; }; };

        static_assert(noexcept(loia::Pair<int, loia::String>{} == loia::Pair<int, loia::String>{}));
        static_assert(noexcept(loia::Pair<int, loia::String>{} < loia::Pair<int, loia::String>{}));
        static_assert(noexcept(loia::Tuple<int, loia::String>{} == loia::Tuple<int, loia::String>{}));
        static_assert(noexcept(loia::Tuple<int, loia::String>{} < loia::Tuple<int, loia::String>{}));
        static_assert(noexcept(loia::Variant<int, loia::String>{} == loia::Variant<int, loia::String>{}));
        static_assert(noexcept(loia::Variant<int, loia::String>{} < loia::Variant<int, loia::String>{}));
        static_assert(noexcept(loia::ErrorSet<int, loia::String>{} == loia::ErrorSet<int, loia::String>{}));
        static_assert(noexcept(loia::ErrorSet<int, loia::String>{} < loia::ErrorSet<int, loia::String>{}));

        static_assert(!has_eq(loia::type_identity<loia::Pair<int, ThrowingCmp>>{}));
        static_assert(!has_lt(loia::type_identity<loia::Pair<int, ThrowingCmp>>{}));
        static_assert(!has_eq(loia::type_identity<loia::Tuple<int, ThrowingCmp>>{}));
        static_assert(!has_lt(loia::type_identity<loia::Tuple<int, ThrowingCmp>>{}));
        static_assert(!has_eq(loia::type_identity<loia::Variant<int, ThrowingCmp>>{}));
        static_assert(!has_lt(loia::type_identity<loia::Variant<int, ThrowingCmp>>{}));
        static_assert(!has_eq(loia::type_identity<loia::ErrorSet<int, ThrowingCmp>>{}));
        static_assert(!has_lt(loia::type_identity<loia::ErrorSet<int, ThrowingCmp>>{}));

        static_assert(!loia::NothrowEqComparable<ThrowingProxyCmp>);
        static_assert(!loia::NothrowLtComparable<ThrowingProxyCmp>);
        static_assert(!has_eq(loia::type_identity<loia::Pair<int, ThrowingProxyCmp>>{}));
        static_assert(!has_lt(loia::type_identity<loia::Variant<int, ThrowingProxyCmp>>{}));

        // Reference-holding Variant/Pair/Tuple must invoke the checked const & comparison overload.
        struct MutableThrowRef {
            int v = 0;

            bool operator==(MutableThrowRef &) {
#if defined(__cpp_exceptions)
                throw 101;
#else
                ADD_FAILURE() << "non-const operator== should not be selected";
                return false;
#endif
            }

            bool operator<(MutableThrowRef &) {
#if defined(__cpp_exceptions)
                throw 102;
#else
                ADD_FAILURE() << "non-const operator< should not be selected";
                return false;
#endif
            }

            bool operator==(const MutableThrowRef &o) const noexcept { return v == o.v; }

            bool operator<(const MutableThrowRef &o) const noexcept { return v < o.v; }
        };

        MutableThrowRef m1{1};
        MutableThrowRef m2{2};
        loia::Variant<MutableThrowRef &> vr1(m1);
        loia::Variant<MutableThrowRef &> vr2(m2);
        EXPECT_FALSE(vr1 == vr2);
        EXPECT_TRUE(vr1 < vr2);

        loia::Pair<MutableThrowRef &, int> pr1{m1, 10};
        loia::Pair<MutableThrowRef &, int> pr2{m2, 10};
        EXPECT_FALSE(pr1 == pr2);
        EXPECT_TRUE(pr1 < pr2);

        loia::Tuple<MutableThrowRef &, int> tr1(m1, 10);
        loia::Tuple<MutableThrowRef &, int> tr2(m2, 10);
        EXPECT_FALSE(tr1 == tr2);
        EXPECT_TRUE(tr1 < tr2);
    }
}
