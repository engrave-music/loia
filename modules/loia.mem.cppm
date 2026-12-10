export module loia.mem;

export import loia.alloc;
import loia.core;

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
extern "C" void __asan_poison_memory_region(void const volatile *addr, loia::usize size);
extern "C" void __asan_unpoison_memory_region(void const volatile *addr, loia::usize size);
#endif
#elif defined(__SANITIZE_ADDRESS__)
extern "C" void __asan_poison_memory_region(void const volatile *addr, loia::usize size);
extern "C" void __asan_unpoison_memory_region(void const volatile *addr, loia::usize size);
#endif

// === box ===
export namespace loia {

// Non-null, deep-const single-object owning heap pointer.
// Moved-from instances are in a destroy-only state until reassigned or destroyed.
template <SingleObjectType T>
struct Box {
    friend class Optional<Box<T>>;

    using element_type = T;

    Box() = delete;

    // Adopts a non-null pointer allocated via loia::alloc_bytes(sizeof(T), alignof(T))
    // whose dynamic type is exactly T.
    [[nodiscard]] static constexpr Box from_raw(T *ptr) noexcept {
        detail::debug_assert(ptr != nullptr);
        return Box(ptr);
    }

    Box(const Box &) = delete;
    Box &operator=(const Box &) = delete;

    constexpr Box(Box &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)) {}

    Box &operator=(Box &&other) noexcept {
        static_assert(is_nothrow_destructible_v<T>, "loia::Box forbids throwing destructors");
        if (this != loia::addressof(other)) {
            T *old = loia::exchange(ptr_, loia::exchange(other.ptr_, nullptr));
            if (old != nullptr) {
                loia::destroy_at(old);
                loia::free_bytes(const_cast<void *>(static_cast<const void *>(old)), sizeof(T), alignof(T));
            }
        }
        return *this;
    }

    ~Box() noexcept { destroy_owned(); }

    [[nodiscard]] constexpr T *into_raw() && noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return loia::exchange(ptr_, nullptr);
    }

    [[nodiscard]] constexpr T *get() noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr const T *get() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr T &operator*() noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return *ptr_;
    }

    [[nodiscard]] constexpr const T &operator*() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return *ptr_;
    }

    [[nodiscard]] constexpr T *operator->() noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr const T *operator->() const noexcept {
        detail::debug_assert(ptr_ != nullptr);
        return ptr_;
    }

    constexpr void swap(Box &other) noexcept { loia::swap(ptr_, other.ptr_); }

private:
    struct NicheEmptyTag {};

    constexpr explicit Box(NicheEmptyTag) noexcept : ptr_(nullptr) {}

    constexpr explicit Box(T *ptr) noexcept : ptr_(ptr) {}

    void destroy_owned() noexcept {
        static_assert(is_nothrow_destructible_v<T>, "loia::Box forbids throwing destructors");
        T *old = loia::exchange(ptr_, nullptr);
        if (old != nullptr) {
            loia::destroy_at(old);
            loia::free_bytes(const_cast<void *>(static_cast<const void *>(old)), sizeof(T), alignof(T));
        }
    }

    T *ptr_;
};

template <SingleObjectType T>
constexpr void swap(Box<T> &lhs, Box<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <SingleObjectType T, SingleObjectType U>
    requires NothrowEqComparable<T, U>
[[nodiscard]] constexpr bool operator==(const Box<T> &lhs, const Box<U> &rhs) noexcept {
    return static_cast<bool>(*lhs == *rhs);
}

template <SingleObjectType T, SingleObjectType U>
    requires NothrowEqComparable<T, U>
[[nodiscard]] constexpr bool operator!=(const Box<T> &lhs, const Box<U> &rhs) noexcept {
    return !(lhs == rhs);
}

template <SingleObjectType T, class... Args>
    requires(is_constructible_v<T, Args...>)
[[nodiscard]] Box<T> make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    void *mem = loia::alloc_bytes(sizeof(T), alignof(T));
    if (mem == nullptr) loia::oom_abort();
    auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(T), alignof(T)); });
    T *obj = loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
    guard.dismiss();
    return Box<T>::from_raw(obj);
}

template <SingleObjectType T>
struct IsTriviallyRelocatable<Box<T>> : true_type {};

// Niche-optimized Optional<Box<T>> reusing Box's null sentinel (sizeof == sizeof(void *)).
template <SingleObjectType T>
class Optional<Box<T>> {
    template <class U>
    friend class Optional;

public:
    using value_type = Box<T>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    Optional(const Optional &) = delete;
    Optional &operator=(const Optional &) = delete;

    constexpr Optional(Optional &&other) noexcept = default;

    constexpr Optional(Box<T> &&box) noexcept : box_(loia::move(box)) {}

    constexpr explicit Optional(InPlaceT, Box<T> &&box) noexcept : box_(loia::move(box)) {}

    template <class... Args>
        requires(is_constructible_v<T, Args...> && !(sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, Box<T>> && ...)))
    explicit Optional(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>)
        : box_(loia::make_box<T>(loia::forward<Args>(args)...)) {}

    ~Optional() noexcept = default;

    Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    Optional &operator=(Box<T> &&box) noexcept {
        box_ = loia::move(box);
        return *this;
    }

    Optional &operator=(Optional &&other) noexcept = default;

    [[nodiscard]] constexpr bool has_value() const noexcept { return box_.ptr_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return box_.ptr_ != nullptr; }

    [[nodiscard]] constexpr Box<T> *operator->() noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return loia::addressof(box_);
    }

    [[nodiscard]] constexpr const Box<T> *operator->() const noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return loia::addressof(box_);
    }

    [[nodiscard]] constexpr Box<T> &operator*() & noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return box_;
    }

    [[nodiscard]] constexpr const Box<T> &operator*() const & noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return box_;
    }

    [[nodiscard]] constexpr Box<T> &&operator*() && noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return loia::move(box_);
    }

    [[nodiscard]] constexpr const Box<T> &&operator*() const && noexcept {
        detail::debug_assert(box_.ptr_ != nullptr);
        return loia::move(box_);
    }

    [[nodiscard]] constexpr Box<T> &value() & noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return box_;
    }

    [[nodiscard]] constexpr const Box<T> &value() const & noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return box_;
    }

    [[nodiscard]] constexpr Box<T> &&value() && noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return loia::move(box_);
    }

    [[nodiscard]] constexpr const Box<T> &&value() const && noexcept {
        if (box_.ptr_ == nullptr) __builtin_trap();
        return loia::move(box_);
    }

    template <class U>
        requires(is_convertible_v<U &&, Box<T>>)
    [[nodiscard]] constexpr Box<T> value_or(U &&default_val) && {
        return has_value() ? loia::move(box_) : static_cast<Box<T>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Box<T>>)
    [[nodiscard]] constexpr Box<T> value_or_else(F &&f) && {
        return has_value() ? loia::move(box_) : static_cast<Box<T>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept { return Optional(loia::move(*this)); }

    Box<T> &emplace(Box<T> &&box) noexcept {
        box_ = loia::move(box);
        return box_;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...> && !(sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, Box<T>> && ...)))
    Box<T> &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        box_ = loia::make_box<T>(loia::forward<Args>(args)...);
        return box_;
    }

    void reset() noexcept { box_.destroy_owned(); }

    constexpr void swap(Optional &other) noexcept { box_.swap(other.box_); }

    [[nodiscard]] constexpr Optional<Box<T> &> as_ref() & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<Box<T> &>(box_) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const Box<T> &> as_ref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Box<T> &>(box_) : nullopt;
    }

    Optional<Box<T> &> as_ref() && = delete;
    Optional<const Box<T> &> as_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const Box<T> &> as_cref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Box<T> &>(box_) : nullopt;
    }

    Optional<const Box<T> &> as_cref() const && = delete;

    template <class F>
        requires detail::OptionalAndThenFn<F, Box<T> &>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, Box<T> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), box_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const Box<T> &>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<T> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), box_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, Box<T> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, Box<T> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(box_)) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const Box<T> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<T> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(box_)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, Box<T> &>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, Box<T> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), box_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), box_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const Box<T> &>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const Box<T> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), box_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), box_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, Box<T> &&>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, Box<T> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(box_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(box_));
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const Box<T> &&>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const Box<T> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(box_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(box_));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const Box<T> &> && ConvertibleTo<invoke_result_t<Pred, const Box<T> &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) && {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), static_cast<const Box<T> &>(box_)))) {
            return loia::move(*this);
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, Box<T> &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), box_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Box<T> &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), box_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Box<T> &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Box<T> &>(box_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const Box<T> &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Box<T> &>(box_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] constexpr Expected<Box<T>, decay_t<E>> ok_or(E &&err) && {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<Box<T>, ErrT>(in_place, loia::move(box_));
        return Expected<Box<T>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) && {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<Box<T>, ErrT>(in_place, loia::move(box_));
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<Box<T>, ErrT>(unexpect);
        } else {
            return Expected<Box<T>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : box_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    Box<T> box_{typename Box<T>::NicheEmptyTag{}};
};

template <SingleObjectType T>
struct IsTriviallyRelocatable<Optional<Box<T>>> : true_type {};

template <SingleObjectType T, class... Args>
    requires(is_constructible_v<T, Args...>)
[[nodiscard]] Optional<Box<T>> try_make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    void *mem = loia::alloc_bytes(sizeof(T), alignof(T));
    if (mem == nullptr) return nullopt;
    auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(T), alignof(T)); });
    T *obj = loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
    guard.dismiss();
    return Box<T>::from_raw(obj);
}

} // namespace loia

// === arc ===
export namespace loia {

template <SingleObjectType T>
struct Arc;

template <SingleObjectType T>
struct Weak;

namespace detail {

struct ArcControlBlock {
    Atomic<usize> strong_count;
    // Holds +1 implicit weak reference while strong_count > 0; dropped after
    // destroy_value runs so the block is freed exactly once when weak_count hits 0.
    Atomic<usize> weak_count;
    void (*destroy_value)(ArcControlBlock *) noexcept;
    void (*deallocate_block)(ArcControlBlock *) noexcept;

    constexpr ArcControlBlock(void (*destroy_fn)(ArcControlBlock *) noexcept, void (*dealloc_fn)(ArcControlBlock *) noexcept,
                              usize initial_strong = 1, usize initial_weak = 1) noexcept
        : strong_count(initial_strong), weak_count(initial_weak), destroy_value(destroy_fn), deallocate_block(dealloc_fn) {}

    ArcControlBlock(const ArcControlBlock &) = delete;
    ArcControlBlock &operator=(const ArcControlBlock &) = delete;
    ArcControlBlock(ArcControlBlock &&) = delete;
    ArcControlBlock &operator=(ArcControlBlock &&) = delete;

    inline void retain_strong() noexcept {
        const usize prev = strong_count.fetch_add(1, MemoryOrder::Relaxed);
        detail::debug_assert(prev > 0);
        (void) prev;
    }

    inline void release_strong() noexcept {
        // AcqRel on fetch_sub creates a direct synchronizes-with chain across all releasing
        // threads into the final destructor call without relying on standalone fences (TSAN-clean).
        if (strong_count.fetch_sub(1, MemoryOrder::AcqRel) == 1) {
            destroy_value(this);
            release_weak();
        }
    }

    inline void retain_weak() noexcept {
        const usize prev = weak_count.fetch_add(1, MemoryOrder::Relaxed);
        detail::debug_assert(prev > 0);
        (void) prev;
    }

    inline void release_weak() noexcept {
        if (weak_count.fetch_sub(1, MemoryOrder::AcqRel) == 1) {
            deallocate_block(this);
        }
    }

    [[nodiscard]] inline bool try_retain_strong() noexcept {
        usize cur = strong_count.load(MemoryOrder::Relaxed);
        while (cur != 0) {
            if (strong_count.compare_exchange_weak(cur, cur + 1, MemoryOrder::Acquire, MemoryOrder::Relaxed)) {
                return true;
            }
        }
        return false;
    }
};

template <class T>
struct ArcBlock : ArcControlBlock {
    using Stored = remove_cv_t<T>;

    union Storage {
        char dummy;
        Stored value;

        constexpr Storage() noexcept : dummy(0) {}

        constexpr ~Storage() noexcept {}
    };

    struct CyclicUninitTag {};

    Storage storage{};

    explicit ArcBlock(CyclicUninitTag) noexcept : ArcControlBlock(&ArcBlock::destroy_value_impl, &ArcBlock::deallocate_block_impl, 0, 2) {}

    template <class... Args>
    explicit ArcBlock(Args &&...args) noexcept(is_nothrow_constructible_v<Stored, Args...>)
        : ArcControlBlock(&ArcBlock::destroy_value_impl, &ArcBlock::deallocate_block_impl) {
        loia::construct_at(loia::addressof(storage.value), loia::forward<Args>(args)...);
    }

    static void destroy_value_impl(ArcControlBlock *base) noexcept {
        static_assert(is_nothrow_destructible_v<Stored>, "loia::Arc forbids throwing destructors");
        auto *self = static_cast<ArcBlock *>(base);
        loia::destroy_at(loia::addressof(self->storage.value));
    }

    static void deallocate_block_impl(ArcControlBlock *base) noexcept {
        auto *self = static_cast<ArcBlock *>(base);
        loia::free_bytes(self, sizeof(ArcBlock), alignof(ArcBlock));
    }
};

template <class T>
struct ArcBoxBlock : ArcControlBlock {
    T *raw;

    explicit ArcBoxBlock(T *ptr) noexcept
        : ArcControlBlock(&ArcBoxBlock::destroy_value_impl, &ArcBoxBlock::deallocate_block_impl), raw(ptr) {}

    static void destroy_value_impl(ArcControlBlock *base) noexcept {
        static_assert(is_nothrow_destructible_v<T>, "loia::Arc forbids throwing destructors");
        auto *self = static_cast<ArcBoxBlock *>(base);
        T *owned = loia::exchange(self->raw, nullptr);
        if (owned != nullptr) {
            // Reconstruct Box<T> so destruction and aligned deallocation follow Box's exact contract.
            [[maybe_unused]] Box<T> drop = Box<T>::from_raw(owned);
        }
    }

    static void deallocate_block_impl(ArcControlBlock *base) noexcept {
        auto *self = static_cast<ArcBoxBlock *>(base);
        loia::free_bytes(self, sizeof(ArcBoxBlock), alignof(ArcBoxBlock));
    }
};

struct ArcAccess {
    template <SingleObjectType T>
    [[nodiscard]] static constexpr Arc<T> adopt_retained(T *ptr, ArcControlBlock *ctrl) noexcept {
        return Arc<T>(ptr, ctrl);
    }

    template <SingleObjectType T>
    [[nodiscard]] static constexpr Weak<T> adopt_weak_retained(T *ptr, ArcControlBlock *ctrl) noexcept {
        return Weak<T>(ptr, ctrl);
    }

