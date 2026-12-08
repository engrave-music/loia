#include <gtest/gtest.h>
#include <loia/arc.h>
#include <loia/box.h>
#include <loia/expected.h>
#include <loia/fn.h>
#include <loia/offset_allocator.h>
#include <loia/optional.h>
#include <loia/string.h>
#include <loia/variant.h>

namespace {

struct Counter {
    static inline int alive = 0;
    static inline int copies = 0;
    static inline int moves = 0;

    int value;

    explicit Counter(int v = 0) noexcept : value(v) { ++alive; }

    Counter(const Counter &o) : value(o.value) {
        ++alive;
        ++copies;
    }

    Counter(Counter &&o) noexcept : value(o.value) {
        o.value = -1;
        ++alive;
        ++moves;
    }

    Counter &operator=(const Counter &o) {
        value = o.value;
        ++copies;
        return *this;
    }

    Counter &operator=(Counter &&o) noexcept {
        value = o.value;
        o.value = -1;
        ++moves;
        return *this;
    }

    ~Counter() { --alive; }

    friend bool operator==(const Counter &a, const Counter &b) noexcept = default;

    static void reset() {
        alive = 0;
        copies = 0;
        moves = 0;
    }
};

struct MoveOnlyTracked {
    static inline int alive = 0;
    int id;

    explicit MoveOnlyTracked(int i) : id(i) { ++alive; }

    MoveOnlyTracked(const MoveOnlyTracked &) = delete;
    MoveOnlyTracked &operator=(const MoveOnlyTracked &) = delete;

    MoveOnlyTracked(MoveOnlyTracked &&o) noexcept : id(loia::exchange(o.id, -1)) { ++alive; }

    MoveOnlyTracked &operator=(MoveOnlyTracked &&o) noexcept {
        id = loia::exchange(o.id, -1);
        return *this;
    }

    ~MoveOnlyTracked() { --alive; }
};

struct Immovable {
    int a;
    int b;

    constexpr Immovable(int x, int y) : a(x), b(y) {}

    Immovable(const Immovable &) = delete;
    Immovable(Immovable &&) = delete;
    Immovable &operator=(const Immovable &) = delete;
    Immovable &operator=(Immovable &&) = delete;
};

struct NonTrivialDefault {
    int x;

    constexpr NonTrivialDefault() noexcept : x(42) {}

    constexpr explicit NonTrivialDefault(int v) noexcept : x(v) {}
};

static_assert(!loia::is_trivially_default_constructible_v<NonTrivialDefault>);
static_assert(loia::is_trivially_copyable_v<NonTrivialDefault>);

struct NoDefault {
    int x;

    NoDefault() = delete;

    constexpr explicit NoDefault(int v) noexcept : x(v) {}
};

struct ThrowingCopyNothrowMove {
    static inline int alive = 0;
#if defined(__cpp_exceptions)
    static inline int throws_on_copy = 0;
    static inline int throws_on_value = 0;
#endif

    int value;

    explicit ThrowingCopyNothrowMove(int v) : value(v) {
#if defined(__cpp_exceptions)
        if (throws_on_value) {
            throw 1;
        }
#endif
        ++alive;
    }

    ThrowingCopyNothrowMove(const ThrowingCopyNothrowMove &o) : value(o.value) {
#if defined(__cpp_exceptions)
        if (throws_on_copy) {
            throw 2;
        }
#endif
        ++alive;
    }

    ThrowingCopyNothrowMove(ThrowingCopyNothrowMove &&o) noexcept : value(loia::exchange(o.value, -1)) { ++alive; }

    ThrowingCopyNothrowMove &operator=(const ThrowingCopyNothrowMove &o) {
#if defined(__cpp_exceptions)
        if (throws_on_copy) {
            throw 3;
        }
#endif
        value = o.value;
        return *this;
    }

    ThrowingCopyNothrowMove &operator=(ThrowingCopyNothrowMove &&o) noexcept {
        value = loia::exchange(o.value, -1);
        return *this;
    }

    ThrowingCopyNothrowMove &operator=(int v) {
#if defined(__cpp_exceptions)
        if (throws_on_value) {
            throw 4;
        }
#endif
        value = v;
        return *this;
    }

    ~ThrowingCopyNothrowMove() { --alive; }

    static void reset() {
        alive = 0;
#if defined(__cpp_exceptions)
        throws_on_copy = 0;
        throws_on_value = 0;
#endif
    }
};

struct ThrowingCopyAndMove {
    int value = 0;

    ThrowingCopyAndMove() = default;

    explicit ThrowingCopyAndMove(int v) : value(v) {}

    ThrowingCopyAndMove(const ThrowingCopyAndMove &o) : value(o.value) {}

    ThrowingCopyAndMove(ThrowingCopyAndMove &&o) : value(o.value) {}

    ThrowingCopyAndMove &operator=(const ThrowingCopyAndMove &o) {
        value = o.value;
        return *this;
    }

    ThrowingCopyAndMove &operator=(ThrowingCopyAndMove &&o) {
        value = o.value;
        return *this;
    }
};

struct BaseRef {
    int base_val = 1;
};

struct DerivedRef : BaseRef {
    int derived_val = 2;
};

struct IncompleteRefTarget;

struct NonRelocError {
    int code = 0;
    int *self = &code;

    explicit NonRelocError(int c) noexcept : code(c), self(&code) {}

    NonRelocError(const NonRelocError &o) noexcept : code(o.code), self(&code) {}

    NonRelocError(NonRelocError &&o) noexcept : code(o.code), self(&code) {}

    NonRelocError &operator=(const NonRelocError &o) noexcept {
        code = o.code;
        self = &code;
        return *this;
    }

    NonRelocError &operator=(NonRelocError &&o) noexcept {
        code = o.code;
        self = &code;
        return *this;
    }

