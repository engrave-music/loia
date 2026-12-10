// Deliberately imports ONLY loia.json_meta (and its core/text/seq vocabulary) —
// zero loia.json, zero loia.reflect, and zero std headers.
export module loia.test_json_meta_model;

export import loia.core;
export import loia.text;
export import loia.containers.seq;
export import loia.json_meta;

export namespace json_meta_standalone {

enum class Priority : loia::u8 { Low = 1, Medium = 2, High = 3 };

struct EmptyMarker {
    bool operator==(const EmptyMarker &) const noexcept = default;
};

struct Item {
    loia::i32 item_id = 0;
    loia::String display_name{};
    loia::Optional<loia::String> remark{};

    bool operator==(const Item &) const noexcept = default;
};

struct Envelope {
    Priority priority = Priority::Low;
    loia::Optional<Item> primary{};
    loia::Vec<Item> extras{};
    loia::Optional<EmptyMarker> marker{};
    loia::JsonNullable<loia::i32> revision{};
    loia::JsonRaw opaque{};
    loia::JsonKvMap<loia::i32> scores{};

    bool operator==(const Envelope &) const noexcept = default;
};

// Non-standard-layout struct (mixed public/private access) with explicit JsonMeta<T>::fields.
struct MixedAccessBox {
public:
    loia::i32 count = 0;
    loia::String tag{};

    constexpr MixedAccessBox() noexcept = default;

    constexpr MixedAccessBox(loia::i32 c, loia::String t, loia::i32 secret) noexcept : count(c), tag(loia::move(t)), secret_(secret) {}

    [[nodiscard]] constexpr loia::i32 secret() const noexcept { return secret_; }

    bool operator==(const MixedAccessBox &o) const noexcept { return count == o.count && tag == o.tag && secret_ == o.secret_; }

private:
    loia::i32 secret_ = 7;
};

static_assert(!__is_standard_layout(MixedAccessBox));

struct MixedHost {
    loia::Optional<MixedAccessBox> opt_box{};
    loia::Vec<MixedAccessBox> boxes{};

    bool operator==(const MixedHost &) const noexcept = default;
};

// Defined in a separate TU that includes <loia/json_reflect.h>.
extern "C++" [[nodiscard]] int run_cross_tu_json_codec_checks() noexcept;

} // namespace json_meta_standalone

export namespace loia {

template <>
struct JsonEnum<json_meta_standalone::Priority> {
    using P = json_meta_standalone::Priority;
    static constexpr Array<Pair<StrView, P>, 3> table{{
        {"low", P::Low},
        {"medium", P::Medium},
        {"high", P::High},
    }};
};

template <>
struct JsonMeta<json_meta_standalone::Item> {
    using T = json_meta_standalone::Item;
    static constexpr auto rename = JsonCase::Camel;
    static constexpr auto null_policy = JsonNullPolicy::Reject;
    static constexpr auto fields =
        json_fields(json_field(&T::item_id, json_range(1, 1000)), json_field(&T::display_name, json_non_empty, json_max_chars(32)),
                    json_field(&T::remark, json_key("note"), json_emit_null));
};

template <>
struct JsonMeta<json_meta_standalone::Envelope> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr auto unknown = JsonUnknownPolicy::Error;
};

template <>
struct JsonMeta<json_meta_standalone::MixedAccessBox> {
    using T = json_meta_standalone::MixedAccessBox;
    static constexpr auto fields = json_fields(json_field(&T::count, json_key("count")), json_field(&T::tag, json_key("tag")));
};

template <>
struct JsonMeta<json_meta_standalone::MixedHost> {
    static constexpr auto rename = JsonCase::Camel;
};

} // namespace loia
