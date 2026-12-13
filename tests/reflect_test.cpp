#include <string>
#include <vector>

#include <loia/macros/test.h>

import loia;
import loia.reflect;
import loia.test;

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