    template <SingleObjectType T>
    [[nodiscard]] static constexpr T *raw_ptr(const Arc<T> &arc) noexcept {
        return arc.ptr_;
    }

    template <SingleObjectType T>
    [[nodiscard]] static constexpr ArcControlBlock *raw_ctrl(const Arc<T> &arc) noexcept {
        return arc.ctrl_;
    }

    template <SingleObjectType T>
    [[nodiscard]] static constexpr Pair<T *, ArcControlBlock *> release_raw(Arc<T> &&arc) noexcept {
        T *raw = loia::exchange(arc.ptr_, nullptr);
        ArcControlBlock *ctrl = loia::exchange(arc.ctrl_, nullptr);
        return {raw, ctrl};
    }
};

template <class Arg, class T>
inline constexpr bool is_convertible_arc_v = false;

template <SingleObjectType U, class T>
inline constexpr bool is_convertible_arc_v<Arc<U>, T> = is_convertible_v<U *, T *>;

} // namespace detail

// Non-null, thread-safe atomically reference-counted smart pointer.
// Shallow-const pointer semantics (matching std::shared_ptr<T>): a const Arc<T>
// cannot be reseated, while pointee constness is expressed via Arc<const T>.
// Equality (operator== / operator!=) compares pointee pointer identity, unlike
// loia::Box which compares pointee values deeply.
// Moved-from instances are in a destroy-only/reassignable state (ctrl_ == nullptr).
template <SingleObjectType T>
struct Arc {
    template <SingleObjectType U>
    friend struct Arc;
    template <SingleObjectType U>
    friend struct Weak;
    friend class Optional<Arc<T>>;
    friend struct detail::ArcAccess;

    using element_type = T;

    Arc() = delete;

    // Adopts an existing Box<U> into a separately-allocated control block;
    // the boxed object is destroyed and freed via Box<U>::from_raw when strong_count hits 0.
    template <SingleObjectType U = T>
        requires(is_convertible_v<U *, T *>)
    [[nodiscard]] static Arc<T> from_box(Box<U> box) noexcept;

    template <SingleObjectType U = T>
        requires(is_convertible_v<U *, T *>)
    [[nodiscard]] static Optional<Arc<T>> try_from_box(Box<U> box) noexcept;

    Arc(const Arc &other) noexcept : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_strong();
        }
    }

    constexpr Arc(Arc &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)), ctrl_(loia::exchange(other.ctrl_, nullptr)) {}

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc(const Arc<U> &other) noexcept : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_strong();
        }
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Arc(Arc<U> &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)), ctrl_(loia::exchange(other.ctrl_, nullptr)) {}

    Arc &operator=(const Arc &other) noexcept {
        if (this != loia::addressof(other)) {
            if (other.ctrl_ != nullptr) {
                other.ctrl_->retain_strong();
            }
            detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, other.ctrl_);
            ptr_ = other.ptr_;
            if (old_ctrl != nullptr) {
                old_ctrl->release_strong();
            }
        }
        return *this;
    }

    Arc &operator=(Arc &&other) noexcept {
        if (this != loia::addressof(other)) {
            detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, loia::exchange(other.ctrl_, nullptr));
            ptr_ = loia::exchange(other.ptr_, nullptr);
            if (old_ctrl != nullptr) {
                old_ctrl->release_strong();
            }
        }
        return *this;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc &operator=(const Arc<U> &other) noexcept {
        if (other.ctrl_ != nullptr) {
            other.ctrl_->retain_strong();
        }
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, other.ctrl_);
        ptr_ = other.ptr_;
        if (old_ctrl != nullptr) {
            old_ctrl->release_strong();
        }
        return *this;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc &operator=(Arc<U> &&other) noexcept {
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, loia::exchange(other.ctrl_, nullptr));
        ptr_ = loia::exchange(other.ptr_, nullptr);
        if (old_ctrl != nullptr) {
            old_ctrl->release_strong();
        }
        return *this;
    }

    ~Arc() noexcept { release_owned(); }

    [[nodiscard]] constexpr T *get() const noexcept {
        detail::debug_assert(ctrl_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] constexpr T &operator*() const noexcept {
        detail::debug_assert(ctrl_ != nullptr);
        return *ptr_;
    }

    [[nodiscard]] constexpr T *operator->() const noexcept {
        detail::debug_assert(ctrl_ != nullptr);
        return ptr_;
    }

    [[nodiscard]] usize use_count() const noexcept { return ctrl_ != nullptr ? ctrl_->strong_count.load(MemoryOrder::Relaxed) : 0; }

    [[nodiscard]] bool unique() const noexcept { return ctrl_ != nullptr && ctrl_->strong_count.load(MemoryOrder::Acquire) == 1; }

    [[nodiscard]] Weak<T> downgrade() const noexcept;

    constexpr void swap(Arc &other) noexcept {
        loia::swap(ptr_, other.ptr_);
        loia::swap(ctrl_, other.ctrl_);
    }

private:
    struct NicheEmptyTag {};

    constexpr explicit Arc(NicheEmptyTag) noexcept : ptr_(nullptr), ctrl_(nullptr) {}

    constexpr Arc(T *ptr, detail::ArcControlBlock *ctrl) noexcept : ptr_(ptr), ctrl_(ctrl) {}

    void release_owned() noexcept {
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, nullptr);
        ptr_ = nullptr;
        if (old_ctrl != nullptr) {
            old_ctrl->release_strong();
        }
    }

    T *ptr_;
    detail::ArcControlBlock *ctrl_;
};

template <SingleObjectType T>
constexpr void swap(Arc<T> &lhs, Arc<T> &rhs) noexcept {
    lhs.swap(rhs);
}

// Compares pointee pointer identity (unlike loia::Box's deep value equality).
template <SingleObjectType T, SingleObjectType U>
    requires requires(const T *a, const U *b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator==(const Arc<T> &lhs, const Arc<U> &rhs) noexcept {
    return lhs.get() == rhs.get();
}

template <SingleObjectType T, SingleObjectType U>
    requires requires(const T *a, const U *b) {
        { a == b } -> ConvertibleTo<bool>;
    }
[[nodiscard]] constexpr bool operator!=(const Arc<T> &lhs, const Arc<U> &rhs) noexcept {
    return !(lhs == rhs);
}

template <SingleObjectType T>
struct IsTriviallyRelocatable<Arc<T>> : true_type {};

// Non-owning weak handle to an Arc<T> control block.
template <SingleObjectType T>
struct Weak {
    template <SingleObjectType U>
    friend struct Weak;
    friend struct detail::ArcAccess;

    using element_type = T;

    constexpr Weak() noexcept = default;

    Weak(const Weak &other) noexcept : ptr_(other.ptr_), ctrl_(other.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_weak();
        }
    }

    constexpr Weak(Weak &&other) noexcept : ptr_(loia::exchange(other.ptr_, nullptr)), ctrl_(loia::exchange(other.ctrl_, nullptr)) {}

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Weak(const Weak<U> &other) noexcept;

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Weak(Weak<U> &&other) noexcept;

    template <SingleObjectType U>
        requires(is_convertible_v<U *, T *>)
    Weak(const Arc<U> &arc) noexcept : ptr_(arc.ptr_), ctrl_(arc.ctrl_) {
        if (ctrl_ != nullptr) {
            ctrl_->retain_weak();
        }
    }

    Weak &operator=(const Weak &other) noexcept {
        if (this != loia::addressof(other)) {
            if (other.ctrl_ != nullptr) {
                other.ctrl_->retain_weak();
            }
            detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, other.ctrl_);
            ptr_ = other.ptr_;
            if (old_ctrl != nullptr) {
                old_ctrl->release_weak();
            }
        }
        return *this;
    }

    Weak &operator=(Weak &&other) noexcept {
        if (this != loia::addressof(other)) {
            detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, loia::exchange(other.ctrl_, nullptr));
            ptr_ = loia::exchange(other.ptr_, nullptr);
            if (old_ctrl != nullptr) {
                old_ctrl->release_weak();
            }
        }
        return *this;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Weak &operator=(const Weak<U> &other) noexcept;

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Weak &operator=(Weak<U> &&other) noexcept;

    template <SingleObjectType U>
        requires(is_convertible_v<U *, T *>)
    Weak &operator=(const Arc<U> &arc) noexcept {
        if (arc.ctrl_ != nullptr) {
            arc.ctrl_->retain_weak();
        }
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, arc.ctrl_);
        ptr_ = arc.ptr_;
        if (old_ctrl != nullptr) {
            old_ctrl->release_weak();
        }
        return *this;
    }

    ~Weak() noexcept { reset(); }

    [[nodiscard]] Optional<Arc<T>> upgrade() const noexcept;

    [[nodiscard]] usize use_count() const noexcept { return ctrl_ != nullptr ? ctrl_->strong_count.load(MemoryOrder::Relaxed) : 0; }

    [[nodiscard]] bool expired() const noexcept { return use_count() == 0; }

    void reset() noexcept {
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, nullptr);
        ptr_ = nullptr;
        if (old_ctrl != nullptr) {
            old_ctrl->release_weak();
        }
    }

    constexpr void swap(Weak &other) noexcept {
        loia::swap(ptr_, other.ptr_);
        loia::swap(ctrl_, other.ctrl_);
    }

private:
    constexpr Weak(T *ptr, detail::ArcControlBlock *ctrl) noexcept : ptr_(ptr), ctrl_(ctrl) {}

    T *ptr_ = nullptr;
    detail::ArcControlBlock *ctrl_ = nullptr;
};

template <SingleObjectType T>
constexpr void swap(Weak<T> &lhs, Weak<T> &rhs) noexcept {
    lhs.swap(rhs);
}

template <SingleObjectType T>
struct IsTriviallyRelocatable<Weak<T>> : true_type {};

template <SingleObjectType T>
[[nodiscard]] inline Weak<T> Arc<T>::downgrade() const noexcept {
    return Weak<T>(*this);
}

template <SingleObjectType T, class... Args>
    requires(is_constructible_v<remove_cv_t<T>, Args...>)
[[nodiscard]] Arc<T> make_arc(Args &&...args) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, Args...>) {
    using Block = detail::ArcBlock<T>;
    void *mem = loia::alloc_bytes(sizeof(Block), alignof(Block));
    if (mem == nullptr) loia::oom_abort();
    auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(Block), alignof(Block)); });
    auto *block = loia::construct_at(static_cast<Block *>(mem), loia::forward<Args>(args)...);
    guard.dismiss();
    return detail::ArcAccess::adopt_retained<T>(loia::addressof(block->storage.value), block);
}

// Single-allocation cyclic construction (matching Rust Arc::new_cyclic): invokes
// fn(Weak<T>) while strong_count == 0 so upgrade() safely yields nullopt until T
// finishes constructing in-place, then publishes strong_count = 1 (Release).
template <SingleObjectType T, class Fn>
    requires(is_invocable_v<Fn, Weak<T>> &&
             requires(Fn &&f, Weak<T> w) { remove_cv_t<T>(loia::invoke(loia::forward<Fn>(f), loia::move(w))); })
[[nodiscard]] Arc<T>
make_arc_cyclic(Fn &&fn) noexcept(noexcept(remove_cv_t<T>(loia::invoke(loia::forward<Fn>(fn), loia::declval<Weak<T>>())))) {
    using Block = detail::ArcBlock<T>;
    using Stored = typename Block::Stored;
    void *mem = loia::alloc_bytes(sizeof(Block), alignof(Block));
    if (mem == nullptr) loia::oom_abort();
    auto *block = loia::construct_at(static_cast<Block *>(mem), typename Block::CyclicUninitTag{});
    // Owns the implicit weak ref; if fn throws, releases it without destroying unconstructed T.
    auto guard = loia::make_defer([block]() noexcept { block->release_weak(); });
    Weak<T> weak = detail::ArcAccess::adopt_weak_retained<T>(loia::addressof(block->storage.value), block);
    ::new (static_cast<void *>(loia::addressof(block->storage.value)), detail::PlacementTag{})
        Stored(loia::invoke(loia::forward<Fn>(fn), loia::move(weak)));
    weak.reset();
    block->strong_count.store(1, MemoryOrder::Release);
    guard.dismiss();
    return detail::ArcAccess::adopt_retained<T>(loia::addressof(block->storage.value), block);
}

// Niche-optimized Optional<Arc<T>> reusing Arc's null ctrl_ sentinel (sizeof == sizeof(Arc<T>)).
template <SingleObjectType T>
class Optional<Arc<T>> {
    template <class U>
    friend class Optional;

public:
    using value_type = Arc<T>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    Optional(const Optional &other) noexcept = default;
    constexpr Optional(Optional &&other) noexcept = default;

    Optional(const Arc<T> &arc) noexcept : arc_(arc) {}

    constexpr Optional(Arc<T> &&arc) noexcept : arc_(loia::move(arc)) {}

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional(const Arc<U> &arc) noexcept : arc_(arc) {}

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Optional(Arc<U> &&arc) noexcept : arc_(loia::move(arc)) {}

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional(const Optional<Arc<U>> &other) noexcept : arc_(other.arc_) {}

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr Optional(Optional<Arc<U>> &&other) noexcept : arc_(loia::move(other.arc_)) {}

    explicit Optional(InPlaceT, const Arc<T> &arc) noexcept : arc_(arc) {}

    constexpr explicit Optional(InPlaceT, Arc<T> &&arc) noexcept : arc_(loia::move(arc)) {}

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    explicit Optional(InPlaceT, const Arc<U> &arc) noexcept : arc_(arc) {}

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    constexpr explicit Optional(InPlaceT, Arc<U> &&arc) noexcept : arc_(loia::move(arc)) {}

