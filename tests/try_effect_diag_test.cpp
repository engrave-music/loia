#include <gtest/gtest.h>
#include <loia/box.h>
#include <loia/diag.h>
#include <loia/effect.h>
#include <loia/error_set.h>
#include <loia/expected.h>
#include <loia/fn.h>
#include <loia/io.h>
#include <loia/string.h>
#include <loia/thread.h>
#include <loia/try.h>
#include <loia/vec.h>

namespace {

struct ErrA {
    int code = 1;
    bool operator==(const ErrA &) const noexcept = default;
};

struct ErrB {
    int code = 2;
    bool operator==(const ErrB &) const noexcept = default;
};

struct ErrC {
    int code = 3;
    bool operator==(const ErrC &) const noexcept = default;
};

using SubErr = loia::ErrorSet<ErrA, ErrB>;
using WideErr = loia::ErrorSet<ErrC, ErrB, ErrA>;

struct NonCopyableTarget {
    int val = 0;

    explicit NonCopyableTarget(int v) noexcept : val(v) {}

    NonCopyableTarget(const NonCopyableTarget &) = delete;
    NonCopyableTarget &operator=(const NonCopyableTarget &) = delete;
    NonCopyableTarget(NonCopyableTarget &&) = delete;
    NonCopyableTarget &operator=(NonCopyableTarget &&) = delete;
};

// Temporary owner returning const Expected& member references that expire at full-expression end.
struct TempBatch {
    loia::Expected<int, int> val;
    loia::Expected<void, int> vres;

    constexpr explicit TempBatch(int v) noexcept : val(v), vres() {}

    constexpr TempBatch(int err_v, int err_void) noexcept : val(loia::err(err_v)), vres(loia::err(err_void)) {}

    constexpr const loia::Expected<int, int> &get() const noexcept { return val; }

    constexpr const loia::Expected<void, int> &get_void() const noexcept { return vres; }
};

// P1-2: Temporary owner returning Expected<T &, int> whose referent dies with the temporary!
struct TempOwnedIntRef {
    int storage = 0;
    bool ok = true;

    constexpr explicit TempOwnedIntRef(int v, bool is_ok = true) noexcept : storage(v), ok(is_ok) {}

    constexpr loia::Expected<int &, int> get_ref() noexcept {
        if (!ok) return loia::err(storage);
        return storage;
    }
};

struct TempOwnedHeapStringRef {
    loia::String storage;
    bool ok = true;

    explicit TempOwnedHeapStringRef(const char *s, bool is_ok) : storage(s), ok(is_ok) {}

    loia::Expected<loia::String &, int> get_ref() noexcept {
        if (!ok) return loia::err(404);
        return storage;
    }
};

struct TempHeapBatch {
    loia::Expected<loia::String, loia::String> val;

    explicit TempHeapBatch(const char *s, bool ok)
        : val(ok ? loia::Expected<loia::String, loia::String>(loia::String(s)) :
                   loia::Expected<loia::String, loia::String>(loia::err(loia::String(s)))) {}

    const loia::Expected<loia::String, loia::String> &get() const noexcept { return val; }
};

struct TempRefBatch {
    loia::Expected<NonCopyableTarget &, int> ref;

    explicit TempRefBatch(NonCopyableTarget &t) noexcept : ref(t) {}

    const loia::Expected<NonCopyableTarget &, int> &get() const noexcept { return ref; }
};

template <class A, class B>
constexpr loia::Expected<loia::Pair<A, B>, ErrA> make_pair_exp(A a, B b, bool fail) noexcept {
    if (fail) return loia::err(ErrA{9});
    return loia::Pair<A, B>{a, b};
}

constexpr loia::Expected<int, ErrA> ce_ok_int(int x) noexcept { return x; }

constexpr loia::Expected<int, ErrA> ce_err_int(int code) noexcept { return loia::err(ErrA{code}); }

constexpr loia::Expected<void, ErrA> ce_void(bool ok) noexcept {
    if (!ok) return loia::err(ErrA{7});
    return {};
}

constexpr loia::Expected<bool, ErrA> ce_bool(int mode) noexcept {
    if (mode < 0) return loia::err(ErrA{11});
    return mode != 0;
}

constexpr loia::Expected<int, WideErr> ce_pipeline(int a, int b, bool v_ok, int b_mode) noexcept {
    LOIA_TRY(ce_ok_int(a));
    LOIA_TRY_VOID(ce_void(v_ok));
    int dst = -1;
    LOIA_TRY_ASSIGN(dst, ce_ok_int(b));
    LOIA_TRY_LET(const bool flag, ce_bool(b_mode));
    LOIA_TRY_LET((loia::Pair<int, int> p), make_pair_exp<int, int>(dst, flag ? 10 : 0, false));
    return p.first + p.second;
}

constexpr loia::Expected<int, int> ce_temp_member_pipeline(bool ok_v, bool ok_void) noexcept {
    if (ok_void) {
        LOIA_TRY_VOID(TempBatch(1).get_void());
    } else {
        LOIA_TRY_VOID(TempBatch(1, 99).get_void());
    }
    LOIA_TRY(ok_v ? TempBatch(5).get() : TempBatch(77, 1).get());
    int dst = 0;
    LOIA_TRY_ASSIGN(dst, ok_v ? TempBatch(12).get() : TempBatch(88, 1).get());
    LOIA_TRY_LET(int x, ok_v ? TempBatch(30).get() : TempBatch(66, 1).get());
    return dst + x;
}

constexpr loia::Expected<int, int> ce_temp_owned_ref_pipeline(bool ok_assign, bool ok_let) noexcept {
    int dst = 0;
    LOIA_TRY_ASSIGN(dst, TempOwnedIntRef(17, ok_assign).get_ref());
    LOIA_TRY_LET(int x, TempOwnedIntRef(25, ok_let).get_ref());
    return dst + x;
}

constexpr loia::Expected<int, WideErr> ce_fail_assign(int &touched, int &evals) noexcept {
    touched = 42;
    auto pick_dst = [&]() constexpr -> int & {
        ++evals;
        return touched;
    };
    LOIA_TRY_ASSIGN(pick_dst(), ce_err_int(55));
    return touched;
}

consteval int ce_checked_positive(int x) noexcept {
    if (x <= 0) {
        LOIA_CONSTEVAL_FAIL("x must be positive");
    }
    return x * 2;
}

static_assert(ce_checked_positive(5) == 10);
static_assert(ce_pipeline(1, 5, true, 1) == 15);
static_assert(ce_pipeline(1, 5, true, 0) == 5);
static_assert(ce_pipeline(1, 5, false, 1).is_err());
static_assert(ce_pipeline(1, 5, false, 1).error().holds<ErrA>());
static_assert(ce_pipeline(1, 5, false, 1).error().get<ErrA>().code == 7);
static_assert(ce_pipeline(1, 5, true, -1).is_err());
static_assert(ce_pipeline(1, 5, true, -1).error().get<ErrA>().code == 11);

static_assert(ce_temp_member_pipeline(true, true) == 42);
static_assert(ce_temp_member_pipeline(false, true).error() == 77);
static_assert(ce_temp_member_pipeline(true, false).error() == 99);

static_assert(ce_temp_owned_ref_pipeline(true, true) == 42);
static_assert(ce_temp_owned_ref_pipeline(false, true).error() == 17);
static_assert(ce_temp_owned_ref_pipeline(true, false).error() == 25);

static_assert([]() constexpr {
    int t = 0;
    int evals = 0;
    auto r = ce_fail_assign(t, evals);
    return r.is_err() && r.error().get<ErrA>().code == 55 && t == 42 && evals == 0;
}());

LOIA_COLD_ERROR int cold_error_helper(int x) noexcept { return x + 100; }

LOIA_COLD_ERROR LOIA_PRESERVE_MOST int cold_preserve_most_helper(int x) noexcept { return x + 200; }

// Effect tags for testing.
struct MulEffect {
    using Request = int;
    using Reply = int;

