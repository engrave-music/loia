module;

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <time.h>
#endif

module loia.core;

namespace loia {

#if defined(_WIN32)

namespace {

i64 cached_qpc_frequency() noexcept {
    static i64 freq = 0;
    i64 f = __atomic_load_n(&freq, __ATOMIC_RELAXED);
    if (f == 0) {
        LARGE_INTEGER li{};
        QueryPerformanceFrequency(&li);
        f = static_cast<i64>(li.QuadPart);
        __atomic_store_n(&freq, f, __ATOMIC_RELAXED);
    }
    return f;
}

} // namespace

TimePoint SteadyClock::now() noexcept {
    const i64 freq = cached_qpc_frequency();
    LARGE_INTEGER li{};
    QueryPerformanceCounter(&li);
    const i64 q = static_cast<i64>(li.QuadPart);

    // Common 10 MHz QPC fast path on modern Windows.
    if (freq == 10'000'000LL) {
        return TimePoint(q * 100LL);
    }

    const u64 uq = static_cast<u64>(q);
    const u64 uf = static_cast<u64>(freq);
    const u64 whole = uq / uf;
    const u64 rem = uq % uf;

    // rem * 1e9 fits in u64 for any counter frequency up to ~18.4 GHz.
    u64 sub_ns = 0;
    if (uf <= 18'446'744'073ULL) {
        sub_ns = (rem * 1'000'000'000ULL) / uf;
    } else {
        sub_ns = static_cast<u64>((static_cast<double>(rem) * 1e9) / static_cast<double>(uf));
    }
    return TimePoint(static_cast<i64>(whole * 1'000'000'000ULL + sub_ns));
}

SystemTime SystemClock::now() noexcept {
    constexpr u64 kWinToUnixEpoch100ns = 116'444'736'000'000'000ULL;
    FILETIME ft{};
    GetSystemTimePreciseAsFileTime(&ft);
    const u64 ticks_100ns = (static_cast<u64>(ft.dwHighDateTime) << 32) | static_cast<u64>(ft.dwLowDateTime);
    const i64 unix_ns = static_cast<i64>(ticks_100ns - kWinToUnixEpoch100ns) * 100LL;
    return SystemTime::from_unix_epoch(Duration::ns(unix_ns));
}

#else

TimePoint SteadyClock::now() noexcept {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return TimePoint(static_cast<i64>(ts.tv_sec) * 1'000'000'000LL + static_cast<i64>(ts.tv_nsec));
}

SystemTime SystemClock::now() noexcept {
    struct timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    return SystemTime::from_unix_epoch(Duration::ns(static_cast<i64>(ts.tv_sec) * 1'000'000'000LL + static_cast<i64>(ts.tv_nsec)));
}

#endif

} // namespace loia
