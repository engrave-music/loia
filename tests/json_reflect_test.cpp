#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <loia/macros/test.h>

import loia;
import loia.reflect;
import loia.test;

namespace reflect_link_test {

struct SharedLinkRecord {
    loia::String label{};
    loia::i32 count = 0;
    loia::Optional<loia::f64> weight{};

    bool operator==(const SharedLinkRecord &) const = default;
};

loia::StrView tu2_field_name_0() noexcept;
loia::StrView tu2_field_name_1() noexcept;
const loia::Array<loia::StrView, 3> *tu2_field_names_ptr() noexcept;
loia::String tu2_encode_shared(const SharedLinkRecord &rec);
loia::Expected<SharedLinkRecord, loia::JsonDecodeError> tu2_decode_shared(loia::StrView text);
loia::Json tu2_encode_shared_dom(const SharedLinkRecord &rec);
loia::Expected<SharedLinkRecord, loia::JsonDecodeError> tu2_decode_shared_dom(loia::JsonRef ref);

} // namespace reflect_link_test

namespace jrt {

struct EmptyStruct {
    bool operator==(const EmptyStruct &) const = default;
};

struct NonConstexprAgg {
    NonConstexprAgg() {}

    int x = 0;
};

struct BitFieldStruct {
    int a : 3 = 0;
    int b : 5 = 0;
};

struct RefMemberStruct {
    int &r;
};

struct DefaultRefMemberStruct {
    static inline int global_x = 0;
    int &r = global_x;
};

union TestUnion {
    int a;
    double b;
};

struct Point {
    loia::i32 x = 0;
    loia::i32 y = 0;

    bool operator==(const Point &) const = default;
};

struct NestedStruct {
    loia::String name{};
    Point origin{};
    loia::Array<loia::i32, 3> rgb{};

    bool operator==(const NestedStruct &) const = default;
};

struct BaseContainersDoc {
    bool active = false;
    loia::i8 tiny_s = 0;
    loia::u8 tiny_u = 0;
    loia::i32 count = 0;
    loia::u64 big = 0;
    loia::f32 ratio = 0.0f;
    loia::f64 score = 0.0;
    loia::String title{};
    loia::Vec<Point> points{};
    loia::SmallVec<loia::i32, 4> nums{};
    loia::Array<loia::i32, 2> pair_arr{};
    loia::Optional<loia::String> subtitle{};
    loia::JsonNullable<loia::i32> patch_id{};
    loia::Json extra{};
    loia::JsonRaw raw_payload{};
    loia::JsonKvMap<loia::i32> ordered_scores{};

    bool operator==(const BaseContainersDoc &) const = default;
};

struct StdContainersDoc {
    std::string name{};
    std::vector<int> values{};
    std::optional<std::string> tag{};
    std::vector<std::pair<std::string, int>> meta{};

    bool operator==(const StdContainersDoc &) const = default;
};

struct TreeNode {
    loia::String name{};
    std::vector<TreeNode> children{};

    bool operator==(const TreeNode &) const = default;
};

class PrivateRecord {
    loia::i32 id_ = 0;
    loia::String label_{"default-label"};

    friend struct loia::JsonMeta<PrivateRecord>;

public:
    PrivateRecord() = default;

    PrivateRecord(loia::i32 id, loia::String label) : id_(id), label_(loia::move(label)) {}

    loia::i32 id() const noexcept { return id_; }

    loia::StrView label() const noexcept { return label_.view(); }

    bool operator==(const PrivateRecord &) const = default;
};

struct CamelAndMods {
    loia::i32 line_order = 0;
    bool default_ = false;
    loia::String class_{};
    loia::i32 renamed_field = 0;
    loia::i32 with_default = 42;
    loia::Optional<loia::i32> opt_omit{};
    loia::Optional<loia::i32> opt_null{};
    loia::i32 skipped_cache = 99;

    bool operator==(const CamelAndMods &) const = default;
};

struct PolicyKeepAndSkip {
    loia::i32 a = 10;
    loia::i32 b = 25;

    bool operator==(const PolicyKeepAndSkip &) const = default;
};

struct PolicyIgnoreKeys {
    loia::i32 value = 0;

    bool operator==(const PolicyIgnoreKeys &) const = default;
};

struct MergeProbeInner {
    loia::Optional<loia::i32> first{};
    loia::Optional<loia::i32> second{};

    bool operator==(const MergeProbeInner &) const = default;
};

struct PolicyDupLastWins {
    loia::i32 x = 0;
    loia::Vec<loia::i32> list{};
    MergeProbeInner nested{};
    loia::Vec<loia::Pair<loia::String, loia::i32>> kv{};

    bool operator==(const PolicyDupLastWins &) const = default;
};

struct PolicySorted {
    loia::i32 zebra = 1;
    loia::i32 alpha = 2;
    loia::i32 middle = 3;

    bool operator==(const PolicySorted &) const = default;
};

struct PolicyUnsorted {
    loia::i32 zebra = 1;
    loia::i32 alpha = 2;
    loia::i32 middle = 3;

    bool operator==(const PolicyUnsorted &) const = default;
};

struct PolicyEmitNullAll {
    loia::Optional<loia::i32> a{};
    loia::Optional<loia::String> b{};

    bool operator==(const PolicyEmitNullAll &) const = default;
};

struct ConstTagEvent {
    loia::i32 tick = 0;
    loia::String label{};

    bool operator==(const ConstTagEvent &) const = default;
};

struct WriteOnlyViewDoc {
    loia::StrView key{};
    loia::Span<const loia::i32> vals{};
    loia::i32 tail = 0;
};

struct ItemCount {
    loia::i32 count = 0;
    bool operator==(const ItemCount &) const = default;
};

struct OuterItems {
    loia::Vec<ItemCount> items{};
    bool operator==(const OuterItems &) const = default;
};

enum class Color : loia::u8 { Red, Green, Blue };

enum class NoteDur : loia::i32 { Whole = 1, Half = 2, Quarter = 4, Eighth = 8 };

enum class BigMask : loia::u64 { Zero = 0, AllBits = ~loia::u64{0} };

struct EnumHolder {
    Color color = Color::Red;
    NoteDur dur = NoteDur::Quarter;
    BigMask mask = BigMask::Zero;

    bool operator==(const EnumHolder &) const = default;
};

// Tagged union without const_tag on alternatives.
struct Cat {
    loia::String name{};
    bool operator==(const Cat &) const = default;
};

struct Dog {
    loia::i32 age = 0;
    bool operator==(const Dog &) const = default;
};

using Pet = std::variant<Cat, Dog>;

struct LastWinsCat {
    loia::String name{};
    bool operator==(const LastWinsCat &) const = default;
};

struct LastWinsDog {
    loia::i32 age = 0;
    bool operator==(const LastWinsDog &) const = default;
};

using LastWinsPet = std::variant<LastWinsCat, LastWinsDog>;

// Tagged union with const_tag on alternatives.
struct NoteEvent {
    loia::i32 pitch = 60;
    bool operator==(const NoteEvent &) const = default;
};

struct RestEvent {
    loia::i32 duration = 4;
    bool operator==(const RestEvent &) const = default;
};

using ScoreEvent = std::variant<NoteEvent, RestEvent>;

struct LastWinsNoteEvent {
    loia::i32 pitch = 60;
    bool operator==(const LastWinsNoteEvent &) const = default;
};

struct LastWinsRestEvent {
    loia::i32 duration = 4;
    bool operator==(const LastWinsRestEvent &) const = default;
};

using LastWinsScoreEvent = std::variant<LastWinsNoteEvent, LastWinsRestEvent>;

// Tagged union with untagged default alternative.
struct SpecialOp {
    loia::String code{};
    bool operator==(const SpecialOp &) const = default;
};

struct PlainOp {
    loia::i32 count = 0;
    bool operator==(const PlainOp &) const = default;
};

using AnyOp = std::variant<SpecialOp, PlainOp>;

struct DefaultAltA {
    loia::String name{};
    bool operator==(const DefaultAltA &) const = default;
};

struct DefaultAltB {
    loia::i32 id = 0;
    bool operator==(const DefaultAltB &) const = default;
};

using DefaultTaggedUnion = std::variant<DefaultAltA, DefaultAltB>;

struct ShortAltA {
    loia::String code{};
    bool operator==(const ShortAltA &) const = default;
};

struct ShortAltB {
    loia::i32 val = 0;
    bool operator==(const ShortAltB &) const = default;
};

using ShortTagUnion = std::variant<ShortAltA, ShortAltB>;

struct OpEnvelope {
    loia::Vec<AnyOp> ops{};

    bool operator==(const OpEnvelope &other) const {
        if (ops.size() != other.ops.size()) return false;
        for (loia::usize i = 0; i < ops.size(); ++i) {
            if (!(ops[i] == other.ops[i])) return false;
        }
        return true;
    }
};

// Custom JsonCodec leaf types.
struct Fraction {
    loia::i32 num = 0;
    loia::i32 den = 1;

    bool operator==(const Fraction &) const = default;
};

struct Meter {
    Fraction signature{};
    bool operator==(const Meter &) const = default;
};

// Decode-only codecs exercising symmetric read <-> read_dom fallback without write.
struct TextOnlyLeaf {
    loia::i32 v = 0;
    bool operator==(const TextOnlyLeaf &) const = default;
};

struct DomOnlyLeaf {
    loia::i32 v = 0;
    bool operator==(const DomOnlyLeaf &) const = default;
};

struct DecodeOnlyEnvelope {
    TextOnlyLeaf from_text{};
    DomOnlyLeaf from_dom{};

    bool operator==(const DecodeOnlyEnvelope &) const = default;
};

// Untagged by_kind variants.
using StrOrInt = std::variant<loia::String, loia::i32>;
using StrOrDouble = std::variant<loia::String, loia::f64>;
using FractionOrInt = std::variant<Fraction, loia::i32>;
using MultiKind = std::variant<bool, loia::f64, loia::String, loia::Vec<loia::i32>, Point>;

// KV-map fields via json_kv_map modifier (direct, Optional, and JsonNullable).
struct KvMapHolder {
    loia::Vec<loia::Pair<loia::String, loia::i32>> base_map{};
    std::vector<std::pair<std::string, loia::i32>> std_map{};
    std::optional<std::vector<std::pair<std::string, loia::i32>>> opt_std_map{};
    loia::JsonNullable<loia::Vec<loia::Pair<loia::String, loia::i32>>> nullable_base_map{};

    bool operator==(const KvMapHolder &) const = default;
};

// Constraints & cross-field validate.
struct ConstrainedConfig {
    loia::i32 min_val = 0;
    loia::i32 max_val = 10;
    loia::u8 level = 1;
    loia::f64 gain = 0.0;
    loia::String title{};
    loia::Vec<loia::i32> tags{};
    loia::String code{};
    loia::i32 even_num = 0;
    loia::Optional<loia::i32> opt_percent{};
    loia::Optional<loia::String> opt_note{};
    loia::JsonNullable<loia::i32> nullable_rank{};

    bool operator==(const ConstrainedConfig &) const = default;
};

struct StrictNullDoc {
    loia::Optional<bool> flag{};
    loia::Optional<loia::i32> count{};
    loia::Optional<loia::i64> big{};
    loia::Optional<loia::u32> ucount{};
    loia::Optional<loia::u64> ubig{};
    loia::Optional<loia::f32> ratio_f32{};
    loia::Optional<loia::f64> ratio{};
    loia::Optional<loia::String> label{};
    loia::Optional<Point> pt{};
    loia::Optional<loia::Vec<loia::i32>> nums{};
    loia::Optional<Fraction> frac{};
    std::optional<std::string> std_label{};
    std::optional<int> std_num{};
    loia::Optional<loia::Vec<loia::Pair<loia::String, loia::i32>>> kv{};
    loia::Optional<loia::Json> j{};
    loia::Optional<loia::JsonRaw> raw{};
    loia::JsonNullable<loia::i32> nullable_val{};
    loia::JsonNullable<loia::Json> nullable_json{};

    bool operator==(const StrictNullDoc &) const = default;
};

struct StrictNullParent {
    loia::Optional<StrictNullDoc> child{};

    bool operator==(const StrictNullParent &other) const {
        if (child.has_value() != other.child.has_value()) return false;
        return !child.has_value() || (*child == *other.child);
    }
};

struct PerFieldNullDoc {
    loia::Optional<loia::i32> strict_i32{};
    loia::Optional<loia::i32> loose_i32{};
    loia::Optional<loia::String> strict_str{};
    loia::Optional<bool> strict_bool{};
    loia::Optional<loia::Vec<loia::i32>> strict_vec{};
    loia::Optional<Point> strict_pt{};
    loia::Optional<Fraction> strict_frac{};
    std::optional<int> strict_std_opt{};
    loia::Optional<loia::i32> strict_ranged{};
    loia::Optional<loia::Json> strict_json{};
    loia::JsonNullable<loia::String> nullable_str{};

    bool operator==(const PerFieldNullDoc &) const = default;
};

} // namespace jrt

