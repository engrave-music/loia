export module loia.reflect;

import loia.core;
import loia.text;
import loia.containers.seq;
export import loia.json;

export namespace loia {

template <usize N>
struct FixedStr {
    char data[N + 1]{};

    constexpr FixedStr() noexcept = default;

    constexpr FixedStr(const char (&lit)[N + 1]) noexcept {
        for (usize i = 0; i < N; ++i) {
            data[i] = lit[i];
        }
        data[N] = '\0';
    }

    constexpr explicit FixedStr(StrView sv) noexcept {
        const usize count = sv.size() < N ? sv.size() : N;
        for (usize i = 0; i < count; ++i) {
            data[i] = sv[i];
        }
        data[count] = '\0';
    }

    [[nodiscard]] static constexpr usize size() noexcept { return N; }

    [[nodiscard]] static constexpr bool empty() noexcept { return N == 0; }

    [[nodiscard]] constexpr const char *c_str() const noexcept { return data; }

    [[nodiscard]] constexpr StrView view() const noexcept { return StrView(data, N); }

    [[nodiscard]] constexpr operator StrView() const noexcept { return view(); }

    [[nodiscard]] constexpr char operator[](usize i) const noexcept { return data[i]; }

    [[nodiscard]] constexpr const char *begin() const noexcept { return data; }

    [[nodiscard]] constexpr const char *end() const noexcept { return data + N; }

    friend constexpr bool operator==(const FixedStr &, const FixedStr &) noexcept = default;
};

template <usize N>
FixedStr(const char (&)[N]) -> FixedStr<N - 1>;

namespace reflect {

using loia::FixedStr;

// Compiler-specific aggregate reflection backend isolated in detail so P2996
// can replace it without changing any caller-facing API.
namespace detail {

template <class T, int = (static_cast<void>(T{}), 0)>
consteval bool test_constexpr_default_init(int) noexcept {
    return true;
}

template <class T>
consteval bool test_constexpr_default_init(...) noexcept {
    return false;
}

template <class T>
inline constexpr bool is_constexpr_default_init_v = test_constexpr_default_init<T>(0);

// Reflection only needs stable subobject addresses. Keep object inactive:
// a default initializer can allocate, and some aggregates have no constexpr
// constructor at all. Never read a value through exemplar.
template <class T>
union ExemplarStorage {
    unsigned char empty = 0;
    T object;

    constexpr ~ExemplarStorage() noexcept {}
};

template <class T>
inline constexpr ExemplarStorage<T> exemplar_storage{};

template <class T>
inline constexpr const T &exemplar = exemplar_storage<T>.object;

template <class T>
consteval usize compute_field_count() noexcept {
    return static_cast<usize>(__builtin_structured_binding_size(T));
}

template <auto Ptr>
consteval const char *raw_member_name() noexcept {
    return __PRETTY_FUNCTION__;
}

struct ParsedMemberName {
    bool ok = false;
    usize start = 0;
    usize len = 0;
};

consteval bool is_ident_start(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

consteval bool is_ident_char(char c) noexcept { return is_ident_start(c) || (c >= '0' && c <= '9'); }

consteval ParsedMemberName parse_pretty_member_name(StrView raw) noexcept {
    const Optional<usize> end_opt = raw.rfind(']');
    if (!end_opt || *end_opt == 0) return {};
    const usize end = *end_opt;

    usize delim = end;
    while (delim > 0) {
        const char c = raw[delim - 1];
        if (c == '.' || c == '>' || c == ':') {
            break;
        }
        --delim;
    }
    if (delim == 0 || delim >= end) return {};

    const usize start = delim;
    const usize len = end - start;
    if (len == 0 || !is_ident_start(raw[start])) return {};
    for (usize i = 1; i < len; ++i) {
        if (!is_ident_char(raw[start + i])) return {};
    }
    return ParsedMemberName{true, start, len};
}

template <class Owner, class Member>
constexpr decltype(auto) forward_member(Member &m) noexcept {
    if constexpr (is_lvalue_reference_v<Owner>) {
        return (m);
    } else {
        return loia::move(m);
    }
}

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc++26-extensions"
#endif

template <class T>
auto probe_reflectable_members(T &obj) {
    if constexpr (compute_field_count<T>() == 0) {
        return true_type{};
    } else {
        [[maybe_unused]] auto &[... fields] = obj;
        constexpr bool no_refs = (!is_reference_v<decltype(fields)> && ...);
        constexpr bool all_addressable = (requires { __builtin_addressof(fields); } && ...);
        return bool_constant<no_refs && all_addressable>{};
    }
}

template <class T>
inline constexpr bool reflectable_members_v = decltype(probe_reflectable_members(declval<T &>()))::value;

template <class T, usize I>
consteval StrView field_name_raw() noexcept {
    const auto &[... fields] = exemplar<T>;
    return StrView(raw_member_name<__builtin_addressof(fields...[I])>());
}

template <class T, usize I>
consteval auto make_field_name_fixed() noexcept {
    constexpr StrView raw = field_name_raw<T, I>();
    constexpr ParsedMemberName parsed = parse_pretty_member_name(raw);
    static_assert(parsed.ok, "loia::reflect: unexpected __PRETTY_FUNCTION__ format for aggregate member name");
    return FixedStr<parsed.len>(raw.substr(parsed.start, parsed.len));
}

template <class T, usize I>
inline constexpr auto field_name_storage = make_field_name_fixed<T, I>();

template <class T, usize... Is>
consteval Array<StrView, sizeof...(Is)> make_field_names_array(IndexSeq<Is...>) noexcept {
    if constexpr (sizeof...(Is) == 0) {
        return Array<StrView, 0>{};
    } else {
        return Array<StrView, sizeof...(Is)>{{field_name_storage<T, Is>.view()...}};
    }
}

template <class T>
inline constexpr Array<StrView, compute_field_count<T>()> field_names_storage =
    make_field_names_array<T>(MakeIndexSeq<compute_field_count<T>()>{});

template <class T, usize I>
auto field_type_probe(T &obj) {
    auto &[... fields] = obj;
    return type_identity<decltype(fields...[I])>{};
}

template <class T, usize I>
using field_type_t = typename decltype(field_type_probe<T, I>(declval<T &>()))::type;

template <usize I, class T>
constexpr decltype(auto) get_field_impl(T &&obj) noexcept {
    auto &&[... fields] = obj;
    return forward_member<T>(fields...[I]);
}

template <class T, class F>
constexpr decltype(auto) visit_fields_impl(T &&obj, F &&fn) {
    using Raw = remove_cvref_t<T>;
    if constexpr (compute_field_count<Raw>() == 0) {
        return loia::forward<F>(fn)();
    } else {
        auto &&[... fields] = obj;
        return loia::forward<F>(fn)(forward_member<T>(fields)...);
    }
}

template <class T, class F, usize... Is>
constexpr void for_each_field_indexed(T &&obj, F &&fn, IndexSeq<Is...>) {
    using Raw = remove_cvref_t<T>;
    if constexpr (sizeof...(Is) > 0) {
        auto &&[... fields] = obj;
        (static_cast<void>(fn(integral_constant<usize, Is>{}, field_name_storage<Raw, Is>.view(), forward_member<T>(fields...[Is]))), ...);
    }
}

template <class T, class M, usize... Is>
consteval usize field_index_of_impl(M T::*mp, IndexSeq<Is...>) noexcept {
    if constexpr (sizeof...(Is) == 0) {
        return 0;
    } else {
        const auto &[... fields] = exemplar<T>;
        const M *target = __builtin_addressof(exemplar<T>.*mp);
        usize found = sizeof...(Is);
        (([&]() {
             if constexpr (SameAs<remove_cv_t<decltype(fields...[Is])>, remove_cv_t<M>>) {
                 if (__builtin_addressof(fields...[Is]) == target) {
                     found = Is;
                 }
             }
         })(),
         ...);
        return found;
    }
}

#if defined(__clang__)
#pragma clang diagnostic pop
#endif

} // namespace detail

template <class T>
concept AggregateClass = is_class_v<remove_cvref_t<T>> && !is_union_v<remove_cvref_t<T>> && __is_aggregate(remove_cvref_t<T>) &&
                         requires { __builtin_structured_binding_size(remove_cvref_t<T>); };

template <class T>
concept ReflectableAggregate = AggregateClass<T> && detail::reflectable_members_v<remove_cvref_t<T>>;

template <class T>
concept ConstexprExemplar = ReflectableAggregate<T> && detail::is_constexpr_default_init_v<remove_cvref_t<T>>;

template <class T>
    requires ReflectableAggregate<T>
inline constexpr usize field_count = detail::compute_field_count<remove_cvref_t<T>>();

template <class T, usize I>
    requires(ReflectableAggregate<T> && I < field_count<T>)
using field_type_t = detail::field_type_t<remove_cvref_t<T>, I>;

template <class T, usize I>
    requires(ReflectableAggregate<T> && I < field_count<T>)
[[nodiscard]] constexpr StrView field_name() noexcept {
    return detail::field_name_storage<remove_cvref_t<T>, I>.view();
}

template <class T>
    requires ReflectableAggregate<T>
[[nodiscard]] constexpr const Array<StrView, field_count<T>> &field_names() noexcept {
    return detail::field_names_storage<remove_cvref_t<T>>;
}

template <usize I, class T>
    requires(ReflectableAggregate<T> && I < field_count<T>)
[[nodiscard]] constexpr decltype(auto) get_field(T &&obj) noexcept {
    return detail::get_field_impl<I>(loia::forward<T>(obj));
}

template <class T, class F>
    requires ReflectableAggregate<T>
constexpr decltype(auto) visit_fields(T &&obj, F &&fn) {
    return detail::visit_fields_impl(loia::forward<T>(obj), loia::forward<F>(fn));
}

template <class T, class F>
    requires ReflectableAggregate<T>
constexpr void for_each_field(T &&obj, F &&fn) {
    detail::for_each_field_indexed(loia::forward<T>(obj), loia::forward<F>(fn), MakeIndexSeq<field_count<remove_cvref_t<T>>>{});
}

template <class T, class M>
    requires ReflectableAggregate<T>
[[nodiscard]] consteval usize field_index_of(M T::*mp) noexcept {
    return detail::field_index_of_impl<remove_cvref_t<T>>(mp, MakeIndexSeq<field_count<remove_cvref_t<T>>>{});
}

namespace detail {

struct CalibrationProbe {
    int alpha;
    double beta_2;
};

struct EmptyProbe {};

static_assert(ConstexprExemplar<CalibrationProbe>);
static_assert(field_count<CalibrationProbe> == 2);
static_assert(field_name<CalibrationProbe, 0>() == "alpha");
static_assert(field_name<CalibrationProbe, 1>() == "beta_2");
static_assert(field_names<CalibrationProbe>()[0] == "alpha");
static_assert(field_names<CalibrationProbe>()[1] == "beta_2");
static_assert(SameAs<loia::reflect::field_type_t<CalibrationProbe, 0>, int>);
static_assert(SameAs<loia::reflect::field_type_t<CalibrationProbe, 1>, double>);
static_assert(field_index_of(&CalibrationProbe::alpha) == 0);
static_assert(field_index_of(&CalibrationProbe::beta_2) == 1);

static_assert(ConstexprExemplar<EmptyProbe>);
static_assert(field_count<EmptyProbe> == 0);
static_assert(field_names<EmptyProbe>().empty());

} // namespace detail

} // namespace reflect

} // namespace loia

export namespace loia {

namespace detail {

template <class T>
struct is_json_nullable : false_type {};

template <class T>
struct is_json_nullable<JsonNullable<T>> : true_type {};

template <class T>
inline constexpr bool is_json_nullable_v = is_json_nullable<remove_cvref_t<T>>::value;

template <class T>
struct is_json_kv_map : false_type {};

template <class V>
struct is_json_kv_map<JsonKvMap<V>> : true_type {};

template <class T>
inline constexpr bool is_json_kv_map_v = is_json_kv_map<remove_cvref_t<T>>::value;

template <class T>
struct is_loia_array : false_type {};

template <class T, usize N>
struct is_loia_array<Array<T, N>> : true_type {};

template <class T>
inline constexpr bool is_loia_array_v = is_loia_array<remove_cvref_t<T>>::value;

template <class T>
struct is_loia_vec : false_type {};

template <class T>
struct is_loia_vec<Vec<T>> : true_type {};

template <class T>
inline constexpr bool is_loia_vec_v = is_loia_vec<remove_cvref_t<T>>::value;

template <class T>
struct loia_array_size : integral_constant<usize, 0> {};

template <class T, usize N>
struct loia_array_size<Array<T, N>> : integral_constant<usize, N> {};

template <class T>
inline constexpr usize loia_array_size_v = loia_array_size<remove_cvref_t<T>>::value;

template <class T>
struct is_json_range_mod : false_type {};

template <class Lo, class Hi>
struct is_json_range_mod<JsonRangeMod<Lo, Hi>> : true_type {};

template <class T>
struct is_json_check_mod : false_type {};

template <class Fn>
struct is_json_check_mod<JsonCheckMod<Fn>> : true_type {};

// ADL hook so get_if<I>(&variant) finds std::get_if without including <variant>.
struct VariantAdlDummy {};

template <usize>
void get_if(VariantAdlDummy) = delete;

template <class T>
struct VariantTraits {
    static constexpr bool is_variant = false;
    static constexpr usize count = 0;
};

template <template <class...> class V, class... Ts>
    requires(sizeof...(Ts) > 0 &&
             requires(const V<Ts...> &cv) {
                 { cv.index() } -> Integral;
                 { get_if<0>(&cv) };
             })
struct VariantTraits<V<Ts...>> {
    static constexpr bool is_variant = true;
    static constexpr usize count = sizeof...(Ts);

