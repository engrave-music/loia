#include <string>
#include <vector>

#include <loia/macros/test.h>

import loia;
import loia.reflect;
import loia.test;

namespace descriptor_modes {

// i16 has no direct-dispatch kind, so each leaf must use a Custom thunk.
struct Leaf {
    loia::i16 value = 0;
};

struct Parent {
    Leaf child{};
    loia::Optional<Leaf> opt;
    loia::Vec<Leaf> rows;
};

using Tagged = loia::Variant<Leaf, Parent>;

} // namespace descriptor_modes

template <>
struct loia::JsonMeta<descriptor_modes::Tagged> {
    static constexpr auto tag = loia::json_tag("type", loia::Array<loia::StrView, 2>{"leaf", "parent"}, loia::usize(0));
};

template <>
struct loia::JsonMeta<descriptor_modes::Parent> {
    static constexpr auto duplicate = loia::JsonDuplicatePolicy::LastWins;
};

namespace allocating_defaults {

// Transient allocations work during constant evaluation, but a constexpr
// object retaining this storage would be ill-formed.
struct Transient {
    std::string title = "a default string that exceeds the small string buffer";
    std::vector<int> values = {4, 5, 6};
};

struct Nested {
    loia::String title = "longer than the inline storage of a Loia string";
    bool operator==(const Nested &) const = default;
};

struct Record {
    loia::String label = "non-empty";
    loia::Vec<int> values = loia::Vec<int>::of(1, 2, 3);
    loia::Optional<loia::String> note{loia::in_place, "another long string that requires allocation"};
    Nested nested{};
    bool operator==(const Record &) const = default;
};

struct Required {
    int key = 42;
    Record data{};
};

} // namespace allocating_defaults

template <>
struct loia::JsonMeta<allocating_defaults::Record> {
    static constexpr auto missing = loia::JsonMissingPolicy::Keep;
};

template <>
struct loia::JsonMeta<allocating_defaults::Nested> {
    static constexpr auto missing = loia::JsonMissingPolicy::Keep;
};

