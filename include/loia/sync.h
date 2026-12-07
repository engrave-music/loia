#pragma once

#include "loia/optional.h"
#include "loia/time.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

struct CondVar;
struct Thread;
class StopSource;

template <class T = void>
class Mutex;

template <class T = void>
class [[nodiscard]] MutexGuard;

namespace detail {

class RawMutex {
public:
#if defined(_WIN32) || defined(__linux__)
    constexpr RawMutex() noexcept = default;
#else
    RawMutex() noexcept;
#endif
#if defined(_WIN32)
    ~RawMutex() noexcept = default;
#else
    ~RawMutex() noexcept;
#endif

    RawMutex(const RawMutex &) = delete;
    RawMutex &operator=(const RawMutex &) = delete;
    RawMutex(RawMutex &&) = delete;
    RawMutex &operator=(RawMutex &&) = delete;

    void lock() noexcept;
    [[nodiscard]] bool try_lock() noexcept;
    void unlock() noexcept;

private:
    friend struct loia::CondVar;
#if defined(_WIN32)
    alignas(8) unsigned char storage_[8]{};
#elif defined(__linux__) && defined(__x86_64__)
    alignas(8) unsigned char storage_[40]{};
#else
    alignas(8) unsigned char storage_[64]{};
#endif
};

struct StopState;

struct StopWaiter {
    StopWaiter *prev = nullptr;
    StopWaiter *next = nullptr;
    RawMutex *inner_mu = nullptr;
    loia::CondVar *cv = nullptr;
    bool linked = false;
    bool notifying = false;
};

[[nodiscard]] StopState *make_stop_state() noexcept;
[[nodiscard]] StopState *try_make_stop_state() noexcept;
void stop_state_retain(StopState *state) noexcept;
void stop_state_release(StopState *state) noexcept;
[[nodiscard]] bool stop_state_request_stop(StopState *state) noexcept;
[[nodiscard]] bool stop_state_is_requested(const StopState *state) noexcept;
[[nodiscard]] bool stop_state_register_waiter(StopState *state, StopWaiter *waiter) noexcept;
void stop_state_unregister_waiter(StopState *state, StopWaiter *waiter) noexcept;
void condvar_waiter_enter(const loia::CondVar *cv) noexcept;
void condvar_waiter_leave(const loia::CondVar *cv) noexcept;

void call_once_slow(u32 &state, void (*fn)(void *), void *ctx);

template <class T, class Pred>
consteval bool is_condvar_pred() noexcept {
    if constexpr (is_void_v<T>) {
        return Invocable<Pred &>;
    } else {
        return Invocable<Pred &, const T &> || Invocable<Pred &>;
    }
}

template <class T, class Pred>
concept CondVarPred = is_condvar_pred<T, Pred>();

} // namespace detail

struct StopToken {
    constexpr StopToken() noexcept = default;

    StopToken(const StopToken &other) noexcept : state_(other.state_) {
        if (state_) detail::stop_state_retain(state_);
    }

    StopToken(StopToken &&other) noexcept : state_(loia::exchange(other.state_, nullptr)) {}

    StopToken &operator=(const StopToken &other) noexcept {
        if (this != loia::addressof(other)) {
            if (other.state_) detail::stop_state_retain(other.state_);
            if (state_) detail::stop_state_release(state_);
            state_ = other.state_;
        }
        return *this;
    }

    StopToken &operator=(StopToken &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (state_) detail::stop_state_release(state_);
            state_ = loia::exchange(other.state_, nullptr);
        }
        return *this;
    }

    ~StopToken() noexcept {
        if (state_) detail::stop_state_release(state_);
    }

    [[nodiscard]] bool stop_requested() const noexcept { return state_ != nullptr && detail::stop_state_is_requested(state_); }

    [[nodiscard]] bool stop_possible() const noexcept { return state_ != nullptr; }

    void swap(StopToken &other) noexcept { loia::swap(state_, other.state_); }

    friend bool operator==(const StopToken &a, const StopToken &b) noexcept = default;
    friend bool operator!=(const StopToken &a, const StopToken &b) noexcept = default;

private:
    friend class StopSource;
    friend struct Thread;
    friend struct CondVar;

    explicit StopToken(detail::StopState *state) noexcept : state_(state) {
        if (state_) detail::stop_state_retain(state_);
    }

    detail::StopState *state_ = nullptr;
};

