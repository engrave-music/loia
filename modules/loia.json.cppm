export module loia.json;

import loia.core;
import loia.alloc;
import loia.text;
import loia.containers.seq;
export import loia.json_meta;

export namespace loia {

// Strict RFC 3629 UTF-8 validation (rejects overlongs, UTF-16 surrogates, > U+10FFFF, and truncated sequences).
[[nodiscard]] bool is_valid_utf8(StrView text) noexcept;

// Replaces each maximal ill-formed UTF-8 subpart with a single U+FFFD ("\xEF\xBF\xBD").
[[nodiscard]] String repair_utf8(StrView text) noexcept;

enum class JsonErrorCode : u8 {
    None = 0,
    UnexpectedEof,
    UnexpectedChar,
    TrailingContent,
    InvalidSyntax,
    InvalidString,
    InvalidEscape,
    InvalidSurrogate,
    InvalidUtf8,
    InvalidNumber,
    NumberOutOfRange,
    DepthExceeded,
    ExpectedNull,
    ExpectedBool,
    ExpectedNumber,
    ExpectedInt,
    ExpectedString,
    ExpectedArray,
    ExpectedObject,
    MissingKey,
    UnknownKey,
    DuplicateKey,
    ConstraintViolated,
};

[[nodiscard]] StrView json_error_code_name(JsonErrorCode code) noexcept;

struct JsonError {
    JsonErrorCode code = JsonErrorCode::None;
    usize offset = 0;
    // Non-owning diagnostic view; backing storage (typically a static literal) must outlive any consumer of this error.
    StrView detail{};

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return code != JsonErrorCode::None; }

    friend constexpr bool operator==(const JsonError &, const JsonError &) noexcept = default;
};

[[nodiscard]] String format_json_error(const JsonError &err, StrView input) noexcept;

struct JsonDecodeError {
    using trivially_relocatable_self = JsonDecodeError;

    JsonErrorCode code = JsonErrorCode::None;
    usize offset = 0;
    String detail{};
    String path{}; // e.g. "options.tracks[0].volume_db" (empty at root)

    [[nodiscard]] inline explicit operator bool() const noexcept { return code != JsonErrorCode::None; }

    void prepend_field(StrView name) noexcept;
    void prepend_index(usize index) noexcept;

    friend bool operator==(const JsonDecodeError &, const JsonDecodeError &) noexcept = default;
};

[[nodiscard]] String format_json_error(const JsonDecodeError &err, StrView input = {}) noexcept;

enum class JsonKind : u8 {
    Null = 0,
    Bool,
    Int,
    Uint,
    Double,
    String,
    Array,
    Object,
};

struct Json;
struct JsonRef;
struct JsonArray;
struct JsonObject;
struct JsonReader;
struct JsonWriter;

namespace detail {
struct JsonFastAccess;
} // namespace detail

[[nodiscard]] bool json_equal(const Json &a, const Json &b, bool order_sensitive_objects = false) noexcept;

static_assert(sizeof(usize) == 8, "loia::Json 32-byte layout requires a 64-bit platform");

struct JsonArray {
    using value_type = Json;
    using size_type = usize;
    using difference_type = isize;
    using reference = Json &;
    using const_reference = const Json &;
    using pointer = Json *;
    using const_pointer = const Json *;
    using iterator = Json *;
    using const_iterator = const Json *;

    constexpr JsonArray() noexcept = default;
    JsonArray(const JsonArray &other) noexcept;

    constexpr JsonArray(JsonArray &&other) noexcept
        : data_(loia::exchange(other.data_, nullptr)), size_(loia::exchange(other.size_, 0)), cap_(loia::exchange(other.cap_, 0)) {}

    JsonArray &operator=(JsonArray other) noexcept;

    constexpr ~JsonArray() noexcept {
        if (data_) destroy_nonempty();
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize capacity() const noexcept { return cap_; }

    void clear() noexcept;
    void reserve(usize n) noexcept;

    [[nodiscard]] inline pointer data() noexcept { return data_; }

    [[nodiscard]] inline const_pointer data() const noexcept { return data_; }

    [[nodiscard]] inline iterator begin() noexcept { return data_; }

    [[nodiscard]] iterator end() noexcept;

    [[nodiscard]] inline const_iterator begin() const noexcept { return data_; }

    [[nodiscard]] const_iterator end() const noexcept;

    [[nodiscard]] inline const_iterator cbegin() const noexcept { return data_; }

    [[nodiscard]] const_iterator cend() const noexcept;

    [[nodiscard]] reference front() noexcept;
    [[nodiscard]] const_reference front() const noexcept;

    [[nodiscard]] reference back() noexcept;
    [[nodiscard]] const_reference back() const noexcept;

    [[nodiscard]] reference operator[](usize index) noexcept;
    [[nodiscard]] const_reference operator[](usize index) const noexcept;

    [[nodiscard]] pointer get(usize index) noexcept;
    [[nodiscard]] const_pointer get(usize index) const noexcept;

    void push_back(const Json &value) noexcept;
    void push_back(Json &&value) noexcept;

    template <class... Args>
        requires(is_constructible_v<Json, Args &&...>)
    reference emplace_back(Args &&...args) noexcept(is_nothrow_constructible_v<Json, Args &&...>);

    void pop_back() noexcept;

    inline void swap(JsonArray &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(size_, other.size_);
        loia::swap(cap_, other.cap_);
    }

    friend bool operator==(const JsonArray &lhs, const JsonArray &rhs) noexcept;

    friend inline bool operator!=(const JsonArray &lhs, const JsonArray &rhs) noexcept { return !(lhs == rhs); }

private:
    template <class... Args>
        requires(is_constructible_v<Json, Args &&...>)
    [[gnu::noinline]] reference emplace_back_slow(Args &&...args) noexcept(is_nothrow_constructible_v<Json, Args &&...>);

    [[nodiscard]] static constexpr usize max_size() noexcept;
    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept;
    void reallocate_to(usize new_cap) noexcept;
    void destroy_nonempty() noexcept;

    Json *data_ = nullptr;
    usize size_ = 0;
    usize cap_ = 0;
};

inline void swap(JsonArray &a, JsonArray &b) noexcept { a.swap(b); }

static_assert(sizeof(JsonArray) == 24 && alignof(JsonArray) == 8, "loia::JsonArray must be 24 bytes and 8-byte aligned");

template <>
struct IsTriviallyRelocatable<JsonArray> : true_type {};

// Sorted mode maintains strictly ascending, unique keys (binary search on lookup).
struct JsonObject {
    using value_type = Pair<String, Json>;
    using size_type = usize;
    using difference_type = isize;
    using reference = value_type &;
    using const_reference = const value_type &;
    using pointer = value_type *;
    using const_pointer = const value_type *;
    using iterator = value_type *;
    using const_iterator = const value_type *;

