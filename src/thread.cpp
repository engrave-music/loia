module;

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <process.h>
#include <windows.h>
#else
#include <errno.h>
#include <time.h>

#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#endif

module loia.sys;

import loia.core;
import loia.mem;

namespace loia {

#if defined(_WIN32)

namespace {

unsigned __stdcall win_thread_entry(void *raw) noexcept {
    auto *task = static_cast<detail::ThreadTask *>(raw);
    task->run(task);
    return 0;
}

} // namespace

namespace detail {

ThreadStartResult thread_spawn(ThreadTask *task) noexcept {
    unsigned tid = 0;
    const uptr handle = _beginthreadex(nullptr, 0, &win_thread_entry, task, 0, &tid);
    if (handle == 0) {
        return {};
    }
    return ThreadStartResult{static_cast<u64>(handle), ThreadId(static_cast<u64>(tid)), true};
}

bool thread_spawn_detached(ThreadTask *task) noexcept {
    unsigned tid = 0;
    const uptr handle = _beginthreadex(nullptr, 0, &win_thread_entry, task, 0, &tid);
    if (handle == 0) {
        return false;
    }
    CloseHandle(reinterpret_cast<HANDLE>(handle));
    return true;
}

void thread_join(u64 handle) noexcept {
    HANDLE h = reinterpret_cast<HANDLE>(static_cast<uptr>(handle));
    WaitForSingleObject(h, INFINITE);
    CloseHandle(h);
}

u32 thread_hardware_concurrency() noexcept {
    DWORD count = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (count == 0) {
        SYSTEM_INFO si{};
        GetSystemInfo(&si);
        count = si.dwNumberOfProcessors;
    }
    return static_cast<u32>(count);
}

} // namespace detail

namespace this_thread {

ThreadId id() noexcept { return ThreadId(static_cast<u64>(GetCurrentThreadId())); }

void sleep_for(Duration d) noexcept {
    const i64 ns = d.as_ns();
    if (ns <= 0) return;

    const u64 uns = static_cast<u64>(ns);
    u64 remaining_ms = uns / 1'000'000ULL + ((uns % 1'000'000ULL) != 0ULL ? 1ULL : 0ULL);
    constexpr u64 kMaxChunk = 0xFFFFFFFEULL;
    while (remaining_ms > 0) {
        const DWORD chunk = remaining_ms > kMaxChunk ? static_cast<DWORD>(kMaxChunk) : static_cast<DWORD>(remaining_ms);
        Sleep(chunk);
        remaining_ms -= chunk;
    }
}

void yield() noexcept { SwitchToThread(); }

} // namespace this_thread

#else

static_assert(sizeof(pthread_t) <= sizeof(u64));

namespace {

void *posix_thread_entry(void *raw) noexcept {
    auto *task = static_cast<detail::ThreadTask *>(raw);
    task->run(task);
    return nullptr;
}

u64 encode_pthread(pthread_t pt) noexcept {
    u64 v = 0;
    __builtin_memcpy(&v, &pt, sizeof(pt));
    return v;
}

pthread_t decode_pthread(u64 v) noexcept {
    pthread_t pt{};
    __builtin_memcpy(&pt, &v, sizeof(pt));
    return pt;
}

} // namespace

namespace detail {

ThreadStartResult thread_spawn(ThreadTask *task) noexcept {
    pthread_t pt{};
    if (pthread_create(&pt, nullptr, &posix_thread_entry, task) != 0) {
        return {};
    }
    const u64 encoded = encode_pthread(pt);
    return ThreadStartResult{encoded, ThreadId(encoded), true};
}

bool thread_spawn_detached(ThreadTask *task) noexcept {
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) {
        return false;
    }
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t pt{};
    const int rc = pthread_create(&pt, &attr, &posix_thread_entry, task);
    pthread_attr_destroy(&attr);
    return rc == 0;
}

void thread_join(u64 handle) noexcept { pthread_join(decode_pthread(handle), nullptr); }

u32 thread_hardware_concurrency() noexcept {
    const long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? static_cast<u32>(n) : 0u;
}

} // namespace detail

namespace this_thread {

ThreadId id() noexcept { return ThreadId(encode_pthread(pthread_self())); }

void sleep_for(Duration d) noexcept {
    const i64 ns = d.as_ns();
    if (ns <= 0) return;

    struct timespec req{};
    req.tv_sec = static_cast<time_t>(ns / 1'000'000'000LL);
    req.tv_nsec = static_cast<long>(ns % 1'000'000'000LL);
    struct timespec rem{};
    while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
        req = rem;
    }
}

void yield() noexcept { sched_yield(); }

} // namespace this_thread

#endif

} // namespace loia