    static int default_handle(const int &x) noexcept { return x; }
};

struct VoidNotifyEffect {
    using Request = int;
    using Reply = void;

    static void default_handle(const int &) noexcept {}
};

struct ZeroArgEffect {
    using Request = void;
    using Reply = int;

    static int default_handle() noexcept { return -1; }
};

struct ZeroArgVoidEffect {
    using Request = void;
    using Reply = void;

    static void default_handle() noexcept {}
};

struct PtrReplyEffect {
    using Request = void;
    using Reply = int *;
};

// Negative EffectTag tests: reference, immovable, InPlaceT, and NullOptT replies are forbidden.
struct RefReplyEffect {
    using Request = void;
    using Reply = int &;
};

struct ImmovableReplyEffect {
    using Request = void;
    using Reply = NonCopyableTarget;
};

struct InPlaceReplyEffect {
    using Request = void;
    using Reply = loia::InPlaceT;
};

struct NullOptReplyEffect {
    using Request = void;
    using Reply = loia::NullOptT;
};

struct ConstVoidReplyEffect {
    using Request = void;
    using Reply = const void;
};

struct ConstVoidRequestEffect {
    using Request = const void;
    using Reply = int;
};

struct NoPolicyEffect {
    using Request = int;
    using Reply = int;
};

struct TrapOnlyEffect {
    using Request = int;
    using Reply = int;
    static constexpr loia::UnhandledEffect unhandled = loia::UnhandledEffect::Trap;
};

struct ConflictingPolicyEffect {
    using Request = int;
    using Reply = int;
    static constexpr loia::UnhandledEffect unhandled = loia::UnhandledEffect::Trap;

    static int default_handle(const int &x) noexcept { return x; }
};

struct CustomSlotEffect {
    using Request = int;
    using Reply = int;

    static int default_handle(const int &x) noexcept { return x; }
};

struct CustomSlotDiag {
    int code = 0;
};

loia::EffectSlotState &external_effect_slot() noexcept {
    static constinit thread_local loia::EffectSlotState slot{};
    return slot;
}

void *&external_diag_slot() noexcept {
    static constinit thread_local void *slot = nullptr;
    return slot;
}

int static_mul_handler(const int &x) noexcept { return x * 3; }

int static_mul_outer_handler(const int &x, const loia::Outer<MulEffect> &outer) noexcept { return outer.perform(x) + 1; }

template <class Tag>
concept CanPerformInt = requires(int x) { loia::perform<Tag>(x); };

template <class T>
concept CanExplicitBool = requires(const T &x) { static_cast<bool>(x); };

template <class T>
concept CanFormDiagScope = requires { typename loia::DiagScope<T>; };

} // namespace

namespace loia {

template <>
struct EffectSlot<CustomSlotEffect> {
    static EffectSlotState &state() noexcept { return external_effect_slot(); }
};

template <>
struct DiagSlot<CustomSlotDiag> {
    static void *&head() noexcept { return external_diag_slot(); }
};

} // namespace loia

// Static contract checks for EffectTag, Outer, EffectScope, and DiagScope.
static_assert(loia::EffectTag<MulEffect>);
static_assert(loia::EffectTag<PtrReplyEffect>);
static_assert(!loia::EffectTag<RefReplyEffect>);
static_assert(!loia::EffectTag<ImmovableReplyEffect>);
static_assert(!loia::EffectTag<InPlaceReplyEffect>);
static_assert(!loia::EffectTag<NullOptReplyEffect>);
static_assert(!loia::EffectTag<ConstVoidReplyEffect>);
static_assert(!loia::EffectTag<ConstVoidRequestEffect>);

static_assert(!loia::is_copy_constructible_v<loia::Outer<MulEffect>>);
static_assert(!loia::is_move_constructible_v<loia::Outer<MulEffect>>);
static_assert(!loia::is_copy_assignable_v<loia::Outer<MulEffect>>);
static_assert(!loia::is_move_assignable_v<loia::Outer<MulEffect>>);

static_assert(!loia::is_copy_constructible_v<loia::EffectScope<MulEffect>>);
static_assert(!loia::is_move_constructible_v<loia::EffectScope<MulEffect>>);
static_assert(!loia::is_copy_assignable_v<loia::EffectScope<MulEffect>>);
static_assert(!loia::is_move_assignable_v<loia::EffectScope<MulEffect>>);
static_assert(!loia::is_constructible_v<loia::EffectScope<MulEffect>, loia::FnRef<int(const int &) noexcept>>);
static_assert(
    !loia::is_constructible_v<loia::EffectScope<MulEffect>, loia::FnRef<int(const int &, const loia::Outer<MulEffect> &) noexcept>>);
