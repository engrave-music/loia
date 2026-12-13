module;

// Use the standard library's own definitions in the global module fragment
// so a handle can cross translation units that include <coroutine> directly.
#if __has_include(<__coroutine/coroutine_handle.h>) && __has_include(<__coroutine/coroutine_traits.h>) && \
    __has_include(<__coroutine/noop_coroutine_handle.h>) && __has_include(<__coroutine/trivial_awaitables.h>)
#include <__coroutine/coroutine_handle.h>
#include <__coroutine/coroutine_traits.h>
#include <__coroutine/noop_coroutine_handle.h>
#include <__coroutine/trivial_awaitables.h>
#else
#include <coroutine>
#endif

export module loia.coroutine;

export namespace std {

using std::coroutine_handle;
using std::coroutine_traits;
using std::noop_coroutine;
using std::noop_coroutine_handle;
using std::noop_coroutine_promise;
using std::operator==;
using std::operator<=>;
using std::suspend_always;
using std::suspend_never;

} // namespace std

export namespace loia {

template <class Promise = void>
using CoroutineHandle = std::coroutine_handle<Promise>;

template <class R, class... Args>
using CoroutineTraits = std::coroutine_traits<R, Args...>;

using NoopCoroutineHandle = std::noop_coroutine_handle;
using NoopCoroutinePromise = std::noop_coroutine_promise;
using SuspendAlways = std::suspend_always;
using SuspendNever = std::suspend_never;
using std::noop_coroutine;

} // namespace loia