    constexpr JsonObject() noexcept = default;

    [[nodiscard]] static constexpr JsonObject unsorted() noexcept { return JsonObject(); }

    [[nodiscard]] static constexpr JsonObject sorted() noexcept {
        JsonObject obj;
        obj.cap_and_flags_ = kSortedFlag;
        return obj;
    }

    JsonObject(const JsonObject &other) noexcept;

    constexpr JsonObject(JsonObject &&other) noexcept
        : data_(loia::exchange(other.data_, nullptr)), size_(loia::exchange(other.size_, 0)), cap_and_flags_(other.cap_and_flags_) {
        other.cap_and_flags_ &= kSortedFlag;
    }

    JsonObject &operator=(JsonObject other) noexcept;

    constexpr ~JsonObject() noexcept {
        if (data_) destroy_nonempty();
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr usize capacity() const noexcept { return cap_and_flags_ & kCapMask; }

    [[nodiscard]] constexpr bool is_sorted() const noexcept { return (cap_and_flags_ & kSortedFlag) != 0; }

    void clear() noexcept;
    void reserve(usize n) noexcept;

    [[nodiscard]] inline pointer data() noexcept { return data_; }

    [[nodiscard]] inline const_pointer data() const noexcept { return data_; }

    [[nodiscard]] inline iterator begin() noexcept { return data_; }

    [[nodiscard]] iterator end() noexcept;

    [[nodiscard]] inline const_iterator begin() const noexcept { return data_; }

    [[nodiscard]] const_iterator end() const noexcept;

    [[nodiscard]] inline const_iterator cbegin() const noexcept { return data_; }

    [[nodiscard]] const_iterator cend() const noexcept;

    [[nodiscard]] iterator find(StrView key) noexcept;
    [[nodiscard]] const_iterator find(StrView key) const noexcept;

    [[nodiscard]] Json *find_value(StrView key) noexcept;
    [[nodiscard]] const Json *find_value(StrView key) const noexcept;

    [[nodiscard]] bool contains(StrView key) const noexcept;

    Json &operator[](StrView key) noexcept;
    Json &insert_or_assign(StrView key, Json value) noexcept;
    Json &set(StrView key, Json value) noexcept;

    bool erase(StrView key) noexcept;

    // Appends without checking for duplicates and clears sorted state; call deduplicate() or sort_keys() to restore uniqueness.
    void push_back(String key, Json value) noexcept;
    // Sorts keys in ascending order, resolving duplicates last-wins, and marks the object sorted (unique keys).
    void sort_keys() noexcept;
    // Collapses duplicate keys in place (last value kept at the key's first-seen position).
    void deduplicate() noexcept;

    inline void swap(JsonObject &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(size_, other.size_);
        loia::swap(cap_and_flags_, other.cap_and_flags_);
    }

    friend bool operator==(const JsonObject &lhs, const JsonObject &rhs) noexcept;

    friend inline bool operator!=(const JsonObject &lhs, const JsonObject &rhs) noexcept { return !(lhs == rhs); }

private:
    static constexpr usize kSortedFlag = static_cast<usize>(1) << 63;
    static constexpr usize kCapMask = ~kSortedFlag;

    [[nodiscard]] static constexpr usize max_size() noexcept;
    [[nodiscard]] usize grow_capacity(usize min_cap) const noexcept;
    void reallocate_to(usize new_cap) noexcept;
    void destroy_nonempty() noexcept;
    value_type *insert_at(usize idx, String key, Json value) noexcept;

    value_type *data_ = nullptr;
    usize size_ = 0;
    usize cap_and_flags_ = 0;
};

inline void swap(JsonObject &a, JsonObject &b) noexcept { a.swap(b); }

static_assert(sizeof(JsonObject) == 24 && alignof(JsonObject) == 8, "loia::JsonObject must be 24 bytes and 8-byte aligned");

template <>
struct IsTriviallyRelocatable<JsonObject> : true_type {};

struct Json {
    constexpr Json() noexcept = default;

    constexpr Json(nullptr_t) noexcept : kind_(JsonKind::Null) {}

    Json(char) = delete;
    Json(wchar_t) = delete;
    Json(char8_t) = delete;
    Json(char16_t) = delete;
    Json(char32_t) = delete;

    template <class T>
        requires SameAs<T, bool>
    constexpr Json(T v) noexcept : kind_(JsonKind::Bool) {
        storage_.b = v;
    }

    template <SignedIntegral T>
    constexpr Json(T v) noexcept : kind_(JsonKind::Int) {
        storage_.i = static_cast<i64>(v);
    }

    template <UnsignedIntegral T>
        requires(!SameAs<T, bool>)
    constexpr Json(T v) noexcept : kind_(JsonKind::Uint) {
        storage_.u = static_cast<u64>(v);
    }

    template <FloatingPoint T>
    constexpr Json(T v) noexcept : kind_(JsonKind::Double) {
        storage_.d = static_cast<f64>(v);
    }

    inline Json(String s) noexcept : kind_(JsonKind::String) { loia::construct_at(&storage_.s, loia::move(s)); }

    inline Json(StrView sv) noexcept : kind_(JsonKind::String) { loia::construct_at(&storage_.s, sv); }

    inline Json(const char *s) noexcept {
        if (!s) {
            kind_ = JsonKind::Null;
        } else {
            kind_ = JsonKind::String;
            loia::construct_at(&storage_.s, s);
        }
    }