static_assert(!loia::is_constructible_v<loia::EffectScope<MulEffect>, decltype([](const int &x) noexcept { return x; }) &&>);
static_assert(!loia::is_constructible_v<loia::EffectScope<MulEffect>, loia::nullptr_t>);

static_assert(CanPerformInt<MulEffect>);
static_assert(CanPerformInt<TrapOnlyEffect>);
static_assert(!CanPerformInt<NoPolicyEffect>);
static_assert(!CanPerformInt<ConflictingPolicyEffect>);

static_assert(CanFormDiagScope<int>);
static_assert(loia::ValidDiagPayload<int>);
static_assert(!loia::ValidDiagPayload<NonCopyableTarget>);
static_assert(!CanFormDiagScope<loia::InPlaceT>);
static_assert(!CanFormDiagScope<loia::NullOptT>);
static_assert(!CanFormDiagScope<loia::Never>);
static_assert(!CanFormDiagScope<int &>);
static_assert(!loia::is_copy_constructible_v<loia::DiagScope<int>>);
static_assert(!loia::is_move_constructible_v<loia::DiagScope<int>>);
static_assert(CanExplicitBool<loia::DiagScope<int>>);
static_assert(!CanExplicitBool<loia::DiagScope<bool>>);

#define TEST_SAME_LINE_TWO_TRY_LETS(a, b, ea, eb) \
    LOIA_TRY_LET_NAMED(first, int a, ea);         \
    LOIA_TRY_LET_NAMED(second, int b, eb)

#define TEST_SAME_LINE_TWO_BORROWS(a, b, ea, eb)     \
    LOIA_TRY_BORROW_NAMED(first, const auto &a, ea); \
    LOIA_TRY_BORROW_NAMED(second, const auto &b, eb)

TEST(TryMacroTest, SingleEvalMoveOnlyBorrowVoidAndErrorWidening) {
    int eval_count = 0;
    auto make_box_ok = [&]() -> loia::Expected<loia::Box<int>, SubErr> {
        ++eval_count;
        return loia::make_box<int>(77);
    };
    auto make_box_err = [&]() -> loia::Expected<loia::Box<int>, SubErr> {
        ++eval_count;
        return loia::err(SubErr(ErrB{42}));
    };

    NonCopyableTarget target{123};
    auto get_ref = [&](bool ok) -> loia::Expected<NonCopyableTarget &, ErrA> {
        ++eval_count;
        if (!ok) return loia::err(ErrA{8});
        return target;
    };

    auto run_ok = [&]() -> loia::Expected<int, WideErr> {
        LOIA_TRY_LET(auto b, make_box_ok());
        LOIA_TRY_BORROW(auto &ref, get_ref(true));
        EXPECT_EQ(&ref, &target);
        LOIA_TRY_LET((auto [p1, p2]), make_pair_exp<int, int>(*b, ref.val, false));
        LOIA_TRY(loia::Expected<bool, ErrA>(false));
        LOIA_TRY_LET(bool flag, loia::Expected<bool, ErrA>(false));
        EXPECT_FALSE(flag);
        return p1 + p2;
    };

    auto ok_res = run_ok();
    ASSERT_TRUE(ok_res.is_ok());
    EXPECT_EQ(*ok_res, 200);
    EXPECT_EQ(eval_count, 2);

    auto run_err = [&]() -> loia::Expected<int, WideErr> {
        LOIA_TRY_LET(auto b, make_box_err());
        return *b;
    };

    auto err_res = run_err();
    ASSERT_TRUE(err_res.is_err());
    ASSERT_TRUE(err_res.error().holds<ErrB>());
    EXPECT_EQ(err_res.error().get<ErrB>().code, 42);
    EXPECT_EQ(eval_count, 3);

    // Move-only error type propagation.
    auto move_only_err = []() -> loia::Expected<int, loia::Box<int>> {
        auto inner = []() -> loia::Expected<void, loia::Box<int>> { return loia::err(loia::make_box<int>(999)); };
        LOIA_TRY_VOID(inner());
        return 1;
    };
    auto mo_res = move_only_err();
    ASSERT_TRUE(mo_res.is_err());
    EXPECT_EQ(*mo_res.error(), 999);

    // Void error propagation.
    auto void_err_fn = [](bool ok) -> loia::Expected<int, void> {
        auto step = [ok]() -> loia::Expected<void, void> { return ok ? loia::Expected<void, void>{} : loia::err(); };
        LOIA_TRY_VOID(step());
        return 5;
    };
    EXPECT_TRUE(void_err_fn(true).is_ok());
    EXPECT_TRUE(void_err_fn(false).is_err());

    // Lvalue Expected: LOIA_TRY + LOIA_TRY_BORROW work on move-only lvalue without copying T.
    loia::Expected<int, ErrA> lval(19);
    loia::Expected<loia::Box<int>, ErrA> lval_box(loia::make_box<int>(5));
    auto use_lval = [&]() -> loia::Expected<int, ErrA> {
        LOIA_TRY(lval_box);
        LOIA_TRY_BORROW(const loia::Box<int> &borrowed_box, lval_box);
        EXPECT_EQ(&borrowed_box, &(*lval_box));
        int out = 0;
        LOIA_TRY_ASSIGN(out, lval);
        LOIA_TRY_LET(const int copy, lval);
        return out + copy + *borrowed_box;
    };
    auto lv_res = use_lval();
    ASSERT_TRUE(lv_res.is_ok());
    EXPECT_EQ(*lv_res, 43);
    EXPECT_EQ(*lval, 19);
    EXPECT_EQ(**lval_box, 5);

    EXPECT_EQ(cold_error_helper(5), 105);
    EXPECT_EQ(cold_preserve_most_helper(5), 205);
}