    template <class... Args>
        requires(is_constructible_v<remove_cv_t<T>, Args...> &&
                 !(sizeof...(Args) == 1 && (detail::is_convertible_arc_v<remove_cvref_t<Args>, T> && ...)))
    explicit Optional(InPlaceT, Args &&...args) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, Args...>)
        : arc_(loia::make_arc<T>(loia::forward<Args>(args)...)) {}

    ~Optional() noexcept = default;

    Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    Optional &operator=(const Optional &other) noexcept = default;
    Optional &operator=(Optional &&other) noexcept = default;

    Optional &operator=(const Arc<T> &arc) noexcept {
        arc_ = arc;
        return *this;
    }

    Optional &operator=(Arc<T> &&arc) noexcept {
        arc_ = loia::move(arc);
        return *this;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional &operator=(const Arc<U> &arc) noexcept {
        arc_ = arc;
        return *this;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional &operator=(Arc<U> &&arc) noexcept {
        arc_ = loia::move(arc);
        return *this;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional &operator=(const Optional<Arc<U>> &other) noexcept {
        arc_ = other.arc_;
        return *this;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Optional &operator=(Optional<Arc<U>> &&other) noexcept {
        arc_ = loia::move(other.arc_);
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return arc_.ctrl_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return arc_.ctrl_ != nullptr; }

    [[nodiscard]] constexpr Arc<T> *operator->() noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return loia::addressof(arc_);
    }

    [[nodiscard]] constexpr const Arc<T> *operator->() const noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return loia::addressof(arc_);
    }

    [[nodiscard]] constexpr Arc<T> &operator*() & noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return arc_;
    }

    [[nodiscard]] constexpr const Arc<T> &operator*() const & noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return arc_;
    }

    [[nodiscard]] constexpr Arc<T> &&operator*() && noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return loia::move(arc_);
    }

    [[nodiscard]] constexpr const Arc<T> &&operator*() const && noexcept {
        detail::debug_assert(arc_.ctrl_ != nullptr);
        return loia::move(arc_);
    }

    [[nodiscard]] constexpr Arc<T> &value() & noexcept {
        if (arc_.ctrl_ == nullptr) __builtin_trap();
        return arc_;
    }

    [[nodiscard]] constexpr const Arc<T> &value() const & noexcept {
        if (arc_.ctrl_ == nullptr) __builtin_trap();
        return arc_;
    }

    [[nodiscard]] constexpr Arc<T> &&value() && noexcept {
        if (arc_.ctrl_ == nullptr) __builtin_trap();
        return loia::move(arc_);
    }

    [[nodiscard]] constexpr const Arc<T> &&value() const && noexcept {
        if (arc_.ctrl_ == nullptr) __builtin_trap();
        return loia::move(arc_);
    }

    template <class U>
        requires(is_convertible_v<U &&, Arc<T>>)
    [[nodiscard]] Arc<T> value_or(U &&default_val) const & {
        return has_value() ? arc_ : static_cast<Arc<T>>(loia::forward<U>(default_val));
    }

    template <class U>
        requires(is_convertible_v<U &&, Arc<T>>)
    [[nodiscard]] Arc<T> value_or(U &&default_val) && {
        return has_value() ? loia::move(arc_) : static_cast<Arc<T>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Arc<T>>)
    [[nodiscard]] Arc<T> value_or_else(F &&f) const & {
        return has_value() ? arc_ : static_cast<Arc<T>>(loia::invoke(loia::forward<F>(f)));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Arc<T>>)
    [[nodiscard]] Arc<T> value_or_else(F &&f) && {
        return has_value() ? loia::move(arc_) : static_cast<Arc<T>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept { return Optional(loia::move(*this)); }

    Arc<T> &emplace(const Arc<T> &arc) noexcept {
        arc_ = arc;
        return arc_;
    }

    Arc<T> &emplace(Arc<T> &&arc) noexcept {
        arc_ = loia::move(arc);
        return arc_;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc<T> &emplace(const Arc<U> &arc) noexcept {
        arc_ = arc;
        return arc_;
    }

    template <SingleObjectType U>
        requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
    Arc<T> &emplace(Arc<U> &&arc) noexcept {
        arc_ = loia::move(arc);
        return arc_;
    }

    template <class... Args>
        requires(is_constructible_v<remove_cv_t<T>, Args...> &&
                 !(sizeof...(Args) == 1 && (detail::is_convertible_arc_v<remove_cvref_t<Args>, T> && ...)))
    Arc<T> &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, Args...>) {
        arc_ = loia::make_arc<T>(loia::forward<Args>(args)...);
        return arc_;
    }

    void reset() noexcept { arc_.release_owned(); }

    constexpr void swap(Optional &other) noexcept { arc_.swap(other.arc_); }

    [[nodiscard]] constexpr Optional<Arc<T> &> as_ref() & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<Arc<T> &>(arc_) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const Arc<T> &> as_ref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Arc<T> &>(arc_) : nullopt;
    }

    Optional<Arc<T> &> as_ref() && = delete;
    Optional<const Arc<T> &> as_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const Arc<T> &> as_cref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Arc<T> &>(arc_) : nullopt;
    }

    Optional<const Arc<T> &> as_cref() const && = delete;

    template <class F>
        requires detail::OptionalAndThenFn<F, Arc<T> &>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, Arc<T> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), arc_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const Arc<T> &>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const Arc<T> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), arc_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, Arc<T> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, Arc<T> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(arc_)) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const Arc<T> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const Arc<T> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(arc_)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, Arc<T> &>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, Arc<T> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), arc_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), arc_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const Arc<T> &>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const Arc<T> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), arc_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), arc_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, Arc<T> &&>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, Arc<T> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(arc_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(arc_));
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const Arc<T> &&>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const Arc<T> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(arc_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(arc_));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] Optional or_else(F &&f) const & {
        return has_value() ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const Arc<T> &> && ConvertibleTo<invoke_result_t<Pred, const Arc<T> &>, bool>)
    [[nodiscard]] Optional filter(Pred &&pred) const & {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), arc_))) {
            return *this;
        }
        return nullopt;
    }

    template <class Pred>
        requires(Invocable<Pred, const Arc<T> &> && ConvertibleTo<invoke_result_t<Pred, const Arc<T> &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) && {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), static_cast<const Arc<T> &>(arc_)))) {
            return loia::move(*this);
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, Arc<T> &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), arc_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Arc<T> &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), arc_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Arc<T> &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Arc<T> &>(arc_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const Arc<T> &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Arc<T> &>(arc_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] Expected<Arc<T>, decay_t<E>> ok_or(E &&err) const & {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<Arc<T>, ErrT>(in_place, arc_);
        return Expected<Arc<T>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class E>
    [[nodiscard]] constexpr Expected<Arc<T>, decay_t<E>> ok_or(E &&err) && {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<Arc<T>, ErrT>(in_place, loia::move(arc_));
        return Expected<Arc<T>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] auto ok_or_else(F &&f) const & {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<Arc<T>, ErrT>(in_place, arc_);
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<Arc<T>, ErrT>(unexpect);
        } else {
            return Expected<Arc<T>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) && {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<Arc<T>, ErrT>(in_place, loia::move(arc_));
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<Arc<T>, ErrT>(unexpect);
        } else {
            return Expected<Arc<T>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : arc_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    Arc<T> arc_{typename Arc<T>::NicheEmptyTag{}};
};

template <SingleObjectType T>
struct IsTriviallyRelocatable<Optional<Arc<T>>> : true_type {};

template <SingleObjectType T>
[[nodiscard]] inline Optional<Arc<T>> Weak<T>::upgrade() const noexcept {
    if (ctrl_ == nullptr || !ctrl_->try_retain_strong()) {
        return nullopt;
    }
    return detail::ArcAccess::adopt_retained<T>(ptr_, ctrl_);
}

// Converting Weak<U> -> Weak<T> must lock the pointee whenever U and T differ beyond
// cv-qualifiers so virtual-base pointer adjustment never dereferences a destroyed object.
template <SingleObjectType T>
template <SingleObjectType U>
    requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
inline Weak<T>::Weak(const Weak<U> &other) noexcept {
    if constexpr (SameAs<remove_cv_t<U>, remove_cv_t<T>>) {
        ptr_ = other.ptr_;
        ctrl_ = other.ctrl_;
        if (ctrl_ != nullptr) {
            ctrl_->retain_weak();
        }
    } else {
        if (auto upgraded = other.upgrade()) {
            ptr_ = static_cast<T *>(upgraded->get());
            ctrl_ = other.ctrl_;
            ctrl_->retain_weak();
        }
    }
}

template <SingleObjectType T>
template <SingleObjectType U>
    requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
inline Weak<T>::Weak(Weak<U> &&other) noexcept {
    if constexpr (SameAs<remove_cv_t<U>, remove_cv_t<T>>) {
        ptr_ = loia::exchange(other.ptr_, nullptr);
        ctrl_ = loia::exchange(other.ctrl_, nullptr);
    } else {
        if (auto upgraded = other.upgrade()) {
            ptr_ = static_cast<T *>(upgraded->get());
            ctrl_ = loia::exchange(other.ctrl_, nullptr);
            other.ptr_ = nullptr;
        } else {
            other.reset();
        }
    }
}

template <SingleObjectType T>
template <SingleObjectType U>
    requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
inline Weak<T> &Weak<T>::operator=(const Weak<U> &other) noexcept {
    if constexpr (SameAs<remove_cv_t<U>, remove_cv_t<T>>) {
        if (other.ctrl_ != nullptr) {
            other.ctrl_->retain_weak();
        }
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, other.ctrl_);
        ptr_ = other.ptr_;
        if (old_ctrl != nullptr) {
            old_ctrl->release_weak();
        }
    } else {
        Weak<T> tmp(other);
        swap(tmp);
    }
    return *this;
}

template <SingleObjectType T>
template <SingleObjectType U>
    requires(!SameAs<U, T> && is_convertible_v<U *, T *>)
inline Weak<T> &Weak<T>::operator=(Weak<U> &&other) noexcept {
    if constexpr (SameAs<remove_cv_t<U>, remove_cv_t<T>>) {
        detail::ArcControlBlock *old_ctrl = loia::exchange(ctrl_, loia::exchange(other.ctrl_, nullptr));
        ptr_ = loia::exchange(other.ptr_, nullptr);
        if (old_ctrl != nullptr) {
            old_ctrl->release_weak();
        }
    } else {
        Weak<T> tmp(loia::move(other));
        swap(tmp);
    }
    return *this;
}

template <SingleObjectType T>
template <SingleObjectType U>
    requires(is_convertible_v<U *, T *>)
[[nodiscard]] inline Arc<T> Arc<T>::from_box(Box<U> box) noexcept {
    using Block = detail::ArcBoxBlock<U>;
    void *mem = loia::alloc_bytes(sizeof(Block), alignof(Block));
    if (mem == nullptr) loia::oom_abort();
    U *raw = loia::move(box).into_raw();
    auto *block = loia::construct_at(static_cast<Block *>(mem), raw);
    return detail::ArcAccess::adopt_retained<T>(static_cast<T *>(raw), block);
}

template <SingleObjectType T>
template <SingleObjectType U>
    requires(is_convertible_v<U *, T *>)
[[nodiscard]] inline Optional<Arc<T>> Arc<T>::try_from_box(Box<U> box) noexcept {
    using Block = detail::ArcBoxBlock<U>;
    void *mem = loia::alloc_bytes(sizeof(Block), alignof(Block));
    if (mem == nullptr) return nullopt;
    U *raw = loia::move(box).into_raw();
    auto *block = loia::construct_at(static_cast<Block *>(mem), raw);
    return detail::ArcAccess::adopt_retained<T>(static_cast<T *>(raw), block);
}

template <SingleObjectType U, SingleObjectType T>
    requires requires(T *p) { static_cast<U *>(p); }
[[nodiscard]] Arc<U> static_arc_cast(const Arc<T> &arc) noexcept {
    detail::ArcControlBlock *ctrl = detail::ArcAccess::raw_ctrl(arc);
    if (ctrl != nullptr) {
        ctrl->retain_strong();
    }
    return detail::ArcAccess::adopt_retained<U>(static_cast<U *>(detail::ArcAccess::raw_ptr(arc)), ctrl);
}

template <SingleObjectType U, SingleObjectType T>
    requires requires(T *p) { static_cast<U *>(p); }
[[nodiscard]] constexpr Arc<U> static_arc_cast(Arc<T> &&arc) noexcept {
    auto [raw, ctrl] = detail::ArcAccess::release_raw(loia::move(arc));
    return detail::ArcAccess::adopt_retained<U>(static_cast<U *>(raw), ctrl);
}

template <SingleObjectType U, SingleObjectType T>
    requires requires(T *p) { static_cast<U *>(p); }
[[nodiscard]] Optional<Arc<U>> static_arc_cast(const Optional<Arc<T>> &opt) noexcept {
    if (!opt.has_value()) return nullopt;
    return loia::static_arc_cast<U>(*opt);
}

template <SingleObjectType U, SingleObjectType T>
    requires requires(T *p) { static_cast<U *>(p); }
[[nodiscard]] constexpr Optional<Arc<U>> static_arc_cast(Optional<Arc<T>> &&opt) noexcept {
    if (!opt.has_value()) return nullopt;
    return loia::static_arc_cast<U>(loia::move(*opt));
}

template <SingleObjectType U, SingleObjectType T>
    requires requires(T *p) { const_cast<U *>(p); }
[[nodiscard]] Arc<U> const_arc_cast(const Arc<T> &arc) noexcept {
    detail::ArcControlBlock *ctrl = detail::ArcAccess::raw_ctrl(arc);
    if (ctrl != nullptr) {
        ctrl->retain_strong();
    }
    return detail::ArcAccess::adopt_retained<U>(const_cast<U *>(detail::ArcAccess::raw_ptr(arc)), ctrl);
}

template <SingleObjectType U, SingleObjectType T>
    requires requires(T *p) { const_cast<U *>(p); }
[[nodiscard]] constexpr Arc<U> const_arc_cast(Arc<T> &&arc) noexcept {
    auto [raw, ctrl] = detail::ArcAccess::release_raw(loia::move(arc));
    return detail::ArcAccess::adopt_retained<U>(const_cast<U *>(raw), ctrl);
}

template <SingleObjectType U, SingleObjectType T>
    requires requires(T *p) { const_cast<U *>(p); }
[[nodiscard]] Optional<Arc<U>> const_arc_cast(const Optional<Arc<T>> &opt) noexcept {
    if (!opt.has_value()) return nullopt;
    return loia::const_arc_cast<U>(*opt);
}

template <SingleObjectType U, SingleObjectType T>
    requires requires(T *p) { const_cast<U *>(p); }
[[nodiscard]] constexpr Optional<Arc<U>> const_arc_cast(Optional<Arc<T>> &&opt) noexcept {
    if (!opt.has_value()) return nullopt;
    return loia::const_arc_cast<U>(loia::move(*opt));
}

template <SingleObjectType T, class... Args>
    requires(is_constructible_v<remove_cv_t<T>, Args...>)
[[nodiscard]] Optional<Arc<T>> try_make_arc(Args &&...args) noexcept(is_nothrow_constructible_v<remove_cv_t<T>, Args...>) {
    using Block = detail::ArcBlock<T>;
    void *mem = loia::alloc_bytes(sizeof(Block), alignof(Block));
    if (mem == nullptr) return nullopt;
    auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(Block), alignof(Block)); });
    auto *block = loia::construct_at(static_cast<Block *>(mem), loia::forward<Args>(args)...);
    guard.dismiss();
    return detail::ArcAccess::adopt_retained<T>(loia::addressof(block->storage.value), block);
}

template <SingleObjectType T, class Fn>
    requires(is_invocable_v<Fn, Weak<T>> &&
             requires(Fn &&f, Weak<T> w) { remove_cv_t<T>(loia::invoke(loia::forward<Fn>(f), loia::move(w))); })