    template <class S>
        requires(!SameAs<remove_cvref_t<S>, Json> && !SameAs<remove_cvref_t<S>, String> && !SameAs<remove_cvref_t<S>, StrView> &&
                 !is_pointer_v<remove_cvref_t<S>> && !is_array_v<remove_cvref_t<S>> && ConvertibleTo<const S &, StrView>)
    Json(const S &s) noexcept(noexcept(StrView(s))) : kind_(JsonKind::String) {
        loia::construct_at(&storage_.s, StrView(s));
    }

    inline Json(JsonArray arr) noexcept : kind_(JsonKind::Array) { loia::construct_at(&storage_.arr, loia::move(arr)); }

    inline Json(JsonObject obj) noexcept : kind_(JsonKind::Object) { loia::construct_at(&storage_.obj, loia::move(obj)); }

    Json(const Json &other) noexcept;
    Json(Json &&other) noexcept;

    inline Json &operator=(Json other) noexcept {
        swap(other);
        return *this;
    }

    constexpr ~Json() noexcept {
        if (kind_ >= JsonKind::String) destroy();
    }

    [[nodiscard]] static inline Json array() noexcept {
        Json j;
        j.kind_ = JsonKind::Array;
        loia::construct_at(&j.storage_.arr);
        return j;
    }

    [[nodiscard]] static inline Json object() noexcept {
        Json j;
        j.kind_ = JsonKind::Object;
        loia::construct_at(&j.storage_.obj);
        return j;
    }

    [[nodiscard]] static inline Json sorted_object() noexcept {
        Json j;
        j.kind_ = JsonKind::Object;
        loia::construct_at(&j.storage_.obj, JsonObject::sorted());
        return j;
    }

    [[nodiscard]] constexpr JsonKind kind() const noexcept { return kind_; }

    [[nodiscard]] constexpr bool is_null() const noexcept { return kind_ == JsonKind::Null; }

    [[nodiscard]] constexpr bool is_bool() const noexcept { return kind_ == JsonKind::Bool; }

    [[nodiscard]] constexpr bool is_int() const noexcept { return kind_ == JsonKind::Int; }

    [[nodiscard]] constexpr bool is_uint() const noexcept { return kind_ == JsonKind::Uint; }

    [[nodiscard]] constexpr bool is_double() const noexcept { return kind_ == JsonKind::Double; }

    [[nodiscard]] constexpr bool is_number() const noexcept {
        return kind_ == JsonKind::Int || kind_ == JsonKind::Uint || kind_ == JsonKind::Double;
    }

    [[nodiscard]] constexpr bool is_string() const noexcept { return kind_ == JsonKind::String; }

    [[nodiscard]] constexpr bool is_array() const noexcept { return kind_ == JsonKind::Array; }

    [[nodiscard]] constexpr bool is_object() const noexcept { return kind_ == JsonKind::Object; }

    [[nodiscard]] inline bool is_sorted_object() const noexcept { return kind_ == JsonKind::Object && storage_.obj.is_sorted(); }

    [[nodiscard]] JsonRef ref() const & noexcept;
    JsonRef ref() const && = delete;
    [[nodiscard]] JsonRef operator[](StrView key) const noexcept;
    [[nodiscard]] JsonRef operator[](usize index) const noexcept;

    [[nodiscard]] inline Optional<bool> try_bool() const noexcept { return kind_ == JsonKind::Bool ? Optional<bool>(storage_.b) : nullopt; }

    [[nodiscard]] inline Optional<i64> try_i64() const noexcept {
        if (kind_ == JsonKind::Int) return Optional<i64>(storage_.i);
        if (kind_ == JsonKind::Uint) {
            constexpr u64 kI64Max = static_cast<u64>(0x7FFFFFFFFFFFFFFFULL);
            return storage_.u <= kI64Max ? Optional<i64>(static_cast<i64>(storage_.u)) : nullopt;
        }
        if (kind_ == JsonKind::Double) {
            const f64 d = storage_.d;
            if (d >= -9223372036854775808.0 && d < 9223372036854775808.0) {
                const i64 iv = static_cast<i64>(d);
                if (static_cast<f64>(iv) == d) return Optional<i64>(iv);
            }
        }
        return nullopt;
    }

    [[nodiscard]] inline Optional<u64> try_u64() const noexcept {
        if (kind_ == JsonKind::Uint) return Optional<u64>(storage_.u);
        if (kind_ == JsonKind::Int) return storage_.i >= 0 ? Optional<u64>(static_cast<u64>(storage_.i)) : nullopt;
        if (kind_ == JsonKind::Double) {
            const f64 d = storage_.d;
            if (d >= 0.0 && d < 18446744073709551616.0) {
                const u64 uv = static_cast<u64>(d);
                if (static_cast<f64>(uv) == d) return Optional<u64>(uv);
            }
        }
        return nullopt;
    }

    [[nodiscard]] inline Optional<f64> try_f64() const noexcept {
        if (kind_ == JsonKind::Double) return Optional<f64>(storage_.d);
        if (kind_ == JsonKind::Int) return Optional<f64>(static_cast<f64>(storage_.i));
        if (kind_ == JsonKind::Uint) return Optional<f64>(static_cast<f64>(storage_.u));
        return nullopt;
    }

    // Strict integer extraction: accepts Int/Uint only when mathematically representable in [min(T), max(T)]; rejects Double.
    template <Integral T>
        requires(!SameAs<T, bool>)
    [[nodiscard]] Optional<T> try_int() const noexcept {
        constexpr usize kBits = sizeof(T) * 8;
        if constexpr (SignedIntegral<T>) {
            constexpr u64 kMaxU = (kBits >= 64) ? 0x7FFFFFFFFFFFFFFFULL : ((u64{1} << (kBits - 1)) - 1ULL);
            constexpr i64 kMax = static_cast<i64>(kMaxU);
            constexpr i64 kMin = -kMax - 1;
            if (kind_ == JsonKind::Int) {
                if (storage_.i >= kMin && storage_.i <= kMax) return Optional<T>(static_cast<T>(storage_.i));
            } else if (kind_ == JsonKind::Uint) {
                if (storage_.u <= kMaxU) return Optional<T>(static_cast<T>(storage_.u));
            }
            return nullopt;
        } else {
            constexpr u64 kMaxU = (kBits >= 64) ? ~u64{0} : ((u64{1} << kBits) - 1ULL);
            if (kind_ == JsonKind::Uint) {
                if (storage_.u <= kMaxU) return Optional<T>(static_cast<T>(storage_.u));
            } else if (kind_ == JsonKind::Int) {
                if (storage_.i >= 0 && static_cast<u64>(storage_.i) <= kMaxU) return Optional<T>(static_cast<T>(storage_.i));
            }
            return nullopt;
        }
    }