    ~NonRelocError() = default;
};

static_assert(!loia::TriviallyRelocatable<NonRelocError>);

// NullOptT must not be default-constructible.
static_assert(!loia::is_default_constructible_v<loia::NullOptT>);

// Optional<bool> and Expected<bool, E> block truthiness conversion at compile time.
template <class T>
concept CanBoolConvert = requires(const T &x) { static_cast<bool>(x); };

static_assert(!CanBoolConvert<loia::Optional<bool>>);
static_assert(!CanBoolConvert<loia::Optional<const bool>>);
static_assert(!CanBoolConvert<loia::Optional<bool &>>);
static_assert(!CanBoolConvert<loia::Optional<const bool &>>);
static_assert(CanBoolConvert<loia::Optional<int>>);
static_assert(CanBoolConvert<loia::Optional<int &>>);

static_assert(!CanBoolConvert<loia::Expected<bool, int>>);
static_assert(!CanBoolConvert<loia::Expected<const bool, int>>);
static_assert(!CanBoolConvert<loia::Expected<bool &, int>>);
static_assert(!CanBoolConvert<loia::Expected<const bool &, int>>);
static_assert(CanBoolConvert<loia::Expected<int, int>>);
static_assert(CanBoolConvert<loia::Expected<int &, int>>);
static_assert(CanBoolConvert<loia::Expected<void, int>>);

// Non-void Expected<T, E> and Expected<T &, E> are not default-constructible; Expected<void, E> is.
static_assert(!loia::is_default_constructible_v<loia::Expected<int, int>>);
static_assert(!loia::is_default_constructible_v<loia::Expected<int &, int>>);
static_assert(loia::is_default_constructible_v<loia::Expected<void, int>>);

// LWG 3836: Optional<bool> and Expected<bool, E> must not convert from other Optional/Expected via operator bool.
static_assert(!loia::is_constructible_v<loia::Optional<bool>, loia::Optional<int>>);
static_assert(!loia::is_constructible_v<loia::Optional<bool>, const loia::Optional<int> &>);
static_assert(!loia::is_constructible_v<loia::Optional<const bool>, loia::Optional<int>>);
static_assert(loia::is_constructible_v<loia::Optional<bool>, bool>);
static_assert(loia::is_constructible_v<loia::Optional<bool>, int>);

static_assert(!loia::is_constructible_v<loia::Expected<bool, int>, loia::Expected<int, int>>);
static_assert(!loia::is_constructible_v<loia::Expected<bool, int>, const loia::Expected<int, int> &>);
static_assert(!loia::is_constructible_v<loia::Expected<bool, int>, loia::Expected<void, int>>);
static_assert(!loia::is_constructible_v<loia::Expected<const bool, int>, loia::Expected<int, int>>);
static_assert(loia::is_constructible_v<loia::Expected<bool, int>, bool>);

// Optional<T &> layout, triviality, relocatability, and anti-dangling constraints.
static_assert(sizeof(loia::Optional<int &>) == sizeof(void *));
static_assert(sizeof(loia::Optional<const int &>) == sizeof(void *));
static_assert(sizeof(loia::Optional<IncompleteRefTarget &>) == sizeof(void *));
static_assert(loia::is_trivially_copyable_v<loia::Optional<int &>>);
static_assert(loia::is_trivially_copyable_v<loia::Optional<Counter &>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<int &>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<NonRelocError &>>);

static_assert(loia::is_constructible_v<loia::Optional<int &>, int &>);
static_assert(loia::is_constructible_v<loia::Optional<const int &>, int &>);
static_assert(loia::is_constructible_v<loia::Optional<const int &>, const int &>);
static_assert(loia::is_constructible_v<loia::Optional<const int &>, loia::Optional<int &>>);
static_assert(loia::is_constructible_v<loia::Optional<BaseRef &>, DerivedRef &>);
static_assert(loia::is_constructible_v<loia::Optional<const BaseRef &>, loia::Optional<DerivedRef &>>);

static_assert(!loia::is_constructible_v<loia::Optional<int &>, const int &>);
static_assert(!loia::is_constructible_v<loia::Optional<int &>, loia::Optional<const int &>>);
static_assert(!loia::is_constructible_v<loia::Optional<const int &>, int>);
static_assert(!loia::is_constructible_v<loia::Optional<const int &>, int &&>);
static_assert(!loia::is_constructible_v<loia::Optional<const int &>, const int &&>);
static_assert(!loia::is_constructible_v<loia::Optional<const int &>, double &>);
static_assert(!loia::is_constructible_v<loia::Optional<const BaseRef &>, DerivedRef>);

// Expected<T &, E> triviality, relocatability, and anti-dangling constraints.
static_assert(loia::is_trivially_copyable_v<loia::Expected<int &, int>>);
static_assert(loia::is_trivially_copyable_v<loia::Expected<Counter &, int>>);
static_assert(loia::TriviallyRelocatable<loia::Expected<Counter &, int>>);
static_assert(!loia::TriviallyRelocatable<loia::Expected<int &, NonRelocError>>);

static_assert(loia::is_constructible_v<loia::Expected<int &, int>, int &>);
static_assert(loia::is_constructible_v<loia::Expected<const int &, int>, int &>);
static_assert(loia::is_constructible_v<loia::Expected<const int &, int>, const int &>);
static_assert(loia::is_constructible_v<loia::Expected<const int &, int>, loia::Expected<int &, int>>);
static_assert(loia::is_constructible_v<loia::Expected<BaseRef &, int>, DerivedRef &>);

static_assert(!loia::is_constructible_v<loia::Expected<int &, int>, const int &>);
static_assert(!loia::is_constructible_v<loia::Expected<const int &, int>, int>);
static_assert(!loia::is_constructible_v<loia::Expected<const int &, int>, int &&>);
static_assert(!loia::is_constructible_v<loia::Expected<const int &, int>, const int &&>);
static_assert(!loia::is_constructible_v<loia::Expected<const int &, int>, double &>);
static_assert(!loia::is_constructible_v<loia::Expected<const BaseRef &, int>, DerivedRef>);

struct NothrowImmovable {
    int a;
    int b;

    constexpr NothrowImmovable(int x, int y) noexcept : a(x), b(y) {}

    NothrowImmovable(const NothrowImmovable &) = delete;
    NothrowImmovable(NothrowImmovable &&) = delete;
    NothrowImmovable &operator=(const NothrowImmovable &) = delete;
    NothrowImmovable &operator=(NothrowImmovable &&) = delete;
};

struct NoEq {
    int v = 0;
};

struct ThrowingRefProxy {
    int *target = nullptr;
    bool should_throw = false;

