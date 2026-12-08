#pragma once

#include "loia/fn.h"
#include "loia/optional.h"
#include "loia/traits.h"
#include "loia/utility.h"

namespace loia {

enum class UnhandledEffect : u8 {
    Trap,
};

// Reply types for EffectTag: unqualified void or a single nothrow-move-constructible
// Optional-compatible object type (reference replies, const void, Never, InPlaceT, and
// NullOptT are forbidden).
template <class R>
concept ValidEffectReply =
    SameAs<R, void> || (SingleObjectType<R> && !is_never_v<R> && !SameAs<remove_cv_t<R>, InPlaceT> && !SameAs<remove_cv_t<R>, NullOptT> &&
                        NothrowMoveOrImmovable<R> && is_nothrow_move_constructible_v<R> && requires { typename Optional<R>; });

// An EffectTag defines a typed Request -> Reply tail-resumptive effect.
template <class Tag>
concept EffectTag = requires {
    typename Tag::Request;
    typename Tag::Reply;
} && (SameAs<typename Tag::Request, void> || SingleObjectType<typename Tag::Request>) && ValidEffectReply<typename Tag::Reply>;

// TLS state separating the strict LIFO installed-scope stack from the active dispatch
// cursor and active dispatch-frame restore chain. This guarantees:
// 1. Out-of-order destruction (including destroying an outer scope from an inner handler)
//    always panics in both debug and release builds.
// 2. Valid LIFO destruction of an inner-installed scope during outer.perform() updates
//    any saved dispatch cursors so restoration can never dangle.
// 3. A scope installed during a handler that survives the handler's return remains active
//    and splices cleanly above the restored cursor.
struct EffectSlotState {
    void *installed = nullptr;
    void *dispatch = nullptr;
    void *frames = nullptr;
};

// Cross-module TLS customization point. Primary template uses a zero-initialized
// constinit thread_local EffectSlotState for single-image / static-link tags. Cross-DLL
// or hidden-visibility DSO tags may specialize loia::EffectSlot<Tag> to return an
// exported EffectSlotState &.
template <class Tag>
struct EffectSlot {
    static EffectSlotState &state() noexcept {
        static constinit thread_local EffectSlotState slot{};
        return slot;
    }
};

template <EffectTag Tag>
class Outer;

namespace detail {

union EffectCtx {
    void *obj = nullptr;
    void (*fn)();
};

template <class Tag, bool VoidReq = is_void_v<typename Tag::Request>>
struct EffectFnTraits {
    using Request = typename Tag::Request;
    using Reply = typename Tag::Reply;
    using ReqParam = const Request &;
    using InvokeFn = Reply (*)(EffectCtx, const Request &, const Outer<Tag> &) noexcept;
    using FullFnPtr = Reply (*)(const Request &, const Outer<Tag> &) noexcept;
    using SimpleFnPtr = Reply (*)(const Request &) noexcept;
};

template <class Tag>
struct EffectFnTraits<Tag, true> {
    using Request = void;
    using Reply = typename Tag::Reply;
    using ReqParam = Void;
    using InvokeFn = Reply (*)(EffectCtx, const Outer<Tag> &) noexcept;
    using FullFnPtr = Reply (*)(const Outer<Tag> &) noexcept;
    using SimpleFnPtr = Reply (*)() noexcept;
};

template <class Tag>
struct EffectNode {
    using InvokeFn = typename EffectFnTraits<Tag>::InvokeFn;