inline void swap(StopToken &lhs, StopToken &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<StopToken> : true_type {};

class StopSource {
public:
    StopSource() noexcept : state_(detail::make_stop_state()) {}

    [[nodiscard]] static Optional<StopSource> try_create() noexcept {
        detail::StopState *state = detail::try_make_stop_state();
        if (!state) return nullopt;
        return StopSource(state);
    }

    [[nodiscard]] static constexpr StopSource none() noexcept { return StopSource(nullptr); }

    StopSource(const StopSource &other) noexcept : state_(other.state_) {
        if (state_) detail::stop_state_retain(state_);
    }

    StopSource(StopSource &&other) noexcept : state_(loia::exchange(other.state_, nullptr)) {}

    StopSource &operator=(const StopSource &other) noexcept {
        if (this != loia::addressof(other)) {
            if (other.state_) detail::stop_state_retain(other.state_);
            if (state_) detail::stop_state_release(state_);
            state_ = other.state_;
        }
        return *this;
    }

    StopSource &operator=(StopSource &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (state_) detail::stop_state_release(state_);
            state_ = loia::exchange(other.state_, nullptr);
        }
        return *this;
    }

    ~StopSource() noexcept {
        if (state_) detail::stop_state_release(state_);
    }

    bool request_stop() noexcept { return state_ != nullptr && detail::stop_state_request_stop(state_); }

    [[nodiscard]] bool stop_requested() const noexcept { return state_ != nullptr && detail::stop_state_is_requested(state_); }

    [[nodiscard]] bool stop_possible() const noexcept { return state_ != nullptr; }

    [[nodiscard]] StopToken get_token() const noexcept { return StopToken(state_); }

    void swap(StopSource &other) noexcept { loia::swap(state_, other.state_); }

    friend bool operator==(const StopSource &a, const StopSource &b) noexcept = default;
    friend bool operator!=(const StopSource &a, const StopSource &b) noexcept = default;

private:
    friend struct Thread;

    constexpr explicit StopSource(detail::StopState *state) noexcept : state_(state) {}

    detail::StopState *state_ = nullptr;
};

inline void swap(StopSource &lhs, StopSource &rhs) noexcept { lhs.swap(rhs); }

template <>
struct IsTriviallyRelocatable<StopSource> : true_type {};

template <class T>
class Mutex {
    static_assert(!is_reference_v<T>, "loia::Mutex cannot hold a reference type");

public:
    constexpr Mutex() noexcept(is_nothrow_default_constructible_v<T>)
        requires(is_default_constructible_v<T>)
        : value_() {}

    template <class... Args>
        requires(sizeof...(Args) > 0 && !(sizeof...(Args) == 1 && (SameAs<remove_cvref_t<Args>, Mutex> && ...)) &&
                 is_constructible_v<T, Args...>)
    constexpr explicit Mutex(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) : value_(loia::forward<Args>(args)...) {}

    ~Mutex() = default;

    Mutex(const Mutex &) = delete;
    Mutex &operator=(const Mutex &) = delete;
    Mutex(Mutex &&) = delete;
    Mutex &operator=(Mutex &&) = delete;

    [[nodiscard]] MutexGuard<T> lock() noexcept [[clang::lifetimebound]];
    [[nodiscard]] Optional<MutexGuard<T>> try_lock() noexcept [[clang::lifetimebound]];

    [[nodiscard]] T &get_mut() noexcept [[clang::lifetimebound]] { return value_; }

    [[nodiscard]] constexpr T into_inner() && noexcept(is_nothrow_move_constructible_v<T>)
        requires(is_move_constructible_v<T>)
    {
        return loia::move(value_);
    }

private:
    friend class MutexGuard<T>;
    friend struct CondVar;

    detail::RawMutex raw_{};
    T value_;
};

template <>
class Mutex<void> {
public:
    constexpr Mutex() noexcept = default;
    ~Mutex() = default;

    Mutex(const Mutex &) = delete;
    Mutex &operator=(const Mutex &) = delete;
    Mutex(Mutex &&) = delete;
    Mutex &operator=(Mutex &&) = delete;