TEST(TryMacroTest, ExpiredTempOwnersRefMaterializationAndNamedHygiene) {
    // Temporary owner with heap-backed String returning const Expected<String, String> &.
    auto run_temp_heap = [](bool ok) -> loia::Expected<loia::String, loia::String> {
        LOIA_TRY_LET(auto s, TempHeapBatch("a-long-heap-backed-string-exceeding-sso-threshold-32", ok).get());
        return s;
    };
    auto th_ok = run_temp_heap(true);
    ASSERT_TRUE(th_ok.is_ok());
    EXPECT_EQ(th_ok->view(), "a-long-heap-backed-string-exceeding-sso-threshold-32");
    auto th_err = run_temp_heap(false);
    ASSERT_TRUE(th_err.is_err());
    EXPECT_EQ(th_err.error().view(), "a-long-heap-backed-string-exceeding-sso-threshold-32");

    // P1-2: Temporary owner with heap-backed String returning Expected<String &, int> (ASan verified).
    auto run_temp_ref_assign = [](bool ok) -> loia::Expected<loia::String, int> {
        loia::String dst;
        LOIA_TRY_ASSIGN(dst, TempOwnedHeapStringRef("heap-string-owned-by-temporary-assigned-before-expiry-012345", ok).get_ref());
        return dst;
    };
    auto tra_ok = run_temp_ref_assign(true);
    ASSERT_TRUE(tra_ok.is_ok());
    EXPECT_EQ(tra_ok->view(), "heap-string-owned-by-temporary-assigned-before-expiry-012345");
    auto tra_err = run_temp_ref_assign(false);
    ASSERT_TRUE(tra_err.is_err());
    EXPECT_EQ(tra_err.error(), 404);

    auto run_temp_ref_let = [](bool ok) -> loia::Expected<loia::String, int> {
        LOIA_TRY_LET(auto s, TempOwnedHeapStringRef("heap-string-owned-by-temporary-materialized-before-expiry-6789", ok).get_ref());
        return s;
    };
    auto trl_ok = run_temp_ref_let(true);
    ASSERT_TRUE(trl_ok.is_ok());
    EXPECT_EQ(trl_ok->view(), "heap-string-owned-by-temporary-materialized-before-expiry-6789");
    auto trl_err = run_temp_ref_let(false);
    ASSERT_TRUE(trl_err.is_err());
    EXPECT_EQ(trl_err.error(), 404);

    // Durable external target borrowed via TempRefBatch + LOIA_TRY_BORROW.
    NonCopyableTarget target{321};
    auto run_temp_ref_borrow = [&]() -> loia::Expected<int, int> {
        LOIA_TRY_BORROW(auto &ref, TempRefBatch(target).get());
        EXPECT_EQ(&ref, &target);
        return ref.val;
    };
    auto tr_res = run_temp_ref_borrow();
    ASSERT_TRUE(tr_res.is_ok());
    EXPECT_EQ(*tr_res, 321);

    // P2-2: Same-line named wrapper macros + caller local `_loia_try_res`.
    loia::Expected<loia::Box<int>, ErrA> box1(loia::make_box<int>(3));
    loia::Expected<loia::Box<int>, ErrA> box2(loia::make_box<int>(4));
    auto run_hygiene = [&]() -> loia::Expected<int, ErrA> {
        loia::Expected<int, ErrA> _loia_try_res(10);
        LOIA_TRY(_loia_try_res);
        int dst = 0;
        LOIA_TRY_ASSIGN(dst, _loia_try_res);
        TEST_SAME_LINE_TWO_TRY_LETS(x, y, ce_ok_int(20), ce_ok_int(30));
        TEST_SAME_LINE_TWO_BORROWS(b1, b2, box1, box2);
        return dst + x + y + *b1 + *b2;
    };
    auto h_res = run_hygiene();
    ASSERT_TRUE(h_res.is_ok());
    EXPECT_EQ(*h_res, 67);
}