    EffectNode *prev_installed = nullptr;
    EffectNode *prev_dispatch = nullptr;
    EffectCtx ctx{};
    InvokeFn invoke = nullptr;
    usize dispatch_depth = 0;
};

template <class Tag>
struct EffectDispatchFrame {
    EffectDispatchFrame *prev_frame = nullptr;
    EffectNode<Tag> *saved_dispatch = nullptr;
};

template <class R, class F, class... Args>
consteval bool valid_effect_callable() noexcept {
    if constexpr (!is_nothrow_invocable_r_v<R, F, Args...>) {
        return false;
    } else if constexpr (is_void_v<R>) {
        return true;
    } else {
        return !reference_converts_from_temporary_v<R, invoke_result_t<F, Args...>>;
    }
}

template <class Tag, class F>
consteval bool effect_handler_takes_outer() noexcept {
    using Req = typename Tag::Request;
    using Rep = typename Tag::Reply;
    if constexpr (is_void_v<Req>) {
        return valid_effect_callable<Rep, F, const Outer<Tag> &>();
    } else {
        return valid_effect_callable<Rep, F, const Req &, const Outer<Tag> &>();
    }
}

template <class Tag, class F>
consteval bool effect_handler_no_outer() noexcept {
    using Req = typename Tag::Request;
    using Rep = typename Tag::Reply;
    if constexpr (is_void_v<Req>) {
        return valid_effect_callable<Rep, F>();
    } else {
        return valid_effect_callable<Rep, F, const Req &>();
    }
}

template <class Tag, class F>
concept ValidEffectFunctor =
    !is_pointer_v<remove_cvref_t<F>> && !is_function_v<remove_reference_t<F>> && !is_volatile_v<remove_reference_t<F>> &&
    !is_fn_ref_v<remove_cvref_t<F>> && (effect_handler_takes_outer<Tag, F &>() || effect_handler_no_outer<Tag, F &>());

template <class Tag>
consteval bool has_effect_default() noexcept {
    using Req = typename Tag::Request;
    using Rep = typename Tag::Reply;
    if constexpr (is_void_v<Req>) {
        if constexpr (requires {
                          { Tag::default_handle() } noexcept;
                      }) {
            using Ret = decltype(Tag::default_handle());
            if constexpr (is_void_v<Rep>) {
                return is_void_v<Ret>;
            } else {
                return is_nothrow_convertible_v<Ret, Rep>;
            }
        } else {
            return false;
        }
    } else {
        if constexpr (requires(const Req &req) {
                          { Tag::default_handle(req) } noexcept;
                      }) {
            using Ret = decltype(Tag::default_handle(loia::declval<const Req &>()));
            if constexpr (is_void_v<Rep>) {
                return is_void_v<Ret>;
            } else {
                return is_nothrow_convertible_v<Ret, Rep>;
            }
        } else {
            return false;
        }
    }
}

template <class Tag>
consteval bool has_effect_trap() noexcept {
    if constexpr (requires {
                      { Tag::unhandled } -> ConvertibleTo<UnhandledEffect>;
                  }) {
        return Tag::unhandled == UnhandledEffect::Trap;
    } else {
        return false;
    }
}

template <class Tag>
concept PerformableEffectTag = EffectTag<Tag> && (has_effect_default<Tag>() != has_effect_trap<Tag>());

[[noreturn]] [[gnu::cold, gnu::noinline]] inline void unhandled_effect_trap() noexcept {
    detail::panic_cstr("unhandled effect performed without an active EffectScope");
}

template <class Tag>
inline EffectNode<Tag> *effect_dispatch_head() noexcept {
    return static_cast<EffectNode<Tag> *>(EffectSlot<Tag>::state().dispatch);
}

template <class Tag>
struct EffectDispatchGuard {
    using Node = EffectNode<Tag>;
    using Frame = EffectDispatchFrame<Tag>;

    EffectSlotState *st;
    Node *node;
    Node *base_dispatch;
    Frame frame;

    explicit EffectDispatchGuard(Node *n) noexcept
        : st(&EffectSlot<Tag>::state()), node(n), base_dispatch(n->prev_dispatch),
          frame{static_cast<Frame *>(st->frames), static_cast<Node *>(st->dispatch)} {
        ++node->dispatch_depth;
        st->frames = static_cast<void *>(&frame);
        st->dispatch = static_cast<void *>(base_dispatch);
    }

    ~EffectDispatchGuard() noexcept {
        --node->dispatch_depth;
        st->frames = static_cast<void *>(frame.prev_frame);
        auto *cur = static_cast<Node *>(st->dispatch);
        if (cur == base_dispatch) {
            st->dispatch = static_cast<void *>(frame.saved_dispatch);
        } else {
            // One or more scopes installed during dispatch survived this handler's return.
            // Splice the bottom surviving scope onto the saved outer dispatch cursor so
            // surviving scopes stay active now and restore the outer chain when closed.
            while (cur != nullptr && cur->prev_dispatch != base_dispatch) {
                cur = cur->prev_dispatch;
            }
            if (cur != nullptr) {
                cur->prev_dispatch = frame.saved_dispatch;
            }
        }
    }

