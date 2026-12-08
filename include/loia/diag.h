#pragma once

#include "loia/effect.h"
#include "loia/optional.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

// Pure type-kind class-head constraint (completeness-free so pointers like DiagScope<Self> *
// can be named inside Self, per docs/contracts.md).
template <class T>
concept DiagPayloadTypeKind =
    SingleObjectType<T> && !is_never_v<T> && !SameAs<remove_cv_t<T>, InPlaceT> && !SameAs<remove_cv_t<T>, NullOptT>;

// Full diagnostic payload contract (requires complete T): single nothrow-move-constructible
// Optional-compatible object type so replace() always stages safely on the stack.
template <class T>
concept ValidDiagPayload =
    DiagPayloadTypeKind<T> && NothrowMoveOrImmovable<T> && is_nothrow_move_constructible_v<T> && requires { typename Optional<T>; };

// Cross-module TLS customization point for DiagScope<T>. Primary template uses a
// zero-initialized constinit thread_local pointer for single-image / static-link builds.
// Cross-DLL/DSO payloads may specialize loia::DiagSlot<T> to return an exported void *&.
template <class T>
struct DiagSlot {
    static void *&head() noexcept {
        static constinit thread_local void *slot = nullptr;
        return slot;
    }
};

template <DiagPayloadTypeKind T>
class [[nodiscard]] DiagScope;

namespace detail {

template <DiagPayloadTypeKind T>
inline DiagScope<T> *diag_head() noexcept {
    return static_cast<DiagScope<T> *>(DiagSlot<T>::head());
}

template <DiagPayloadTypeKind T>
inline void set_diag_head(DiagScope<T> *scope) noexcept {
    DiagSlot<T>::head() = static_cast<void *>(scope);
}

template <class T, class... Args>
inline bool diag_is_exact_self(const T *slot_ptr, const Args &...args) noexcept {
    if constexpr (sizeof...(Args) == 1) {
        auto check = [slot_ptr](const auto &arg) noexcept {
            if constexpr (SameAs<remove_cvref_t<decltype(arg)>, remove_cv_t<T>>) {
                return static_cast<const void *>(loia::addressof(arg)) == static_cast<const void *>(slot_ptr);
            } else {
                return false;
            }
        };
        return (check(args) || ...);
    } else {
        loia::ignore = slot_ptr;
        return false;
    }
}

} // namespace detail

// Operation-owned, thread-affine, LIFO scoped diagnostic sink holding bounded inline
// Optional<T> storage (zero heap allocation for the slot itself).
//
// Captures the first terminal failure by default (first-failure-wins), isolates nested
// or recovered attempts by shadowing any outer DiagScope<T>, guards against re-entrant
// construction/copy/destruction and self-aliasing replacements, enforces LIFO destruction
// in both debug and release builds via loia::panic(), and supports explicit
// snapshot/take/adopt transfer across async boundaries.
template <DiagPayloadTypeKind T>
class [[nodiscard]] DiagScope {
    static_assert(NothrowMoveOrImmovable<T>, "loia::DiagScope forbids throwing destructors and throwing move operations");
    static_assert(is_nothrow_move_constructible_v<T>, "loia::DiagScope requires a nothrow-move-constructible payload type");

public:
    using value_type = T;

    DiagScope() noexcept : prev_(nullptr), slot_() {
        prev_ = detail::diag_head<T>();
        detail::set_diag_head<T>(this);
    }

    // Construct `slot_` BEFORE reading `diag_head<T>()` so an initial payload move
    // constructor that closes an enclosing DiagScope<T> leaves `prev_` exact.
    explicit DiagScope(Optional<T> initial) noexcept : prev_(nullptr), slot_(loia::move(initial)) {
        prev_ = detail::diag_head<T>();
        detail::set_diag_head<T>(this);
    }

    DiagScope(const DiagScope &) = delete;
    DiagScope &operator=(const DiagScope &) = delete;
    DiagScope(DiagScope &&) = delete;
    DiagScope &operator=(DiagScope &&) = delete;