    operator int &() {
#if defined(__cpp_exceptions)
        if (should_throw) throw 77;
#endif
        return *target;
    }
};

// P2988 value_type alignment on Optional<T &> and Expected<T &, E>.
static_assert(loia::SameAs<loia::Optional<int &>::value_type, int>);
static_assert(loia::SameAs<loia::Optional<const int &>::value_type, int>);
static_assert(loia::SameAs<loia::Expected<int &, int>::value_type, int>);
static_assert(loia::SameAs<loia::Expected<const int &, int>::value_type, int>);

// Throwing-conversion proxy propagates noexcept-ness accurately on Optional<T &> and Expected<T &, E>.
static_assert(loia::is_nothrow_constructible_v<loia::Optional<int &>, int &>);
static_assert(!loia::is_nothrow_constructible_v<loia::Optional<int &>, ThrowingRefProxy &>);
static_assert(loia::is_nothrow_constructible_v<loia::Expected<int &, Counter>, int &>);
static_assert(!loia::is_nothrow_constructible_v<loia::Expected<int &, Counter>, ThrowingRefProxy &>);

// Constrained equality on Expected, Ok, and Unexpected rejects non-equality-comparable types via SFINAE.
template <class T>
concept CanEqSelf = requires(const T &a, const T &b) { a == b; };

static_assert(CanEqSelf<loia::Expected<int, int>>);
static_assert(CanEqSelf<loia::Expected<int &, int>>);
static_assert(CanEqSelf<loia::Expected<void, int>>);
static_assert(CanEqSelf<loia::Unexpected<int>>);
static_assert(CanEqSelf<loia::Ok<int>>);
static_assert(!CanEqSelf<loia::Expected<NoEq, int>>);
static_assert(!CanEqSelf<loia::Expected<int, NoEq>>);
static_assert(!CanEqSelf<loia::Expected<void, NoEq>>);
static_assert(!CanEqSelf<loia::Expected<NoEq &, int>>);
static_assert(!CanEqSelf<loia::Unexpected<NoEq>>);
static_assert(!CanEqSelf<loia::Ok<NoEq>>);

// Expected::emplace / assignment / swap preserve never-valueless soundness.
template <class Exp, class... Args>
concept CanEmplace = requires(Exp &e, Args &&...args) { e.emplace(loia::forward<Args>(args)...); };

template <class Exp>
concept CanSwap = requires(Exp &a, Exp &b) { a.swap(b); };

static_assert(CanEmplace<loia::Expected<ThrowingCopyNothrowMove, int>, int>);
static_assert(CanEmplace<loia::Expected<loia::String, int>, const char *>);
static_assert(CanEmplace<loia::Expected<Counter, int>, int>);
static_assert(!CanEmplace<loia::Expected<Immovable, int>, int, int>);
static_assert(CanEmplace<loia::Expected<NothrowImmovable, int>, int, int>);
static_assert(CanEmplace<loia::Expected<int &, int>, int &>);
static_assert(!CanEmplace<loia::Expected<const int &, int>, int>);
static_assert(!CanEmplace<loia::Expected<const int &, int>, double &>);

static_assert(loia::is_copy_assignable_v<loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);
static_assert(loia::is_move_assignable_v<loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);
static_assert(CanSwap<loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);
static_assert(loia::is_nothrow_move_constructible_v<loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);
static_assert(loia::is_nothrow_move_assignable_v<loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove>>);

// Triviality & special member preservation static_asserts.
static_assert(loia::is_trivially_copyable_v<loia::Optional<int>>);
static_assert(loia::is_trivially_destructible_v<loia::Optional<int>>);
static_assert(loia::is_trivially_copy_constructible_v<loia::Optional<int>>);
static_assert(loia::is_trivially_move_constructible_v<loia::Optional<int>>);
static_assert(loia::is_trivially_copy_assignable_v<loia::Optional<int>>);
static_assert(loia::is_trivially_move_assignable_v<loia::Optional<int>>);

static_assert(!loia::is_trivially_copyable_v<loia::Optional<Counter>>);
static_assert(!loia::is_copy_constructible_v<loia::Optional<MoveOnlyTracked>>);
static_assert(!loia::is_copy_assignable_v<loia::Optional<MoveOnlyTracked>>);
static_assert(loia::is_move_constructible_v<loia::Optional<MoveOnlyTracked>>);
static_assert(loia::is_move_assignable_v<loia::Optional<MoveOnlyTracked>>);
static_assert(!loia::is_copy_constructible_v<loia::Optional<Immovable>>);
static_assert(!loia::is_move_constructible_v<loia::Optional<Immovable>>);

static_assert(loia::is_trivially_copyable_v<loia::Expected<int, int>>);
static_assert(loia::is_trivially_destructible_v<loia::Expected<int, int>>);
static_assert(loia::is_trivially_copyable_v<loia::Expected<void, int>>);
static_assert(loia::is_trivially_destructible_v<loia::Expected<void, int>>);
static_assert(!loia::is_trivially_copyable_v<loia::Expected<Counter, int>>);
static_assert(!loia::is_trivially_copyable_v<loia::Expected<int, Counter>>);
static_assert(!loia::is_copy_constructible_v<loia::Expected<MoveOnlyTracked, int>>);
static_assert(loia::is_move_constructible_v<loia::Expected<MoveOnlyTracked, int>>);
static_assert(!loia::is_copy_constructible_v<loia::Expected<void, MoveOnlyTracked>>);
static_assert(loia::is_move_constructible_v<loia::Expected<void, MoveOnlyTracked>>);

consteval int consteval_optional_mutations() {
    // int: emplace, operator=, swap, reset, opt = {}.
    loia::Optional<int> oi;
    oi.emplace(10);
    oi = 20;
    loia::Optional<int> oi2;
    oi.swap(oi2);
    if (oi.has_value() || !oi2.has_value() || *oi2 != 20) return -1;
    oi2 = {};
    if (oi2.has_value()) return -2;

    // NonTrivialDefault: emplace, operator=, swap, reset, opt = {}.
    loia::Optional<NonTrivialDefault> on;
    on.emplace(7);
    if (!on || on->x != 7) return -3;
    on = NonTrivialDefault(11);
    loia::Optional<NonTrivialDefault> on2;
    on.swap(on2);
    if (on.has_value() || !on2 || on2->x != 11) return -4;
    on.emplace(19);
    on.swap(on2);
    if (on->x != 11 || on2->x != 19) return -5;
    on = {};
    if (on.has_value()) return -6;

    // NoDefault: emplace & swap from empty.
    loia::Optional<NoDefault> nd;
    nd.emplace(5);
    loia::Optional<NoDefault> nd2;
    nd.swap(nd2);
    if (nd.has_value() || !nd2 || nd2->x != 5) return -7;

    return on2->x + nd2->x;
}

static_assert(consteval_optional_mutations() == 24);

consteval int consteval_expected_mutations() {
    loia::Expected<int, int> ei(loia::unexpect, 3);
    ei.emplace(10);
    if (!ei || *ei != 10) return -1;
    ei = loia::Unexpected(4);
    if (ei || ei.error() != 4) return -2;
    ei = 15;
    if (!ei || *ei != 15) return -3;

    loia::Expected<NonTrivialDefault, NonTrivialDefault> en(loia::unexpect, 2);
    en.emplace(9);
    if (!en || en->x != 9) return -4;
    en = loia::Unexpected(NonTrivialDefault(6));
    if (en || en.error().x != 6) return -5;
    en = NonTrivialDefault(12);
    if (!en || en->x != 12) return -6;

    loia::Expected<void, NonTrivialDefault> ev;
    ev = loia::Unexpected(NonTrivialDefault(8));
    if (ev || ev.error().x != 8) return -7;
    ev.emplace();
    if (!ev) return -8;

    return *ei + en->x;
}

static_assert(consteval_expected_mutations() == 27);

// Constexpr evaluation checks.
constexpr int constexpr_optional_checks() {
    loia::Optional<int> a;
    loia::Optional<int> b = 21;
    const loia::Optional<int> cb = 3;
    auto c = b.transform([](int x) { return x * 2; }).and_then([](int x) { return loia::Optional<int>(x + 5); }).or_else([] {
        return loia::Optional<int>(0);
    });
    auto d = a.or_else([] { return loia::Optional<int>(7); });
    const int deref_sum = *b + *cb + *loia::Optional<int>(4) + *static_cast<const loia::Optional<int> &&>(cb);
    if (deref_sum != 31) return -1;
    if (a.value_or_else([] { return 11; }) != 11) return -2;
    if (b.value_or_else([] { return 99; }) != 21) return -3;
    auto taken = b.take();
    if (!taken || *taken != 21 || b.has_value()) return -4;
    if (b.take().has_value()) return -5;
    return c.value_or(-1) + d.value_or(-1);
}

static_assert(constexpr_optional_checks() == 54);

constexpr int constexpr_expected_checks() {
    loia::Expected<int, int> ok(10);
    const loia::Expected<int, int> cok(2);
    loia::Expected<int, int> err(loia::Unexpected(3));
    auto r1 = ok.transform([](int x) { return x + 4; }).and_then([](int x) { return loia::Expected<int, int>(x * 2); });
    auto r2 = err.or_else([](int e) { return loia::Expected<int, int>(e * 10); });
    loia::Expected<void, int> vok;
    *vok;
    auto r3 = vok.transform([] { return 5; });
    const int deref_sum = *ok + *cok + *loia::Expected<int, int>(4) + *static_cast<const loia::Expected<int, int> &&>(cok);
    if (deref_sum != 18) return -1;
    if (ok.ok() != 10 || ok.err().has_value()) return -2;
    if (err.ok().has_value() || err.err() != 3) return -3;
    if (err.value_or_else([](int e) { return e * 4; }) != 12) return -4;
    if (err.value_or_else([] { return 99; }) != 99) return -5;
    if (ok.value_or_else([](int) { return -1; }) != 10) return -6;
    if (vok.err().has_value()) return -7;
    loia::Expected<void, int> verr(loia::unexpect, 7);
    if (verr.err() != 7) return -8;

    loia::Expected<int, int> sw_a(10);
    loia::Expected<int, int> sw_b(loia::unexpect, 20);
    loia::swap(sw_a, sw_b);
    if (sw_a.has_value() || sw_a.error() != 20 || !sw_b.has_value() || *sw_b != 10) return -9;
    loia::swap(vok, verr);
    if (vok.has_value() || vok.error() != 7 || !verr.has_value()) return -10;
    return r1.value() + r2.value() + r3.value();
}

static_assert(constexpr_expected_checks() == 63);

consteval int consteval_optional_ref_checks() {
    int a = 10;
    int b = 25;
    loia::Optional<int &> empty;
    if (empty.has_value() || empty != loia::nullopt) return -1;
    if (empty.value_or(7) != 7) return -2;
    if (empty.value_or_else([] { return 9; }) != 9) return -3;

    loia::Optional<int &> ref = a;
    if (!ref || !ref.has_value() || ref == loia::nullopt) return -4;
    *ref = 12;
    if (a != 12) return -5;

    // emplace rebinds the reference without mutating a.
    ref.emplace(b);
    *ref = 30;
    if (a != 12 || b != 30) return -6;

    loia::Optional<const int &> cref = ref;
    if (!cref || *cref != 30 || cref != ref || cref != 30) return -7;

    auto doubled = cref.transform([](const int &x) { return x * 2; });
    if (!doubled || *doubled != 60) return -8;

    // transform returning lvalue reference yields Optional<U &>.
    struct PairBox {
        int left;
        int right;
    };

    PairBox pb{3, 4};
    loia::Optional<PairBox &> opb = pb;
    loia::Optional<int &> oleft = opb.transform(&PairBox::left);
    if (!oleft || *oleft != 3) return -9;
    *oleft = 8;
    if (pb.left != 8) return -10;

    auto taken = ref.take();
    if (ref.has_value() || !taken || *taken != 30) return -11;
    auto recovered = ref.or_else([&] { return loia::Optional<int &>(a); });
    if (!recovered || &(*recovered) != &a) return -12;

    bool flag = false;
    loia::Optional<bool &> ob = flag;
    if (!ob.has_value() || *ob != false) return -13;
    *ob = true;
    if (!flag) return -14;

    return a + b + pb.left;
}

static_assert(consteval_optional_ref_checks() == 50);

consteval int consteval_expected_ref_and_helpers_checks() {
    int x = 10;
    int y = 20;

    loia::Expected<int &, int> r_ok = x;
    loia::Expected<int &, int> r_err = loia::err(404);
    if (!r_ok.is_ok() || r_ok.is_err() || !r_ok.has_value() || !r_ok) return -1;
    if (r_err.is_ok() || !r_err.is_err() || r_err.has_value() || r_err) return -2;

    *r_ok = 15;
    if (x != 15) return -3;
    if (r_ok.ok() != 15 || r_ok.err().has_value()) return -4;
    if (r_err.ok().has_value() || r_err.err() != 404) return -5;
    if (r_err.value_or(99) != 99) return -6;
    if (r_err.value_or_else([](int e) { return e - 400; }) != 4) return -7;
    if (r_err.value_or_else([] { return 88; }) != 88) return -8;

    r_err.emplace(y);
    if (!r_err.is_ok() || &(*r_err) != &y) return -9;

    loia::Expected<const int &, int> cr = r_ok;
    if (!cr.is_ok() || *cr != 15) return -10;

    auto t_val = cr.transform([](const int &v) { return v + 5; });
    if (!t_val.is_ok() || *t_val != 20) return -11;

    loia::Expected<int, int> val_exp = loia::ok(7);
    if (!val_exp.is_ok() || val_exp.is_err() || val_exp != loia::ok(7)) return -12;
    val_exp = loia::err(13);
    if (!val_exp.is_err() || val_exp != loia::err(13)) return -13;

    loia::Expected<void, int> void_exp = loia::ok();
    if (!void_exp.is_ok() || void_exp.is_err() || void_exp != loia::ok()) return -14;
    void_exp = loia::err(9);
    if (!void_exp.is_err() || void_exp != loia::err(9)) return -15;
    void_exp = loia::ok();
    if (!void_exp.is_ok()) return -16;

    return *r_ok + *r_err + *t_val;
}

static_assert(consteval_expected_ref_and_helpers_checks() == 55);

TEST(OptionalTest, LifetimeCountingAndTransitions) {
    Counter::reset();
    {
        loia::Optional<Counter> a;
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a, loia::nullopt);
        EXPECT_EQ(Counter::alive, 0);

        a.emplace(10);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 10);
        EXPECT_EQ(Counter::alive, 1);

