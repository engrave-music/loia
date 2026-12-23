// Deliberately includes ONLY <loia/*.h> with ZERO C/C++ standard library
// headers and compiles under -fno-exceptions -Wall -Wextra -Wpedantic -Werror.

#include <loia/macros/assert.h>
#include <loia/macros/try.h>

import loia;
import loia.reflect;

namespace zero_std_test {

struct ZeroStdDto {
    loia::i32 count = 0;
    loia::String label{};
    loia::Optional<bool> flag{};
};

struct ZeroStdStrictDto {
    loia::Optional<loia::i32> count{};
    loia::Optional<loia::Json> payload{};
    loia::JsonNullable<loia::i32> nullable_count{};
};

struct ZeroStdFieldStrictDto {
    loia::Optional<loia::i32> strict_val{};
    loia::Optional<loia::i32> loose_val{};
};

} // namespace zero_std_test

namespace loia {

template <>
struct JsonMeta<zero_std_test::ZeroStdStrictDto> {
    static constexpr auto null_policy = JsonNullPolicy::Reject;
};

template <>
struct JsonMeta<zero_std_test::ZeroStdFieldStrictDto> {
    static constexpr auto fields = json_fields(json_field(&zero_std_test::ZeroStdFieldStrictDto::strict_val, json_reject_null));
};

} // namespace loia

namespace {

struct Accum {
    int total = 0;

    int add(int x) noexcept {
        total += x;
        return total;
    }
};

struct Row {
    loia::String name;
    loia::Vec<int> ids;
    loia::Box<int> extra;
};

int g_arena_arr_dtors = 0;

struct ArenaArrObj {
    int val = 7;

    ~ArenaArrObj() noexcept { ++g_arena_arr_dtors; }
};

static_assert(loia::SameAs<loia::types::i32, loia::i32>);
static_assert(loia::SameAs<loia::types::u64, loia::u64>);
static_assert(loia::SameAs<loia::types::usize, loia::usize>);
static_assert(loia::SameAs<loia::types::f64, loia::f64>);

static_assert(loia::TriviallyRelocatable<loia::Box<int>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::Box<int>>>);
static_assert(sizeof(loia::Optional<loia::Box<int>>) == sizeof(void *));
static_assert(loia::TriviallyRelocatable<loia::Arc<int>>);
static_assert(loia::TriviallyRelocatable<loia::Weak<int>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::Arc<int>>>);
static_assert(sizeof(loia::Optional<loia::Arc<int>>) == sizeof(loia::Arc<int>));
static_assert(loia::TriviallyRelocatable<loia::Variant<int, loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::Tuple<int, loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::Ring<int>>);
static_assert(loia::TriviallyRelocatable<loia::HashMap<loia::String, int>>);
static_assert(loia::TriviallyRelocatable<loia::SegmentedHashMap<loia::String, int>>);
static_assert(loia::TriviallyRelocatable<loia::BTreeMap<int, loia::String>>);
static_assert(loia::TriviallyRelocatable<loia::FlatSet<int>>);
static_assert(loia::TriviallyRelocatable<loia::IoError>);
static_assert(loia::TriviallyRelocatable<loia::fs::DirEntry>);
static_assert(loia::TriviallyRelocatable<loia::Optional<int &>>);
static_assert(sizeof(loia::Optional<int &>) == sizeof(void *));
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::FnRef<int(int) noexcept>>>);
static_assert(sizeof(loia::Optional<loia::FnRef<int(int) noexcept>>) == 2 * sizeof(void *));
template <class T>
concept CanExplicitBool = requires(const T &x) { static_cast<bool>(x); };

static_assert(!CanExplicitBool<loia::Optional<bool>>);
static_assert(!CanExplicitBool<loia::Expected<bool, int>>);
static_assert(loia::TriviallyRelocatable<loia::Vec<int>>);
static_assert(loia::TriviallyRelocatable<loia::String>);
static_assert(loia::TriviallyRelocatable<loia::SmallVec<loia::String, 4>>);
static_assert(loia::TriviallyRelocatable<Row>);
static_assert(loia::TriviallyRelocatable<loia::Arena>);
static_assert(loia::TriviallyRelocatable<loia::OffsetAlloc>);
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::OffsetAlloc>>);
static_assert(sizeof(loia::Optional<loia::OffsetAlloc>) == 8);
static_assert(loia::TriviallyRelocatable<loia::OffsetAllocator>);
static_assert(loia::TriviallyRelocatable<loia::Json>);
static_assert(loia::TriviallyRelocatable<loia::JsonArray>);
static_assert(loia::TriviallyRelocatable<loia::JsonObject>);
static_assert(sizeof(loia::Json) == 32);
static_assert(!loia::is_constructible_v<loia::Json, int *>);
static_assert(loia::SameAs<loia::MakeIndexSeq<3>, loia::IndexSeq<0, 1, 2>>);
static_assert(loia::CharconvInt<loia::i32> && loia::CharconvInt<loia::u64> && !loia::CharconvInt<bool> && !loia::CharconvInt<char>);
static_assert(loia::CharconvFloat<loia::f32> && loia::CharconvFloat<loia::f64> && !loia::CharconvFloat<loia::i32>);
static_assert(loia::CharconvNumber<loia::i64> && loia::CharconvNumber<loia::f64>);

constexpr int zero_std_switch(int v) noexcept {
    switch (v & 1) {
        case 0: return 10;
        case 1: return 20;
        default: loia::unreachable();
    }
}

static_assert(zero_std_switch(1) == 20);

struct ThrowCmp {
    int v = 0;

    bool operator==(const ThrowCmp &b) const { return v == b.v; }

    bool operator<(const ThrowCmp &b) const { return v < b.v; }
};

struct NoEq {
    int v = 0;
};

struct ThrowingBoolProxy {
    bool value = false;

    operator bool() const { return value; }
};

struct ThrowingBoolCmp {
    int v = 0;

    ThrowingBoolProxy operator==(const ThrowingBoolCmp &b) const noexcept { return {v == b.v}; }

    ThrowingBoolProxy operator<(const ThrowingBoolCmp &b) const noexcept { return {v < b.v}; }
};

struct ThrowHash {
    loia::u64 operator()(int k) const { return loia::hash_u64(static_cast<loia::u64>(k)); }
};

struct ThrowingU64Proxy {
    loia::u64 value = 0;

    operator loia::u64() const { return value; }
};

struct ThrowingU64Hash {
    ThrowingU64Proxy operator()(int k) const noexcept { return {loia::hash_u64(static_cast<loia::u64>(k))}; }
};

struct ThrowEq {
    bool operator()(int a, int b) const { return a == b; }
};

struct ThrowLess {
    bool operator()(int a, int b) const { return a < b; }
};

struct RecNode {
    int value = 0;
    loia::Vec<loia::Box<RecNode>> kids{};

    bool operator==(const RecNode &) const noexcept = default;
};

struct IncompleteFwd;
[[maybe_unused]] void takes_incomplete_containers(loia::Vec<IncompleteFwd> *, loia::Optional<IncompleteFwd> *,
                                                  loia::BTreeMap<IncompleteFwd, IncompleteFwd> *, loia::HashMap<int, IncompleteFwd> *);

template <class T>
concept HasEq = requires(const T &a, const T &b) {
    a == b;
    a != b;
};

template <class T>
concept HasLt = requires(const T &a, const T &b) {
    a < b;
    a <= b;
    a > b;
    a >= b;
};

template <class T>
consteval bool eq_is_nothrow() {
    return noexcept(loia::declval<const T &>() == loia::declval<const T &>()) &&
           noexcept(loia::declval<const T &>() != loia::declval<const T &>());
}

template <class T>
consteval bool ord_is_nothrow() {
    return noexcept(loia::declval<const T &>() < loia::declval<const T &>()) &&
           noexcept(loia::declval<const T &>() <= loia::declval<const T &>()) &&
           noexcept(loia::declval<const T &>() > loia::declval<const T &>()) &&
           noexcept(loia::declval<const T &>() >= loia::declval<const T &>());
}