    ~DiagScope() noexcept {
        if (busy_) [[unlikely]] {
            detail::panic_cstr("DiagScope destroyed while diagnostic operation is in progress");
        }
        if (detail::diag_head<T>() != this) [[unlikely]] {
            detail::panic_cstr("DiagScope destroyed out of LIFO order");
        }
        detail::set_diag_head<T>(prev_);
        busy_ = true;
        slot_.reset();
        busy_ = false;
    }

    [[nodiscard]] bool has_value() const noexcept { return slot_.has_value(); }

    [[nodiscard]] bool is_busy() const noexcept { return busy_; }

    [[nodiscard]] explicit operator bool() const noexcept
        requires(!SameAs<remove_cv_t<T>, bool>)
    {
        return slot_.has_value();
    }

    [[nodiscard]] bool has_outer() const noexcept { return prev_ != nullptr; }

    [[nodiscard]] T *get_if() noexcept [[clang::lifetimebound]] {
        return (!busy_ && slot_.has_value()) ? loia::addressof(*slot_) : nullptr;
    }

    [[nodiscard]] const T *get_if() const noexcept [[clang::lifetimebound]] {
        return (!busy_ && slot_.has_value()) ? loia::addressof(*slot_) : nullptr;
    }

    [[nodiscard]] T &value() & noexcept [[clang::lifetimebound]] { return slot_.value(); }

    [[nodiscard]] const T &value() const & noexcept [[clang::lifetimebound]] { return slot_.value(); }

    void clear() noexcept {
        if (busy_) return;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        slot_.reset();
    }

    void reset() noexcept { clear(); }

    // Moves the captured diagnostic out (emptying this slot) for transfer across async boundaries.
    [[nodiscard]] Optional<T> take() noexcept {
        if (busy_ || !slot_.has_value()) return nullopt;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        return slot_.take();
    }

    // Copies the captured diagnostic without clearing this slot (re-entrancy guarded).
    [[nodiscard]] Optional<T> snapshot() const noexcept(is_nothrow_copy_constructible_v<T>)
        requires(is_copy_constructible_v<T>)
    {
        if (busy_ || !slot_.has_value()) return nullopt;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        return slot_;
    }

    // Adopts an externally captured diagnostic (e.g., on an async continuation thread)
    // using first-failure-wins semantics. Returns true if stored.
    bool adopt(Optional<T> incoming) noexcept {
        if (busy_ || !incoming.has_value() || slot_.has_value()) return false;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        slot_.emplace(loia::move(*incoming));
        return true;
    }

