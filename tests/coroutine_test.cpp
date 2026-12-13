#include <loia/macros/test.h>

import loia.coroutine;
import loia.test;

std::coroutine_handle<> resume_from_header(loia::CoroutineHandle<> handle);

namespace {

struct Task {
    struct promise_type {
        promise_type() = default;
        int result = 0;

        Task get_return_object() { return Task{loia::CoroutineHandle<promise_type>::from_promise(*this)}; }

        loia::SuspendNever initial_suspend() noexcept { return {}; }

        loia::SuspendAlways final_suspend() noexcept { return {}; }

        void return_value(int n) noexcept { result = n; }

        void unhandled_exception() noexcept { loia::panic("unexpected exception"); }
    };

    loia::CoroutineHandle<promise_type> handle;

    explicit Task(decltype(handle) h) : handle(h) {}

    Task(const Task &) = delete;
    Task &operator=(const Task &) = delete;

    ~Task() { handle.destroy(); }
};

Task answer(int input) {
    co_await std::suspend_never{};
    co_await std::suspend_always{};
    co_return input + 1;
}

static_assert(loia::SameAs<loia::CoroutineTraits<Task, int>::promise_type, Task::promise_type>);
static_assert(loia::SameAs<std::coroutine_traits<Task, int>::promise_type, Task::promise_type>);
static_assert(loia::SameAs<loia::NoopCoroutinePromise, std::noop_coroutine_promise>);
static_assert(loia::SameAs<loia::NoopCoroutineHandle, std::noop_coroutine_handle>);

TEST("coroutine/suspend_and_resume_across_header_boundary") {
    auto task = answer(41);
    loia::CoroutineHandle<> erased = task.handle;
    REQUIRE(!erased.done());
    CHECK(task.handle.promise().result == 0);
    const auto resumed = resume_from_header(erased);
    CHECK(resumed == erased);
    CHECK(((resumed <=> erased) == 0));
    CHECK(resumed.done());
    CHECK(task.handle.promise().result == 42);
}

TEST("coroutine/noop_and_ordering") {
    loia::NoopCoroutineHandle noop = loia::noop_coroutine();
    noop.resume();
    noop.destroy();
    CHECK(!noop.done());
    std::coroutine_handle<> erased = noop;
    std::coroutine_handle<> empty;
    CHECK(erased == std::noop_coroutine());
    CHECK(erased != empty);
    CHECK(((empty <=> erased) < 0) == ((erased <=> empty) > 0));
    CHECK(((erased <=> empty) != 0));
}

} // namespace
