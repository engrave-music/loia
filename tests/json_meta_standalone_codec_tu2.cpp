// Second TU: includes the model header (which used ONLY <loia/json_meta.h>) alongside
// <loia/json_reflect.h> to verify cross-TU specialization discovery and fast-path RawLayout codecs.
#include <loia/json_reflect.h>

#include "tests/json_meta_standalone_model.h"

namespace json_meta_standalone {

int run_cross_tu_json_codec_checks() noexcept {
    // Full round-trip covering JsonEnum, JsonMeta (rename, null_policy, json_fields, json_range,
    // json_non_empty, json_max_chars, json_key, json_emit_null), JsonNullable, JsonRaw, JsonKvMap,
    // OptNestedObject, VecNestedObject, and Optional<EmptyMarker>.
    const loia::StrView input =
        R"({"priority":"high","primary":{"itemId":7,"displayName":"alpha","note":"first"},"extras":[{"itemId":8,"displayName":"beta"},{"itemId":9,"displayName":"gamma","note":"third"}],"marker":{},"revision":null,"opaque":[1,true,"x"],"scores":{"a":10,"b":20}})";

    auto decoded = loia::from_json<Envelope>(input);
    if (!decoded) return 30;
    if (decoded->priority != Priority::High) return 31;
    if (!decoded->primary || decoded->primary->item_id != 7 || decoded->primary->display_name.view() != "alpha" ||
        !decoded->primary->remark || decoded->primary->remark->view() != "first") {
        return 32;
    }
    if (decoded->extras.size() != 2 || decoded->extras[0].item_id != 8 || decoded->extras[0].remark.has_value() ||
        decoded->extras[1].item_id != 9 || !decoded->extras[1].remark || decoded->extras[1].remark->view() != "third") {
        return 33;
    }
    if (!decoded->marker.has_value()) return 34;
    if (!decoded->revision.is_null()) return 35;
    if (decoded->opaque.json.view() != "[1,true,\"x\"]") return 36;
    if (decoded->scores.size() != 2 || decoded->scores.entries[0].first.view() != "a" || decoded->scores.entries[0].second != 10 ||
        decoded->scores.entries[1].first.view() != "b" || decoded->scores.entries[1].second != 20) {
        return 37;
    }

    // Encode via fast-path text encoder and verify note:null emission on extras[0] and round-trip equality.
    const loia::String encoded = loia::to_json(*decoded);
    if (!encoded.contains("\"note\":null")) return 38;
    // Item has null_policy = Reject, so decoding a note:null must fail while omitting note succeeds.
    auto reject_null = loia::from_json<Item>(R"({"itemId":1,"displayName":"ok","note":null})");
    if (reject_null.is_ok() || reject_null.error().code != loia::JsonErrorCode::ExpectedString) return 39;

    // Range constraint from JsonMeta declared in json_meta-only header must be enforced.
    auto bad_range = loia::from_json<Item>(R"({"itemId":0,"displayName":"ok"})");
    if (bad_range.is_ok() || bad_range.error().code != loia::JsonErrorCode::ConstraintViolated) return 40;

    // Disengaged Optional<EmptyMarker> and Optional<Item> fast-path encoding.
    Envelope empty_env{};
    empty_env.priority = Priority::Low;
    empty_env.opaque.json.assign("null");
    const loia::String empty_encoded = loia::to_json(empty_env);
    auto empty_rt = loia::from_json<Envelope>(empty_encoded.view());
    if (!empty_rt || *empty_rt != empty_env) return 41;

    // DOM round-trip.
    const loia::Json dom = loia::to_json_dom(empty_env);
    auto dom_rt = loia::from_json_dom<Envelope>(dom);
    if (!dom_rt || *dom_rt != empty_env) return 42;

    // Non-standard-layout nested struct inside Optional and Vec (Optional falls back cleanly to typed access;
    // Vec uses RawLayout<Vec<MixedAccessBox>> compact fast-path).
    const loia::StrView mixed_input = R"({"optBox":{"count":5,"tag":"one"},"boxes":[{"count":1,"tag":"a"},{"count":2,"tag":"b"}]})";
    auto mixed = loia::from_json<MixedHost>(mixed_input);
    if (!mixed || !mixed->opt_box || mixed->opt_box->count != 5 || mixed->opt_box->tag.view() != "one" || mixed->opt_box->secret() != 7 ||
        mixed->boxes.size() != 2 || mixed->boxes[0].count != 1 || mixed->boxes[1].tag.view() != "b") {
        return 43;
    }
    const loia::String mixed_encoded = loia::to_json(*mixed);
    if (mixed_encoded.view() != mixed_input) return 44;

    // Regression: aggregate holding Optional<Item &> must select RawLayout<Optional<Item &>> (has_bool_tag == false),
    // never RawLayout<Optional<Item>>, and encode cleanly via typed access with zero OOB reads.
    struct RefOptHost {
        loia::Optional<Item &> item{};
    };

    RefOptHost ref_empty{};
    if (loia::to_json(ref_empty).view() != "{}") return 45;
    Item target_item{.item_id = 42, .display_name = loia::String("ref"), .remark = loia::nullopt};
    RefOptHost ref_engaged{loia::Optional<Item &>(target_item)};
    const loia::String ref_encoded = loia::to_json(ref_engaged);
    if (ref_encoded.view() != R"({"item":{"itemId":42,"displayName":"ref","note":null}})") return 46;

    return 0;
}

} // namespace json_meta_standalone
