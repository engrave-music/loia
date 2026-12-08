#include "loia/dyn.h"

#include <gtest/gtest.h>

#include "loia/expected.h"
#include "loia/string.h"
#include "loia/unique_fn.h"
#include "loia/vec.h"

namespace {

using namespace loia::types;

struct CounterTrait {
    struct VTable {
        i32 (*get)(const void *) noexcept;
        void (*add)(void *, i32) noexcept;

        template <class T>
            requires requires(const T &c, T &m, i32 delta) {
                { c.get() } noexcept -> loia::SameAs<i32>;
                { m.add(delta) } noexcept -> loia::SameAs<void>;
            }
        static consteval VTable make() noexcept {
            return {
                [](const void *p) noexcept -> i32 { return static_cast<const T *>(p)->get(); },
                [](void *p, i32 delta) noexcept { static_cast<T *>(p)->add(delta); },
            };
        }
    };

    struct Interface {
        i32 get(this const auto &self) noexcept { return self.vtable()->get(self.data()); }

        void add(this loia::DynMutable auto &&self, i32 delta) noexcept { self.vtable()->add(self.data(), delta); }
    };
};

struct ResettableCounterTrait {
    struct VTable : CounterTrait::VTable {
        void (*reset_count)(void *) noexcept;

        template <class T>
            requires requires(const T &c, T &m, i32 delta) {
                { CounterTrait::VTable::template make<T>() } -> loia::SameAs<CounterTrait::VTable>;
                { m.reset_count() } noexcept -> loia::SameAs<void>;
            }
        static consteval VTable make() noexcept {
            return {
                CounterTrait::VTable::template make<T>(),
                [](void *p) noexcept { static_cast<T *>(p)->reset_count(); },
            };
        }
    };

    struct Interface : CounterTrait::Interface {
        void reset_count(this loia::DynMutable auto &&self) noexcept { self.vtable()->reset_count(self.data()); }
    };
};

struct SimpleCounter {
    i32 value = 0;
    int *dtor_count = nullptr;

    SimpleCounter(i32 v, int *dtors = nullptr) noexcept : value(v), dtor_count(dtors) {}

    ~SimpleCounter() noexcept {
        if (dtor_count) ++(*dtor_count);
    }

    i32 get() const noexcept { return value; }

    void add(i32 delta) noexcept { value += delta; }

    void reset_count() noexcept { value = 0; }
};

struct ImmovableCounter {
    i32 value = 0;
    int *dtor_count = nullptr;

    ImmovableCounter(i32 v, int *dtors = nullptr) noexcept : value(v), dtor_count(dtors) {}

    ImmovableCounter(const ImmovableCounter &) = delete;
    ImmovableCounter(ImmovableCounter &&) = delete;

    ~ImmovableCounter() noexcept {
        if (dtor_count) ++(*dtor_count);
    }

    i32 get() const noexcept { return value; }

    void add(i32 delta) noexcept { value += delta * 2; }
};

struct ThrowingDtorCounter {
    i32 value = 0;

    ~ThrowingDtorCounter() noexcept(false) {}

    i32 get() const noexcept { return value; }

    void add(i32 delta) noexcept { value += delta; }
};

#if defined(__cpp_exceptions)
struct ThrowingCtorCounter {
    i32 value = 0;

    explicit ThrowingCtorCounter(bool should_throw) {
        if (should_throw) throw 42;
    }

    i32 get() const noexcept { return value; }

    void add(i32 delta) noexcept { value += delta; }
};
#endif

struct NotACounter {
    i32 x = 0;
};

struct BadTraitNonEmptyInterface {
    struct VTable {
        template <class T>
        static consteval VTable make() noexcept {
            return {};
        }
    };

    struct Interface {
        int payload = 0;
    };
};

struct BadTraitThrowingInterface {
    struct VTable {
        template <class T>
        static consteval VTable make() noexcept {
            return {};
        }
    };

