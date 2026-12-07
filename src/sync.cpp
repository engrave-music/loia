#include "loia/sync.h"

#include "loia/alloc.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <errno.h>
#include <time.h>

#include <pthread.h>
#endif

namespace loia {

namespace {

constexpr usize kCondVarShardCount = 64;

struct alignas(64) CondVarWaiterShard {
    u32 count = 0;
};

// Statically zero-initialized sharded active-waiter table (no ctor/dtor, safe across static init/teardown).
// Preserves sizeof(CondVar) == 16 B (Win) / 88 B (Linux x86_64) while allowing notify_one()/notify_all()
// to skip inner_mu_ and OS wake calls whenever no waiter is active on the shard.
CondVarWaiterShard g_cv_waiters[kCondVarShardCount]{};

[[nodiscard]] inline u32 *condvar_shard(const CondVar *cv) noexcept {
    uptr x = reinterpret_cast<uptr>(cv) >> 4;
    x ^= x >> 6;
    x ^= x >> 12;
    return &g_cv_waiters[static_cast<usize>(x & (kCondVarShardCount - 1u))].count;
}

} // namespace

namespace detail {

void condvar_waiter_enter(const CondVar *cv) noexcept { __atomic_fetch_add(condvar_shard(cv), 1u, __ATOMIC_SEQ_CST); }

void condvar_waiter_leave(const CondVar *cv) noexcept { __atomic_fetch_sub(condvar_shard(cv), 1u, __ATOMIC_ACQ_REL); }

} // namespace detail

#if defined(_WIN32)

static_assert(sizeof(SRWLOCK) <= sizeof(detail::RawMutex));
static_assert(alignof(SRWLOCK) <= alignof(detail::RawMutex));
static_assert(sizeof(CONDITION_VARIABLE) <= 8);
static_assert(alignof(CONDITION_VARIABLE) <= 8);

namespace {

SRWLOCK *as_srw(unsigned char *storage) noexcept { return reinterpret_cast<SRWLOCK *>(storage); }

CONDITION_VARIABLE *as_cv(unsigned char *storage) noexcept { return reinterpret_cast<CONDITION_VARIABLE *>(storage); }

// Statically zero-initialized synchronization primitives for OnceFlag slow path
// (no destructor, safe across static init/teardown order).
SRWLOCK g_once_lock = SRWLOCK_INIT;
CONDITION_VARIABLE g_once_cv = CONDITION_VARIABLE_INIT;

void once_lock() noexcept { AcquireSRWLockExclusive(&g_once_lock); }

void once_unlock() noexcept { ReleaseSRWLockExclusive(&g_once_lock); }

void once_wait() noexcept { SleepConditionVariableSRW(&g_once_cv, &g_once_lock, INFINITE, 0); }

void once_broadcast() noexcept { WakeAllConditionVariable(&g_once_cv); }

} // namespace

namespace detail {

void RawMutex::lock() noexcept { AcquireSRWLockExclusive(as_srw(storage_)); }

bool RawMutex::try_lock() noexcept { return TryAcquireSRWLockExclusive(as_srw(storage_)) != 0; }

void RawMutex::unlock() noexcept { ReleaseSRWLockExclusive(as_srw(storage_)); }

} // namespace detail

CondVar::CondVar() noexcept { InitializeConditionVariable(as_cv(storage_)); }

CondVar::~CondVar() noexcept = default;

void CondVar::wait_raw(detail::RawMutex &mu) noexcept { SleepConditionVariableSRW(as_cv(storage_), as_srw(mu.storage_), INFINITE, 0); }

bool CondVar::wait_until_raw(detail::RawMutex &mu, TimePoint deadline) noexcept {
    constexpr u64 kMaxFiniteMs = 0xFFFFFFFEULL;
    for (;;) {
        const Duration rem = deadline - SteadyClock::now();
        const i64 rem_ns = rem.as_ns();
        if (rem_ns <= 0) {
            return false;
        }
        const u64 urem = static_cast<u64>(rem_ns);
        const u64 rem_ms = urem / 1'000'000ULL + ((urem % 1'000'000ULL) != 0ULL ? 1ULL : 0ULL);
        const DWORD chunk = rem_ms > kMaxFiniteMs ? static_cast<DWORD>(kMaxFiniteMs) : static_cast<DWORD>(rem_ms);
        if (SleepConditionVariableSRW(as_cv(storage_), as_srw(mu.storage_), chunk, 0) != 0) {
            return true;
        }
        if (GetLastError() == ERROR_TIMEOUT) {
            if (SteadyClock::now() >= deadline) {
                return false;
            }
            continue;
        }
        return SteadyClock::now() < deadline;
    }
}

void CondVar::notify_one() noexcept {
    if (__atomic_load_n(condvar_shard(this), __ATOMIC_SEQ_CST) == 0u) {
        return;
    }
    inner_mu_.lock();
    WakeConditionVariable(as_cv(storage_));
    inner_mu_.unlock();
}

void CondVar::notify_all() noexcept {
    if (__atomic_load_n(condvar_shard(this), __ATOMIC_SEQ_CST) == 0u) {
        return;
    }
    inner_mu_.lock();
    WakeAllConditionVariable(as_cv(storage_));
    inner_mu_.unlock();
}

void CondVar::notify_all_raw() noexcept { WakeAllConditionVariable(as_cv(storage_)); }

#else

static_assert(sizeof(pthread_mutex_t) <= sizeof(detail::RawMutex));
static_assert(alignof(pthread_mutex_t) <= alignof(detail::RawMutex));
#if defined(__linux__) && defined(__x86_64__)
static_assert(sizeof(pthread_cond_t) <= 48);
#else
static_assert(sizeof(pthread_cond_t) <= 64);
#endif
static_assert(alignof(pthread_cond_t) <= 8);

namespace {

pthread_mutex_t *as_pm(unsigned char *storage) noexcept { return reinterpret_cast<pthread_mutex_t *>(storage); }

pthread_cond_t *as_pc(unsigned char *storage) noexcept { return reinterpret_cast<pthread_cond_t *>(storage); }

pthread_mutex_t g_once_lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_once_cv = PTHREAD_COND_INITIALIZER;

void once_lock() noexcept { pthread_mutex_lock(&g_once_lock); }

void once_unlock() noexcept { pthread_mutex_unlock(&g_once_lock); }

void once_wait() noexcept { pthread_cond_wait(&g_once_cv, &g_once_lock); }

void once_broadcast() noexcept { pthread_cond_broadcast(&g_once_cv); }

} // namespace

namespace detail {

#if !defined(__linux__)
RawMutex::RawMutex() noexcept { pthread_mutex_init(as_pm(storage_), nullptr); }
#endif

RawMutex::~RawMutex() noexcept { pthread_mutex_destroy(as_pm(storage_)); }

void RawMutex::lock() noexcept { pthread_mutex_lock(as_pm(storage_)); }

bool RawMutex::try_lock() noexcept { return pthread_mutex_trylock(as_pm(storage_)) == 0; }

void RawMutex::unlock() noexcept { pthread_mutex_unlock(as_pm(storage_)); }

} // namespace detail

CondVar::CondVar() noexcept {
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(as_pc(storage_), &attr);
    pthread_condattr_destroy(&attr);
}

CondVar::~CondVar() noexcept { pthread_cond_destroy(as_pc(storage_)); }

void CondVar::wait_raw(detail::RawMutex &mu) noexcept { pthread_cond_wait(as_pc(storage_), as_pm(mu.storage_)); }

bool CondVar::wait_until_raw(detail::RawMutex &mu, TimePoint deadline) noexcept {
    const i64 ns = deadline.since_epoch().as_ns();
    if (ns <= 0) {
        return false;
    }
    struct timespec ts{};
    ts.tv_sec = static_cast<time_t>(ns / 1'000'000'000LL);
    ts.tv_nsec = static_cast<long>(ns % 1'000'000'000LL);
    const int rc = pthread_cond_timedwait(as_pc(storage_), as_pm(mu.storage_), &ts);
    return rc != ETIMEDOUT;
}

void CondVar::notify_one() noexcept {
    if (__atomic_load_n(condvar_shard(this), __ATOMIC_SEQ_CST) == 0u) {
        return;
    }
    inner_mu_.lock();
    pthread_cond_signal(as_pc(storage_));
    inner_mu_.unlock();
}

void CondVar::notify_all() noexcept {
    if (__atomic_load_n(condvar_shard(this), __ATOMIC_SEQ_CST) == 0u) {
        return;
    }
    inner_mu_.lock();
    pthread_cond_broadcast(as_pc(storage_));
    inner_mu_.unlock();
}

void CondVar::notify_all_raw() noexcept { pthread_cond_broadcast(as_pc(storage_)); }

#endif

namespace detail {

struct StopState {
    u32 ref_count = 1;
    u32 stop_requested = 0;
    RawMutex mu{};
    CondVar done_cv{};
    StopWaiter *head = nullptr;
};

StopState *try_make_stop_state() noexcept {
    void *mem = loia::alloc_bytes(sizeof(StopState), alignof(StopState));
    if (!mem) return nullptr;
    return loia::construct_at(static_cast<StopState *>(mem));
}

StopState *make_stop_state() noexcept {
    StopState *state = try_make_stop_state();
    if (!state) loia::oom_abort();
    return state;
}

void stop_state_retain(StopState *state) noexcept { __atomic_fetch_add(&state->ref_count, 1u, __ATOMIC_RELAXED); }

void stop_state_release(StopState *state) noexcept {
    if (__atomic_fetch_sub(&state->ref_count, 1u, __ATOMIC_ACQ_REL) == 1u) {
        loia::destroy_at(state);
        loia::free_bytes(state, sizeof(StopState), alignof(StopState));
    }
}

bool stop_state_is_requested(const StopState *state) noexcept { return __atomic_load_n(&state->stop_requested, __ATOMIC_ACQUIRE) != 0u; }

bool stop_state_register_waiter(StopState *state, StopWaiter *waiter) noexcept {
    state->mu.lock();
    if (__atomic_load_n(&state->stop_requested, __ATOMIC_ACQUIRE) != 0u) {
        state->mu.unlock();
        return false;
    }
    waiter->prev = nullptr;
    waiter->next = state->head;
    if (state->head != nullptr) {
        state->head->prev = waiter;
    }
    state->head = waiter;
    waiter->linked = true;
    waiter->notifying = false;
    state->mu.unlock();
    return true;
}

void stop_state_unregister_waiter(StopState *state, StopWaiter *waiter) noexcept {
    state->mu.lock();
    if (waiter->linked) {
        if (waiter->prev != nullptr) {
            waiter->prev->next = waiter->next;
        } else {
            state->head = waiter->next;
        }
        if (waiter->next != nullptr) {
            waiter->next->prev = waiter->prev;
        }
        waiter->prev = nullptr;
        waiter->next = nullptr;
        waiter->linked = false;
        state->mu.unlock();
        return;
    }
    // Wait until any in-flight stop_state_request_stop() finishes touching waiter->inner_mu / waiter->cv.
    // Because request_stop() only locks leaf inner_mu (never any user mutex), waiting here under state->mu
    // cannot deadlock even while the caller holds user_mu.
    while (waiter->notifying) {
        state->done_cv.wait_raw(state->mu);
    }
    state->mu.unlock();
}

bool stop_state_request_stop(StopState *state) noexcept {
    if (__atomic_exchange_n(&state->stop_requested, 1u, __ATOMIC_ACQ_REL) != 0u) {
        return false;
    }
    state->mu.lock();
    while (state->head != nullptr) {
        StopWaiter *w = state->head;
        state->head = w->next;
        if (state->head != nullptr) {
            state->head->prev = nullptr;
        }
        w->prev = nullptr;
        w->next = nullptr;
        w->linked = false;
        w->notifying = true;
        RawMutex *const inner_mu = w->inner_mu;
        CondVar *const cv = w->cv;
        state->mu.unlock();

        // Synchronize via CondVar's leaf inner_mu (never any user mutex!) to eliminate lost wakeups
        // and self-deadlock/ABBA when request_stop() is called while holding a user mutex.
        inner_mu->lock();
        cv->notify_all_raw();
        inner_mu->unlock();

        state->mu.lock();
        w->notifying = false;
        state->done_cv.notify_all_raw();
    }
    state->mu.unlock();
    return true;
}

namespace {

// Resets state to 0 if fn unwinds (in exceptions-enabled builds) without using try/catch,
// so this compiles cleanly under both -fno-exceptions and exceptions-enabled builds.
struct OnceRollbackGuard {
    u32 *state = nullptr;
    bool committed = false;

    ~OnceRollbackGuard() noexcept {
        if (!committed) {
            once_lock();
            __atomic_store_n(state, 0u, __ATOMIC_RELEASE);
            once_broadcast();
            once_unlock();
        }
    }
};

} // namespace

void call_once_slow(u32 &state, void (*fn)(void *), void *ctx) {
    once_lock();
    for (;;) {
        const u32 cur = __atomic_load_n(&state, __ATOMIC_ACQUIRE);
        if (cur == 2u) {
            once_unlock();
            return;
        }
        if (cur == 0u) {
            __atomic_store_n(&state, 1u, __ATOMIC_RELAXED);
            break;
        }
        once_wait();
    }
    once_unlock();

    OnceRollbackGuard guard{&state, false};
    fn(ctx);

    once_lock();
    __atomic_store_n(&state, 2u, __ATOMIC_RELEASE);
    guard.committed = true;
    once_broadcast();
    once_unlock();
}

} // namespace detail

} // namespace loia