    [[nodiscard]] MutexGuard<void> lock() noexcept [[clang::lifetimebound]];
    [[nodiscard]] Optional<MutexGuard<void>> try_lock() noexcept [[clang::lifetimebound]];

private:
    friend class MutexGuard<void>;
    friend struct CondVar;

    detail::RawMutex raw_{};
};

template <class T>
class [[nodiscard]] MutexGuard {
public:
    MutexGuard(const MutexGuard &) = delete;
    MutexGuard &operator=(const MutexGuard &) = delete;

    MutexGuard(MutexGuard &&other) noexcept : mutex_(loia::exchange(other.mutex_, nullptr)) {}

    MutexGuard &operator=(MutexGuard &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (mutex_ != nullptr) {
                mutex_->raw_.unlock();
            }
            mutex_ = loia::exchange(other.mutex_, nullptr);
        }
        return *this;
    }

    ~MutexGuard() noexcept {
        if (mutex_ != nullptr) {
            mutex_->raw_.unlock();
        }
    }

    void unlock() noexcept {
        detail::debug_assert(mutex_ != nullptr);
        if (mutex_ != nullptr) {
            mutex_->raw_.unlock();
            mutex_ = nullptr;
        }
    }

    [[nodiscard]] T &operator*() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return mutex_->value_;
    }

    [[nodiscard]] const T &operator*() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return mutex_->value_;
    }

    [[nodiscard]] T *operator->() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return loia::addressof(mutex_->value_);
    }

    [[nodiscard]] const T *operator->() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return loia::addressof(mutex_->value_);
    }

    [[nodiscard]] T *get() noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return loia::addressof(mutex_->value_);
    }

    [[nodiscard]] const T *get() const noexcept [[clang::lifetimebound]] {
        detail::debug_assert(mutex_ != nullptr);
        return loia::addressof(mutex_->value_);
    }

private:
    friend class Mutex<T>;
    friend struct CondVar;

    explicit MutexGuard(Mutex<T> *m) noexcept : mutex_(m) {}

    [[nodiscard]] detail::RawMutex *raw_mutex() const noexcept { return mutex_ ? loia::addressof(mutex_->raw_) : nullptr; }

    Mutex<T> *mutex_ = nullptr;
};

template <>
class [[nodiscard]] MutexGuard<void> {
public:
    MutexGuard(const MutexGuard &) = delete;
    MutexGuard &operator=(const MutexGuard &) = delete;

    MutexGuard(MutexGuard &&other) noexcept : mutex_(loia::exchange(other.mutex_, nullptr)) {}

    MutexGuard &operator=(MutexGuard &&other) noexcept {
        if (this != loia::addressof(other)) {
            if (mutex_ != nullptr) {
                mutex_->raw_.unlock();
            }
            mutex_ = loia::exchange(other.mutex_, nullptr);
        }
        return *this;
    }

    ~MutexGuard() noexcept {
        if (mutex_ != nullptr) {
            mutex_->raw_.unlock();
        }
    }

    void unlock() noexcept {
        detail::debug_assert(mutex_ != nullptr);
        if (mutex_ != nullptr) {
            mutex_->raw_.unlock();
            mutex_ = nullptr;
        }
    }

private:
    friend class Mutex<void>;
    friend struct CondVar;

    explicit MutexGuard(Mutex<void> *m) noexcept : mutex_(m) {}

    [[nodiscard]] detail::RawMutex *raw_mutex() const noexcept { return mutex_ ? loia::addressof(mutex_->raw_) : nullptr; }

    Mutex<void> *mutex_ = nullptr;
};

template <class T>
[[nodiscard]] inline MutexGuard<T> Mutex<T>::lock() noexcept [[clang::lifetimebound]] {
    raw_.lock();
    return MutexGuard<T>(this);
}

template <class T>
[[nodiscard]] inline Optional<MutexGuard<T>> Mutex<T>::try_lock() noexcept [[clang::lifetimebound]] {
    if (!raw_.try_lock()) return nullopt;
    return MutexGuard<T>(this);
}

[[nodiscard]] inline MutexGuard<void> Mutex<void>::lock() noexcept [[clang::lifetimebound]] {
    raw_.lock();
    return MutexGuard<void>(this);
}

[[nodiscard]] inline Optional<MutexGuard<void>> Mutex<void>::try_lock() noexcept [[clang::lifetimebound]] {
    if (!raw_.try_lock()) return nullopt;
    return MutexGuard<void>(this);
}