    struct Interface {
        Interface() noexcept(false) {}
    };
};

struct BadTraitNonTrivialCopyInterface {
    struct VTable {
        template <class T>
        static consteval VTable make() noexcept {
            return {};
        }
    };

    struct Interface {
        Interface() = default;

        Interface(const Interface &) noexcept {}
    };
};

struct PrivateSubCounterTrait {
    struct VTable : private CounterTrait::VTable {
        template <class T>
        static consteval VTable make() noexcept {
            return {};
        }
    };

    struct Interface {};
};

// Layout, triviality, relocatability, and concept contracts.
static_assert(loia::DynTrait<CounterTrait>);
static_assert(loia::DynTrait<ResettableCounterTrait>);
static_assert(!loia::DynTrait<BadTraitNonEmptyInterface>);
static_assert(!loia::DynTrait<BadTraitThrowingInterface>);
static_assert(!loia::DynTrait<BadTraitNonTrivialCopyInterface>);
static_assert(!loia::DynTrait<loia::Dyn<CounterTrait>>);
static_assert(!loia::DynTrait<const CounterTrait>);

static_assert(loia::DynImpl<SimpleCounter, CounterTrait>);
static_assert(loia::DynImpl<SimpleCounter, ResettableCounterTrait>);
static_assert(loia::DynImpl<ImmovableCounter, CounterTrait>);
static_assert(!loia::DynImpl<ImmovableCounter, ResettableCounterTrait>);
static_assert(!loia::DynImpl<NotACounter, CounterTrait>);
static_assert(!loia::DynImpl<const SimpleCounter, CounterTrait>);
static_assert(!loia::DynImpl<loia::DynRef<CounterTrait>, CounterTrait>);
static_assert(!loia::DynImpl<loia::Box<loia::Dyn<CounterTrait>>, CounterTrait>);

static_assert(sizeof(loia::DynRef<CounterTrait>) == 2 * sizeof(void *));
static_assert(sizeof(loia::DynRef<const CounterTrait>) == 2 * sizeof(void *));
static_assert(sizeof(loia::Optional<loia::DynRef<CounterTrait>>) == 2 * sizeof(void *));
static_assert(sizeof(loia::Optional<loia::DynRef<const CounterTrait>>) == 2 * sizeof(void *));
static_assert(sizeof(loia::Box<loia::Dyn<CounterTrait>>) == 2 * sizeof(void *));
static_assert(sizeof(loia::Optional<loia::Box<loia::Dyn<CounterTrait>>>) == 2 * sizeof(void *));

static_assert(loia::is_trivially_copyable_v<loia::DynRef<CounterTrait>>);
static_assert(loia::is_trivially_copyable_v<loia::DynRef<const CounterTrait>>);
static_assert(loia::is_trivially_copyable_v<loia::Optional<loia::DynRef<CounterTrait>>>);
static_assert(loia::TriviallyRelocatable<loia::Box<loia::Dyn<CounterTrait>>>);
static_assert(loia::TriviallyRelocatable<loia::Optional<loia::Box<loia::Dyn<CounterTrait>>>>);

// Const-safety and rvalue-borrow prevention.
template <class T>
concept CanCallAdd = requires(T &&x) { loia::forward<T>(x).add(1); };

template <class T>
concept CanCallGet = requires(T &&x) { loia::forward<T>(x).get(); };

template <class T>
concept CanArrowAdd = requires(T &&x) { loia::forward<T>(x)->add(1); };

template <class T>
concept CanArrowGet = requires(T &&x) { loia::forward<T>(x)->get(); };

static_assert(CanCallGet<loia::DynRef<CounterTrait> &>);
static_assert(CanCallAdd<loia::DynRef<CounterTrait> &>);
static_assert(CanCallGet<loia::DynRef<const CounterTrait> &>);
static_assert(!CanCallAdd<loia::DynRef<const CounterTrait> &>);
static_assert(CanArrowGet<loia::Box<loia::Dyn<CounterTrait>> &>);
static_assert(CanArrowAdd<loia::Box<loia::Dyn<CounterTrait>> &>);
static_assert(CanArrowGet<const loia::Box<loia::Dyn<CounterTrait>> &>);
static_assert(!CanArrowAdd<const loia::Box<loia::Dyn<CounterTrait>> &>);

static_assert(!loia::is_constructible_v<loia::DynRef<const CounterTrait>, SimpleCounter &&>);
static_assert(!loia::is_constructible_v<loia::DynRef<CounterTrait>, const SimpleCounter &>);
static_assert(!loia::is_constructible_v<loia::DynRef<CounterTrait>, loia::DynRef<const CounterTrait>>);
static_assert(loia::is_convertible_v<loia::DynRef<CounterTrait>, loia::DynRef<const CounterTrait>>);
static_assert(loia::is_convertible_v<loia::DynRef<ResettableCounterTrait>, loia::DynRef<CounterTrait>>);
static_assert(loia::is_convertible_v<loia::DynRef<ResettableCounterTrait>, loia::DynRef<const CounterTrait>>);
static_assert(!loia::is_convertible_v<loia::DynRef<PrivateSubCounterTrait>, loia::DynRef<CounterTrait>>);
static_assert(!loia::is_constructible_v<loia::DynRef<CounterTrait>, loia::DynRef<const ResettableCounterTrait>>);
static_assert(!loia::is_constructible_v<loia::Box<loia::Dyn<CounterTrait>>, loia::Box<ThrowingDtorCounter> &&>);
static_assert(!loia::is_constructible_v<loia::Box<loia::Dyn<CounterTrait>>, loia::Box<const SimpleCounter> &&>);

// Rvalue Optional<Box<Dyn<Trait>>>::operator->() is deleted to prevent dangling DynRef borrows.
template <class T>
concept CanOptArrowAsRef = requires(T &&x) { loia::forward<T>(x)->as_ref(); };

static_assert(CanOptArrowAsRef<loia::Optional<loia::Box<loia::Dyn<CounterTrait>>> &>);
static_assert(CanOptArrowAsRef<const loia::Optional<loia::Box<loia::Dyn<CounterTrait>>> &>);
static_assert(!CanOptArrowAsRef<loia::Optional<loia::Box<loia::Dyn<CounterTrait>>> &&>);
static_assert(!CanOptArrowAsRef<const loia::Optional<loia::Box<loia::Dyn<CounterTrait>>> &&>);

// UniqueFn call-once and configurable SBO static checks.
static_assert(sizeof(loia::UniqueFn<void()>) == 32);
static_assert(sizeof(loia::UniqueFn<void() &&>) == 32);
static_assert(sizeof(loia::UniqueFn<void() && noexcept, 32>) == 40);
static_assert(sizeof(loia::UniqueFn<void() && noexcept, 48>) == 56);

template <class Fn>
concept CanInvokeLvalue = requires(Fn &f) { f(); };

template <class Fn>
concept CanInvokeRvalue = requires(Fn &&f) { loia::move(f)(); };

static_assert(!CanInvokeLvalue<loia::UniqueFn<void() &&>>);
static_assert(CanInvokeRvalue<loia::UniqueFn<void() &&>>);
static_assert(!CanInvokeLvalue<loia::UniqueFn<void() && noexcept, 32>>);
static_assert(CanInvokeRvalue<loia::UniqueFn<void() && noexcept, 32>>);

template <class Sig>
concept ValidUniqueFnSig = requires { sizeof(loia::UniqueFn<Sig>); };

static_assert(ValidUniqueFnSig<int &()>);
static_assert(ValidUniqueFnSig<const int &() const>);
static_assert(ValidUniqueFnSig<int() &&>);
static_assert(ValidUniqueFnSig<void() && noexcept>);
static_assert(!ValidUniqueFnSig<const int &() &&>);
static_assert(!ValidUniqueFnSig < int &() && noexcept >);

TEST(DynTest, RefConstAndSupertraitUpcast) {
    SimpleCounter c(10);
    loia::DynRef<ResettableCounterTrait> sub_ref(c);
    EXPECT_EQ(sub_ref.get(), 10);
    sub_ref.add(5);
    EXPECT_EQ(sub_ref.get(), 15);

    loia::DynRef<CounterTrait> base_ref = sub_ref;
    base_ref.add(7);
    EXPECT_EQ(c.value, 22);

    loia::DynRef<const CounterTrait> const_base_ref = sub_ref;
    EXPECT_EQ(const_base_ref.get(), 22);

    sub_ref.reset_count();
    EXPECT_EQ(const_base_ref.get(), 0);
}

TEST(DynTest, OptionalDynRefNicheAndMonadics) {
    loia::Optional<loia::DynRef<CounterTrait>> empty;
    EXPECT_FALSE(empty.has_value());
    EXPECT_EQ(empty.transform([](loia::DynRef<CounterTrait> r) { return r.get(); }), loia::nullopt);

    SimpleCounter c(4);
    empty = c;
    ASSERT_TRUE(empty.has_value());
    empty->add(6);
    EXPECT_EQ(empty->get(), 10);

    loia::Optional<loia::DynRef<const CounterTrait>> const_opt = empty;
    ASSERT_TRUE(const_opt.has_value());
    EXPECT_EQ(const_opt->get(), 10);

    auto taken = empty.take();
    EXPECT_FALSE(empty.has_value());
    ASSERT_TRUE(taken.has_value());
    EXPECT_EQ(taken->get(), 10);
}

TEST(DynTest, BoxDynMakeAdoptImmovableAndDeepConst) {
    int dtors = 0;
    {
        auto b1 = loia::make_box<loia::Dyn<CounterTrait>, ImmovableCounter>(3, &dtors);
        EXPECT_EQ(b1->get(), 3);
        b1->add(4); // ImmovableCounter doubles delta
        EXPECT_EQ(b1->get(), 11);

        // Zero-reallocation adoption from loia::Box<SimpleCounter>.
        auto concrete = loia::make_box<SimpleCounter>(20, &dtors);
        const void *raw_addr = concrete.get();
        loia::Box<loia::Dyn<CounterTrait>> b2 = loia::move(concrete);
        EXPECT_EQ(b2.as_ref().data(), raw_addr);
        EXPECT_EQ(b2->get(), 20);

        const auto &cb2 = b2;
        EXPECT_EQ(cb2->get(), 20);
        EXPECT_EQ((*cb2).get(), 20);

        // Store heterogeneous dyn boxes in Vec (exercises TrivialRelocatable fast path).
        loia::Vec<loia::Box<loia::Dyn<CounterTrait>>> vec;
        vec.push_back(loia::move(b1));
        vec.push_back(loia::move(b2));
        for (int i = 0; i < 8; ++i) {
            vec.push_back(loia::make_box<loia::Dyn<CounterTrait>, SimpleCounter>(i, &dtors));
        }
        EXPECT_EQ(vec[0]->get(), 11);
        EXPECT_EQ(vec[1]->get(), 20);
        EXPECT_EQ(vec[9]->get(), 7);
    }
    EXPECT_EQ(dtors, 10);
}

TEST(DynTest, OptionalBoxDynAndTryMake) {
    int dtors = 0;
    {
        loia::Optional<loia::Box<loia::Dyn<CounterTrait>>> opt = loia::try_make_box<loia::Dyn<CounterTrait>, SimpleCounter>(9, &dtors);
        ASSERT_TRUE(opt.has_value());
        (*opt)->add(3);
        EXPECT_EQ((*opt)->get(), 12);

        // Adopt Optional<Box<Concrete>> directly.
        loia::Optional<loia::Box<SimpleCounter>> empty_concrete;
        loia::Optional<loia::Box<loia::Dyn<CounterTrait>>> from_empty = loia::move(empty_concrete);
        EXPECT_FALSE(from_empty.has_value());

        loia::Optional<loia::Box<SimpleCounter>> full_concrete = loia::try_make_box<SimpleCounter>(77, &dtors);
        loia::Optional<loia::Box<loia::Dyn<CounterTrait>>> from_full = loia::move(full_concrete);
        ASSERT_TRUE(from_full.has_value());
        EXPECT_EQ((*from_full)->get(), 77);

        opt.reset();
        EXPECT_FALSE(opt.has_value());
        EXPECT_EQ(dtors, 1);

        opt.emplace<ImmovableCounter>(5, &dtors);
        ASSERT_TRUE(opt.has_value());
        (*opt)->add(2);
        EXPECT_EQ((*opt)->get(), 9);
    }
    EXPECT_EQ(dtors, 3);
}

#if defined(__cpp_exceptions)
TEST(DynTest, ThrowingConstructorUnwindsCleanly) {
    bool caught = false;
    try {
        loia::ignore = loia::make_box<loia::Dyn<CounterTrait>, ThrowingCtorCounter>(true);
    } catch (int code) {
        caught = (code == 42);
    }
    EXPECT_TRUE(caught);
}
#endif

struct NodeTrait {
    struct VTable {
        int (*id)(const void *) noexcept;