namespace {

using namespace allocating_defaults;
using namespace loia;

using detail::StructDescMode;
using descriptor_modes::Parent;

template <StructDescMode Mode>
void check_descriptors() {
    const auto fields = detail::struct_object_desc<Parent, Mode>().fields;
    REQUIRE(fields.size() == 3);
    REQUIRE(fields[0].kind == detail::JsonFieldKind::NestedObject);
    REQUIRE(fields[1].kind == detail::JsonFieldKind::OptNestedObject);
    REQUIRE(fields[2].kind == detail::JsonFieldKind::VecNestedObject);
    // LastWins needs a reader to reset a previously decoded nested object.
    CHECK((fields[0].read_text != nullptr) == (Mode == StructDescMode::DecodeText));
    CHECK((fields[0].read_dom != nullptr) == (Mode == StructDescMode::DecodeDom));
    CHECK((fields[0].write == nullptr));
    const auto *leaf = fields[0].sub.ptr;
    REQUIRE(leaf != nullptr);
    CHECK(fields[1].sub.ptr == leaf);
    REQUIRE((fields[2].sub.fn != nullptr));
    CHECK(fields[2].sub.fn() == leaf);
    CHECK((leaf->mark_defaults != nullptr) == (Mode == StructDescMode::Encode));
    REQUIRE(leaf->fields.size() == 1);
    const auto &value = leaf->fields[0];
    REQUIRE(value.kind == detail::JsonFieldKind::Custom);
    CHECK((value.write != nullptr) == (Mode == StructDescMode::Encode));
    CHECK((value.read_text != nullptr) == (Mode == StructDescMode::DecodeText));
    CHECK((value.read_dom != nullptr) == (Mode == StructDescMode::DecodeDom));

    const auto &tag = detail::tagged_alt_desc<descriptor_modes::Tagged, 0, descriptor_modes::Leaf, Mode>().fields[0];
    CHECK((tag.read_text != nullptr) == (Mode == StructDescMode::DecodeText));
    CHECK((tag.read_dom != nullptr) == (Mode == StructDescMode::DecodeDom));
}

constexpr StrView nested_json = R"({"child":{"value":-7},"opt":{"value":8},"rows":[{"value":9}]})";

TEST("reflect/encode_descriptors") {
    check_descriptors<StructDescMode::Encode>();
    Parent obj{};
    obj.child.value = -7;
    obj.opt.emplace().value = 8;
    obj.rows.emplace_back().value = 9;
    CHECK(to_json(obj) == nested_json);
}

TEST("reflect/text_descriptors") {
    check_descriptors<StructDescMode::DecodeText>();
    REQUIRE_UNWRAP(obj, from_json<Parent>(nested_json));
    CHECK(obj.child.value == -7);
    REQUIRE(obj.opt.has_value());
    CHECK(obj.opt->value == 8);
    REQUIRE(obj.rows.size() == 1);
    CHECK(obj.rows[0].value == 9);
}

TEST("reflect/dom_descriptors") {
    check_descriptors<StructDescMode::DecodeDom>();
    REQUIRE_UNWRAP(dom, parse_json(nested_json));
    REQUIRE_UNWRAP(obj, from_json_dom<Parent>(dom));
    CHECK(obj.child.value == -7);
    REQUIRE(obj.opt.has_value());
    CHECK(obj.opt->value == 8);
    REQUIRE(obj.rows.size() == 1);
    CHECK(obj.rows[0].value == 9);
}

static_assert(reflect::ConstexprExemplar<Transient>);
static_assert(reflect::field_name<Transient, 1>() == "values");
static_assert(reflect::field_count<Record> == 4);
static_assert(reflect::field_name<Record, 0>() == "label");
static_assert(reflect::field_names<Record>()[1] == "values");
static_assert(reflect::field_index_of(&Record::note) == 2);
static_assert(reflect::field_name<Record, 3>() == "nested");
static_assert(reflect::field_name<Nested, 0>() == "title");

TEST("reflect/allocating_initializers_addresses_and_iteration") {
    Record obj;
    usize count = 0;
    reflect::for_each_field(obj, [&](auto index, StrView name, auto &field) {
        constexpr usize i = decltype(index)::value;
        CHECK(i == count);
        CHECK(name == reflect::field_names<Record>()[i]);
        CHECK(&field == &reflect::get_field<i>(obj));
        const usize actual = reinterpret_cast<uptr>(&field) - reinterpret_cast<uptr>(&obj);
        CHECK((detail::reflected_member_offset<Record, i>() == actual));
        ++count;
    });
    CHECK(count == 4);
    CHECK(obj.label == "non-empty");
    CHECK(obj.values.size() == 3);
    REQUIRE(obj.note.has_value());
    CHECK(obj.note->size() > String::sso_capacity);
    CHECK(obj.nested.title.size() > String::sso_capacity);
}

TEST("reflect/allocating_initializers_json") {
    const Transient transient;
    REQUIRE_UNWRAP(round_trip, from_json<Transient>(to_json(transient)));
    CHECK(round_trip.title == transient.title);
    CHECK(round_trip.values == transient.values);

    Record obj;
    const String text = to_json(obj);
    CHECK(text.contains(R"("label":"non-empty","values":[1,2,3])"));
    REQUIRE_UNWRAP(decoded, from_json<Record>(text));
    CHECK(decoded == obj);
    REQUIRE_UNWRAP(dom_decoded, from_json_dom<Record>(to_json_dom(obj)));
    CHECK(dom_decoded == obj);

    CHECK(to_json(obj, {.skip_defaults = true}) == "{}");
    REQUIRE_UNWRAP(defaulted, from_json<Record>("{}"));
    CHECK(defaulted == obj);
    obj.values = Vec<int>::of(7, 8);
    obj.nested.title = "changed";
    const String compact = to_json(obj, {.sort_keys = true, .skip_defaults = true});
    CHECK(compact == R"({"nested":{"title":"changed"},"values":[7,8]})");
    REQUIRE_UNWRAP(changed, from_json<Record>(compact));
    CHECK(changed == obj);
    const String pretty = to_json(obj, {.indent = 2, .skip_defaults = true});
    REQUIRE_UNWRAP(pretty_decoded, from_json<Record>(pretty));
    CHECK(pretty_decoded == obj);

    obj.note.reset();
    const String cleared = to_json(obj, {.skip_defaults = true});
    CHECK(cleared.contains(R"("note":null)"));
    REQUIRE_UNWRAP(without_note, from_json<Record>(cleared));
    CHECK(without_note == obj);
    CHECK(to_json(Required{}, {.skip_defaults = true}) == R"({"key":42,"data":{}})");
}

} // namespace