template <class T>
struct IsTriviallyRelocatable<MutexGuard<T>> : true_type {};

struct CondVar {
    CondVar() noexcept;
    ~CondVar() noexcept;

    CondVar(const CondVar &) = delete;
    CondVar &operator=(const CondVar &) = delete;
    CondVar(CondVar &&) = delete;
    CondVar &operator=(CondVar &&) = delete;

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    void wait(MutexGuard<T> &guard, Pred pred) {
        detail::RawMutex *const user_mu = guard.raw_mutex();
        detail::debug_assert(user_mu != nullptr);
        if (eval_pred(guard, pred)) {
            return;
        }
        detail::condvar_waiter_enter(this);
        auto leave = loia::make_defer([this]() noexcept { detail::condvar_waiter_leave(this); });
        for (;;) {
            inner_mu_.lock();
            user_mu->unlock();
            wait_raw(inner_mu_);
            inner_mu_.unlock();
            user_mu->lock();
            if (eval_pred(guard, pred)) {
                return;
            }
        }
    }

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait_for(MutexGuard<T> &guard, Duration timeout, Pred pred) {
        detail::debug_assert(guard.raw_mutex() != nullptr);
        if (timeout.as_ns() <= 0) {
            return eval_pred(guard, pred);
        }
        return wait_until(guard, deadline_from_timeout(timeout), loia::move(pred));
    }

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait_until(MutexGuard<T> &guard, TimePoint deadline, Pred pred) {
        detail::RawMutex *const user_mu = guard.raw_mutex();
        detail::debug_assert(user_mu != nullptr);
        if (eval_pred(guard, pred)) {
            return true;
        }
        detail::condvar_waiter_enter(this);
        auto leave = loia::make_defer([this]() noexcept { detail::condvar_waiter_leave(this); });
        for (;;) {
            inner_mu_.lock();
            user_mu->unlock();
            const bool woke = wait_until_raw(inner_mu_, deadline);
            inner_mu_.unlock();
            user_mu->lock();
            if (eval_pred(guard, pred)) {
                return true;
            }
            if (!woke) {
                return false;
            }
        }
    }

    // Takes StopToken by value so StopState stays retained for the entire wait + unregistration
    // even if another thread mutates or destroys the caller's token storage while parked.
    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait(MutexGuard<T> &guard, StopToken stop, Pred pred) {
        detail::RawMutex *const user_mu = guard.raw_mutex();
        detail::debug_assert(user_mu != nullptr);
        if (eval_pred(guard, pred)) {
            return true;
        }
        if (!stop.stop_possible()) {
            wait(guard, loia::move(pred));
            return true;
        }
        detail::StopState *const state = stop.state_;
        detail::StopWaiter waiter{};
        waiter.inner_mu = loia::addressof(inner_mu_);
        waiter.cv = this;
        if (!detail::stop_state_register_waiter(state, &waiter)) {
            return false;
        }
        auto unregister = loia::make_defer([state, &waiter]() noexcept { detail::stop_state_unregister_waiter(state, &waiter); });
        detail::condvar_waiter_enter(this);
        auto leave = loia::make_defer([this]() noexcept { detail::condvar_waiter_leave(this); });
        for (;;) {
            inner_mu_.lock();
            if (detail::stop_state_is_requested(state)) {
                inner_mu_.unlock();
                return false;
            }
            user_mu->unlock();
            wait_raw(inner_mu_);
            inner_mu_.unlock();
            user_mu->lock();
            if (eval_pred(guard, pred)) {
                return true;
            }
        }
    }

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait_for(MutexGuard<T> &guard, StopToken stop, Duration timeout, Pred pred) {
        detail::debug_assert(guard.raw_mutex() != nullptr);
        if (timeout.as_ns() <= 0) {
            return eval_pred(guard, pred);
        }
        return wait_until(guard, loia::move(stop), deadline_from_timeout(timeout), loia::move(pred));
    }