    template <usize I>
    using alt_t = __type_pack_element<I, Ts...>;
};

template <class T>
concept VariantLike = VariantTraits<remove_cvref_t<T>>::is_variant;

template <class T>
concept JsonInteger = Integral<T> && !SameAs<T, bool> && !SameAs<T, char> && !SameAs<T, wchar_t> && !SameAs<T, char8_t> &&
                      !SameAs<T, char16_t> && !SameAs<T, char32_t>;

template <class T>
concept StdStringLike = !SameAs<T, String> && !SameAs<T, StrView> && requires(T &s, const T &cs, const char *p, usize n) {
    typename T::value_type;
    requires SameAs<typename T::value_type, char>;
    { cs.data() } -> ConvertibleTo<const char *>;
    { cs.size() } -> Integral;
    { s.assign(p, n) };
    { s.clear() };
};

template <class T>
concept StringLike = SameAs<T, String> || StdStringLike<T>;

template <class T>
concept OptionalLike = !SameAs<T, Json> && !SameAs<T, JsonRef> && !is_json_nullable_v<T> && requires(T &o, const T &co) {
    typename T::value_type;
    { co.has_value() } -> SameAs<bool>;
    { o.reset() };
    { *o } -> ConvertibleTo<typename T::value_type &>;
    { *co } -> ConvertibleTo<const typename T::value_type &>;
};

template <class T>
concept DynamicSequenceLike =
    !SameAs<T, String> && !SameAs<T, StrView> && !SameAs<T, Json> && !SameAs<T, JsonArray> && !SameAs<T, JsonObject> &&
    !SameAs<T, JsonRaw> && !StdStringLike<T> && !is_loia_array_v<T> && !is_span_v<T> && !is_json_kv_map_v<T> && !OptionalLike<T> &&
    !is_json_nullable_v<T> && !VariantLike<T> && requires(T &seq, const T &cseq, typename T::value_type &&elem) {
        typename T::value_type;
        { seq.clear() };
        { seq.push_back(loia::move(elem)) };
        { cseq.begin() };
        { cseq.end() };
        { cseq.size() } -> Integral;
    };

template <class P>
concept KvPairLike = requires(P &p, const P &cp) {
    p.first;
    p.second;
    requires StringLike<remove_cvref_t<decltype(p.first)>>;
};

template <class T>
concept KvMapSequenceLike = DynamicSequenceLike<T> && KvPairLike<typename T::value_type>;

template <class T>
concept HasJsonCodecReadText = requires(JsonReader &r, T &out, JsonDecodeError &err) { JsonCodec<T>::read(r, out, err); } ||
                               requires(JsonReader &r, T &out, JsonDecodeError &err) { JsonCodec<T>::read_text(r, out, err); } ||
                               requires(JsonReader &r, T &out) { JsonCodec<T>::read(r, out); };

template <class T>
concept HasJsonCodecReadDom = requires(JsonRef ref, T &out, JsonDecodeError &err) { JsonCodec<T>::read_dom(ref, out, err); };

template <class T>
concept HasJsonCodecWrite = requires(JsonWriter &w, const T &v) { JsonCodec<T>::write(w, v); };

template <class T>
concept HasJsonCodecWriteDom = requires(const T &v) {
    { JsonCodec<T>::write_dom(v) } -> SameAs<Json>;
};

template <class T>
concept HasJsonCodec = HasJsonCodecReadText<T> || HasJsonCodecReadDom<T> || HasJsonCodecWrite<T> || HasJsonCodecWriteDom<T>;

template <class E>
concept HasJsonEnum = Enum<E> && requires { JsonEnum<E>::table; };

template <class T>
concept HasMetaFields = requires { JsonMeta<T>::fields; };

template <class T>
concept HasMetaConstTag = requires {
    JsonMeta<T>::const_tag.first;
    JsonMeta<T>::const_tag.second;
};

template <class T>
concept HasMetaTag = requires { JsonMeta<T>::tag; };

template <class T>
concept HasMetaByKind = requires {
    { JsonMeta<T>::by_kind } -> ConvertibleTo<bool>;
};

// Preserve explicit, potentially partial field lists for types that used
// the non-reflected codec before runtime initializers were supported.
template <class T>
concept UseReflectedFields = reflect::ConstexprExemplar<T> || (!HasMetaFields<T> && reflect::ReflectableAggregate<T>);

template <class T>
concept JsonStructLike = !HasJsonCodec<T> && !SameAs<T, bool> && !JsonInteger<T> && !FloatingPoint<T> && !SameAs<T, String> &&
                         !SameAs<T, StrView> && !StdStringLike<T> && !SameAs<T, Json> && !SameAs<T, JsonRaw> && !OptionalLike<T> &&
                         !is_json_nullable_v<T> && !is_json_kv_map_v<T> && !is_loia_array_v<T> && !is_span_v<T> &&
                         !DynamicSequenceLike<T> && !Enum<T> && !VariantLike<T> && (UseReflectedFields<T> || HasMetaFields<T>);

// Integer range helpers without <limits>.
template <SignedIntegral T>
consteval i64 signed_max_of() noexcept {
    if constexpr (sizeof(T) == 8) {
        return static_cast<i64>(0x7FFFFFFFFFFFFFFFULL);
    } else {
        return static_cast<i64>((u64{1} << (sizeof(T) * 8 - 1)) - 1);
    }
}

template <SignedIntegral T>
consteval i64 signed_min_of() noexcept {
    return -signed_max_of<T>() - 1;
}

template <UnsignedIntegral T>
consteval u64 unsigned_max_of() noexcept {
    if constexpr (sizeof(T) == 8) {
        return ~u64{0};
    } else {
        return (u64{1} << (sizeof(T) * 8)) - 1;
    }
}

inline void copy_reader_error(const JsonReader &r, JsonDecodeError &err) {
    if (err) return;
    const JsonError &re = r.error();
    if (re) {
        err.code = re.code;
        err.offset = re.offset;
        err.detail.assign(re.detail);
    } else {
        err.code = JsonErrorCode::InvalidSyntax;
        err.offset = r.offset();
        err.detail.assign("invalid JSON");
    }
}

inline void set_decode_error(JsonDecodeError &err, JsonErrorCode code, usize offset, StrView msg) {
    if (!err) {
        err.code = code;
        err.offset = offset;
        err.detail.assign(msg);
    }
}

template <class S>
[[nodiscard]] StrView as_str_view(const S &s) noexcept {
    if constexpr (SameAs<remove_cvref_t<S>, String>) {
        return s.view();
    } else if constexpr (SameAs<remove_cvref_t<S>, StrView>) {
        return s;
    } else {
        return StrView(s.data(), static_cast<usize>(s.size()));
    }
}

template <class S>
void assign_string_like(S &dst, StrView src) {
    if constexpr (SameAs<S, String>) {
        dst.assign(src);
    } else {
        dst.assign(src.data(), src.size());
    }
}

[[nodiscard]] inline Optional<usize> count_utf8_codepoints(StrView s) noexcept {
    if (!is_valid_utf8(s)) return nullopt;
    usize count = 0;
    for (usize i = 0; i < s.size(); ++i) {
        if ((static_cast<u8>(s[i]) & 0xC0u) != 0x80u) {
            ++count;
        }
    }
    return count;
}

// snake_case -> camelCase conversion at consteval time, stripping trailing '_'.
consteval usize camel_case_len(StrView s) noexcept {
    usize n = s.size();
    while (n > 0 && s[n - 1] == '_') --n;
    if (n == 0) return s.size();

    usize out = 0;
    bool leading = true;
    for (usize i = 0; i < n; ++i) {
        const char c = s[i];
        if (c == '_') {
            if (leading) ++out;
        } else {
            leading = false;
            ++out;
        }
    }
    return out;
}

template <usize OutLen>
consteval FixedStr<OutLen> make_camel_case(StrView s) noexcept {
    FixedStr<OutLen> res{};
    usize n = s.size();
    while (n > 0 && s[n - 1] == '_') --n;
    if (n == 0) {
        for (usize i = 0; i < OutLen; ++i) res.data[i] = s[i];
        res.data[OutLen] = '\0';
        return res;
    }

    usize out = 0;
    bool leading = true;
    bool cap_next = false;
    for (usize i = 0; i < n; ++i) {
        const char c = s[i];
        if (c == '_') {
            if (leading) {
                res.data[out++] = '_';
            } else {
                cap_next = true;
            }
        } else {
            leading = false;
            if (cap_next && c >= 'a' && c <= 'z') {
                res.data[out++] = static_cast<char>(c - 'a' + 'A');
            } else {
                res.data[out++] = c;
            }
            cap_next = false;
        }
    }
    res.data[out] = '\0';
    return res;
}

template <class T, usize I>
inline constexpr auto camel_field_name_storage = make_camel_case<camel_case_len(reflect::field_name<T, I>())>(reflect::field_name<T, I>());

// JsonMeta<T> policy extractors with defaults.
template <class T>
consteval JsonCase meta_rename() noexcept {
    if constexpr (requires { JsonMeta<T>::rename; }) {
        return JsonMeta<T>::rename;
    } else {
        return JsonCase::AsIs;
    }
}

template <class T>
consteval JsonMissingPolicy meta_missing() noexcept {
    if constexpr (requires { JsonMeta<T>::missing; }) {
        return JsonMeta<T>::missing;
    } else {
        return JsonMissingPolicy::Error;
    }
}

template <class T>
consteval JsonUnknownPolicy meta_unknown() noexcept {
    if constexpr (requires { JsonMeta<T>::unknown; }) {
        return JsonMeta<T>::unknown;
    } else {
        return JsonUnknownPolicy::Error;
    }
}

template <class T>
consteval JsonDuplicatePolicy meta_duplicate() noexcept {
    if constexpr (requires { JsonMeta<T>::duplicate; }) {
        return JsonMeta<T>::duplicate;
    } else {
        return JsonDuplicatePolicy::Error;
    }
}

template <class T>
consteval JsonFieldOrder meta_order() noexcept {
    if constexpr (requires { JsonMeta<T>::order; }) {
        return JsonMeta<T>::order;
    } else {
        return JsonFieldOrder::Declared;
    }
}

template <class T>
consteval bool meta_emit_null_optionals() noexcept {
    if constexpr (requires { JsonMeta<T>::emit_null_optionals; }) {
        return static_cast<bool>(JsonMeta<T>::emit_null_optionals);
    } else {
        return false;
    }
}

template <class T>
consteval JsonNullPolicy meta_null_policy() noexcept {
    if constexpr (requires { JsonMeta<T>::null_policy; }) {
        return JsonMeta<T>::null_policy;
    } else {
        return JsonNullPolicy::AsEmpty;
    }
}

template <class T>
consteval Span<const StrView> meta_ignored_keys() noexcept {
    if constexpr (requires { JsonMeta<T>::ignore; }) {
        if constexpr (requires {
                          JsonMeta<T>::ignore.data();
                          JsonMeta<T>::ignore.size();
                      }) {
            return Span<const StrView>(JsonMeta<T>::ignore.data(), JsonMeta<T>::ignore.size());
        } else {
            return Span<const StrView>(JsonMeta<T>::ignore);
        }
    } else {
        return Span<const StrView>{};
    }
}

template <class T>
bool meta_validate_trampoline(const void *p, JsonDecodeError &err) {
    const bool ok = JsonMeta<T>::validate(*static_cast<const T *>(p), err);
    if (!ok && !err) {
        set_decode_error(err, JsonErrorCode::ConstraintViolated, 0, "validation failed");
    }
    return ok;
}

template <class T>
consteval bool (*meta_validate_fn() noexcept)(const void *, JsonDecodeError &) {
    if constexpr (requires(const T &v, JsonDecodeError &e) {
                      { JsonMeta<T>::validate(v, e) } -> SameAs<bool>;
                  }) {
        return &meta_validate_trampoline<T>;
    } else {
        return nullptr;
    }
}

// Modifier inspection helpers on Pack<Mods...>.
template <class Tag, class... Mods>
consteval bool pack_has_mod(const Pack<Mods...> &) noexcept {
    return (SameAs<Mods, Tag> || ...);
}

template <class... Mods, usize... Is>
consteval bool pack_has_key_impl(const Pack<Mods...> &, IndexSeq<Is...>) noexcept {
    return (SameAs<Mods, JsonKeyMod> || ...);
}

template <class... Mods>
consteval bool pack_has_key(const Pack<Mods...> &p) noexcept {
    return pack_has_key_impl(p, MakeIndexSeq<sizeof...(Mods)>{});
}

template <class... Mods, usize... Is>
consteval StrView pack_get_key_impl(const Pack<Mods...> &p, IndexSeq<Is...>) noexcept {
    StrView result{};
    (([&]() {
         if constexpr (SameAs<remove_cvref_t<decltype(p.template get<Is>())>, JsonKeyMod>) {
             result = p.template get<Is>().key;
         }
     })(),
     ...);
    return result;
}

template <class... Mods>
consteval StrView pack_get_key(const Pack<Mods...> &p) noexcept {
    return pack_get_key_impl(p, MakeIndexSeq<sizeof...(Mods)>{});
}

template <class... Mods>
consteval bool pack_has_any_constraint(const Pack<Mods...> &) noexcept {
    return ((is_json_range_mod<Mods>::value || SameAs<Mods, JsonMaxCharsMod> || SameAs<Mods, JsonNonEmptyTag> ||
             is_json_check_mod<Mods>::value) ||
            ...);
}

consteval bool is_simple_json_key(StrView s) noexcept {
    for (usize i = 0; i < s.size(); ++i) {
        const u8 c = static_cast<u8>(s[i]);
        if (c < 0x20u || c >= 0x7Fu || c == '"' || c == '\\' || c == '/') return false;
    }
    return true;
}

template <usize NameLen>
consteval FixedStr<NameLen + 4> make_wire_key_fixed(StrView name) noexcept {
    FixedStr<NameLen + 4> res{};
    res.data[0] = ',';
    res.data[1] = '"';
    for (usize i = 0; i < NameLen; ++i) {
        res.data[2 + i] = name[i];
    }
    res.data[2 + NameLen] = '"';
    res.data[3 + NameLen] = ':';
    res.data[4 + NameLen] = '\0';
    return res;
}

// Forward declarations of core value codecs.
template <class T>
bool decode_value_text(JsonReader &r, T &out, JsonDecodeError &err);

template <class T>
bool decode_value_dom(JsonRef ref, T &out, JsonDecodeError &err);

template <class T>
void encode_value(JsonWriter &w, const T &val);

template <class T>
Json encode_value_dom(const T &val);

// Range comparison helper without sign-compare warnings.
template <class Val, class Lo, class Hi>
[[nodiscard]] bool value_in_range(const Val &val, const Lo &lo, const Hi &hi) noexcept {
    if constexpr (FloatingPoint<Val>) {
        return val >= static_cast<Val>(lo) && val <= static_cast<Val>(hi);
    } else if constexpr (SignedIntegral<Val>) {
        const i64 v = static_cast<i64>(val);
        bool lo_ok = true;
        if constexpr (SignedIntegral<Lo>) {
            lo_ok = v >= static_cast<i64>(lo);
        } else if constexpr (UnsignedIntegral<Lo>) {
            lo_ok = (v >= 0) && (static_cast<u64>(v) >= static_cast<u64>(lo));
        } else {
            lo_ok = static_cast<f64>(v) >= static_cast<f64>(lo);
        }
        bool hi_ok = true;
        if constexpr (SignedIntegral<Hi>) {
            hi_ok = v <= static_cast<i64>(hi);
        } else if constexpr (UnsignedIntegral<Hi>) {
            hi_ok = (v < 0) || (static_cast<u64>(v) <= static_cast<u64>(hi));
        } else {
            hi_ok = static_cast<f64>(v) <= static_cast<f64>(hi);
        }
        return lo_ok && hi_ok;
    } else {
        const u64 v = static_cast<u64>(val);
        bool lo_ok = true;
        if constexpr (SignedIntegral<Lo>) {
            lo_ok = (lo < 0) || (v >= static_cast<u64>(lo));
        } else if constexpr (UnsignedIntegral<Lo>) {
            lo_ok = v >= static_cast<u64>(lo);
        } else {
            lo_ok = static_cast<f64>(v) >= static_cast<f64>(lo);
        }
        bool hi_ok = true;
        if constexpr (SignedIntegral<Hi>) {
            hi_ok = (hi >= 0) && (v <= static_cast<u64>(hi));
        } else if constexpr (UnsignedIntegral<Hi>) {
            hi_ok = v <= static_cast<u64>(hi);
        } else {
            hi_ok = static_cast<f64>(v) <= static_cast<f64>(hi);
        }
        return lo_ok && hi_ok;
    }
}

template <class Field, class Mod>
bool apply_single_constraint(const Field &val, const Mod &mod, usize val_offset, JsonDecodeError &err) {
    using M = remove_cvref_t<Mod>;
    if constexpr (is_json_range_mod<M>::value) {
        if constexpr (OptionalLike<Field>) {
            if (!val.has_value()) return true;
            return apply_single_constraint(*val, mod, val_offset, err);
        } else if constexpr (is_json_nullable_v<Field>) {
            if (!val.has_value()) return true;
            return apply_single_constraint(val.value(), mod, val_offset, err);
        } else {
            static_assert(JsonInteger<Field> || FloatingPoint<Field>, "json_range requires a numeric field");
            if (!value_in_range(val, mod.lo, mod.hi)) {
                const String msg = loia::format("expected {}..{}", mod.lo, mod.hi);
                set_decode_error(err, JsonErrorCode::ConstraintViolated, val_offset, msg.view());
                return false;
            }
            return true;
        }
    } else if constexpr (SameAs<M, JsonMaxCharsMod>) {
        if constexpr (OptionalLike<Field>) {
            if (!val.has_value()) return true;
            return apply_single_constraint(*val, mod, val_offset, err);
        } else if constexpr (is_json_nullable_v<Field>) {
            if (!val.has_value()) return true;
            return apply_single_constraint(val.value(), mod, val_offset, err);
        } else {
            static_assert(StringLike<Field>, "json_max_chars requires a string field");
            const Optional<usize> cp = count_utf8_codepoints(as_str_view(val));
            if (!cp.has_value()) {
                set_decode_error(err, JsonErrorCode::InvalidUtf8, val_offset, "invalid UTF-8 string");
                return false;
            }
            if (*cp > mod.max_chars) {
                const String msg = loia::format("expected at most {} Unicode characters", mod.max_chars);
                set_decode_error(err, JsonErrorCode::ConstraintViolated, val_offset, msg.view());
                return false;
            }
            return true;
        }
    } else if constexpr (SameAs<M, JsonNonEmptyTag>) {
        if constexpr (OptionalLike<Field>) {
            if (!val.has_value()) return true;
            return apply_single_constraint(*val, mod, val_offset, err);
        } else if constexpr (is_json_nullable_v<Field>) {
            if (!val.has_value()) return true;
            return apply_single_constraint(val.value(), mod, val_offset, err);
        } else if constexpr (StringLike<Field>) {
            if (as_str_view(val).empty()) {
                set_decode_error(err, JsonErrorCode::ConstraintViolated, val_offset, "string must not be empty");
                return false;
            }
            return true;
        } else {
            static_assert(DynamicSequenceLike<Field> || is_json_kv_map_v<Field> || is_loia_array_v<Field>,
                          "json_non_empty requires a string or sequence field");
            if (val.size() == 0) {
                set_decode_error(err, JsonErrorCode::ConstraintViolated, val_offset, "sequence must not be empty");
                return false;
            }
            return true;
        }
    } else if constexpr (is_json_check_mod<M>::value) {
        if constexpr (is_invocable_v<const decltype(mod.fn) &, const Field &>) {
            using R = invoke_result_t<const decltype(mod.fn) &, const Field &>;
            if constexpr (SameAs<remove_cvref_t<R>, bool>) {
                if (!mod.fn(val)) {
                    set_decode_error(err, JsonErrorCode::ConstraintViolated, val_offset, "field check failed");
                    return false;
                }
                return true;
            } else {
                static_assert(ConvertibleTo<R, StrView>, "json_check predicate must return bool or StrView-convertible type");
                // Keep temporary return value (e.g. loia::String) alive while copying into err.detail.
                const auto res = mod.fn(val);
                const StrView msg(res);
                if (!msg.empty()) {
                    set_decode_error(err, JsonErrorCode::ConstraintViolated, val_offset, msg);
                    return false;
                }
                return true;
            }
        } else if constexpr (OptionalLike<Field>) {
            if (!val.has_value()) return true;
            return apply_single_constraint(*val, mod, val_offset, err);
        } else if constexpr (is_json_nullable_v<Field>) {
            if (!val.has_value()) return true;
            return apply_single_constraint(val.value(), mod, val_offset, err);
        } else {
            static_assert(always_false_v<Field>, "json_check callable is not invocable with field type");
            return false;
        }
    } else {
        return true;
    }
}

template <class Field, class... Mods, usize... Is>
bool apply_constraints_impl(const Field &val, const Pack<Mods...> &mods, usize val_offset, JsonDecodeError &err, IndexSeq<Is...>) {
    return (apply_single_constraint(val, mods.template get<Is>(), val_offset, err) && ...);
}

template <class Field, class... Mods>
bool apply_constraints(const Field &val, const Pack<Mods...> &mods, usize val_offset, JsonDecodeError &err) {
    if constexpr (sizeof...(Mods) == 0) {
        return true;
    } else {
        return apply_constraints_impl(val, mods, val_offset, err, MakeIndexSeq<sizeof...(Mods)>{});
    }
}

// KV-map sequence codec (used by JsonKvMap<V> and json_kv_map field modifier, including Optional/JsonNullable wrappers).
// Linear scan below 16 entries; upgrades to an open-addressed hash index for O(N) duplicate detection on large maps.
inline usize mix_kv_hash(u64 h) noexcept {
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33;
    return static_cast<usize>(h);
}

template <KvMapSequenceLike Seq>
struct KvMapLookup {
    static constexpr bool kIndexable = requires(Seq &s, usize i) { s[i]; };
    static constexpr usize kHashThreshold = 16;
    Vec<usize> buckets{}; // 1-based index into seq; 0 = empty