[[nodiscard]] Optional<Arc<T>>
try_make_arc_cyclic(Fn &&fn) noexcept(noexcept(remove_cv_t<T>(loia::invoke(loia::forward<Fn>(fn), loia::declval<Weak<T>>())))) {
    using Block = detail::ArcBlock<T>;
    using Stored = typename Block::Stored;
    void *mem = loia::alloc_bytes(sizeof(Block), alignof(Block));
    if (mem == nullptr) return nullopt;
    auto *block = loia::construct_at(static_cast<Block *>(mem), typename Block::CyclicUninitTag{});
    auto guard = loia::make_defer([block]() noexcept { block->release_weak(); });
    Weak<T> weak = detail::ArcAccess::adopt_weak_retained<T>(loia::addressof(block->storage.value), block);
    ::new (static_cast<void *>(loia::addressof(block->storage.value)), detail::PlacementTag{})
        Stored(loia::invoke(loia::forward<Fn>(fn), loia::move(weak)));
    weak.reset();
    block->strong_count.store(1, MemoryOrder::Release);
    guard.dismiss();
    return detail::ArcAccess::adopt_retained<T>(loia::addressof(block->storage.value), block);
}

} // namespace loia

// === arena ===
export namespace loia {

namespace detail {

inline void arena_poison([[maybe_unused]] const void *addr, [[maybe_unused]] usize size) noexcept {
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
    if (size != 0) {
        __asan_poison_memory_region(addr, size);
    }
#endif
#elif defined(__SANITIZE_ADDRESS__)
    if (size != 0) {
        __asan_poison_memory_region(addr, size);
    }
#endif
}

inline void arena_unpoison([[maybe_unused]] const void *addr, [[maybe_unused]] usize size) noexcept {
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
    if (size != 0) {
        __asan_unpoison_memory_region(addr, size);
    }
#endif
#elif defined(__SANITIZE_ADDRESS__)
    if (size != 0) {
        __asan_unpoison_memory_region(addr, size);
    }
#endif
}

} // namespace detail

class Arena {
    struct Block {
        Block *prev = nullptr;
        usize capacity = 0;
        usize offset = 0;
        usize alloc_bytes = 0;
        bool is_dedicated = false;
    };

    struct DtorNode {
        DtorNode *prev;
        void (*dtor)(void *, usize) noexcept;
        void *obj;
        usize count;
    };

    static constexpr usize k_min_block_bytes = 256;
    static constexpr usize k_default_initial_block_bytes = 4096;
    static constexpr usize k_default_max_block_bytes = 4u * 1024u * 1024u;
    static constexpr usize k_block_align = alignof(Block) > default_align ? alignof(Block) : default_align;
    static constexpr usize k_header_size = (sizeof(Block) + k_block_align - 1) & ~(k_block_align - 1);

public:
    struct Mark {
        constexpr Mark() noexcept = default;

    private:
        friend class Arena;

        constexpr Mark(const Arena *a, u64 gen, Block *b, usize off, DtorNode *dtor, usize used) noexcept
            : arena(a), reset_gen(gen), block(b), offset(off), dtor_head(dtor), bytes_used(used) {}

        const Arena *arena = nullptr;
        u64 reset_gen = 0;
        Block *block = nullptr;
        usize offset = 0;
        DtorNode *dtor_head = nullptr;
        usize bytes_used = 0;
    };

    constexpr Arena() noexcept = default;

    explicit inline Arena(usize initial_block_bytes, usize max_block_bytes = k_default_max_block_bytes) noexcept
        : initial_block_bytes_(initial_block_bytes < k_min_block_bytes ? k_min_block_bytes : initial_block_bytes),
          max_block_bytes_(max_block_bytes < initial_block_bytes_ ? initial_block_bytes_ : max_block_bytes),
          next_block_bytes_(initial_block_bytes_) {}

    Arena(const Arena &) = delete;
    Arena &operator=(const Arena &) = delete;

    inline Arena(Arena &&other) noexcept
        : head_(loia::exchange(other.head_, nullptr)), free_blocks_(loia::exchange(other.free_blocks_, nullptr)),
          dtor_head_(loia::exchange(other.dtor_head_, nullptr)), bytes_used_(loia::exchange(other.bytes_used_, 0)),
          bytes_reserved_(loia::exchange(other.bytes_reserved_, 0)), initial_block_bytes_(other.initial_block_bytes_),
          max_block_bytes_(other.max_block_bytes_), next_block_bytes_(loia::exchange(other.next_block_bytes_, other.initial_block_bytes_)) {
        ++other.reset_gen_;
    }

    inline Arena &operator=(Arena &&other) noexcept {
        if (this != loia::addressof(other)) {
            release();
            head_ = loia::exchange(other.head_, nullptr);
            free_blocks_ = loia::exchange(other.free_blocks_, nullptr);
            dtor_head_ = loia::exchange(other.dtor_head_, nullptr);
            bytes_used_ = loia::exchange(other.bytes_used_, 0);
            bytes_reserved_ = loia::exchange(other.bytes_reserved_, 0);
            initial_block_bytes_ = other.initial_block_bytes_;
            max_block_bytes_ = other.max_block_bytes_;
            next_block_bytes_ = loia::exchange(other.next_block_bytes_, other.initial_block_bytes_);
            ++other.reset_gen_;
        }
        return *this;
    }

    inline ~Arena() noexcept { release(); }

    inline void swap(Arena &other) noexcept {
        loia::swap(head_, other.head_);
        loia::swap(free_blocks_, other.free_blocks_);
        loia::swap(dtor_head_, other.dtor_head_);
        loia::swap(bytes_used_, other.bytes_used_);
        loia::swap(bytes_reserved_, other.bytes_reserved_);
        loia::swap(initial_block_bytes_, other.initial_block_bytes_);
        loia::swap(max_block_bytes_, other.max_block_bytes_);
        loia::swap(next_block_bytes_, other.next_block_bytes_);
        ++reset_gen_;
        ++other.reset_gen_;
    }

    [[nodiscard]] inline void *try_alloc(usize bytes, usize align = default_align) noexcept [[clang::lifetimebound]] {
        if (bytes == 0 || !is_power_of_two(align)) return nullptr;

        if (head_ != nullptr) {
            if (void *ptr = try_bump(*head_, bytes, align); ptr != nullptr) {
                return ptr;
            }
        }

        const usize max_pad = align > k_block_align ? (align - k_block_align) : 0;
        if (bytes > (~usize(0)) - max_pad) return nullptr;
        const usize needed = bytes + max_pad;

        Block *blk = acquire_block(needed);
        if (blk == nullptr) return nullptr;
        blk->prev = head_;
        head_ = blk;
        void *ptr = try_bump(*blk, bytes, align);
        detail::debug_assert(ptr != nullptr);
        return ptr;
    }

    [[nodiscard]] inline void *alloc(usize bytes, usize align = default_align) noexcept [[clang::lifetimebound]] {
        detail::debug_assert(is_power_of_two(align));
        if (bytes == 0) return nullptr;
        void *ptr = try_alloc(bytes, align);
        if (ptr == nullptr) loia::oom_abort();
        return ptr;
    }

    [[nodiscard]] inline void *try_alloc_zeroed(usize bytes, usize align = default_align) noexcept [[clang::lifetimebound]] {
        void *ptr = try_alloc(bytes, align);
        if (ptr != nullptr) {
            loia::mem_set(ptr, 0, bytes);
        }
        return ptr;
    }

    [[nodiscard]] inline void *alloc_zeroed(usize bytes, usize align = default_align) noexcept [[clang::lifetimebound]] {
        void *ptr = alloc(bytes, align);
        if (ptr != nullptr) {
            loia::mem_set(ptr, 0, bytes);
        }
        return ptr;
    }

    template <class T, class... Args>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<T, Args...>)
    [[nodiscard]] T *try_make(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) [[clang::lifetimebound]] {
        if constexpr (is_trivially_destructible_v<T>) {
            void *mem = try_alloc(sizeof(T), alignof(T));
            if (mem == nullptr) return nullptr;
            return loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
        } else {
            const Mark before = mark();
            void *node_mem = try_alloc(sizeof(DtorNode), alignof(DtorNode));
            if (node_mem == nullptr) return nullptr;
            void *mem = try_alloc(sizeof(T), alignof(T));
            if (mem == nullptr) {
                rewind(before);
                return nullptr;
            }
            auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
            T *obj = loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
            DtorNode *node =
                loia::construct_at(static_cast<DtorNode *>(node_mem), DtorNode{dtor_head_, &destroy_one<T>, static_cast<void *>(obj), 1});
            dtor_head_ = node;
            unwind.dismiss();
            return obj;
        }
    }

    template <class T, class... Args>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_constructible_v<T, Args...>)
    [[nodiscard]] T *make(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) [[clang::lifetimebound]] {
        if constexpr (is_trivially_destructible_v<T>) {
            void *mem = alloc(sizeof(T), alignof(T));
            return loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
        } else {
            const Mark before = mark();
            void *node_mem = alloc(sizeof(DtorNode), alignof(DtorNode));
            void *mem = alloc(sizeof(T), alignof(T));
            auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
            T *obj = loia::construct_at(static_cast<T *>(mem), loia::forward<Args>(args)...);
            DtorNode *node =
                loia::construct_at(static_cast<DtorNode *>(node_mem), DtorNode{dtor_head_, &destroy_one<T>, static_cast<void *>(obj), 1});
            dtor_head_ = node;
            unwind.dismiss();
            return obj;
        }
    }

    template <class T>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_default_constructible_v<T>)
    [[nodiscard]] Span<T> alloc_array(usize count) noexcept(is_nothrow_default_constructible_v<T>) [[clang::lifetimebound]] {
        if (count == 0) return Span<T>{};
        if (count > (~usize(0)) / sizeof(T)) loia::oom_abort();

        if constexpr (is_trivially_destructible_v<T>) {
            if constexpr (is_arithmetic_v<T> || is_enum_v<T> || is_pointer_v<T> || is_null_pointer_v<T>) {
                void *mem = alloc_zeroed(count * sizeof(T), alignof(T));
                return Span<T>(static_cast<T *>(mem), count);
            } else if constexpr (is_nothrow_default_constructible_v<T>) {
                void *mem = alloc(count * sizeof(T), alignof(T));
                T *arr = static_cast<T *>(mem);
                for (usize i = 0; i < count; ++i) {
                    loia::construct_at(arr + i);
                }
                return Span<T>(arr, count);
            } else {
                const Mark before = mark();
                void *mem = alloc(count * sizeof(T), alignof(T));
                auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
                T *arr = static_cast<T *>(mem);
                for (usize i = 0; i < count; ++i) {
                    loia::construct_at(arr + i);
                }
                unwind.dismiss();
                return Span<T>(arr, count);
            }
        } else {
            const Mark before = mark();
            void *first_node_mem = alloc(sizeof(DtorNode), alignof(DtorNode));
            auto *arr = static_cast<T *>(alloc(count * sizeof(T), alignof(T)));

            auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
            DtorNode *run_node = nullptr;
            for (usize i = 0; i < count; ++i) {
                DtorNode *const head_before = dtor_head_;
                const u64 epoch_before = mark_epoch_;
                loia::construct_at(arr + i);
                if (run_node != nullptr && dtor_head_ == head_before && mark_epoch_ == epoch_before) {
                    ++run_node->count;
                } else {
                    void *node_mem =
                        (first_node_mem != nullptr) ? loia::exchange(first_node_mem, nullptr) : alloc(sizeof(DtorNode), alignof(DtorNode));
                    run_node = loia::construct_at(static_cast<DtorNode *>(node_mem),
                                                  DtorNode{dtor_head_, &destroy_array<T>, static_cast<void *>(arr + i), 1});
                    dtor_head_ = run_node;
                }
            }
            unwind.dismiss();
            return Span<T>(arr, count);
        }
    }

    template <class T>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_trivially_default_constructible_v<T> &&
                 is_trivially_destructible_v<T>)
    [[nodiscard]] Span<T> alloc_array_uninit(usize count) noexcept [[clang::lifetimebound]] {
        if (count == 0) return Span<T>{};
        if (count > (~usize(0)) / sizeof(T)) loia::oom_abort();
        void *mem = alloc(count * sizeof(T), alignof(T));
        return Span<T>(static_cast<T *>(mem), count);
    }

    template <class T>
        requires(!is_reference_v<T> && !is_void_v<T> && !is_array_v<T> && is_copy_constructible_v<T>)
    [[nodiscard]] Span<T> copy_slice(Span<const T> src) noexcept(is_nothrow_copy_constructible_v<T>) [[clang::lifetimebound]] {
        const usize count = src.size();
        if (count == 0) return Span<T>{};
        if (count > (~usize(0)) / sizeof(T)) loia::oom_abort();

        if constexpr (is_trivially_copyable_v<T>) {
            void *mem = alloc(count * sizeof(T), alignof(T));
            loia::mem_copy(mem, src.data(), count * sizeof(T));
            return Span<T>(static_cast<T *>(mem), count);
        } else if constexpr (is_trivially_destructible_v<T>) {
            if constexpr (is_nothrow_copy_constructible_v<T>) {
                void *mem = alloc(count * sizeof(T), alignof(T));
                T *arr = static_cast<T *>(mem);
                for (usize i = 0; i < count; ++i) {
                    loia::construct_at(arr + i, src[i]);
                }
                return Span<T>(arr, count);
            } else {
                const Mark before = mark();
                void *mem = alloc(count * sizeof(T), alignof(T));
                auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
                T *arr = static_cast<T *>(mem);
                for (usize i = 0; i < count; ++i) {
                    loia::construct_at(arr + i, src[i]);
                }
                unwind.dismiss();
                return Span<T>(arr, count);
            }
        } else {
            const Mark before = mark();
            void *first_node_mem = alloc(sizeof(DtorNode), alignof(DtorNode));
            auto *arr = static_cast<T *>(alloc(count * sizeof(T), alignof(T)));

            auto unwind = loia::make_defer([this, before]() noexcept { rewind(before); });
            DtorNode *run_node = nullptr;
            for (usize i = 0; i < count; ++i) {
                DtorNode *const head_before = dtor_head_;
                const u64 epoch_before = mark_epoch_;
                loia::construct_at(arr + i, src[i]);
                if (run_node != nullptr && dtor_head_ == head_before && mark_epoch_ == epoch_before) {
                    ++run_node->count;
                } else {
                    void *node_mem =
                        (first_node_mem != nullptr) ? loia::exchange(first_node_mem, nullptr) : alloc(sizeof(DtorNode), alignof(DtorNode));
                    run_node = loia::construct_at(static_cast<DtorNode *>(node_mem),
                                                  DtorNode{dtor_head_, &destroy_array<T>, static_cast<void *>(arr + i), 1});
                    dtor_head_ = run_node;
                }
            }
            unwind.dismiss();
            return Span<T>(arr, count);
        }
    }

    [[nodiscard]] inline StrView copy_str(StrView s) noexcept [[clang::lifetimebound]] {
        if (s.empty()) return StrView("", 0);
        const char *dst = copy_cstr(s);
        return StrView(dst, s.size());
    }

    [[nodiscard]] inline const char *copy_cstr(StrView s) noexcept [[clang::lifetimebound]] {
        const usize n = s.size();
        if (n == (~usize(0))) loia::oom_abort();
        auto *dst = static_cast<char *>(alloc(n + 1, alignof(char)));
        if (n != 0) {
            loia::mem_copy(dst, s.data(), n);
        }
        dst[n] = '\0';
        return dst;
    }

    [[nodiscard]] inline Mark mark() const noexcept {
        ++mark_epoch_;
        return Mark{this, reset_gen_, head_, head_ ? head_->offset : 0, dtor_head_, bytes_used_};
    }

    inline void rewind(Mark m) noexcept {
        detail::debug_assert(m.arena == this);
        detail::debug_assert(m.reset_gen == reset_gen_);
        detail::debug_assert(m.bytes_used <= bytes_used_);
        rewind_impl(m.block, m.offset, m.dtor_head, m.bytes_used);
    }

    inline void reset() noexcept {
        rewind_impl(nullptr, 0, nullptr, 0);
        ++reset_gen_;
    }

    inline void release() noexcept {
        run_dtors_to(nullptr);

        while (head_ != nullptr) {
            Block *blk = head_;
            head_ = blk->prev;
            free_block(blk);
        }
        while (free_blocks_ != nullptr) {
            Block *blk = free_blocks_;
            free_blocks_ = blk->prev;
            free_block(blk);
        }

        bytes_used_ = 0;
        bytes_reserved_ = 0;
        next_block_bytes_ = initial_block_bytes_;
        ++reset_gen_;
    }

    [[nodiscard]] inline usize bytes_used() const noexcept { return bytes_used_; }

    [[nodiscard]] inline usize bytes_reserved() const noexcept { return bytes_reserved_; }