template <class Comp>
concept CanSortWith = requires(int *p, Comp c) { loia::sort(p, p, c); };

template <class Comp>
concept CanLowerBoundWith = requires(int *p, Comp c) { loia::lower_bound(p, p, 0, c); };

template <class Eq>
concept CanEqualWith = requires(int *p, Eq eq) { loia::equal(p, p, p, p, eq); };

static_assert(eq_is_nothrow<loia::Pair<int, loia::String>>() && ord_is_nothrow<loia::Pair<int, loia::String>>());
static_assert(!HasEq<loia::Pair<int, ThrowCmp>> && !HasLt<loia::Pair<int, ThrowCmp>>);
static_assert(!HasEq<loia::Pair<int, NoEq>> && !HasLt<loia::Pair<int, NoEq>>);
static_assert(!HasEq<loia::Pair<int, ThrowingBoolCmp>> && !HasLt<loia::Pair<int, ThrowingBoolCmp>>);
static_assert(eq_is_nothrow<loia::Tuple<int, loia::String>>() && ord_is_nothrow<loia::Tuple<int, loia::String>>());
static_assert(!HasEq<loia::Tuple<int, ThrowCmp>> && !HasLt<loia::Tuple<int, ThrowCmp>>);
static_assert(eq_is_nothrow<loia::Optional<loia::String>>() && !HasEq<loia::Optional<ThrowCmp>> && !HasEq<loia::Optional<NoEq>>);
static_assert(eq_is_nothrow<loia::Expected<int, loia::IoError>>() && !HasEq<loia::Expected<int, ThrowCmp>>);
static_assert(!HasEq<loia::Expected<ThrowCmp, int>> && !HasEq<loia::Expected<NoEq, int>>);
static_assert(eq_is_nothrow<loia::Variant<int, loia::String>>() && ord_is_nothrow<loia::Variant<int, loia::String>>());
static_assert(!HasEq<loia::Variant<int, ThrowCmp>> && !HasLt<loia::Variant<int, ThrowCmp>>);
static_assert(eq_is_nothrow<loia::ErrorSet<int, loia::IoError>>() && !HasEq<loia::ErrorSet<int, ThrowCmp>>);
static_assert(eq_is_nothrow<loia::Box<int>>() && !HasEq<loia::Box<ThrowCmp>> && !HasEq<loia::Box<NoEq>>);
static_assert(eq_is_nothrow<loia::Array<int, 4>>() && ord_is_nothrow<loia::Array<int, 4>>());
static_assert(!HasEq<loia::Array<ThrowCmp, 4>> && !HasLt<loia::Array<ThrowCmp, 4>>);
static_assert(!HasEq<loia::Array<NoEq, 4>> && !HasLt<loia::Array<NoEq, 4>>);
static_assert(eq_is_nothrow<loia::Vec<loia::String>>() && ord_is_nothrow<loia::Vec<loia::String>>());
static_assert(!HasEq<loia::Vec<ThrowCmp>> && !HasLt<loia::Vec<ThrowCmp>>);
static_assert(!HasEq<loia::Vec<NoEq>> && !HasLt<loia::Vec<NoEq>>);
static_assert(eq_is_nothrow<loia::SmallVec<loia::String, 4>>() && ord_is_nothrow<loia::SmallVec<loia::String, 4>>());
static_assert(!HasEq<loia::SmallVec<ThrowCmp, 4>> && !HasLt<loia::SmallVec<ThrowCmp, 4>>);
static_assert(eq_is_nothrow<loia::Ring<int>>() && !HasEq<loia::Ring<ThrowCmp>> && !HasEq<loia::Ring<NoEq>>);
static_assert(eq_is_nothrow<loia::FlatSet<int>>() && ord_is_nothrow<loia::FlatSet<int>>());
static_assert(eq_is_nothrow<loia::FlatMap<int, loia::String>>() && ord_is_nothrow<loia::FlatMap<int, loia::String>>());
static_assert(!HasEq<loia::FlatMap<int, ThrowCmp>> && !HasLt<loia::FlatMap<int, ThrowCmp>>);
static_assert(eq_is_nothrow<loia::BTreeMap<int, loia::String>>() && ord_is_nothrow<loia::BTreeMap<int, loia::String>>());
static_assert(!HasEq<loia::BTreeMap<int, ThrowCmp>> && !HasLt<loia::BTreeMap<int, ThrowCmp>>);
static_assert(eq_is_nothrow<loia::BTreeSet<loia::String>>() && ord_is_nothrow<loia::BTreeSet<loia::String>>());
static_assert(eq_is_nothrow<loia::HashMap<loia::String, int>>() && !HasEq<loia::HashMap<int, ThrowCmp>>);
static_assert(!HasEq<loia::HashMap<int, NoEq>>);
static_assert(eq_is_nothrow<loia::HashSet<loia::String>>());
static_assert(eq_is_nothrow<loia::SegmentedHashMap<loia::String, int>>() && !HasEq<loia::SegmentedHashMap<int, ThrowCmp>>);
static_assert(eq_is_nothrow<loia::SegmentedHashSet<loia::String>>());
static_assert(loia::NothrowEqComparable<RecNode> && eq_is_nothrow<RecNode>());

static_assert(noexcept(loia::Less{}(1, 2)));
static_assert(!loia::NothrowBinaryPredicate<const loia::Less, const ThrowCmp &>);
static_assert(!loia::NothrowBinaryPredicate<const loia::EqualTo<ThrowCmp>, const ThrowCmp &>);
static_assert(!loia::NothrowBinaryPredicate<const ThrowLess, const int &>);
static_assert(!loia::NothrowBinaryPredicate<const ThrowEq, const int &>);
static_assert(!loia::NothrowHasher<const ThrowHash, const int &>);
static_assert(!loia::NothrowHasher<const ThrowingU64Hash, const int &>);
static_assert(loia::NothrowHasher<const loia::Hash<int>, const int &>);

static_assert(!CanSortWith<decltype([](int a, int b) { return a < b; })>);
static_assert(CanSortWith<decltype([](int a, int b) noexcept { return a < b; })>);
static_assert(!CanLowerBoundWith<decltype([](int a, int b) { return a < b; })>);
static_assert(CanLowerBoundWith<decltype([](int a, int b) noexcept { return a < b; })>);
static_assert(!CanEqualWith<decltype([](int a, int b) { return a == b; })>);
static_assert(CanEqualWith<decltype([](int a, int b) noexcept { return a == b; })>);

// SFINAE-friendly monadic constraints across Optional and Expected specializations.
template <class T, class F>
concept CanAndThen = requires(T &&t, F &&f) { loia::forward<T>(t).and_then(loia::forward<F>(f)); };

template <class T, class F>
concept CanOrElse = requires(T &&t, F &&f) { loia::forward<T>(t).or_else(loia::forward<F>(f)); };

template <class T, class F>
concept CanTransform = requires(T &&t, F &&f) { loia::forward<T>(t).transform(loia::forward<F>(f)); };

template <class T, class F>
concept CanTransformError = requires(T &&t, F &&f) { loia::forward<T>(t).transform_error(loia::forward<F>(f)); };