    EffectDispatchGuard(const EffectDispatchGuard &) = delete;
    EffectDispatchGuard &operator=(const EffectDispatchGuard &) = delete;
};

template <EffectTag Tag>
    requires(is_void_v<typename Tag::Request>)
inline typename Tag::Reply dispatch_effect_node(EffectNode<Tag> *node) noexcept {
    EffectDispatchGuard<Tag> guard(node);
    const Outer<Tag> outer(node->prev_dispatch);
    return node->invoke(node->ctx, outer);
}

template <EffectTag Tag>
    requires(!is_void_v<typename Tag::Request>)
inline typename Tag::Reply dispatch_effect_node(EffectNode<Tag> *node, typename EffectFnTraits<Tag>::ReqParam req) noexcept {
    EffectDispatchGuard<Tag> guard(node);
    const Outer<Tag> outer(node->prev_dispatch);
    return node->invoke(node->ctx, req, outer);
}

template <PerformableEffectTag Tag>
    requires(is_void_v<typename Tag::Request>)
inline typename Tag::Reply fallback_effect() noexcept {
    if constexpr (has_effect_default<Tag>()) {
        return Tag::default_handle();
    } else {
        unhandled_effect_trap();
    }
}

template <PerformableEffectTag Tag>
    requires(!is_void_v<typename Tag::Request>)
inline typename Tag::Reply fallback_effect(typename EffectFnTraits<Tag>::ReqParam req) noexcept {
    if constexpr (has_effect_default<Tag>()) {
        return Tag::default_handle(req);
    } else {
        unhandled_effect_trap();
    }
}

} // namespace detail

// Noncopyable, nonmovable borrowed view of the enclosing handler chain for Tag.
// Passed by `const Outer<Tag> &` to handlers so it cannot be copied and outlive dispatch.
template <EffectTag Tag>
class Outer {
    using Node = detail::EffectNode<Tag>;
    using Traits = detail::EffectFnTraits<Tag>;

public:
    using Request = typename Tag::Request;
    using Reply = typename Tag::Reply;

    Outer() = delete;
    Outer(const Outer &) = delete;
    Outer &operator=(const Outer &) = delete;
    Outer(Outer &&) = delete;
    Outer &operator=(Outer &&) = delete;

    [[nodiscard]] constexpr bool has_handler() const noexcept { return node_ != nullptr; }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return node_ != nullptr; }

    [[nodiscard]] Optional<Reply> try_perform() const noexcept
        requires(is_void_v<Request>)
    {
        if (node_ == nullptr) return nullopt;
        if constexpr (is_void_v<Reply>) {
            detail::dispatch_effect_node<Tag>(node_);
            return Optional<void>(in_place);
        } else {
            return Optional<Reply>(in_place, detail::dispatch_effect_node<Tag>(node_));
        }
    }

    [[nodiscard]] Optional<Reply> try_perform(typename Traits::ReqParam req) const noexcept
        requires(!is_void_v<Request>)
    {
        if (node_ == nullptr) return nullopt;
        if constexpr (is_void_v<Reply>) {
            detail::dispatch_effect_node<Tag>(node_, req);
            return Optional<void>(in_place);
        } else {
            return Optional<Reply>(in_place, detail::dispatch_effect_node<Tag>(node_, req));
        }
    }

    Reply perform() const noexcept
        requires(is_void_v<Request> && detail::PerformableEffectTag<Tag>)
    {
        if (node_ == nullptr) return detail::fallback_effect<Tag>();
        return detail::dispatch_effect_node<Tag>(node_);
    }

    Reply perform(typename Traits::ReqParam req) const noexcept
        requires(!is_void_v<Request> && detail::PerformableEffectTag<Tag>)
    {
        if (node_ == nullptr) return detail::fallback_effect<Tag>(req);
        return detail::dispatch_effect_node<Tag>(node_, req);
    }

private:
    template <EffectTag T>
        requires(is_void_v<typename T::Request>)
    friend typename T::Reply detail::dispatch_effect_node(detail::EffectNode<T> *) noexcept;

    template <EffectTag T>
        requires(!is_void_v<typename T::Request>)
    friend typename T::Reply detail::dispatch_effect_node(detail::EffectNode<T> *, typename detail::EffectFnTraits<T>::ReqParam) noexcept;

    constexpr explicit Outer(Node *node) noexcept : node_(node) {}

    Node *node_ = nullptr;
};

template <EffectTag Tag>
[[nodiscard]] inline bool has_handler() noexcept {
    return detail::effect_dispatch_head<Tag>() != nullptr;
}