private:
    static constexpr bool is_power_of_two(usize x) noexcept { return x != 0 && (x & (x - 1)) == 0; }

    static inline u8 *block_payload(Block *blk) noexcept { return reinterpret_cast<u8 *>(blk) + k_header_size; }

    template <class T>
    static void destroy_one(void *p, usize) noexcept {
        loia::destroy_at(static_cast<T *>(p));
    }

    template <class T>
    static void destroy_array(void *p, usize count) noexcept {
        T *arr = static_cast<T *>(p);
        for (usize i = count; i > 0; --i) {
            loia::destroy_at(arr + (i - 1));
        }
    }

    inline void run_dtors_to(DtorNode *target) noexcept {
        while (dtor_head_ != target) {
            DtorNode *node = dtor_head_;
            dtor_head_ = node->prev;
            node->dtor(node->obj, node->count);
        }
    }

    inline void rewind_impl(Block *target_block, usize target_offset, DtorNode *target_dtor, usize target_used) noexcept {
        // Destructors must run before any arena memory is poisoned or freed.
        run_dtors_to(target_dtor);

        while (head_ != target_block) {
            detail::debug_assert(head_ != nullptr);
            Block *blk = head_;
            head_ = blk->prev;
            if (blk->is_dedicated) {
                free_block(blk);
            } else {
                if (blk->offset > 0) {
                    usize poison_end = (blk->offset + 7) & ~usize(7);
                    if (poison_end > blk->capacity) poison_end = blk->capacity;
                    detail::arena_poison(block_payload(blk), poison_end);
                    blk->offset = 0;
                }
                blk->prev = free_blocks_;
                free_blocks_ = blk;
            }
        }

        if (head_ != nullptr) {
            detail::debug_assert(target_offset <= head_->offset);
            if (head_->offset > target_offset) {
                // Round poison end up to ASan's 8-byte granule so partial-granule tail bytes are re-poisoned.
                usize poison_end = (head_->offset + 7) & ~usize(7);
                if (poison_end > head_->capacity) poison_end = head_->capacity;
                detail::arena_poison(block_payload(head_) + target_offset, poison_end - target_offset);
                head_->offset = target_offset;
            }
        } else {
            detail::debug_assert(target_offset == 0);
        }

        bytes_used_ = target_used;
    }

    inline void free_block(Block *blk) noexcept {
        detail::arena_unpoison(block_payload(blk), blk->capacity);
        bytes_reserved_ -= blk->capacity;
        const usize alloc_size = blk->alloc_bytes;
        loia::free_bytes(blk, alloc_size, k_block_align);
    }

    [[nodiscard]] inline void *try_bump(Block &blk, usize bytes, usize align) noexcept {
        const uptr base_addr = reinterpret_cast<uptr>(block_payload(&blk));
        const uptr cur = base_addr + blk.offset;
        const uptr mask = static_cast<uptr>(align - 1);
        if (cur > (~uptr(0)) - mask) return nullptr;
        const uptr aligned = (cur + mask) & ~mask;
        const usize pad = static_cast<usize>(aligned - cur);
        const usize rem = blk.capacity - blk.offset;
        if (pad > rem || bytes > rem - pad) return nullptr;

        blk.offset += pad + bytes;
        bytes_used_ += pad + bytes;
        void *ptr = reinterpret_cast<void *>(aligned);
        detail::arena_unpoison(ptr, bytes);
        return ptr;
    }

    [[nodiscard]] inline Block *acquire_block(usize needed) noexcept {
        for (Block **pp = &free_blocks_; *pp != nullptr; pp = &(*pp)->prev) {
            if ((*pp)->capacity >= needed) {
                Block *blk = *pp;
                *pp = blk->prev;
                blk->prev = nullptr;
                blk->offset = 0;
                return blk;
            }
        }

        const bool oversized = needed > next_block_bytes_ || needed > max_block_bytes_;
        usize cap = oversized ? needed : next_block_bytes_;
        // Keep payload capacity 8-byte aligned so ASan shadow granules cover the entire block cleanly.
        if (cap <= (~usize(0)) - 7) {
            cap = (cap + 7) & ~usize(7);
        }
        if (cap > (~usize(0)) - k_header_size) return nullptr;
        const usize total_bytes = k_header_size + cap;

        void *raw = loia::alloc_bytes(total_bytes, k_block_align);
        if (raw == nullptr) return nullptr;

        Block *blk = loia::construct_at(static_cast<Block *>(raw));
        blk->prev = nullptr;
        blk->capacity = cap;
        blk->offset = 0;
        blk->alloc_bytes = total_bytes;
        blk->is_dedicated = oversized;

        detail::arena_poison(block_payload(blk), blk->capacity);
        bytes_reserved_ += blk->capacity;

        if (!oversized) {
            if (next_block_bytes_ >= max_block_bytes_ || next_block_bytes_ > max_block_bytes_ / 2) {
                next_block_bytes_ = max_block_bytes_;
            } else {
                next_block_bytes_ *= 2;
            }
        }

        return blk;
    }

    Block *head_ = nullptr;
    Block *free_blocks_ = nullptr;
    DtorNode *dtor_head_ = nullptr;
    usize bytes_used_ = 0;
    usize bytes_reserved_ = 0;
    usize initial_block_bytes_ = k_default_initial_block_bytes;
    usize max_block_bytes_ = k_default_max_block_bytes;
    usize next_block_bytes_ = k_default_initial_block_bytes;
    u64 reset_gen_ = 0;
    mutable u64 mark_epoch_ = 0;
};

inline void swap(Arena &lhs, Arena &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<Arena> : true_type {};

struct [[nodiscard]] ArenaScope {
    explicit inline ArenaScope(Arena &arena) noexcept : arena_(&arena), saved_(arena.mark()) {}

    ArenaScope(const ArenaScope &) = delete;
    ArenaScope &operator=(const ArenaScope &) = delete;
    ArenaScope(ArenaScope &&) = delete;
    ArenaScope &operator=(ArenaScope &&) = delete;

    inline ~ArenaScope() noexcept { arena_->rewind(saved_); }

private:
    Arena *arena_;
    Arena::Mark saved_;
};

} // namespace loia

// === offset_allocator ===
export namespace loia {

struct OffsetAllocator;

struct OffsetAlloc {
    [[nodiscard]] constexpr u32 offset() const noexcept { return offset_; }

    friend constexpr bool operator==(const OffsetAlloc &, const OffsetAlloc &) noexcept = default;

private:
    friend struct OffsetAllocator;
    friend class Optional<OffsetAlloc>;

    static constexpr u32 k_invalid_metadata = 0xffffffffu;

    constexpr OffsetAlloc() noexcept = default;

    constexpr OffsetAlloc(u32 offset, u32 metadata) noexcept : offset_(offset), metadata_(metadata) {}

    [[nodiscard]] constexpr bool is_niche_empty() const noexcept { return metadata_ == k_invalid_metadata; }

    u32 offset_ = k_invalid_metadata;
    u32 metadata_ = k_invalid_metadata;
};

// Niche-optimized Optional<OffsetAlloc> reusing metadata_ == k_invalid_metadata (sizeof == 8).
template <>
class Optional<OffsetAlloc> {
    template <class U>
    friend class Optional;

public:
    using value_type = OffsetAlloc;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() noexcept = default;

    constexpr Optional(const OffsetAlloc &val) noexcept : val_(val) {}

    constexpr explicit Optional(InPlaceT, const OffsetAlloc &val) noexcept : val_(val) {}

    constexpr Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    constexpr Optional &operator=(const OffsetAlloc &val) noexcept {
        val_ = val;
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return !val_.is_niche_empty(); }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return has_value(); }

    [[nodiscard]] constexpr OffsetAlloc *operator->() noexcept {
        detail::debug_assert(has_value());
        return loia::addressof(val_);
    }

    [[nodiscard]] constexpr const OffsetAlloc *operator->() const noexcept {
        detail::debug_assert(has_value());
        return loia::addressof(val_);
    }

    [[nodiscard]] constexpr OffsetAlloc &operator*() & noexcept {
        detail::debug_assert(has_value());
        return val_;
    }

    [[nodiscard]] constexpr const OffsetAlloc &operator*() const & noexcept {
        detail::debug_assert(has_value());
        return val_;
    }

    [[nodiscard]] constexpr OffsetAlloc &&operator*() && noexcept {
        detail::debug_assert(has_value());
        return loia::move(val_);
    }

    [[nodiscard]] constexpr const OffsetAlloc &&operator*() const && noexcept {
        detail::debug_assert(has_value());
        return loia::move(val_);
    }

    [[nodiscard]] constexpr OffsetAlloc &value() & noexcept {
        if (!has_value()) __builtin_trap();
        return val_;
    }

    [[nodiscard]] constexpr const OffsetAlloc &value() const & noexcept {
        if (!has_value()) __builtin_trap();
        return val_;
    }

    [[nodiscard]] constexpr OffsetAlloc &&value() && noexcept {
        if (!has_value()) __builtin_trap();
        return loia::move(val_);
    }

    [[nodiscard]] constexpr const OffsetAlloc &&value() const && noexcept {
        if (!has_value()) __builtin_trap();
        return loia::move(val_);
    }

    template <class U>
        requires(is_convertible_v<U &&, OffsetAlloc>)
    [[nodiscard]] constexpr OffsetAlloc value_or(U &&default_val) const
        noexcept(noexcept(static_cast<OffsetAlloc>(loia::forward<U>(default_val)))) {
        return has_value() ? val_ : static_cast<OffsetAlloc>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, OffsetAlloc>)
    [[nodiscard]] constexpr OffsetAlloc value_or_else(F &&f) const {
        return has_value() ? val_ : static_cast<OffsetAlloc>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        reset();
        return out;
    }

    constexpr OffsetAlloc &emplace(const OffsetAlloc &val) noexcept {
        val_ = val;
        return val_;
    }

    constexpr void reset() noexcept { val_ = OffsetAlloc{}; }

    constexpr void swap(Optional &other) noexcept { loia::swap(val_, other.val_); }

    [[nodiscard]] constexpr Optional<OffsetAlloc &> as_ref() & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<OffsetAlloc &>(val_) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const OffsetAlloc &> as_ref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const OffsetAlloc &>(val_) : nullopt;
    }

    Optional<OffsetAlloc &> as_ref() && = delete;
    Optional<const OffsetAlloc &> as_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const OffsetAlloc &> as_cref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const OffsetAlloc &>(val_) : nullopt;
    }

    Optional<const OffsetAlloc &> as_cref() const && = delete;

    template <class F>
        requires detail::OptionalAndThenFn<F, OffsetAlloc &>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, OffsetAlloc &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), val_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const OffsetAlloc &>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const OffsetAlloc &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), val_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, OffsetAlloc &&>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, OffsetAlloc &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(val_)) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const OffsetAlloc &&>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const OffsetAlloc &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(val_)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, OffsetAlloc &>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, OffsetAlloc &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), val_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), val_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const OffsetAlloc &>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const OffsetAlloc &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), val_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), val_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, OffsetAlloc &&>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, OffsetAlloc &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(val_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(val_));
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const OffsetAlloc &&>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const OffsetAlloc &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(val_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(val_));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) const {
        return has_value() ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const OffsetAlloc &> && ConvertibleTo<invoke_result_t<Pred, const OffsetAlloc &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) const {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), val_))) {
            return *this;
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, OffsetAlloc &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), val_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const OffsetAlloc &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), val_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const OffsetAlloc &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const OffsetAlloc &>(val_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const OffsetAlloc &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const OffsetAlloc &>(val_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] constexpr Expected<OffsetAlloc, decay_t<E>> ok_or(E &&err) const {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<OffsetAlloc, ErrT>(in_place, val_);
        return Expected<OffsetAlloc, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) const {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<OffsetAlloc, ErrT>(in_place, val_);
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<OffsetAlloc, ErrT>(unexpect);
        } else {
            return Expected<OffsetAlloc, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : val_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    OffsetAlloc val_{};
};

static_assert(sizeof(Optional<OffsetAlloc>) == sizeof(OffsetAlloc), "Optional<OffsetAlloc> must be niche-optimized to 8 bytes");
static_assert(is_trivially_copyable_v<Optional<OffsetAlloc>>, "Optional<OffsetAlloc> must be trivially copyable");

struct OffsetAllocReport {
    u32 total_free_space = 0;
    u32 largest_free_region = 0;
};

struct OffsetAllocFullReport {
    struct Region {
        u32 size = 0;
        u32 count = 0;
    };

    Region free_regions[256]{};
};

// O(1) two-level segregated float-bin suballocator (32 exponent top bins x 8 linear leaf bins).
// Capacities above k_max_size are clamped to k_max_size (the largest size exactly representable
// by the 256 float bins without rounding into an unreachable bin). When the node pool is full
// (free_count_ == 0) on a split, allocate() hands out the entire unsplit block so max_allocs
// simultaneous live allocations remain possible and allocation_size() + total_free_space == capacity().
struct OffsetAllocator {
    static constexpr u32 k_max_size = 0xf0000000u;

    OffsetAllocator() noexcept = default;
    explicit OffsetAllocator(u32 size, u32 max_allocs = 128u * 1024u) noexcept;

    OffsetAllocator(const OffsetAllocator &) = delete;
    OffsetAllocator &operator=(const OffsetAllocator &) = delete;

    OffsetAllocator(OffsetAllocator &&other) noexcept;
    OffsetAllocator &operator=(OffsetAllocator &&other) noexcept;

    ~OffsetAllocator() noexcept;

    void reset() noexcept;

    [[nodiscard]] Optional<OffsetAlloc> allocate(u32 size) noexcept;
    void free(OffsetAlloc alloc) noexcept;

    [[nodiscard]] u32 allocation_size(OffsetAlloc alloc) const noexcept;
    [[nodiscard]] OffsetAllocReport storage_report() const noexcept;
    [[nodiscard]] OffsetAllocFullReport storage_report_full() const noexcept;

    [[nodiscard]] constexpr u32 capacity() const noexcept { return size_; }

    [[nodiscard]] constexpr u32 max_allocs() const noexcept { return max_allocs_; }

private:
    struct Node;

    static constexpr u32 k_num_top_bins = 32;
    static constexpr u32 k_bins_per_leaf = 8;
    static constexpr u32 k_top_bins_index_shift = 3;
    static constexpr u32 k_leaf_bins_index_mask = 0x7u;
    static constexpr u32 k_num_leaf_bins = k_num_top_bins * k_bins_per_leaf;
    static constexpr u32 k_unused = OffsetAlloc::k_invalid_metadata;

    u32 insert_node_into_bin(u32 size, u32 data_offset) noexcept;
    void remove_node_from_bin(u32 node_index) noexcept;
    void release_storage() noexcept;

    u32 size_ = 0;
    u32 max_allocs_ = 0;
    u32 free_storage_ = 0;
    u32 used_bins_top_ = 0;
    u32 free_count_ = 0;
    u8 used_bins_[k_num_top_bins]{};
    u32 bin_indices_[k_num_leaf_bins]{};
    Node *nodes_ = nullptr;
    u32 *free_nodes_ = nullptr;
};

template <>
struct IsTriviallyRelocatable<OffsetAllocator> : true_type {};

} // namespace loia