        // Copy engaged -> engaged and empty -> engaged.
        loia::Optional<Counter> b = a;
        EXPECT_EQ(b->value, 10);
        EXPECT_EQ(a, b);
        EXPECT_EQ(Counter::alive, 2);
        EXPECT_EQ(Counter::copies, 1);

        a.emplace(20);
        EXPECT_EQ(a->value, 20);
        EXPECT_NE(a, b);
        EXPECT_EQ(Counter::alive, 2);

        b = a;
        EXPECT_EQ(b->value, 20);
        EXPECT_EQ(a, b);
        EXPECT_EQ(Counter::alive, 2);
        EXPECT_EQ(Counter::copies, 2);

        // Move into empty optional increments moves without copying.
        loia::Optional<Counter> moved = loia::move(b);
        EXPECT_TRUE(moved.has_value());
        EXPECT_EQ(moved->value, 20);
        EXPECT_EQ(Counter::moves, 1);
        EXPECT_EQ(Counter::alive, 3);
        moved.reset();
        EXPECT_EQ(Counter::alive, 2);

        // Self-assignment must be safe.
        auto *self = &b;
        b = *self;
        EXPECT_EQ(b->value, -1);
        EXPECT_EQ(Counter::alive, 2);

        // Assign empty over engaged destroys active value.
        loia::Optional<Counter> empty;
        b = empty;
        EXPECT_FALSE(b.has_value());
        EXPECT_EQ(Counter::alive, 1);

        // Swap engaged with empty.
        a.swap(b);
        EXPECT_FALSE(a.has_value());
        EXPECT_TRUE(b.has_value());
        EXPECT_EQ(b->value, 20);
        EXPECT_EQ(Counter::alive, 1);
    }
    EXPECT_EQ(Counter::alive, 0);
}

TEST(OptionalTest, MoveOnlyImmovableAndMonadic) {
    MoveOnlyTracked::alive = 0;
    {
        loia::Optional<MoveOnlyTracked> m(loia::in_place, 42);
        EXPECT_EQ(MoveOnlyTracked::alive, 1);
        loia::Optional<MoveOnlyTracked> m2 = loia::move(m);
        EXPECT_TRUE(m2.has_value());
        EXPECT_EQ(m2->id, 42);
        EXPECT_EQ(MoveOnlyTracked::alive, 2);

        auto res = loia::move(m2).and_then([](MoveOnlyTracked &&x) { return loia::Optional<int>(x.id * 2); }).transform([](int v) {
            return v + 1;
        });
        EXPECT_EQ(res, 85);

        loia::Optional<Immovable> imm(loia::in_place, 3, 4);
        EXPECT_EQ(imm->a, 3);
        EXPECT_EQ(imm->b, 4);
        imm.emplace(7, 8);
        EXPECT_EQ(imm->a, 7);
        EXPECT_EQ(imm->b, 8);
    }
    EXPECT_EQ(MoveOnlyTracked::alive, 0);
}

TEST(ExpectedTest, ValueAndErrorTransitionsAndLifetime) {
    Counter::reset();
    {
        loia::Expected<Counter, Counter> a(loia::in_place, 10);
        loia::Expected<Counter, Counter> e(loia::unexpect, 99);
        EXPECT_TRUE(a.has_value());
        EXPECT_FALSE(e.has_value());
        EXPECT_EQ(a.value().value, 10);
        EXPECT_EQ(e.error().value, 99);
        EXPECT_EQ(Counter::alive, 2);

        // Value -> error transition destroys old value and constructs error.
        a = e;
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 99);
        EXPECT_EQ(Counter::alive, 2);

        // Error -> value transition via emplace.
        a.emplace(55);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 55);
        EXPECT_EQ(Counter::alive, 2);

        // Value -> error via Unexpected assignment.
        a = loia::Unexpected(Counter(77));
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 77);
        EXPECT_EQ(Counter::alive, 2);

        EXPECT_EQ(a.value_or(Counter(5)).value, 5);
        EXPECT_EQ(a.error_or(Counter(0)).value, 77);
        EXPECT_FALSE(a.ok().has_value());
        EXPECT_EQ(a.err()->value, 77);

        // Expected::emplace with non-nothrow loia::String and swap across value/error.
        loia::Expected<loia::String, int> sexp(loia::unexpect, 404);
        sexp.emplace("hello-long-heap-string-exceeding-23-bytes");
        EXPECT_TRUE(sexp.has_value());
        EXPECT_EQ(*sexp, "hello-long-heap-string-exceeding-23-bytes");
        loia::Expected<loia::String, int> sexp2(loia::unexpect, 500);
        loia::swap(sexp, sexp2);
        EXPECT_FALSE(sexp.has_value());
        EXPECT_EQ(sexp.error(), 500);
        EXPECT_TRUE(sexp2.has_value());
        EXPECT_EQ(*sexp2, "hello-long-heap-string-exceeding-23-bytes");
        EXPECT_EQ(loia::move(sexp2).ok(), loia::String("hello-long-heap-string-exceeding-23-bytes"));
    }
    EXPECT_EQ(Counter::alive, 0);
}

TEST(ExpectedTest, VoidSpecializationAndMonadic) {
    Counter::reset();
    {
        loia::Expected<void, Counter> ok;
        EXPECT_TRUE(ok.has_value());
        ok.value();
        *ok;
        EXPECT_EQ(Counter::alive, 0);

        loia::Expected<void, Counter> fail(loia::unexpect, 404);
        EXPECT_FALSE(fail.has_value());
        EXPECT_EQ(fail.error().value, 404);
        EXPECT_EQ(Counter::alive, 1);

        auto t1 = ok.transform([] { return 12; });
        EXPECT_TRUE(t1.has_value());
        EXPECT_EQ(*t1, 12);

        auto t2 = fail.transform([] { return 12; });
        EXPECT_FALSE(t2.has_value());
        EXPECT_EQ(t2.error().value, 404);

        auto te = fail.transform_error([](const Counter &c) { return c.value * 2; });
        EXPECT_FALSE(te.has_value());
        EXPECT_EQ(te.error(), 808);

        int side_effect = 0;
        auto vchain = ok.and_then([&]() -> loia::Expected<void, Counter> {
            side_effect = 1;
            return {};
        });
        EXPECT_TRUE(vchain.has_value());
        EXPECT_EQ(side_effect, 1);

        auto recovered = fail.or_else([](const Counter &) -> loia::Expected<void, int> { return {}; });
        EXPECT_TRUE(recovered.has_value());

        fail.emplace();
        EXPECT_TRUE(fail.has_value());
        EXPECT_EQ(Counter::alive, 1); // t2 still holds Counter(404)
    }
    EXPECT_EQ(Counter::alive, 0);
}

TEST(OptionalTest, EmptyBraceAssignmentResetsScalarsAndClasses) {
    loia::Optional<int> oi = 5;
    EXPECT_TRUE(oi.has_value());
    oi = {};
    EXPECT_FALSE(oi.has_value());
    oi = 42;
    EXPECT_TRUE(oi.has_value());
    EXPECT_EQ(*oi, 42);

    loia::Optional<double> od = 3.5;
    od = {};
    EXPECT_FALSE(od.has_value());

    int x = 1;
    loia::Optional<int *> op = &x;
    op = {};
    EXPECT_FALSE(op.has_value());

    struct NonScalarAgg {
        int a = 9;
    };

    loia::Optional<NonScalarAgg> oa = NonScalarAgg{3};
    oa = {};
    EXPECT_FALSE(oa.has_value());

    loia::Optional<NonTrivialDefault> oc = NonTrivialDefault(7);
    oc = {};
    EXPECT_FALSE(oc.has_value());
}