namespace loia {

template <>
struct JsonMeta<jrt::StdContainersDoc> {
    static constexpr auto fields = loia::json_fields(loia::json_field(&jrt::StdContainersDoc::meta, loia::json_kv_map));
};

template <>
struct JsonMeta<jrt::PrivateRecord> {
    static constexpr auto fields =
        loia::json_fields(loia::json_field(&jrt::PrivateRecord::id_, loia::json_key("id")),
                          loia::json_field(&jrt::PrivateRecord::label_, loia::json_key("label"), loia::json_default));
};

template <>
struct JsonMeta<jrt::CamelAndMods> {
    static constexpr auto rename = loia::JsonCase::Camel;
    static constexpr auto fields = loia::json_fields(loia::json_field(&jrt::CamelAndMods::renamed_field, loia::json_key("wireName")),
                                                     loia::json_field(&jrt::CamelAndMods::with_default, loia::json_default),
                                                     loia::json_field(&jrt::CamelAndMods::opt_null, loia::json_emit_null),
                                                     loia::json_field(&jrt::CamelAndMods::skipped_cache, loia::json_skip));
};

template <>
struct JsonMeta<jrt::PolicyKeepAndSkip> {
    static constexpr auto missing = loia::JsonMissingPolicy::Keep;
    static constexpr auto unknown = loia::JsonUnknownPolicy::Skip;
};

template <>
struct JsonMeta<jrt::PolicyIgnoreKeys> {
    static constexpr auto ignore = loia::Array<loia::StrView, 2>{"_c", "_x"};
};

template <>
struct JsonMeta<jrt::PolicyDupLastWins> {
    static constexpr auto duplicate = loia::JsonDuplicatePolicy::LastWins;
    static constexpr auto fields = loia::json_fields(loia::json_field(&jrt::PolicyDupLastWins::nested, loia::json_default),
                                                     loia::json_field(&jrt::PolicyDupLastWins::kv, loia::json_default, loia::json_kv_map));
};

template <>
struct JsonMeta<jrt::PolicySorted> {
    static constexpr auto order = loia::JsonFieldOrder::Sorted;
};

template <>
struct JsonMeta<jrt::PolicyEmitNullAll> {
    static constexpr bool emit_null_optionals = true;
};

template <>
struct JsonMeta<jrt::ConstTagEvent> {
    static constexpr auto const_tag = loia::Pair<loia::StrView, loia::StrView>{"type", "event"};
};

template <>
struct JsonEnum<jrt::Color> {
    static constexpr auto table = loia::Array{
        loia::Pair{loia::StrView("red"), jrt::Color::Red},
        loia::Pair{loia::StrView("green"), jrt::Color::Green},
        loia::Pair{loia::StrView("blue"), jrt::Color::Blue},
    };
};

template <>
struct JsonEnum<jrt::NoteDur> {
    static constexpr auto table = loia::Array{
        loia::Pair{loia::i64(1), jrt::NoteDur::Whole},
        loia::Pair{loia::i64(2), jrt::NoteDur::Half},
        loia::Pair{loia::i64(4), jrt::NoteDur::Quarter},
        loia::Pair{loia::i64(8), jrt::NoteDur::Eighth},
    };
};

template <>
struct JsonEnum<jrt::BigMask> {
    static constexpr auto table = loia::Array{
        loia::Pair{loia::u64(0), jrt::BigMask::Zero},
        loia::Pair{~loia::u64{0}, jrt::BigMask::AllBits},
    };
};

template <>
struct JsonMeta<jrt::Pet> {
    static constexpr auto tag = loia::json_tag("kind", loia::Array<loia::StrView, 2>{"cat", "dog"});
};

template <>
struct JsonMeta<jrt::LastWinsPet> {
    static constexpr auto tag = loia::json_tag("kind", loia::Array<loia::StrView, 2>{"cat", "dog"});
    static constexpr auto duplicate = loia::JsonDuplicatePolicy::LastWins;
};

template <>
struct JsonMeta<jrt::NoteEvent> {
    static constexpr auto const_tag = loia::Pair<loia::StrView, loia::StrView>{"type", "note"};
};

template <>
struct JsonMeta<jrt::RestEvent> {
    static constexpr auto const_tag = loia::Pair<loia::StrView, loia::StrView>{"type", "rest"};
};

template <>
struct JsonMeta<jrt::ScoreEvent> {
    static constexpr auto tag = loia::json_tag("type", loia::Array<loia::StrView, 2>{"note", "rest"});
};

template <>
struct JsonMeta<jrt::LastWinsNoteEvent> {
    static constexpr auto const_tag = loia::Pair<loia::StrView, loia::StrView>{"type", "note"};
};

template <>
struct JsonMeta<jrt::LastWinsRestEvent> {
    static constexpr auto const_tag = loia::Pair<loia::StrView, loia::StrView>{"type", "rest"};
};

template <>
struct JsonMeta<jrt::LastWinsScoreEvent> {
    static constexpr auto tag = loia::json_tag("type", loia::Array<loia::StrView, 2>{"note", "rest"});
    static constexpr auto duplicate = loia::JsonDuplicatePolicy::LastWins;
};

template <>
struct JsonMeta<jrt::AnyOp> {
    static constexpr auto tag = loia::json_tag("type", loia::Array<loia::StrView, 2>{"special", ""}, loia::usize(1));
};

template <>
struct JsonMeta<jrt::DefaultTaggedUnion> {
    static constexpr auto tag = loia::json_tag("type", loia::Array<loia::StrView, 2>{"a", "b"}, loia::usize(0));
};

template <>
struct JsonMeta<jrt::ShortTagUnion> {
    static constexpr auto tag = loia::json_tag("type", loia::Array<loia::StrView, 1>{"special"}, loia::usize(1));
};

template <>
struct JsonMeta<jrt::StrOrInt> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::StrOrDouble> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::FractionOrInt> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::MultiKind> {
    static constexpr bool by_kind = true;
};

template <>
struct JsonMeta<jrt::KvMapHolder> {
    static constexpr auto fields = loia::json_fields(loia::json_field(&jrt::KvMapHolder::base_map, loia::json_kv_map),
                                                     loia::json_field(&jrt::KvMapHolder::std_map, loia::json_kv_map),
                                                     loia::json_field(&jrt::KvMapHolder::opt_std_map, loia::json_kv_map),
                                                     loia::json_field(&jrt::KvMapHolder::nullable_base_map, loia::json_kv_map));
};

template <>
struct JsonCodec<jrt::Fraction> {
    static constexpr auto json_kind_mask = loia::JsonKindMask::String;

    static bool parse_str(loia::StrView sv, jrt::Fraction &out, loia::usize err_offset, loia::JsonDecodeError &err) {
        const loia::Optional<loia::usize> slash = sv.find('/');
        if (!slash.has_value() || *slash == 0 || *slash + 1 >= sv.size()) {
            err.code = loia::JsonErrorCode::ConstraintViolated;
            err.offset = err_offset;
            err.detail.assign("fraction must be formatted as num/den");
            return false;
        }
        auto parse_i32 = [](loia::StrView part, loia::i32 &dst) -> bool {
            if (part.empty()) return false;
            bool neg = false;
            loia::usize i = 0;
            if (part[0] == '-') {
                neg = true;
                i = 1;
            }
            if (i >= part.size()) return false;
            loia::i64 acc = 0;
            for (; i < part.size(); ++i) {
                if (part[i] < '0' || part[i] > '9') return false;
                acc = acc * 10 + (part[i] - '0');
                if (acc > 1000000) return false;
            }
            dst = static_cast<loia::i32>(neg ? -acc : acc);
            return true;
        };
        loia::i32 n = 0;
        loia::i32 d = 0;
        if (!parse_i32(sv.substr(0, *slash), n) || !parse_i32(sv.substr(*slash + 1), d)) {
            err.code = loia::JsonErrorCode::ConstraintViolated;
            err.offset = err_offset;
            err.detail.assign("invalid fraction integers");
            return false;
        }
        if (d <= 0) {
            err.code = loia::JsonErrorCode::ConstraintViolated;
            err.offset = err_offset;
            err.detail.assign("fraction denominator must be positive");
            return false;
        }
        out = jrt::Fraction{n, d};
        return true;
    }

    static bool read(loia::JsonReader &r, jrt::Fraction &out, loia::JsonDecodeError &err) {
        r.skip_ws();
        const loia::usize start = r.offset();
        loia::String s;
        if (!r.read_string(s)) return false;
        return parse_str(s.view(), out, start, err);
    }

    static bool read_dom(loia::JsonRef ref, jrt::Fraction &out, loia::JsonDecodeError &err) {
        const auto s = ref.try_str();
        if (!s) {
            err.code = loia::JsonErrorCode::ExpectedString;
            err.offset = 0;
            err.detail.assign("expected fraction string");
            return false;
        }
        return parse_str(*s, out, 0, err);
    }

    static void write(loia::JsonWriter &w, const jrt::Fraction &val) { w.write_string(loia::format("{}/{}", val.num, val.den).view()); }
};

template <>
struct JsonCodec<jrt::TextOnlyLeaf> {
    static bool read(loia::JsonReader &r, jrt::TextOnlyLeaf &out, loia::JsonDecodeError &) {
        loia::i32 n = 0;
        if (!r.read_int(n)) return false;
        out.v = n * 10;
        return true;
    }
};

template <>
struct JsonCodec<jrt::DomOnlyLeaf> {
    static bool read_dom(loia::JsonRef ref, jrt::DomOnlyLeaf &out, loia::JsonDecodeError &err) {
        const auto n = ref.try_int<loia::i32>();
        if (!n) {
            err.code = loia::JsonErrorCode::ExpectedInt;
            err.detail.assign("expected int for DomOnlyLeaf");
            return false;
        }
        out.v = *n + 100;
        return true;
    }
};

template <>
struct JsonMeta<jrt::ConstrainedConfig> {
    static constexpr auto fields = loia::json_fields(
        loia::json_field(&jrt::ConstrainedConfig::level, loia::json_range(1, 10)),
        loia::json_field(&jrt::ConstrainedConfig::gain, loia::json_range(-12.5, 12.5)),
        loia::json_field(&jrt::ConstrainedConfig::title, loia::json_non_empty, loia::json_max_chars(4)),
        loia::json_field(&jrt::ConstrainedConfig::tags, loia::json_non_empty),
        loia::json_field(&jrt::ConstrainedConfig::code, loia::json_check([](const loia::String &s) -> loia::String {
            if (s.starts_with("EN-")) return loia::String{};
            // Intentionally > 23 bytes to exercise heap-allocated temporary return value lifetime.
            return loia::format("code '{}' must start with EN- prefix (heap-allocated diagnostic)", s.view());
        })),
        loia::json_field(&jrt::ConstrainedConfig::even_num, loia::json_check([](const loia::i32 &v) -> bool { return (v % 2) == 0; })),
        loia::json_field(&jrt::ConstrainedConfig::opt_percent, loia::json_range(0, 100)),
        loia::json_field(&jrt::ConstrainedConfig::opt_note, loia::json_non_empty, loia::json_max_chars(2)),
        loia::json_field(&jrt::ConstrainedConfig::nullable_rank, loia::json_range(1, 5)));

    static bool validate(const jrt::ConstrainedConfig &cfg, loia::JsonDecodeError &err) {
        if (cfg.min_val > cfg.max_val) {
            err.code = loia::JsonErrorCode::ConstraintViolated;
            err.detail.assign("min_val must be <= max_val");
            return false;
        }
        return true;
    }
};

template <>
struct JsonMeta<jrt::StrictNullDoc> {
    static constexpr auto null_policy = loia::JsonNullPolicy::Reject;
    static constexpr auto fields = loia::json_fields(loia::json_field(&jrt::StrictNullDoc::kv, loia::json_kv_map));
};

template <>
struct JsonMeta<jrt::StrictNullParent> {
    static constexpr auto null_policy = loia::JsonNullPolicy::Reject;
};

template <>
struct JsonMeta<jrt::PerFieldNullDoc> {
    static constexpr auto fields =
        loia::json_fields(loia::json_field(&jrt::PerFieldNullDoc::strict_i32, loia::json_reject_null),
                          loia::json_field(&jrt::PerFieldNullDoc::strict_str, loia::json_reject_null),
                          loia::json_field(&jrt::PerFieldNullDoc::strict_bool, loia::json_reject_null),
                          loia::json_field(&jrt::PerFieldNullDoc::strict_vec, loia::json_reject_null),
                          loia::json_field(&jrt::PerFieldNullDoc::strict_pt, loia::json_reject_null),
                          loia::json_field(&jrt::PerFieldNullDoc::strict_frac, loia::json_reject_null),
                          loia::json_field(&jrt::PerFieldNullDoc::strict_std_opt, loia::json_reject_null),
                          loia::json_field(&jrt::PerFieldNullDoc::strict_ranged, loia::json_reject_null, loia::json_range(1, 10)),
                          loia::json_field(&jrt::PerFieldNullDoc::strict_json, loia::json_reject_null));
};

} // namespace loia