    // Forwards this scope's captured diagnostic to the immediately enclosing DiagScope<T>
    // (respecting first-failure-wins on the outer scope) and clears this slot on transfer.
    bool propagate() noexcept {
        if (busy_ || !slot_.has_value() || prev_ == nullptr || prev_->busy_ || prev_->slot_.has_value()) return false;
        busy_ = true;
        prev_->busy_ = true;
        auto release = loia::make_defer([this]() noexcept {
            prev_->busy_ = false;
            busy_ = false;
        });
        prev_->slot_.emplace(loia::move(*slot_));
        slot_.reset();
        return true;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    bool try_capture(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if (busy_ || slot_.has_value()) return false;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        slot_.emplace(loia::forward<Args>(args)...);
        return true;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    bool replace(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
        if (busy_) return false;
        if (slot_.has_value() && detail::diag_is_exact_self(loia::addressof(*slot_), args...)) {
            return true;
        }
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        // Always stage on the stack before mutating slot_ so arguments borrowing from
        // inside slot_ (e.g. scope.value().msg) remain alive during construction.
        T staged(loia::forward<Args>(args)...);
        slot_.emplace(loia::move(staged));
        return true;
    }

    template <class Fn>
        requires(Invocable<Fn, T &>)
    bool try_amend(Fn &&fn) noexcept(is_nothrow_invocable_v<Fn, T &>) {
        if (busy_ || !slot_.has_value()) return false;
        busy_ = true;
        auto release = loia::make_defer([this]() noexcept { busy_ = false; });
        loia::invoke(loia::forward<Fn>(fn), *slot_);
        return true;
    }

private:
    DiagScope *prev_ = nullptr;
    Optional<T> slot_{};
    mutable bool busy_ = false;
};

template <ValidDiagPayload T>
[[nodiscard]] inline bool has_diag_scope() noexcept {
    return detail::diag_head<T>() != nullptr;
}

template <ValidDiagPayload T>
[[nodiscard]] inline bool has_diag() noexcept {
    const DiagScope<T> *head = detail::diag_head<T>();
    return head != nullptr && !head->is_busy() && head->has_value();
}

// Records a diagnostic into the active DiagScope<T> using first-failure-wins semantics.
// Returns true if captured, false if no scope is active, busy, or already occupied.
template <class U>
    requires(ValidDiagPayload<remove_cvref_t<U>> && is_constructible_v<remove_cvref_t<U>, U>)
inline bool emit_diag(U &&val) noexcept(is_nothrow_constructible_v<remove_cvref_t<U>, U>) {
    using T = remove_cvref_t<U>;
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->try_capture(loia::forward<U>(val));
}

// In-place first-failure-wins diagnostic capture (avoids constructing arguments when inactive/occupied).
template <ValidDiagPayload T, class... Args>
    requires(is_constructible_v<T, Args...>)
inline bool emplace_diag(Args &&...args) noexcept(is_nothrow_constructible_v<T, Args...>) {
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->try_capture(loia::forward<Args>(args)...);
}

// Lazily builds and captures T ONLY when an active DiagScope<T> exists, is not busy,
// and is currently empty. Re-fetches the active TLS scope after `make()` runs so
// callbacks that destroy or switch DiagScope<T> cannot cause a stale-pointer write.
template <ValidDiagPayload T, class Fn>
    requires(Invocable<Fn> && is_constructible_v<T, invoke_result_t<Fn>>)
inline bool emit_diag_lazy(Fn &&make) noexcept(is_nothrow_invocable_v<Fn> && is_nothrow_constructible_v<T, invoke_result_t<Fn>>) {
    const DiagScope<T> *probe = detail::diag_head<T>();
    if (probe == nullptr || probe->is_busy() || probe->has_value()) return false;
    T staged(loia::invoke(loia::forward<Fn>(make)));
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->try_capture(loia::move(staged));
}

// Explicitly overwrites any existing diagnostic in the active DiagScope<T> (self-alias safe).
template <class U>
    requires(ValidDiagPayload<remove_cvref_t<U>> && is_constructible_v<remove_cvref_t<U>, U>)
inline bool replace_diag(U &&val) noexcept(is_nothrow_constructible_v<remove_cvref_t<U>, U>) {
    using T = remove_cvref_t<U>;
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->replace(loia::forward<U>(val));
}

// Enriches an already-captured diagnostic in place (no-op if no scope, busy, or empty).
template <ValidDiagPayload T, class Fn>
    requires(Invocable<Fn, T &>)
inline bool amend_diag(Fn &&fn) noexcept(is_nothrow_invocable_v<Fn, T &>) {
    DiagScope<T> *head = detail::diag_head<T>();
    if (head == nullptr) return false;
    return head->try_amend(loia::forward<Fn>(fn));
}

// Optional non-terminal warning delivery built on loia::EffectScope.
// Defaults to a no-op when no warning handler is installed.
template <SingleObjectType Warning>
struct DiagWarning {
    using Request = Warning;
    using Reply = void;

    static void default_handle(const Warning &) noexcept {}
};

template <SingleObjectType Warning>
inline void emit_warning(const Warning &warning) noexcept {
    loia::perform<DiagWarning<Warning>>(warning);
}

template <SingleObjectType Warning, class Fn>
    requires(Invocable<Fn> && is_constructible_v<Warning, invoke_result_t<Fn>>)
inline void emit_warning_lazy(Fn &&make) noexcept(is_nothrow_invocable_v<Fn> && is_nothrow_constructible_v<Warning, invoke_result_t<Fn>>) {
    if (loia::has_handler<DiagWarning<Warning>>()) {
        Warning w(loia::invoke(loia::forward<Fn>(make)));
        loia::perform<DiagWarning<Warning>>(w);
    }
}

} // namespace loia