// Optional<T>
static_assert(!CanAndThen<loia::Optional<int> &, int>);
static_assert(!CanAndThen<loia::Optional<int> &, decltype([](int) { return 1; })>);
static_assert(CanAndThen<loia::Optional<int> &, decltype([](int v) { return loia::Optional<double>(v); })>);
static_assert(!CanOrElse<loia::Optional<int> &, decltype([]() { return 1; })>);
static_assert(!CanOrElse<loia::Optional<int> &, decltype([]() { return loia::Optional<double>{}; })>);
static_assert(!CanOrElse<loia::Optional<int> &, decltype([](int) { return loia::Optional<int>{}; })>);
static_assert(CanOrElse<loia::Optional<int> &, decltype([]() { return loia::Optional<int>{}; })>);
static_assert(!CanTransform<loia::Optional<int> &, int>);
static_assert(!CanTransform<loia::Optional<int> &, decltype([](int &v) -> int && { return loia::move(v); })>);
static_assert(!CanTransform<loia::Optional<int> &, decltype([](int) { return loia::nullopt; })>);
static_assert(CanTransform<loia::Optional<int> &, decltype([](int v) { return v + 1; })>);
static_assert(CanTransform<loia::Optional<int> &, decltype([](int) {})>);
static_assert(CanTransform<loia::Optional<int> &, decltype([](int &v) -> int & { return v; })>);

// Optional<T &>, Optional<void>, Optional<Box<T>>, Optional<Arc<T>>, Optional<FnRef>, Optional<OffsetAlloc>
static_assert(!CanAndThen<loia::Optional<int &> &, decltype([](int &) { return 1; })>);
static_assert(CanAndThen<loia::Optional<int &> &, decltype([](int &v) { return loia::Optional<int>(v); })>);
static_assert(!CanOrElse<loia::Optional<int &> &, decltype([]() { return loia::Optional<int>{}; })>);
static_assert(CanOrElse<loia::Optional<int &> &, decltype([]() { return loia::Optional<int &>{}; })>);
static_assert(!CanTransform<loia::Optional<int &> &, decltype([](int &v) -> int && { return loia::move(v); })>);
static_assert(CanTransform<loia::Optional<int &> &, decltype([](int &v) -> int & { return v; })>);

static_assert(!CanAndThen<loia::Optional<void> &, decltype([]() { return 1; })>);
static_assert(!CanAndThen<loia::Optional<void> &, decltype([](int) { return loia::Optional<int>{}; })>);
static_assert(CanAndThen<loia::Optional<void> &, decltype([]() { return loia::Optional<int>{}; })>);
static_assert(!CanOrElse<loia::Optional<void> &, decltype([]() { return loia::Optional<int>{}; })>);
static_assert(CanOrElse<loia::Optional<void> &, decltype([]() { return loia::Optional<void>{}; })>);
static_assert(!CanTransform<loia::Optional<void> &, decltype([](int) { return 1; })>);
static_assert(CanTransform<loia::Optional<void> &, decltype([]() { return 1; })>);

static_assert(!CanAndThen<loia::Optional<loia::Box<int>> &, decltype([](loia::Box<int> &) { return 1; })>);
static_assert(CanAndThen<loia::Optional<loia::Box<int>> &, decltype([](loia::Box<int> &b) { return loia::Optional<int>(*b); })>);
static_assert(!CanOrElse<loia::Optional<loia::Box<int>> &&, decltype([]() { return 1; })>);
static_assert(CanOrElse<loia::Optional<loia::Box<int>> &&, decltype([]() { return loia::Optional<loia::Box<int>>{}; })>);
static_assert(
    !CanTransform<loia::Optional<loia::Box<int>> &, decltype([](loia::Box<int> &b) -> loia::Box<int> && { return loia::move(b); })>);
static_assert(CanTransform<loia::Optional<loia::Box<int>> &, decltype([](loia::Box<int> &b) { return *b; })>);

static_assert(!CanAndThen<loia::Optional<loia::Arc<int>> &, decltype([](loia::Arc<int> &) { return 1; })>);
static_assert(CanAndThen<loia::Optional<loia::Arc<int>> &, decltype([](loia::Arc<int> &a) { return loia::Optional<int>(*a); })>);
static_assert(!CanOrElse<const loia::Optional<loia::Arc<int>> &, decltype([]() { return 1; })>);
static_assert(CanOrElse<const loia::Optional<loia::Arc<int>> &, decltype([]() { return loia::Optional<loia::Arc<int>>{}; })>);
static_assert(!CanTransform<loia::Optional<loia::Arc<int>> &, int>);
static_assert(CanTransform<loia::Optional<loia::Arc<int>> &, decltype([](loia::Arc<int> &a) { return *a; })>);

static_assert(!CanAndThen<loia::Optional<loia::FnRef<int()>> &, decltype([](loia::FnRef<int()>) { return 1; })>);
static_assert(CanAndThen<loia::Optional<loia::FnRef<int()>> &, decltype([](loia::FnRef<int()> fn) { return loia::Optional<int>(fn()); })>);
static_assert(!CanOrElse<loia::Optional<loia::FnRef<int()>> &, decltype([]() { return 1; })>);
static_assert(CanOrElse<loia::Optional<loia::FnRef<int()>> &, decltype([]() { return loia::Optional<loia::FnRef<int()>>{}; })>);
static_assert(!CanTransform<loia::Optional<loia::FnRef<int()>> &, int>);
static_assert(CanTransform<loia::Optional<loia::FnRef<int()>> &, decltype([](loia::FnRef<int()> fn) { return fn(); })>);

static_assert(!CanAndThen<loia::Optional<loia::OffsetAlloc> &, decltype([](loia::OffsetAlloc) { return 1; })>);
static_assert(
    CanAndThen<loia::Optional<loia::OffsetAlloc> &, decltype([](loia::OffsetAlloc a) { return loia::Optional<loia::u32>(a.offset()); })>);
static_assert(!CanOrElse<loia::Optional<loia::OffsetAlloc> &, decltype([]() { return 1; })>);
static_assert(CanOrElse<loia::Optional<loia::OffsetAlloc> &, decltype([]() { return loia::Optional<loia::OffsetAlloc>{}; })>);
static_assert(!CanTransform<loia::Optional<loia::OffsetAlloc> &, int>);
static_assert(CanTransform<loia::Optional<loia::OffsetAlloc> &, decltype([](loia::OffsetAlloc a) { return a.offset(); })>);

// Expected<T, E>, Expected<void, E>, Expected<T &, E> (including E = void and E = Never)
static_assert(!CanAndThen<loia::Expected<int, int> &, decltype([](int) { return 1; })>);
static_assert(!CanAndThen<loia::Expected<int, int> &, decltype([](int) { return loia::Expected<double, bool>(1.0); })>);
static_assert(CanAndThen<loia::Expected<int, int> &, decltype([](int v) { return loia::Expected<double, int>(v); })>);
static_assert(CanAndThen<loia::Expected<int, loia::Never> &, decltype([](int v) { return loia::Expected<double, bool>(v); })>);

static_assert(!CanOrElse<loia::Expected<int, int> &, decltype([](int) { return 1; })>);
static_assert(!CanOrElse<loia::Expected<int, int> &, decltype([](int) { return loia::Expected<double, bool>(1.0); })>);
static_assert(CanOrElse<loia::Expected<int, int> &, decltype([](int) { return loia::Expected<int, bool>(1); })>);
static_assert(!CanOrElse<loia::Expected<int, void> &, decltype([](int) { return loia::Expected<int, bool>(1); })>);
static_assert(CanOrElse<loia::Expected<int, void> &, decltype([]() { return loia::Expected<int, bool>(1); })>);
static_assert(!CanOrElse<loia::Expected<int, loia::Never> &, decltype([]() { return loia::Expected<int, bool>(1); })>);

static_assert(!CanTransform<loia::Expected<int, int> &, int>);
static_assert(!CanTransform<loia::Expected<int, int> &, decltype([](int &v) -> int && { return loia::move(v); })>);
static_assert(!CanTransform<loia::Expected<int, int> &, decltype([](int) { return loia::ok(); })>);
static_assert(!CanTransform<loia::Expected<int, int> &, decltype([](int v) { return loia::ok(v); })>);
static_assert(!CanTransform<loia::Expected<int, int> &, decltype([](int v) { return loia::err(v); })>);
static_assert(CanTransform<loia::Expected<int, int> &, decltype([](int v) { return v + 1; })>);
static_assert(CanTransform<loia::Expected<int, int> &, decltype([](int) {})>);
static_assert(CanTransform<loia::Expected<int, int> &, decltype([](int &v) -> int & { return v; })>);