TEST(EffectTest, BasicNestingOuterDelegationOverloadAndReentrancy) {
    EXPECT_FALSE(loia::has_handler<MulEffect>());
    EXPECT_FALSE(loia::try_perform<MulEffect>(7).has_value());
    EXPECT_EQ(loia::perform<MulEffect>(7), 7);

    // Function pointer handlers (simple + with const Outer<Tag> &).
    {
        loia::EffectScope<MulEffect> s1(&static_mul_handler);
        EXPECT_TRUE(loia::has_handler<MulEffect>());
        EXPECT_EQ(loia::perform<MulEffect>(5), 15);
        EXPECT_EQ(loia::try_perform<MulEffect>(5), loia::Optional<int>(15));

        {
            loia::EffectScope<MulEffect> s2(&static_mul_outer_handler);
            EXPECT_EQ(loia::perform<MulEffect>(5), 16);
        }
        EXPECT_EQ(loia::perform<MulEffect>(5), 15);
    }
    EXPECT_FALSE(loia::has_handler<MulEffect>());

    // P2-1: Overload-set functor verifying exact `const Outer<Tag> &` dispatch.
    struct OverloadHandler {
        int operator()(const int &x, const loia::Outer<MulEffect> &outer) const noexcept { return outer.perform(x) + 100; }

        int operator()(const int &x, loia::Outer<MulEffect> &&) const noexcept = delete;
    };

    OverloadHandler ov_h{};
    {
        loia::EffectScope<MulEffect> s1(&static_mul_handler);
        loia::EffectScope<MulEffect> s2(ov_h);
        EXPECT_EQ(loia::perform<MulEffect>(5), 115);
    }

    // Re-entrancy + nested scope installed inside handler (verifies two-pointer installed/dispatch state).
    auto outer_h = [](const int &x, const loia::Outer<MulEffect> &outer) noexcept -> int {
        EXPECT_FALSE(outer.has_handler());
        EXPECT_FALSE(loia::has_handler<MulEffect>());
        return x * 10;
    };
    auto inner_reentrant_h = [](const int &x, const loia::Outer<MulEffect> &outer) noexcept -> int {
        EXPECT_TRUE(outer.has_handler());
        const int via_perform = loia::perform<MulEffect>(x);
        const int via_outer = outer.perform(x);
        EXPECT_EQ(via_perform, via_outer);

        // Installing a nested scope inside a handler: its Outer delegates to outer_h (skipping inner_reentrant_h),
        // and outer.perform still invokes outer_h while preserving exact LIFO state on exit.
        auto temp_h = [](const int &v, const loia::Outer<MulEffect> &nested_outer) noexcept { return nested_outer.perform(v) + 1000; };
        loia::EffectScope<MulEffect> nested(temp_h);
        EXPECT_EQ(loia::perform<MulEffect>(x), x * 10 + 1000);
        EXPECT_EQ(outer.perform(x), x * 10);
        return via_perform + 2;
    };

    {
        loia::EffectScope<MulEffect> s1(outer_h);
        loia::EffectScope<MulEffect> s2(inner_reentrant_h);
        EXPECT_EQ(loia::perform<MulEffect>(4), 42);
    }
    EXPECT_FALSE(loia::has_handler<MulEffect>());
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().installed, nullptr);
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().dispatch, nullptr);
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().frames, nullptr);

    // Regression 1: inner handler installs a third scope, then calls outer.perform(); outer handler
    // closes the third scope in valid LIFO order. Returning from outer.perform() must NEVER restore
    // a dangling pointer to the destroyed third scope.
    {
        loia::Optional<loia::EffectScope<MulEffect>> third_scope;
        auto third_h = [](const int &v) noexcept { return v + 9999; };
        auto closing_outer_h = [&](const int &v) noexcept -> int {
            EXPECT_FALSE(loia::has_handler<MulEffect>());
            if (third_scope.has_value()) {
                third_scope.reset();
            }
            return v * 10;
        };
        auto installing_inner_h = [&](const int &v, const loia::Outer<MulEffect> &outer) noexcept -> int {
            third_scope.emplace(third_h);
            EXPECT_EQ(loia::perform<MulEffect>(v), v + 9999);
            const int from_outer = outer.perform(v);
            EXPECT_FALSE(third_scope.has_value());
            // Third scope is destroyed; active handler must now resolve to closing_outer_h.
            EXPECT_EQ(loia::perform<MulEffect>(v), v * 10);
            return from_outer + 3;
        };

        loia::EffectScope<MulEffect> s1(closing_outer_h);
        loia::EffectScope<MulEffect> s2(installing_inner_h);
        EXPECT_EQ(loia::perform<MulEffect>(4), 43);
        EXPECT_EQ(loia::perform<MulEffect>(5), 53);
    }
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().installed, nullptr);
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().dispatch, nullptr);
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().frames, nullptr);

    // Regression 2: handler installs a new scope that survives its own return; the surviving scope
    // must remain active after the handler returns, and closing it must expose the base handler again.
    {
        loia::Optional<loia::EffectScope<MulEffect>> surviving_scope;
        bool installed_once = false;
        auto surviving_h = [](const int &v) noexcept { return v + 500; };
        auto base_h = [&](const int &v) noexcept -> int {
            if (!installed_once) {
                installed_once = true;
                surviving_scope.emplace(surviving_h);
            }
            return v * 2;
        };

        loia::EffectScope<MulEffect> base(base_h);
        EXPECT_EQ(loia::perform<MulEffect>(7), 14);
        ASSERT_TRUE(surviving_scope.has_value());
        EXPECT_EQ(loia::perform<MulEffect>(7), 507);
        surviving_scope.reset();
        EXPECT_EQ(loia::perform<MulEffect>(7), 14);
    }
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().installed, nullptr);
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().dispatch, nullptr);
    EXPECT_EQ(loia::EffectSlot<MulEffect>::state().frames, nullptr);
}

TEST(EffectTest, VoidRequestReplyPtrReplyAndWithEffect) {
    // Void Reply notification effect returns Optional<void>.
    EXPECT_FALSE(loia::try_perform<VoidNotifyEffect>(1).has_value());
    loia::Vec<int> log;
    auto res = loia::with_effect<VoidNotifyEffect>([&](const int &v) noexcept { log.push_back(v); },
                                                   [&]() {
                                                       EXPECT_TRUE(loia::try_perform<VoidNotifyEffect>(10).has_value());
                                                       loia::perform<VoidNotifyEffect>(20);
                                                       return 99;
                                                   });
    EXPECT_EQ(res, 99);
    ASSERT_EQ(log.size(), 2u);
    EXPECT_EQ(log[0], 10);
    EXPECT_EQ(log[1], 20);
    EXPECT_FALSE(loia::has_handler<VoidNotifyEffect>());

    // Zero-arg Request effects (non-void and void Reply).
    EXPECT_EQ(loia::perform<ZeroArgEffect>(), -1);
    EXPECT_FALSE(loia::try_perform<ZeroArgVoidEffect>().has_value());
    int calls = 0;
    loia::with_effect<ZeroArgVoidEffect>([&]() noexcept { ++calls; },
                                         [&]() {
                                             EXPECT_TRUE(loia::try_perform<ZeroArgVoidEffect>().has_value());
                                             loia::perform<ZeroArgVoidEffect>();
                                         });
    EXPECT_EQ(calls, 2);

    auto z_res = loia::with_effect<ZeroArgEffect>([]() noexcept { return 123; }, []() { return loia::perform<ZeroArgEffect>(); });
    EXPECT_EQ(z_res, 123);

    // Pointer Reply (explicit borrow via T* instead of T&).
    int storage = 50;
    EXPECT_FALSE(loia::try_perform<PtrReplyEffect>().has_value());
    auto ptr_h = [&]() noexcept -> int * { return &storage; };
    {
        loia::EffectScope<PtrReplyEffect> scope(ptr_h);
        loia::Optional<int *> got = loia::try_perform<PtrReplyEffect>();
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(*got, &storage);
        **got = 88;
    }
    EXPECT_EQ(storage, 88);

    // No-policy effect works with try_perform.
    EXPECT_FALSE(loia::try_perform<NoPolicyEffect>(3).has_value());
    auto np_h = [](const int &x) noexcept { return x + 7; };
    {
        loia::EffectScope<NoPolicyEffect> scope(np_h);
        EXPECT_EQ(loia::try_perform<NoPolicyEffect>(3), loia::Optional<int>(10));
    }
}

TEST(EffectTest, CustomSlotAndThreadIsolation) {
    auto h = [](const int &x) noexcept { return x * 5; };
    {
        loia::EffectScope<CustomSlotEffect> scope(h);
        EXPECT_NE(external_effect_slot().installed, nullptr);
        EXPECT_NE(external_effect_slot().dispatch, nullptr);
        EXPECT_EQ(loia::perform<CustomSlotEffect>(6), 30);

        bool child_saw_parent = true;
        int child_val = 0;
        loia::Thread worker([&]() noexcept {
            child_saw_parent = loia::has_handler<CustomSlotEffect>();
            auto ch = [](const int &x) noexcept { return x + 1; };
            loia::EffectScope<CustomSlotEffect> child_scope(ch);
            child_val = loia::perform<CustomSlotEffect>(6);
        });
        worker.join();
        EXPECT_FALSE(child_saw_parent);
        EXPECT_EQ(child_val, 7);
        EXPECT_EQ(loia::perform<CustomSlotEffect>(6), 30);
    }
    EXPECT_EQ(external_effect_slot().installed, nullptr);
    EXPECT_EQ(external_effect_slot().dispatch, nullptr);
    EXPECT_EQ(external_effect_slot().frames, nullptr);
}