// === dyn ===
export namespace loia {

// Unsized-like tag wrapper for fat-pointer trait objects (e.g. loia::Box<loia::Dyn<MyTrait>>).
template <class Trait>
struct Dyn {
    using trait_type = Trait;

    Dyn() = delete;
};

namespace detail {

template <class T>
inline constexpr bool is_dyn_v = false;

template <class Trait>
inline constexpr bool is_dyn_v<Dyn<Trait>> = true;

} // namespace detail

// A trait defines a trivially destructible VTable struct (with `template <class T> static consteval VTable make() noexcept`)
// and a stateless, trivially copyable/destructible, non-final Interface struct whose deducing-this methods forward through
// `self.vtable()` and `self.data()`.
template <class Trait>
concept DynTrait = SingleObjectType<Trait> && !is_const_v<Trait> && !is_volatile_v<Trait> && !detail::is_dyn_v<Trait> &&
                   requires {
                       typename Trait::VTable;
                       typename Trait::Interface;
                   } && is_trivially_destructible_v<typename Trait::VTable> && is_class_v<typename Trait::Interface> &&
                   !is_final_v<typename Trait::Interface> && detail::is_stateless_empty_v<typename Trait::Interface>;

// Constraint for mutating methods on a Trait::Interface (`this DynMutable auto &&self`).
template <class Self>
concept DynMutable = !remove_cvref_t<Self>::is_const;

template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
class DynRef;

namespace detail {

template <class T>
inline constexpr bool is_dyn_handle_v = false;

template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
inline constexpr bool is_dyn_handle_v<DynRef<Trait>> = true;

template <DynTrait Trait>
inline constexpr bool is_dyn_handle_v<Box<Dyn<Trait>>> = true;

} // namespace detail

template <class T, class Trait>
concept DynImpl = DynTrait<Trait> && SingleObjectType<T> && !is_const_v<T> && !is_volatile_v<T> && !detail::is_dyn_v<T> &&
                  !detail::is_dyn_handle_v<T> && requires {
                      { Trait::VTable::template make<T>() } -> SameAs<typename Trait::VTable>;
                  };

namespace detail {

template <DynTrait Trait, class T>
    requires DynImpl<T, Trait>
inline constexpr typename Trait::VTable dyn_vtable_v = Trait::VTable::template make<T>();

template <DynTrait Trait>
struct DynBoxVTable {
    // Methods vtable at offset 0 so reborrowing Box<Dyn<Trait>> -> DynRef<[const] Trait> needs zero offset adjustment.
    typename Trait::VTable methods;
    void (*destroy)(void *) noexcept;
};

template <class T>
void dyn_box_destroy(void *p) noexcept {
    static_assert(is_nothrow_destructible_v<T>, "loia::Box<loia::Dyn<...>> forbids throwing destructors");
    auto *obj = static_cast<T *>(p);
    loia::destroy_at(obj);
    loia::free_bytes(obj, sizeof(T), alignof(T));
}

template <DynTrait Trait, class T>
    requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
inline constexpr DynBoxVTable<Trait> dyn_box_vtable_v{
    Trait::VTable::template make<T>(),
    &dyn_box_destroy<T>,
};

template <class View>
struct DynArrowProxy {
    View view;

    constexpr View *operator->() noexcept { return loia::addressof(view); }
};

} // namespace detail

// Non-null, trivially copyable 16-byte fat pointer view over any type implementing Trait.
// Use DynRef<const Trait> for read-only views and DynRef<Trait> for mutable views.
template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
class DynRef : public remove_const_t<Trait>::Interface {
    template <class OtherTrait>
        requires DynTrait<remove_const_t<OtherTrait>> && (!is_volatile_v<OtherTrait>)
    friend class DynRef;
    friend class Optional<DynRef<Trait>>;
    friend struct Box<Dyn<remove_const_t<Trait>>>;

public:
    using trait_type = remove_const_t<Trait>;
    using vtable_type = typename trait_type::VTable;
    static constexpr bool is_const = is_const_v<Trait>;
    using data_ptr_type = conditional_t<is_const, const void *, void *>;

    DynRef() = delete;

    constexpr DynRef(const DynRef &) noexcept = default;
    constexpr DynRef &operator=(const DynRef &) noexcept = default;

    template <class T>
        requires(!is_const && DynImpl<T, trait_type>)
    constexpr DynRef(T &obj [[clang::lifetimebound]]) noexcept
        : data_(loia::addressof(obj)), vtable_(&detail::dyn_vtable_v<trait_type, T>) {}

    template <class T>
        requires(is_const && DynImpl<T, trait_type>)
    constexpr DynRef(const T &obj [[clang::lifetimebound]]) noexcept
        : data_(loia::addressof(obj)), vtable_(&detail::dyn_vtable_v<trait_type, T>) {}

    template <class T>
        requires(is_const && DynImpl<T, trait_type>)
    DynRef(const T &&) = delete;

    // Supports qualification conversion (DynRef<T> -> DynRef<const T>) and supertrait upcast
    // whenever SubTrait::VTable inherits publicly and unambiguously from BaseTrait::VTable.
    template <class OtherTrait>
        requires(!SameAs<OtherTrait, Trait> && (is_const || !is_const_v<OtherTrait>) &&
                 (SameAs<trait_type, remove_const_t<OtherTrait>> ||
                  is_convertible_v<const typename remove_const_t<OtherTrait>::VTable *, const vtable_type *>) )
    constexpr DynRef(DynRef<OtherTrait> other) noexcept : data_(other.data()), vtable_(static_cast<const vtable_type *>(other.vtable())) {}

    [[nodiscard]] static constexpr DynRef from_raw(data_ptr_type data, const vtable_type *vtable) noexcept {
        detail::debug_assert(data != nullptr && vtable != nullptr);
        return DynRef(data, vtable);
    }

    [[nodiscard]] constexpr data_ptr_type data() const noexcept {
        detail::debug_assert(vtable_ != nullptr);
        return data_;
    }

    [[nodiscard]] constexpr const vtable_type *vtable() const noexcept {
        detail::debug_assert(vtable_ != nullptr);
        return vtable_;
    }

    constexpr void swap(DynRef &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(vtable_, other.vtable_);
    }

private:
    struct NicheEmptyTag {};

    constexpr explicit DynRef(NicheEmptyTag) noexcept : data_(nullptr), vtable_(nullptr) {}

    constexpr DynRef(data_ptr_type data, const vtable_type *vtable) noexcept : data_(data), vtable_(vtable) {}

    data_ptr_type data_;
    const vtable_type *vtable_;
};

template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
constexpr void swap(DynRef<Trait> &lhs, DynRef<Trait> &rhs) noexcept {
    lhs.swap(rhs);
}

// Niche-optimized Optional<DynRef<[const] Trait>> reusing vtable_ == nullptr (sizeof == 2 * sizeof(void *)).
template <class Trait>
    requires DynTrait<remove_const_t<Trait>> && (!is_volatile_v<Trait>)
class Optional<DynRef<Trait>> {
    template <class U>
    friend class Optional;

public:
    using value_type = DynRef<Trait>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    constexpr Optional(const Optional &) noexcept = default;
    constexpr Optional(Optional &&) noexcept = default;
    constexpr Optional &operator=(const Optional &) noexcept = default;
    constexpr Optional &operator=(Optional &&) noexcept = default;
    constexpr ~Optional() noexcept = default;

    constexpr Optional(DynRef<Trait> ref) noexcept : ref_(ref) {}

    constexpr explicit Optional(InPlaceT, DynRef<Trait> ref) noexcept : ref_(ref) {}

    template <class OtherTrait>
        requires(!SameAs<OtherTrait, Trait> && is_convertible_v<DynRef<OtherTrait>, DynRef<Trait>>)
    constexpr Optional(Optional<DynRef<OtherTrait>> other) noexcept
        : ref_(other.has_value() ? DynRef<Trait>(*other) : DynRef<Trait>(typename DynRef<Trait>::NicheEmptyTag{})) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, NullOptT> && !SameAs<remove_cvref_t<U>, InPlaceT> &&
                 !SameAs<remove_cvref_t<U>, DynRef<Trait>> && is_convertible_v<U &&, DynRef<Trait>>)
    constexpr Optional(U &&u [[clang::lifetimebound]]) noexcept(is_nothrow_constructible_v<DynRef<Trait>, U &&>)
        : ref_(loia::forward<U>(u)) {}

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, NullOptT> && !SameAs<remove_cvref_t<U>, InPlaceT> &&
                 !SameAs<remove_cvref_t<U>, DynRef<Trait>> && is_constructible_v<DynRef<Trait>, U &&>)
    constexpr explicit Optional(InPlaceT, U &&u [[clang::lifetimebound]]) noexcept(is_nothrow_constructible_v<DynRef<Trait>, U &&>)
        : ref_(loia::forward<U>(u)) {}

    constexpr Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    constexpr Optional &operator=(DynRef<Trait> ref) noexcept {
        ref_ = ref;
        return *this;
    }

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, Optional> && !SameAs<remove_cvref_t<U>, NullOptT> &&
                 !SameAs<remove_cvref_t<U>, DynRef<Trait>> && is_convertible_v<U &&, DynRef<Trait>>)
    constexpr Optional &operator=(U &&u [[clang::lifetimebound]]) noexcept(is_nothrow_constructible_v<DynRef<Trait>, U &&>) {
        ref_ = DynRef<Trait>(loia::forward<U>(u));
        return *this;
    }

    [[nodiscard]] constexpr bool has_value() const noexcept { return ref_.vtable_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return ref_.vtable_ != nullptr; }

    [[nodiscard]] constexpr DynRef<Trait> *operator->() noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return loia::addressof(ref_);
    }

    [[nodiscard]] constexpr const DynRef<Trait> *operator->() const noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return loia::addressof(ref_);
    }

    [[nodiscard]] constexpr DynRef<Trait> &operator*() & noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return ref_;
    }

    [[nodiscard]] constexpr const DynRef<Trait> &operator*() const & noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return ref_;
    }

    [[nodiscard]] constexpr DynRef<Trait> &&operator*() && noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return loia::move(ref_);
    }

    [[nodiscard]] constexpr const DynRef<Trait> &&operator*() const && noexcept {
        detail::debug_assert(ref_.vtable_ != nullptr);
        return loia::move(ref_);
    }

    [[nodiscard]] constexpr DynRef<Trait> &value() & noexcept {
        if (ref_.vtable_ == nullptr) __builtin_trap();
        return ref_;
    }

    [[nodiscard]] constexpr const DynRef<Trait> &value() const & noexcept {
        if (ref_.vtable_ == nullptr) __builtin_trap();
        return ref_;
    }

    [[nodiscard]] constexpr DynRef<Trait> &&value() && noexcept {
        if (ref_.vtable_ == nullptr) __builtin_trap();
        return loia::move(ref_);
    }

    [[nodiscard]] constexpr const DynRef<Trait> &&value() const && noexcept {
        if (ref_.vtable_ == nullptr) __builtin_trap();
        return loia::move(ref_);
    }

    template <class U>
        requires(is_convertible_v<U &&, DynRef<Trait>>)
    [[nodiscard]] constexpr DynRef<Trait> value_or(U &&default_val) const {
        return has_value() ? ref_ : static_cast<DynRef<Trait>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, DynRef<Trait>>)
    [[nodiscard]] constexpr DynRef<Trait> value_or_else(F &&f) const {
        return has_value() ? ref_ : static_cast<DynRef<Trait>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept {
        Optional out = *this;
        reset();
        return out;
    }

    constexpr DynRef<Trait> &emplace(DynRef<Trait> ref) noexcept {
        ref_ = ref;
        return ref_;
    }

    template <class U>
        requires(!SameAs<remove_cvref_t<U>, DynRef<Trait>> && is_constructible_v<DynRef<Trait>, U &&>)
    constexpr DynRef<Trait> &emplace(U &&u [[clang::lifetimebound]]) noexcept(is_nothrow_constructible_v<DynRef<Trait>, U &&>) {
        ref_ = DynRef<Trait>(loia::forward<U>(u));
        return ref_;
    }

    constexpr void reset() noexcept {
        ref_.data_ = nullptr;
        ref_.vtable_ = nullptr;
    }

    constexpr void swap(Optional &other) noexcept { ref_.swap(other.ref_); }

    template <class F>
        requires detail::OptionalAndThenFn<F, DynRef<Trait> &>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, DynRef<Trait> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), ref_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const DynRef<Trait> &>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const DynRef<Trait> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), ref_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, DynRef<Trait> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, DynRef<Trait> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(ref_)) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const DynRef<Trait> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const DynRef<Trait> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(ref_)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, DynRef<Trait> &>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, DynRef<Trait> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), ref_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), ref_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const DynRef<Trait> &>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const DynRef<Trait> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), ref_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), ref_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, DynRef<Trait> &&>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, DynRef<Trait> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(ref_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(ref_));
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const DynRef<Trait> &&>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const DynRef<Trait> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(ref_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(ref_));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) const & {
        return has_value() ? *this : loia::invoke(loia::forward<F>(f));
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const DynRef<Trait> &> && ConvertibleTo<invoke_result_t<Pred, const DynRef<Trait> &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) const {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), ref_))) {
            return *this;
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, DynRef<Trait> &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), ref_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const DynRef<Trait> &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), ref_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const DynRef<Trait> &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const DynRef<Trait> &>(ref_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const DynRef<Trait> &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const DynRef<Trait> &>(ref_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] constexpr Expected<DynRef<Trait>, decay_t<E>> ok_or(E &&err) const {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<DynRef<Trait>, ErrT>(in_place, ref_);
        return Expected<DynRef<Trait>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) const {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<DynRef<Trait>, ErrT>(in_place, ref_);
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<DynRef<Trait>, ErrT>(unexpect);
        } else {
            return Expected<DynRef<Trait>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : ref_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    DynRef<Trait> ref_{typename DynRef<Trait>::NicheEmptyTag{}};
};

// Non-null, deep-const, move-only 16-byte owning trait object allocated via <loia/alloc.h>.
// Adopts loia::Box<Concrete> with zero reallocation. Moved-from instances are destroy-only.
template <DynTrait Trait>
struct Box<Dyn<Trait>> {
    friend class Optional<Box<Dyn<Trait>>>;

    using element_type = Dyn<Trait>;
    using trait_type = Trait;

    Box() = delete;

    Box(const Box &) = delete;
    Box &operator=(const Box &) = delete;

    constexpr Box(Box &&other) noexcept : data_(loia::exchange(other.data_, nullptr)), vtable_(loia::exchange(other.vtable_, nullptr)) {}

    // Zero-reallocation adoption of an owning loia::Box<T>.
    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    constexpr Box(Box<T> &&concrete) noexcept : data_(loia::move(concrete).into_raw()), vtable_(&detail::dyn_box_vtable_v<Trait, T>) {}

    Box &operator=(Box &&other) noexcept {
        if (this != loia::addressof(other)) {
            void *old_data = loia::exchange(data_, loia::exchange(other.data_, nullptr));
            const auto *old_vt = loia::exchange(vtable_, loia::exchange(other.vtable_, nullptr));
            if (old_vt != nullptr) {
                old_vt->destroy(old_data);
            }
        }
        return *this;
    }

    ~Box() noexcept { destroy_owned(); }

    [[nodiscard]] constexpr DynRef<Trait> as_mut() & noexcept [[clang::lifetimebound]] {
        detail::debug_assert(vtable_ != nullptr);
        return DynRef<Trait>(data_, &vtable_->methods);
    }

    DynRef<Trait> as_mut() && = delete;

    [[nodiscard]] constexpr DynRef<const Trait> as_ref() const & noexcept [[clang::lifetimebound]] {
        detail::debug_assert(vtable_ != nullptr);
        return DynRef<const Trait>(data_, &vtable_->methods);
    }

    DynRef<const Trait> as_ref() const && = delete;

    [[nodiscard]] constexpr DynRef<Trait> operator*() & noexcept [[clang::lifetimebound]] { return as_mut(); }

    [[nodiscard]] constexpr DynRef<const Trait> operator*() const & noexcept [[clang::lifetimebound]] { return as_ref(); }

    DynRef<Trait> operator*() && = delete;
    DynRef<const Trait> operator*() const && = delete;

    [[nodiscard]] constexpr detail::DynArrowProxy<DynRef<Trait>> operator->() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(vtable_ != nullptr);
        return {DynRef<Trait>(data_, &vtable_->methods)};
    }

    [[nodiscard]] constexpr detail::DynArrowProxy<DynRef<const Trait>> operator->() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(vtable_ != nullptr);
        return {DynRef<const Trait>(data_, &vtable_->methods)};
    }

    constexpr void swap(Box &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(vtable_, other.vtable_);
    }

