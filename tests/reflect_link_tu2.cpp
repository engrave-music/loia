#include <loia/diag.h>
#include <loia/effect.h>
#include <loia/json_reflect.h>
#include <loia/reflect.h>

namespace reflect_link_test {

struct SharedLinkRecord {
    loia::String label{};
    loia::i32 count = 0;
    loia::Optional<loia::f64> weight{};

    bool operator==(const SharedLinkRecord &) const = default;
};

loia::StrView tu2_field_name_0() noexcept { return loia::reflect::field_name<SharedLinkRecord, 0>(); }

loia::StrView tu2_field_name_1() noexcept { return loia::reflect::field_name<SharedLinkRecord, 1>(); }

const loia::Array<loia::StrView, 3> *tu2_field_names_ptr() noexcept { return &loia::reflect::field_names<SharedLinkRecord>(); }

loia::String tu2_encode_shared(const SharedLinkRecord &rec) { return loia::to_json(rec); }

loia::Expected<SharedLinkRecord, loia::JsonDecodeError> tu2_decode_shared(loia::StrView text) {
    return loia::from_json<SharedLinkRecord>(text);
}

loia::Json tu2_encode_shared_dom(const SharedLinkRecord &rec) { return loia::to_json_dom(rec); }

loia::Expected<SharedLinkRecord, loia::JsonDecodeError> tu2_decode_shared_dom(loia::JsonRef ref) {
    return loia::from_json_dom<SharedLinkRecord>(ref);
}

struct SharedCrossTuEffect {
    using Request = int;
    using Reply = int;

    static int default_handle(const int &x) noexcept { return x; }
};

struct SharedCrossTuDiag {
    int code = 0;
};

int tu2_perform_shared_effect(int x) noexcept { return loia::perform<SharedCrossTuEffect>(x); }

bool tu2_emit_shared_diag(int code) noexcept { return loia::emplace_diag<SharedCrossTuDiag>(code); }

} // namespace reflect_link_test