TEST(DiagTest, FirstFailureWinsLazyAmendNestedIsolateAndPropagate) {
    struct RichDiag {
        int code = 0;
        loia::String detail{};
    };

    EXPECT_FALSE(loia::has_diag_scope<RichDiag>());
    EXPECT_FALSE(loia::has_diag<RichDiag>());
    EXPECT_FALSE(loia::emit_diag(RichDiag{1, loia::String("dropped")}));

    int lazy_calls = 0;
    EXPECT_FALSE(loia::emit_diag_lazy<RichDiag>([&]() {
        ++lazy_calls;
        return RichDiag{1, loia::String("never")};
    }));
    EXPECT_EQ(lazy_calls, 0);

    {
        loia::DiagScope<RichDiag> outer;
        EXPECT_TRUE(loia::has_diag_scope<RichDiag>());
        EXPECT_FALSE(outer.has_value());
        EXPECT_FALSE(outer.has_outer());

        // First-failure-wins + lazy build runs once.
        EXPECT_TRUE(loia::emit_diag_lazy<RichDiag>([&]() {
            ++lazy_calls;
            return RichDiag{10, loia::String("root")};
        }));
        EXPECT_EQ(lazy_calls, 1);
        ASSERT_TRUE(outer.has_value());
        EXPECT_EQ(outer.value().code, 10);
        EXPECT_EQ(outer.value().detail.view(), "root");

        // Subsequent emits (eager and lazy) do NOT overwrite root cause.
        EXPECT_FALSE(loia::emit_diag(RichDiag{20, loia::String("secondary")}));
        EXPECT_FALSE(loia::emit_diag_lazy<RichDiag>([&]() {
            ++lazy_calls;
            return RichDiag{30, loia::String("never2")};
        }));
        EXPECT_EQ(lazy_calls, 1);
        EXPECT_EQ(outer.value().code, 10);

        // amend_diag enriches in place.
        EXPECT_TRUE(loia::amend_diag<RichDiag>([](RichDiag &d) { d.detail.append(":frame1"); }));
        EXPECT_EQ(outer.value().detail.view(), "root:frame1");

        // replace_diag explicitly overwrites.
        EXPECT_TRUE(loia::replace_diag(RichDiag{40, loia::String("replaced")}));
        EXPECT_EQ(outer.value().code, 40);
        EXPECT_EQ(outer.value().detail.view(), "replaced");

        // Clear outer to test nested isolation and propagation.
        outer.clear();
        EXPECT_FALSE(outer.has_value());

        // Recovered inner attempt does not leak into outer.
        {
            loia::DiagScope<RichDiag> inner;
            EXPECT_TRUE(inner.has_outer());
            EXPECT_TRUE(loia::emplace_diag<RichDiag>(50, loia::String("speculative")));
            EXPECT_TRUE(inner.has_value());
        }
        EXPECT_FALSE(outer.has_value());

        // Unrecovered inner attempt propagates cleanly into empty outer.
        {
            loia::DiagScope<RichDiag> inner;
            EXPECT_TRUE(loia::emplace_diag<RichDiag>(60, loia::String("propagated")));
            EXPECT_TRUE(inner.propagate());
            EXPECT_FALSE(inner.has_value());
        }
        ASSERT_TRUE(outer.has_value());
        EXPECT_EQ(outer.value().code, 60);
        EXPECT_EQ(outer.value().detail.view(), "propagated");

        // Propagate into already-occupied outer respects first-failure-wins.
        {
            loia::DiagScope<RichDiag> inner;
            EXPECT_TRUE(loia::emplace_diag<RichDiag>(70, loia::String("later")));
            EXPECT_FALSE(inner.propagate());
            EXPECT_TRUE(inner.has_value());
        }
        EXPECT_EQ(outer.value().code, 60);
    }
    EXPECT_FALSE(loia::has_diag_scope<RichDiag>());
}

