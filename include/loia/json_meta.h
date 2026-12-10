#pragma once

// Lightweight customization and metadata header for JSON reflection.
// Allows model headers to specialize `JsonEnum<E>`, `JsonMeta<T>`, and `JsonCodec<T>`
// (and use `JsonRaw`, `JsonNullable<T>`, `JsonKvMap<V>`) without pulling in `reflect.h`
// or the reflection codec engine in `json_reflect.h`.

#include "loia/array.h"
#include "loia/optional.h"
#include "loia/str_view.h"
#include "loia/string.h"
#include "loia/traits.h"
#include "loia/types.h"
#include "loia/utility.h"
#include "loia/vec.h"

namespace loia {

struct JsonRaw {
    String json{};

    bool operator==(const JsonRaw &) const noexcept = default;
};

template <class T>
class JsonNullable {
public:
    using value_type = T;

    enum class State : u8 { Absent, Null, Value };

    constexpr JsonNullable() noexcept = default;

    [[nodiscard]] constexpr State state() const noexcept { return state_; }

    [[nodiscard]] constexpr bool is_absent() const noexcept { return state_ == State::Absent; }

    [[nodiscard]] constexpr bool is_null() const noexcept { return state_ == State::Null; }

    [[nodiscard]] constexpr bool has_value() const noexcept { return state_ == State::Value; }

    [[nodiscard]] constexpr T &value() & noexcept {
        detail::debug_assert(state_ == State::Value);
        return *value_;
    }

    [[nodiscard]] constexpr const T &value() const & noexcept {
        detail::debug_assert(state_ == State::Value);
        return *value_;
    }

    [[nodiscard]] constexpr T &&value() && noexcept {
        detail::debug_assert(state_ == State::Value);
        return loia::move(*value_);
    }

    [[nodiscard]] constexpr T *try_value() noexcept { return state_ == State::Value ? loia::addressof(*value_) : nullptr; }

    [[nodiscard]] constexpr const T *try_value() const noexcept { return state_ == State::Value ? loia::addressof(*value_) : nullptr; }

    constexpr void reset() noexcept {
        value_.reset();
        state_ = State::Absent;
    }

    constexpr void set_null() noexcept {
        value_.reset();
        state_ = State::Null;
    }

    template <class... Args>
        requires(is_constructible_v<T, Args...>)
    constexpr T &emplace(Args &&...args) {
        T &ref = value_.emplace(loia::forward<Args>(args)...);
        state_ = State::Value;
        return ref;
    }

    [[nodiscard]] static constexpr JsonNullable absent() noexcept { return {}; }

    [[nodiscard]] static constexpr JsonNullable null() noexcept {
        JsonNullable n;
        n.state_ = State::Null;
        return n;
    }

    [[nodiscard]] static constexpr JsonNullable of(T v) {
        JsonNullable n;
        n.value_.emplace(loia::move(v));
        n.state_ = State::Value;
        return n;
    }

    friend constexpr bool operator==(const JsonNullable &, const JsonNullable &) = default;

private:
    State state_ = State::Absent;
    Optional<T> value_{};
};

template <class V>
struct JsonKvMap {
    using entry_type = Pair<String, V>;

    Vec<entry_type> entries{};

    [[nodiscard]] usize size() const noexcept { return entries.size(); }

    [[nodiscard]] bool empty() const noexcept { return entries.empty(); }

    void clear() noexcept { entries.clear(); }

    [[nodiscard]] entry_type *begin() noexcept { return entries.begin(); }

    [[nodiscard]] entry_type *end() noexcept { return entries.end(); }

    [[nodiscard]] const entry_type *begin() const noexcept { return entries.begin(); }

    [[nodiscard]] const entry_type *end() const noexcept { return entries.end(); }

    void push_back(String key, V val) { entries.push_back(entry_type{loia::move(key), loia::move(val)}); }