namespace {

// Static reflection checks (including negative checks for bit-fields and reference members).
static_assert(loia::reflect::ReflectableAggregate<jrt::EmptyStruct>);
static_assert(loia::reflect::ConstexprExemplar<jrt::EmptyStruct>);
static_assert(loia::reflect::field_count<jrt::EmptyStruct> == 0);
static_assert(loia::reflect::field_names<jrt::EmptyStruct>().empty());

static_assert(!loia::reflect::ConstexprExemplar<jrt::NonConstexprAgg>);
static_assert(!loia::reflect::ReflectableAggregate<jrt::BitFieldStruct>);
static_assert(!loia::reflect::ConstexprExemplar<jrt::BitFieldStruct>);
static_assert(!loia::reflect::ReflectableAggregate<jrt::RefMemberStruct>);
static_assert(!loia::reflect::ConstexprExemplar<jrt::RefMemberStruct>);
static_assert(!loia::reflect::ReflectableAggregate<jrt::DefaultRefMemberStruct>);
static_assert(!loia::reflect::ConstexprExemplar<jrt::DefaultRefMemberStruct>);
static_assert(!loia::reflect::AggregateClass<jrt::TestUnion>);
static_assert(!loia::reflect::AggregateClass<int[4]>);
static_assert(!loia::reflect::AggregateClass<int>);

static_assert(loia::reflect::ConstexprExemplar<jrt::NestedStruct>);
static_assert(loia::reflect::field_count<jrt::NestedStruct> == 3);
static_assert(loia::reflect::field_name<jrt::NestedStruct, 0>() == "name");
static_assert(loia::reflect::field_name<jrt::NestedStruct, 1>() == "origin");
static_assert(loia::reflect::field_name<jrt::NestedStruct, 2>() == "rgb");
static_assert(loia::reflect::field_index_of(&jrt::NestedStruct::origin) == 1);

static_assert(loia::reflect::ConstexprExemplar<jrt::BaseContainersDoc>);
static_assert(loia::reflect::ConstexprExemplar<jrt::StdContainersDoc>);

// by_kind disjointness checks: int and double share JSON Number kind -> rejected!
static_assert(!loia::detail::verify_by_kind_disjoint<std::variant<loia::i32, loia::f64>>());
static_assert(loia::detail::verify_by_kind_disjoint<jrt::StrOrInt>());
static_assert(loia::detail::verify_by_kind_disjoint<jrt::StrOrDouble>());
static_assert(loia::detail::verify_by_kind_disjoint<jrt::FractionOrInt>());
static_assert(loia::detail::verify_by_kind_disjoint<jrt::MultiKind>());

TEST("ReflectTest/FixedStrAndFieldEnumeration") {
    constexpr loia::FixedStr s("hello");
    static_assert(s.size() == 5);
    static_assert(!s.empty());
    static_assert(s.view() == "hello");
    CHECK(s.view() == "hello");

    jrt::NestedStruct ns{"box", jrt::Point{3, 4}, {10, 20, 30}};
    loia::Vec<loia::String> seen_names;
    loia::usize idx_sum = 0;
    loia::reflect::for_each_field(ns, [&](auto idx, loia::StrView name, auto &field) {
        seen_names.push_back(loia::String(name));
        idx_sum += static_cast<loia::usize>(idx);
        if constexpr (idx == 1) {
            field.x += 7;
        }
    });
    REQUIRE(seen_names.size() == 3u);
    CHECK(seen_names[0].view() == "name");
    CHECK(seen_names[1].view() == "origin");
    CHECK(seen_names[2].view() == "rgb");
    CHECK(idx_sum == 3u);
    CHECK(ns.origin.x == 10);

    const int visited = loia::reflect::visit_fields(ns.origin, [](int x, int y) { return x * 10 + y; });
    CHECK(visited == 104);

    jrt::EmptyStruct empty{};
    int calls = 0;
    loia::reflect::for_each_field(empty, [&](auto, loia::StrView, auto &) { ++calls; });
    CHECK(calls == 0);
    CHECK(loia::reflect::visit_fields(empty, []() { return 99; }) == 99);
}

TEST("ReflectTest/TwoTranslationUnitLinkage") {
    CHECK(reflect_link_test::tu2_field_name_0() == (loia::reflect::field_name<reflect_link_test::SharedLinkRecord, 0>()));
    CHECK(reflect_link_test::tu2_field_name_1() == (loia::reflect::field_name<reflect_link_test::SharedLinkRecord, 1>()));
    CHECK(reflect_link_test::tu2_field_names_ptr() == &loia::reflect::field_names<reflect_link_test::SharedLinkRecord>());

    reflect_link_test::SharedLinkRecord orig{loia::String("cross-tu"), 77, loia::Optional<loia::f64>(1.25)};
    const loia::String wire_tu1 = loia::to_json(orig);
    const loia::String wire_tu2 = reflect_link_test::tu2_encode_shared(orig);
    CHECK(wire_tu1.view() == wire_tu2.view());

    auto from_tu2 = reflect_link_test::tu2_decode_shared(wire_tu1.view());
    REQUIRE(from_tu2.has_value());
    CHECK(*from_tu2 == orig);

    auto from_tu1 = loia::from_json<reflect_link_test::SharedLinkRecord>(wire_tu2.view());
    REQUIRE(from_tu1.has_value());
    CHECK(*from_tu1 == orig);

    const loia::Json dom_tu2 = reflect_link_test::tu2_encode_shared_dom(orig);
    auto dom_back = loia::from_json_dom<reflect_link_test::SharedLinkRecord>(dom_tu2);
    REQUIRE(dom_back.has_value());
    CHECK(*dom_back == orig);

    const loia::Json dom_tu1 = loia::to_json_dom(orig);
    auto dom_back_tu2 = reflect_link_test::tu2_decode_shared_dom(dom_tu1);
    REQUIRE(dom_back_tu2.has_value());
    CHECK(*dom_back_tu2 == orig);
}

TEST("JsonReflectTest/BaseContainersRoundTripTextAndDom") {
    jrt::BaseContainersDoc doc;
    doc.active = true;
    doc.tiny_s = -42;
    doc.tiny_u = 250;
    doc.count = -123456;
    doc.big = 18000000000000000000ULL;
    doc.ratio = 0.5f;
    doc.score = 98.75;
    doc.title = "engrave";
    doc.points.push_back(jrt::Point{1, 2});
    doc.points.push_back(jrt::Point{-3, 4});
    doc.nums.push_back(10);
    doc.nums.push_back(20);
    doc.nums.push_back(30);
    doc.pair_arr = {7, 8};
    doc.subtitle.emplace("v0.5.0");
    doc.patch_id = loia::JsonNullable<loia::i32>::of(55);
    loia::JsonObject extra_obj;
    extra_obj.set("k", loia::Json("v"));
    doc.extra = loia::Json(loia::move(extra_obj));
    doc.raw_payload = loia::JsonRaw{loia::String("[1,true,\"raw\"]")};
    doc.ordered_scores.push_back(loia::String("z"), 1);
    doc.ordered_scores.push_back(loia::String("a"), 2);
    doc.ordered_scores.push_back(loia::String("m"), 3);

    const loia::String text = loia::to_json(doc);
    auto decoded = loia::from_json<jrt::BaseContainersDoc>(text.view());
    REQUIRE(decoded.has_value(), "{} at {}", decoded.error().detail.c_str(), decoded.error().path.c_str());
    CHECK(*decoded == doc);

    // Verify ordered KV map preserved exact insertion order.
    CHECK(text.view().find("\"ordered_scores\":{\"z\":1,\"a\":2,\"m\":3}").has_value());

    // DOM parity.
    const loia::Json dom = loia::to_json_dom(doc);
    auto from_dom = loia::from_json_dom<jrt::BaseContainersDoc>(dom);
    REQUIRE(from_dom.has_value(), "{}", from_dom.error().detail.c_str());
    CHECK(*from_dom == doc);
    CHECK(loia::dump_json(dom).view() == text.view());
}

TEST("JsonReflectTest/StdContainersDuckTypingRoundTrip") {
    jrt::StdContainersDoc doc;
    doc.name = "std-duck";
    doc.values = {1, 2, 3, 4};
    doc.tag = "hello";
    doc.meta = {{"zeta", 9}, {"alpha", 1}, {"beta", 2}};

    const loia::String wire = loia::to_json(doc);
    CHECK(wire.view() == "{\"name\":\"std-duck\",\"values\":[1,2,3,4],\"tag\":\"hello\",\"meta\":{\"zeta\":9,\"alpha\":1,\"beta\":2}}");

    auto parsed = loia::from_json<jrt::StdContainersDoc>(wire.view());
    REQUIRE(parsed.has_value());
    CHECK(*parsed == doc);

    const loia::Json dom = loia::to_json_dom(doc);
    auto parsed_dom = loia::from_json_dom<jrt::StdContainersDoc>(dom);
    REQUIRE(parsed_dom.has_value());
    CHECK(*parsed_dom == doc);

    // Absent std::optional and explicit null.
    auto absent_tag = loia::from_json<jrt::StdContainersDoc>("{\"name\":\"x\",\"values\":[],\"meta\":{}}");
    REQUIRE(absent_tag.has_value());
    CHECK(!absent_tag->tag.has_value());

    auto null_tag = loia::from_json<jrt::StdContainersDoc>("{\"name\":\"x\",\"values\":[],\"tag\":null,\"meta\":{}}");
    REQUIRE(null_tag.has_value());
    CHECK(!null_tag->tag.has_value());
}

TEST("JsonReflectTest/EmptyRecursiveAndNonAggregateStructs") {
    auto e_ok = loia::from_json<jrt::EmptyStruct>("{}");
    REQUIRE(e_ok.has_value());
    CHECK(loia::to_json(jrt::EmptyStruct{}).view() == "{}");
    auto e_bad = loia::from_json<jrt::EmptyStruct>("{\"a\":1}");
    REQUIRE(!e_bad.has_value());
    CHECK(e_bad.error().code == loia::JsonErrorCode::UnknownKey);

    jrt::TreeNode root{loia::String("root"), {}};
    root.children.push_back(jrt::TreeNode{loia::String("c1"), {}});
    jrt::TreeNode c2{loia::String("c2"), {}};
    c2.children.push_back(jrt::TreeNode{loia::String("leaf"), {}});
    root.children.push_back(loia::move(c2));

    const loia::String tree_wire = loia::to_json(root);
    auto tree_back = loia::from_json<jrt::TreeNode>(tree_wire.view());
    REQUIRE(tree_back.has_value());
    CHECK(*tree_back == root);

    // Non-aggregate private class using explicit json_fields.
    auto priv_def = loia::from_json<jrt::PrivateRecord>("{\"id\":7}");
    REQUIRE(priv_def.has_value());
    CHECK(priv_def->id() == 7);
    CHECK(priv_def->label() == "default-label");
    CHECK(loia::to_json(*priv_def).view() == "{\"id\":7,\"label\":\"default-label\"}");

    auto priv_dom = loia::from_json_dom<jrt::PrivateRecord>(loia::to_json_dom(*priv_def));
    REQUIRE(priv_dom.has_value());
    CHECK(*priv_dom == *priv_def);
}

TEST("JsonReflectTest/CamelCaseKeyOverrideDefaultSkipEmitNullAndWriteOnlySpan") {
    jrt::CamelAndMods v;
    v.line_order = 3;
    v.default_ = true;
    v.class_ = "hero";
    v.renamed_field = 11;
    v.with_default = 42;
    v.skipped_cache = 777;

    const loia::String wire = loia::to_json(v);
    CHECK(wire.view() == "{\"lineOrder\":3,\"default\":true,\"class\":\"hero\",\"wireName\":11,\"withDefault\":42,\"optNull\":null}");

    const loia::Json dom = loia::to_json_dom(v);
    CHECK(loia::dump_json(dom).view() == wire.view());

    auto back = loia::from_json<jrt::CamelAndMods>("{\"lineOrder\":5,\"default\":false,\"class\":\"a\",\"wireName\":9}");
    REQUIRE(back.has_value(), "{} {}", back.error().detail.c_str(), back.error().path.c_str());
    CHECK(back->line_order == 5);
    CHECK(!back->default_);
    CHECK(back->class_.view() == "a");
    CHECK(back->renamed_field == 9);
    CHECK(back->with_default == 42);
    CHECK(!back->opt_omit.has_value());
    CHECK(!back->opt_null.has_value());
    CHECK(back->skipped_cache == 99);

    auto bad_skip =
        loia::from_json<jrt::CamelAndMods>("{\"lineOrder\":5,\"default\":false,\"class\":\"a\",\"wireName\":9,\"skippedCache\":1}");
    REQUIRE(!bad_skip.has_value());
    CHECK(bad_skip.error().code == loia::JsonErrorCode::UnknownKey);
    CHECK(bad_skip.error().path.view() == "skippedCache");

    auto bad_opt =
        loia::from_json<jrt::CamelAndMods>("{\"lineOrder\":5,\"default\":false,\"class\":\"a\",\"wireName\":9,\"optOmit\":\"nope\"}");
    REQUIRE(!bad_opt.has_value());
    CHECK(bad_opt.error().code == loia::JsonErrorCode::ExpectedInt);
    CHECK(bad_opt.error().path.view() == "optOmit");

    // Write-only StrView and Span<const i32> fields.
    const loia::i32 raw_nums[3] = {10, 20, 30};
    jrt::WriteOnlyViewDoc wo{"hello", loia::Span<const loia::i32>(raw_nums, 3), 42};
    CHECK(loia::to_json(wo).view() == "{\"key\":\"hello\",\"vals\":[10,20,30],\"tail\":42}");
    CHECK(loia::dump_json(loia::to_json_dom(wo)).view() == "{\"key\":\"hello\",\"vals\":[10,20,30],\"tail\":42}");
}

TEST("JsonReflectTest/PoliciesMissingUnknownIgnoreDuplicateSortedEmitNullConstTag") {
    // missing = Keep, unknown = Skip.
    auto ks = loia::from_json<jrt::PolicyKeepAndSkip>("{\"extra\":[1,2,3],\"a\":99}");
    REQUIRE(ks.has_value());
    CHECK(ks->a == 99);
    CHECK(ks->b == 25);

    auto ks_dom = loia::from_json_dom<jrt::PolicyKeepAndSkip>(*loia::parse_json("{\"extra\":true,\"b\":77}"));
    REQUIRE(ks_dom.has_value());
    CHECK(ks_dom->a == 10);
    CHECK(ks_dom->b == 77);

    // ignore = {"_c", "_x"}.
    auto ig_ok = loia::from_json<jrt::PolicyIgnoreKeys>("{\"_c\":\"comment\",\"value\":7,\"_x\":{\"nested\":true}}");
    REQUIRE(ig_ok.has_value());
    CHECK(ig_ok->value == 7);

    auto ig_bad = loia::from_json<jrt::PolicyIgnoreKeys>("{\"value\":7,\"other\":1}");
    REQUIRE(!ig_bad.has_value());
    CHECK(ig_bad.error().code == loia::JsonErrorCode::UnknownKey);
    CHECK(ig_bad.error().path.view() == "other");
    CHECK(ig_bad.error().offset == 12u);

    // duplicate = Error (default) vs LastWins (including fresh nested struct replacement + LastWins KV map).
    const loia::StrView dup_input = "{\"x\":1,\"x\":2,\"y\":3}";
    auto dup_err = loia::from_json<jrt::Point>(dup_input);
    REQUIRE(!dup_err.has_value());
    CHECK(dup_err.error().code == loia::JsonErrorCode::DuplicateKey);
    CHECK(dup_err.error().path.view() == "x");
    CHECK(dup_err.error().offset == 8u);

    auto dup_ok = loia::from_json<jrt::PolicyDupLastWins>(
        "{\"x\":1,\"list\":[1,2],\"nested\":{\"first\":10},\"nested\":{\"second\":20},\"x\":9,\"list\":[3],\"kv\":{\"a\":1,\"a\":2}}");
    REQUIRE(dup_ok.has_value());
    CHECK(dup_ok->x == 9);
    REQUIRE(dup_ok->list.size() == 1u);
    CHECK(dup_ok->list[0] == 3);
    // Fresh local tmp ensures second nested object replaces (does not merge) first!
    CHECK(!dup_ok->nested.first.has_value());
    REQUIRE(dup_ok->nested.second.has_value());
    CHECK(*dup_ok->nested.second == 20);
    REQUIRE(dup_ok->kv.size() == 1u);
    CHECK(dup_ok->kv[0].first.view() == "a");
    CHECK(dup_ok->kv[0].second == 2);

    // order = Sorted, and JsonWriteOptions{.sort_keys = true} on unsorted struct.
    jrt::PolicySorted ps{1, 2, 3};
    CHECK(loia::to_json(ps).view() == "{\"alpha\":2,\"middle\":3,\"zebra\":1}");
    CHECK(loia::dump_json(loia::to_json_dom(ps)).view() == "{\"alpha\":2,\"middle\":3,\"zebra\":1}");

    jrt::PolicyUnsorted pu{1, 2, 3};
    CHECK(loia::to_json(pu).view() == "{\"zebra\":1,\"alpha\":2,\"middle\":3}");
    CHECK(loia::to_json(pu, {.sort_keys = true}).view() == "{\"alpha\":2,\"middle\":3,\"zebra\":1}");

    // emit_null_optionals = true.
    jrt::PolicyEmitNullAll en{};
    CHECK(loia::to_json(en).view() == "{\"a\":null,\"b\":null}");
    CHECK(loia::dump_json(loia::to_json_dom(en)).view() == "{\"a\":null,\"b\":null}");

    // const_tag.
    jrt::ConstTagEvent ev{120, loia::String("cue")};
    const loia::String ev_wire = loia::to_json(ev);
    CHECK(ev_wire.view() == "{\"type\":\"event\",\"tick\":120,\"label\":\"cue\"}");
    CHECK(loia::dump_json(loia::to_json_dom(ev)).view() == ev_wire.view());

    auto ev_ok = loia::from_json<jrt::ConstTagEvent>(ev_wire.view());
    REQUIRE(ev_ok.has_value());
    CHECK(*ev_ok == ev);

    auto ev_missing = loia::from_json<jrt::ConstTagEvent>("{\"tick\":1,\"label\":\"a\"}");
    REQUIRE(!ev_missing.has_value());
    CHECK(ev_missing.error().code == loia::JsonErrorCode::MissingKey);
    CHECK(ev_missing.error().path.view() == "type");

    auto ev_wrong = loia::from_json<jrt::ConstTagEvent>("{\"type\":\"other\",\"tick\":1,\"label\":\"a\"}");
    REQUIRE(!ev_wrong.has_value());
    CHECK(ev_wrong.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(ev_wrong.error().path.view() == "type");

    auto ev_wrong_dom = loia::from_json_dom<jrt::ConstTagEvent>(*loia::parse_json("{\"type\":\"other\",\"tick\":1,\"label\":\"a\"}"));
    REQUIRE(!ev_wrong_dom.has_value());
    CHECK(ev_wrong_dom.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(ev_wrong_dom.error().path.view() == "type");
}

TEST("JsonReflectTest/JsonNullableThreeStatesAndEncapsulation") {
    struct Patch {
        loia::JsonNullable<loia::i32> a{};
        loia::JsonNullable<loia::String> b{};
        loia::JsonNullable<loia::i32> c{};
        bool operator==(const Patch &) const = default;
    };

    Patch p;
    p.a = loia::JsonNullable<loia::i32>::absent();
    p.b = loia::JsonNullable<loia::String>::null();
    p.c = loia::JsonNullable<loia::i32>::of(42);

    CHECK(p.a.state() == loia::JsonNullable<loia::i32>::State::Absent);
    CHECK(p.a.try_value() == nullptr);
    CHECK(p.b.state() == loia::JsonNullable<loia::String>::State::Null);
    CHECK(p.b.try_value() == nullptr);
    REQUIRE(p.c.try_value() != nullptr);
    CHECK(*p.c.try_value() == 42);

    const loia::String wire = loia::to_json(p);
    CHECK(wire.view() == "{\"b\":null,\"c\":42}");
    CHECK(loia::dump_json(loia::to_json_dom(p)).view() == wire.view());

    auto back = loia::from_json<Patch>(wire.view());
    REQUIRE(back.has_value());
    CHECK(back->a.is_absent());
    CHECK(back->b.is_null());
    CHECK(back->c.has_value());
    CHECK(back->c.value() == 42);
    CHECK(*back == p);

    back->c.set_null();
    CHECK(back->c.is_null());
    CHECK(back->c.try_value() == nullptr);
    back->c.emplace(99);
    CHECK(back->c.has_value());
    CHECK(back->c.value() == 99);
    back->c.reset();
    CHECK(back->c.is_absent());

    auto back_dom = loia::from_json_dom<Patch>(loia::to_json_dom(p));
    REQUIRE(back_dom.has_value());
    CHECK(*back_dom == p);

    auto bad = loia::from_json<Patch>("{\"c\":\"not-an-int\"}");
    REQUIRE(!bad.has_value());
    CHECK(bad.error().code == loia::JsonErrorCode::ExpectedInt);
    CHECK(bad.error().path.view() == "c");
}

TEST("JsonReflectTest/StrictNumericsErrorPathsAndExactOffsets") {
    auto f_text = loia::from_json<loia::i32>("1.0");
    REQUIRE(!f_text.has_value());
    CHECK(f_text.error().code == loia::JsonErrorCode::ExpectedInt);

    auto f_exp = loia::from_json<loia::i32>("1e2");
    REQUIRE(!f_exp.has_value());
    CHECK(f_exp.error().code == loia::JsonErrorCode::ExpectedInt);

    auto f_dom = loia::from_json_dom<loia::i32>(loia::Json(1.0));
    REQUIRE(!f_dom.has_value());
    CHECK(f_dom.error().code == loia::JsonErrorCode::ExpectedInt);

    CHECK(loia::from_json<loia::u8>("256").error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(loia::from_json<loia::u8>("-1").error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(loia::from_json<loia::i8>("128").error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(loia::from_json<loia::i8>("-129").error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(loia::from_json<loia::i32>("2147483648").error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(loia::from_json<loia::i32>("-2147483649").error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(loia::from_json<loia::f32>("1e300").error().code == loia::JsonErrorCode::NumberOutOfRange);

    CHECK(loia::from_json_dom<loia::u8>(loia::Json(256)).error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(loia::from_json_dom<loia::u8>(loia::Json(-1)).error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(loia::from_json_dom<loia::i32>(loia::Json(loia::i64{2147483648LL})).error().code == loia::JsonErrorCode::NumberOutOfRange);

    const loia::StrView nested_json = "{\"items\":[{\"count\":1},{\"count\":2},{\"count\":1.5}]}";
    const loia::usize expected_offset = *nested_json.find("1.5");
    auto bad_nested = loia::from_json<jrt::OuterItems>(nested_json);
    REQUIRE(!bad_nested.has_value());
    CHECK(bad_nested.error().code == loia::JsonErrorCode::ExpectedInt);
    CHECK(bad_nested.error().path.view() == "items[2].count");
    CHECK(bad_nested.error().offset == expected_offset);

    auto bad_nested_dom = loia::from_json_dom<jrt::OuterItems>(*loia::parse_json(nested_json));
    REQUIRE(!bad_nested_dom.has_value());
    CHECK(bad_nested_dom.error().code == loia::JsonErrorCode::ExpectedInt);
    CHECK(bad_nested_dom.error().path.view() == "items[2].count");

    auto arr_ok = loia::from_json<loia::Array<loia::i32, 3>>("[1,2,3]");
    REQUIRE(arr_ok.has_value());
    CHECK((*arr_ok)[2] == 3);

    auto arr_short = loia::from_json<loia::Array<loia::i32, 3>>("[1,2]");
    REQUIRE(!arr_short.has_value());
    CHECK(arr_short.error().code == loia::JsonErrorCode::ConstraintViolated);

    auto arr_long = loia::from_json<loia::Array<loia::i32, 3>>("[1,2,3,4]");
    REQUIRE(!arr_long.has_value());
    CHECK(arr_long.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(arr_long.error().path.view() == "[3]");

    auto arr_dom_short = loia::from_json_dom<loia::Array<loia::i32, 3>>(*loia::parse_json("[1,2]"));
    REQUIRE(!arr_dom_short.has_value());
    CHECK(arr_dom_short.error().code == loia::JsonErrorCode::ConstraintViolated);
}

TEST("JsonReflectTest/EnumStringSignedAndUnsignedU64Max") {
    jrt::EnumHolder h{jrt::Color::Blue, jrt::NoteDur::Eighth, jrt::BigMask::AllBits};
    const loia::String wire = loia::to_json(h);
    CHECK(wire.view() == "{\"color\":\"blue\",\"dur\":8,\"mask\":18446744073709551615}");
    CHECK(loia::dump_json(loia::to_json_dom(h)).view() == wire.view());

    auto back = loia::from_json<jrt::EnumHolder>(wire.view());
    REQUIRE(back.has_value());
    CHECK(*back == h);

    auto back_dom = loia::from_json_dom<jrt::EnumHolder>(loia::to_json_dom(h));
    REQUIRE(back_dom.has_value());
    CHECK(*back_dom == h);

    auto bad_str = loia::from_json<jrt::EnumHolder>("{\"color\":\"purple\",\"dur\":4,\"mask\":0}");
    REQUIRE(!bad_str.has_value());
    CHECK(bad_str.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_str.error().path.view() == "color");

    auto bad_int = loia::from_json<jrt::EnumHolder>("{\"color\":\"red\",\"dur\":3,\"mask\":0}");
    REQUIRE(!bad_int.has_value());
    CHECK(bad_int.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_int.error().path.view() == "dur");

    auto bad_u64 = loia::from_json<jrt::EnumHolder>("{\"color\":\"red\",\"dur\":4,\"mask\":-1}");
    REQUIRE(!bad_u64.has_value());
    CHECK(bad_u64.error().code == loia::JsonErrorCode::NumberOutOfRange);
    CHECK(bad_u64.error().path.view() == "mask");

    auto bad_dom_int = loia::from_json_dom<jrt::EnumHolder>(*loia::parse_json("{\"color\":\"red\",\"dur\":4.0,\"mask\":0}"));
    REQUIRE(!bad_dom_int.has_value());
    CHECK(bad_dom_int.error().code == loia::JsonErrorCode::ExpectedInt);
    CHECK(bad_dom_int.error().path.view() == "dur");
}

TEST("JsonReflectTest/TaggedVariantsDefaultsAndDuplicateTagPolicy") {
    // Auto-injected tag (no const_tag on Cat/Dog).
    jrt::Pet cat = jrt::Cat{loia::String("Mimi")};
    const loia::String cat_wire = loia::to_json(cat);
    CHECK(cat_wire.view() == "{\"kind\":\"cat\",\"name\":\"Mimi\"}");
    CHECK(loia::dump_json(loia::to_json_dom(cat)).view() == cat_wire.view());

    auto cat_back = loia::from_json<jrt::Pet>(cat_wire.view());
    REQUIRE(cat_back.has_value());
    CHECK(cat_back->index() == 0u);
    CHECK(std::get<jrt::Cat>(*cat_back).name.view() == "Mimi");

    auto dog_dom = loia::from_json_dom<jrt::Pet>(*loia::parse_json("{\"kind\":\"dog\",\"age\":6}"));
    REQUIRE(dog_dom.has_value());
    CHECK(dog_dom->index() == 1u);
    CHECK(std::get<jrt::Dog>(*dog_dom).age == 6);

    // Duplicate tag with default Error policy fails with DuplicateKey at second tag offset.
    const loia::StrView dup_tag_json = "{\"kind\":\"cat\",\"kind\":\"dog\",\"age\":5}";
    auto dup_tag_err = loia::from_json<jrt::Pet>(dup_tag_json);
    REQUIRE(!dup_tag_err.has_value());
    CHECK(dup_tag_err.error().code == loia::JsonErrorCode::DuplicateKey);
    CHECK(dup_tag_err.error().path.view() == "kind");
    CHECK(dup_tag_err.error().offset == *dup_tag_json.rfind("\"kind\"") + 1);

    // Duplicate tag with LastWins policy selects the last tag (plain struct alts + const_tag alts).
    auto lw_pet = loia::from_json<jrt::LastWinsPet>(dup_tag_json);
    REQUIRE(lw_pet.has_value(), "{} {}", lw_pet.error().detail.c_str(), lw_pet.error().path.c_str());
    CHECK(lw_pet->index() == 1u);
    CHECK(std::get<jrt::LastWinsDog>(*lw_pet).age == 5);

    auto lw_score = loia::from_json<jrt::LastWinsScoreEvent>("{\"type\":\"note\",\"type\":\"rest\",\"duration\":8}");
    REQUIRE(lw_score.has_value(), "{}", lw_score.error().detail.c_str());
    CHECK(lw_score->index() == 1u);
    CHECK(std::get<jrt::LastWinsRestEvent>(*lw_score).duration == 8);

    // Duplicate tag in DOM (unsorted JsonObject with two "kind" entries).
    loia::JsonObject dup_dom_obj;
    dup_dom_obj.push_back(loia::String("kind"), loia::Json("cat"));
    dup_dom_obj.push_back(loia::String("kind"), loia::Json("dog"));
    dup_dom_obj.push_back(loia::String("age"), loia::Json(4));
    loia::Json dup_dom(loia::move(dup_dom_obj));

    auto dup_dom_err = loia::from_json_dom<jrt::Pet>(dup_dom);
    REQUIRE(!dup_dom_err.has_value());
    CHECK(dup_dom_err.error().code == loia::JsonErrorCode::DuplicateKey);

    auto dup_dom_lw = loia::from_json_dom<jrt::LastWinsPet>(dup_dom);
    REQUIRE(dup_dom_lw.has_value());
    CHECK(dup_dom_lw->index() == 1u);
    CHECK(std::get<jrt::LastWinsDog>(*dup_dom_lw).age == 4);

    // Const-tag alternatives (no duplicate "type" key).
    jrt::ScoreEvent note = jrt::NoteEvent{64};
    CHECK(loia::to_json(note).view() == "{\"type\":\"note\",\"pitch\":64}");
    CHECK(loia::dump_json(loia::to_json_dom(note)).view() == "{\"type\":\"note\",\"pitch\":64}");
    auto note_back = loia::from_json<jrt::ScoreEvent>("{\"type\":\"note\",\"pitch\":64}");
    REQUIRE(note_back.has_value());
    CHECK(std::get<jrt::NoteEvent>(*note_back).pitch == 64);

    // Untagged default alternative: absent tag, null tag, and explicit tagged alt.
    jrt::OpEnvelope env;
    env.ops.push_back(jrt::SpecialOp{loia::String("X")});
    env.ops.push_back(jrt::PlainOp{5});
    const loia::String env_wire = loia::to_json(env);
    CHECK(env_wire.view() == "{\"ops\":[{\"type\":\"special\",\"code\":\"X\"},{\"count\":5}]}");
    CHECK(loia::dump_json(loia::to_json_dom(env)).view() == env_wire.view());

    auto env_back = loia::from_json<jrt::OpEnvelope>(env_wire.view());
    REQUIRE(env_back.has_value());
    CHECK(*env_back == env);

    auto env_null_tag = loia::from_json<jrt::OpEnvelope>("{\"ops\":[{\"type\":null,\"count\":9}]}");
    REQUIRE(env_null_tag.has_value());
    REQUIRE(env_null_tag->ops.size() == 1u);
    CHECK(env_null_tag->ops[0].index() == 1u);
    CHECK(std::get<jrt::PlainOp>(env_null_tag->ops[0]).count == 9);

    auto env_null_dom = loia::from_json_dom<jrt::OpEnvelope>(*loia::parse_json("{\"ops\":[{\"type\":null,\"count\":9}]}"));
    REQUIRE(env_null_dom.has_value());
    CHECK(std::get<jrt::PlainOp>(env_null_dom->ops[0]).count == 9);

    // Inner error inside tagged variant must report outer byte offset + full path.
    const loia::StrView bad_env_wire = "{\"ops\":[{\"type\":\"special\",\"code\":\"ok\"},{\"count\":\"bad\"}]}";
    const loia::usize bad_offset = *bad_env_wire.find("\"bad\"");
    auto bad_env = loia::from_json<jrt::OpEnvelope>(bad_env_wire);
    REQUIRE(!bad_env.has_value());
    CHECK(bad_env.error().code == loia::JsonErrorCode::ExpectedInt);
    CHECK(bad_env.error().path.view() == "ops[1].count");
    CHECK(bad_env.error().offset == bad_offset);

    auto bad_tag = loia::from_json<jrt::Pet>("{\"kind\":\"bird\",\"name\":\"Tweety\"}");
    REQUIRE(!bad_tag.has_value());
    CHECK(bad_tag.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_tag.error().path.view() == "kind");

    // 3-arg json_tag with non-empty default tag.
    auto def_absent = loia::from_json<jrt::DefaultTaggedUnion>("{\"name\":\"x\"}");
    REQUIRE(def_absent.has_value());
    CHECK(def_absent->index() == 0u);
    CHECK(std::get<jrt::DefaultAltA>(*def_absent).name.view() == "x");
    CHECK(loia::to_json(*def_absent).view() == "{\"type\":\"a\",\"name\":\"x\"}");

    auto def_null = loia::from_json<jrt::DefaultTaggedUnion>("{\"type\":null,\"name\":\"y\"}");
    REQUIRE(def_null.has_value());
    CHECK(std::get<jrt::DefaultAltA>(*def_null).name.view() == "y");

    auto def_explicit = loia::from_json<jrt::DefaultTaggedUnion>("{\"type\":\"a\",\"name\":\"z\"}");
    REQUIRE(def_explicit.has_value());
    CHECK(std::get<jrt::DefaultAltA>(*def_explicit).name.view() == "z");

    // 3-arg json_tag with tags.size() == N - 1 and default_idx == N - 1.
    auto short_def = loia::from_json<jrt::ShortTagUnion>("{\"val\":12}");
    REQUIRE(short_def.has_value());
    CHECK(short_def->index() == 1u);
    CHECK(std::get<jrt::ShortAltB>(*short_def).val == 12);
    CHECK(loia::to_json(*short_def).view() == "{\"val\":12}");
}

TEST("JsonReflectTest/UntaggedByKindVariantsTextAndDom") {
    jrt::StrOrInt s_val = loia::String("hello");
    jrt::StrOrInt i_val = loia::i32{42};
    CHECK(loia::to_json(s_val).view() == "\"hello\"");
    CHECK(loia::to_json(i_val).view() == "42");

    auto s_back = loia::from_json<jrt::StrOrInt>("\"hello\"");
    REQUIRE(s_back.has_value());
    CHECK(s_back->index() == 0u);
    CHECK(std::get<loia::String>(*s_back).view() == "hello");

    auto i_back = loia::from_json<jrt::StrOrInt>("42");
    REQUIRE(i_back.has_value());
    CHECK(i_back->index() == 1u);
    CHECK(std::get<loia::i32>(*i_back) == 42);

    // Non-integer JSON number into variant<String, i32> fails with ExpectedInt.
    auto frac_err = loia::from_json<jrt::StrOrInt>("1.5");
    REQUIRE(!frac_err.has_value());
    CHECK(frac_err.error().code == loia::JsonErrorCode::ExpectedInt);

    auto bad_kind = loia::from_json<jrt::StrOrInt>("true");
    REQUIRE(!bad_kind.has_value());
    CHECK(bad_kind.error().code == loia::JsonErrorCode::ConstraintViolated);

    // Custom JsonCodec with public JsonKindMask::String inside by_kind variant.
    auto frac_ok = loia::from_json<jrt::FractionOrInt>("\"3/4\"");
    REQUIRE(frac_ok.has_value());
    CHECK(frac_ok->index() == 0u);
    CHECK(std::get<jrt::Fraction>(*frac_ok) == (jrt::Fraction{3, 4}));
    auto frac_num = loia::from_json<jrt::FractionOrInt>("7");
    REQUIRE(frac_num.has_value());
    CHECK(frac_num->index() == 1u);
    CHECK(std::get<loia::i32>(*frac_num) == 7);

    // MultiKind: bool / f64 / String / Vec<i32> / Point.
    const loia::Json d_dbl = loia::to_json_dom(jrt::MultiKind{loia::f64{2.0}});
    CHECK(d_dbl.is_double());
    auto d_dbl_back = loia::from_json_dom<jrt::MultiKind>(d_dbl);
    REQUIRE(d_dbl_back.has_value());
    CHECK(d_dbl_back->index() == 1u);
    CHECK_NEAR(std::get<loia::f64>(*d_dbl_back), 2.0, 1e-12);

    auto t_dbl = loia::from_json<jrt::MultiKind>("2.5");
    REQUIRE(t_dbl.has_value());
    CHECK(t_dbl->index() == 1u);
    CHECK_NEAR(std::get<loia::f64>(*t_dbl), 2.5, 1e-12);

    auto t_arr = loia::from_json<jrt::MultiKind>("[1,2]");
    REQUIRE(t_arr.has_value());
    CHECK(t_arr->index() == 3u);

    auto t_obj = loia::from_json<jrt::MultiKind>("{\"x\":3,\"y\":4}");
    REQUIRE(t_obj.has_value());
    CHECK(t_obj->index() == 4u);
    CHECK(std::get<jrt::Point>(*t_obj) == (jrt::Point{3, 4}));

    // variant<String, f64>: integer token 42 decodes into f64 on both text and DOM.
    auto sd_text = loia::from_json<jrt::StrOrDouble>("42");
    REQUIRE(sd_text.has_value());
    CHECK(sd_text->index() == 1u);
    CHECK_NEAR(std::get<loia::f64>(*sd_text), 42.0, 1e-12);

    auto sd_dom = loia::from_json_dom<jrt::StrOrDouble>(loia::Json(42));
    REQUIRE(sd_dom.has_value());
    CHECK(sd_dom->index() == 1u);
    CHECK_NEAR(std::get<loia::f64>(*sd_dom), 42.0, 1e-12);
}

TEST("JsonReflectTest/KvMapOptionalNullableDuplicatesAndCodecFallbacks") {
    jrt::KvMapHolder kv;
    kv.base_map.push_back({loia::String("second"), 2});
    kv.base_map.push_back({loia::String("first"), 1});
    kv.std_map.push_back({"b", 20});
    kv.std_map.push_back({"a", 10});
    kv.opt_std_map.emplace(std::vector<std::pair<std::string, loia::i32>>{{"z", 9}, {"a", 1}});
    loia::Vec<loia::Pair<loia::String, loia::i32>> nvec;
    nvec.push_back({loia::String("k"), 5});
    kv.nullable_base_map.emplace(loia::move(nvec));

    const loia::String wire = loia::to_json(kv);
    CHECK(wire.view() == "{\"base_map\":{\"second\":2,\"first\":1},\"std_map\":{\"b\":20,\"a\":10},"
                         "\"opt_std_map\":{\"z\":9,\"a\":1},\"nullable_base_map\":{\"k\":5}}");
    CHECK(loia::dump_json(loia::to_json_dom(kv)).view() == wire.view());

    auto back = loia::from_json<jrt::KvMapHolder>(wire.view());
    REQUIRE(back.has_value());
    CHECK(*back == kv);

    auto back_dom = loia::from_json_dom<jrt::KvMapHolder>(loia::to_json_dom(kv));
    REQUIRE(back_dom.has_value());
    CHECK(*back_dom == kv);

    // Optional & JsonNullable KV maps absent / null.
    auto kv_absent_null = loia::from_json<jrt::KvMapHolder>("{\"base_map\":{},\"std_map\":{},\"nullable_base_map\":null}");
    REQUIRE(kv_absent_null.has_value());
    CHECK(!kv_absent_null->opt_std_map.has_value());
    CHECK(kv_absent_null->nullable_base_map.is_null());
    CHECK(loia::to_json(*kv_absent_null).view() == "{\"base_map\":{},\"std_map\":{},\"nullable_base_map\":null}");
    CHECK(loia::dump_json(loia::to_json_dom(*kv_absent_null)).view() == "{\"base_map\":{},\"std_map\":{},\"nullable_base_map\":null}");

    // Duplicate key in KV map rejected with DuplicateKey + exact key byte offset!
    const loia::StrView dup_kv_json = "{\"base_map\":{\"dup\":1,\"dup\":2},\"std_map\":{}}";
    auto dup_kv = loia::from_json<jrt::KvMapHolder>(dup_kv_json);
    REQUIRE(!dup_kv.has_value());
    CHECK(dup_kv.error().code == loia::JsonErrorCode::DuplicateKey);
    CHECK(dup_kv.error().path.view() == "base_map.dup");
    CHECK(dup_kv.error().offset == *dup_kv_json.rfind("\"dup\"") + 1);

    auto bad_kv = loia::from_json<jrt::KvMapHolder>("{\"base_map\":{\"ok\":1,\"bad\":\"nope\"},\"std_map\":{}}");
    REQUIRE(!bad_kv.has_value());
    CHECK(bad_kv.error().code == loia::JsonErrorCode::ExpectedInt);
    CHECK(bad_kv.error().path.view() == "base_map.bad");

    // Custom JsonCodec<Fraction>.
    jrt::Meter meter{jrt::Fraction{3, 4}};
    CHECK(loia::to_json(meter).view() == "{\"signature\":\"3/4\"}");
    CHECK(loia::dump_json(loia::to_json_dom(meter)).view() == "{\"signature\":\"3/4\"}");

    auto meter_back = loia::from_json<jrt::Meter>("{\"signature\":\"6/8\"}");
    REQUIRE(meter_back.has_value());
    CHECK(meter_back->signature == (jrt::Fraction{6, 8}));

    auto meter_dom = loia::from_json_dom<jrt::Meter>(*loia::parse_json("{\"signature\":\"5/4\"}"));
    REQUIRE(meter_dom.has_value());
    CHECK(meter_dom->signature == (jrt::Fraction{5, 4}));

    auto meter_bad = loia::from_json<jrt::Meter>("{\"signature\":\"3/0\"}");
    REQUIRE(!meter_bad.has_value());
    CHECK(meter_bad.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(meter_bad.error().path.view() == "signature");

    // Symmetric decode-only JsonCodec fallbacks (read-only text AND read-only DOM, without write!).
    const loia::StrView dec_only_json = "{\"from_text\":7,\"from_dom\":5}";
    auto dec_text = loia::from_json<jrt::DecodeOnlyEnvelope>(dec_only_json);
    REQUIRE(dec_text.has_value());
    CHECK(dec_text->from_text.v == 70);
    CHECK(dec_text->from_dom.v == 105);

    auto dec_dom = loia::from_json_dom<jrt::DecodeOnlyEnvelope>(*loia::parse_json(dec_only_json));
    REQUIRE(dec_dom.has_value());
    CHECK(dec_dom->from_text.v == 70);
    CHECK(dec_dom->from_dom.v == 105);
}

TEST("JsonReflectTest/ConstraintsBoundsHeapCheckAndValidateHook") {
    // "caf\xC3\xA9" = 5 UTF-8 bytes, 4 Unicode codepoints (passes max_chars(4)).
    // "\xF0\x9F\x8E\xB5\xF0\x9F\x8E\xB6" = 8 UTF-8 bytes, 2 codepoints (passes max_chars(2)).
    const loia::StrView valid_json = "{\"min_val\":2,\"max_val\":10,\"level\":10,\"gain\":-12.5,"
                                     "\"title\":\"caf\xC3\xA9\",\"tags\":[1],\"code\":\"EN-42\",\"even_num\":8,"
                                     "\"opt_percent\":100,\"opt_note\":\"\xF0\x9F\x8E\xB5\xF0\x9F\x8E\xB6\",\"nullable_rank\":5}";

    auto ok = loia::from_json<jrt::ConstrainedConfig>(valid_json);
    REQUIRE(ok.has_value(), "{} at {}", ok.error().detail.c_str(), ok.error().path.c_str());
    CHECK(ok->level == 10);
    CHECK(ok->title.view() == "caf\xC3\xA9");

    auto ok_dom = loia::from_json_dom<jrt::ConstrainedConfig>(*loia::parse_json(valid_json));
    REQUIRE(ok_dom.has_value());
    CHECK(*ok_dom == *ok);

    // Null/absent optionals & JsonNullable bypass inner range/non_empty/max_chars constraints.
    const loia::StrView null_opts =
        "{\"min_val\":1,\"max_val\":1,\"level\":1,\"gain\":0.0,"
        "\"title\":\"ok\",\"tags\":[9],\"code\":\"EN-0\",\"even_num\":0,\"opt_percent\":null,\"nullable_rank\":null}";
    CHECK(loia::from_json<jrt::ConstrainedConfig>(null_opts).has_value());

    // JsonNullable engaged out of range fails constraint with actual bounds in detail.
    auto bad_nullable = loia::from_json<jrt::ConstrainedConfig>("{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\","
                                                                "\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2,\"nullable_rank\":9}");
    REQUIRE(!bad_nullable.has_value());
    CHECK(bad_nullable.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_nullable.error().path.view() == "nullable_rank");
    CHECK(bad_nullable.error().detail.view() == "expected 1..5");

    // json_range failure includes actual bounds.
    auto bad_level = loia::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":11,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2}");
    REQUIRE(!bad_level.has_value());
    CHECK(bad_level.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_level.error().path.view() == "level");
    CHECK(bad_level.error().detail.view() == "expected 1..10");

    auto bad_opt_pct = loia::from_json<jrt::ConstrainedConfig>("{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\","
                                                               "\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2,\"opt_percent\":101}");
    REQUIRE(!bad_opt_pct.has_value());
    CHECK(bad_opt_pct.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_opt_pct.error().path.view() == "opt_percent");
    CHECK(bad_opt_pct.error().detail.view() == "expected 0..100");

    // json_max_chars UTF-8 codepoint failure includes actual limit.
    auto bad_chars = loia::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"caf\xC3\xA9!\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2}");
    REQUIRE(!bad_chars.has_value());
    CHECK(bad_chars.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_chars.error().path.view() == "title");
    CHECK(bad_chars.error().detail.view() == "expected at most 4 Unicode characters");

    // json_non_empty failure on sequence.
    auto bad_empty = loia::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[],\"code\":\"EN-1\",\"even_num\":2}");
    REQUIRE(!bad_empty.has_value());
    CHECK(bad_empty.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_empty.error().path.view() == "tags");

    // json_check returning a heap-allocated temporary loia::String (no dangling StrView!).
    auto bad_code = loia::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"XX-1\",\"even_num\":2}");
    REQUIRE(!bad_code.has_value());
    CHECK(bad_code.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_code.error().path.view() == "code");
    CHECK(bad_code.error().detail.view() == "code 'XX-1' must start with EN- prefix (heap-allocated diagnostic)");

    // json_check bool-returning lambda.
    auto bad_even = loia::from_json<jrt::ConstrainedConfig>(
        "{\"min_val\":1,\"max_val\":2,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":3}");
    REQUIRE(!bad_even.has_value());
    CHECK(bad_even.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(bad_even.error().path.view() == "even_num");

    // Cross-field JsonMeta<T>::validate hook (text + DOM).
    const loia::StrView bad_cross =
        "{\"min_val\":20,\"max_val\":10,\"level\":5,\"gain\":0,\"title\":\"ok\",\"tags\":[1],\"code\":\"EN-1\",\"even_num\":2}";
    auto cross_text = loia::from_json<jrt::ConstrainedConfig>(bad_cross);
    REQUIRE(!cross_text.has_value());
    CHECK(cross_text.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(cross_text.error().detail.view() == "min_val must be <= max_val");

    auto cross_dom = loia::from_json_dom<jrt::ConstrainedConfig>(*loia::parse_json(bad_cross));
    REQUIRE(!cross_dom.has_value());
    CHECK(cross_dom.error().code == loia::JsonErrorCode::ConstraintViolated);
    CHECK(cross_dom.error().detail.view() == "min_val must be <= max_val");
}

struct NestedLeaf {
    loia::String tag{};
    loia::i32 weight = 1;

    bool operator==(const NestedLeaf &) const = default;
};

struct NestedBranch {
    loia::String name{};
    loia::Vec<NestedLeaf> leaves{};

    bool operator==(const NestedBranch &) const = default;
};

struct NestedRoot {
    loia::String title{};
    loia::Vec<NestedBranch> branches{};

    bool operator==(const NestedRoot &) const = default;
};

struct DefaultChild {
    loia::i32 x = 4;
    loia::Optional<loia::i32> opt{};

    bool operator==(const DefaultChild &) const = default;
};

struct CustomInitParent {
    DefaultChild child{.x = 99, .opt = 7};

    bool operator==(const CustomInitParent &) const = default;
};

struct DupNestedHolder {
    DefaultChild child{};

    bool operator==(const DupNestedHolder &) const = default;
};

struct DirectVecOptDoc {
    loia::Vec<loia::i32> vi32{};
    loia::Vec<loia::i64> vi64{};
    loia::Vec<loia::f64> vf64{};
    loia::Vec<loia::String> vstr{};
    loia::Optional<DefaultChild> opt_child{};
    loia::Optional<loia::i32> sk0{};
    loia::Optional<loia::i32> sk1{};
    loia::Optional<loia::i32> sk2{};
    loia::Optional<loia::i32> sk3{};
    loia::i32 tail = 0;

    bool operator==(const DirectVecOptDoc &) const = default;
};

struct Wide70Doc {
    loia::i32 f00 = 0, f01 = 0, f02 = 0, f03 = 0, f04 = 0, f05 = 0, f06 = 0, f07 = 0, f08 = 0, f09 = 0;
    loia::i32 f10 = 0, f11 = 0, f12 = 0, f13 = 0, f14 = 0, f15 = 0, f16 = 0, f17 = 0, f18 = 0, f19 = 0;
    loia::i32 f20 = 0, f21 = 0, f22 = 0, f23 = 0, f24 = 0, f25 = 0, f26 = 0, f27 = 0, f28 = 0, f29 = 0;
    loia::i32 f30 = 0, f31 = 0, f32 = 0, f33 = 0, f34 = 0, f35 = 0, f36 = 0, f37 = 0, f38 = 0, f39 = 0;
    loia::i32 f40 = 0, f41 = 0, f42 = 0, f43 = 0, f44 = 0, f45 = 0, f46 = 0, f47 = 0, f48 = 0, f49 = 0;
    loia::i32 f50 = 0, f51 = 0, f52 = 0, f53 = 0, f54 = 0, f55 = 0, f56 = 0, f57 = 0, f58 = 0, f59 = 0;
    loia::i32 f60 = 0, f61 = 0, f62 = 0, f63 = 0, f64 = 0, f65 = 0, f66 = 0, f67 = 0, f68 = 0, f69 = 0;

    bool operator==(const Wide70Doc &) const = default;
};

struct EmptyKeyDoc {
    loia::i32 ab = 0;
    loia::String empty_k{};

    bool operator==(const EmptyKeyDoc &) const = default;
};

struct ReallocatingCustomField {
    loia::StrBuf *ext_buf = nullptr;
    loia::String *observed_view = nullptr;
    loia::i32 value = 0;
};

struct CustomCallbackDoc {
    loia::i32 before = 1;
    ReallocatingCustomField custom{};
    loia::i32 after = 2;
};

enum class OrAccumFlags : loia::u32 {
    None = 0,
    Read = 1,
    Write = 2,
};

struct LastWinsCodecEnumDoc {
    OrAccumFlags flags = OrAccumFlags::None;
};

struct MutableInner {
    loia::i32 a = 5;
    mutable loia::i32 cache = 0;
};

struct SkippedMutableInner {
    loia::i32 a = 7;
    mutable loia::i32 cache = 0;
};

struct OuterWithMutable {
    MutableInner inner{};
    SkippedMutableInner skipped_inner{};
    mutable DefaultChild direct_mut{};
};

} // namespace

template <>
struct loia::JsonCodec<ReallocatingCustomField> {
    static void write(loia::JsonWriter &w, const ReallocatingCustomField &v) {
        w.write_int(v.value);
        if (v.observed_view) {
            *v.observed_view = loia::String(w.view());
        }
        if (v.ext_buf) {
            // Observe synced external buffer and force heap reallocation mid-struct-encode.
            const loia::usize cur_sz = v.ext_buf->size();
            v.ext_buf->reserve(cur_sz + 8192);
        }
    }
};

template <>
struct loia::JsonCodec<OrAccumFlags> {
    static bool read(loia::JsonReader &r, OrAccumFlags &out) {
        loia::u64 bits = 0;
        if (!r.read_u64(bits)) return false;
        // Deliberately ORs into out to verify LastWins supplies a fresh default value per occurrence.
        out = static_cast<OrAccumFlags>(static_cast<loia::u32>(out) | static_cast<loia::u32>(bits));
        return true;
    }

    static bool read_dom(loia::JsonRef ref, OrAccumFlags &out, loia::JsonDecodeError &) {
        const auto bits = ref.try_int<loia::u32>();
        if (!bits) return false;
        out = static_cast<OrAccumFlags>(static_cast<loia::u32>(out) | *bits);
        return true;
    }

    static void write(loia::JsonWriter &w, OrAccumFlags v) { w.write_u64(static_cast<loia::u32>(v)); }
};

template <>
struct loia::JsonMeta<LastWinsCodecEnumDoc> {
    static constexpr loia::JsonDuplicatePolicy duplicate = loia::JsonDuplicatePolicy::LastWins;
};

template <>
struct loia::JsonMeta<SkippedMutableInner> {
    static constexpr auto fields = loia::json_fields(loia::json_field(&SkippedMutableInner::cache, loia::json_skip));
};

template <>
struct loia::JsonMeta<DefaultChild> {
    static constexpr loia::JsonMissingPolicy missing = loia::JsonMissingPolicy::Keep;
};

template <>
struct loia::JsonMeta<DupNestedHolder> {
    static constexpr loia::JsonDuplicatePolicy duplicate = loia::JsonDuplicatePolicy::LastWins;
};

template <>
struct loia::JsonMeta<Wide70Doc> {
    static constexpr loia::JsonMissingPolicy missing = loia::JsonMissingPolicy::Keep;
    static constexpr auto fields = loia::json_fields(loia::json_field(&Wide70Doc::f69));
};

template <>
struct loia::JsonMeta<EmptyKeyDoc> {
    static constexpr auto fields = loia::json_fields(loia::json_field(&EmptyKeyDoc::empty_k, loia::json_key("")));
};

namespace {

TEST("JsonReflectTest/DirectDispatchEdgeCasesRecursiveWideAndKvMapScale") {
    // 1. Multi-level Vec<NestedStruct> (exercises VecNestedObject sub_desc_fn & mutate_fn on encode & decode).
    {
        NestedRoot root;
        root.title = "root";
        NestedBranch b1;
        b1.name = "b1";
        b1.leaves.push_back(NestedLeaf{loia::String("l1"), 10});
        b1.leaves.push_back(NestedLeaf{loia::String("l2"), 20});
        NestedBranch b2;
        b2.name = "b2";
        root.branches.push_back(loia::move(b1));
        root.branches.push_back(loia::move(b2));

        const loia::String wire = loia::to_json(root);
        auto dec_text = loia::from_json<NestedRoot>(wire.view());
        REQUIRE(dec_text.has_value(), "{}", dec_text.error().detail.c_str());
        CHECK(*dec_text == root);

        auto dec_dom = loia::from_json_dom<NestedRoot>(*loia::parse_json(wire.view()));
        REQUIRE(dec_dom.has_value());
        CHECK(*dec_dom == root);

        const loia::StrView bad_nested = R"({"title":"root","branches":[{"name":"b1","leaves":[{"tag":"ok","weight":"nope"}]}]})";
        auto bad_dec = loia::from_json<NestedRoot>(bad_nested);
        REQUIRE(!bad_dec.has_value());
        CHECK(bad_dec.error().code == loia::JsonErrorCode::ExpectedInt);
        CHECK(bad_dec.error().path.view() == "branches[0].leaves[0].weight");
    }

    // 2. Custom non-default nested struct member initializer must reset to Child{} when present as {}.
    {
        auto dec = loia::from_json<CustomInitParent>(R"({"child":{}})");
        REQUIRE(dec.has_value());
        CHECK(dec->child.x == 4);
        CHECK(!dec->child.opt.has_value());
    }

    // 3. LastWins duplicate on nested struct must reset omitted optional fields.
    {
        auto dec = loia::from_json<DupNestedHolder>(R"({"child":{"x":5,"opt":9},"child":{"x":2}})");
        REQUIRE(dec.has_value());
        CHECK(dec->child.x == 2);
        CHECK(!dec->child.opt.has_value());
    }

    // 4. Direct Vec<i32/i64/f64/String>, Optional<NestedStruct>, and speculative probe skipping >3 optionals.
    {
        DirectVecOptDoc doc;
        doc.vi32.push_back(-1);
        doc.vi32.push_back(42);
        doc.vi64.push_back(1234567890123LL);
        doc.vf64.push_back(1.5);
        doc.vf64.push_back(-0.25);
        doc.vstr.push_back("alpha");
        doc.vstr.push_back("beta");
        doc.opt_child = DefaultChild{11, 22};
        doc.tail = 77;

        const loia::String wire = loia::to_json(doc);
        auto dec_text = loia::from_json<DirectVecOptDoc>(wire.view());
        REQUIRE(dec_text.has_value(), "{}", dec_text.error().detail.c_str());
        CHECK(*dec_text == doc);

        auto dec_dom = loia::from_json_dom<DirectVecOptDoc>(*loia::parse_json(wire.view()));
        REQUIRE(dec_dom.has_value());
        CHECK(*dec_dom == doc);

        // Error path fidelity for direct Vec<f64> and Optional<NestedStruct>.
        auto bad_vec = loia::from_json<DirectVecOptDoc>(R"({"vi32":[],"vi64":[],"vf64":[1.0,"bad"],"vstr":[],"tail":1})");
        REQUIRE(!bad_vec.has_value());
        CHECK(bad_vec.error().path.view() == "vf64[1]");

        auto bad_opt = loia::from_json<DirectVecOptDoc>(R"({"vi32":[],"vi64":[],"vf64":[],"vstr":[],"opt_child":{"x":"bad"},"tail":1})");
        REQUIRE(!bad_opt.has_value());
        CHECK(bad_opt.error().path.view() == "opt_child.x");
    }

    // 5. Wide struct (> 64 fields) exercises decode_object_text_wide.
    {
        Wide70Doc w{};
        w.f00 = 1;
        w.f68 = 68;
        w.f69 = 69;
        const loia::String wire = loia::to_json(w);
        auto dec = loia::from_json<Wide70Doc>(wire.view());
        REQUIRE(dec.has_value(), "{}", dec.error().detail.c_str());
        CHECK(*dec == w);

        auto dup_err = loia::from_json<Wide70Doc>(R"({"f68":1,"f68":2,"f69":3})");
        REQUIRE(!dup_err.has_value());
        CHECK(dup_err.error().code == loia::JsonErrorCode::DuplicateKey);
        CHECK(dup_err.error().path.view() == "f68");
    }

    // 6. Speculative probe fallbacks: escaped key matching wire name and empty key "".
    {
        auto dec = loia::from_json<EmptyKeyDoc>(R"({"a\u0062" : 12 , "" : "ok"})");
        REQUIRE(dec.has_value(), "{}", dec.error().detail.c_str());
        CHECK(dec->ab == 12);
        CHECK(dec->empty_k.view() == "ok");
        CHECK(loia::to_json(*dec).view() == R"({"ab":12,"":"ok"})");
    }

    // 7. Large JsonKvMap (2,000 keys) O(N) hash-indexed duplicate detection & order preservation.
    {
        loia::StrBuf sb;
        sb.push_back('{');
        for (int i = 0; i < 2000; ++i) {
            if (i != 0) sb.push_back(',');
            loia::format_to(sb, "\"k_{}\":{}", i, i * 3);
        }
        sb.push_back('}');

        auto ok = loia::from_json<loia::JsonKvMap<loia::i32>>(sb.view());
        REQUIRE(ok.has_value(), "{}", ok.error().detail.c_str());
        REQUIRE(ok->size() == 2000u);
        CHECK(ok->entries[0].first.view() == "k_0");
        CHECK(ok->entries[0].second == 0);
        CHECK(ok->entries[1999].first.view() == "k_1999");
        CHECK(ok->entries[1999].second == 5997);

        auto ok_dom = loia::from_json_dom<loia::JsonKvMap<loia::i32>>(*loia::parse_json(sb.view()));
        REQUIRE(ok_dom.has_value());
        CHECK(*ok_dom == *ok);

        // Duplicate key at the very end must be rejected in O(N).
        loia::StrBuf dup_sb;
        dup_sb.append(sb.view().substr(0, sb.size() - 1));
        dup_sb.append(",\"k_0\":999}");
        auto dup = loia::from_json<loia::JsonKvMap<loia::i32>>(dup_sb.view());
        REQUIRE(!dup.has_value());
        CHECK(dup.error().code == loia::JsonErrorCode::DuplicateKey);
        CHECK(dup.error().path.view() == "k_0");
    }

    // 8. Custom JsonCodec::write observing/reallocating external StrBuf & calling w.view() mid-encode.
    for (int indent : {-1, 2}) {
        loia::StrBuf ext;
        loia::String seen_view;
        CustomCallbackDoc doc{.before = 1, .custom = {.ext_buf = &ext, .observed_view = &seen_view, .value = 42}, .after = 2};
        loia::JsonWriter w(ext, {.indent = indent});
        loia::to_json(w, doc);
        if (indent < 0) {
            CHECK(ext.view() == R"({"before":1,"custom":42,"after":2})");
            CHECK(seen_view.view() == R"({"before":1,"custom":42)");
        } else {
            CHECK(ext.view() == "{\n  \"before\": 1,\n  \"custom\": 42,\n  \"after\": 2\n}");
        }

        // Owned JsonWriter calling w.view() inside custom codec callback.
        loia::String owned_seen;
        CustomCallbackDoc owned_doc{.before = 3, .custom = {.ext_buf = nullptr, .observed_view = &owned_seen, .value = 9}, .after = 4};
        loia::JsonWriter ow({.indent = indent});
        loia::to_json(ow, owned_doc);
        if (indent < 0) {
            CHECK(ow.view() == R"({"before":3,"custom":9,"after":4})");
            CHECK(owned_seen.view() == R"({"before":3,"custom":9)");
        }
    }

    // 9. Custom JsonCodec on enum under LastWins must receive a fresh default value per duplicate key.
    {
        const loia::StrView dup_flags = R"({"flags":1,"flags":2})";
        auto dec_text = loia::from_json<LastWinsCodecEnumDoc>(dup_flags);
        REQUIRE(dec_text.has_value());
        CHECK(dec_text->flags == OrAccumFlags::Write);

        auto dec_dom = loia::from_json_dom<LastWinsCodecEnumDoc>(*loia::parse_json(dup_flags));
        REQUIRE(dec_dom.has_value());
        CHECK(dec_dom->flags == OrAccumFlags::Write);
    }

    // 10. Nested reflected aggregates containing mutable members (skipped or unskipped) must compile & round-trip.
    {
        const loia::StrView raw = R"({"inner":{"a":11,"cache":3},"skipped_inner":{"a":19},"direct_mut":{"x":23}})";
        auto dec_text = loia::from_json<OuterWithMutable>(raw);
        REQUIRE(dec_text.has_value(), "{}", dec_text.error().detail.c_str());
        CHECK(dec_text->inner.a == 11);
        CHECK(dec_text->inner.cache == 3);
        CHECK(dec_text->skipped_inner.a == 19);
        CHECK(dec_text->skipped_inner.cache == 0);
        CHECK(dec_text->direct_mut.x == 23);

        auto dec_dom = loia::from_json_dom<OuterWithMutable>(*loia::parse_json(raw));
        REQUIRE(dec_dom.has_value(), "{}", dec_dom.error().detail.c_str());
        CHECK(dec_dom->inner.a == 11);
        CHECK(dec_dom->skipped_inner.a == 19);
        CHECK(dec_dom->direct_mut.x == 23);
    }
}

TEST("JsonReflectTest/NullPolicyRejectTypeWide") {
    // Absent fields succeed and leave all Optionals empty and JsonNullable absent.
    {
        auto dec = loia::from_json<jrt::StrictNullDoc>("{}");
        REQUIRE(dec.has_value(), "{}", dec.error().detail.c_str());
        CHECK(!dec->flag.has_value());
        CHECK(!dec->count.has_value());
        CHECK(!dec->label.has_value());
        CHECK(!dec->pt.has_value());
        CHECK(!dec->nums.has_value());
        CHECK(!dec->frac.has_value());
        CHECK(!dec->std_label.has_value());
        CHECK(!dec->std_num.has_value());
        CHECK(!dec->kv.has_value());
        CHECK(!dec->j.has_value());
        CHECK(!dec->raw.has_value());
        CHECK(dec->nullable_val.is_absent());
        CHECK(dec->nullable_json.is_absent());

        auto dom_dec = loia::from_json_dom<jrt::StrictNullDoc>(*loia::parse_json("{}"));
        REQUIRE(dom_dec.has_value(), "{}", dom_dec.error().detail.c_str());
        CHECK(*dom_dec == *dec);
    }

    // JsonNullable still accepts explicit JSON null even under JsonNullPolicy::Reject.
    {
        const loia::StrView wire = R"({"nullable_val":null,"nullable_json":null})";
        auto dec = loia::from_json<jrt::StrictNullDoc>(wire);
        REQUIRE(dec.has_value(), "{}", dec.error().detail.c_str());
        CHECK(dec->nullable_val.is_null());
        CHECK(dec->nullable_json.is_null());

        auto dom_dec = loia::from_json_dom<jrt::StrictNullDoc>(*loia::parse_json(wire));
        REQUIRE(dom_dec.has_value(), "{}", dom_dec.error().detail.c_str());
        CHECK(dom_dec->nullable_val.is_null());
        CHECK(dom_dec->nullable_json.is_null());
    }

    // Valid non-null values decode cleanly across both text and DOM (including Optional<loia::Json> and Optional<loia::JsonRaw>).
    {
        const loia::StrView wire =
            R"({"flag":true,"count":-7,"big":-9000000000,"ucount":42,"ubig":9000000000,"ratio_f32":1.5,"ratio":2.25,"label":"hi","pt":{"x":3,"y":4},"nums":[1,2],"frac":"3/4","std_label":"std","std_num":9,"kv":{"k":11},"j":42,"raw":[1,2],"nullable_val":5,"nullable_json":"ok"})";
        auto dec = loia::from_json<jrt::StrictNullDoc>(wire);
        REQUIRE(dec.has_value(), "{} at {}", dec.error().detail.c_str(), dec.error().path.c_str());
        CHECK(dec->flag == loia::Optional<bool>(true));
        CHECK(dec->count == loia::Optional<loia::i32>(-7));
        CHECK(dec->big == loia::Optional<loia::i64>(-9000000000LL));
        CHECK(dec->ucount == loia::Optional<loia::u32>(42u));
        CHECK(dec->ubig == loia::Optional<loia::u64>(9000000000ULL));
        CHECK(dec->ratio_f32 == loia::Optional<loia::f32>(1.5f));
        CHECK(dec->ratio == loia::Optional<loia::f64>(2.25));
        CHECK(dec->label == loia::Optional<loia::String>(loia::String("hi")));
        CHECK(dec->pt == loia::Optional<jrt::Point>(jrt::Point{3, 4}));
        REQUIRE(dec->nums.has_value());
        CHECK(dec->nums->size() == 2u);
        CHECK(dec->frac == loia::Optional<jrt::Fraction>(jrt::Fraction{3, 4}));
        CHECK(dec->std_label == std::optional<std::string>("std"));
        CHECK(dec->std_num == std::optional<int>(9));
        REQUIRE(dec->kv.has_value());
        REQUIRE(dec->kv->size() == 1u);
        CHECK((*dec->kv)[0].second == 11);
        REQUIRE(dec->j.has_value());
        CHECK(dec->j->try_i64() == loia::Optional<loia::i64>(42));
        REQUIRE(dec->raw.has_value());
        CHECK(dec->raw->json.view() == "[1,2]");
        CHECK((dec->nullable_val == loia::JsonNullable<loia::i32>::of(5)));
        CHECK((dec->nullable_json == loia::JsonNullable<loia::Json>::of(loia::Json("ok"))));

        auto dom_dec = loia::from_json_dom<jrt::StrictNullDoc>(*loia::parse_json(wire));
        REQUIRE(dom_dec.has_value(), "{}", dom_dec.error().detail.c_str());
        CHECK(*dom_dec == *dec);
    }

    // Explicit null on any Optional field must fail with inner Expected* code (or ConstraintViolated for null-accepting inner types), exact path, and exact offset.
    struct RejectCase {
        loia::StrView json;
        loia::StrView field;
        loia::JsonErrorCode expected_code;
    };

    const RejectCase cases[] = {
        {R"({"flag": null})", "flag", loia::JsonErrorCode::ExpectedBool},
        {R"({"count": null})", "count", loia::JsonErrorCode::ExpectedInt},
        {R"({"big": null})", "big", loia::JsonErrorCode::ExpectedInt},
        {R"({"ucount": null})", "ucount", loia::JsonErrorCode::ExpectedInt},
        {R"({"ubig": null})", "ubig", loia::JsonErrorCode::ExpectedInt},
        {R"({"ratio_f32": null})", "ratio_f32", loia::JsonErrorCode::ExpectedNumber},
        {R"({"ratio": null})", "ratio", loia::JsonErrorCode::ExpectedNumber},
        {R"({"label": null})", "label", loia::JsonErrorCode::ExpectedString},
        {R"({"pt": null})", "pt", loia::JsonErrorCode::ExpectedObject},
        {R"({"nums": null})", "nums", loia::JsonErrorCode::ExpectedArray},
        {R"({"frac": null})", "frac", loia::JsonErrorCode::ExpectedString},
        {R"({"std_label": null})", "std_label", loia::JsonErrorCode::ExpectedString},
        {R"({"std_num": null})", "std_num", loia::JsonErrorCode::ExpectedInt},
        {R"({"kv": null})", "kv", loia::JsonErrorCode::ExpectedObject},
        {R"({"j": null})", "j", loia::JsonErrorCode::ConstraintViolated},
        {R"({"raw": null})", "raw", loia::JsonErrorCode::ConstraintViolated},
    };
    for (const RejectCase &c : cases) {
        const loia::Optional<loia::usize> null_off = c.json.find("null");
        REQUIRE(null_off.has_value());

        auto text_res = loia::from_json<jrt::StrictNullDoc>(c.json);
        REQUIRE(!text_res.has_value(), "{}", c.field.data());
        CHECK(text_res.error().code == c.expected_code, "{}", c.field.data());
        CHECK(text_res.error().path.view() == c.field, "{}", c.field.data());
        CHECK(text_res.error().offset == *null_off, "{}", c.field.data());
        if (c.expected_code == loia::JsonErrorCode::ConstraintViolated) {
            CHECK(text_res.error().detail.view() == "unexpected null", "{}", c.field.data());
        }

        auto dom_parsed = loia::parse_json(c.json);
        REQUIRE(dom_parsed.has_value());
        auto dom_res = loia::from_json_dom<jrt::StrictNullDoc>(*dom_parsed);
        REQUIRE(!dom_res.has_value(), "{}", c.field.data());
        CHECK(dom_res.error().code == c.expected_code, "{}", c.field.data());
        CHECK(dom_res.error().path.view() == c.field, "{}", c.field.data());
        if (c.expected_code == loia::JsonErrorCode::ConstraintViolated) {
            CHECK(dom_res.error().detail.view() == "unexpected null", "{}", c.field.data());
        }
    }

    // Nested struct paths & offsets under JsonNullPolicy::Reject.
    {
        const loia::StrView null_child = R"({"child": null})";
        auto t_res = loia::from_json<jrt::StrictNullParent>(null_child);
        REQUIRE(!t_res.has_value());
        CHECK(t_res.error().code == loia::JsonErrorCode::ExpectedObject);
        CHECK(t_res.error().path.view() == "child");
        CHECK(t_res.error().offset == *null_child.find("null"));

        auto d_res = loia::from_json_dom<jrt::StrictNullParent>(*loia::parse_json(null_child));
        REQUIRE(!d_res.has_value());
        CHECK(d_res.error().code == loia::JsonErrorCode::ExpectedObject);
        CHECK(d_res.error().path.view() == "child");

        const loia::StrView nested_bad = R"({"child": {"count": null}})";
        auto nt_res = loia::from_json<jrt::StrictNullParent>(nested_bad);
        REQUIRE(!nt_res.has_value());
        CHECK(nt_res.error().code == loia::JsonErrorCode::ExpectedInt);
        CHECK(nt_res.error().path.view() == "child.count");
        CHECK(nt_res.error().offset == *nested_bad.find("null"));

        auto nd_res = loia::from_json_dom<jrt::StrictNullParent>(*loia::parse_json(nested_bad));
        REQUIRE(!nd_res.has_value());
        CHECK(nd_res.error().code == loia::JsonErrorCode::ExpectedInt);
        CHECK(nd_res.error().path.view() == "child.count");

        const loia::StrView nested_nullable_ok = R"({"child": {"nullable_val": null}})";
        auto ok_t = loia::from_json<jrt::StrictNullParent>(nested_nullable_ok);
        REQUIRE(ok_t.has_value(), "{}", ok_t.error().detail.c_str());
        REQUIRE(ok_t->child.has_value());
        CHECK(ok_t->child->nullable_val.is_null());

        auto ok_d = loia::from_json_dom<jrt::StrictNullParent>(*loia::parse_json(nested_nullable_ok));
        REQUIRE(ok_d.has_value(), "{}", ok_d.error().detail.c_str());
        REQUIRE(ok_d->child.has_value());
        CHECK(ok_d->child->nullable_val.is_null());
    }
}

TEST("JsonReflectTest/PerFieldRejectNullModifier") {
    // Absent fields and null on untagged loose_i32 + nullable_str succeed.
    {
        const loia::StrView wire = R"({"loose_i32":null,"nullable_str":null})";
        auto dec = loia::from_json<jrt::PerFieldNullDoc>(wire);
        REQUIRE(dec.has_value(), "{}", dec.error().detail.c_str());
        CHECK(!dec->strict_i32.has_value());
        CHECK(!dec->loose_i32.has_value());
        CHECK(!dec->strict_str.has_value());
        CHECK(!dec->strict_bool.has_value());
        CHECK(!dec->strict_vec.has_value());
        CHECK(!dec->strict_pt.has_value());
        CHECK(!dec->strict_frac.has_value());
        CHECK(!dec->strict_std_opt.has_value());
        CHECK(!dec->strict_ranged.has_value());
        CHECK(!dec->strict_json.has_value());
        CHECK(dec->nullable_str.is_null());

        auto dom_dec = loia::from_json_dom<jrt::PerFieldNullDoc>(*loia::parse_json(wire));
        REQUIRE(dom_dec.has_value(), "{}", dom_dec.error().detail.c_str());
        CHECK(*dom_dec == *dec);
    }

    // Valid values for all fields (including constrained strict_ranged and strict_json) succeed.
    {
        const loia::StrView wire =
            R"({"strict_i32":1,"loose_i32":2,"strict_str":"ok","strict_bool":false,"strict_vec":[7,8],"strict_pt":{"x":1,"y":2},"strict_frac":"2/3","strict_std_opt":5,"strict_ranged":9,"strict_json":42,"nullable_str":"hi"})";
        auto dec = loia::from_json<jrt::PerFieldNullDoc>(wire);
        REQUIRE(dec.has_value(), "{}", dec.error().detail.c_str());
        CHECK(dec->strict_i32 == loia::Optional<loia::i32>(1));
        CHECK(dec->strict_bool == loia::Optional<bool>(false));
        CHECK(dec->strict_ranged == loia::Optional<loia::i32>(9));
        REQUIRE(dec->strict_json.has_value());
        CHECK(dec->strict_json->try_i64() == loia::Optional<loia::i64>(42));
        CHECK((dec->nullable_str == loia::JsonNullable<loia::String>::of(loia::String("hi"))));

        auto dom_dec = loia::from_json_dom<jrt::PerFieldNullDoc>(*loia::parse_json(wire));
        REQUIRE(dom_dec.has_value(), "{}", dom_dec.error().detail.c_str());
        CHECK(*dom_dec == *dec);
    }

    // Explicit null on every json_reject_null field fails on both text and DOM with exact code, path, and offset.
    struct FieldRejectCase {
        loia::StrView json;
        loia::StrView field;
        loia::JsonErrorCode expected_code;
    };

    const FieldRejectCase cases[] = {
        {R"({"loose_i32":null,"strict_i32":null})", "strict_i32", loia::JsonErrorCode::ExpectedInt},
        {R"({"strict_str": null})", "strict_str", loia::JsonErrorCode::ExpectedString},
        {R"({"strict_bool": null})", "strict_bool", loia::JsonErrorCode::ExpectedBool},
        {R"({"strict_vec": null})", "strict_vec", loia::JsonErrorCode::ExpectedArray},
        {R"({"strict_pt": null})", "strict_pt", loia::JsonErrorCode::ExpectedObject},
        {R"({"strict_frac": null})", "strict_frac", loia::JsonErrorCode::ExpectedString},
        {R"({"strict_std_opt": null})", "strict_std_opt", loia::JsonErrorCode::ExpectedInt},
        {R"({"strict_ranged": null})", "strict_ranged", loia::JsonErrorCode::ExpectedInt},
        {R"({"strict_json": null})", "strict_json", loia::JsonErrorCode::ConstraintViolated},
    };
    for (const FieldRejectCase &c : cases) {
        const loia::Optional<loia::usize> null_off = c.json.rfind("null");
        REQUIRE(null_off.has_value());

        auto text_res = loia::from_json<jrt::PerFieldNullDoc>(c.json);
        REQUIRE(!text_res.has_value(), "{}", c.field.data());
        CHECK(text_res.error().code == c.expected_code, "{}", c.field.data());
        CHECK(text_res.error().path.view() == c.field, "{}", c.field.data());
        CHECK(text_res.error().offset == *null_off, "{}", c.field.data());
        if (c.expected_code == loia::JsonErrorCode::ConstraintViolated) {
            CHECK(text_res.error().detail.view() == "unexpected null", "{}", c.field.data());
        }

        auto dom_parsed = loia::parse_json(c.json);
        REQUIRE(dom_parsed.has_value());
        auto dom_res = loia::from_json_dom<jrt::PerFieldNullDoc>(*dom_parsed);
        REQUIRE(!dom_res.has_value(), "{}", c.field.data());
        CHECK(dom_res.error().code == c.expected_code, "{}", c.field.data());
        CHECK(dom_res.error().path.view() == c.field, "{}", c.field.data());
        if (c.expected_code == loia::JsonErrorCode::ConstraintViolated) {
            CHECK(dom_res.error().detail.view() == "unexpected null", "{}", c.field.data());
        }
    }
}

} // namespace