static_assert(!CanTransformError<loia::Expected<int, int> &, int>);
static_assert(!CanTransformError<loia::Expected<int, int> &, decltype([](int &e) -> int & { return e; })>);
static_assert(CanTransformError<loia::Expected<int, int> &, decltype([](int e) { return e + 1; })>);
static_assert(CanTransformError<loia::Expected<int, int> &, decltype([](int) {})>);
static_assert(!CanTransformError<loia::Expected<int, void> &, decltype([](int) { return 1; })>);
static_assert(CanTransformError<loia::Expected<int, void> &, decltype([]() { return 1; })>);
static_assert(!CanTransformError<loia::Expected<int, loia::Never> &, decltype([]() { return 1; })>);

static_assert(!CanAndThen<loia::Expected<void, int> &, decltype([]() { return 1; })>);
static_assert(!CanAndThen<loia::Expected<void, int> &, decltype([]() { return loia::Expected<int, bool>(1); })>);
static_assert(CanAndThen<loia::Expected<void, int> &, decltype([]() { return loia::Expected<int, int>(1); })>);
static_assert(!CanOrElse<loia::Expected<void, int> &, decltype([](int) { return loia::Expected<int, bool>(1); })>);
static_assert(CanOrElse<loia::Expected<void, int> &, decltype([](int) { return loia::Expected<void, bool>{}; })>);
static_assert(CanOrElse<loia::Expected<void, void> &, decltype([]() { return loia::Expected<void, bool>{}; })>);

static_assert(!CanAndThen<loia::Expected<int &, int> &, decltype([](int &) { return 1; })>);
static_assert(!CanAndThen<loia::Expected<int &, int> &, decltype([](int &) { return loia::Expected<int, bool>(1); })>);
static_assert(CanAndThen<loia::Expected<int &, int> &, decltype([](int &v) { return loia::Expected<int, int>(v); })>);
static_assert(!CanOrElse<loia::Expected<int &, int> &, decltype([](int) { return loia::Expected<int, bool>(1); })>);
static_assert(CanOrElse<loia::Expected<int &, int> &, decltype([](int) { return loia::Expected<int &, bool>(loia::err(false)); })>);
static_assert(!CanTransform<loia::Expected<int &, int> &, decltype([](int &v) -> int && { return loia::move(v); })>);
static_assert(CanTransform<loia::Expected<int &, int> &, decltype([](int &v) -> int & { return v; })>);

// Class-head type-kind constraints (SFINAE-friendly without breaking incomplete types).
struct IncompleteFwd;

template <class T>
concept CanFormBox = requires { typename loia::Box<T>; };

template <class T>
concept CanFormArc = requires { typename loia::Arc<T>; };

template <class T>
concept CanFormWeak = requires { typename loia::Weak<T>; };

template <class T, loia::usize N>
concept CanFormSmallVec = requires { typename loia::SmallVec<T, N>; };

template <class T>
concept CanFormOk = requires { typename loia::Ok<T>; };

template <class... Ts>
concept CanFormVariant = requires { typename loia::Variant<Ts...>; };

template <class... Es>
concept CanFormErrorSet = requires { typename loia::ErrorSet<Es...>; };

template <class... Items>
concept CanFormErrorSetUnion = requires { typename loia::ErrorSetUnion<Items...>; };

static_assert(CanFormBox<int> && CanFormBox<const int> && CanFormBox<IncompleteFwd>);
static_assert(!CanFormBox<void> && !CanFormBox<const void> && !CanFormBox<int &> && !CanFormBox<int &&> && !CanFormBox<int[2]> &&
              !CanFormBox<int[]> && !CanFormBox<void()>);

static_assert(CanFormArc<int> && CanFormArc<const int> && CanFormArc<IncompleteFwd>);
static_assert(!CanFormArc<void> && !CanFormArc<int &> && !CanFormArc<int &&> && !CanFormArc<int[2]> && !CanFormArc<void()>);

static_assert(CanFormWeak<int> && CanFormWeak<const int> && CanFormWeak<IncompleteFwd>);
static_assert(!CanFormWeak<void> && !CanFormWeak<int &> && !CanFormWeak<int &&> && !CanFormWeak<int[2]> && !CanFormWeak<void()>);

static_assert(CanFormSmallVec<int, 1> && CanFormSmallVec<IncompleteFwd, 4> && !CanFormSmallVec<int, 0>);

static_assert(CanFormOk<int> && CanFormOk<const int> && CanFormOk<IncompleteFwd>);
static_assert(!CanFormOk<void> && !CanFormOk<const void> && !CanFormOk<int &> && !CanFormOk<int &&> && !CanFormOk<void()>);

static_assert(CanFormVariant<int> && CanFormVariant<void> && CanFormVariant<int &> && CanFormVariant<int, loia::Never> &&
              CanFormVariant<IncompleteFwd>);
static_assert(!CanFormVariant<> && !CanFormVariant<loia::Never> && !CanFormVariant<loia::Never, const loia::Never> &&
              !CanFormVariant<const void> && !CanFormVariant<int &&> && !CanFormVariant<int[2]> && !CanFormVariant<void()>);

static_assert(CanFormErrorSet<int> && CanFormErrorSet<int, double> && CanFormErrorSet<IncompleteFwd>);
static_assert(!CanFormErrorSet<> && !CanFormErrorSet<int, int> && !CanFormErrorSet<void> && !CanFormErrorSet<int &> &&
              !CanFormErrorSet<int &&> && !CanFormErrorSet<loia::Never> && !CanFormErrorSet<int[2]> && !CanFormErrorSet<void()>);

static_assert(CanFormErrorSetUnion<int, int> &&
              loia::SameAs<loia::ErrorSetUnion<loia::ErrorSet<int, double>, loia::ErrorSet<double, bool>, char>,
                           loia::ErrorSet<int, double, bool, char>>);
static_assert(!CanFormErrorSetUnion<> && !CanFormErrorSetUnion<void>);

struct IncompleteHolder {
    loia::Optional<loia::Box<IncompleteFwd>> opt_box;
    loia::Optional<loia::Arc<IncompleteFwd>> opt_arc;
    loia::Weak<IncompleteFwd> weak;
    loia::Optional<IncompleteFwd &> opt_ref;
    loia::Variant<IncompleteFwd> *var_ptr = nullptr;
    loia::ErrorSet<IncompleteFwd> *err_ptr = nullptr;
    loia::SmallVec<IncompleteFwd, 4> *svec_ptr = nullptr;
    loia::Ok<IncompleteFwd> *ok_ptr = nullptr;

    ~IncompleteHolder() noexcept;
};

struct IncompleteFwd {
    int v = 0;
};

IncompleteHolder::~IncompleteHolder() noexcept = default;

struct AccTrait {
    struct VTable {
        int (*read)(const void *) noexcept;
        void (*add)(void *, int) noexcept;

        template <class T>
            requires requires(const T &c, T &m, int d) {
                { c.read() } noexcept -> loia::SameAs<int>;
                { m.add(d) } noexcept -> loia::SameAs<void>;
            }
        static consteval VTable make() noexcept {
            return {
                [](const void *p) noexcept -> int { return static_cast<const T *>(p)->read(); },
                [](void *p, int d) noexcept { static_cast<T *>(p)->add(d); },
            };
        }
    };

    struct Interface {
        int read(this const auto &self) noexcept { return self.vtable()->read(self.data()); }

        void add(this loia::DynMutable auto &&self, int d) noexcept { self.vtable()->add(self.data(), d); }
    };
};

} // namespace