#if defined(__cpp_exceptions)
TEST(ExpectedTest, ExceptionSafeCrossAlternativeAssignmentNoDoubleDestroy) {
    ThrowingCopyNothrowMove::reset();
    {
        loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove> a(loia::in_place, 10);
        loia::Expected<ThrowingCopyNothrowMove, ThrowingCopyNothrowMove> e(loia::unexpect, 99);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 2);

        // T -> E copy assignment throws during E copy construction: old T must stay alive and intact.
        ThrowingCopyNothrowMove::throws_on_copy = 1;
        EXPECT_THROW(a = e, int);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 10);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 2);

        // E -> T copy assignment throws during T copy construction: old E must stay alive and intact.
        EXPECT_THROW(e = a, int);
        EXPECT_FALSE(e.has_value());
        EXPECT_EQ(e.error().value, 99);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 2);

        // T -> E via const Unexpected assignment throws: old T stays alive.
        ThrowingCopyNothrowMove::throws_on_copy = 0;
        loia::Unexpected<ThrowingCopyNothrowMove> uerr(loia::in_place, 77);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);
        ThrowingCopyNothrowMove::throws_on_copy = 1;
        EXPECT_THROW(a = uerr, int);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 10);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);

        // E -> T via value assignment throws: old E stays alive.
        ThrowingCopyNothrowMove::throws_on_copy = 0;
        ThrowingCopyNothrowMove::throws_on_value = 1;
        EXPECT_THROW(e = 123, int);
        EXPECT_FALSE(e.has_value());
        EXPECT_EQ(e.error().value, 99);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);

        // Non-throwing cross-alternative assignment succeeds cleanly after failed attempts.
        ThrowingCopyNothrowMove::throws_on_value = 0;
        a = e;
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 99);
        e = 55;
        EXPECT_TRUE(e.has_value());
        EXPECT_EQ(e->value, 55);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);

        // Throwing emplace preserves old value/error without double-destroy.
        ThrowingCopyNothrowMove::throws_on_value = 1;
        EXPECT_THROW(a.emplace(123), int);
        EXPECT_FALSE(a.has_value());
        EXPECT_EQ(a.error().value, 99);
        EXPECT_THROW(e.emplace(456), int);
        EXPECT_TRUE(e.has_value());
        EXPECT_EQ(e->value, 55);
        ThrowingCopyNothrowMove::throws_on_value = 0;
        a.emplace(88);
        EXPECT_TRUE(a.has_value());
        EXPECT_EQ(a->value, 88);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 3);
    }
    EXPECT_EQ(ThrowingCopyNothrowMove::alive, 0);
}
#endif

TEST(OptionalTest, OptionalBoolAndOptionalRefRuntime) {
    loia::Optional<bool> ob_empty;
    loia::Optional<bool> ob_false = false;
    loia::Optional<bool> ob_true = true;
    EXPECT_FALSE(ob_empty.has_value());
    EXPECT_TRUE(ob_false.has_value());
    EXPECT_FALSE(*ob_false);
    EXPECT_TRUE(ob_true.has_value());
    EXPECT_TRUE(*ob_true);
    EXPECT_TRUE(ob_empty.value_or_else([] { return true; }));
    EXPECT_FALSE(ob_false.value_or_else([] { return true; }));

    int lazy_calls = 0;
    loia::Optional<int> engaged = 42;
    EXPECT_EQ(engaged.value_or_else([&] {
        ++lazy_calls;
        return 99;
    }),
              42);
    EXPECT_EQ(lazy_calls, 0);
    loia::Optional<int> empty_i;
    EXPECT_EQ(empty_i.value_or_else([&] {
        ++lazy_calls;
        return 99;
    }),
              99);
    EXPECT_EQ(lazy_calls, 1);

    DerivedRef d{};
    d.base_val = 11;
    d.derived_val = 22;
    loia::Optional<DerivedRef &> od = d;
    loia::Optional<BaseRef &> obase = od;
    loia::Optional<const BaseRef &> ocbase = obase;
    ASSERT_TRUE(ocbase.has_value());
    EXPECT_EQ(ocbase->base_val, 11);
    obase->base_val = 33;
    EXPECT_EQ(d.base_val, 33);
    EXPECT_EQ(ocbase->base_val, 33);

    int x = 1;
    int y = 2;
    loia::Optional<int &> ox = x;
    loia::Optional<int &> oy = y;
    loia::swap(ox, oy);
    EXPECT_EQ(&(*ox), &y);
    EXPECT_EQ(&(*oy), &x);

    auto chained = ox.and_then([](int &v) -> loia::Optional<int &> {
        v += 10;
        return v;
    });
    ASSERT_TRUE(chained.has_value());
    EXPECT_EQ(y, 12);
    EXPECT_EQ(&(*chained), &y);
}

TEST(ExpectedTest, ExpectedRefHelpersAndRelaxedEmplace) {
    Counter::reset();
    {
        int x = 5;
        int y = 9;
        loia::Expected<int &, Counter> r_ok = x;
        loia::Expected<int &, Counter> r_err = loia::err(Counter(404));
        EXPECT_TRUE(r_ok.is_ok());
        EXPECT_FALSE(r_ok.is_err());
        EXPECT_FALSE(r_err.is_ok());
        EXPECT_TRUE(r_err.is_err());
        EXPECT_EQ(Counter::alive, 1);

        // Assign err -> ref destroys Counter error.
        r_err = r_ok;
        EXPECT_TRUE(r_err.is_ok());
        EXPECT_EQ(&(*r_err), &x);
        EXPECT_EQ(Counter::alive, 0);

        // Assign ref -> err constructs Counter error.
        r_err = loia::err(Counter(500));
        EXPECT_TRUE(r_err.is_err());
        EXPECT_EQ(r_err.error().value, 500);
        EXPECT_EQ(Counter::alive, 1);

        // Swap ref and err.
        r_ok.emplace(y);
        loia::swap(r_ok, r_err);
        EXPECT_TRUE(r_ok.is_err());
        EXPECT_EQ(r_ok.error().value, 500);
        EXPECT_TRUE(r_err.is_ok());
        EXPECT_EQ(&(*r_err), &y);

        // Monadic on Expected<T &, E>.
        auto recovered = r_ok.or_else([&](const Counter &c) -> loia::Expected<int &, int> {
            EXPECT_EQ(c.value, 500);
            return x;
        });
        ASSERT_TRUE(recovered.is_ok());
        EXPECT_EQ(&(*recovered), &x);

        auto mapped_err = r_ok.transform_error([](const Counter &c) { return c.value + 1; });
        EXPECT_TRUE(mapped_err.is_err());
        EXPECT_EQ(mapped_err.error(), 501);

        auto t_void = r_err.transform([](int &v) { v += 100; });
        EXPECT_TRUE(t_void.is_ok());
        EXPECT_EQ(y, 109);
    }
    EXPECT_EQ(Counter::alive, 0);

    // Cross-alternative assignment throws during throwing copy ctor: existing state preserved, no double-destroy.
    ThrowingCopyNothrowMove::reset();
    {
        loia::Expected<ThrowingCopyNothrowMove, int> e_err(loia::unexpect, 404);
        loia::Expected<ThrowingCopyNothrowMove, int> e_val(loia::in_place, 42);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 1);

#if defined(__cpp_exceptions)
        ThrowingCopyNothrowMove::throws_on_copy = 1;
        EXPECT_THROW(e_err = e_val, int);
        EXPECT_TRUE(e_err.is_err());
        EXPECT_EQ(e_err.error(), 404);
        EXPECT_EQ(ThrowingCopyNothrowMove::alive, 1);
        ThrowingCopyNothrowMove::throws_on_copy = 0;
#endif

        loia::swap(e_val, e_err);
        EXPECT_TRUE(e_val.is_err());
        EXPECT_EQ(e_val.error(), 404);
        EXPECT_TRUE(e_err.is_ok());
        EXPECT_EQ(e_err->value, 42);
    }
    EXPECT_EQ(ThrowingCopyNothrowMove::alive, 0);

    // Nothrow-constructible immovable types can emplace directly in-place.
    loia::Expected<NothrowImmovable, int> imm = loia::err(7);
    imm.emplace(10, 20);
    EXPECT_TRUE(imm.is_ok());
    EXPECT_EQ(imm->a, 10);
    EXPECT_EQ(imm->b, 20);

    // Throwing conversion proxy on Optional<T &> and Expected<T &, E> preserves state and does not terminate.
    Counter::reset();
    {
        int x = 10;
        int y = 20;
        [[maybe_unused]] ThrowingRefProxy bad_proxy{&y, true};
        ThrowingRefProxy good_proxy{&y, false};

#if defined(__cpp_exceptions)
        EXPECT_THROW((void) loia::Optional<int &>(bad_proxy), int);
#endif
        loia::Optional<int &> oref = x;
#if defined(__cpp_exceptions)
        EXPECT_THROW((void) oref.emplace(bad_proxy), int);
        EXPECT_TRUE(oref.has_value());
        EXPECT_EQ(&(*oref), &x);
#endif
        oref.emplace(good_proxy);
        EXPECT_EQ(&(*oref), &y);

#if defined(__cpp_exceptions)
        EXPECT_THROW((void) (loia::Expected<int &, Counter>(bad_proxy)), int);
#endif
        loia::Expected<int &, Counter> eref(loia::unexpect, 503);
        EXPECT_EQ(Counter::alive, 1);
#if defined(__cpp_exceptions)
        EXPECT_THROW((void) eref.emplace(bad_proxy), int);
        EXPECT_TRUE(eref.is_err());
        EXPECT_EQ(eref.error().value, 503);
        EXPECT_EQ(Counter::alive, 1);
#endif
        eref.emplace(good_proxy);
        EXPECT_TRUE(eref.is_ok());
        EXPECT_EQ(&(*eref), &y);
        EXPECT_EQ(Counter::alive, 0);
    }
    EXPECT_EQ(Counter::alive, 0);

    // Move-only loia::ok helper.
    MoveOnlyTracked::alive = 0;
    {
        auto make_res = [](bool succeed) -> loia::Expected<MoveOnlyTracked, int> {
            if (succeed) return loia::ok(MoveOnlyTracked(77));
            return loia::err(99);
        };
        auto r1 = make_res(true);
        ASSERT_TRUE(r1.is_ok());
        EXPECT_EQ(r1->id, 77);
        auto r2 = make_res(false);
        ASSERT_TRUE(r2.is_err());
        EXPECT_EQ(r2.error(), 99);
    }
    EXPECT_EQ(MoveOnlyTracked::alive, 0);
}