    template <class T, class Pred>
        requires(detail::CondVarPred<T, Pred>)
    [[nodiscard]] bool wait_until(MutexGuard<T> &guard, StopToken stop, TimePoint deadline, Pred pred) {
        detail::RawMutex *const user_mu = guard.raw_mutex();
        detail::debug_assert(user_mu != nullptr);
        if (eval_pred(guard, pred)) {
            return true;
        }
        if (!stop.stop_possible()) {
            return wait_until(guard, deadline, loia::move(pred));
        }
        detail::StopState *const state = stop.state_;
        detail::StopWaiter waiter{};
        waiter.inner_mu = loia::addressof(inner_mu_);
        waiter.cv = this;
        if (!detail::stop_state_register_waiter(state, &waiter)) {
            return false;
        }
        auto unregister = loia::make_defer([state, &waiter]() noexcept { detail::stop_state_unregister_waiter(state, &waiter); });
        detail::condvar_waiter_enter(this);
        auto leave = loia::make_defer([this]() noexcept { detail::condvar_waiter_leave(this); });
        for (;;) {
            inner_mu_.lock();
            if (detail::stop_state_is_requested(state)) {
                inner_mu_.unlock();
                return false;
            }
            user_mu->unlock();
            const bool woke = wait_until_raw(inner_mu_, deadline);
            inner_mu_.unlock();
            user_mu->lock();
            if (eval_pred(guard, pred)) {
                return true;
            }
            if (!woke) {
                return false;
            }
        }
    }

    void notify_one() noexcept;
    void notify_all() noexcept;

private:
    friend bool detail::stop_state_request_stop(detail::StopState *state) noexcept;
    friend void detail::stop_state_unregister_waiter(detail::StopState *state, detail::StopWaiter *waiter) noexcept;

    void wait_raw(detail::RawMutex &mu) noexcept;
    [[nodiscard]] bool wait_until_raw(detail::RawMutex &mu, TimePoint deadline) noexcept;
    void notify_all_raw() noexcept;

    [[nodiscard]] static TimePoint deadline_from_timeout(Duration timeout) noexcept {
        const i64 now_ns = SteadyClock::now().since_epoch().as_ns();
        const i64 add_ns = timeout.as_ns();
        constexpr i64 kMaxI64 = static_cast<i64>((~u64(0)) >> 1);
        return TimePoint(add_ns > kMaxI64 - now_ns ? kMaxI64 : now_ns + add_ns);
    }

    template <class T, class Pred>
    [[nodiscard]] static bool eval_pred(const MutexGuard<T> &guard, Pred &pred) {
        if constexpr (!is_void_v<T>) {
            if constexpr (Invocable<Pred &, const T &>) {
                return static_cast<bool>(loia::invoke(pred, *guard));
            } else {
                return static_cast<bool>(loia::invoke(pred));
            }
        } else {
            return static_cast<bool>(loia::invoke(pred));
        }
    }

    // Internal leaf mutex (C++20 condition_variable_any design): never acquires any other lock while held,
    // so stop_source.request_stop() can wake parked waiters without ever touching a user mutex.
    detail::RawMutex inner_mu_{};
#if defined(_WIN32)
    alignas(8) unsigned char storage_[8]{};
#elif defined(__linux__) && defined(__x86_64__)
    alignas(8) unsigned char storage_[48]{};
#else
    alignas(8) unsigned char storage_[64]{};
#endif
};

struct OnceFlag {
    constexpr OnceFlag() noexcept = default;

    OnceFlag(const OnceFlag &) = delete;
    OnceFlag &operator=(const OnceFlag &) = delete;
    OnceFlag(OnceFlag &&) = delete;
    OnceFlag &operator=(OnceFlag &&) = delete;

private:
    template <class Fn, class... Args>
        requires(is_invocable_v<Fn, Args...>)
    friend void call_once(OnceFlag &flag, Fn &&fn, Args &&...args);

    // 0 = uninitialized, 1 = running, 2 = completed.
    u32 state_ = 0;
};

template <class Fn, class... Args>
    requires(is_invocable_v<Fn, Args...>)
void call_once(OnceFlag &flag, Fn &&fn, Args &&...args) {
    if (__atomic_load_n(&flag.state_, __ATOMIC_ACQUIRE) == 2u) {
        return;
    }
    auto thunk = [&]() { loia::invoke(loia::forward<Fn>(fn), loia::forward<Args>(args)...); };
    using Thunk = decltype(thunk);
    detail::call_once_slow(flag.state_, [](void *ctx) { (*static_cast<Thunk *>(ctx))(); }, static_cast<void *>(loia::addressof(thunk)));
}

} // namespace loia