    [[nodiscard]] inline Optional<StrView> try_str() const noexcept {
        return kind_ == JsonKind::String ? Optional<StrView>(storage_.s.view()) : nullopt;
    }

    [[nodiscard]] inline String *try_string() noexcept { return kind_ == JsonKind::String ? &storage_.s : nullptr; }

    [[nodiscard]] inline const String *try_string() const noexcept { return kind_ == JsonKind::String ? &storage_.s : nullptr; }

    [[nodiscard]] inline JsonArray *try_array() noexcept { return kind_ == JsonKind::Array ? &storage_.arr : nullptr; }

    [[nodiscard]] inline const JsonArray *try_array() const noexcept { return kind_ == JsonKind::Array ? &storage_.arr : nullptr; }

    [[nodiscard]] inline JsonObject *try_object() noexcept { return kind_ == JsonKind::Object ? &storage_.obj : nullptr; }

    [[nodiscard]] inline const JsonObject *try_object() const noexcept { return kind_ == JsonKind::Object ? &storage_.obj : nullptr; }

    [[nodiscard]] inline bool bool_or(bool fallback = false) const noexcept { return kind_ == JsonKind::Bool ? storage_.b : fallback; }

    [[nodiscard]] inline i64 i64_or(i64 fallback = 0) const noexcept {
        if (const Optional<i64> v = try_i64()) return *v;
        return fallback;
    }

    [[nodiscard]] inline u64 u64_or(u64 fallback = 0) const noexcept {
        if (const Optional<u64> v = try_u64()) return *v;
        return fallback;
    }

    [[nodiscard]] inline f64 f64_or(f64 fallback = 0.0) const noexcept {
        if (const Optional<f64> v = try_f64()) return *v;
        return fallback;
    }

    [[nodiscard]] inline StrView str_or(StrView fallback = {}) const noexcept {
        return kind_ == JsonKind::String ? storage_.s.view() : fallback;
    }

    [[nodiscard]] inline Span<const Json> elements() const noexcept {
        return kind_ == JsonKind::Array ? Span<const Json>(storage_.arr.data(), storage_.arr.size()) : Span<const Json>{};
    }

    [[nodiscard]] inline Span<const Pair<String, Json>> members() const noexcept {
        return kind_ == JsonKind::Object ? Span<const Pair<String, Json>>(storage_.obj.data(), storage_.obj.size()) :
                                           Span<const Pair<String, Json>>{};
    }

    [[nodiscard]] Json *find(StrView key) noexcept;
    [[nodiscard]] const Json *find(StrView key) const noexcept;

    [[nodiscard]] inline bool contains(StrView key) const noexcept { return find(key) != nullptr; }

    [[nodiscard]] usize size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

    template <class F>
    decltype(auto) visit(F &&fn) const {
        switch (kind_) {
            case JsonKind::Null: return loia::invoke(loia::forward<F>(fn), nullptr);
            case JsonKind::Bool: return loia::invoke(loia::forward<F>(fn), bool(storage_.b));
            case JsonKind::Int: return loia::invoke(loia::forward<F>(fn), i64(storage_.i));
            case JsonKind::Uint: return loia::invoke(loia::forward<F>(fn), u64(storage_.u));
            case JsonKind::Double: return loia::invoke(loia::forward<F>(fn), f64(storage_.d));
            case JsonKind::String: return loia::invoke(loia::forward<F>(fn), static_cast<const String &>(storage_.s));
            case JsonKind::Array: return loia::invoke(loia::forward<F>(fn), static_cast<const JsonArray &>(storage_.arr));
            case JsonKind::Object: return loia::invoke(loia::forward<F>(fn), static_cast<const JsonObject &>(storage_.obj));
        }
        loia::unreachable();
    }

    template <class F>
    decltype(auto) visit(F &&fn) {
        switch (kind_) {
            case JsonKind::Null: {
                nullptr_t n = nullptr;
                return loia::invoke(loia::forward<F>(fn), n);
            }
            case JsonKind::Bool: return loia::invoke(loia::forward<F>(fn), storage_.b);
            case JsonKind::Int: return loia::invoke(loia::forward<F>(fn), storage_.i);
            case JsonKind::Uint: return loia::invoke(loia::forward<F>(fn), storage_.u);
            case JsonKind::Double: return loia::invoke(loia::forward<F>(fn), storage_.d);
            case JsonKind::String: return loia::invoke(loia::forward<F>(fn), storage_.s);
            case JsonKind::Array: return loia::invoke(loia::forward<F>(fn), storage_.arr);
            case JsonKind::Object: return loia::invoke(loia::forward<F>(fn), storage_.obj);
        }
        loia::unreachable();
    }

    void swap(Json &other) noexcept;

    friend bool json_equal(const Json &a, const Json &b, bool order_sensitive_objects) noexcept;
    friend struct JsonWriter;

    friend inline bool operator==(const Json &lhs, const Json &rhs) noexcept { return json_equal(lhs, rhs, false); }

    friend inline bool operator!=(const Json &lhs, const Json &rhs) noexcept { return !json_equal(lhs, rhs, false); }

private:
    union Storage {
        bool b;
        i64 i;
        u64 u;
        f64 d;
        String s;
        JsonArray arr;
        JsonObject obj;

        constexpr Storage() noexcept : u(0) {}

        constexpr ~Storage() noexcept {}
    };

    void destroy() noexcept;
    void move_init_from(Json &&other) noexcept;

    JsonKind kind_ = JsonKind::Null;
    Storage storage_{};
};

inline void swap(Json &a, Json &b) noexcept { a.swap(b); }

static_assert(sizeof(Json) == 32 && alignof(Json) == 8, "loia::Json must be 32 bytes and 8-byte aligned on 64-bit platforms");

template <>
struct IsTriviallyRelocatable<Json> : true_type {};

// Non-owning total read view over an optional Json node; missing/wrong-kind operations safely yield empty/fallback values.
struct JsonRef {
    constexpr JsonRef() noexcept = default;
    constexpr JsonRef(const JsonRef &) noexcept = default;
    constexpr JsonRef(JsonRef &&) noexcept = default;
    constexpr JsonRef &operator=(const JsonRef &) & noexcept = default;
    constexpr JsonRef &operator=(JsonRef &&) & noexcept = default;