private:
    struct NicheEmptyTag {};

    constexpr explicit Box(NicheEmptyTag) noexcept : data_(nullptr), vtable_(nullptr) {}

    void destroy_owned() noexcept {
        void *old_data = loia::exchange(data_, nullptr);
        const auto *old_vt = loia::exchange(vtable_, nullptr);
        if (old_vt != nullptr) {
            old_vt->destroy(old_data);
        }
    }

    void *data_;
    const detail::DynBoxVTable<Trait> *vtable_;
};

template <class DynT, SingleObjectType T, class... Args>
    requires(detail::is_dyn_v<DynT> && DynImpl<T, typename DynT::trait_type> && is_nothrow_destructible_v<T> &&
             is_constructible_v<T, Args...>)
[[nodiscard]] Box<DynT> make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    return Box<DynT>(loia::make_box<T>(loia::forward<Args>(args)...));
}

// Niche-optimized Optional<Box<Dyn<Trait>>> reusing vtable_ == nullptr (sizeof == 2 * sizeof(void *)).
template <DynTrait Trait>
class Optional<Box<Dyn<Trait>>> {
    template <class U>
    friend class Optional;

public:
    using value_type = Box<Dyn<Trait>>;

    constexpr Optional() noexcept = default;

    constexpr Optional(NullOptT) noexcept {}

    Optional(const Optional &) = delete;
    Optional &operator=(const Optional &) = delete;

    constexpr Optional(Optional &&other) noexcept = default;

    constexpr Optional(Box<Dyn<Trait>> &&box) noexcept : box_(loia::move(box)) {}

    constexpr explicit Optional(InPlaceT, Box<Dyn<Trait>> &&box) noexcept : box_(loia::move(box)) {}

    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    constexpr Optional(Box<T> &&concrete) noexcept : box_(loia::move(concrete)) {}

    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    constexpr Optional(Optional<Box<T>> &&other) noexcept
        : box_(other.has_value() ? Box<Dyn<Trait>>(loia::move(*other)) : Box<Dyn<Trait>>(typename Box<Dyn<Trait>>::NicheEmptyTag{})) {}

    ~Optional() noexcept = default;

    Optional &operator=(NullOptT) noexcept {
        reset();
        return *this;
    }

    Optional &operator=(Box<Dyn<Trait>> &&box) noexcept {
        box_ = loia::move(box);
        return *this;
    }

    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    Optional &operator=(Box<T> &&concrete) noexcept {
        box_ = Box<Dyn<Trait>>(loia::move(concrete));
        return *this;
    }

    template <SingleObjectType T>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T>)
    Optional &operator=(Optional<Box<T>> &&other) noexcept {
        if (other.has_value()) {
            box_ = Box<Dyn<Trait>>(loia::move(*other));
        } else {
            reset();
        }
        return *this;
    }

    Optional &operator=(Optional &&other) noexcept = default;

    [[nodiscard]] constexpr bool has_value() const noexcept { return box_.vtable_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return box_.vtable_ != nullptr; }

    [[nodiscard]] constexpr Box<Dyn<Trait>> *operator->() & noexcept [[clang::lifetimebound]] {
        detail::debug_assert(box_.vtable_ != nullptr);
        return loia::addressof(box_);
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> *operator->() const & noexcept [[clang::lifetimebound]] {
        detail::debug_assert(box_.vtable_ != nullptr);
        return loia::addressof(box_);
    }

    Box<Dyn<Trait>> *operator->() && = delete;
    const Box<Dyn<Trait>> *operator->() const && = delete;

    [[nodiscard]] constexpr Box<Dyn<Trait>> &operator*() & noexcept {
        detail::debug_assert(box_.vtable_ != nullptr);
        return box_;
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> &operator*() const & noexcept {
        detail::debug_assert(box_.vtable_ != nullptr);
        return box_;
    }

    [[nodiscard]] constexpr Box<Dyn<Trait>> &&operator*() && noexcept {
        detail::debug_assert(box_.vtable_ != nullptr);
        return loia::move(box_);
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> &&operator*() const && noexcept {
        detail::debug_assert(box_.vtable_ != nullptr);
        return loia::move(box_);
    }

    [[nodiscard]] constexpr Box<Dyn<Trait>> &value() & noexcept {
        if (box_.vtable_ == nullptr) __builtin_trap();
        return box_;
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> &value() const & noexcept {
        if (box_.vtable_ == nullptr) __builtin_trap();
        return box_;
    }

    [[nodiscard]] constexpr Box<Dyn<Trait>> &&value() && noexcept {
        if (box_.vtable_ == nullptr) __builtin_trap();
        return loia::move(box_);
    }

    [[nodiscard]] constexpr const Box<Dyn<Trait>> &&value() const && noexcept {
        if (box_.vtable_ == nullptr) __builtin_trap();
        return loia::move(box_);
    }

    template <class U>
        requires(is_convertible_v<U &&, Box<Dyn<Trait>>>)
    [[nodiscard]] constexpr Box<Dyn<Trait>> value_or(U &&default_val) && {
        return has_value() ? loia::move(box_) : static_cast<Box<Dyn<Trait>>>(loia::forward<U>(default_val));
    }

    template <class F>
        requires(Invocable<F> && is_convertible_v<invoke_result_t<F>, Box<Dyn<Trait>>>)
    [[nodiscard]] constexpr Box<Dyn<Trait>> value_or_else(F &&f) && {
        return has_value() ? loia::move(box_) : static_cast<Box<Dyn<Trait>>>(loia::invoke(loia::forward<F>(f)));
    }

    [[nodiscard]] constexpr Optional take() noexcept { return Optional(loia::move(*this)); }

    Box<Dyn<Trait>> &emplace(Box<Dyn<Trait>> &&box) noexcept {
        box_ = loia::move(box);
        return box_;
    }

    template <SingleObjectType T, class... Args>
        requires(DynImpl<T, Trait> && is_nothrow_destructible_v<T> && is_constructible_v<T, Args...>)
    Box<Dyn<Trait>> &emplace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        box_ = loia::make_box<Dyn<Trait>, T>(loia::forward<Args>(args)...);
        return box_;
    }

    void reset() noexcept { box_.destroy_owned(); }

    constexpr void swap(Optional &other) noexcept { box_.swap(other.box_); }

    [[nodiscard]] constexpr Optional<Box<Dyn<Trait>> &> as_ref() & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<Box<Dyn<Trait>> &>(box_) : nullopt;
    }

    [[nodiscard]] constexpr Optional<const Box<Dyn<Trait>> &> as_ref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Box<Dyn<Trait>> &>(box_) : nullopt;
    }

    Optional<Box<Dyn<Trait>> &> as_ref() && = delete;
    Optional<const Box<Dyn<Trait>> &> as_ref() const && = delete;

    [[nodiscard]] constexpr Optional<const Box<Dyn<Trait>> &> as_cref() const & noexcept [[clang::lifetimebound]] {
        return has_value() ? Optional<const Box<Dyn<Trait>> &>(box_) : nullopt;
    }

    Optional<const Box<Dyn<Trait>> &> as_cref() const && = delete;

    template <class F>
        requires detail::OptionalAndThenFn<F, Box<Dyn<Trait>> &>
    [[nodiscard]] constexpr auto and_then(F &&f) & {
        using Result = remove_cvref_t<invoke_result_t<F, Box<Dyn<Trait>> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), box_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const Box<Dyn<Trait>> &>
    [[nodiscard]] constexpr auto and_then(F &&f) const & {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<Dyn<Trait>> &>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), box_) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, Box<Dyn<Trait>> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) && {
        using Result = remove_cvref_t<invoke_result_t<F, Box<Dyn<Trait>> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(box_)) : Result{};
    }

    template <class F>
        requires detail::OptionalAndThenFn<F, const Box<Dyn<Trait>> &&>
    [[nodiscard]] constexpr auto and_then(F &&f) const && {
        using Result = remove_cvref_t<invoke_result_t<F, const Box<Dyn<Trait>> &&>>;
        return has_value() ? loia::invoke(loia::forward<F>(f), loia::move(box_)) : Result{};
    }

    template <class F>
        requires detail::OptionalTransformFn<F, Box<Dyn<Trait>> &>
    [[nodiscard]] constexpr auto transform(F &&f) & {
        using U = remove_cv_t<invoke_result_t<F, Box<Dyn<Trait>> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), box_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), box_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const Box<Dyn<Trait>> &>
    [[nodiscard]] constexpr auto transform(F &&f) const & {
        using U = remove_cv_t<invoke_result_t<F, const Box<Dyn<Trait>> &>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), box_);
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), box_);
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, Box<Dyn<Trait>> &&>
    [[nodiscard]] constexpr auto transform(F &&f) && {
        using U = remove_cv_t<invoke_result_t<F, Box<Dyn<Trait>> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(box_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(box_));
        }
    }

    template <class F>
        requires detail::OptionalTransformFn<F, const Box<Dyn<Trait>> &&>
    [[nodiscard]] constexpr auto transform(F &&f) const && {
        using U = remove_cv_t<invoke_result_t<F, const Box<Dyn<Trait>> &&>>;
        if (!has_value()) return Optional<U>{};
        if constexpr (is_void_v<U>) {
            loia::invoke(loia::forward<F>(f), loia::move(box_));
            return Optional<U>(in_place);
        } else {
            return Optional<U>(detail::OptionalTransformTag{}, loia::forward<F>(f), loia::move(box_));
        }
    }

    template <class F>
        requires detail::OptionalOrElseFn<F, Optional>
    [[nodiscard]] constexpr Optional or_else(F &&f) && {
        return has_value() ? loia::move(*this) : loia::invoke(loia::forward<F>(f));
    }

    template <class Pred>
        requires(Invocable<Pred, const Box<Dyn<Trait>> &> && ConvertibleTo<invoke_result_t<Pred, const Box<Dyn<Trait>> &>, bool>)
    [[nodiscard]] constexpr Optional filter(Pred &&pred) && {
        if (has_value() && static_cast<bool>(loia::invoke(loia::forward<Pred>(pred), static_cast<const Box<Dyn<Trait>> &>(box_)))) {
            return loia::move(*this);
        }
        return nullopt;
    }

    template <class F>
        requires(Invocable<F, Box<Dyn<Trait>> &>)
    constexpr Optional &inspect(F &&f) & {
        if (has_value()) loia::invoke(loia::forward<F>(f), box_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Box<Dyn<Trait>> &>)
    constexpr const Optional &inspect(F &&f) const & {
        if (has_value()) loia::invoke(loia::forward<F>(f), box_);
        return *this;
    }

    template <class F>
        requires(Invocable<F, const Box<Dyn<Trait>> &>)
    constexpr Optional &&inspect(F &&f) && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Box<Dyn<Trait>> &>(box_));
        return loia::move(*this);
    }

    template <class F>
        requires(Invocable<F, const Box<Dyn<Trait>> &>)
    constexpr const Optional &&inspect(F &&f) const && {
        if (has_value()) loia::invoke(loia::forward<F>(f), static_cast<const Box<Dyn<Trait>> &>(box_));
        return loia::move(*this);
    }

    template <class E>
    [[nodiscard]] constexpr Expected<Box<Dyn<Trait>>, decay_t<E>> ok_or(E &&err) && {
        using ErrT = decay_t<E>;
        if (has_value()) return Expected<Box<Dyn<Trait>>, ErrT>(in_place, loia::move(box_));
        return Expected<Box<Dyn<Trait>>, ErrT>(unexpect, loia::forward<E>(err));
    }

    template <class F>
        requires(Invocable<F>)
    [[nodiscard]] constexpr auto ok_or_else(F &&f) && {
        using RawErr = invoke_result_t<F>;
        using ErrT = conditional_t<is_void_v<RawErr>, void, decay_t<RawErr>>;
        if (has_value()) return Expected<Box<Dyn<Trait>>, ErrT>(in_place, loia::move(box_));
        if constexpr (is_void_v<ErrT>) {
            loia::invoke(loia::forward<F>(f));
            return Expected<Box<Dyn<Trait>>, ErrT>(unexpect);
        } else {
            return Expected<Box<Dyn<Trait>>, ErrT>(unexpect, loia::invoke(loia::forward<F>(f)));
        }
    }