TEST(DiagTest, LazyStaleScopeReentrancySnapshotCtorDtorAndSelfAlias) {
    // P1-5 (round 1): emit_diag_lazy callback destroys the active DiagScope before returning.
    {
        loia::Optional<loia::DiagScope<int>> opt_scope(loia::in_place);
        EXPECT_TRUE(loia::has_diag_scope<int>());
        const bool captured = loia::emit_diag_lazy<int>([&]() noexcept {
            opt_scope.reset();
            return 42;
        });
        EXPECT_FALSE(captured);
        EXPECT_FALSE(loia::has_diag_scope<int>());
    }

    // P1-6 (round 1): Re-entrant payload constructor attempting same-slot emit/replace/amend is rejected cleanly.
    struct ReentrantFlags {
        bool nested_emit_ok = true;
        bool nested_replace_ok = true;
        bool nested_amend_ok = true;
    };

    struct ReentrantDiag {
        int code = 0;

        explicit ReentrantDiag(int c, ReentrantFlags *flags) noexcept : code(c) {
            if (flags != nullptr) {
                flags->nested_emit_ok = loia::emplace_diag<ReentrantDiag>(999, nullptr);
                flags->nested_replace_ok = loia::replace_diag(ReentrantDiag(888, nullptr));
                flags->nested_amend_ok = loia::amend_diag<ReentrantDiag>([](ReentrantDiag &d) noexcept { d.code = -1; });
            }
        }
    };

    {
        ReentrantFlags flags{};
        loia::DiagScope<ReentrantDiag> scope;
        EXPECT_TRUE(loia::emplace_diag<ReentrantDiag>(77, &flags));
        EXPECT_FALSE(flags.nested_emit_ok);
        EXPECT_FALSE(flags.nested_replace_ok);
        EXPECT_FALSE(flags.nested_amend_ok);
        ASSERT_TRUE(scope.has_value());
        EXPECT_EQ(scope.value().code, 77);
    }

    // P1-4 (round 2): snapshot() guards slot_ copy with busy_ so re-entrant clear()/take() inside copy ctor fail safely.
    struct ReentrantCopyDiag {
        int code = 0;
        loia::DiagScope<ReentrantCopyDiag> *owner = nullptr;
        bool *take_was_empty = nullptr;

        ReentrantCopyDiag(int c, loia::DiagScope<ReentrantCopyDiag> *s, bool *t) noexcept : code(c), owner(s), take_was_empty(t) {}

        ReentrantCopyDiag(const ReentrantCopyDiag &o) noexcept : code(o.code), owner(nullptr), take_was_empty(nullptr) {
            if (o.owner != nullptr) {
                o.owner->clear();
                auto taken = o.owner->take();
                if (o.take_was_empty != nullptr) {
                    *o.take_was_empty = !taken.has_value();
                }
            }
        }

        ReentrantCopyDiag(ReentrantCopyDiag &&) noexcept = default;
        ReentrantCopyDiag &operator=(const ReentrantCopyDiag &) noexcept = default;
        ReentrantCopyDiag &operator=(ReentrantCopyDiag &&) noexcept = default;
    };

    {
        bool take_was_empty = false;
        loia::DiagScope<ReentrantCopyDiag> scope;
        EXPECT_TRUE(loia::emplace_diag<ReentrantCopyDiag>(55, &scope, &take_was_empty));
        auto snap = scope.snapshot();
        ASSERT_TRUE(snap.has_value());
        EXPECT_EQ(snap->code, 55);
        EXPECT_TRUE(take_was_empty);
        ASSERT_TRUE(scope.has_value());
        EXPECT_EQ(scope.value().code, 55);
    }

    // P1-5 (round 2): DiagScope(Optional<T>) constructs slot_ before reading prev_ so move ctor closing an outer scope is safe.
    struct CloseOuterOnMoveDiag {
        int code = 0;
        loia::Optional<loia::DiagScope<CloseOuterOnMoveDiag>> *outer_to_close = nullptr;

        explicit CloseOuterOnMoveDiag(int c, loia::Optional<loia::DiagScope<CloseOuterOnMoveDiag>> *o = nullptr) noexcept
            : code(c), outer_to_close(o) {}

        CloseOuterOnMoveDiag(CloseOuterOnMoveDiag &&o) noexcept : code(o.code), outer_to_close(nullptr) {
            if (o.outer_to_close != nullptr) {
                o.outer_to_close->reset();
                o.outer_to_close = nullptr;
            }
        }

        CloseOuterOnMoveDiag &operator=(CloseOuterOnMoveDiag &&) noexcept = default;
    };

    {
        loia::Optional<loia::DiagScope<CloseOuterOnMoveDiag>> outer(loia::in_place);
        EXPECT_TRUE(loia::has_diag_scope<CloseOuterOnMoveDiag>());
        loia::Optional<CloseOuterOnMoveDiag> initial(loia::in_place, 88, &outer);
        {
            loia::DiagScope<CloseOuterOnMoveDiag> inner(loia::move(initial));
            EXPECT_FALSE(outer.has_value());
            EXPECT_FALSE(inner.has_outer());
            ASSERT_TRUE(inner.has_value());
            EXPECT_EQ(inner.value().code, 88);
        }
        EXPECT_FALSE(loia::has_diag_scope<CloseOuterOnMoveDiag>());
    }

    // P1-6 (round 2): ~DiagScope() runs slot_.reset() under busy_ so payload dtor calling scope->clear() never double-destroys.
    struct ReentrantDtorDiag {
        loia::DiagScope<ReentrantDtorDiag> *owner = nullptr;
        int *dtor_count = nullptr;

        ReentrantDtorDiag(loia::DiagScope<ReentrantDtorDiag> *s, int *cnt) noexcept : owner(s), dtor_count(cnt) {}

        ReentrantDtorDiag(ReentrantDtorDiag &&o) noexcept
            : owner(loia::exchange(o.owner, nullptr)), dtor_count(loia::exchange(o.dtor_count, nullptr)) {}

        ReentrantDtorDiag &operator=(ReentrantDtorDiag &&) noexcept = default;

        ~ReentrantDtorDiag() noexcept {
            if (dtor_count != nullptr) {
                ++(*dtor_count);
                if (owner != nullptr) {
                    owner->clear();
                }
            }
        }
    };

    {
        int dtor_count = 0;
        {
            loia::DiagScope<ReentrantDtorDiag> scope;
            EXPECT_TRUE(loia::emplace_diag<ReentrantDtorDiag>(&scope, &dtor_count));
        }
        EXPECT_EQ(dtor_count, 1);
    }

    // P1-7 (round 1): Self-aliasing replace_diag with heap-backed loia::String (>32 bytes, ASan verified).
    {
        loia::DiagScope<loia::String> scope;
        EXPECT_TRUE(loia::emit_diag(loia::String("heap-backed-string-exceeding-sso-capacity-for-asan-self-alias-check")));
        EXPECT_TRUE(loia::replace_diag(scope.value()));
        EXPECT_EQ(scope.value().view(), "heap-backed-string-exceeding-sso-capacity-for-asan-self-alias-check");
        EXPECT_TRUE(scope.replace(scope.value().view().slice(5, 25)));
        EXPECT_EQ(scope.value().view(), "backed-string-exceed");
    }

    struct HeapDiag {
        loia::String msg{};

        explicit HeapDiag(loia::StrView sv) : msg(sv) {}
    };

    {
        loia::DiagScope<HeapDiag> scope;
        EXPECT_TRUE(loia::emplace_diag<HeapDiag>("another-heap-backed-diagnostic-payload-exceeding-sso-limit-0123456789"));
        EXPECT_TRUE(loia::replace_diag(scope.value()));
        EXPECT_EQ(scope.value().msg.view(), "another-heap-backed-diagnostic-payload-exceeding-sso-limit-0123456789");
        EXPECT_TRUE(scope.replace(scope.value().msg.view().slice(8, 28)));
        EXPECT_EQ(scope.value().msg.view(), "heap-backed-diagnost");
    }
}