    bool operator==(const JsonKvMap &) const = default;
};

enum class JsonCase : u8 { AsIs, Camel };
enum class JsonMissingPolicy : u8 { Error, Keep };
enum class JsonUnknownPolicy : u8 { Error, Skip };
enum class JsonDuplicatePolicy : u8 { Error, LastWins };
enum class JsonFieldOrder : u8 { Declared, Sorted };
enum class JsonNullPolicy : u8 { AsEmpty, Reject };

// JSON value kind bitmask used by untagged by_kind variants and custom JsonCodec<T>::json_kind_mask.
enum class JsonKindMask : u8 {
    None = 0,
    Null = 1u << 0,
    Bool = 1u << 1,
    Number = 1u << 2,
    String = 1u << 3,
    Array = 1u << 4,
    Object = 1u << 5,
};

[[nodiscard]] constexpr JsonKindMask operator|(JsonKindMask a, JsonKindMask b) noexcept {
    return static_cast<JsonKindMask>(static_cast<u8>(a) | static_cast<u8>(b));
}

[[nodiscard]] constexpr JsonKindMask operator&(JsonKindMask a, JsonKindMask b) noexcept {
    return static_cast<JsonKindMask>(static_cast<u8>(a) & static_cast<u8>(b));
}

// Customization points.
template <class T>
struct JsonCodec {};

template <class E>
struct JsonEnum {};

template <class T>
struct JsonMeta {};

// Per-field modifier types & constructors.
struct JsonDefaultTag {};

struct JsonEmitNullTag {};

struct JsonSkipTag {};

struct JsonKvMapTag {};

struct JsonNonEmptyTag {};

struct JsonRejectNullTag {};

inline constexpr JsonDefaultTag json_default{};
inline constexpr JsonEmitNullTag json_emit_null{};
inline constexpr JsonSkipTag json_skip{};
inline constexpr JsonKvMapTag json_kv_map{};
inline constexpr JsonNonEmptyTag json_non_empty{};
inline constexpr JsonRejectNullTag json_reject_null{};

struct JsonKeyMod {
    StrView key{};
};

[[nodiscard]] constexpr JsonKeyMod json_key(StrView key) noexcept { return JsonKeyMod{key}; }

template <class Lo, class Hi>
struct JsonRangeMod {
    Lo lo;
    Hi hi;
};

template <class Lo, class Hi>
[[nodiscard]] constexpr JsonRangeMod<Lo, Hi> json_range(Lo lo, Hi hi) noexcept {
    return JsonRangeMod<Lo, Hi>{lo, hi};
}

struct JsonMaxCharsMod {
    usize max_chars = 0;
};

[[nodiscard]] constexpr JsonMaxCharsMod json_max_chars(usize max_cp) noexcept { return JsonMaxCharsMod{max_cp}; }

template <class Fn>
struct JsonCheckMod {
    Fn fn;
};

template <class Fn>
[[nodiscard]] constexpr JsonCheckMod<remove_cvref_t<Fn>> json_check(Fn &&fn) noexcept {
    return JsonCheckMod<remove_cvref_t<Fn>>{loia::forward<Fn>(fn)};
}

template <usize N>
struct JsonTagSpec {
    StrView key{};
    Array<StrView, N> tags{};
    Optional<usize> default_index{};
};

template <usize N>
[[nodiscard]] constexpr JsonTagSpec<N> json_tag(StrView key, Array<StrView, N> tags, Optional<usize> default_idx = nullopt) noexcept {
    return JsonTagSpec<N>{key, tags, default_idx};
}

namespace detail {

template <usize I, class T>
struct PackLeaf {
    T value;
};

template <class Seq, class... Ts>
struct PackImpl;

template <usize... Is, class... Ts>
struct PackImpl<IndexSeq<Is...>, Ts...> : PackLeaf<Is, Ts>... {
    constexpr PackImpl() = default;

    constexpr explicit PackImpl(Ts... ts) noexcept
        requires(sizeof...(Ts) > 0)
        : PackLeaf<Is, Ts>{loia::move(ts)}... {}

    template <usize I, class U>
    static constexpr const U &get_leaf(const PackLeaf<I, U> &leaf) noexcept {
        return leaf.value;
    }

    template <usize I>
    [[nodiscard]] constexpr decltype(auto) get() const noexcept {
        return get_leaf<I>(*this);
    }
};

template <class... Ts>
struct Pack : PackImpl<MakeIndexSeq<sizeof...(Ts)>, Ts...> {
    static constexpr usize size = sizeof...(Ts);

    constexpr Pack() = default;

    constexpr explicit Pack(Ts... ts) noexcept
        requires(sizeof...(Ts) > 0)
        : PackImpl<MakeIndexSeq<sizeof...(Ts)>, Ts...>(loia::move(ts)...) {}
};

inline constexpr Pack<> empty_pack{};

} // namespace detail

template <class MemberPtr, class... Mods>
struct JsonFieldSpec {
    using member_ptr_type = MemberPtr;
    MemberPtr member;
    detail::Pack<Mods...> mods;
};

template <class C, class M, class... Mods>
[[nodiscard]] constexpr JsonFieldSpec<M C::*, remove_cvref_t<Mods>...> json_field(M C::*member, Mods &&...mods) noexcept {
    return JsonFieldSpec<M C::*, remove_cvref_t<Mods>...>{member, detail::Pack<remove_cvref_t<Mods>...>(loia::forward<Mods>(mods)...)};
}

template <class... Specs>
struct JsonFieldList {
    static constexpr usize size = sizeof...(Specs);
    detail::Pack<Specs...> specs;

    template <usize I>
    [[nodiscard]] constexpr const auto &get() const noexcept {
        return specs.template get<I>();
    }
};

template <class... Specs>
[[nodiscard]] constexpr JsonFieldList<remove_cvref_t<Specs>...> json_fields(Specs &&...specs) noexcept {
    return JsonFieldList<remove_cvref_t<Specs>...>{detail::Pack<remove_cvref_t<Specs>...>(loia::forward<Specs>(specs)...)};
}

} // namespace loia