private:
    template <class F, class... Args>
    constexpr explicit Optional(detail::OptionalTransformTag, F &&f, Args &&...args)
        : box_(loia::invoke(loia::forward<F>(f), loia::forward<Args>(args)...)) {}

    Box<Dyn<Trait>> box_{typename Box<Dyn<Trait>>::NicheEmptyTag{}};
};

template <class DynT, SingleObjectType T, class... Args>
    requires(detail::is_dyn_v<DynT> && DynImpl<T, typename DynT::trait_type> && is_nothrow_destructible_v<T> &&
             is_constructible_v<T, Args...>)
[[nodiscard]] Optional<Box<DynT>> try_make_box(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    Optional<Box<T>> concrete = loia::try_make_box<T>(loia::forward<Args>(args)...);
    if (!concrete.has_value()) return nullopt;
    return Box<DynT>(loia::move(*concrete));
}

} // namespace loia

// === unique_fn ===
export namespace loia {

namespace detail {

// Rejects reference_wrapper<UniqueFn<SameSig>> (and const) via a structural .get() check
// to avoid libc++ reference_wrapper converting-constructor constraint recursion without <functional>.
template <class T, class Self>
concept SelfRefWrapper = requires(const T &w) {
    typename T::type;
    requires is_same_v<remove_cv_t<typename T::type>, Self>;
    requires is_same_v<decltype(w.get()), typename T::type &>;
};

template <class R, bool IsConst, bool IsOnce, bool IsNoexcept, usize InlineBytes, class... Args>
struct UniqueFnBase {
    using is_nullable_callable = void;
    static constexpr usize k_inline_bytes = InlineBytes;

    UniqueFnBase() noexcept = default;

    UniqueFnBase(nullptr_t) noexcept {}

    UniqueFnBase(UniqueFnBase &&other) noexcept {
        if (const Ops *ops = loia::exchange(other.ops_, nullptr)) {
            ops->relocate(buf_, other.buf_);
            ops_ = ops;
        }
    }

    UniqueFnBase(const UniqueFnBase &) = delete;
    UniqueFnBase &operator=(const UniqueFnBase &) = delete;

    ~UniqueFnBase() {
        // A target destructor can install another target while the wrapper is being destroyed.
        while (ops_) {
            reset();
        }
    }

    UniqueFnBase &operator=(UniqueFnBase &&other) noexcept {
        if (this != loia::addressof(other)) {
            const Ops *old_ops = loia::exchange(ops_, nullptr);
            alignas(k_sbo_align) u8 old_buf[k_sbo_size];
            if (old_ops && old_ops->destroy) {
                old_ops->relocate(old_buf, buf_);
            }
            if (const Ops *new_ops = loia::exchange(other.ops_, nullptr)) {
                new_ops->relocate(buf_, other.buf_);
                ops_ = new_ops;
            }
            if (old_ops && old_ops->destroy) {
                old_ops->destroy(old_buf);
            }
        }
        return *this;
    }

    template <class F>
    static consteval bool valid_target() {
        using Decayed = decay_t<F>;
        if constexpr (is_fn_ref_v<Decayed> || !is_constructible_v<Decayed, F> || !is_nothrow_destructible_v<Decayed>) {
            return false;
        } else {
            using TargetRef = conditional_t<IsOnce, Decayed &&, conditional_t<IsConst, const Decayed &, Decayed &>>;
            constexpr bool invocable =
                IsNoexcept ? is_nothrow_invocable_r_v<R, TargetRef, Args...> : is_invocable_r_v<R, TargetRef, Args...>;
            if constexpr (!invocable) {
                return false;
            } else {
                return valid_callable_return<R, TargetRef, Args...>();
            }
        }
    }

    void reset() noexcept {
        if (const Ops *ops = loia::exchange(ops_, nullptr)) {
            if (ops->destroy) {
                alignas(k_sbo_align) u8 old_buf[k_sbo_size];
                ops->relocate(old_buf, buf_);
                ops->destroy(old_buf);
            }
        }
    }

    void swap(UniqueFnBase &other) noexcept {
        if (this == loia::addressof(other)) return;
        if (!ops_ && !other.ops_) return;
        if (!ops_) {
            const Ops *b_ops = loia::exchange(other.ops_, nullptr);
            b_ops->relocate(buf_, other.buf_);
            ops_ = b_ops;
            return;
        }
        if (!other.ops_) {
            other.swap(*this);
            return;
        }
        alignas(k_sbo_align) u8 tmp[k_sbo_size];
        const Ops *a_ops = ops_;
        const Ops *b_ops = other.ops_;
        a_ops->relocate(tmp, buf_);
        b_ops->relocate(buf_, other.buf_);
        a_ops->relocate(other.buf_, tmp);
        ops_ = b_ops;
        other.ops_ = a_ops;
    }

    [[nodiscard]] explicit operator bool() const noexcept { return ops_ != nullptr; }

    [[nodiscard]] bool is_inline() const noexcept { return ops_ != nullptr && ops_->relocate != &relocate_heap; }

    friend bool operator==(const UniqueFnBase &fn, nullptr_t) noexcept { return fn.ops_ == nullptr; }

    friend bool operator==(nullptr_t, const UniqueFnBase &fn) noexcept { return fn.ops_ == nullptr; }

    friend bool operator!=(const UniqueFnBase &fn, nullptr_t) noexcept { return fn.ops_ != nullptr; }

    friend bool operator!=(nullptr_t, const UniqueFnBase &fn) noexcept { return fn.ops_ != nullptr; }

private:
    static constexpr usize k_sbo_size = InlineBytes;
    static constexpr usize k_sbo_align = alignof(void *);
    using InvokeByte = conditional_t<IsConst, const u8, u8>;

    struct Ops {
        R (*invoke)(InvokeByte *, Args &&...) noexcept(IsNoexcept);
        void (*relocate)(void *dst, void *src) noexcept;
        void (*destroy)(u8 *) noexcept;
    };

    // Any nothrow-move-constructible target fitting within the inline buffer lives in SBO
    // (including move-only lambdas capturing Box, String, or Vec), relocated via typed move+destroy
    // Inline storage avoids heap allocation for callables with nothrow move; trivially copyable
    // targets relocate via mem_copy, while non-trivial targets use typed move + destroy.
    template <class T>
    static constexpr bool fits_inline = sizeof(T) <= k_sbo_size && alignof(T) <= k_sbo_align && is_nothrow_move_constructible_v<T>;

    template <class T, class Byte>
    static auto *target(Byte *buf) noexcept {
        using Target = conditional_t<is_const_v<Byte>, const T, T>;
        if constexpr (fits_inline<T>) {
            return __builtin_launder(reinterpret_cast<Target *>(buf));
        } else {
            void *ptr = nullptr;
            loia::mem_copy(&ptr, buf, sizeof(ptr));
            return static_cast<Target *>(ptr);
        }
    }

    template <class T>
    static void relocate_inline(void *dst, void *src) noexcept {
        if constexpr (is_trivially_copyable_v<T>) {
            loia::mem_copy(dst, src, sizeof(T));
        } else {
            T *src_obj = __builtin_launder(static_cast<T *>(src));
            loia::construct_at(static_cast<T *>(dst), loia::move(*src_obj));
            loia::destroy_at(src_obj);
        }
    }

    static void relocate_heap(void *dst, void *src) noexcept { loia::mem_copy(dst, src, sizeof(void *)); }

    template <class T>
    static void destroy_inline(u8 *buf) noexcept {
        loia::destroy_at(__builtin_launder(reinterpret_cast<T *>(buf)));
    }

    template <class T>
    static void destroy_heap(u8 *buf) noexcept {
        void *ptr = nullptr;
        loia::mem_copy(&ptr, buf, sizeof(ptr));
        auto *obj = static_cast<T *>(ptr);
        loia::destroy_at(obj);
        loia::free_bytes(obj, sizeof(T), alignof(T));
    }

    template <class T>
    static constexpr Ops target_ops{
        [](InvokeByte *buf, Args &&...args) noexcept(IsNoexcept) -> R {
            if constexpr (IsOnce) {
                return detail::invoke_r_or_void<R>(loia::move(*target<T>(buf)), loia::forward<Args>(args)...);
            } else {
                return detail::invoke_r_or_void<R>(*target<T>(buf), loia::forward<Args>(args)...);
            }
        },
        fits_inline<T> ? &relocate_inline<T> : &relocate_heap,
        fits_inline<T> ? (is_trivially_destructible_v<T> ? nullptr : &destroy_inline<T>) : &destroy_heap<T>,
    };

protected:
    alignas(k_sbo_align) u8 buf_[k_sbo_size];
    const Ops *ops_ = nullptr;

    template <class F>
    void emplace(F &&fn) {
        if constexpr (NullableCallable<F>) {
            if (!fn) {
                return;
            }
        }

        using Decayed = decay_t<F>;
        if constexpr (fits_inline<Decayed>) {
            loia::construct_at(reinterpret_cast<Decayed *>(buf_), loia::forward<F>(fn));
        } else {
            void *mem = loia::alloc_bytes(sizeof(Decayed), alignof(Decayed));
            if (!mem) loia::oom_abort();
            auto guard = loia::make_defer([mem]() noexcept { loia::free_bytes(mem, sizeof(Decayed), alignof(Decayed)); });
            void *ptr = loia::construct_at(static_cast<Decayed *>(mem), loia::forward<F>(fn));
            guard.dismiss();
            loia::mem_copy(buf_, &ptr, sizeof(ptr));
        }
        ops_ = &target_ops<Decayed>;
    }

    template <class F>
    void assign(F &&fn) {
        UniqueFnBase tmp;
        tmp.emplace(loia::forward<F>(fn));
        *this = loia::move(tmp);
    }
};

} // namespace detail

// Owning move-only callable with configurable inline SBO (default 24 B inline + 8 B ops = 32 B).
// Supports mutable, const, call-once (&&), and noexcept signatures.
// Empty function pointers, member pointers, and nullable wrappers yield an empty UniqueFn.
template <class Sig, usize InlineBytes = 3 * sizeof(void *)>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn;

template <class R, class... Args, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...), InlineBytes> : detail::UniqueFnBase<R, false, false, false, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, false, false, false, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) {
        detail::debug_assert(this->ops_ != nullptr);
        return this->ops_->invoke(this->buf_, loia::forward<Args>(args)...);
    }
};

template <class R, class... Args, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) const, InlineBytes> : detail::UniqueFnBase<R, true, false, false, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, true, false, false, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) const {
        detail::debug_assert(this->ops_ != nullptr);
        return this->ops_->invoke(this->buf_, loia::forward<Args>(args)...);
    }
};

template <class R, class... Args, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) noexcept, InlineBytes> : detail::UniqueFnBase<R, false, false, true, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, false, false, true, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) noexcept {
        detail::debug_assert(this->ops_ != nullptr);
        return this->ops_->invoke(this->buf_, loia::forward<Args>(args)...);
    }
};

template <class R, class... Args, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) const noexcept, InlineBytes> : detail::UniqueFnBase<R, true, false, true, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, true, false, true, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) const noexcept {
        detail::debug_assert(this->ops_ != nullptr);
        return this->ops_->invoke(this->buf_, loia::forward<Args>(args)...);
    }
};

// Consuming call-once signatures destroy the target before returning, so reference
// return types are rejected to prevent dangling references to captured members.
template <class R, class... Args, usize InlineBytes>
    requires(!is_reference_v<R> && InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) &&, InlineBytes> : detail::UniqueFnBase<R, false, true, false, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, false, true, false, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) && {
        detail::debug_assert(this->ops_ != nullptr);
        UniqueFn self(loia::move(*this));
        return self.ops_->invoke(self.buf_, loia::forward<Args>(args)...);
    }
};

template <class R, class... Args, usize InlineBytes>
    requires(!is_reference_v<R> && InlineBytes >= sizeof(void *))
struct UniqueFn<R(Args...) && noexcept, InlineBytes> : detail::UniqueFnBase<R, false, true, true, InlineBytes, Args...> {
    using Base = detail::UniqueFnBase<R, false, true, true, InlineBytes, Args...>;
    using Base::Base;
    using Base::is_inline;
    using Base::operator bool;
    using Base::reset;
    using Base::swap;

    UniqueFn() noexcept = default;
    UniqueFn(UniqueFn &&) noexcept = default;
    UniqueFn &operator=(UniqueFn &&) noexcept = default;

    UniqueFn &operator=(nullptr_t) noexcept {
        this->reset();
        return *this;
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn(F &&fn) {
        this->emplace(loia::forward<F>(fn));
    }

    template <class F>
        requires(!SameAs<remove_cvref_t<F>, UniqueFn> && !SameAs<remove_cvref_t<F>, nullptr_t> &&
                 !detail::SelfRefWrapper<remove_cvref_t<F>, UniqueFn> && Base::template valid_target<F>())
    UniqueFn &operator=(F &&fn) {
        this->assign(loia::forward<F>(fn));
        return *this;
    }

    R operator()(Args... args) && noexcept {
        detail::debug_assert(this->ops_ != nullptr);
        UniqueFn self(loia::move(*this));
        return self.ops_->invoke(self.buf_, loia::forward<Args>(args)...);
    }
};

template <class Sig, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
inline void swap(UniqueFn<Sig, InlineBytes> &lhs, UniqueFn<Sig, InlineBytes> &rhs) noexcept {
    lhs.swap(rhs);
}

template <class Sig, usize InlineBytes>
    requires(InlineBytes >= sizeof(void *))
struct IsTriviallyRelocatable<UniqueFn<Sig, InlineBytes>> : false_type {};

} // namespace loia