template <EffectTag Tag>
    requires(is_void_v<typename Tag::Request>)
[[nodiscard]] inline Optional<typename Tag::Reply> try_perform() noexcept {
    detail::EffectNode<Tag> *head = detail::effect_dispatch_head<Tag>();
    if (head == nullptr) return nullopt;
    if constexpr (is_void_v<typename Tag::Reply>) {
        detail::dispatch_effect_node<Tag>(head);
        return Optional<void>(in_place);
    } else {
        return Optional<typename Tag::Reply>(in_place, detail::dispatch_effect_node<Tag>(head));
    }
}

template <EffectTag Tag>
    requires(!is_void_v<typename Tag::Request>)
[[nodiscard]] inline Optional<typename Tag::Reply> try_perform(typename detail::EffectFnTraits<Tag>::ReqParam req) noexcept {
    detail::EffectNode<Tag> *head = detail::effect_dispatch_head<Tag>();
    if (head == nullptr) return nullopt;
    if constexpr (is_void_v<typename Tag::Reply>) {
        detail::dispatch_effect_node<Tag>(head, req);
        return Optional<void>(in_place);
    } else {
        return Optional<typename Tag::Reply>(in_place, detail::dispatch_effect_node<Tag>(head, req));
    }
}

template <detail::PerformableEffectTag Tag>
    requires(is_void_v<typename Tag::Request>)
inline typename Tag::Reply perform() noexcept {
    detail::EffectNode<Tag> *head = detail::effect_dispatch_head<Tag>();
    if (head == nullptr) return detail::fallback_effect<Tag>();
    return detail::dispatch_effect_node<Tag>(head);
}

template <detail::PerformableEffectTag Tag>
    requires(!is_void_v<typename Tag::Request>)
inline typename Tag::Reply perform(typename detail::EffectFnTraits<Tag>::ReqParam req) noexcept {
    detail::EffectNode<Tag> *head = detail::effect_dispatch_head<Tag>();
    if (head == nullptr) return detail::fallback_effect<Tag>(req);
    return detail::dispatch_effect_node<Tag>(head, req);
}

// Noncopyable, nonmovable, thread-affine, LIFO scoped handler for tail-resumptive effects.
// Enforces LIFO and non-reentrant-destruction invariants in both debug and release builds
// via loia::panic(). Stores a non-owning reference to an lvalue callable (rejecting rvalue
// temporaries and FnRef to prevent dangling handlers). Use with_effect<Tag>(lambda, body)
// for inline temporary lambdas.
template <EffectTag Tag>
class [[nodiscard]] EffectScope {
    using Node = detail::EffectNode<Tag>;
    using Traits = detail::EffectFnTraits<Tag>;
    using Request = typename Tag::Request;
    using Reply = typename Tag::Reply;

public:
    using FullFnPtr = typename Traits::FullFnPtr;
    using SimpleFnPtr = typename Traits::SimpleFnPtr;

    EffectScope() = delete;
    EffectScope(const EffectScope &) = delete;
    EffectScope &operator=(const EffectScope &) = delete;
    EffectScope(EffectScope &&) = delete;
    EffectScope &operator=(EffectScope &&) = delete;

    // Lvalue callable handler (mutable or const functor/lambda).
    template <class F>
        requires(!SameAs<remove_cvref_t<F>, EffectScope> && detail::ValidEffectFunctor<Tag, F>)
    explicit EffectScope(F &fn [[clang::lifetimebound]]) noexcept {
        node_.ctx.obj = const_cast<void *>(static_cast<const void *>(loia::addressof(fn)));
        if constexpr (is_void_v<Request>) {
            if constexpr (detail::effect_handler_takes_outer<Tag, F &>()) {
                node_.invoke = [](detail::EffectCtx c, const Outer<Tag> &outer) noexcept -> Reply {
                    return detail::invoke_r_or_void<Reply>(*static_cast<F *>(c.obj), outer);
                };
            } else {
                node_.invoke = [](detail::EffectCtx c, const Outer<Tag> &) noexcept -> Reply {
                    return detail::invoke_r_or_void<Reply>(*static_cast<F *>(c.obj));
                };
            }
        } else {
            if constexpr (detail::effect_handler_takes_outer<Tag, F &>()) {
                node_.invoke = [](detail::EffectCtx c, const Request &req, const Outer<Tag> &outer) noexcept -> Reply {
                    return detail::invoke_r_or_void<Reply>(*static_cast<F *>(c.obj), req, outer);
                };
            } else {
                node_.invoke = [](detail::EffectCtx c, const Request &req, const Outer<Tag> &) noexcept -> Reply {
                    return detail::invoke_r_or_void<Reply>(*static_cast<F *>(c.obj), req);
                };
            }
        }
        push();
    }