    constexpr JsonRef(nullptr_t) noexcept {}

    constexpr JsonRef(const Json &j) noexcept : ptr_(&j) {}

    JsonRef(const Json &&) = delete;

    constexpr explicit JsonRef(const Json *p) noexcept : ptr_(p) {}

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return ptr_ != nullptr; }

    [[nodiscard]] constexpr bool exists() const noexcept { return ptr_ != nullptr; }

    [[nodiscard]] constexpr bool is_missing() const noexcept { return ptr_ == nullptr; }

    [[nodiscard]] constexpr const Json *ptr() const noexcept { return ptr_; }

    [[nodiscard]] inline JsonKind kind() const noexcept { return ptr_ ? ptr_->kind() : JsonKind::Null; }

    [[nodiscard]] inline bool is_null() const noexcept { return ptr_ && ptr_->is_null(); }

    [[nodiscard]] inline bool is_bool() const noexcept { return ptr_ && ptr_->is_bool(); }

    [[nodiscard]] inline bool is_int() const noexcept { return ptr_ && ptr_->is_int(); }

    [[nodiscard]] inline bool is_uint() const noexcept { return ptr_ && ptr_->is_uint(); }

    [[nodiscard]] inline bool is_double() const noexcept { return ptr_ && ptr_->is_double(); }

    [[nodiscard]] inline bool is_number() const noexcept { return ptr_ && ptr_->is_number(); }

    [[nodiscard]] inline bool is_string() const noexcept { return ptr_ && ptr_->is_string(); }

    [[nodiscard]] inline bool is_array() const noexcept { return ptr_ && ptr_->is_array(); }

    [[nodiscard]] inline bool is_object() const noexcept { return ptr_ && ptr_->is_object(); }

    [[nodiscard]] inline bool is_sorted_object() const noexcept { return ptr_ && ptr_->is_sorted_object(); }

    [[nodiscard]] inline Optional<bool> try_bool() const noexcept { return ptr_ ? ptr_->try_bool() : nullopt; }

    [[nodiscard]] inline Optional<i64> try_i64() const noexcept { return ptr_ ? ptr_->try_i64() : nullopt; }

    [[nodiscard]] inline Optional<u64> try_u64() const noexcept { return ptr_ ? ptr_->try_u64() : nullopt; }

    [[nodiscard]] inline Optional<f64> try_f64() const noexcept { return ptr_ ? ptr_->try_f64() : nullopt; }

    template <Integral T>
        requires(!SameAs<T, bool>)
    [[nodiscard]] Optional<T> try_int() const noexcept {
        return ptr_ ? ptr_->try_int<T>() : nullopt;
    }

    [[nodiscard]] inline Optional<StrView> try_str() const noexcept { return ptr_ ? ptr_->try_str() : nullopt; }

    [[nodiscard]] inline const String *try_string() const noexcept { return ptr_ ? ptr_->try_string() : nullptr; }

    [[nodiscard]] inline const JsonArray *try_array() const noexcept { return ptr_ ? ptr_->try_array() : nullptr; }

    [[nodiscard]] inline const JsonObject *try_object() const noexcept { return ptr_ ? ptr_->try_object() : nullptr; }

    [[nodiscard]] inline bool bool_or(bool fallback = false) const noexcept { return ptr_ ? ptr_->bool_or(fallback) : fallback; }

    [[nodiscard]] inline i64 i64_or(i64 fallback = 0) const noexcept { return ptr_ ? ptr_->i64_or(fallback) : fallback; }

    [[nodiscard]] inline u64 u64_or(u64 fallback = 0) const noexcept { return ptr_ ? ptr_->u64_or(fallback) : fallback; }

    [[nodiscard]] inline f64 f64_or(f64 fallback = 0.0) const noexcept { return ptr_ ? ptr_->f64_or(fallback) : fallback; }

    [[nodiscard]] inline StrView str_or(StrView fallback = {}) const noexcept { return ptr_ ? ptr_->str_or(fallback) : fallback; }

    [[nodiscard]] inline JsonRef operator[](StrView key) const noexcept { return JsonRef(find(key)); }

    [[nodiscard]] inline JsonRef operator[](usize index) const noexcept {
        const JsonArray *arr = try_array();
        return arr ? JsonRef(arr->get(index)) : JsonRef{};
    }

    [[nodiscard]] inline Span<const Json> elements() const noexcept { return ptr_ ? ptr_->elements() : Span<const Json>{}; }

    [[nodiscard]] inline Span<const Pair<String, Json>> members() const noexcept {
        return ptr_ ? ptr_->members() : Span<const Pair<String, Json>>{};
    }

    [[nodiscard]] inline usize size() const noexcept { return ptr_ ? ptr_->size() : 0; }

    [[nodiscard]] inline bool empty() const noexcept { return ptr_ ? ptr_->empty() : true; }

    [[nodiscard]] inline bool contains(StrView key) const noexcept { return find(key) != nullptr; }

    [[nodiscard]] inline const Json *find(StrView key) const noexcept { return ptr_ ? ptr_->find(key) : nullptr; }