        template <class T>
            requires requires(const T &c) {
                { c.id() } noexcept -> loia::SameAs<int>;
            }
        static consteval VTable make() noexcept {
            return {[](const void *p) noexcept { return static_cast<const T *>(p)->id(); }};
        }
    };

    struct Interface {
        int id(this const auto &self) noexcept { return self.vtable()->id(self.data()); }
    };
};

TEST(DynTest, ReentrantMoveAssignNestedOwner) {
    struct Node {
        int val = 0;
        loia::Optional<loia::Box<loia::Dyn<NodeTrait>>> child;
        int *dtors = nullptr;

        Node(int v, int *d) noexcept : val(v), dtors(d) {}

        ~Node() noexcept {
            if (dtors) ++(*dtors);
        }

        int id() const noexcept { return val; }
    };

    int dtors = 0;
    {
        auto root = loia::make_box<Node>(1, &dtors);
        root->child = loia::make_box<loia::Dyn<NodeTrait>, Node>(2, &dtors);
        loia::Box<loia::Dyn<NodeTrait>> *child_ptr = &(*root->child);
        loia::Box<loia::Dyn<NodeTrait>> owner = loia::move(root);
        // Move-assign an inner Box<Dyn<NodeTrait>> over its own ancestor owner.
        owner = loia::move(*child_ptr);
        EXPECT_EQ(dtors, 1);
        EXPECT_EQ(owner->id(), 2);
    }
    EXPECT_EQ(dtors, 2);
}

TEST(UniqueFnOnceTest, RvalueOnlyCallableAndCustomSbo) {
    struct MoveOnlyOnce {
        loia::Box<int> payload;
        u8 pad[24]{};

        int operator()() && noexcept { return *payload + 10; }
    };

    static_assert(sizeof(MoveOnlyOnce) == 32);

    loia::UniqueFn<int() && noexcept, 32> inline_once = MoveOnlyOnce{loia::make_box<int>(32)};
    EXPECT_TRUE(static_cast<bool>(inline_once));
    EXPECT_TRUE(inline_once.is_inline());
    const int result = loia::move(inline_once)();
    EXPECT_EQ(result, 42);
    EXPECT_FALSE(static_cast<bool>(inline_once));

    // Same 32-byte target falls back to heap in default 24-byte UniqueFn.
    loia::UniqueFn<int() && noexcept> heap_once = MoveOnlyOnce{loia::make_box<int>(7)};
    EXPECT_TRUE(static_cast<bool>(heap_once));
    EXPECT_FALSE(heap_once.is_inline());
    EXPECT_EQ(loia::move(heap_once)(), 17);
    EXPECT_FALSE(static_cast<bool>(heap_once));
}

TEST(UniqueFnOnceTest, ReentrantAndThrowingOnceUnwind) {
    int dtors = 0;

    struct Tracked {
        int *dtors;
        loia::UniqueFn<void() &&> *slot;
        bool should_throw;

        ~Tracked() noexcept {
            if (dtors) ++(*dtors);
        }

        void operator()() && {
            // Original slot must already be empty during invocation.
            EXPECT_FALSE(static_cast<bool>(*slot));
#if defined(__cpp_exceptions)
            if (should_throw) throw 99;
#endif
        }
    };

    loia::UniqueFn<void() &&> fn;
#if defined(__cpp_exceptions)
    fn = Tracked{&dtors, &fn, true};
    bool caught = false;
    try {
        loia::move(fn)();
    } catch (int code) {
        caught = (code == 99);
    }
    EXPECT_TRUE(caught);
#else
    fn = Tracked{&dtors, &fn, false};
    loia::move(fn)();
#endif
    EXPECT_FALSE(static_cast<bool>(fn));
    EXPECT_GE(dtors, 1);
}

TEST(DynTest, OptionalDynRefThrowingConversionPropagates) {
    struct ThrowingDynProxy {
        SimpleCounter *target;
        bool should_throw;

        operator loia::DynRef<CounterTrait>() const {
#if defined(__cpp_exceptions)
            if (should_throw) throw 77;
#endif
            return loia::DynRef<CounterTrait>(*target);
        }
    };

    static_assert(!loia::is_nothrow_constructible_v<loia::Optional<loia::DynRef<CounterTrait>>, const ThrowingDynProxy &>);

    SimpleCounter c1(10);
    SimpleCounter c2(20);
    [[maybe_unused]] const ThrowingDynProxy throwing_proxy{&c2, true};
    const ThrowingDynProxy ok_proxy{&c2, false};

#if defined(__cpp_exceptions)
    EXPECT_THROW((void) loia::Optional<loia::DynRef<CounterTrait>>(throwing_proxy), int);
    EXPECT_THROW((void) loia::Optional<loia::DynRef<CounterTrait>>(loia::in_place, throwing_proxy), int);
#endif

    loia::Optional<loia::DynRef<CounterTrait>> opt(c1);
#if defined(__cpp_exceptions)
    EXPECT_THROW(opt = throwing_proxy, int);
    ASSERT_TRUE(opt.has_value());
    EXPECT_EQ(opt->get(), 10);

    EXPECT_THROW(opt.emplace(throwing_proxy), int);
    ASSERT_TRUE(opt.has_value());
    EXPECT_EQ(opt->get(), 10);
#endif

    opt = ok_proxy;
    ASSERT_TRUE(opt.has_value());
    EXPECT_EQ(opt->get(), 20);
}

TEST(UniqueFnOnceTest, InlineRelocationUsesTypedMoveForNonTriviallyCopyableTarget) {
    int moves = 0;
    int dtors = 0;

    struct RelocWitness {
        using trivially_relocatable_self = RelocWitness;

        loia::Box<int> payload;
        int *moves;
        int *dtors;

        RelocWitness(int v, int *m, int *d) : payload(loia::make_box<int>(v)), moves(m), dtors(d) {}

        RelocWitness(RelocWitness &&other) noexcept
            : payload(loia::move(other.payload)), moves(other.moves), dtors(loia::exchange(other.dtors, nullptr)) {
            if (moves) ++(*moves);
        }

        RelocWitness &operator=(RelocWitness &&) = delete;

        ~RelocWitness() noexcept {
            if (dtors) ++(*dtors);
        }

        int operator()() && noexcept { return *payload; }
    };

    static_assert(loia::TriviallyRelocatable<RelocWitness>);
    static_assert(!loia::is_trivially_copyable_v<RelocWitness>);

    {
        loia::UniqueFn<int() && noexcept, 32> a = RelocWitness(123, &moves, &dtors);
        ASSERT_TRUE(a.is_inline());
        const int moves_before = moves;
        loia::UniqueFn<int() && noexcept, 32> b = loia::move(a);
        EXPECT_GT(moves, moves_before);
        EXPECT_EQ(loia::move(b)(), 123);
    }
    EXPECT_EQ(dtors, 1);
}

} // namespace