    void rehash_to(const Seq &seq, usize new_cap) {
        Vec<usize> next;
        next.resize(new_cap, 0);
        const usize mask = new_cap - 1;
        for (usize i = 0; i < seq.size(); ++i) {
            usize slot = mix_kv_hash(as_str_view(seq[i].first).hash()) & mask;
            while (next[slot] != 0) slot = (slot + 1) & mask;
            next[slot] = i + 1;
        }
        buckets = loia::move(next);
    }

    typename Seq::value_type *find(Seq &seq, StrView key) const noexcept {
        if constexpr (kIndexable) {
            if (buckets.empty()) {
                for (usize i = 0; i < seq.size(); ++i) {
                    if (as_str_view(seq[i].first) == key) return loia::addressof(seq[i]);
                }
                return nullptr;
            }
            const usize mask = buckets.size() - 1;
            usize slot = mix_kv_hash(key.hash()) & mask;
            while (buckets[slot] != 0) {
                const usize idx = buckets[slot] - 1;
                if (as_str_view(seq[idx].first) == key) return loia::addressof(seq[idx]);
                slot = (slot + 1) & mask;
            }
            return nullptr;
        } else {
            for (auto &entry : seq) {
                if (as_str_view(entry.first) == key) return loia::addressof(entry);
            }
            return nullptr;
        }
    }