    // Dispatches nullptr_t (when missing or Null), bool, i64, u64, f64, const String &, const JsonArray &, or const JsonObject &.
    template <class F>
    decltype(auto) visit(F &&fn) const {
        if (!ptr_) return loia::invoke(loia::forward<F>(fn), nullptr);
        return ptr_->visit(loia::forward<F>(fn));
    }

private:
    const Json *ptr_ = nullptr;
};

static_assert(sizeof(JsonRef) == 8 && alignof(JsonRef) == 8 && is_trivially_copyable_v<JsonRef>,
              "loia::JsonRef must be an 8-byte trivially copyable pointer wrapper");

inline JsonRef Json::ref() const & noexcept { return JsonRef(*this); }

inline JsonRef Json::operator[](StrView key) const noexcept { return ref()[key]; }

inline JsonRef Json::operator[](usize index) const noexcept { return ref()[index]; }

inline JsonArray &JsonArray::operator=(JsonArray other) noexcept {
    swap(other);
    return *this;
}

inline JsonArray::iterator JsonArray::end() noexcept { return data_ + size_; }

inline JsonArray::const_iterator JsonArray::end() const noexcept { return data_ + size_; }

inline JsonArray::const_iterator JsonArray::cend() const noexcept { return data_ + size_; }

inline JsonArray::reference JsonArray::front() noexcept {
    detail::debug_assert(size_ > 0);
    return data_[0];
}

inline JsonArray::const_reference JsonArray::front() const noexcept {
    detail::debug_assert(size_ > 0);
    return data_[0];
}

inline JsonArray::reference JsonArray::back() noexcept {
    detail::debug_assert(size_ > 0);
    return data_[size_ - 1];
}

inline JsonArray::const_reference JsonArray::back() const noexcept {
    detail::debug_assert(size_ > 0);
    return data_[size_ - 1];
}

inline JsonArray::reference JsonArray::operator[](usize index) noexcept {
    detail::debug_assert(index < size_);
    return data_[index];
}

inline JsonArray::const_reference JsonArray::operator[](usize index) const noexcept {
    detail::debug_assert(index < size_);
    return data_[index];
}

inline JsonArray::pointer JsonArray::get(usize index) noexcept { return index < size_ ? data_ + index : nullptr; }

inline JsonArray::const_pointer JsonArray::get(usize index) const noexcept { return index < size_ ? data_ + index : nullptr; }

template <class... Args>
    requires(is_constructible_v<Json, Args &&...>)
inline JsonArray::reference JsonArray::emplace_back(Args &&...args) noexcept(is_nothrow_constructible_v<Json, Args &&...>) {
    if (size_ < cap_) [[likely]] {
        Json *slot = loia::construct_at(data_ + size_, loia::forward<Args>(args)...);
        ++size_;
        return *slot;
    }
    return emplace_back_slow(loia::forward<Args>(args)...);
}

template <class... Args>
    requires(is_constructible_v<Json, Args &&...>)
[[gnu::noinline]] JsonArray::reference JsonArray::emplace_back_slow(Args &&...args) noexcept(is_nothrow_constructible_v<Json, Args &&...>) {
    const usize new_cap = grow_capacity(size_ + 1);
    if (new_cap == 0) loia::oom_abort();
    void *mem = loia::alloc_bytes(new_cap * sizeof(Json), alignof(Json));
    if (!mem) loia::oom_abort();
    Json *new_data = static_cast<Json *>(mem);
    auto guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(Json), alignof(Json)); });
    Json *slot = loia::construct_at(new_data + size_, loia::forward<Args>(args)...);
    guard.dismiss();
    for (usize i = 0; i < size_; ++i) {
        loia::construct_at(new_data + i, loia::move(data_[i]));
        loia::destroy_at(data_ + i);
    }
    if (data_) {
        loia::free_bytes(data_, cap_ * sizeof(Json), alignof(Json));
    }
    data_ = new_data;
    cap_ = new_cap;
    ++size_;
    return *slot;
}

constexpr usize JsonArray::max_size() noexcept { return static_cast<usize>(-1) / sizeof(Json); }

inline JsonObject &JsonObject::operator=(JsonObject other) noexcept {
    swap(other);
    return *this;
}

inline JsonObject::iterator JsonObject::end() noexcept { return data_ + size_; }

inline JsonObject::const_iterator JsonObject::end() const noexcept { return data_ + size_; }

inline JsonObject::const_iterator JsonObject::cend() const noexcept { return data_ + size_; }

inline Json *JsonObject::find_value(StrView key) noexcept {
    iterator it = find(key);
    return it != end() ? &it->second : nullptr;
}

inline const Json *JsonObject::find_value(StrView key) const noexcept {
    const_iterator it = find(key);
    return it != end() ? &it->second : nullptr;
}

inline bool JsonObject::contains(StrView key) const noexcept { return find(key) != end(); }

inline Json &JsonObject::set(StrView key, Json value) noexcept { return insert_or_assign(key, loia::move(value)); }

constexpr usize JsonObject::max_size() noexcept {
    constexpr usize by_bytes = static_cast<usize>(-1) / sizeof(value_type);
    return by_bytes < kCapMask ? by_bytes : kCapMask;
}

struct JsonReadOptions {
    bool allow_bom = true;
    u32 max_depth = 256;
    bool validate_utf8 = true;
    // Duplicate object keys resolve last-wins at first-seen position (or ascending key order when sort_keys is true).
    bool sort_keys = false;
};

enum class JsonToken : u8 {
    Eof = 0,
    Null,
    Bool,
    Number,
    String,
    ArrayStart,
    ObjectStart,
    Invalid,
};

struct JsonReader {
    explicit JsonReader(StrView input, JsonReadOptions opts = {}) noexcept;

    [[nodiscard]] inline StrView input() const noexcept { return input_; }

    [[nodiscard]] inline JsonReadOptions options() const noexcept { return opts_; }

    [[nodiscard]] inline usize offset() const noexcept { return pos_; }

    [[nodiscard]] inline const JsonError &error() const noexcept { return error_; }

    [[nodiscard]] inline bool has_error() const noexcept { return static_cast<bool>(error_); }

    void fail(JsonErrorCode code, usize at_offset, StrView detail = {}) noexcept {
        if (!error_ && code != JsonErrorCode::None) {
            error_ = JsonError{code, at_offset, detail};
        }
    }

    void fail_here(JsonErrorCode code, StrView detail = {}) noexcept { fail(code, pos_, detail); }

    void skip_ws() noexcept;

    [[nodiscard]] inline bool at_end() noexcept {
        skip_ws();
        return pos_ >= input_.size();
    }

    [[nodiscard]] bool expect_eof() noexcept;
    [[nodiscard]] JsonToken peek() noexcept;