namespace {

template <class A, class B>
concept CanCheckedAdd = requires(A a, B b) { loia::checked_add(a, b); };

static_assert(!CanCheckedAdd<bool, bool> && !CanCheckedAdd<int, unsigned>);
static_assert(loia::has_unique_object_representations<loia::u32>::value);
struct Padded {
    loia::u8 tag;
    loia::u32 value;
};
static_assert(!loia::has_unique_object_representations_v<Padded>);

static_assert(*loia::checked_add(20, 22) == 42);
static_assert(!loia::checked_add(2147483647, 1));
static_assert(!loia::checked_sub(-2147483647 - 1, 1));
static_assert(!loia::checked_sub(0u, 1u));
static_assert(!loia::checked_mul(-2147483647 - 1, -1));
static_assert(*loia::checked_add<loia::u8>(300u, -45) == 255);
static_assert(!loia::checked_add<loia::u8>(300u, -44));
static_assert(*loia::checked_sub<loia::i16>(1u, 32769u) == -32768);
static_assert(!loia::checked_mul<loia::i16>(65537, 2u));
static_assert(*loia::checked_mul<loia::i64>(65536u, 65536u) == 4294967296LL);

static_assert(sizeof(loia::SplitMix64) == sizeof(loia::u64));
static_assert(loia::is_trivially_copyable_v<loia::SplitMix64>);
static_assert([] {
    loia::SplitMix64 rng{};
    if (rng.uniform_u64(1) != 0 || rng.state != 0) return false;
    return rng.uniform_u64(10) == 8 && rng.state == 0x9e3779b97f4a7c15ULL;
}());

} // namespace