struct EmptyVal {
    friend constexpr bool operator==(EmptyVal, EmptyVal) noexcept { return true; }
};

struct EmptyErr {
    friend constexpr bool operator==(EmptyErr, EmptyErr) noexcept { return true; }
};

// Layout & niche guarantees across Windows MSVC ABI and Linux Itanium ABI.
static_assert(sizeof(loia::Optional<EmptyVal>) == 1);
static_assert(sizeof(loia::Optional<loia::Monostate>) == 1);
static_assert(sizeof(loia::Optional<void>) == 1);
static_assert(loia::is_trivially_copyable_v<loia::Optional<EmptyVal>>);
static_assert(loia::is_trivially_copyable_v<loia::Optional<void>>);
static_assert(loia::is_trivially_relocatable_v<loia::Optional<void>>);

static_assert(sizeof(loia::Expected<int, loia::Never>) == sizeof(int));
static_assert(sizeof(loia::Expected<void, loia::Never>) == 1);
static_assert(sizeof(loia::Expected<int &, loia::Never>) == sizeof(void *));
static_assert(sizeof(loia::Expected<void, void>) == 1);
static_assert(sizeof(loia::Expected<void, EmptyErr>) == 1);
static_assert(sizeof(loia::Expected<EmptyVal, EmptyErr>) == 1);
static_assert(sizeof(loia::Expected<EmptyVal, void>) == 1);
static_assert(sizeof(loia::Expected<int &, void>) == sizeof(void *));
static_assert(sizeof(loia::Expected<int &, EmptyErr>) == sizeof(void *));

// Expected<bool, E> still rejects Expected<int, E>, while allowing Expected<bool, G> (e.g. Never).
static_assert(loia::is_convertible_v<loia::Expected<bool, loia::Never>, loia::Expected<bool, int>>);
static_assert(!loia::is_constructible_v<loia::Expected<bool, int>, loia::Expected<int, loia::Never>>);

// Rvalue borrowing views are deleted to prevent dangling references.
template <class O>
concept CanRvalueAsRef = requires(O o) { loia::move(o).as_ref(); };
template <class O>
concept CanRvalueAsCref = requires(O o) { loia::move(o).as_cref(); };
template <class E>
concept CanRvalueOkRef = requires(E e) { loia::move(e).ok_ref(); };
template <class E>
concept CanRvalueErrRef = requires(E e) { loia::move(e).err_ref(); };

static_assert(!CanRvalueAsRef<loia::Optional<int>>);
static_assert(!CanRvalueAsCref<loia::Optional<int>>);
static_assert(!CanRvalueOkRef<loia::Expected<int, int>>);
static_assert(!CanRvalueErrRef<loia::Expected<int, int>>);

TEST(OptionalImprovementsTest, EmptyNicheVoidAndMonadics) {
    // 1-byte Optional<EmptyVal>.
    loia::Optional<EmptyVal> oe;
    EXPECT_FALSE(oe.has_value());
    oe.emplace();
    EXPECT_TRUE(oe.has_value());
    EXPECT_EQ(*oe, EmptyVal{});
    oe.reset();
    EXPECT_FALSE(oe.has_value());

    // Optional<void>.
    loia::Optional<void> ov;
    EXPECT_FALSE(ov.has_value());
    EXPECT_EQ(ov, loia::nullopt);
    ov.emplace();
    EXPECT_TRUE(ov.has_value());
    EXPECT_NE(ov, loia::nullopt);
    *ov;
    ov.value();
    auto ov_t = ov.transform([] { return 42; });
    static_assert(loia::SameAs<decltype(ov_t), loia::Optional<int>>);
    EXPECT_EQ(ov_t, 42);
    auto ov_e = ov.ok_or(7);
    static_assert(loia::SameAs<decltype(ov_e), loia::Expected<void, int>>);
    EXPECT_TRUE(ov_e.is_ok());
    ov.reset();
    EXPECT_EQ(ov.ok_or(7).error(), 7);

    // Optional<T>::transform returning void yields Optional<void>.
    int side = 0;
    loia::Optional<int> oi = 10;
    auto tv = oi.transform([&](int v) { side = v; });
    static_assert(loia::SameAs<decltype(tv), loia::Optional<void>>);
    EXPECT_TRUE(tv.has_value());
    EXPECT_EQ(side, 10);

    // filter, inspect, flatten, as_ref, copied, from_ptr, ok_or, ok_or_else, transpose.
    EXPECT_EQ(oi.filter([](int v) { return v > 5; }), 10);
    EXPECT_EQ(oi.filter([](int v) { return v > 20; }), loia::nullopt);

    int inspected = 0;
    oi.inspect([&](int &v) {
        inspected = v;
        v += 1;
    });
    EXPECT_EQ(inspected, 10);
    EXPECT_EQ(*oi, 11);

    loia::Optional<loia::Optional<int>> nested(loia::in_place, 55);
    EXPECT_EQ(nested.flatten(), 55);
    nested = loia::Optional<int>(loia::nullopt);
    EXPECT_EQ(nested.flatten(), loia::nullopt);

    auto oref = oi.as_ref();
    static_assert(loia::SameAs<decltype(oref), loia::Optional<int &>>);
    ASSERT_TRUE(oref.has_value());
    *oref = 99;
    EXPECT_EQ(*oi, 99);
    EXPECT_EQ(oref.copied(), 99);

    int target = 7;
    EXPECT_EQ(loia::Optional<int &>::from_ptr(nullptr), loia::nullopt);
    auto from_p = loia::Optional<int &>::from_ptr(&target);
    ASSERT_TRUE(from_p.has_value());
    EXPECT_EQ(&(*from_p), &target);

    EXPECT_EQ(oi.ok_or(404).value(), 99);
    loia::Optional<int> none;
    EXPECT_EQ(none.ok_or_else([] { return 404; }).error(), 404);

    // Optional<Expected<int, int>>::transpose -> Expected<Optional<int>, int>.
    loia::Optional<loia::Expected<int, int>> opt_ok(loia::in_place, 12);
    auto tr_ok = opt_ok.transpose();
    ASSERT_TRUE(tr_ok.is_ok());
    EXPECT_EQ(*tr_ok, 12);

    loia::Optional<loia::Expected<int, int>> opt_err(loia::in_place, loia::unexpect, 500);
    auto tr_err = opt_err.transpose();
    ASSERT_TRUE(tr_err.is_err());
    EXPECT_EQ(tr_err.error(), 500);

    loia::Optional<loia::Expected<int, int>> opt_none;
    auto tr_none = opt_none.transpose();
    ASSERT_TRUE(tr_none.is_ok());
    EXPECT_EQ(*tr_none, loia::nullopt);
}