TEST(DiagTest, AsyncTakeAdoptSnapshotCustomSlotAndWarnings) {
    struct AsyncDiag {
        int id = 0;
        loia::String msg{};
    };

    loia::Optional<AsyncDiag> transferred;
    loia::Thread worker([&]() noexcept {
        loia::DiagScope<AsyncDiag> worker_scope;
        loia::ignore = loia::emplace_diag<AsyncDiag>(7, loia::String("from-worker"));
        auto snap = worker_scope.snapshot();
        EXPECT_TRUE(snap.has_value());
        EXPECT_EQ(snap->id, 7);
        transferred = worker_scope.take();
        EXPECT_FALSE(worker_scope.has_value());
    });
    worker.join();

    ASSERT_TRUE(transferred.has_value());
    {
        loia::DiagScope<AsyncDiag> resumed(loia::move(transferred));
        ASSERT_TRUE(resumed.has_value());
        EXPECT_EQ(resumed.value().id, 7);
        EXPECT_EQ(resumed.value().msg.view(), "from-worker");

        // adopt on occupied scope returns false (first-failure-wins).
        EXPECT_FALSE(resumed.adopt(AsyncDiag{8, loia::String("ignored")}));
        EXPECT_EQ(resumed.value().id, 7);
    }

    // Custom DiagSlot specialization.
    {
        loia::DiagScope<CustomSlotDiag> cs;
        EXPECT_NE(external_diag_slot(), nullptr);
        EXPECT_TRUE(loia::emplace_diag<CustomSlotDiag>(314));
        EXPECT_EQ(cs.value().code, 314);
    }
    EXPECT_EQ(external_diag_slot(), nullptr);

    // Optional warning stream built on effect.h.
    struct WarnMsg {
        int code = 0;
    };

    int lazy_warn_builds = 0;
    loia::emit_warning(WarnMsg{1});
    loia::emit_warning_lazy<WarnMsg>([&]() noexcept {
        ++lazy_warn_builds;
        return WarnMsg{2};
    });
    EXPECT_EQ(lazy_warn_builds, 0);

    loia::Vec<int> warnings;
    loia::with_effect<loia::DiagWarning<WarnMsg>>([&](const WarnMsg &w) noexcept { warnings.push_back(w.code); },
                                                  [&]() {
                                                      loia::emit_warning(WarnMsg{10});
                                                      loia::emit_warning_lazy<WarnMsg>([&]() noexcept {
                                                          ++lazy_warn_builds;
                                                          return WarnMsg{20};
                                                      });
                                                  });
    EXPECT_EQ(lazy_warn_builds, 1);
    ASSERT_EQ(warnings.size(), 2u);
    EXPECT_EQ(warnings[0], 10);
    EXPECT_EQ(warnings[1], 20);
}

TEST(PanicDeathTest, WritesMessageToStderrAndTraps) {
    EXPECT_DEATH(loia::panic("fatal invariant violation"), "loia panic: fatal invariant violation");
    loia::String long_msg = loia::String::repeated('Z', 600);
    EXPECT_DEATH(loia::panic(long_msg.view()), "loia panic: ZZZZ");
}

TEST(ScopeInvariantDeathTest, OutOfOrderAndActiveDispatchDestructionPanic) {
    // Out-of-order EffectScope destruction panics in debug and release.
    EXPECT_DEATH(
        {
            loia::Optional<loia::EffectScope<MulEffect>> s1(loia::in_place, &static_mul_handler);
            loia::Optional<loia::EffectScope<MulEffect>> s2(loia::in_place, &static_mul_handler);
            s1.reset();
        },
        "EffectScope destroyed out of LIFO order");

    // Destroying an EffectScope while it is actively dispatching panics in debug and release.
    EXPECT_DEATH(
        {
            loia::Optional<loia::EffectScope<MulEffect>> s1;
            auto self_destroy_h = [&](const int &x) noexcept -> int {
                s1.reset();
                return x;
            };
            s1.emplace(self_destroy_h);
            loia::ignore = loia::perform<MulEffect>(1);
        },
        "EffectScope destroyed while dispatching");

    // P1-1 (round 2): Destroying an OUTER EffectScope from an INNER handler while dispatching panics!
    EXPECT_DEATH(
        {
            loia::Optional<loia::EffectScope<MulEffect>> outer_scope(loia::in_place, &static_mul_handler);
            auto destroy_outer_h = [&](const int &x) noexcept -> int {
                outer_scope.reset();
                return x;
            };
            loia::EffectScope<MulEffect> inner_scope(destroy_outer_h);
            loia::ignore = loia::perform<MulEffect>(1);
        },
        "EffectScope destroyed out of LIFO order");

    // Out-of-order DiagScope destruction panics in debug and release.
    EXPECT_DEATH(
        {
            loia::Optional<loia::DiagScope<int>> d1(loia::in_place);
            loia::Optional<loia::DiagScope<int>> d2(loia::in_place);
            d1.reset();
        },
        "DiagScope destroyed out of LIFO order");
}

namespace reflect_link_test {

struct SharedCrossTuEffect {
    using Request = int;
    using Reply = int;

    static int default_handle(const int &x) noexcept { return x; }
};

struct SharedCrossTuDiag {
    int code = 0;
};

int tu2_perform_shared_effect(int x) noexcept;
bool tu2_emit_shared_diag(int code) noexcept;

} // namespace reflect_link_test

TEST(CrossTuTlsSlotTest, EffectAndDiagSlotsMergeAcrossTranslationUnits) {
    EXPECT_EQ(reflect_link_test::tu2_perform_shared_effect(7), 7);
    EXPECT_FALSE(reflect_link_test::tu2_emit_shared_diag(1));

    const int eff_res = loia::with_effect<reflect_link_test::SharedCrossTuEffect>(
        [](const int &x) noexcept { return x * 11; }, []() noexcept { return reflect_link_test::tu2_perform_shared_effect(7); });
    EXPECT_EQ(eff_res, 77);

    loia::DiagScope<reflect_link_test::SharedCrossTuDiag> diag;
    EXPECT_TRUE(reflect_link_test::tu2_emit_shared_diag(404));
    EXPECT_FALSE(reflect_link_test::tu2_emit_shared_diag(500));
    ASSERT_TRUE(diag.has_value());
    EXPECT_EQ(diag.value().code, 404);
}