int main() {
    loia::u64 operand = 42;
    loia::bench::do_not_optimize(operand);
    loia::u64 block[32]{};
    loia::bench::do_not_optimize(block);
    loia::bench::clobber_memory();
    if (loia::checked_mul(operand, operand).value() != 1764) return 1;

    loia::StrView sv = "engrave::base";
    const loia::Optional<loia::usize> pos = sv.find("base");
    if (!sv.starts_with("engrave") || !pos || *pos != 9) return 1;
    if (sv.slice(0, 7) != "engrave") return 1;
    const loia::Span<const char> sv_span(sv);
    if (sv_span.size() != sv.size() || sv_span[0] != 'e') return 93;

    loia::Array<int, 5> arr = {5, 1, 4, 2, 3};
    loia::sort(arr.begin(), arr.end());
    loia::Span<const int> sp = arr;
    if (sp.front() != 1 || sp.back() != 5) return 2;
    loia::Optional<int &> arr_elem = arr.get(2);
    if (!arr_elem || *arr_elem != 3 || arr.get(9).has_value()) return 94;

    loia::Array<int, 5> arr2 = {5, 1, 4, 2, 3};
    loia::Array<int, 5> scratch{};
    loia::stable_sort(arr2.begin(), arr2.end(), scratch.begin());
    if (arr2.front() != 1 || arr2.back() != 5) return 8;

    loia::Array<int, 4> arr3 = {4, 2, 3, 1};
    loia::insertion_sort(arr3.begin(), arr3.end());
    if (arr3.front() != 1 || arr3.back() != 4) return 9;

    int x = 1;
    int y = 2;
    if (loia::Less{}(&x, &y) == loia::Less{}(&y, &x)) return 10;

    loia::Optional<int> opt = 21;
    auto doubled = opt.transform([](int v) { return v * 2; });
    if (!doubled || doubled.value() != 42) return 3;
    opt = {};
    if (opt.has_value()) return 11;

    // v0.7.0 Optional<T &> & Expected<T &, E> & is_ok()/is_err()/loia::err().
    int ref_target = 5;
    loia::Optional<int &> opt_ref = ref_target;
    if (!opt_ref || &(*opt_ref) != &ref_target) return 70;
    *opt_ref = 7;
    if (ref_target != 7) return 71;
    opt_ref.reset();
    if (opt_ref.has_value()) return 72;

    loia::Expected<int &, int> exp_ref = ref_target;
    if (!exp_ref.is_ok() || exp_ref.is_err() || &(*exp_ref) != &ref_target) return 73;
    loia::Expected<int &, int> exp_ref_err = loia::err(9);
    if (exp_ref_err.is_ok() || !exp_ref_err.is_err() || exp_ref_err.error() != 9) return 74;

    loia::Expected<int, int> exp = 10;
    auto next = exp.and_then([](int v) { return loia::Expected<int, int>(v + 5); });
    if (!next.is_ok() || next.value() != 15) return 4;

    loia::Expected<void, int> vexp = loia::err(7);
    if (vexp.is_ok() || !vexp.is_err() || vexp.error() != 7) return 5;

    Accum acc;
    loia::FnRef<int(int) noexcept> cb(loia::nontype<&Accum::add>, acc);
    if (cb(8) != 8 || cb(4) != 12) return 6;
    loia::Optional<loia::FnRef<int(int) noexcept>> opt_cb;
    if (opt_cb.has_value()) return 75;
    opt_cb = cb;
    if (!opt_cb || (*opt_cb)(3) != 15) return 76;

    loia::ignore = x;
    int slot = 0;
    loia::construct_at(&slot, 99);
    if (slot != 99) return 12;
    loia::destroy_at(&slot);

    int deferred = 0;
    {
        loia::Defer d([&] { deferred = 1; });
    }
    if (deferred != 1) return 7;

    // Non-null deep-const Box<T> + Box<const T> + Optional<Box<T>> + try_make_box.
    auto box = loia::make_box<int>(123);
    const loia::Box<int> &cbox = box;
    static_assert(loia::SameAs<decltype(*cbox), const int &>);
    if (*cbox != 123) return 13;
    auto const_box = loia::make_box<const int>(321);
    if (*const_box != 321) return 95;
    loia::Optional<loia::Box<int>> opt_box = loia::try_make_box<int>(456);
    if (!opt_box || **opt_box != 456) return 77;

    loia::Vec<int> vec;
    vec.push_back(10);
    vec.push_back(15);
    vec.push_back(20);
    vec.push_back(25);
    vec.retain([](int v) noexcept { return v >= 15; });
    const loia::usize erased = vec.erase_if([](int v) noexcept { return v == 20; });
    if (erased != 1 || vec.size() != 2 || vec[1] != 25) return 14;
    loia::Optional<int &> vec_ref = vec.get(1);
    if (!vec_ref || *vec_ref != 25 || vec.get(99).has_value()) return 78;

    loia::SmallVec<int, 4> svec;
    svec.push_back(1);
    svec.push_back(2);
    if (svec.size() != 2 || svec.back() != 2) return 15;

    loia::String str("hello");
    str.append(" world");
    if (str.view() != "hello world") return 16;
    loia::String rep = loia::String::repeated('x', 4);
    rep.append_repeated('y', 2);
    if (rep.view() != "xxxxyy") return 79;

    loia::String formatted = loia::format("v={} hex={:02x}", 42, 0x0a);
    if (formatted.view() != "v=42 hex=0a") return 17;
    if (loia::format("{}", 0.1f).view() != "0.1") return 96;

    const loia::TimePoint t0 = loia::SteadyClock::now();
    loia::this_thread::sleep_for(loia::Duration::ms(1));
    const loia::TimePoint t1 = loia::SteadyClock::now();
    if (t1 < t0) return 18;

    const loia::SystemTime sys_now = loia::SystemClock::now();
    if (sys_now.since_unix_epoch().as_ns() <= 0) return 80;

    struct SyncState {
        bool ready = false;
    };

    loia::Mutex<SyncState> mtx;
    loia::CondVar cv;
    loia::OnceFlag once;
    int once_count = 0;
    {
        loia::Thread worker([&](loia::StopToken st) noexcept {
            loia::call_once(once, [&]() noexcept { ++once_count; });
            {
                auto guard = mtx.lock();
                guard->ready = true;
            }
            cv.notify_one();
            loia::ignore = st.stop_possible();
        });
        auto guard = mtx.lock();
        cv.wait(guard, [](const SyncState &s) noexcept { return s.ready; });
    }
    if (!mtx.get_mut().ready || once_count != 1) return 19;

    {
        loia::Mutex<void> void_mtx;
        loia::CondVar stop_cv;
        loia::StopSource stop_src;
        const loia::StopToken tok = stop_src.get_token();
        if (!stop_src.stop_possible() || stop_src.stop_requested()) return 81;
        if (!stop_src.request_stop() || !tok.stop_requested()) return 82;
        auto vg = void_mtx.lock();
        if (stop_cv.wait(vg, tok, []() noexcept { return false; })) return 83;
    }

    int uf_accum = 0;
    loia::UniqueFn<int(int) noexcept> uf = [&uf_accum](int v) noexcept {
        uf_accum += v;
        return uf_accum;
    };
    if (!uf || uf(10) != 10 || uf(5) != 15) return 20;
    loia::UniqueFn<int(int) noexcept> uf2 = loia::move(uf);
    if (uf || !uf2 || uf2(7) != 22) return 21;

    // Heap-allocated UniqueFn target (> 24 bytes SBO).
    struct BigCallable {
        int data[10];

        int operator()(int x) const noexcept { return data[0] + data[9] + x; }
    };

    BigCallable big{};
    big.data[0] = 3;
    big.data[9] = 4;
    loia::UniqueFn<int(int) const noexcept> uf_heap = big;
    if (!uf_heap || uf_heap(5) != 12) return 22;

    // Arena, ArenaScope, single-node alloc_array, OffsetAllocator, gcd/lcm, unique, IndexSeq, unreachable.
    if (loia::gcd(-48, 18) != 6 || loia::lcm(12, 18) != 36) return 23;
    loia::Array<int, 6> uarr = {1, 1, 2, 2, 3, 2};
    if (loia::unique(uarr.begin(), uarr.end()) - uarr.begin() != 4) return 24;

    int arena_dtors = 0;

    struct ArenaObj {
        int *cnt;

        explicit ArenaObj(int *c) noexcept : cnt(c) {}

        ~ArenaObj() noexcept { ++(*cnt); }
    };

    g_arena_arr_dtors = 0;
    {
        loia::Arena arena(512, 2048);
        loia::ignore = arena.make<ArenaObj>(&arena_dtors);
        {
            loia::ArenaScope scope(arena);
            loia::ignore = arena.make<ArenaObj>(&arena_dtors);
            loia::StrView s = arena.copy_str("zero-std");
            if (s != "zero-std" || s.data()[s.size()] != '\0') return 25;
            loia::Span<ArenaArrObj> arr_objs = arena.alloc_array<ArenaArrObj>(3);
            if (arr_objs.size() != 3 || arr_objs[0].val != 7 || arr_objs[2].val != 7) return 84;
        }
        if (arena_dtors != 1 || g_arena_arr_dtors != 3) return 26;
        loia::Span<int> zeros = arena.alloc_array<int>(4);
        if (zeros.size() != 4 || zeros[0] != 0 || zeros[3] != 0) return 27;
    }
    if (arena_dtors != 2) return 28;

    loia::OffsetAllocator oa(4096, 64);
    loia::Optional<loia::OffsetAlloc> h1 = oa.allocate(1024);
    loia::Optional<loia::OffsetAlloc> h2 = oa.allocate(1024);
    if (!h1 || !h2 || oa.allocation_size(*h1) != 1024 || oa.storage_report().total_free_space != 2048) return 29;
    oa.free(*h1);
    oa.free(*h2);
    if (oa.storage_report().total_free_space != 4096) return 30;

    // UTF-8, JsonReader, JsonWriter, Json DOM under -fno-exceptions and zero std headers.
    if (!loia::is_valid_utf8("ok\xC3\xA9") || loia::is_valid_utf8("\xED\xA0\x80")) return 31;
    if (loia::repair_utf8("a\xFF"
                          "b")
            .view() != "a\xEF\xBF\xBD"
                       "b")
        return 32;

    loia::JsonWriter jw;
    jw.begin_object();
    jw.key("n");
    jw.write_int(42);
    jw.key("arr");
    jw.begin_array();
    jw.write_bool(true);
    jw.write_string("hi");
    jw.end_array();
    jw.end_object();
    if (jw.view() != "{\"n\":42,\"arr\":[true,\"hi\"]}") return 33;

    auto parsed = loia::parse_json(jw.view(), {.sort_keys = true});
    if (!parsed || !parsed->is_sorted_object() || (*parsed)["n"].try_i64() != 42) return 34;
    if ((*parsed)["arr"][1].try_str() != "hi" || (*parsed)["missing"]["deep"].exists()) return 35;

    loia::JsonReader jr("  [10, \"ok\"] ");
    if (!jr.begin_array()) return 36;
    bool first = true;
    int first_val = 0;
    loia::String second_val;
    if (!jr.next_array_elem(first) || !jr.read_int(first_val) || first_val != 10) return 37;
    if (!jr.next_array_elem(first) || !jr.read_string(second_val) || second_val.view() != "ok") return 38;
    if (jr.next_array_elem(first) || jr.has_error() || !jr.expect_eof()) return 39;

    // Zero-copy JsonReader string/key view APIs under -fno-exceptions and zero std headers.
    {
        const loia::StrView vdoc = "{\"plain\":\"zero\",\"esc\\nkey\":\"line\\t1\"}";
        loia::JsonReader vr(vdoc);
        if (!vr.begin_object()) return 50;
        bool vfirst = true;
        loia::StrView k{};
        loia::StrView v{};
        loia::usize key_start = 999;
        loia::String vscratch("SENTINEL");

        if (!vr.next_object_key_view(vfirst, k, vscratch)) return 51;
        if (k != "plain" || k.data() < vdoc.data() || k.data() + k.size() > vdoc.data() + vdoc.size()) return 52;
        if (vscratch.view() != "SENTINEL") return 53;
        if (!vr.read_string_view(v, vscratch)) return 54;
        if (v != "zero" || v.data() < vdoc.data() || v.data() + v.size() > vdoc.data() + vdoc.size()) return 55;
        if (vscratch.view() != "SENTINEL") return 56;

        if (!vr.next_object_key_view_with_offset(vfirst, k, key_start, vscratch)) return 57;
        if (k != "esc\nkey" || k.data() != vscratch.data() || key_start != 17) return 58;
        if (!vr.read_string_view(v, vscratch)) return 59;
        if (v != "line\t1" || v.data() != vscratch.data()) return 60;

        if (vr.next_object_key_view_with_offset(vfirst, k, key_start, vscratch) || vr.has_error() || key_start != 0 || !vr.expect_eof()) {
            return 61;
        }
    }

    auto bad = loia::parse_json("{\"a\":01}");
    if (bad || bad.error().code != loia::JsonErrorCode::InvalidNumber) return 40;
    loia::String diag = loia::format_json_error(bad.error(), "{\"a\":01}");
    if (!diag.contains("InvalidNumber") || !diag.contains("^")) return 41;

    // reflect.h + json_reflect.h + JsonNullPolicy::Reject & json_reject_null under -fno-exceptions and zero std headers.
    auto decoded = loia::from_json<zero_std_test::ZeroStdDto>("{\"count\":7,\"label\":\"ok\"}");
    if (!decoded || decoded->count != 7 || decoded->label.view() != "ok" || decoded->flag.has_value()) return 42;
    if (loia::to_json(*decoded).view() != "{\"count\":7,\"label\":\"ok\"}") return 43;

    auto strict_ok = loia::from_json<zero_std_test::ZeroStdStrictDto>("{\"nullable_count\":null,\"payload\":42}");
    if (!strict_ok || strict_ok->count.has_value() || !strict_ok->payload.has_value() || strict_ok->payload->try_i64() != 42 ||
        !strict_ok->nullable_count.is_null())
        return 85;
    auto strict_bad = loia::from_json<zero_std_test::ZeroStdStrictDto>("{\"count\":null}");
    if (strict_bad.is_ok() || strict_bad.error().code != loia::JsonErrorCode::ExpectedInt) return 86;
    auto strict_json_bad = loia::from_json<zero_std_test::ZeroStdStrictDto>("{\"payload\":null}");
    if (strict_json_bad.is_ok() || strict_json_bad.error().code != loia::JsonErrorCode::ConstraintViolated) return 97;

    auto field_ok = loia::from_json<zero_std_test::ZeroStdFieldStrictDto>("{\"loose_val\":null}");
    if (!field_ok || field_ok->strict_val.has_value() || field_ok->loose_val.has_value()) return 87;
    auto field_bad = loia::from_json<zero_std_test::ZeroStdFieldStrictDto>("{\"strict_val\":null}");
    if (field_bad.is_ok() || field_bad.error().code != loia::JsonErrorCode::ExpectedInt) return 88;

    // charconv.h + formatted float to_chars + bounded format_to(Span<char>, ...) under -fno-exceptions and zero std headers.
    auto pi32 = loia::from_chars<loia::i32>("-42");
    auto pi64 = loia::from_chars<loia::i64>("ff", 16);
    auto pu64 = loia::from_chars<loia::u64>("18446744073709551615");
    auto pf32 = loia::from_chars<loia::f32>("1.5");
    auto pf64 = loia::from_chars<loia::f64>("-2.25e+02");
    if (!pi32 || *pi32 != -42 || !pi64 || *pi64 != 255 || !pu64 || *pu64 != ~loia::u64{0}) return 44;
    if (!pf32 || *pf32 != 1.5f || !pf64 || *pf64 != -225.0) return 45;

    auto pfx_i = loia::from_chars_prefix<loia::i32>("123px");
    auto pfx_f = loia::from_chars_prefix<loia::f64>("3.5em");
    if (!pfx_i || pfx_i->value != 123 || pfx_i->rest != "px") return 46;
    if (!pfx_f || pfx_f->value != 3.5 || pfx_f->rest != "em") return 47;

    char cbuf[loia::kMaxFloatChars];
    auto ti = loia::to_chars(loia::Span<char>(cbuf), -42);
    if (!ti || *ti != "-42") return 48;
    auto tu = loia::to_chars(loia::Span<char>(cbuf), loia::u64{255}, 16);
    if (!tu || *tu != "ff") return 48;
    auto tf32 = loia::to_chars(loia::Span<char>(cbuf), 1.5f);
    if (!tf32 || *tf32 != "1.5") return 48;
    auto tf64 = loia::to_chars(loia::Span<char>(cbuf), -0.0);
    if (!tf64 || *tf64 != "-0") return 48;

    char fbuf[64];
    auto tfix = loia::to_chars(loia::Span<char>(fbuf), 3.14159, loia::FloatFormat::Fixed, 2);
    if (!tfix || *tfix != "3.14") return 89;
    auto tsci = loia::to_chars(loia::Span<char>(fbuf), 125.0, loia::FloatFormat::Scientific, 2);
    if (!tsci || *tsci != "1.25e+02") return 90;
    auto tgen = loia::to_chars(loia::Span<char>(fbuf), 1.5, loia::FloatFormat::General, 4);
    if (!tgen || *tgen != "1.5") return 91;

    auto fspan = loia::format_to(loia::Span<char>(fbuf), "a={} b={:.2f}", 7, 1.5);
    if (!fspan || *fspan != "a=7 b=1.50") return 92;

    loia::StrBuf csb;
    loia::append_chars(csb, loia::i32{-7});
    csb.push_back(',');
    loia::append_chars(csb, loia::u64{15}, 16);
    csb.push_back(',');
    loia::append_chars(csb, 2.5f);
    csb.push_back(',');
    loia::append_chars(csb, 0.25);
    if (csb.view() != "-7,f,2.5,0.25") return 49;

    // v0.8.0 M1: Atomic, Arc/Weak, Variant, Tuple, Ring, Rng, Limits, Math under -fno-exceptions and zero std headers.
    {
        loia::Atomic<loia::u32> atm{10};
        if (atm.fetch_add(5, loia::MemoryOrder::Relaxed) != 10 || atm.load() != 15) return 100;
        loia::u32 expected = 15;
        if (!atm.compare_exchange_strong(expected, 42) || atm.load() != 42) return 101;

        auto arc = loia::make_arc<int>(99);
        loia::Weak<int> weak = arc.downgrade();
        auto up = weak.upgrade();
        if (!up || **up != 99 || arc.use_count() != 2) return 102;
        loia::Optional<loia::Arc<int>> oarc = loia::try_make_arc<int>(77);
        if (!oarc || **oarc != 77) return 103;

        loia::Variant<loia::Monostate, int, loia::String> var(loia::String("hi"));
        if (!loia::holds_alternative<loia::String>(var)) return 104;
        const int vres = loia::visit(loia::Overloaded{[](loia::Monostate) noexcept { return 0; }, [](int v) noexcept { return v; },
                                                      [](const loia::String &s) noexcept { return static_cast<int>(s.size()); }},
                                     var);
        if (vres != 2) return 105;

        auto tup = loia::make_tuple(3, loia::String("ab"));
        if (loia::get<0>(tup) != 3 || loia::get<1>(tup).view() != "ab") return 106;
        const int ares = loia::apply([](int a, const loia::String &b) noexcept { return a + static_cast<int>(b.size()); }, tup);
        if (ares != 5) return 107;

        loia::Ring<int> ring;
        ring.push_back(1);
        ring.push_front(0);
        ring.push_back(2);
        if (ring.size() != 3 || ring.front() != 0 || ring.back() != 2) return 108;
        if (ring.try_pop_front() != 0 || ring.front() != 1) return 109;

        loia::Xoshiro256 rng(12345);
        if (rng.uniform_u64(10) >= 10) return 110;
        const auto os_rng = loia::Xoshiro256::from_os();
        if (!os_rng.has_value()) return 111;

        if (loia::Limits<loia::i32>::max() != 2147483647 || !loia::is_inf(loia::infinity<loia::f64>()) ||
            !loia::is_nan(loia::quiet_nan<loia::f64>()))
            return 112;
        if (loia::abs(-7) != 7 || !loia::approx_eq(loia::sqrt(9.0), 3.0, 1e-12) || !loia::approx_eq(loia::floor(2.9), 2.0, 1e-12))
            return 113;
    }

    // v0.8.0 M2: HashMap, SegmentedHashMap, BTreeMap/MultiMap, FlatSet/FlatMap under -fno-exceptions and zero std headers.
    {
        loia::HashMap<loia::String, int> hm;
        hm.emplace(loia::String("alpha"), 1);
        hm.insert_or_assign(loia::String("beta"), 2);
        auto found = hm.get(loia::StrView("alpha"));
        if (!found || *found != 1 || hm.size() != 2) return 114;

        loia::SegmentedHashMap<loia::String, int> shm;
        auto [it1, ok1] = shm.try_emplace(loia::String("stable"), 10);
        int *ptr = &it1->second;
        for (int i = 0; i < 200; ++i) shm.emplace(loia::format("k{}", i), i);
        if (!ok1 || *ptr != 10 || shm.at(loia::StrView("stable")) != 10) return 115;

        loia::BTreeMap<int, int> bt;
        bt.insert_or_assign(3, 30);
        bt.insert_or_assign(1, 10);
        bt.insert_or_assign(2, 20);
        if (bt.size() != 3 || bt.begin()->first != 1 || bt.rbegin()->first != 3) return 116;

        loia::BTreeMultiMap<int, int> bmm;
        bmm.emplace(5, 1);
        bmm.emplace(5, 2);
        if (bmm.count(5) != 2) return 117;

        loia::FlatSet<int> fs;
        fs.insert(9);
        fs.insert(2);
        fs.insert(9);
        if (fs.size() != 2 || *fs.begin() != 2) return 118;
    }

    // v0.9.0 M4: path, fs, env, io, IoError under -fno-exceptions and zero std headers.
    {
        if (loia::io_error_code_name(loia::IoErrorCode::NotFound) != "not_found") return 119;
        const loia::IoError os_err = loia::io_error_from_os(2, "probe");
        if (os_err.code != loia::IoErrorCode::NotFound || !os_err.message.contains("probe")) return 129;
        if (loia::path::filename("a/b/score.mscz") != "score.mscz") return 120;
        if (loia::path::extension("a/b/score.mscz") != ".mscz") return 121;
        if (loia::path::stem("a/b/score.mscz") != "score") return 122;
        if (loia::path::lexically_normal("a/./b/../c").view() != "a/c") return 123;
        if (loia::env::current_pid() == 0) return 124;
        const auto exe = loia::env::exe_path();
        if (!exe || exe->empty()) return 125;
        const auto tmp = loia::fs::temp_directory_path();
        if (!tmp || !loia::fs::is_directory(*tmp)) return 126;
        if (!loia::io::write_stdout(loia::StrView{}).is_ok()) return 127;
        if (!loia::io::flush_stderr().is_ok()) return 128;
    }

    // Sum-type improvements under -fno-exceptions and zero std headers.
    {
        struct E1 {
            constexpr bool operator==(E1) const noexcept { return true; }
        };

        struct E2 {
            constexpr bool operator==(E2) const noexcept { return true; }
        };

        static_assert(sizeof(loia::Variant<loia::Monostate, E1, E2>) == 1);
        static_assert(sizeof(loia::Variant<int &, loia::Monostate>) == sizeof(void *));
        static_assert(sizeof(loia::Variant<int, loia::Never>) == sizeof(int));
        static_assert(sizeof(loia::Optional<E1>) == 1);
        static_assert(sizeof(loia::Optional<void>) == 1);
        static_assert(sizeof(loia::Expected<int, loia::Never>) == sizeof(int));
        static_assert(sizeof(loia::Expected<int &, E1>) == sizeof(void *));
        static_assert(sizeof(loia::Expected<void, E1>) == 1);
        static_assert(sizeof(loia::ErrorSet<E1, E2>) == 1);

        int x = 11;
        loia::Variant<loia::Monostate, int &> vr(x);
        if (vr.visit_with_index([](auto &&, auto info) noexcept { return info.index; }) != 1u) return 130;
        loia::unsafe_get<1>(vr) = 22;
        if (x != 22) return 131;

        loia::Optional<int> oi = 5;
        auto ok_exp = oi.filter([](int v) noexcept { return v == 5; }).ok_or(E1{});
        if (!ok_exp.is_ok() || *ok_exp != 5) return 132;

        loia::Expected<int, loia::Never> inf(33);
        loia::Expected<int, loia::ErrorSet<E1, E2>> widened = inf;
        if (!widened.is_ok() || *widened != 33) return 133;

        loia::Expected<int, E2> sub_err = loia::err(E2{});
        loia::Expected<int, loia::ErrorSet<E1, E2>> wide_err = sub_err;
        if (!wide_err.is_err() || !wide_err.error().holds<E2>()) return 134;
    }

    // Fat-pointer Dyn traits and call-once UniqueFn under -fno-exceptions and zero std headers.
    {
        struct BoxedAcc {
            int v = 0;

            int read() const noexcept { return v; }

            void add(int d) noexcept { v += d; }
        };

        static_assert(sizeof(loia::DynRef<AccTrait>) == 2 * sizeof(void *));
        static_assert(sizeof(loia::Optional<loia::DynRef<AccTrait>>) == 2 * sizeof(void *));
        static_assert(sizeof(loia::Box<loia::Dyn<AccTrait>>) == 2 * sizeof(void *));
        static_assert(sizeof(loia::Optional<loia::Box<loia::Dyn<AccTrait>>>) == 2 * sizeof(void *));

        BoxedAcc local{10};
        loia::DynRef<AccTrait> ref(local);
        ref.add(5);
        loia::DynRef<const AccTrait> cref = ref;
        if (cref.read() != 15) return 135;

        loia::Optional<loia::Box<loia::Dyn<AccTrait>>> dyn_opt = loia::try_make_box<loia::Dyn<AccTrait>, BoxedAcc>(20);
        if (!dyn_opt.has_value()) return 136;
        (*dyn_opt)->add(7);
        if ((*dyn_opt)->read() != 27) return 137;

        loia::UniqueFn<int() && noexcept, 32> once = [b = loia::make_box<int>(40)]() mutable noexcept { return *b + 2; };
        if (!once || !once.is_inline() || loia::move(once)() != 42 || static_cast<bool>(once)) return 138;
    }

    // Bit, BitSet, ASCII, ReverseIterator, hex-float charconv, and new utility/algo/math APIs under zero std.
    {
        static_assert(loia::popcount(loia::u32{0b101101u}) == 4);
        static_assert(loia::countr_zero(loia::u64{0x80u}) == 7);
        static_assert(loia::TriviallyRelocatable<loia::BitSet<70>>);
        loia::BitSet<70> bs;
        bs.set(3);
        bs.set(67);
        if (bs.count() != 2 || bs.find_first() != loia::Optional<loia::usize>(3) || bs.find_next(3) != loia::Optional<loia::usize>(67) ||
            bs.find_next(67).has_value()) {
            return 139;
        }
        if (!loia::is_ascii_xdigit('F') || loia::to_ascii_lower('Z') != 'z') return 140;
        const auto hx = loia::from_chars_hex<loia::f64>("1.8p+1");
        if (!hx.is_ok() || *hx != 3.0) return 141;
        loia::Array<int, 4> arr{3, 1, 4, 2};
        loia::ReverseIterator<int *> rb(arr.end());
        if (*rb != 2 || rb[3] != 3) return 142;
        if (loia::mem_cmp("abc", "abc", 3) != 0 || loia::cstr_len("abc") != 3) return 143;
        if (loia::accumulate(arr.begin(), arr.end(), 0) != 10) return 144;
    }

    // try.h, effect.h, diag.h, and consteval_fail under -fno-exceptions and zero std headers.
    {
        struct ZeroErr {
            int code = 0;
        };

        struct ZeroEffect {
            using Request = int;
            using Reply = int;

            static int default_handle(const int &x) noexcept { return x; }
        };

        struct ZeroDiag {
            int code = 0;
        };

        auto run_try = [](int x) -> loia::Expected<int, ZeroErr> {
            auto make = [](int v) -> loia::Expected<loia::Box<int>, ZeroErr> {
                if (v < 0) return loia::err(ZeroErr{-v});
                return loia::make_box<int>(v);
            };
            LOIA_TRY_LET(auto b, make(x));
            return *b + 1;
        };

        const auto ok_try = run_try(9);
        const auto err_try = run_try(-4);
        if (!ok_try.is_ok() || *ok_try != 10 || !err_try.is_err() || err_try.error().code != 4) return 145;

        const int eff_out = loia::with_effect<ZeroEffect>([](const int &x) noexcept { return x * 4; },
                                                          []() noexcept { return loia::perform<ZeroEffect>(5); });
        if (eff_out != 20 || loia::perform<ZeroEffect>(5) != 5) return 146;

        loia::DiagScope<ZeroDiag> dscope;
        if (!loia::emit_diag(ZeroDiag{77}) || loia::emit_diag(ZeroDiag{88})) return 147;
        if (!dscope.has_value() || dscope.value().code != 77) return 148;

        // Zero-header LOIA_ASSERT / LOIA_DEBUG_ASSERT in constexpr and runtime paths.
        constexpr auto checked_add = [](int a, int b) constexpr noexcept -> int {
            LOIA_ASSERT(a >= 0 && b >= 0);
            LOIA_DEBUG_ASSERT(a + b >= a);
            return a + b;
        };
        static_assert(checked_add(3, 4) == 7);
        if (checked_add(10, 20) != 30) return 149;
    }

    return 0;
}