TEST(ExpectedImprovementsTest, NeverVoidEmptyNichesAndMonadics) {
    // Infallible Expected<int, Never> implicitly widens into Expected<int, String>.
    loia::Expected<int, loia::Never> inf_v(42);
    EXPECT_TRUE(inf_v.is_ok());
    EXPECT_FALSE(inf_v.is_err());
    EXPECT_EQ(inf_v.value(), 42);
    loia::Expected<int, loia::String> widened = inf_v;
    EXPECT_TRUE(widened.is_ok());
    EXPECT_EQ(*widened, 42);

    loia::Expected<void, loia::Never> inf_void;
    loia::Expected<void, int> widened_void = inf_void;
    EXPECT_TRUE(widened_void.is_ok());

    int ref_x = 123;
    loia::Expected<int &, loia::Never> inf_ref(ref_x);
    loia::Expected<int &, EmptyErr> widened_ref = inf_ref;
    EXPECT_TRUE(widened_ref.is_ok());
    EXPECT_EQ(&(*widened_ref), &ref_x);

    // Expected<T, void> and Expected<T &, EmptyErr> pointer-niche.
    loia::Expected<int, void> ev_ok(7);
    loia::Expected<int, void> ev_err = loia::err();
    EXPECT_TRUE(ev_ok.is_ok());
    EXPECT_TRUE(ev_err.is_err());
    EXPECT_EQ(ev_err, loia::err());
    EXPECT_TRUE(ev_err.err().has_value());
    EXPECT_EQ(ev_err.transform_error([] { return 99; }).error(), 99);

    loia::Expected<int &, EmptyErr> ref_niche(loia::unexpect);
    EXPECT_TRUE(ref_niche.is_err());
    EXPECT_EQ(ref_niche.error(), EmptyErr{});
    ref_niche.emplace(ref_x);
    EXPECT_TRUE(ref_niche.is_ok());
    EXPECT_EQ(&(*ref_niche), &ref_x);

    // ok_ref, err_ref, error_or_else, inspect, inspect_error, flatten, transpose.
    loia::Expected<int, int> ok_e(10);
    loia::Expected<int, int> err_e(loia::unexpect, 20);
    ASSERT_TRUE(ok_e.ok_ref().has_value());
    *ok_e.ok_ref() = 15;
    EXPECT_EQ(*ok_e, 15);
    EXPECT_FALSE(ok_e.err_ref().has_value());

    ASSERT_TRUE(err_e.err_ref().has_value());
    *err_e.err_ref() = 25;
    EXPECT_EQ(err_e.error(), 25);
    EXPECT_EQ(ok_e.error_or_else([](int v) { return v + 100; }), 115);

    int log = 0;
    ok_e.inspect([&](int &v) { log += v; }).inspect_error([&](int &) { log += 1000; });
    EXPECT_EQ(log, 15);
    err_e.inspect([&](int &) { log += 1000; }).inspect_error([&](int &e) { log += e; });
    EXPECT_EQ(log, 40);

    // flatten: Expected<Expected<int, int>, int> -> Expected<int, int>.
    loia::Expected<loia::Expected<int, int>, int> nested_ok(loia::in_place, 88);
    EXPECT_EQ(nested_ok.flatten().value(), 88);
    loia::Expected<loia::Expected<int, int>, int> nested_inner_err(loia::in_place, loia::unexpect, 33);
    EXPECT_EQ(nested_inner_err.flatten().error(), 33);
    loia::Expected<loia::Expected<int, int>, int> nested_outer_err(loia::unexpect, 44);
    EXPECT_EQ(nested_outer_err.flatten().error(), 44);

    // transpose: Expected<Optional<int>, int> -> Optional<Expected<int, int>>.
    loia::Expected<loia::Optional<int>, int> eo_some(loia::in_place, 5);
    auto t_some = eo_some.transpose();
    ASSERT_TRUE(t_some.has_value());
    EXPECT_EQ(t_some->value(), 5);

    loia::Expected<loia::Optional<int>, int> eo_none(loia::in_place, loia::nullopt);
    EXPECT_FALSE(eo_none.transpose().has_value());

    loia::Expected<loia::Optional<int>, int> eo_err(loia::unexpect, 77);
    auto t_err = eo_err.transpose();
    ASSERT_TRUE(t_err.has_value());
    EXPECT_EQ(t_err->error(), 77);

    // Constexpr end-to-end check.
    constexpr int kExpConst = []() constexpr {
        loia::Expected<int, loia::Never> a(10);
        loia::Expected<int, EmptyErr> b = a;
        return b.transform([](int x) { return x + 5; }).value();
    }();
    static_assert(kExpConst == 15);
    EXPECT_EQ(kExpConst, 15);
}

struct EmptyBase {};

struct EmptyDerived : EmptyBase {};

struct ObsEmpty {
    static inline const void *last_ctor_this = nullptr;
    static inline int assign_calls = 0;
    static inline int swap_calls = 0;

    ObsEmpty() noexcept = default;
    ObsEmpty(const ObsEmpty &) noexcept = default;
    ObsEmpty(ObsEmpty &&) noexcept = default;
    ObsEmpty &operator=(const ObsEmpty &) noexcept = default;
    ObsEmpty &operator=(ObsEmpty &&) noexcept = default;
    ~ObsEmpty() noexcept = default;

    explicit ObsEmpty(int) noexcept { last_ctor_this = this; }

    ObsEmpty &operator=(int) noexcept {
        ++assign_calls;
        return *this;
    }

    friend void swap(ObsEmpty &, ObsEmpty &) noexcept { ++swap_calls; }

    static void reset() noexcept {
        last_ctor_this = nullptr;
        assign_calls = 0;
        swap_calls = 0;
    }
};