    [[nodiscard]] bool read_null() noexcept;
    [[nodiscard]] bool read_bool(bool &out) noexcept;
    [[nodiscard]] bool read_i64(i64 &out) noexcept;
    [[nodiscard]] bool read_u64(u64 &out) noexcept;
    [[nodiscard]] bool read_int(int &out) noexcept;
    [[nodiscard]] bool read_f64(f64 &out) noexcept;
    [[nodiscard]] bool read_string(String &out) noexcept;
    // Zero-copy StrView into the input buffer when unescaped (leaving scratch untouched); unescapes into scratch when
    // escapes are present. Returned view is invalidated if either the input buffer or scratch is mutated or destroyed.
    [[nodiscard]] bool read_string_view(StrView &out, String &scratch) noexcept;

    // Pass first = true on entry. next_* returns false on closing ']'/'}' OR parse error; check has_error() after the loop.
    [[nodiscard]] bool begin_array() noexcept;
    [[nodiscard]] bool next_array_elem(bool &first) noexcept;

    [[nodiscard]] bool begin_object() noexcept;
    [[nodiscard]] bool next_object_key(bool &first, String &key) noexcept;
    // Zero-copy StrView into the input buffer when unescaped (leaving scratch untouched); unescapes into scratch when
    // escapes are present. Returned view is invalidated if either the input buffer or scratch is mutated or destroyed.
    [[nodiscard]] bool next_object_key_view(bool &first, StrView &key, String &scratch) noexcept;
    // Sets key_start to the byte offset of the first character inside the key's opening quote.
    [[nodiscard]] bool next_object_key_with_offset(bool &first, String &key, usize &key_start) noexcept;
    // Zero-copy view variant of next_object_key_with_offset (same borrowing contract as next_object_key_view).
    [[nodiscard]] bool next_object_key_view_with_offset(bool &first, StrView &key, usize &key_start, String &scratch) noexcept;

    [[nodiscard]] bool skip_value() noexcept;
    [[nodiscard]] bool read_raw_value(StrView &out) noexcept;
    [[nodiscard]] bool read_dom(Json &out) noexcept;

private:
    friend struct detail::JsonFastAccess;

    struct NumberSpan {
        usize start = 0;
        usize end = 0;
        bool has_minus = false;
        bool has_frac = false;
        bool has_exp = false;
    };

    struct ParsedNumber {
        NumberSpan span{};
        u64 mag = 0;
        u64 f_mantissa = 0;
        i64 f_exp10 = 0;
        bool mag_overflow = false;
        bool f_truncated = false;
    };

    bool match_literal(StrView lit, JsonErrorCode wrong_start, StrView expected_msg) noexcept;
    bool scan_number_fast(ParsedNumber &num, JsonErrorCode wrong_start) noexcept;
    bool parse_f64_span(const NumberSpan &span, f64 &out) noexcept;
    bool parse_hex4(usize esc_pos, u32 &out) noexcept;
    bool scan_string_chunk(usize quote_pos) noexcept;
    bool unescape_string_tail(usize quote_pos, usize content_start, String &out) noexcept;
    bool next_object_key_view_slow(bool &first, StrView &key, usize &key_start, String &scratch) noexcept;
    bool skip_string() noexcept;

    StrView input_{};
    usize pos_ = 0;
    u32 depth_ = 0;
    JsonReadOptions opts_{};
    JsonError error_{};
};

struct JsonWriteOptions {
    int indent = -1;
    bool escape_slash = false;
    bool escape_del = false;
    bool repair_invalid_utf8 = true;
    bool sort_keys = false;
    bool skip_defaults = false; // reflected objects only, retaining required keys
};

struct JsonWriter {
    struct [[nodiscard]] ArrayScope {
        inline explicit ArrayScope(JsonWriter &w) noexcept : w_(&w) { w_->begin_array(); }

        ArrayScope(const ArrayScope &) = delete;
        ArrayScope &operator=(const ArrayScope &) = delete;

        inline ArrayScope(ArrayScope &&other) noexcept : w_(loia::exchange(other.w_, nullptr)) {}

        ArrayScope &operator=(ArrayScope &&) = delete;

        inline ~ArrayScope() noexcept {
            if (w_) w_->end_array();
        }

    private:
        JsonWriter *w_ = nullptr;
    };

    struct [[nodiscard]] ObjectScope {
        inline explicit ObjectScope(JsonWriter &w) noexcept : w_(&w) { w_->begin_object(); }

        ObjectScope(const ObjectScope &) = delete;
        ObjectScope &operator=(const ObjectScope &) = delete;

        inline ObjectScope(ObjectScope &&other) noexcept : w_(loia::exchange(other.w_, nullptr)) {}

        ObjectScope &operator=(ObjectScope &&) = delete;

        inline ~ObjectScope() noexcept {
            if (w_) w_->end_object();
        }

    private:
        JsonWriter *w_ = nullptr;
    };

    inline explicit JsonWriter(JsonWriteOptions opts = {}) noexcept : opts_(opts), out_(&owned_) {}

    inline explicit JsonWriter(StrBuf &target, JsonWriteOptions opts = {}) noexcept : opts_(opts), out_(&target) {}

    JsonWriter(const JsonWriter &) = delete;
    JsonWriter &operator=(const JsonWriter &) = delete;

    inline JsonWriter(JsonWriter &&other) noexcept
        : opts_(other.opts_), owned_(detach_for_move(other)), out_(other.out_ == &other.owned_ ? &owned_ : other.out_),
          stack_(loia::move(other.stack_)), after_key_(loia::exchange(other.after_key_, false)) {
        other.out_ = &other.owned_;
    }

    inline JsonWriter &operator=(JsonWriter &&other) noexcept {
        if (this == &other) return *this;
        cur_ = {};
        fast_depth_ = 0;
        other.cur_ = {};
        other.fast_depth_ = 0;
        opts_ = other.opts_;
        owned_ = loia::move(other.owned_);
        out_ = (other.out_ == &other.owned_) ? &owned_ : other.out_;
        stack_ = loia::move(other.stack_);
        after_key_ = loia::exchange(other.after_key_, false);
        other.out_ = &other.owned_;
        return *this;
    }

    ~JsonWriter() noexcept = default;

    void write_null() noexcept;
    void write_bool(bool v) noexcept;
    void write_i64(i64 v) noexcept;
    void write_u64(u64 v) noexcept;
    void write_int(int v) noexcept;
    void write_f64(f64 v) noexcept;
    void write_string(StrView s) noexcept;
    void write_raw(StrView raw_json) noexcept;

    void begin_array() noexcept;
    void end_array() noexcept;