    // Non-borrowing static function pointer handlers (with or without const Outer<Tag> &).
    explicit EffectScope(FullFnPtr fn) noexcept {
        if (fn == nullptr) [[unlikely]] {
            detail::panic_cstr("EffectScope constructed with null function pointer");
        }
        node_.ctx.fn = reinterpret_cast<void (*)()>(fn);
        if constexpr (is_void_v<Request>) {
            node_.invoke = [](detail::EffectCtx c, const Outer<Tag> &outer) noexcept -> Reply {
                return reinterpret_cast<FullFnPtr>(c.fn)(outer);
            };
        } else {
            node_.invoke = [](detail::EffectCtx c, const Request &req, const Outer<Tag> &outer) noexcept -> Reply {
                return reinterpret_cast<FullFnPtr>(c.fn)(req, outer);
            };
        }
        push();
    }

    explicit EffectScope(SimpleFnPtr fn) noexcept {
        if (fn == nullptr) [[unlikely]] {
            detail::panic_cstr("EffectScope constructed with null function pointer");
        }
        node_.ctx.fn = reinterpret_cast<void (*)()>(fn);
        if constexpr (is_void_v<Request>) {
            node_.invoke = [](detail::EffectCtx c, const Outer<Tag> &) noexcept -> Reply { return reinterpret_cast<SimpleFnPtr>(c.fn)(); };
        } else {
            node_.invoke = [](detail::EffectCtx c, const Request &req, const Outer<Tag> &) noexcept -> Reply {
                return reinterpret_cast<SimpleFnPtr>(c.fn)(req);
            };
        }
        push();
    }

    // Explicitly reject rvalue functors/lambdas and by-value FnRef to prevent dangling handlers.
    template <class F>
        requires(!SameAs<remove_cvref_t<F>, EffectScope> && !is_pointer_v<remove_cvref_t<F>> && !is_function_v<remove_reference_t<F>>)
    explicit EffectScope(const F &&) = delete;

    explicit EffectScope(nullptr_t) = delete;

    ~EffectScope() noexcept {
        EffectSlotState &st = EffectSlot<Tag>::state();
        if (node_.dispatch_depth != 0) [[unlikely]] {
            detail::panic_cstr("EffectScope destroyed while dispatching");
        }
        if (st.installed != static_cast<void *>(loia::addressof(node_))) [[unlikely]] {
            detail::panic_cstr("EffectScope destroyed out of LIFO order");
        }
        st.installed = static_cast<void *>(node_.prev_installed);
        if (st.dispatch == static_cast<void *>(loia::addressof(node_))) {
            st.dispatch = static_cast<void *>(node_.prev_dispatch);
        }
        for (auto *f = static_cast<detail::EffectDispatchFrame<Tag> *>(st.frames); f != nullptr; f = f->prev_frame) {
            if (f->saved_dispatch == loia::addressof(node_)) {
                f->saved_dispatch = node_.prev_dispatch;
            }
        }
    }

private:
    void push() noexcept {
        EffectSlotState &st = EffectSlot<Tag>::state();
        node_.prev_installed = static_cast<Node *>(st.installed);
        node_.prev_dispatch = static_cast<Node *>(st.dispatch);
        st.installed = static_cast<void *>(loia::addressof(node_));
        st.dispatch = static_cast<void *>(loia::addressof(node_));
    }

    Node node_{};
};

// Scoped helper allowing an inline rvalue lambda handler whose lifetime strictly spans `body`.
template <EffectTag Tag, class F, class Body>
    requires(is_constructible_v<EffectScope<Tag>, F &> && Invocable<Body>)
inline invoke_result_t<Body> with_effect(F &&handler, Body &&body) noexcept(is_nothrow_invocable_v<Body>) {
    EffectScope<Tag> scope(handler);
    if constexpr (is_void_v<invoke_result_t<Body>>) {
        loia::invoke(loia::forward<Body>(body));
    } else {
        return loia::invoke(loia::forward<Body>(body));
    }
}

} // namespace loia