TEST(SumtypeReviewRegressionsTest, VoidInspectErrorEmptyInheritanceImmovableAndNicheOptionals) {
    // Fable P1-1: inspect_error on Expected with E = void (primary, void, and T&).
    int err_hits = 0;
    loia::Expected<int, void> ev_err = loia::err();
    ev_err.inspect_error([&] { ++err_hits; });
    static_cast<const loia::Expected<int, void> &>(ev_err).inspect_error([&] { ++err_hits; });
    loia::Expected<void, void> evv_err = loia::err();
    evv_err.inspect_error([&] { ++err_hits; });
    int x = 1;
    loia::Expected<int &, void> evr_err = loia::err();
    evr_err.inspect_error([&] { ++err_hits; });
    EXPECT_EQ(err_hits, 4);

    // Astra P2-1 / Fable P2-1: inheritance-related empty Expected<EmptyBase, EmptyDerived>.
    loia::Expected<EmptyBase, EmptyDerived> e_inh(loia::in_place);
    EXPECT_TRUE(e_inh.is_ok());
    e_inh = loia::err(EmptyDerived{});
    EXPECT_TRUE(e_inh.is_err());

    // Astra P1-4: observable empty this-address, operator=, and ADL swap in Optional & Expected.
    ObsEmpty::reset();
    {
        loia::Optional<ObsEmpty> o1(loia::in_place, 1);
        EXPECT_EQ(ObsEmpty::last_ctor_this, &o1.value());
        o1 = 2;
        EXPECT_EQ(ObsEmpty::assign_calls, 1);
        loia::Optional<ObsEmpty> o2(loia::in_place);
        loia::swap(o1, o2);
        EXPECT_EQ(ObsEmpty::swap_calls, 1);

        loia::Expected<void, ObsEmpty> e1(loia::unexpect, 3);
        EXPECT_EQ(ObsEmpty::last_ctor_this, &e1.error());
        loia::Expected<void, ObsEmpty> e2(loia::unexpect);
        loia::swap(e1, e2);
        EXPECT_EQ(ObsEmpty::swap_calls, 2);
    }

    // Astra P2-3 / Fable P2-2, P2-3, P2-4: Never transpose, and_then widening, and flatten.
    {
        loia::Optional<loia::Expected<int, loia::Never>> oen(loia::in_place, 42);
        auto tr = oen.transpose();
        static_assert(loia::SameAs<decltype(tr), loia::Expected<loia::Optional<int>, loia::Never>>);
        EXPECT_EQ(*tr, 42);

        loia::Expected<int, loia::Never> inf(10);
        auto chained = inf.and_then([](int v) -> loia::Expected<int, int> { return v + 5; });
        static_assert(loia::SameAs<decltype(chained), loia::Expected<int, int>>);
        EXPECT_EQ(*chained, 15);

        loia::Expected<loia::Expected<int, int>, loia::Never> nested(loia::in_place, loia::unexpect, 77);
        auto flat = nested.flatten();
        static_assert(loia::SameAs<decltype(flat), loia::Expected<int, int>>);
        ASSERT_TRUE(flat.is_err());
        EXPECT_EQ(flat.error(), 77);
    }

    // Astra P2-4 / Fable P2-6: immovable prvalue callbacks on void transform / transform_error paths.
    {
        loia::Optional<void> ov(loia::in_place);
        auto oi = ov.transform([] { return Immovable(1, 2); });
        ASSERT_TRUE(oi.has_value());
        EXPECT_EQ(oi->a, 1);
        EXPECT_EQ(oi->b, 2);

        loia::Expected<int, void> ev(10);
        auto ei = ev.transform([](int v) { return Immovable(v, v + 1); });
        ASSERT_TRUE(ei.is_ok());
        EXPECT_EQ(ei->a, 10);

        loia::Expected<int, void> eve = loia::err();
        auto eie = eve.transform_error([] { return Immovable(3, 4); });
        ASSERT_TRUE(eie.is_err());
        EXPECT_EQ(eie.error().a, 3);
    }

    // Astra P2-5 / Fable P2-5: ok_or("literal") and ok_or_else returning const int &.
    {
        loia::Optional<int> none;
        auto e_lit = none.ok_or("missing");
        static_assert(loia::SameAs<decltype(e_lit), loia::Expected<int, const char *>>);
        ASSERT_TRUE(e_lit.is_err());
        EXPECT_EQ(loia::StrView(e_lit.error()), "missing");

        const int code = 404;
        auto e_ref = none.ok_or_else([&]() -> const int & { return code; });
        static_assert(loia::SameAs<decltype(e_ref), loia::Expected<int, int>>);
        EXPECT_EQ(e_ref.error(), 404);
    }

    // Fable P2-13: Expected<T &, E>::copied().
    {
        loia::Expected<int &, int> er(x);
        auto ec = er.copied();
        static_assert(loia::SameAs<decltype(ec), loia::Expected<int, int>>);
        ASSERT_TRUE(ec.is_ok());
        EXPECT_EQ(*ec, 1);
    }

    // Fable P1-2: niche Optional specializations (Box, Arc, FnRef, OffsetAlloc) API parity.
    {
        auto b_ok = loia::try_make_box<int>(55).ok_or("oom");
        static_assert(loia::SameAs<decltype(b_ok), loia::Expected<loia::Box<int>, const char *>>);
        ASSERT_TRUE(b_ok.is_ok());
        EXPECT_EQ(**b_ok, 55);

        int touched = 0;
        auto opt_box = loia::try_make_box<int>(9);
        auto tv = opt_box.transform([&](const loia::Box<int> &b) { touched = *b; });
        static_assert(loia::SameAs<decltype(tv), loia::Optional<void>>);
        EXPECT_TRUE(tv.has_value());
        EXPECT_EQ(touched, 9);
        EXPECT_TRUE(opt_box.as_ref().has_value());
        EXPECT_TRUE(loia::move(opt_box).filter([](const loia::Box<int> &b) { return *b == 9; }).has_value());

        auto a_ok = loia::try_make_arc<int>(66).ok_or("oom");
        ASSERT_TRUE(a_ok.is_ok());
        EXPECT_EQ(**a_ok, 66);

        auto fn = []() noexcept -> int { return 7; };
        loia::Optional<loia::FnRef<int()>> ofn(fn);
        auto fn_res = ofn.filter([](const auto &f) { return f() == 7; }).ok_or(1);
        ASSERT_TRUE(fn_res.is_ok());
        EXPECT_EQ((*fn_res)(), 7);

        loia::Optional<loia::OffsetAlloc> oa;
        EXPECT_EQ(oa.ok_or("no_alloc").error(), loia::StrView("no_alloc"));
    }

    // Nothrow comparison contract on Optional / Expected / Ok / Unexpected.
    {
        struct ThrowingEq {
            int v = 0;

            bool operator==(const ThrowingEq &o) const { return v == o.v; }
        };

        auto has_eq = []<class A, class B>(loia::type_identity<A>, loia::type_identity<B>) consteval {
            return requires(const A &a, const B &b) { a == b; };
        };

        static_assert(noexcept(loia::Optional<int>{1} == loia::Optional<int>{1}));
        static_assert(noexcept(loia::Optional<int>{1} == 1));
        static_assert(noexcept(loia::Expected<int, int>{1} == loia::Expected<int, int>{1}));
        static_assert(noexcept(loia::Ok<int>{1} == loia::Ok<int>{1}));
        static_assert(noexcept(loia::Unexpected<int>{1} == loia::Unexpected<int>{1}));

        static_assert(!has_eq(loia::type_identity<loia::Optional<ThrowingEq>>{}, loia::type_identity<loia::Optional<ThrowingEq>>{}));
        static_assert(!has_eq(loia::type_identity<loia::Optional<ThrowingEq>>{}, loia::type_identity<ThrowingEq>{}));
        static_assert(!has_eq(loia::type_identity<loia::Ok<ThrowingEq>>{}, loia::type_identity<loia::Ok<ThrowingEq>>{}));
        static_assert(!has_eq(loia::type_identity<loia::Unexpected<ThrowingEq>>{}, loia::type_identity<loia::Unexpected<ThrowingEq>>{}));
        static_assert(
            !has_eq(loia::type_identity<loia::Expected<ThrowingEq, int>>{}, loia::type_identity<loia::Expected<ThrowingEq, int>>{}));
        static_assert(
            !has_eq(loia::type_identity<loia::Expected<int, ThrowingEq>>{}, loia::type_identity<loia::Expected<int, ThrowingEq>>{}));
        static_assert(
            !has_eq(loia::type_identity<loia::Expected<void, ThrowingEq>>{}, loia::type_identity<loia::Expected<void, ThrowingEq>>{}));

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

            bool operator==(const MutableThrowRef &o) const noexcept { return v == o.v; }
        };

        MutableThrowRef m1{1};
        MutableThrowRef m2{1};
        loia::Optional<MutableThrowRef &> or1(m1);
        loia::Optional<MutableThrowRef &> or2(m2);
        EXPECT_TRUE(or1 == or2);
        EXPECT_TRUE(or1 == m2);
        EXPECT_TRUE(m1 == or2);

        loia::Expected<MutableThrowRef &, int> er1(m1);
        loia::Expected<MutableThrowRef &, int> er2(m2);
        EXPECT_TRUE(er1 == er2);
        EXPECT_TRUE(er1 == m2);
        EXPECT_TRUE(m1 == er2);
    }

    // Derived classes shadowing internal member names must not hijack deduced-this lookups.
    {
        struct DerivedOpt : loia::Optional<int> {
            using loia::Optional<int>::Optional;
            bool engaged_ = true;
            int storage_ = 999;
        };

        static_assert(DerivedOpt{}.value_or(77) == 77);
        static_assert(DerivedOpt{42}.value_or(77) == 42);
        DerivedOpt d_empty;
        EXPECT_EQ(d_empty.value_or(77), 77);
        EXPECT_EQ(d_empty.or_else([] { return loia::Optional<int>(88); }), loia::Optional<int>(88));
        DerivedOpt d_full(12);
        EXPECT_EQ(*d_full, 12);
        EXPECT_EQ(d_full.transform([](int v) { return v + 1; }), loia::Optional<int>(13));
        EXPECT_EQ(d_full.filter([](int v) { return v > 10; }), loia::Optional<int>(12));

        struct DerivedExp : loia::Expected<int, int> {
            using loia::Expected<int, int>::Expected;

            struct FakeStorage {
                constexpr bool has_val() const noexcept { return true; }
            } storage_;
        };

        static_assert(DerivedExp(loia::unexpect, 5).value_or(77) == 77);
        static_assert(DerivedExp(loia::unexpect, 5).error() == 5);
        static_assert(DerivedExp(loia::in_place, 19).value() == 19);

        struct DerivedVoidExp : loia::Expected<void, int> {
            using loia::Expected<void, int>::Expected;

            struct FakeStorage {
                constexpr bool has_val() const noexcept { return true; }
            } storage_;
        };

        static_assert(DerivedVoidExp(loia::unexpect, 9).error() == 9);
        static_assert(DerivedVoidExp(loia::unexpect, 9).error_or(1) == 9);

        struct DerivedUnexp : loia::Unexpected<int> {
            using loia::Unexpected<int>::Unexpected;
            int err_ = 999;
        };

        static_assert(DerivedUnexp(3).error() == 3);

        struct DerivedOk : loia::Ok<int> {
            using loia::Ok<int>::Ok;
            int val_ = 999;
        };

        static_assert(DerivedOk(4).value() == 4);
    }
}

} // namespace