    void begin_object() noexcept;
    void key(StrView k) noexcept;
    void end_object() noexcept;

    [[nodiscard]] inline ArrayScope array_scope() noexcept { return ArrayScope(*this); }

    [[nodiscard]] inline ObjectScope object_scope() noexcept { return ObjectScope(*this); }

    void write_dom(const Json &value) noexcept;

    [[nodiscard]] inline JsonWriteOptions options() const noexcept { return opts_; }

    [[nodiscard]] inline StrView view() const noexcept { return out_->view(); }

    [[nodiscard]] inline String take() noexcept {
        cur_ = {};
        fast_depth_ = 0;
        detail::debug_assert(out_ == &owned_ && stack_.empty());
        stack_.clear();
        after_key_ = false;
        return out_->take();
    }

    inline void clear() noexcept {
        cur_ = {};
        fast_depth_ = 0;
        out_->clear();
        stack_.clear();
        after_key_ = false;
    }

private:
    friend struct detail::JsonFastAccess;

    static inline StrBuf &&detach_for_move(JsonWriter &other) noexcept {
        other.cur_ = {};
        other.fast_depth_ = 0;
        return loia::move(other.owned_);
    }

    void attach_cursor() noexcept;
    void grow_cursor(usize need) noexcept;

    JsonWriteOptions opts_{};
    StrBuf owned_{};
    StrBuf *out_ = nullptr;
    SmallVec<u8, 32> stack_{};
    bool after_key_ = false;
    detail::StringBufAccess::Cursor cur_{};
    u32 fast_depth_ = 0;
};

template <>
struct IsTriviallyRelocatable<JsonWriter> : false_type {};

[[nodiscard]] Expected<Json, JsonError> parse_json(StrView input, JsonReadOptions opts = {}) noexcept;
[[nodiscard]] String dump_json(const Json &value, JsonWriteOptions opts = {}) noexcept;

namespace detail {

enum JsonFieldFlag : u16 {
    kFieldNone = 0,
    kFieldRequired = 1u << 0,
    kFieldOptional = 1u << 1,    // absent or null -> empty (unless kFieldRejectNull); omitted on write unless EmitNull
    kFieldNullable = 1u << 2,    // 3-state JsonNullable: absent / null / value
    kFieldDefaultable = 1u << 3, // absent keeps C++ initializer
    kFieldEmitNull = 1u << 4,    // write null for empty Optional
    kFieldSkip = 1u << 5,        // ignore on read & write
    kFieldConstTag = 1u << 6,    // constant literal string checked on read & emitted on write
    kFieldSimpleKey = 1u << 7,   // wire_key holds pre-quoted ",\"<name>\":" requiring no JSON escaping
    kFieldRejectNull = 1u << 8,  // reject JSON null on Optional field (absent still decodes as empty)
};

enum class JsonFieldKind : u8 {
    Custom = 0,
    Bool,
    I32,
    I64,
    U32,
    U64,
    F32,
    F64,
    LoiaString,
    OptBool,
    OptI32,
    OptI64,
    OptU32,
    OptU64,
    OptF32,
    OptF64,
    OptLoiaString,
    NestedObject,
    OptNestedObject,
    VecNestedObject,
    VecI32,
    VecI64,
    VecF64,
    VecLoiaString,
};

struct JsonObjectDesc;

struct JsonFieldDesc {
    StrView name{};
    u16 flags = 0;
    StrView const_value{}; // used when kFieldConstTag is set
    bool (*read_text)(JsonReader &r, void *obj, JsonDecodeError &err) = nullptr;
    bool (*read_dom)(JsonRef ref, void *obj, JsonDecodeError &err) = nullptr;
    void (*write)(JsonWriter &w, const void *obj) = nullptr;
    bool (*is_present)(const void *obj) = nullptr; // for Optional/Nullable omit-on-write check
    // Direct-dispatch metadata (optional; defaults to Custom fallback when omitted).
    StrView wire_key{}; // when kFieldSimpleKey: ",\"<name>\":" (substr(1) is "\"<name>\":")

    union SubDesc {
        const JsonObjectDesc *ptr = nullptr;    // NestedObject / OptNestedObject
        const JsonObjectDesc *(*fn)() noexcept; // lazy cycle-safe descriptor for VecNestedObject
    } sub{};

    void *(*mutate_fn)(void *member, bool reset) = nullptr; // VecNestedObject: clear/emplace_back; OptNestedObject: reset/emplace
    u32 offset = 0;
    u32 aux = 0; // OptNestedObject: engaged_ offset; VecNestedObject: element stride
    JsonFieldKind kind = JsonFieldKind::Custom;
};

enum class JsonDefaultAction : u8 { Write, Omit, EmitNull };

struct JsonObjectDesc {
    Span<const JsonFieldDesc> fields{};
    Span<const StrView> ignored_keys{};
    bool allow_unknown = false;
    bool allow_duplicate = false;
    bool sort_output = false;
    bool (*validate)(const void *obj, JsonDecodeError &err) = nullptr;
    bool has_required_mask = false;
    u64 required_mask = 0; // bit i set iff i < 64 && required && !skip
    void (*mark_defaults)(const void *obj, Span<JsonDefaultAction> actions) = nullptr;
};

[[nodiscard]] bool decode_object_text(JsonReader &r, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err);
[[nodiscard]] bool decode_object_dom(JsonRef ref, const JsonObjectDesc &desc, void *obj, JsonDecodeError &err);
void encode_object(JsonWriter &w, const JsonObjectDesc &desc, const void *obj);

[[nodiscard]] bool decode_tagged_text(JsonReader &r, StrView tag_key, Span<const StrView> tags, Optional<usize> default_idx,
                                      bool (*decode_alt)(usize idx, JsonReader &sub, void *var, JsonDecodeError &err), void *var,
                                      JsonDecodeError &err, bool allow_duplicate = false);
[[nodiscard]] bool decode_tagged_dom(JsonRef ref, StrView tag_key, Span<const StrView> tags, Optional<usize> default_idx,
                                     bool (*decode_alt)(usize idx, JsonRef sub, void *var, JsonDecodeError &err), void *var,
                                     JsonDecodeError &err, bool allow_duplicate = false);

} // namespace detail

} // namespace loia