    void record_last(const Seq &seq, StrView key) {
        if constexpr (kIndexable) {
            const usize n = seq.size();
            if (buckets.empty()) {
                if (n >= kHashThreshold) {
                    usize cap = 64;
                    while (cap * 7 < n * 10) cap <<= 1;
                    rehash_to(seq, cap);
                }
                return;
            }
            if (n * 10 >= buckets.size() * 7) {
                rehash_to(seq, buckets.size() << 1);
                return;
            }
            const usize mask = buckets.size() - 1;
            usize slot = mix_kv_hash(key.hash()) & mask;
            while (buckets[slot] != 0) slot = (slot + 1) & mask;
            buckets[slot] = n;
        }
    }
};

template <KvMapSequenceLike Seq>
bool decode_kv_map_text(JsonReader &r, Seq &seq, bool allow_duplicate, JsonDecodeError &err) {
    using PairT = typename Seq::value_type;
    using KeyT = remove_cvref_t<decltype(declval<PairT &>().first)>;
    using ValT = remove_cvref_t<decltype(declval<PairT &>().second)>;

    seq.clear();
    if (!r.begin_object()) {
        copy_reader_error(r, err);
        return false;
    }
    String key;
    bool first = true;
    usize key_start = 0;
    KvMapLookup<Seq> lookup;
    while (r.next_object_key_with_offset(first, key, key_start)) {
        PairT *existing = lookup.find(seq, key.view());
        if (existing && !allow_duplicate) {
            set_decode_error(err, JsonErrorCode::DuplicateKey, key_start, "duplicate key");
            err.prepend_field(key.view());
            return false;
        }
        ValT val{};
        if (!decode_value_text(r, val, err)) {
            copy_reader_error(r, err);
            err.prepend_field(key.view());
            return false;
        }
        if (existing) {
            existing->second = loia::move(val);
        } else {
            KeyT k{};
            assign_string_like(k, key.view());
            seq.push_back(PairT{loia::move(k), loia::move(val)});
            lookup.record_last(seq, key.view());
        }
    }
    if (r.has_error()) {
        copy_reader_error(r, err);
        return false;
    }
    return true;
}

template <KvMapSequenceLike Seq>
bool decode_kv_map_dom(JsonRef ref, Seq &seq, bool allow_duplicate, JsonDecodeError &err) {
    using PairT = typename Seq::value_type;
    using KeyT = remove_cvref_t<decltype(declval<PairT &>().first)>;
    using ValT = remove_cvref_t<decltype(declval<PairT &>().second)>;

    if (!ref.is_object()) {
        set_decode_error(err, JsonErrorCode::ExpectedObject, 0, "expected JSON object");
        return false;
    }
    seq.clear();
    KvMapLookup<Seq> lookup;
    for (const auto &[k, v] : ref.members()) {
        PairT *existing = lookup.find(seq, k.view());
        if (existing && !allow_duplicate) {
            set_decode_error(err, JsonErrorCode::DuplicateKey, 0, "duplicate key");
            err.prepend_field(k.view());
            return false;
        }
        ValT val{};
        if (!decode_value_dom(JsonRef(v), val, err)) {
            err.prepend_field(k.view());
            return false;
        }
        if (existing) {
            existing->second = loia::move(val);
        } else {
            KeyT key{};
            assign_string_like(key, k.view());
            seq.push_back(PairT{loia::move(key), loia::move(val)});
            lookup.record_last(seq, k.view());
        }
    }
    return true;
}

template <KvMapSequenceLike Seq>
void encode_kv_map(JsonWriter &w, const Seq &seq) {
    w.begin_object();
    for (const auto &entry : seq) {
        w.key(as_str_view(entry.first));
        encode_value(w, entry.second);
    }
    w.end_object();
}

template <KvMapSequenceLike Seq>
Json encode_kv_map_dom(const Seq &seq) {
    JsonObject obj;
    obj.reserve(static_cast<usize>(seq.size()));
    for (const auto &entry : seq) {
        obj.push_back(String(as_str_view(entry.first)), encode_value_dom(entry.second));
    }
    return Json(loia::move(obj));
}

template <class Field>
bool decode_kv_map_field_text(JsonReader &r, Field &out, bool allow_duplicate, JsonDecodeError &err,
                              [[maybe_unused]] bool reject_null = false) {
    if constexpr (OptionalLike<Field>) {
        using Inner = typename Field::value_type;
        static_assert(KvMapSequenceLike<Inner>, "json_kv_map requires a sequence of string-keyed pairs");
        r.skip_ws();
        if (r.peek() == JsonToken::Null) {
            if (reject_null) {
                set_decode_error(err, JsonErrorCode::ExpectedObject, r.offset(), "expected JSON object");
                return false;
            }
            if (!r.read_null()) {
                copy_reader_error(r, err);
                return false;
            }
            out.reset();
            return true;
        }
        Inner inner{};
        if (!decode_kv_map_text(r, inner, allow_duplicate, err)) return false;
        out.emplace(loia::move(inner));
        return true;
    } else if constexpr (is_json_nullable_v<Field>) {
        using Inner = typename Field::value_type;
        static_assert(KvMapSequenceLike<Inner>, "json_kv_map requires a sequence of string-keyed pairs");
        r.skip_ws();
        if (r.peek() == JsonToken::Null) {
            if (!r.read_null()) {
                copy_reader_error(r, err);
                return false;
            }
            out.set_null();
            return true;
        }
        Inner inner{};
        if (!decode_kv_map_text(r, inner, allow_duplicate, err)) return false;
        out.emplace(loia::move(inner));
        return true;
    } else {
        static_assert(KvMapSequenceLike<Field>, "json_kv_map requires a sequence of string-keyed pairs");
        return decode_kv_map_text(r, out, allow_duplicate, err);
    }
}

template <class Field>
bool decode_kv_map_field_dom(JsonRef ref, Field &out, bool allow_duplicate, JsonDecodeError &err,
                             [[maybe_unused]] bool reject_null = false) {
    if constexpr (OptionalLike<Field>) {
        using Inner = typename Field::value_type;
        static_assert(KvMapSequenceLike<Inner>, "json_kv_map requires a sequence of string-keyed pairs");
        if (ref.is_missing()) {
            out.reset();
            return true;
        }
        if (ref.is_null()) {
            if (reject_null) {
                set_decode_error(err, JsonErrorCode::ExpectedObject, 0, "expected JSON object");
                return false;
            }
            out.reset();
            return true;
        }
        Inner inner{};
        if (!decode_kv_map_dom(ref, inner, allow_duplicate, err)) return false;
        out.emplace(loia::move(inner));
        return true;
    } else if constexpr (is_json_nullable_v<Field>) {
        using Inner = typename Field::value_type;
        static_assert(KvMapSequenceLike<Inner>, "json_kv_map requires a sequence of string-keyed pairs");
        if (ref.is_missing()) {
            out.reset();
            return true;
        }
        if (ref.is_null()) {
            out.set_null();
            return true;
        }
        Inner inner{};
        if (!decode_kv_map_dom(ref, inner, allow_duplicate, err)) return false;
        out.emplace(loia::move(inner));
        return true;
    } else {
        static_assert(KvMapSequenceLike<Field>, "json_kv_map requires a sequence of string-keyed pairs");
        return decode_kv_map_dom(ref, out, allow_duplicate, err);
    }
}

template <class Field>
void encode_kv_map_field(JsonWriter &w, const Field &val) {
    if constexpr (OptionalLike<Field>) {
        using Inner = typename Field::value_type;
        static_assert(KvMapSequenceLike<Inner>, "json_kv_map requires a sequence of string-keyed pairs");
        if (val.has_value()) {
            encode_kv_map(w, *val);
        } else {
            w.write_null();
        }
    } else if constexpr (is_json_nullable_v<Field>) {
        using Inner = typename Field::value_type;
        static_assert(KvMapSequenceLike<Inner>, "json_kv_map requires a sequence of string-keyed pairs");
        if (val.has_value()) {
            encode_kv_map(w, val.value());
        } else {
            w.write_null();
        }
    } else {
        static_assert(KvMapSequenceLike<Field>, "json_kv_map requires a sequence of string-keyed pairs");
        encode_kv_map(w, val);
    }
}

// Matching JsonMeta<T>::fields entries against reflected aggregate field indices.
template <class T, usize ReflectedIdx, usize... Ks>
consteval usize find_meta_field_for_reflected_impl(IndexSeq<Ks...>) noexcept {
    constexpr usize count = sizeof...(Ks);
    constexpr usize matches =
        ((reflect::field_index_of<T>(JsonMeta<T>::fields.template get<Ks>().member) == ReflectedIdx ? usize{1} : usize{0}) + ... +
         usize{0});
    static_assert(matches <= 1, "loia::JsonMeta<T>::fields specifies duplicate modifiers for the same member");
    usize found = count;
    (([&]() {
         constexpr auto mp = JsonMeta<T>::fields.template get<Ks>().member;
         constexpr usize idx = reflect::field_index_of<T>(mp);
         static_assert(idx < reflect::field_count<T>, "loia::JsonMeta<T>::fields contains a member pointer not in T");
         if (idx == ReflectedIdx) {
             found = Ks;
         }
     })(),
     ...);
    return found;
}

template <class T, usize ReflectedIdx>
consteval usize find_meta_field_for_reflected() noexcept {
    if constexpr (HasMetaFields<T>) {
        return find_meta_field_for_reflected_impl<T, ReflectedIdx>(MakeIndexSeq<decltype(JsonMeta<T>::fields)::size>{});
    } else {
        return 0;
    }
}

template <class T, usize ReflectedIdx>
consteval bool has_meta_field_for_reflected() noexcept {
    if constexpr (HasMetaFields<T>) {
        return find_meta_field_for_reflected<T, ReflectedIdx>() < decltype(JsonMeta<T>::fields)::size;
    } else {
        return false;
    }
}

template <class T, usize ReflectedIdx>
consteval decltype(auto) reflected_field_mods() noexcept {
    if constexpr (has_meta_field_for_reflected<T, ReflectedIdx>()) {
        constexpr usize K = find_meta_field_for_reflected<T, ReflectedIdx>();
        return (JsonMeta<T>::fields.template get<K>().mods);
    } else {
        return (empty_pack);
    }
}

template <class T, usize ReflectedIdx>
consteval StrView reflected_field_wire_name() noexcept {
    constexpr const auto &mods = reflected_field_mods<T, ReflectedIdx>();
    if constexpr (pack_has_key(mods)) {
        return pack_get_key(mods);
    } else if constexpr (meta_rename<T>() == JsonCase::Camel) {
        return camel_field_name_storage<T, ReflectedIdx>.view();
    } else {
        return reflect::field_name<T, ReflectedIdx>();
    }
}

template <class T, usize ExplicitIdx>
consteval decltype(auto) explicit_field_mods() noexcept {
    return (JsonMeta<T>::fields.template get<ExplicitIdx>().mods);
}

template <class T, usize ExplicitIdx>
consteval StrView explicit_field_wire_name() noexcept {
    constexpr const auto &mods = explicit_field_mods<T, ExplicitIdx>();
    if constexpr (pack_has_mod<JsonSkipTag>(mods)) {
        return StrView{};
    } else {
        static_assert(pack_has_key(mods), "loia::JsonMeta<T>::fields entries for non-reflected types must specify loia::json_key(\"...\")");
        return pack_get_key(mods);
    }
}

template <class T, class FieldType, class ModsPack>
consteval u16 compute_field_flags(const ModsPack &mods) noexcept {
    using F = remove_cvref_t<FieldType>;
    if constexpr (pack_has_mod<JsonSkipTag>(mods)) {
        return kFieldSkip;
    } else if constexpr (is_json_nullable_v<F>) {
        return kFieldNullable;
    } else if constexpr (OptionalLike<F>) {
        u16 flags = kFieldOptional;
        if constexpr (pack_has_mod<JsonEmitNullTag>(mods) || meta_emit_null_optionals<T>()) {
            flags |= kFieldEmitNull;
        }
        if constexpr (pack_has_mod<JsonRejectNullTag>(mods) || meta_null_policy<T>() == JsonNullPolicy::Reject) {
            flags |= kFieldRejectNull;
        }
        return flags;
    } else {
        if constexpr (pack_has_mod<JsonDefaultTag>(mods) || meta_missing<T>() == JsonMissingPolicy::Keep) {
            return kFieldDefaultable;
        } else {
            return kFieldRequired;
        }
    }
}

// Per-field accessors (reflected vs explicit) sharing a single codec body.
template <class T, usize FieldIdx, bool Reflected>
constexpr decltype(auto) struct_field_ref(T &obj) noexcept {
    if constexpr (Reflected) {
        return reflect::get_field<FieldIdx>(obj);
    } else {
        return (obj.*(JsonMeta<T>::fields.template get<FieldIdx>().member));
    }
}

template <class T, usize FieldIdx, bool Reflected>
constexpr decltype(auto) struct_field_ref(const T &obj) noexcept {
    if constexpr (Reflected) {
        return reflect::get_field<FieldIdx>(obj);
    } else {
        return (obj.*(JsonMeta<T>::fields.template get<FieldIdx>().member));
    }
}

template <class T, usize FieldIdx, bool Reflected>
consteval decltype(auto) struct_field_mods() noexcept {
    if constexpr (Reflected) {
        return reflected_field_mods<T, FieldIdx>();
    } else {
        return explicit_field_mods<T, FieldIdx>();
    }
}

template <class T, usize FieldIdx, bool Reflected>
consteval StrView struct_field_wire_name() noexcept {
    if constexpr (Reflected) {
        return reflected_field_wire_name<T, FieldIdx>();
    } else {
        return explicit_field_wire_name<T, FieldIdx>();
    }
}

template <class Inner>
void set_reject_null_error(JsonDecodeError &err, usize offset) {
    using U = remove_cvref_t<Inner>;
    if constexpr (HasJsonCodec<U>) {
        if constexpr (requires { JsonCodec<U>::json_kind_mask; }) {
            constexpr JsonKindMask mask = static_cast<JsonKindMask>(JsonCodec<U>::json_kind_mask);
            if constexpr ((mask & JsonKindMask::Null) != JsonKindMask::None) {
                set_decode_error(err, JsonErrorCode::ConstraintViolated, offset, "unexpected null");
            } else if constexpr (mask == JsonKindMask::Bool) {
                set_decode_error(err, JsonErrorCode::ExpectedBool, offset, "expected boolean");
            } else if constexpr (mask == JsonKindMask::Number) {
                set_decode_error(err, JsonErrorCode::ExpectedNumber, offset, "expected number");
            } else if constexpr (mask == JsonKindMask::String) {
                set_decode_error(err, JsonErrorCode::ExpectedString, offset, "expected string");
            } else if constexpr (mask == JsonKindMask::Array) {
                set_decode_error(err, JsonErrorCode::ExpectedArray, offset, "expected array");
            } else if constexpr (mask == JsonKindMask::Object) {
                set_decode_error(err, JsonErrorCode::ExpectedObject, offset, "expected JSON object");
            } else {
                set_decode_error(err, JsonErrorCode::ConstraintViolated, offset, "unexpected null");
            }
        } else {
            set_decode_error(err, JsonErrorCode::ConstraintViolated, offset, "unexpected null");
        }
    } else if constexpr (SameAs<U, bool>) {
        set_decode_error(err, JsonErrorCode::ExpectedBool, offset, "expected boolean");
    } else if constexpr (JsonInteger<U>) {
        set_decode_error(err, JsonErrorCode::ExpectedInt, offset, "expected integer");
    } else if constexpr (FloatingPoint<U>) {
        set_decode_error(err, JsonErrorCode::ExpectedNumber, offset, "expected number");
    } else if constexpr (StringLike<U>) {
        set_decode_error(err, JsonErrorCode::ExpectedString, offset, "expected string");
    } else if constexpr (is_loia_array_v<U> || DynamicSequenceLike<U>) {
        set_decode_error(err, JsonErrorCode::ExpectedArray, offset, "expected array");
    } else if constexpr (is_json_kv_map_v<U> || JsonStructLike<U>) {
        set_decode_error(err, JsonErrorCode::ExpectedObject, offset, "expected JSON object");
    } else if constexpr (HasJsonEnum<U>) {
        using KeyT = remove_cvref_t<decltype(JsonEnum<U>::table[0].first)>;
        if constexpr (ConvertibleTo<KeyT, StrView>) {
            set_decode_error(err, JsonErrorCode::ExpectedString, offset, "expected string");
        } else {
            set_decode_error(err, JsonErrorCode::ExpectedInt, offset, "expected integer");
        }
    } else if constexpr (VariantLike<U> && HasMetaTag<U>) {
        set_decode_error(err, JsonErrorCode::ExpectedObject, offset, "expected JSON object");
    } else {
        set_decode_error(err, JsonErrorCode::ConstraintViolated, offset, "unexpected null");
    }
}

template <OptionalLike Opt>
bool decode_optional_non_null_text(JsonReader &r, Opt &out, JsonDecodeError &err) {
    using Inner = typename Opt::value_type;
    r.skip_ws();
    if (r.peek() == JsonToken::Null) {
        set_reject_null_error<Inner>(err, r.offset());
        return false;
    }
    if constexpr (requires {
                      { out.emplace() } -> ConvertibleTo<Inner &>;
                  }) {
        auto &inner = out.emplace();
        if (!decode_value_text(r, inner, err)) {
            out.reset();
            return false;
        }
        return true;
    } else {
        Inner inner{};
        if (!decode_value_text(r, inner, err)) return false;
        out.emplace(loia::move(inner));
        return true;
    }
}

template <OptionalLike Opt>
bool decode_optional_non_null_dom(JsonRef ref, Opt &out, JsonDecodeError &err) {
    using Inner = typename Opt::value_type;
    if (ref.is_missing()) {
        out.reset();
        return true;
    }
    if (ref.is_null()) {
        set_reject_null_error<Inner>(err, 0);
        return false;
    }
    Inner inner{};
    if (!decode_value_dom(ref, inner, err)) return false;
    out.emplace(loia::move(inner));
    return true;
}

template <class T, usize FieldIdx, bool Reflected>
bool struct_field_read_text(JsonReader &r, void *obj_ptr, JsonDecodeError &err) {
    T &obj = *static_cast<T *>(obj_ptr);
    auto &field = struct_field_ref<T, FieldIdx, Reflected>(obj);
    using FieldT = remove_cvref_t<decltype(field)>;
    constexpr const auto &mods = struct_field_mods<T, FieldIdx, Reflected>();
    constexpr bool allow_dup = (meta_duplicate<T>() == JsonDuplicatePolicy::LastWins);
    constexpr bool has_constraints = pack_has_any_constraint(mods);
    constexpr bool is_kv_mod = pack_has_mod<JsonKvMapTag>(mods);
    constexpr bool reject_null =
        OptionalLike<FieldT> && (pack_has_mod<JsonRejectNullTag>(mods) || meta_null_policy<T>() == JsonNullPolicy::Reject);

    // Unconstrained built-in fields whose decoder fully overwrites/clears the destination can decode directly in place.
    constexpr bool can_decode_in_place =
        !has_constraints && !is_kv_mod && !is_json_kv_map_v<FieldT> && !HasJsonCodec<FieldT> &&
        (SameAs<FieldT, bool> || JsonInteger<FieldT> || FloatingPoint<FieldT> || SameAs<FieldT, String> || StdStringLike<FieldT> ||
         OptionalLike<FieldT> || is_json_nullable_v<FieldT> || DynamicSequenceLike<FieldT> || Enum<FieldT>);

    if constexpr (can_decode_in_place) {
        bool ok = false;
        if constexpr (reject_null) {
            ok = decode_optional_non_null_text(r, field, err);
        } else {
            ok = decode_value_text(r, field, err);
        }
        if (!ok) {
            copy_reader_error(r, err);
            return false;
        }
        return true;
    } else {
        usize val_start = 0;
        if constexpr (has_constraints) {
            r.skip_ws();
            val_start = r.offset();
        }
        FieldT tmp{};
        bool ok = false;
        if constexpr (is_kv_mod) {
            ok = decode_kv_map_field_text(r, tmp, allow_dup, err, reject_null);
        } else if constexpr (is_json_kv_map_v<FieldT>) {
            ok = decode_kv_map_text(r, tmp.entries, allow_dup, err);
        } else if constexpr (reject_null) {
            ok = decode_optional_non_null_text(r, tmp, err);
        } else {
            ok = decode_value_text(r, tmp, err);
        }
        if (!ok) {
            copy_reader_error(r, err);
            return false;
        }
        if constexpr (has_constraints) {
            if (!apply_constraints(tmp, mods, val_start, err)) return false;
        }
        field = loia::move(tmp);
        return true;
    }
}

template <class T, usize FieldIdx, bool Reflected>
bool struct_field_read_dom(JsonRef ref, void *obj_ptr, JsonDecodeError &err) {
    T &obj = *static_cast<T *>(obj_ptr);
    auto &field = struct_field_ref<T, FieldIdx, Reflected>(obj);
    using FieldT = remove_cvref_t<decltype(field)>;
    constexpr const auto &mods = struct_field_mods<T, FieldIdx, Reflected>();
    constexpr bool allow_dup = (meta_duplicate<T>() == JsonDuplicatePolicy::LastWins);
    constexpr bool reject_null =
        OptionalLike<FieldT> && (pack_has_mod<JsonRejectNullTag>(mods) || meta_null_policy<T>() == JsonNullPolicy::Reject);

    FieldT tmp{};
    bool ok = false;
    if constexpr (pack_has_mod<JsonKvMapTag>(mods)) {
        ok = decode_kv_map_field_dom(ref, tmp, allow_dup, err, reject_null);
    } else if constexpr (is_json_kv_map_v<FieldT>) {
        ok = decode_kv_map_dom(ref, tmp.entries, allow_dup, err);
    } else if constexpr (reject_null) {
        ok = decode_optional_non_null_dom(ref, tmp, err);
    } else {
        ok = decode_value_dom(ref, tmp, err);
    }
    if (!ok) return false;
    if (!apply_constraints(tmp, mods, 0, err)) return false;
    field = loia::move(tmp);
    return true;
}

template <class T, usize FieldIdx, bool Reflected>
void struct_field_write(JsonWriter &w, const void *obj_ptr) {
    const T &obj = *static_cast<const T *>(obj_ptr);
    const auto &field = struct_field_ref<T, FieldIdx, Reflected>(obj);
    constexpr const auto &mods = struct_field_mods<T, FieldIdx, Reflected>();

    if constexpr (pack_has_mod<JsonKvMapTag>(mods)) {
        encode_kv_map_field(w, field);
    } else {
        encode_value(w, field);
    }
}

template <class T, usize FieldIdx, bool Reflected>
bool struct_field_is_present(const void *obj_ptr) {
    const T &obj = *static_cast<const T *>(obj_ptr);
    const auto &field = struct_field_ref<T, FieldIdx, Reflected>(obj);
    using FieldT = remove_cvref_t<decltype(field)>;

    if constexpr (OptionalLike<FieldT>) {
        return field.has_value();
    } else if constexpr (is_json_nullable_v<FieldT>) {
        return !field.is_absent();
    } else {
        return true;
    }
}

template <class T, usize FieldIdx, bool Reflected>
inline constexpr auto field_wire_key_storage =
    make_wire_key_fixed<struct_field_wire_name<T, FieldIdx, Reflected>().size()>(struct_field_wire_name<T, FieldIdx, Reflected>());

template <class T>
inline constexpr auto const_tag_wire_key_storage =
    make_wire_key_fixed<StrView(JsonMeta<T>::const_tag.first).size()>(StrView(JsonMeta<T>::const_tag.first));

template <class V>
inline constexpr auto variant_tag_wire_key_storage = make_wire_key_fixed<JsonMeta<V>::tag.key.size()>(JsonMeta<V>::tag.key);

template <class U>
consteval bool type_has_mutable_member() noexcept;

template <class U, usize... Is>
consteval bool struct_has_mutable_member(IndexSeq<Is...>) noexcept {
    return ((!is_const_v<remove_reference_t<decltype(reflect::get_field<Is>(declval<const U &>()))>> ||
             type_has_mutable_member<remove_cvref_t<decltype(reflect::get_field<Is>(declval<const U &>()))>>()) ||
            ...);
}

template <class U>
consteval bool type_has_mutable_member() noexcept {
    using Raw = remove_cvref_t<U>;
    if constexpr (detail::is_optional_v<Raw>) {
        return type_has_mutable_member<typename Raw::value_type>();
    } else if constexpr (reflect::ConstexprExemplar<Raw>) {
        return struct_has_mutable_member<Raw>(MakeIndexSeq<reflect::field_count<Raw>>{});
    } else {
        return false;
    }
}

template <class U>
consteval bool constexpr_equal_default(const U &a, const U &b) noexcept;

template <class U, usize... Is>
consteval bool constexpr_struct_equal_default(const U &a, const U &b, IndexSeq<Is...>) noexcept {
    return (constexpr_equal_default(reflect::get_field<Is>(a), reflect::get_field<Is>(b)) && ...);
}

template <class U>
consteval bool constexpr_equal_default(const U &a, const U &b) noexcept {
    using Raw = remove_cvref_t<U>;
    if constexpr (SameAs<Raw, bool> || JsonInteger<Raw> || Enum<Raw>) {
        return a == b;
    } else if constexpr (FloatingPoint<Raw>) {
        if (a != b) return false;
        return (a == 0) ? (__builtin_signbit(a) == __builtin_signbit(b)) : true;
    } else if constexpr (SameAs<Raw, String>) {
        return a.view() == b.view();
    } else if constexpr (detail::is_optional_v<Raw>) {
        if (!a.has_value() && !b.has_value()) return true;
        if (a.has_value() != b.has_value()) return false;
        return constexpr_equal_default(*a, *b);
    } else if constexpr (is_loia_vec_v<Raw>) {
        return a.empty() && b.empty();
    } else if constexpr (reflect::ConstexprExemplar<Raw>) {
        return constexpr_struct_equal_default(a, b, MakeIndexSeq<reflect::field_count<Raw>>{});
    } else {
        return false;
    }
}

template <class T, usize FieldIdx>
consteval bool is_default_initialized_member() noexcept {
    using RefT = decltype(reflect::get_field<FieldIdx>(declval<const T &>()));
    using FieldT = remove_cvref_t<RefT>;
    if constexpr (reflect::ConstexprExemplar<T> && is_const_v<remove_reference_t<RefT>> && reflect::ConstexprExemplar<FieldT> &&
                  !type_has_mutable_member<FieldT>()) {
        return constexpr_equal_default(reflect::get_field<FieldIdx>(T{}), FieldT{});
    } else {
        return false;
    }
}

enum class StructDescMode : u8 { Encode, DecodeText, DecodeDom };

template <class T, StructDescMode Mode>
const JsonObjectDesc &struct_object_desc() noexcept;

template <class T, StructDescMode Mode>
const JsonObjectDesc *struct_object_desc_ptr() noexcept {
    return &struct_object_desc<T, Mode>();
}

template <class FieldT>
consteval JsonFieldKind classify_direct_field_kind() noexcept {
    using F = remove_cvref_t<FieldT>;
    if constexpr (HasJsonCodec<F>) {
        return JsonFieldKind::Custom;
    } else if constexpr (SameAs<F, bool>) {
        return JsonFieldKind::Bool;
    } else if constexpr (SameAs<F, i32>) {
        return JsonFieldKind::I32;
    } else if constexpr (SameAs<F, i64>) {
        return JsonFieldKind::I64;
    } else if constexpr (SameAs<F, u32>) {
        return JsonFieldKind::U32;
    } else if constexpr (SameAs<F, u64>) {
        return JsonFieldKind::U64;
    } else if constexpr (SameAs<F, f32>) {
        return JsonFieldKind::F32;
    } else if constexpr (SameAs<F, f64>) {
        return JsonFieldKind::F64;
    } else if constexpr (SameAs<F, String>) {
        return JsonFieldKind::LoiaString;
    } else if constexpr (SameAs<F, Optional<bool>>) {
        return JsonFieldKind::OptBool;
    } else if constexpr (SameAs<F, Optional<i32>>) {
        return JsonFieldKind::OptI32;
    } else if constexpr (SameAs<F, Optional<i64>>) {
        return JsonFieldKind::OptI64;
    } else if constexpr (SameAs<F, Optional<u32>>) {
        return JsonFieldKind::OptU32;
    } else if constexpr (SameAs<F, Optional<u64>>) {
        return JsonFieldKind::OptU64;
    } else if constexpr (SameAs<F, Optional<f32>>) {
        return JsonFieldKind::OptF32;
    } else if constexpr (SameAs<F, Optional<f64>>) {
        return JsonFieldKind::OptF64;
    } else if constexpr (SameAs<F, Optional<String>>) {
        return JsonFieldKind::OptLoiaString;
    } else if constexpr (SameAs<F, Vec<i32>>) {
        return JsonFieldKind::VecI32;
    } else if constexpr (SameAs<F, Vec<i64>>) {
        return JsonFieldKind::VecI64;
    } else if constexpr (SameAs<F, Vec<f64>>) {
        return JsonFieldKind::VecF64;
    } else if constexpr (SameAs<F, Vec<String>>) {
        return JsonFieldKind::VecLoiaString;
    } else if constexpr (JsonStructLike<F>) {
        return JsonFieldKind::NestedObject;
    } else if constexpr (detail::is_optional_v<F>) {
        using Inner = typename F::value_type;
        if constexpr (JsonStructLike<Inner>) {
            return JsonFieldKind::OptNestedObject;
        } else {
            return JsonFieldKind::Custom;
        }
    } else if constexpr (is_loia_vec_v<F>) {
        using Elem = typename F::value_type;
        if constexpr (JsonStructLike<Elem> && sizeof(Elem) <= 0xFFFFFFFFu) {
            return JsonFieldKind::VecNestedObject;
        } else {
            return JsonFieldKind::Custom;
        }
    } else {
        return JsonFieldKind::Custom;
    }
}

consteval bool is_direct_scalar_or_vec_kind(JsonFieldKind k) noexcept {
    return (k >= JsonFieldKind::Bool && k <= JsonFieldKind::OptLoiaString) ||
           (k >= JsonFieldKind::VecI32 && k <= JsonFieldKind::VecLoiaString);
}

template <class T, usize FieldIdx>
inline usize reflected_member_offset() noexcept {
    const auto *base_p = reinterpret_cast<const unsigned char *>(__builtin_addressof(reflect::detail::exemplar<T>));
    const auto *mem_p =
        reinterpret_cast<const unsigned char *>(__builtin_addressof(reflect::get_field<FieldIdx>(reflect::detail::exemplar<T>)));
    return static_cast<usize>(mem_p - base_p);
}

template <class Elem>
void *vec_nested_mutate(void *member, bool clear_only) {
    auto &vec = *static_cast<Vec<Elem> *>(member);
    if (clear_only) {
        vec.clear();
        return nullptr;
    }
    return &vec.emplace_back();
}

template <class Inner>
void *opt_nested_mutate(void *member, bool reset_only) {
    auto &opt = *static_cast<Optional<Inner> *>(member);
    if (reset_only) {
        opt.reset();
        return nullptr;
    }
    return &opt.emplace();
}

template <class T, usize FieldIdx, bool Reflected, StructDescMode Mode>
inline JsonFieldDesc make_one_field_desc() noexcept {
    using FieldT = remove_cvref_t<decltype(struct_field_ref<T, FieldIdx, Reflected>(declval<T &>()))>;
    constexpr const auto &mods = struct_field_mods<T, FieldIdx, Reflected>();
    constexpr u16 base_flags = compute_field_flags<T, FieldT>(mods);
    if constexpr ((base_flags & kFieldSkip) != 0) {
        return JsonFieldDesc{StrView{}, kFieldSkip};
    } else {
        constexpr StrView wire_name = struct_field_wire_name<T, FieldIdx, Reflected>();
        constexpr bool simple_key = is_simple_json_key(wire_name);
        constexpr u16 flags = simple_key ? static_cast<u16>(base_flags | kFieldSimpleKey) : base_flags;
        constexpr StrView wire_key = simple_key ? field_wire_key_storage<T, FieldIdx, Reflected>.view() : StrView{};
        constexpr bool allow_direct = Reflected && !pack_has_mod<JsonKvMapTag>(mods) && !pack_has_any_constraint(mods);
        constexpr JsonFieldKind raw_kind = allow_direct ? classify_direct_field_kind<FieldT>() : JsonFieldKind::Custom;

        usize off = 0;
        if constexpr (raw_kind != JsonFieldKind::Custom) {
            off = reflected_member_offset<T, FieldIdx>();
        }
        const bool off_ok = (off <= 0xFFFFFFFFu);

        JsonFieldDesc d{};
        d.name = wire_name;
        d.flags = flags;
        d.wire_key = wire_key;

        if constexpr (Mode != StructDescMode::Encode) {
            const auto set_reader = [](JsonFieldDesc &field) {
                if constexpr (Mode == StructDescMode::DecodeText) {
                    field.read_text = &struct_field_read_text<T, FieldIdx, Reflected>;
                } else {
                    field.read_dom = &struct_field_read_dom<T, FieldIdx, Reflected>;
                }
            };
            constexpr bool allow_dup = (meta_duplicate<T>() == JsonDuplicatePolicy::LastWins);
            if constexpr (is_direct_scalar_or_vec_kind(raw_kind)) {
                if (off_ok) {
                    d.kind = raw_kind;
                    d.offset = static_cast<u32>(off);
                    return d;
                }
            } else if constexpr (raw_kind == JsonFieldKind::NestedObject) {
                constexpr bool def_init = is_default_initialized_member<T, FieldIdx>();
                if (off_ok && def_init) {
                    d.kind = JsonFieldKind::NestedObject;
                    d.offset = static_cast<u32>(off);
                    d.sub.ptr = &struct_object_desc<FieldT, Mode>();
                    if constexpr (allow_dup) {
                        set_reader(d);
                    }
                    return d;
                }
            } else if constexpr (raw_kind == JsonFieldKind::OptNestedObject) {
                using Inner = typename FieldT::value_type;
                if (off_ok) {
                    d.kind = JsonFieldKind::OptNestedObject;
                    d.offset = static_cast<u32>(off);
                    d.sub.ptr = &struct_object_desc<Inner, Mode>();
                    d.mutate_fn = &opt_nested_mutate<Inner>;
                    return d;
                }
            } else if constexpr (raw_kind == JsonFieldKind::VecNestedObject) {
                using Elem = typename FieldT::value_type;
                if (off_ok) {
                    d.kind = JsonFieldKind::VecNestedObject;
                    d.offset = static_cast<u32>(off);
                    d.sub.fn = &struct_object_desc_ptr<Elem, Mode>;
                    d.mutate_fn = &vec_nested_mutate<Elem>;
                    return d;
                }
            }
            set_reader(d);
            return d;
        } else {
            if constexpr (is_direct_scalar_or_vec_kind(raw_kind)) {
                if (off_ok) {
                    d.kind = raw_kind;
                    d.offset = static_cast<u32>(off);
                    return d;
                }
            } else if constexpr (raw_kind == JsonFieldKind::NestedObject) {
                if (off_ok) {
                    d.kind = JsonFieldKind::NestedObject;
                    d.offset = static_cast<u32>(off);
                    d.sub.ptr = &struct_object_desc<FieldT, Mode>();
                    return d;
                }
            } else if constexpr (raw_kind == JsonFieldKind::OptNestedObject) {
                using Inner = typename FieldT::value_type;
                usize eng_off = 0;
                if (off_ok && RawLayout<FieldT>::engaged_offset(eng_off) && eng_off <= 0xFFFFFFFFu) {
                    d.kind = JsonFieldKind::OptNestedObject;
                    d.offset = static_cast<u32>(off);
                    d.aux = static_cast<u32>(eng_off);
                    d.sub.ptr = &struct_object_desc<Inner, Mode>();
                    return d;
                }
            } else if constexpr (raw_kind == JsonFieldKind::VecNestedObject) {
                using Elem = typename FieldT::value_type;
                if (off_ok && RawLayout<Vec<Elem>>::is_compact) {
                    d.kind = JsonFieldKind::VecNestedObject;
                    d.offset = static_cast<u32>(off);
                    d.aux = static_cast<u32>(sizeof(Elem));
                    d.sub.fn = &struct_object_desc_ptr<Elem, Mode>;
                    return d;
                }
            }
            d.write = &struct_field_write<T, FieldIdx, Reflected>;
            if constexpr (OptionalLike<FieldT> || is_json_nullable_v<FieldT>) {
                d.is_present = &struct_field_is_present<T, FieldIdx, Reflected>;
            }
            return d;
        }
    }
}

template <class T>
consteval usize struct_raw_field_count() noexcept {
    if constexpr (UseReflectedFields<T>) {
        return reflect::field_count<T>;
    } else {
        return decltype(JsonMeta<T>::fields)::size;
    }
}

template <class T>
consteval usize struct_desc_field_count() noexcept {
    return (HasMetaConstTag<T> ? usize{1} : usize{0}) + struct_raw_field_count<T>();
}

inline u64 compute_required_mask(Span<const JsonFieldDesc> fields) noexcept {
    u64 mask = 0;
    const usize limit = fields.size() < 64 ? fields.size() : 64;
    for (usize i = 0; i < limit; ++i) {
        if ((fields[i].flags & kFieldSkip) == 0 && (fields[i].flags & kFieldRequired) != 0) {
            mask |= (u64{1} << i);
        }
    }
    return mask;
}

template <class T, StructDescMode Mode, usize... Is>
inline auto make_struct_fields_array_impl(IndexSeq<Is...>) noexcept {
    constexpr bool reflected = UseReflectedFields<T>;
    if constexpr (HasMetaConstTag<T>) {
        constexpr StrView tag_key(JsonMeta<T>::const_tag.first);
        constexpr bool simple = is_simple_json_key(tag_key);
        JsonFieldDesc tag_desc{};
        tag_desc.name = tag_key;
        tag_desc.flags = static_cast<u16>(kFieldConstTag | kFieldRequired | (simple ? kFieldSimpleKey : 0));
        tag_desc.const_value = StrView(JsonMeta<T>::const_tag.second);
        tag_desc.wire_key = simple ? const_tag_wire_key_storage<T>.view() : StrView{};
        return Array<JsonFieldDesc, 1 + sizeof...(Is)>{{
            tag_desc,
            make_one_field_desc<T, Is, reflected, Mode>()...,
        }};
    } else if constexpr (sizeof...(Is) == 0) {
        return Array<JsonFieldDesc, 0>{};
    } else {
        return Array<JsonFieldDesc, sizeof...(Is)>{{make_one_field_desc<T, Is, reflected, Mode>()...}};
    }
}

// A container's unconstrained operator== may fail to instantiate for
// non-comparable elements. Compare those elements individually instead.
template <class T>
bool matches_default(const T &field, const T &initial) {
    if constexpr (OptionalLike<T>) {
        if (field.has_value() != initial.has_value()) return false;
        return !field.has_value() || matches_default(*field, *initial);
    } else if constexpr (DynamicSequenceLike<T>) {
        if (field.size() != initial.size()) return false;
        auto it = initial.begin();
        for (const auto &element : field) {
            if (!matches_default(element, *it)) return false;
            ++it;
        }
        return true;
    } else if constexpr (FloatingPoint<T>) {
        return field == initial && (field != 0 || __builtin_signbit(field) == __builtin_signbit(initial));
    } else if constexpr (requires { static_cast<bool>(field == initial); }) {
        return static_cast<bool>(field == initial);
    } else {
        return false;
    }
}

// Construct one live default per object only when the writer opts in.
// Tags precede the actual fields, including in tagged variant descriptors.
template <class T, usize... Is>
void mark_default_fields(const void *obj, Span<JsonDefaultAction> actions, IndexSeq<Is...>) {
    constexpr bool reflected = UseReflectedFields<T>;
    const T defaults{};
    const auto &value = *static_cast<const T *>(obj);
    (
        [&] {
            constexpr const auto &mods = struct_field_mods<T, Is, reflected>();
            const auto &field = struct_field_ref<T, Is, reflected>(value);
            constexpr u16 flags = compute_field_flags<T, remove_cvref_t<decltype(field)>>(mods);
            if constexpr (flags & (kFieldDefaultable | kFieldOptional)) {
                const auto &initial = struct_field_ref<T, Is, reflected>(defaults);
                auto &action = actions[actions.size() - sizeof...(Is) + Is];
                if (matches_default(field, initial)) {
                    action = JsonDefaultAction::Omit;
                } else if constexpr ((flags & kFieldOptional) && !(flags & kFieldRejectNull)) {
                    // Omitting a cleared optional would restore an engaged initializer.
                    if (!field.has_value()) action = JsonDefaultAction::EmitNull;
                }
            }
        }(),
        ...);
}

template <class T, StructDescMode Mode>
inline const JsonObjectDesc &struct_object_desc() noexcept {
    static const auto fields = make_struct_fields_array_impl<T, Mode>(MakeIndexSeq<struct_raw_field_count<T>()>{});
    static const JsonObjectDesc desc{
        Span<const JsonFieldDesc>(fields.data(), fields.size()),
        meta_ignored_keys<T>(),
        meta_unknown<T>() == JsonUnknownPolicy::Skip,
        meta_duplicate<T>() == JsonDuplicatePolicy::LastWins,
        meta_order<T>() == JsonFieldOrder::Sorted,
        Mode != StructDescMode::Encode ? meta_validate_fn<T>() : nullptr,
        true,
        compute_required_mask(Span<const JsonFieldDesc>(fields.data(), fields.size())),
        []() -> decltype(JsonObjectDesc::mark_defaults) {
            if constexpr (Mode == StructDescMode::Encode && requires { T{}; }) {
                return [](const void *obj, Span<JsonDefaultAction> actions) {
                    mark_default_fields<T>(obj, actions, MakeIndexSeq<struct_raw_field_count<T>()>{});
                };
            }
            return nullptr;
        }(),
    };
    return desc;
}

template <class T, usize... Is>
consteval bool struct_has_field_named_impl(StrView key, IndexSeq<Is...>) noexcept {
    constexpr bool reflected = UseReflectedFields<T>;
    if constexpr (HasMetaConstTag<T>) {
        if (StrView(JsonMeta<T>::const_tag.first) == key) return true;
    }
    bool found = false;
    (([&]() {
         constexpr const auto &mods = struct_field_mods<T, Is, reflected>();
         if constexpr (!pack_has_mod<JsonSkipTag>(mods)) {
             if (struct_field_wire_name<T, Is, reflected>() == key) {
                 found = true;
             }
         }
     })(),
     ...);
    return found;
}

template <class T>
consteval bool struct_has_field_named(StrView key) noexcept {
    return struct_has_field_named_impl<T>(key, MakeIndexSeq<struct_raw_field_count<T>()>{});
}

template <class T>
consteval bool struct_has_const_tag_named(StrView key) noexcept {
    if constexpr (HasMetaConstTag<T>) {
        return StrView(JsonMeta<T>::const_tag.first) == key;
    } else {
        return false;
    }
}

// Direct DOM encoder for structs (preserves exact JsonKind::Double vs Int/Uint).
template <class T, usize FieldIdx, bool Reflected>
void encode_struct_field_dom(JsonObject &out_obj, const T &obj) {
    constexpr const auto &mods = struct_field_mods<T, FieldIdx, Reflected>();
    if constexpr (pack_has_mod<JsonSkipTag>(mods)) {
        return;
    } else {
        const auto &field = struct_field_ref<T, FieldIdx, Reflected>(obj);
        using FieldT = remove_cvref_t<decltype(field)>;
        constexpr StrView wire_name = struct_field_wire_name<T, FieldIdx, Reflected>();
        constexpr u16 flags = compute_field_flags<T, FieldT>(mods);
        constexpr bool is_kv = pack_has_mod<JsonKvMapTag>(mods);

        if constexpr (OptionalLike<FieldT>) {
            if (!field.has_value()) {
                if constexpr ((flags & kFieldEmitNull) != 0) {
                    out_obj.push_back(String(wire_name), Json(nullptr));
                }
                return;
            }
            if constexpr (is_kv) {
                out_obj.push_back(String(wire_name), encode_kv_map_dom(*field));
            } else {
                out_obj.push_back(String(wire_name), encode_value_dom(*field));
            }
        } else if constexpr (is_json_nullable_v<FieldT>) {
            if (field.is_absent()) return;
            if (field.is_null()) {
                out_obj.push_back(String(wire_name), Json(nullptr));
            } else if constexpr (is_kv) {
                out_obj.push_back(String(wire_name), encode_kv_map_dom(field.value()));
            } else {
                out_obj.push_back(String(wire_name), encode_value_dom(field.value()));
            }
        } else if constexpr (is_kv) {
            out_obj.push_back(String(wire_name), encode_kv_map_dom(field));
        } else {
            out_obj.push_back(String(wire_name), encode_value_dom(field));
        }
    }
}

template <class T, usize... Is>
Json encode_struct_dom_impl(const T &obj, IndexSeq<Is...>, StrView extra_tag_key = {}, StrView extra_tag_val = {}) {
    constexpr bool reflected = UseReflectedFields<T>;
    JsonObject out_obj;
    if (!extra_tag_key.empty()) {
        out_obj.push_back(String(extra_tag_key), Json(extra_tag_val));
    }
    if constexpr (HasMetaConstTag<T>) {
        out_obj.push_back(String(StrView(JsonMeta<T>::const_tag.first)), Json(StrView(JsonMeta<T>::const_tag.second)));
    }
    (encode_struct_field_dom<T, Is, reflected>(out_obj, obj), ...);
    if constexpr (meta_order<T>() == JsonFieldOrder::Sorted) {
        out_obj.sort_keys();
    }
    return Json(loia::move(out_obj));
}

// Variant helpers: tagged unions and untagged by_kind unions.
template <class V, usize I>
consteval StrView variant_alt_tag_value() noexcept {
    constexpr const auto &tags = JsonMeta<V>::tag.tags;
    if constexpr (I < tags.size()) {
        return tags[I];
    } else {
        return StrView{};
    }
}

template <class V, usize I>
consteval bool variant_alt_is_default() noexcept {
    constexpr Optional<usize> def = JsonMeta<V>::tag.default_index;
    return def.has_value() && *def == I;
}

template <class V, usize... Is>
consteval bool variant_default_alt_has_const_tag_impl(IndexSeq<Is...>) noexcept {
    constexpr Optional<usize> def = JsonMeta<V>::tag.default_index;
    if constexpr (!def.has_value()) {
        return false;
    } else {
        bool bad = false;
        (([&]() {
             if constexpr (Is == *def) {
                 using Alt = typename VariantTraits<V>::template alt_t<Is>;
                 if constexpr (struct_has_const_tag_named<Alt>(JsonMeta<V>::tag.key)) {
                     bad = true;
                 }
             }
         })(),
         ...);
        return bad;
    }
}

template <class V>
consteval void validate_tagged_variant_meta() noexcept {
    constexpr const auto &tag = JsonMeta<V>::tag;
    constexpr Optional<usize> def = tag.default_index;
    constexpr usize N = VariantTraits<V>::count;
    static_assert(!def.has_value() || *def < N, "loia::JsonMeta<Variant>::tag default_index is out of range");
    static_assert(tag.tags.size() == N || (def.has_value() && *def == N - 1 && tag.tags.size() + 1 == N),
                  "loia::JsonMeta<Variant>::tag array size must equal N (or N - 1 when default_index == N - 1)");
    static_assert(!variant_default_alt_has_const_tag_impl<V>(MakeIndexSeq<N>{}),
                  "loia::JsonMeta<Variant>::tag default_index alternative must not declare a required const_tag on the tag key");
}

template <class V, usize I>
bool read_default_tag_field_text(JsonReader &r, void *, JsonDecodeError &err) {
    r.skip_ws();
    const usize start = r.offset();
    if (r.peek() == JsonToken::Null) {
        if (!r.read_null()) {
            copy_reader_error(r, err);
            return false;
        }
        return true;
    }
    constexpr StrView expected = variant_alt_tag_value<V, I>();
    if constexpr (!expected.empty()) {
        String actual;
        if (!r.read_string(actual)) {
            copy_reader_error(r, err);
            return false;
        }
        if (actual.view() != expected) {
            set_decode_error(err, JsonErrorCode::ConstraintViolated, start, "constant tag mismatch");
            return false;
        }
        return true;
    } else {
        set_decode_error(err, JsonErrorCode::ExpectedNull, start, "expected null tag for default alternative");
        return false;
    }
}

template <class V, usize I>
bool read_default_tag_field_dom(JsonRef ref, void *, JsonDecodeError &err) {
    if (ref.is_null()) return true;
    constexpr StrView expected = variant_alt_tag_value<V, I>();
    if constexpr (!expected.empty()) {
        const Optional<StrView> actual = ref.try_str();
        if (!actual) {
            set_decode_error(err, JsonErrorCode::ExpectedString, 0, "expected string");
            return false;
        }
        if (*actual != expected) {
            set_decode_error(err, JsonErrorCode::ConstraintViolated, 0, "constant tag mismatch");
            return false;
        }
        return true;
    } else {
        set_decode_error(err, JsonErrorCode::ExpectedNull, 0, "expected null tag for default alternative");
        return false;
    }
}

template <class V, usize I, class Alt, StructDescMode Mode>
inline const JsonObjectDesc &tagged_alt_desc() noexcept {
    constexpr usize orig_n = struct_desc_field_count<Alt>();
    static const auto fields = []() noexcept {
        Array<JsonFieldDesc, 1 + orig_n> res{};
        constexpr StrView tag_key = JsonMeta<V>::tag.key;
        constexpr StrView tag_val = variant_alt_tag_value<V, I>();
        constexpr bool is_def = variant_alt_is_default<V, I>();
        constexpr bool simple = is_simple_json_key(tag_key);
        JsonFieldDesc tag_desc{};
        tag_desc.name = tag_key;
        tag_desc.wire_key = simple ? variant_tag_wire_key_storage<V>.view() : StrView{};
        if constexpr (Mode != StructDescMode::Encode && is_def) {
            tag_desc.flags = static_cast<u16>(kFieldOptional | (simple ? kFieldSimpleKey : 0));
            if constexpr (Mode == StructDescMode::DecodeText) {
                tag_desc.read_text = &read_default_tag_field_text<V, I>;
            } else {
                tag_desc.read_dom = &read_default_tag_field_dom<V, I>;
            }
        } else {
            tag_desc.flags = static_cast<u16>(kFieldConstTag | kFieldRequired | (simple ? kFieldSimpleKey : 0));
            tag_desc.const_value = tag_val;
        }
        res[0] = tag_desc;
        const Span<const JsonFieldDesc> orig = struct_object_desc<Alt, Mode>().fields;
        for (usize i = 0; i < orig_n; ++i) {
            res[1 + i] = orig[i];
        }
        return res;
    }();
    static const JsonObjectDesc desc{
        Span<const JsonFieldDesc>(fields.data(), fields.size()),
        meta_ignored_keys<Alt>(),
        meta_unknown<Alt>() == JsonUnknownPolicy::Skip,
        meta_duplicate<Alt>() == JsonDuplicatePolicy::LastWins,
        meta_order<Alt>() == JsonFieldOrder::Sorted,
        Mode == StructDescMode::Encode ? nullptr : meta_validate_fn<Alt>(),
        true,
        compute_required_mask(Span<const JsonFieldDesc>(fields.data(), fields.size())),
        struct_object_desc<Alt, Mode>().mark_defaults,
    };
    return desc;
}

// When JsonMeta<V>::duplicate == LastWins, decode_tagged_* has already scanned all occurrences
// of tag_key and validated the winning last tag; skip tag_key during alternative struct decode
// (stripping any const_tag on tag_key) so earlier overwritten tag values don't spuriously fail.
template <class V, class Alt>
consteval auto make_last_wins_ignored_keys() noexcept {
    constexpr Span<const StrView> orig = meta_ignored_keys<Alt>();
    Array<StrView, orig.size() + 1> res{};
    for (usize i = 0; i < orig.size(); ++i) {
        res[i] = orig[i];
    }
    res[orig.size()] = JsonMeta<V>::tag.key;
    return res;
}

template <class V, class Alt>
inline constexpr auto last_wins_ignored_keys_storage = make_last_wins_ignored_keys<V, Alt>();

template <class V, class Alt, StructDescMode Mode>
inline const JsonObjectDesc &last_wins_alt_desc() noexcept {
    constexpr usize orig_n = struct_desc_field_count<Alt>();
    static const auto fields = []() noexcept {
        Array<JsonFieldDesc, orig_n> res{};
        const Span<const JsonFieldDesc> orig = struct_object_desc<Alt, Mode>().fields;
        constexpr StrView tag_key = JsonMeta<V>::tag.key;
        for (usize i = 0; i < orig_n; ++i) {
            if ((orig[i].flags & kFieldConstTag) != 0 && orig[i].name == tag_key) {
                res[i] = JsonFieldDesc{StrView{}, kFieldSkip};
            } else {
                res[i] = orig[i];
            }
        }
        return res;
    }();
    static const JsonObjectDesc desc{
        Span<const JsonFieldDesc>(fields.data(), fields.size()),
        Span<const StrView>(last_wins_ignored_keys_storage<V, Alt>.data(), last_wins_ignored_keys_storage<V, Alt>.size()),
        meta_unknown<Alt>() == JsonUnknownPolicy::Skip,
        meta_duplicate<Alt>() == JsonDuplicatePolicy::LastWins,
        meta_order<Alt>() == JsonFieldOrder::Sorted,
        meta_validate_fn<Alt>(),
        true,
        compute_required_mask(Span<const JsonFieldDesc>(fields.data(), fields.size())),
    };
    return desc;
}

template <class V, usize I>
bool decode_tagged_alt_one_text(JsonReader &sub, V &var, JsonDecodeError &err) {
    using Alt = typename VariantTraits<V>::template alt_t<I>;
    Alt &alt = var.template emplace<I>();
    constexpr bool dup_last_wins = (meta_duplicate<V>() == JsonDuplicatePolicy::LastWins);
    if constexpr (JsonStructLike<Alt> && dup_last_wins &&
                  (!struct_has_field_named<Alt>(JsonMeta<V>::tag.key) || struct_has_const_tag_named<Alt>(JsonMeta<V>::tag.key))) {
        return decode_object_text(sub, last_wins_alt_desc<V, Alt, StructDescMode::DecodeText>(), &alt, err);
    } else if constexpr (JsonStructLike<Alt> && !struct_has_field_named<Alt>(JsonMeta<V>::tag.key)) {
        return decode_object_text(sub, tagged_alt_desc<V, I, Alt, StructDescMode::DecodeText>(), &alt, err);
    } else {
        return decode_value_text(sub, alt, err);
    }
}

template <class V, usize I>
bool decode_tagged_alt_one_dom(JsonRef sub, V &var, JsonDecodeError &err) {
    using Alt = typename VariantTraits<V>::template alt_t<I>;
    Alt &alt = var.template emplace<I>();
    constexpr bool dup_last_wins = (meta_duplicate<V>() == JsonDuplicatePolicy::LastWins);
    if constexpr (JsonStructLike<Alt> && dup_last_wins &&
                  (!struct_has_field_named<Alt>(JsonMeta<V>::tag.key) || struct_has_const_tag_named<Alt>(JsonMeta<V>::tag.key))) {
        return decode_object_dom(sub, last_wins_alt_desc<V, Alt, StructDescMode::DecodeDom>(), &alt, err);
    } else if constexpr (JsonStructLike<Alt> && !struct_has_field_named<Alt>(JsonMeta<V>::tag.key)) {
        return decode_object_dom(sub, tagged_alt_desc<V, I, Alt, StructDescMode::DecodeDom>(), &alt, err);
    } else {
        return decode_value_dom(sub, alt, err);
    }
}

template <class V, usize... Is>
bool decode_tagged_dispatch_text(usize idx, JsonReader &sub, void *var_ptr, JsonDecodeError &err, IndexSeq<Is...>) {
    V &var = *static_cast<V *>(var_ptr);
    bool handled = false;
    bool ok = false;
    (([&]() {
         if (idx == Is) {
             handled = true;
             ok = decode_tagged_alt_one_text<V, Is>(sub, var, err);
         }
     })(),
     ...);
    if (!handled) {
        set_decode_error(err, JsonErrorCode::ConstraintViolated, 0, "invalid variant alternative index");
        return false;
    }
    return ok;
}

template <class V, usize... Is>
bool decode_tagged_dispatch_dom(usize idx, JsonRef sub, void *var_ptr, JsonDecodeError &err, IndexSeq<Is...>) {
    V &var = *static_cast<V *>(var_ptr);
    bool handled = false;
    bool ok = false;
    (([&]() {
         if (idx == Is) {
             handled = true;
             ok = decode_tagged_alt_one_dom<V, Is>(sub, var, err);
         }
     })(),
     ...);
    if (!handled) {
        set_decode_error(err, JsonErrorCode::ConstraintViolated, 0, "invalid variant alternative index");
        return false;
    }
    return ok;
}

template <class V>
bool decode_tagged_alt_trampoline_text(usize idx, JsonReader &sub, void *var, JsonDecodeError &err) {
    return decode_tagged_dispatch_text<V>(idx, sub, var, err, MakeIndexSeq<VariantTraits<V>::count>{});
}

template <class V>
bool decode_tagged_alt_trampoline_dom(usize idx, JsonRef sub, void *var, JsonDecodeError &err) {
    return decode_tagged_dispatch_dom<V>(idx, sub, var, err, MakeIndexSeq<VariantTraits<V>::count>{});
}

template <class V, usize... Is>
void encode_tagged_variant(JsonWriter &w, const V &var, IndexSeq<Is...>) {
    validate_tagged_variant_meta<V>();
    const usize idx = static_cast<usize>(var.index());
    (([&]() {
         if (idx == Is) {
             using Alt = typename VariantTraits<V>::template alt_t<Is>;
             const Alt *alt = get_if<Is>(&var);
             if (!alt) return;
             constexpr StrView tag_val = variant_alt_tag_value<V, Is>();
             if constexpr (JsonStructLike<Alt> && !struct_has_field_named<Alt>(JsonMeta<V>::tag.key) && !tag_val.empty()) {
                 encode_object(w, tagged_alt_desc<V, Is, Alt, StructDescMode::Encode>(), alt);
             } else {
                 encode_value(w, *alt);
             }
         }
     })(),
     ...);
}

template <class V, usize... Is>
Json encode_tagged_variant_dom(const V &var, IndexSeq<Is...>) {
    validate_tagged_variant_meta<V>();
    const usize idx = static_cast<usize>(var.index());
    Json result;
    (([&]() {
         if (idx == Is) {
             using Alt = typename VariantTraits<V>::template alt_t<Is>;
             const Alt *alt = get_if<Is>(&var);
             if (!alt) return;
             constexpr StrView tag_val = variant_alt_tag_value<V, Is>();
             if constexpr (JsonStructLike<Alt> && !struct_has_field_named<Alt>(JsonMeta<V>::tag.key) && !tag_val.empty()) {
                 result = encode_struct_dom_impl(*alt, MakeIndexSeq<struct_raw_field_count<Alt>()>{}, JsonMeta<V>::tag.key, tag_val);
             } else {
                 result = encode_value_dom(*alt);
             }
         }
     })(),
     ...);
    return result;
}

// Untagged by_kind variant classification & dispatch (unified JSON Number kind).
template <class T>
consteval JsonKindMask json_kind_mask_of() noexcept {
    using U = remove_cvref_t<T>;
    if constexpr (HasJsonCodec<U> && requires { JsonCodec<U>::json_kind_mask; }) {
        return static_cast<JsonKindMask>(JsonCodec<U>::json_kind_mask);
    } else if constexpr (SameAs<U, nullptr_t>) {
        return JsonKindMask::Null;
    } else if constexpr (SameAs<U, bool>) {
        return JsonKindMask::Bool;
    } else if constexpr (JsonInteger<U> || FloatingPoint<U>) {
        return JsonKindMask::Number;
    } else if constexpr (StringLike<U> || SameAs<U, StrView>) {
        return JsonKindMask::String;
    } else if constexpr (HasJsonEnum<U>) {
        using KeyT = remove_cvref_t<decltype(JsonEnum<U>::table[0].first)>;
        if constexpr (ConvertibleTo<KeyT, StrView>) {
            return JsonKindMask::String;
        } else {
            return JsonKindMask::Number;
        }
    } else if constexpr (is_loia_array_v<U> || is_span_v<U> || DynamicSequenceLike<U>) {
        return JsonKindMask::Array;
    } else if constexpr (is_json_kv_map_v<U> || JsonStructLike<U>) {
        return JsonKindMask::Object;
    } else if constexpr (VariantLike<U> && HasMetaTag<U>) {
        return JsonKindMask::Object;
    } else {
        return JsonKindMask::None;
    }
}

template <class V, usize... Is>
consteval bool verify_by_kind_disjoint_impl(IndexSeq<Is...>) noexcept {
    constexpr Array<JsonKindMask, sizeof...(Is)> masks{{json_kind_mask_of<typename VariantTraits<V>::template alt_t<Is>>()...}};
    JsonKindMask seen = JsonKindMask::None;
    for (usize i = 0; i < masks.size(); ++i) {
        if (masks[i] == JsonKindMask::None) return false;
        if ((seen & masks[i]) != JsonKindMask::None) return false;
        seen = seen | masks[i];
    }
    return true;
}

template <class V>
consteval bool verify_by_kind_disjoint() noexcept {
    return verify_by_kind_disjoint_impl<V>(MakeIndexSeq<VariantTraits<V>::count>{});
}

template <class V, JsonKindMask Mask, usize... Is>
consteval usize find_alt_with_kind_mask(IndexSeq<Is...>) noexcept {
    usize found = sizeof...(Is);
    (([&]() {
         if constexpr ((json_kind_mask_of<typename VariantTraits<V>::template alt_t<Is>>() & Mask) != JsonKindMask::None) {
             found = Is;
         }
     })(),
     ...);
    return found;
}

template <class V, usize AltIdx>
bool decode_by_kind_alt_text(JsonReader &r, V &out, JsonDecodeError &err) {
    auto &alt = out.template emplace<AltIdx>();
    return decode_value_text(r, alt, err);
}

template <class V, usize AltIdx>
bool decode_by_kind_alt_dom(JsonRef ref, V &out, JsonDecodeError &err) {
    auto &alt = out.template emplace<AltIdx>();
    return decode_value_dom(ref, alt, err);
}

template <class V>
bool decode_by_kind_text(JsonReader &r, V &out, JsonDecodeError &err) {
    constexpr usize N = VariantTraits<V>::count;
    static_assert(verify_by_kind_disjoint<V>(),
                  "loia::JsonMeta<V>::by_kind requires every variant alternative to have a distinct JSON kind");

    r.skip_ws();
    const usize start = r.offset();
    const JsonToken tok = r.peek();

    constexpr usize null_idx = find_alt_with_kind_mask<V, JsonKindMask::Null>(MakeIndexSeq<N>{});
    constexpr usize bool_idx = find_alt_with_kind_mask<V, JsonKindMask::Bool>(MakeIndexSeq<N>{});
    constexpr usize num_idx = find_alt_with_kind_mask<V, JsonKindMask::Number>(MakeIndexSeq<N>{});
    constexpr usize str_idx = find_alt_with_kind_mask<V, JsonKindMask::String>(MakeIndexSeq<N>{});
    constexpr usize arr_idx = find_alt_with_kind_mask<V, JsonKindMask::Array>(MakeIndexSeq<N>{});
    constexpr usize obj_idx = find_alt_with_kind_mask<V, JsonKindMask::Object>(MakeIndexSeq<N>{});

    switch (tok) {
        case JsonToken::Null:
            if constexpr (null_idx < N) return decode_by_kind_alt_text<V, null_idx>(r, out, err);
            break;
        case JsonToken::Bool:
            if constexpr (bool_idx < N) return decode_by_kind_alt_text<V, bool_idx>(r, out, err);
            break;
        case JsonToken::Number:
            if constexpr (num_idx < N) return decode_by_kind_alt_text<V, num_idx>(r, out, err);
            break;
        case JsonToken::String:
            if constexpr (str_idx < N) return decode_by_kind_alt_text<V, str_idx>(r, out, err);
            break;
        case JsonToken::ArrayStart:
            if constexpr (arr_idx < N) return decode_by_kind_alt_text<V, arr_idx>(r, out, err);
            break;
        case JsonToken::ObjectStart:
            if constexpr (obj_idx < N) return decode_by_kind_alt_text<V, obj_idx>(r, out, err);
            break;
        case JsonToken::Eof: set_decode_error(err, JsonErrorCode::UnexpectedEof, start, "unexpected end of JSON input"); return false;
        case JsonToken::Invalid: set_decode_error(err, JsonErrorCode::UnexpectedChar, start, "unexpected character"); return false;
    }

    set_decode_error(err, JsonErrorCode::ConstraintViolated, start, "JSON value kind does not match any variant alternative");
    return false;
}

template <class V>
bool decode_by_kind_dom(JsonRef ref, V &out, JsonDecodeError &err) {
    constexpr usize N = VariantTraits<V>::count;
    static_assert(verify_by_kind_disjoint<V>(),
                  "loia::JsonMeta<V>::by_kind requires every variant alternative to have a distinct JSON kind");

    if (ref.is_missing()) {
        set_decode_error(err, JsonErrorCode::MissingKey, 0, "missing JSON value");
        return false;
    }

    constexpr usize null_idx = find_alt_with_kind_mask<V, JsonKindMask::Null>(MakeIndexSeq<N>{});
    constexpr usize bool_idx = find_alt_with_kind_mask<V, JsonKindMask::Bool>(MakeIndexSeq<N>{});
    constexpr usize num_idx = find_alt_with_kind_mask<V, JsonKindMask::Number>(MakeIndexSeq<N>{});
    constexpr usize str_idx = find_alt_with_kind_mask<V, JsonKindMask::String>(MakeIndexSeq<N>{});
    constexpr usize arr_idx = find_alt_with_kind_mask<V, JsonKindMask::Array>(MakeIndexSeq<N>{});
    constexpr usize obj_idx = find_alt_with_kind_mask<V, JsonKindMask::Object>(MakeIndexSeq<N>{});

    switch (ref.kind()) {
        case JsonKind::Null:
            if constexpr (null_idx < N) return decode_by_kind_alt_dom<V, null_idx>(ref, out, err);
            break;
        case JsonKind::Bool:
            if constexpr (bool_idx < N) return decode_by_kind_alt_dom<V, bool_idx>(ref, out, err);
            break;
        case JsonKind::Int:
        case JsonKind::Uint:
        case JsonKind::Double:
            if constexpr (num_idx < N) return decode_by_kind_alt_dom<V, num_idx>(ref, out, err);
            break;
        case JsonKind::String:
            if constexpr (str_idx < N) return decode_by_kind_alt_dom<V, str_idx>(ref, out, err);
            break;
        case JsonKind::Array:
            if constexpr (arr_idx < N) return decode_by_kind_alt_dom<V, arr_idx>(ref, out, err);
            break;
        case JsonKind::Object:
            if constexpr (obj_idx < N) return decode_by_kind_alt_dom<V, obj_idx>(ref, out, err);
            break;
    }

    set_decode_error(err, JsonErrorCode::ConstraintViolated, 0, "JSON value kind does not match any variant alternative");
    return false;
}

template <class V, usize... Is>
void encode_plain_variant(JsonWriter &w, const V &var, IndexSeq<Is...>) {
    static_assert(verify_by_kind_disjoint<V>(),
                  "loia::JsonMeta<V>::by_kind requires every variant alternative to have a distinct JSON kind");
    const usize idx = static_cast<usize>(var.index());
    (([&]() {
         if (idx == Is) {
             if (const auto *alt = get_if<Is>(&var)) {
                 encode_value(w, *alt);
             }
         }
     })(),
     ...);
}

template <class V, usize... Is>
Json encode_plain_variant_dom(const V &var, IndexSeq<Is...>) {
    static_assert(verify_by_kind_disjoint<V>(),
                  "loia::JsonMeta<V>::by_kind requires every variant alternative to have a distinct JSON kind");
    const usize idx = static_cast<usize>(var.index());
    Json result;
    (([&]() {
         if (idx == Is) {
             if (const auto *alt = get_if<Is>(&var)) {
                 result = encode_value_dom(*alt);
             }
         }
     })(),
     ...);
    return result;
}

// Core value decoders & encoders.
template <class T>
bool decode_value_text(JsonReader &r, T &out, JsonDecodeError &err) {
    if constexpr (HasJsonCodec<T>) {
        if constexpr (requires { JsonCodec<T>::read(r, out, err); }) {
            const bool ok = JsonCodec<T>::read(r, out, err);
            if (!ok) copy_reader_error(r, err);
            return ok;
        } else if constexpr (requires { JsonCodec<T>::read_text(r, out, err); }) {
            const bool ok = JsonCodec<T>::read_text(r, out, err);
            if (!ok) copy_reader_error(r, err);
            return ok;
        } else if constexpr (requires { JsonCodec<T>::read(r, out); }) {
            const bool ok = JsonCodec<T>::read(r, out);
            if (!ok) copy_reader_error(r, err);
            return ok;
        } else if constexpr (HasJsonCodecReadDom<T>) {
            r.skip_ws();
            const usize start = r.offset();
            Json dom;
            if (!r.read_dom(dom)) {
                copy_reader_error(r, err);
                return false;
            }
            const bool ok = JsonCodec<T>::read_dom(JsonRef(dom), out, err);
            if (!ok) {
                if (!err) {
                    set_decode_error(err, JsonErrorCode::InvalidSyntax, start, "custom codec DOM decode failed");
                } else if (err.offset == 0) {
                    err.offset = start;
                }
            }
            return ok;
        } else {
            static_assert(always_false_v<T>, "loia::JsonCodec<T> must define read or read_dom to decode");
            return false;
        }
    } else if constexpr (SameAs<T, nullptr_t>) {
        if (!r.read_null()) {
            copy_reader_error(r, err);
            return false;
        }
        out = nullptr;
        return true;
    } else if constexpr (SameAs<T, bool>) {
        if (!r.read_bool(out)) {
            copy_reader_error(r, err);
            return false;
        }
        return true;
    } else if constexpr (JsonInteger<T>) {
        r.skip_ws();
        const usize start = r.offset();
        if constexpr (SignedIntegral<T>) {
            i64 v = 0;
            if (!r.read_i64(v)) {
                copy_reader_error(r, err);
                return false;
            }
            if (v < signed_min_of<T>() || v > signed_max_of<T>()) {
                set_decode_error(err, JsonErrorCode::NumberOutOfRange, start, "integer out of range");
                return false;
            }
            out = static_cast<T>(v);
            return true;
        } else {
            u64 v = 0;
            if (!r.read_u64(v)) {
                copy_reader_error(r, err);
                return false;
            }
            if (v > unsigned_max_of<T>()) {
                set_decode_error(err, JsonErrorCode::NumberOutOfRange, start, "unsigned integer out of range");
                return false;
            }
            out = static_cast<T>(v);
            return true;
        }
    } else if constexpr (FloatingPoint<T>) {
        r.skip_ws();
        const usize start = r.offset();
        f64 v = 0.0;
        if (!r.read_f64(v)) {
            copy_reader_error(r, err);
            return false;
        }
        if (!__builtin_isfinite(v)) {
            set_decode_error(err, JsonErrorCode::NumberOutOfRange, start, "non-finite floating-point value");
            return false;
        }
        const T narrowed = static_cast<T>(v);
        if (!__builtin_isfinite(narrowed)) {
            set_decode_error(err, JsonErrorCode::NumberOutOfRange, start, "floating-point value out of range");
            return false;
        }
        out = narrowed;
        return true;
    } else if constexpr (SameAs<T, String>) {
        if (!r.read_string(out)) {
            copy_reader_error(r, err);
            return false;
        }
        return true;
    } else if constexpr (StdStringLike<T>) {
        String tmp;
        if (!r.read_string(tmp)) {
            copy_reader_error(r, err);
            return false;
        }
        out.assign(tmp.data(), tmp.size());
        return true;
    } else if constexpr (SameAs<T, StrView>) {
        static_assert(always_false_v<T>, "loia::StrView is write-only in JSON reflection; decode into loia::String instead");
        return false;
    } else if constexpr (is_span_v<T>) {
        static_assert(always_false_v<T>, "loia::Span is write-only in JSON reflection; decode into loia::Vec or loia::SmallVec instead");
        return false;
    } else if constexpr (SameAs<T, Json>) {
        if (!r.read_dom(out)) {
            copy_reader_error(r, err);
            return false;
        }
        return true;
    } else if constexpr (SameAs<T, JsonRaw>) {
        StrView raw;
        if (!r.read_raw_value(raw)) {
            copy_reader_error(r, err);
            return false;
        }
        out.json.assign(raw);
        return true;
    } else if constexpr (OptionalLike<T>) {
        r.skip_ws();
        if (r.peek() == JsonToken::Null) {
            if (!r.read_null()) {
                copy_reader_error(r, err);
                return false;
            }
            out.reset();
            return true;
        }
        if constexpr (requires {
                          { out.emplace() } -> ConvertibleTo<typename T::value_type &>;
                      }) {
            auto &inner = out.emplace();
            if (!decode_value_text(r, inner, err)) {
                out.reset();
                return false;
            }
            return true;
        } else {
            typename T::value_type inner{};
            if (!decode_value_text(r, inner, err)) return false;
            out.emplace(loia::move(inner));
            return true;
        }
    } else if constexpr (is_json_nullable_v<T>) {
        r.skip_ws();
        if (r.peek() == JsonToken::Null) {
            if (!r.read_null()) {
                copy_reader_error(r, err);
                return false;
            }
            out.set_null();
            return true;
        }
        auto &inner = out.emplace();
        if (!decode_value_text(r, inner, err)) {
            out.reset();
            return false;
        }
        return true;
    } else if constexpr (is_json_kv_map_v<T>) {
        return decode_kv_map_text(r, out.entries, false, err);
    } else if constexpr (is_loia_array_v<T>) {
        using Elem = typename T::value_type;
        constexpr usize N = loia_array_size_v<T>;
        r.skip_ws();
        const usize arr_start = r.offset();
        if (!r.begin_array()) {
            copy_reader_error(r, err);
            return false;
        }
        bool first = true;
        usize idx = 0;
        while (r.next_array_elem(first)) {
            if (idx >= N) {
                set_decode_error(err, JsonErrorCode::ConstraintViolated, r.offset(), "array length exceeds fixed size");
                err.prepend_index(idx);
                return false;
            }
            Elem elem{};
            if (!decode_value_text(r, elem, err)) {
                err.prepend_index(idx);
                return false;
            }
            if constexpr (N > 0) {
                out[idx] = loia::move(elem);
            }
            ++idx;
        }
        if (r.has_error()) {
            copy_reader_error(r, err);
            return false;
        }
        if (idx != N) {
            set_decode_error(err, JsonErrorCode::ConstraintViolated, arr_start, "array length does not match fixed size");
            return false;
        }
        return true;
    } else if constexpr (DynamicSequenceLike<T>) {
        using Elem = typename T::value_type;
        out.clear();
        if (!r.begin_array()) {
            copy_reader_error(r, err);
            return false;
        }
        bool first = true;
        usize idx = 0;
        if constexpr (JsonStructLike<Elem> && requires {
                          { out.emplace_back() } -> ConvertibleTo<Elem &>;
                      }) {
            const JsonObjectDesc &elem_desc = struct_object_desc<Elem, StructDescMode::DecodeText>();
            while (r.next_array_elem(first)) {
                Elem &elem = out.emplace_back();
                if (!decode_object_text(r, elem_desc, &elem, err)) {
                    err.prepend_index(idx);
                    return false;
                }
                ++idx;
            }
        } else if constexpr (requires {
                                 { out.emplace_back() } -> ConvertibleTo<Elem &>;
                             }) {
            while (r.next_array_elem(first)) {
                Elem &elem = out.emplace_back();
                if (!decode_value_text(r, elem, err)) {
                    err.prepend_index(idx);
                    return false;
                }
                ++idx;
            }
        } else {
            while (r.next_array_elem(first)) {
                Elem elem{};
                if (!decode_value_text(r, elem, err)) {
                    err.prepend_index(idx);
                    return false;
                }
                out.push_back(loia::move(elem));
                ++idx;
            }
        }
        if (r.has_error()) {
            copy_reader_error(r, err);
            return false;
        }
        return true;
    } else if constexpr (Enum<T>) {
        static_assert(HasJsonEnum<T>, "enum type requires a loia::JsonEnum<E> or loia::JsonCodec<E> specialization");
        constexpr const auto &table = JsonEnum<T>::table;
        using KeyT = remove_cvref_t<decltype(table[0].first)>;
        r.skip_ws();
        const usize start = r.offset();
        if constexpr (ConvertibleTo<KeyT, StrView>) {
            String s;
            if (!r.read_string(s)) {
                copy_reader_error(r, err);
                return false;
            }
            for (const auto &entry : table) {
                if (StrView(entry.first) == s.view()) {
                    out = entry.second;
                    return true;
                }
            }
            set_decode_error(err, JsonErrorCode::ConstraintViolated, start, "unknown enum string value");
            return false;
        } else {
            static_assert(JsonInteger<KeyT>, "loia::JsonEnum<E>::table keys must be StrView or integer");
            KeyT v{};
            if (!decode_value_text(r, v, err)) return false;
            for (const auto &entry : table) {
                if (entry.first == v) {
                    out = entry.second;
                    return true;
                }
            }
            set_decode_error(err, JsonErrorCode::ConstraintViolated, start, "unknown enum integer value");
            return false;
        }
    } else if constexpr (VariantLike<T>) {
        if constexpr (HasMetaTag<T>) {
            validate_tagged_variant_meta<T>();
            constexpr const auto &tag = JsonMeta<T>::tag;
            constexpr bool allow_dup = (meta_duplicate<T>() == JsonDuplicatePolicy::LastWins);
            return decode_tagged_text(r, tag.key, Span<const StrView>(tag.tags.data(), tag.tags.size()), tag.default_index,
                                      &decode_tagged_alt_trampoline_text<T>, &out, err, allow_dup);
        } else if constexpr (HasMetaByKind<T>) {
            static_assert(JsonMeta<T>::by_kind, "loia::JsonMeta<Variant> must set tag or by_kind = true");
            return decode_by_kind_text(r, out, err);
        } else {
            static_assert(always_false_v<T>, "variant type requires loia::JsonMeta<V>::tag or loia::JsonMeta<V>::by_kind = true");
            return false;
        }
    } else if constexpr (JsonStructLike<T>) {
        return decode_object_text(r, struct_object_desc<T, StructDescMode::DecodeText>(), &out, err);
    } else {
        static_assert(always_false_v<T>, "unsupported type for JSON reflection: must be a reflectable aggregate, or specialize "
                                         "loia::JsonMeta<T>::fields or loia::JsonCodec<T>");
        return false;
    }
}

template <class T>
bool decode_value_dom(JsonRef ref, T &out, JsonDecodeError &err) {
    if constexpr (HasJsonCodec<T>) {
        if constexpr (HasJsonCodecReadDom<T>) {
            const bool ok = JsonCodec<T>::read_dom(ref, out, err);
            if (!ok && !err) set_decode_error(err, JsonErrorCode::InvalidSyntax, 0, "custom codec DOM decode failed");
            return ok;
        } else if constexpr (HasJsonCodecReadText<T>) {
            if (!ref.exists()) {
                set_decode_error(err, JsonErrorCode::MissingKey, 0, "missing JSON value");
                return false;
            }
            const String dumped = dump_json(*ref.ptr());
            JsonReader sub(dumped.view());
            bool ok = false;
            if constexpr (requires { JsonCodec<T>::read(sub, out, err); }) {
                ok = JsonCodec<T>::read(sub, out, err);
            } else if constexpr (requires { JsonCodec<T>::read_text(sub, out, err); }) {
                ok = JsonCodec<T>::read_text(sub, out, err);
            } else {
                ok = JsonCodec<T>::read(sub, out);
            }
            if (!ok) {
                copy_reader_error(sub, err);
                err.offset = 0;
                return false;
            }
            if (!sub.expect_eof()) {
                copy_reader_error(sub, err);
                err.offset = 0;
                return false;
            }
            return true;
        } else {
            static_assert(always_false_v<T>, "loia::JsonCodec<T> must define read or read_dom to decode");
            return false;
        }
    } else if constexpr (SameAs<T, nullptr_t>) {
        if (!ref.is_null()) {
            set_decode_error(err, JsonErrorCode::ExpectedNull, 0, "expected null");
            return false;
        }
        out = nullptr;
        return true;
    } else if constexpr (SameAs<T, bool>) {
        const Optional<bool> v = ref.try_bool();
        if (!v.has_value()) {
            set_decode_error(err, JsonErrorCode::ExpectedBool, 0, "expected boolean");
            return false;
        }
        out = *v;
        return true;
    } else if constexpr (JsonInteger<T>) {
        const Optional<T> v = ref.try_int<T>();
        if (!v) {
            if (ref.is_int() || ref.is_uint()) {
                set_decode_error(err, JsonErrorCode::NumberOutOfRange, 0, "integer out of range");
            } else {
                set_decode_error(err, JsonErrorCode::ExpectedInt, 0, "expected integer");
            }
            return false;
        }
        out = *v;
        return true;
    } else if constexpr (FloatingPoint<T>) {
        const Optional<f64> v = ref.try_f64();
        if (!v) {
            set_decode_error(err, JsonErrorCode::ExpectedNumber, 0, "expected number");
            return false;
        }
        if (!__builtin_isfinite(*v)) {
            set_decode_error(err, JsonErrorCode::NumberOutOfRange, 0, "non-finite floating-point value");
            return false;
        }
        const T narrowed = static_cast<T>(*v);
        if (!__builtin_isfinite(narrowed)) {
            set_decode_error(err, JsonErrorCode::NumberOutOfRange, 0, "floating-point value out of range");
            return false;
        }
        out = narrowed;
        return true;
    } else if constexpr (SameAs<T, String>) {
        const Optional<StrView> v = ref.try_str();
        if (!v) {
            set_decode_error(err, JsonErrorCode::ExpectedString, 0, "expected string");
            return false;
        }
        out.assign(*v);
        return true;
    } else if constexpr (StdStringLike<T>) {
        const Optional<StrView> v = ref.try_str();
        if (!v) {
            set_decode_error(err, JsonErrorCode::ExpectedString, 0, "expected string");
            return false;
        }
        out.assign(v->data(), v->size());
        return true;
    } else if constexpr (SameAs<T, StrView>) {
        static_assert(always_false_v<T>, "loia::StrView is write-only in JSON reflection; decode into loia::String instead");
        return false;
    } else if constexpr (is_span_v<T>) {
        static_assert(always_false_v<T>, "loia::Span is write-only in JSON reflection; decode into loia::Vec or loia::SmallVec instead");
        return false;
    } else if constexpr (SameAs<T, Json>) {
        if (!ref.exists()) {
            set_decode_error(err, JsonErrorCode::MissingKey, 0, "missing JSON value");
            return false;
        }
        out = *ref.ptr();
        return true;
    } else if constexpr (SameAs<T, JsonRaw>) {
        if (!ref.exists()) {
            set_decode_error(err, JsonErrorCode::MissingKey, 0, "missing JSON value");
            return false;
        }
        out.json = dump_json(*ref.ptr());
        return true;
    } else if constexpr (OptionalLike<T>) {
        if (ref.is_missing() || ref.is_null()) {
            out.reset();
            return true;
        }
        typename T::value_type inner{};
        if (!decode_value_dom(ref, inner, err)) return false;
        out.emplace(loia::move(inner));
        return true;
    } else if constexpr (is_json_nullable_v<T>) {
        if (ref.is_missing()) {
            out.reset();
            return true;
        }
        if (ref.is_null()) {
            out.set_null();
            return true;
        }
        using Inner = typename T::value_type;
        Inner inner{};
        if (!decode_value_dom(ref, inner, err)) return false;
        out.emplace(loia::move(inner));
        return true;
    } else if constexpr (is_json_kv_map_v<T>) {
        return decode_kv_map_dom(ref, out.entries, false, err);
    } else if constexpr (is_loia_array_v<T>) {
        using Elem = typename T::value_type;
        constexpr usize N = loia_array_size_v<T>;
        if (!ref.is_array()) {
            set_decode_error(err, JsonErrorCode::ExpectedArray, 0, "expected array");
            return false;
        }
        const Span<const Json> elems = ref.elements();
        if (elems.size() != N) {
            set_decode_error(err, JsonErrorCode::ConstraintViolated, 0, "array length does not match fixed size");
            return false;
        }
        for (usize i = 0; i < N; ++i) {
            Elem elem{};
            if (!decode_value_dom(JsonRef(elems[i]), elem, err)) {
                err.prepend_index(i);
                return false;
            }
            if constexpr (N > 0) {
                out[i] = loia::move(elem);
            }
        }
        return true;
    } else if constexpr (DynamicSequenceLike<T>) {
        using Elem = typename T::value_type;
        if (!ref.is_array()) {
            set_decode_error(err, JsonErrorCode::ExpectedArray, 0, "expected array");
            return false;
        }
        out.clear();
        const Span<const Json> elems = ref.elements();
        for (usize i = 0; i < elems.size(); ++i) {
            Elem elem{};
            if (!decode_value_dom(JsonRef(elems[i]), elem, err)) {
                err.prepend_index(i);
                return false;
            }
            out.push_back(loia::move(elem));
        }
        return true;
    } else if constexpr (Enum<T>) {
        static_assert(HasJsonEnum<T>, "enum type requires a loia::JsonEnum<E> or loia::JsonCodec<E> specialization");
        constexpr const auto &table = JsonEnum<T>::table;
        using KeyT = remove_cvref_t<decltype(table[0].first)>;
        if constexpr (ConvertibleTo<KeyT, StrView>) {
            const Optional<StrView> s = ref.try_str();
            if (!s) {
                set_decode_error(err, JsonErrorCode::ExpectedString, 0, "expected string");
                return false;
            }
            for (const auto &entry : table) {
                if (StrView(entry.first) == *s) {
                    out = entry.second;
                    return true;
                }
            }
            set_decode_error(err, JsonErrorCode::ConstraintViolated, 0, "unknown enum string value");
            return false;
        } else {
            static_assert(JsonInteger<KeyT>, "loia::JsonEnum<E>::table keys must be StrView or integer");
            KeyT v{};
            if (!decode_value_dom(ref, v, err)) return false;
            for (const auto &entry : table) {
                if (entry.first == v) {
                    out = entry.second;
                    return true;
                }
            }
            set_decode_error(err, JsonErrorCode::ConstraintViolated, 0, "unknown enum integer value");
            return false;
        }
    } else if constexpr (VariantLike<T>) {
        if constexpr (HasMetaTag<T>) {
            validate_tagged_variant_meta<T>();
            constexpr const auto &tag = JsonMeta<T>::tag;
            constexpr bool allow_dup = (meta_duplicate<T>() == JsonDuplicatePolicy::LastWins);
            return decode_tagged_dom(ref, tag.key, Span<const StrView>(tag.tags.data(), tag.tags.size()), tag.default_index,
                                     &decode_tagged_alt_trampoline_dom<T>, &out, err, allow_dup);
        } else if constexpr (HasMetaByKind<T>) {
            static_assert(JsonMeta<T>::by_kind, "loia::JsonMeta<Variant> must set tag or by_kind = true");
            return decode_by_kind_dom(ref, out, err);
        } else {
            static_assert(always_false_v<T>, "variant type requires loia::JsonMeta<V>::tag or loia::JsonMeta<V>::by_kind = true");
            return false;
        }
    } else if constexpr (JsonStructLike<T>) {
        return decode_object_dom(ref, struct_object_desc<T, StructDescMode::DecodeDom>(), &out, err);
    } else {
        static_assert(always_false_v<T>, "unsupported type for JSON reflection: must be a reflectable aggregate, or specialize "
                                         "loia::JsonMeta<T>::fields or loia::JsonCodec<T>");
        return false;
    }
}

template <class T>
void encode_value(JsonWriter &w, const T &val) {
    if constexpr (HasJsonCodec<T>) {
        if constexpr (HasJsonCodecWrite<T>) {
            JsonCodec<T>::write(w, val);
        } else if constexpr (HasJsonCodecWriteDom<T>) {
            w.write_dom(JsonCodec<T>::write_dom(val));
        } else {
            static_assert(always_false_v<T>, "loia::JsonCodec<T> must define write or write_dom to encode");
        }
    } else if constexpr (SameAs<T, nullptr_t>) {
        w.write_null();
    } else if constexpr (SameAs<T, bool>) {
        w.write_bool(val);
    } else if constexpr (JsonInteger<T>) {
        if constexpr (SignedIntegral<T>) {
            w.write_i64(static_cast<i64>(val));
        } else {
            w.write_u64(static_cast<u64>(val));
        }
    } else if constexpr (FloatingPoint<T>) {
        w.write_f64(static_cast<f64>(val));
    } else if constexpr (SameAs<T, String> || SameAs<T, StrView> || StdStringLike<T>) {
        w.write_string(as_str_view(val));
    } else if constexpr (SameAs<T, Json>) {
        w.write_dom(val);
    } else if constexpr (SameAs<T, JsonRaw>) {
        w.write_raw(val.json.empty() ? StrView("null") : val.json.view());
    } else if constexpr (OptionalLike<T>) {
        if (val.has_value()) {
            encode_value(w, *val);
        } else {
            w.write_null();
        }
    } else if constexpr (is_json_nullable_v<T>) {
        if (val.has_value()) {
            encode_value(w, val.value());
        } else {
            w.write_null();
        }
    } else if constexpr (is_json_kv_map_v<T>) {
        encode_kv_map(w, val.entries);
    } else if constexpr (is_loia_array_v<T> || is_span_v<T> || DynamicSequenceLike<T>) {
        using Elem = remove_cvref_t<typename T::value_type>;
        w.begin_array();
        if constexpr (JsonStructLike<Elem>) {
            const JsonObjectDesc &elem_desc = struct_object_desc<Elem, StructDescMode::Encode>();
            for (const auto &elem : val) {
                encode_object(w, elem_desc, &elem);
            }
        } else {
            for (const auto &elem : val) {
                encode_value(w, elem);
            }
        }
        w.end_array();
    } else if constexpr (Enum<T>) {
        static_assert(HasJsonEnum<T>, "enum type requires a loia::JsonEnum<E> or loia::JsonCodec<E> specialization");
        constexpr const auto &table = JsonEnum<T>::table;
        using KeyT = remove_cvref_t<decltype(table[0].first)>;
        for (const auto &entry : table) {
            if (entry.second == val) {
                if constexpr (ConvertibleTo<KeyT, StrView>) {
                    w.write_string(StrView(entry.first));
                } else {
                    encode_value(w, entry.first);
                }
                return;
            }
        }
        detail::debug_assert(false);
        w.write_null();
    } else if constexpr (VariantLike<T>) {
        constexpr usize N = VariantTraits<T>::count;
        if constexpr (HasMetaTag<T>) {
            encode_tagged_variant(w, val, MakeIndexSeq<N>{});
        } else if constexpr (HasMetaByKind<T>) {
            encode_plain_variant(w, val, MakeIndexSeq<N>{});
        } else {
            static_assert(always_false_v<T>, "variant type requires loia::JsonMeta<V>::tag or loia::JsonMeta<V>::by_kind = true");
        }
    } else if constexpr (JsonStructLike<T>) {
        encode_object(w, struct_object_desc<T, StructDescMode::Encode>(), &val);
    } else {
        static_assert(always_false_v<T>, "unsupported type for JSON reflection: must be a reflectable aggregate, or specialize "
                                         "loia::JsonMeta<T>::fields or loia::JsonCodec<T>");
    }
}

template <class T>
Json encode_value_dom(const T &val) {
    if constexpr (HasJsonCodec<T>) {
        if constexpr (HasJsonCodecWriteDom<T>) {
            return JsonCodec<T>::write_dom(val);
        } else if constexpr (HasJsonCodecWrite<T>) {
            JsonWriter w;
            JsonCodec<T>::write(w, val);
            auto parsed = parse_json(w.view());
            return parsed ? loia::move(*parsed) : Json(nullptr);
        } else {
            static_assert(always_false_v<T>, "loia::JsonCodec<T> must define write or write_dom to encode");
            return Json(nullptr);
        }
    } else if constexpr (SameAs<T, nullptr_t>) {
        return Json(nullptr);
    } else if constexpr (SameAs<T, bool>) {
        return Json(val);
    } else if constexpr (JsonInteger<T>) {
        if constexpr (SignedIntegral<T>) {
            return Json(static_cast<i64>(val));
        } else {
            return Json(static_cast<u64>(val));
        }
    } else if constexpr (FloatingPoint<T>) {
        const f64 d = static_cast<f64>(val);
        return __builtin_isfinite(d) ? Json(d) : Json(nullptr);
    } else if constexpr (SameAs<T, String> || SameAs<T, StrView> || StdStringLike<T>) {
        return Json(as_str_view(val));
    } else if constexpr (SameAs<T, Json>) {
        return val;
    } else if constexpr (SameAs<T, JsonRaw>) {
        if (val.json.empty()) return Json(nullptr);
        auto parsed = parse_json(val.json.view());
        return parsed ? loia::move(*parsed) : Json(nullptr);
    } else if constexpr (OptionalLike<T>) {
        return val.has_value() ? encode_value_dom(*val) : Json(nullptr);
    } else if constexpr (is_json_nullable_v<T>) {
        return val.has_value() ? encode_value_dom(val.value()) : Json(nullptr);
    } else if constexpr (is_json_kv_map_v<T>) {
        return encode_kv_map_dom(val.entries);
    } else if constexpr (is_loia_array_v<T> || is_span_v<T> || DynamicSequenceLike<T>) {
        JsonArray arr;
        arr.reserve(static_cast<usize>(val.size()));
        for (const auto &elem : val) {
            arr.push_back(encode_value_dom(elem));
        }
        return Json(loia::move(arr));
    } else if constexpr (Enum<T>) {
        static_assert(HasJsonEnum<T>, "enum type requires a loia::JsonEnum<E> or loia::JsonCodec<E> specialization");
        constexpr const auto &table = JsonEnum<T>::table;
        using KeyT = remove_cvref_t<decltype(table[0].first)>;
        for (const auto &entry : table) {
            if (entry.second == val) {
                if constexpr (ConvertibleTo<KeyT, StrView>) {
                    return Json(StrView(entry.first));
                } else {
                    return encode_value_dom(entry.first);
                }
            }
        }
        detail::debug_assert(false);
        return Json(nullptr);
    } else if constexpr (VariantLike<T>) {
        constexpr usize N = VariantTraits<T>::count;
        if constexpr (HasMetaTag<T>) {
            return encode_tagged_variant_dom(val, MakeIndexSeq<N>{});
        } else if constexpr (HasMetaByKind<T>) {
            return encode_plain_variant_dom(val, MakeIndexSeq<N>{});
        } else {
            static_assert(always_false_v<T>, "variant type requires loia::JsonMeta<V>::tag or loia::JsonMeta<V>::by_kind = true");
            return Json(nullptr);
        }
    } else if constexpr (JsonStructLike<T>) {
        return encode_struct_dom_impl(val, MakeIndexSeq<struct_raw_field_count<T>()>{});
    } else {
        static_assert(always_false_v<T>, "unsupported type for JSON reflection: must be a reflectable aggregate, or specialize "
                                         "loia::JsonMeta<T>::fields or loia::JsonCodec<T>");
        return Json(nullptr);
    }
}

} // namespace detail

template <class T>
[[nodiscard]] Expected<T, JsonDecodeError> from_json(StrView text, JsonReadOptions opts = {}) {
    JsonReader reader(text, opts);
    T value{};
    JsonDecodeError err{};
    if (!detail::decode_value_text(reader, value, err)) {
        detail::copy_reader_error(reader, err);
        return Unexpected(loia::move(err));
    }
    if (!reader.expect_eof()) {
        detail::copy_reader_error(reader, err);
        return Unexpected(loia::move(err));
    }
    return value;
}

template <class T>
[[nodiscard]] Expected<T, JsonDecodeError> from_json_dom(JsonRef value) {
    T out{};
    JsonDecodeError err{};
    if (!detail::decode_value_dom(value, out, err)) {
        if (!err) detail::set_decode_error(err, JsonErrorCode::InvalidSyntax, 0, "JSON DOM decode failed");
        return Unexpected(loia::move(err));
    }
    return out;
}

template <class T, class J>
    requires SameAs<remove_cvref_t<J>, Json>
[[nodiscard]] Expected<T, JsonDecodeError> from_json_dom(J &&value) {
    return from_json_dom<T>(JsonRef(static_cast<const Json &>(value)));
}

template <class T>
void to_json(JsonWriter &writer, const T &value) {
    detail::encode_value(writer, value);
}

template <class T>
[[nodiscard]] String to_json(const T &value, JsonWriteOptions opts = {}) {
    JsonWriter writer(opts);
    to_json(writer, value);
    return writer.take();
}

template <class T>
[[nodiscard]] Json to_json_dom(const T &value) {
    return detail::encode_value_dom(value);
}

} // namespace loia
