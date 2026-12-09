#include <loia/json.h>

#include <cfenv>
#include <charconv>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>

#include <loia/algo.h>
#include <loia/test.h>
#include <loia/thread.h>
#include <loia/vec.h>

namespace {

static_assert(sizeof(loia::Json) == 32 && alignof(loia::Json) == 8);
static_assert(sizeof(loia::JsonRef) == 8 && alignof(loia::JsonRef) == 8);
static_assert(loia::is_trivially_copyable_v<loia::JsonRef>);
static_assert(sizeof(loia::JsonArray) == 24 && alignof(loia::JsonArray) == 8);
static_assert(sizeof(loia::JsonObject) == 24 && alignof(loia::JsonObject) == 8);
static_assert(!loia::is_base_of_v<loia::Vec<loia::Json>, loia::JsonArray>);
static_assert(loia::TriviallyRelocatable<loia::Json>);
static_assert(loia::TriviallyRelocatable<loia::JsonRef>);
static_assert(loia::TriviallyRelocatable<loia::JsonArray>);
static_assert(loia::TriviallyRelocatable<loia::JsonObject>);
static_assert(loia::TriviallyRelocatable<loia::Pair<loia::String, loia::Json>>);
static_assert(!loia::TriviallyRelocatable<loia::JsonWriter>);
static_assert(loia::is_copy_assignable_v<loia::Json> && loia::is_nothrow_move_assignable_v<loia::Json>);
static_assert(loia::is_copy_assignable_v<loia::JsonArray> && loia::is_nothrow_move_assignable_v<loia::JsonArray>);
static_assert(loia::is_copy_assignable_v<loia::JsonObject> && loia::is_nothrow_move_assignable_v<loia::JsonObject>);
static_assert(!loia::is_constructible_v<loia::JsonObject, bool>);

// Constexpr empty default construction & constant destruction (required for constexpr reflection exemplars).
inline constexpr loia::Json kConstexprNullJson{};
inline constexpr loia::Json kConstexprNullptrJson(nullptr);
inline constexpr loia::Json kConstexprBoolJson(true);
inline constexpr loia::Json kConstexprIntJson(-42);
inline constexpr loia::Json kConstexprUintJson(42u);
inline constexpr loia::Json kConstexprDoubleJson(3.5);
inline constexpr loia::JsonArray kConstexprEmptyArray{};
inline constexpr loia::JsonObject kConstexprEmptyObject{};
inline constexpr loia::JsonObject kConstexprSortedObject = loia::JsonObject::sorted();
inline constexpr loia::JsonRef kConstexprMissingRef{};
static_assert(kConstexprNullJson.is_null());
static_assert(kConstexprNullptrJson.is_null());
static_assert(kConstexprBoolJson.is_bool());
static_assert(kConstexprIntJson.is_int());
static_assert(kConstexprUintJson.is_uint());
static_assert(kConstexprDoubleJson.is_double());
static_assert(kConstexprEmptyArray.empty() && kConstexprEmptyArray.size() == 0);
static_assert(kConstexprEmptyObject.empty() && !kConstexprEmptyObject.is_sorted());
static_assert(kConstexprSortedObject.empty() && kConstexprSortedObject.is_sorted());
static_assert(kConstexprMissingRef.is_missing() && !kConstexprMissingRef.exists() && !static_cast<bool>(kConstexprMissingRef));

// Pointer types must never implicitly convert to Json(bool), and character types must never convert to Int/Uint.
static_assert(!loia::is_constructible_v<loia::Json, int *>);
static_assert(!loia::is_constructible_v<loia::Json, void *>);
static_assert(!loia::is_constructible_v<loia::Json, const void *>);
static_assert(!loia::is_constructible_v<loia::Json, char>);
static_assert(!loia::is_constructible_v<loia::Json, const char>);
static_assert(!loia::is_constructible_v<loia::Json, char &>);
static_assert(!loia::is_constructible_v<loia::Json, wchar_t>);
static_assert(!loia::is_constructible_v<loia::Json, char8_t>);
static_assert(!loia::is_constructible_v<loia::Json, char16_t>);
static_assert(!loia::is_constructible_v<loia::Json, char32_t>);
static_assert(loia::is_constructible_v<loia::Json, loia::i8>);
static_assert(loia::is_constructible_v<loia::Json, loia::u8>);
static_assert(loia::is_constructible_v<loia::Json, bool>);
static_assert(loia::is_constructible_v<loia::Json, loia::nullptr_t>);
static_assert(loia::is_constructible_v<loia::Json, const char *>);

// Total Json API: subscript returns non-mutating JsonRef; unchecked as_*() and mutating shorthands are removed.
static_assert(loia::SameAs<decltype(loia::declval<const loia::Json &>()["k"]), loia::JsonRef>);
static_assert(loia::SameAs<decltype(loia::declval<const loia::Json &>()[loia::StrView("k")]), loia::JsonRef>);
static_assert(loia::SameAs<decltype(loia::declval<const loia::Json &>()[0]), loia::JsonRef>);
static_assert(loia::SameAs<decltype(loia::declval<loia::Json &>()["k"]), loia::JsonRef>);
static_assert(loia::SameAs<decltype(loia::declval<loia::Json &>()[0]), loia::JsonRef>);

template <class T>
concept HasAsBool = requires(const T &j) { j.as_bool(); };
template <class T>
concept HasAsI64 = requires(const T &j) { j.as_i64(); };
template <class T>
concept HasAsU64 = requires(const T &j) { j.as_u64(); };
template <class T>
concept HasAsF64 = requires(const T &j) { j.as_f64(); };
template <class T>
concept HasAsStr = requires(const T &j) { j.as_str(); };
template <class T>
concept HasAsString = requires(const T &j) { j.as_string(); };
template <class T>
concept HasAsArray = requires(const T &j) { j.as_array(); };
template <class T>
concept HasAsObject = requires(const T &j) { j.as_object(); };
template <class T>
concept HasJsonSet = requires(T &j) { j.set("k", 1); };
template <class T>
concept HasJsonPushBack = requires(T &j) { j.push_back(1); };
template <class T>
concept HasAssignableKeySubscript = requires(T &j) { j["k"] = 1; };
template <class T>
concept HasAssignableKeyJsonSubscript = requires(T &j) { j["x"] = loia::Json(42); };
template <class T>
concept HasAssignableKeyNullptrSubscript = requires(T &j) { j["x"] = nullptr; };
template <class T>
concept HasAssignableKeyRefSubscript = requires(T &j) { j["x"] = j["y"]; };
template <class T>
concept HasAssignableIndexSubscript = requires(T &j) { j[0] = 1; };
template <class T>
concept HasAssignableIndexJsonSubscript = requires(T &j) { j[0] = loia::Json(1); };
template <class T>
concept HasRvalueRef = requires(T &&j) { loia::move(j).ref(); };
template <class T>
concept HasTryIntBool = requires(const T &j) { j.template try_int<bool>(); };

static_assert(!HasAsBool<loia::Json>);
static_assert(!HasAsI64<loia::Json>);
static_assert(!HasAsU64<loia::Json>);
static_assert(!HasAsF64<loia::Json>);
static_assert(!HasAsStr<loia::Json>);
static_assert(!HasAsString<loia::Json>);
static_assert(!HasAsArray<loia::Json>);
static_assert(!HasAsObject<loia::Json>);
static_assert(!HasJsonSet<loia::Json>);
static_assert(!HasJsonPushBack<loia::Json>);
static_assert(!HasAssignableKeySubscript<loia::Json>);
static_assert(!HasAssignableKeyJsonSubscript<loia::Json>);
static_assert(!HasAssignableKeyNullptrSubscript<loia::Json>);
static_assert(!HasAssignableKeyRefSubscript<loia::Json>);
static_assert(!HasAssignableIndexSubscript<loia::Json>);
static_assert(!HasAssignableIndexJsonSubscript<loia::Json>);
static_assert(!HasRvalueRef<loia::Json>);
static_assert(!loia::is_constructible_v<loia::JsonRef, loia::Json &&>);
static_assert(!loia::is_constructible_v<loia::JsonRef, const loia::Json &&>);
static_assert(!loia::is_convertible_v<loia::Json &&, loia::JsonRef>);
static_assert(loia::is_copy_assignable_v<loia::JsonRef> && loia::is_move_assignable_v<loia::JsonRef>);
static_assert(!HasTryIntBool<loia::Json>);
static_assert(!HasTryIntBool<loia::JsonRef>);

// --- UTF-8 validation and repair ---

TEST("JsonUtf8Test/ValidSequences") {
    CHECK(loia::is_valid_utf8(""));
    CHECK(loia::is_valid_utf8("hello world 0123456789"));
    CHECK(loia::is_valid_utf8(loia::StrView("a\0b", 3)));
    // 2-byte bounds: U+0080 and U+07FF
    CHECK(loia::is_valid_utf8("\xC2\x80\xDF\xBF"));
    // 3-byte bounds: U+0800, U+D7FF, U+E000, U+FFFF
    CHECK(loia::is_valid_utf8("\xE0\xA0\x80\xED\x9F\xBF\xEE\x80\x80\xEF\xBF\xBF"));
    // 4-byte bounds: U+10000, U+1F600, U+10FFFF
    CHECK(loia::is_valid_utf8("\xF0\x90\x80\x80\xF0\x9F\x98\x80\xF4\x8F\xBF\xBF"));
}

TEST("JsonUtf8Test/RejectsInvalidSequences") {
    // Overlong encodings
    CHECK(!loia::is_valid_utf8("\xC0\x80"));
    CHECK(!loia::is_valid_utf8("\xC1\xBF"));
    CHECK(!loia::is_valid_utf8("\xE0\x80\x80"));
    CHECK(!loia::is_valid_utf8("\xE0\x9F\xBF"));
    CHECK(!loia::is_valid_utf8("\xF0\x80\x80\x80"));
    CHECK(!loia::is_valid_utf8("\xF0\x8F\xBF\xBF"));
    // UTF-16 surrogates U+D800..U+DFFF
    CHECK(!loia::is_valid_utf8("\xED\xA0\x80"));
    CHECK(!loia::is_valid_utf8("\xED\xB0\x80"));
    CHECK(!loia::is_valid_utf8("\xED\xBF\xBF"));
    // Beyond U+10FFFF
    CHECK(!loia::is_valid_utf8("\xF4\x90\x80\x80"));
    CHECK(!loia::is_valid_utf8("\xF5\x80\x80\x80"));
    CHECK(!loia::is_valid_utf8("\xFE"));
    CHECK(!loia::is_valid_utf8("\xFF"));
    // Lone continuation and truncated sequences
    CHECK(!loia::is_valid_utf8("\x80"));
    CHECK(!loia::is_valid_utf8("\xBF"));
    CHECK(!loia::is_valid_utf8("\xC2"));
    CHECK(!loia::is_valid_utf8("\xE2\x82"));
    CHECK(!loia::is_valid_utf8("\xF0\x9F\x98"));
}

TEST("JsonUtf8Test/RepairMaximalSubparts") {
    const loia::StrView rep = "\xEF\xBF\xBD";

    CHECK(loia::repair_utf8("pure ascii") == "pure ascii");
    CHECK(loia::repair_utf8("\xC3\xA9\xF0\x9F\x98\x80") == "\xC3\xA9\xF0\x9F\x98\x80");
    CHECK(loia::repair_utf8("a\xFF"
                            "b") == loia::String("a") + rep + "b");
    // Two lone continuations -> two separate U+FFFD replacements.
    CHECK(loia::repair_utf8("\x80\x80") == loia::String(rep) + rep);
    // Overlong 3-byte E0 80 AF -> 3 single-byte maximal subparts.
    CHECK(loia::repair_utf8("\xE0\x80\xAF") == loia::String(rep) + rep + rep);
    // Surrogate ED A0 80 -> 3 single-byte maximal subparts.
    CHECK(loia::repair_utf8("\xED\xA0\x80") == loia::String(rep) + rep + rep);
    // Truncated 3-byte E2 82 -> single maximal subpart of length 2.
    CHECK(loia::repair_utf8("\xE2\x82") == rep);
    CHECK(loia::repair_utf8("\xE2\x82X") == loia::String(rep) + "X");
    // Truncated 4-byte F0 9F 98 -> single maximal subpart of length 3.
    CHECK(loia::repair_utf8("\xF0\x9F\x98") == rep);
    // Truncated 4-byte F0 9F followed by valid U+00E9 -> one U+FFFD + U+00E9.
    CHECK(loia::repair_utf8("\xF0\x9F\xC3\xA9") == loia::String(rep) + "\xC3\xA9");
    CHECK(loia::is_valid_utf8(loia::repair_utf8("\xF0\x9F\x80\xFF\xED\xA0\x80\xE2\x82"
                                                "ok")));
}

// --- Error diagnostics ---

TEST("JsonErrorTest/FormatDiagnosticsMultilineAndEdgeCases") {
    const loia::StrView doc = "{\n  \"a\": [1, 2, ]\n}";
    auto parsed = loia::parse_json(doc);
    REQUIRE(!parsed.has_value());
    const loia::JsonError &err = parsed.error();
    CHECK(static_cast<bool>(err));
    CHECK(err.code == loia::JsonErrorCode::UnexpectedChar);
    CHECK(err.offset == 16u);

    const loia::String formatted = loia::format_json_error(err, doc);
    CHECK(formatted == "2:15: UnexpectedChar: trailing comma in array\n  \"a\": [1, 2, ]\n              ^");

    // CRLF line endings strip trailing '\r' from rendered source line.
    const loia::StrView crlf = "{\r\n\t\"k\": 01\r\n}";
    auto crlf_res = loia::parse_json(crlf);
    REQUIRE(!crlf_res.has_value());
    CHECK(crlf_res.error().code == loia::JsonErrorCode::InvalidNumber);
    const loia::String crlf_fmt = loia::format_json_error(crlf_res.error(), crlf);
    CHECK(crlf_fmt.starts_with("2:7: InvalidNumber:"));
    CHECK(crlf_fmt.contains("\n\t\"k\": 01\n\t     ^"));

    // Empty input and out-of-bounds offset clamping.
    const loia::JsonError eof_err{loia::JsonErrorCode::UnexpectedEof, 999, "empty"};
    const loia::String eof_fmt = loia::format_json_error(eof_err, "");
    CHECK(eof_fmt == "1:1: UnexpectedEof: empty\n\n^");

    // First-error-wins on JsonReader.
    loia::JsonReader r("123");
    CHECK(!r.has_error());
    r.fail(loia::JsonErrorCode::MissingKey, 1, "first");
    r.fail(loia::JsonErrorCode::UnknownKey, 2, "second");
    CHECK(r.error().code == loia::JsonErrorCode::MissingKey);
    CHECK(r.error().offset == 1u);
    CHECK(r.error().detail == "first");

    // Very long line (> 160 chars) clips with ellipsis and aligns caret.
    loia::String long_line = loia::String::repeated(' ', 220);
    long_line.append("01");
    auto long_res = loia::parse_json(long_line);
    REQUIRE(!long_res.has_value());
    const loia::String long_fmt = loia::format_json_error(long_res.error(), long_line);
    CHECK(long_fmt.starts_with("1:221: InvalidNumber:"));
    CHECK(long_fmt.contains("..."));
    CHECK(long_fmt.ends_with("^"));
}

// --- Strict RFC 8259 JsonReader ---

TEST("JsonReaderTest/BomWhitespaceAndTrailingContent") {
    const loia::StrView bom_ok = "\xEF\xBB\xBF {\"k\": 1} \r\n\t";
    auto ok = loia::parse_json(bom_ok);
    REQUIRE(ok.has_value());
    CHECK((*ok)["k"].try_i64() == loia::Optional<loia::i64>(1));

    // Byte offset in errors reflects original input including 3-byte BOM.
    const loia::StrView bom_err = "\xEF\xBB\xBF{\"k\":01}";
    auto err = loia::parse_json(bom_err);
    REQUIRE(!err.has_value());
    CHECK(err.error().code == loia::JsonErrorCode::InvalidNumber);
    CHECK(err.error().offset == 8u);

    // allow_bom = false rejects leading BOM at offset 0.
    loia::JsonReadOptions no_bom;
    no_bom.allow_bom = false;
    auto rejected = loia::parse_json(bom_ok, no_bom);
    REQUIRE(!rejected.has_value());
    CHECK(rejected.error().offset == 0u);

    // Double BOM only strips one.
    auto double_bom = loia::parse_json("\xEF\xBB\xBF\xEF\xBB\xBF{}");
    REQUIRE(!double_bom.has_value());
    CHECK(double_bom.error().offset == 3u);

    // BOM-only input is EOF at offset 3.
    loia::JsonReader bom_only("\xEF\xBB\xBF");
    CHECK(bom_only.at_end());
    CHECK(bom_only.peek() == loia::JsonToken::Eof);
    CHECK(bom_only.offset() == 3u);

    // Non-RFC-8259 whitespace (\v, \f, NBSP) is rejected.
    CHECK(!loia::parse_json("\v1").has_value());
    CHECK(!loia::parse_json("\f1").has_value());
    CHECK(!loia::parse_json("\xC2\xA0"
                            "1")
               .has_value());

    // Trailing content is rejected.
    for (loia::StrView bad : {"1 2", "{}[]", "truefalse", "null 0", "\"a\"\"b\""}) {
        auto res = loia::parse_json(bad);
        REQUIRE(!res.has_value(), "{}", bad.data());
        CHECK(res.error().code == loia::JsonErrorCode::TrailingContent, "{}", bad.data());
    }
}

TEST("JsonReaderTest/ScalarsNullBoolAndNumbers") {
    // Null and bool.
    {
        loia::JsonReader r("  null  true  false ");
        CHECK(r.peek() == loia::JsonToken::Null);
        CHECK(r.read_null());
        CHECK(r.peek() == loia::JsonToken::Bool);
        bool b = false;
        CHECK(r.read_bool(b));
        CHECK(b);
        CHECK(r.read_bool(b));
        CHECK(!b);
        CHECK(r.expect_eof());
    }
    {
        loia::JsonReader r("123");
        CHECK(!r.read_null());
        CHECK(r.error().code == loia::JsonErrorCode::ExpectedNull);
    }
    {
        loia::JsonReader r("\"true\"");
        bool b = false;
        CHECK(!r.read_bool(b));
        CHECK(r.error().code == loia::JsonErrorCode::ExpectedBool);
    }
    {
        loia::JsonReader r("nul");
        CHECK(!r.read_null());
        CHECK(r.error().code == loia::JsonErrorCode::UnexpectedEof);
    }
    {
        loia::JsonReader r("nope");
        CHECK(!r.read_null());
        CHECK(r.error().code == loia::JsonErrorCode::InvalidSyntax);
    }

    // Integer limits.
    {
        loia::JsonReader r("-9223372036854775808 9223372036854775807 18446744073709551615 -2147483648 2147483647 -0");
        loia::i64 i_min = 0, i_max = 0, neg_zero = 1;
        loia::u64 u_max = 0;
        int n_min = 0, n_max = 0;
        CHECK(r.read_i64(i_min));
        CHECK(r.read_i64(i_max));
        CHECK(r.read_u64(u_max));
        CHECK(r.read_int(n_min));
        CHECK(r.read_int(n_max));
        CHECK(r.read_i64(neg_zero));
        CHECK(r.expect_eof());
        CHECK(i_min == std::numeric_limits<loia::i64>::min());
        CHECK(i_max == std::numeric_limits<loia::i64>::max());
        CHECK(u_max == std::numeric_limits<loia::u64>::max());
        CHECK(n_min == std::numeric_limits<int>::min());
        CHECK(n_max == std::numeric_limits<int>::max());
        CHECK(neg_zero == 0);
    }

    // Integer fractional/exponent rejection and range errors.
    for (loia::StrView non_int : {"1.0", "1.5", "1e2", "0e0", "-0.0"}) {
        loia::JsonReader ri(non_int);
        loia::i64 iv = 0;
        CHECK(!ri.read_i64(iv));
        CHECK(ri.error().code == loia::JsonErrorCode::ExpectedInt);

        loia::JsonReader ru(non_int);
        loia::u64 uv = 0;
        CHECK(!ru.read_u64(uv));
        CHECK(ru.error().code == loia::JsonErrorCode::ExpectedInt);

        loia::JsonReader rn(non_int);
        int nv = 0;
        CHECK(!rn.read_int(nv));
        CHECK(rn.error().code == loia::JsonErrorCode::ExpectedInt);
    }

    {
        loia::JsonReader r("9223372036854775808");
        loia::i64 v = 0;
        CHECK(!r.read_i64(v));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
    {
        loia::JsonReader r("-9223372036854775809");
        loia::i64 v = 0;
        CHECK(!r.read_i64(v));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
    {
        loia::JsonReader r("-1");
        loia::u64 v = 0;
        CHECK(!r.read_u64(v));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
    {
        loia::JsonReader r("18446744073709551616");
        loia::u64 v = 0;
        CHECK(!r.read_u64(v));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
    {
        loia::JsonReader r("2147483648");
        int v = 0;
        CHECK(!r.read_int(v));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
    {
        loia::JsonReader r("-2147483649");
        int v = 0;
        CHECK(!r.read_int(v));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }

    // Floating-point exact values, sign bit, underflow, and overflow.
    {
        loia::JsonReader r("-0.0 0.30000000000000004 1.7976931348623157e+308 5e-324 1e-400 -1e-400 0e999999");
        loia::f64 a = 0, b = 0, c = 0, d = 0, e = 1, f = 1, g = 1;
        CHECK(r.read_f64(a));
        CHECK(r.read_f64(b));
        CHECK(r.read_f64(c));
        CHECK(r.read_f64(d));
        CHECK(r.read_f64(e));
        CHECK(r.read_f64(f));
        CHECK(r.read_f64(g));
        CHECK(r.expect_eof());
        CHECK(a == 0.0);
        CHECK(std::signbit(a));
        CHECK(b == 0.1 + 0.2);
        CHECK(c == std::numeric_limits<double>::max());
        CHECK(d == std::numeric_limits<double>::denorm_min());
        CHECK(e == 0.0);
        CHECK(!std::signbit(e));
        CHECK(f == 0.0);
        CHECK(std::signbit(f));
        CHECK(g == 0.0);
    }

    for (loia::StrView overflow : {"1e309", "-1e309", "1e999999999999999999999"}) {
        loia::JsonReader r(overflow);
        loia::f64 v = 0;
        CHECK(!r.read_f64(v), "{}", overflow.data());
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange, "{}", overflow.data());

        auto dom = loia::parse_json(overflow);
        CHECK(!dom.has_value());
        CHECK(dom.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }

    // Strict RFC 8259 malformed numbers.
    for (loia::StrView bad : {"+1",  "+0",  "01", "-01", "00",    ".5",   "-.5",   "1.",  "0.",   "1.e5",     "1e",       "1E",
                              "1e+", "1e-", "-",  "--1", "1.2.3", "0x10", "1_000", "NaN", "-NaN", "Infinity", "-Infinity"}) {
        loia::JsonReader r(bad);
        loia::f64 v = 0;
        CHECK(!r.read_f64(v), "{}", bad.data());
        CHECK(r.error().code == loia::JsonErrorCode::InvalidNumber, "{}", bad.data());

        auto dom = loia::parse_json(bad);
        CHECK(!dom.has_value(), "{}", bad.data());
    }
}

TEST("JsonReaderTest/StringsEscapesSurrogatesAndUtf8") {
    // Fast escape-free path (short SSO and long heap) plus raw DEL (0x7F).
    {
        loia::String long_raw = loia::String::repeated('x', 64);
        loia::String input = loia::String("\"") + long_raw + "\"";
        loia::JsonReader r(input);
        loia::String out;
        CHECK(r.read_string(out));
        CHECK(out == long_raw);
        CHECK(r.expect_eof());
    }
    {
        loia::JsonReader r("\"\x7F\"");
        loia::String out;
        CHECK(r.read_string(out));
        CHECK(out == "\x7F");
    }

    // All standard escapes + embedded NUL + BMP + surrogate pairs.
    {
        loia::JsonReader r(R"("\"\\\/\b\f\n\r\t\u0000\u0041\u00e9\u4e2d\uD83D\uDE00\uD800\uDC00\uDBFF\uDFFF")");
        loia::String out;
        CHECK(r.read_string(out));
        CHECK(r.expect_eof());
        const loia::StrView expected("\"\\/\b\f\n\r\t\0A\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x98\x80\xF0\x90\x80\x80\xF4\x8F\xBF\xBF", 27);
        CHECK(out.view() == expected);
    }

    // Unescaped control characters 0x00..0x1F rejected.
    for (int ch = 0; ch < 0x20; ++ch) {
        char raw[3] = {'"', static_cast<char>(ch), '"'};
        loia::JsonReader r(loia::StrView(raw, 3));
        loia::String out;
        CHECK(!r.read_string(out), "{}", ch);
        CHECK(r.error().code == loia::JsonErrorCode::InvalidString, "{}", ch);
    }

    // Invalid escapes.
    for (loia::StrView bad : {R"("\'")", R"("\a")", R"("\x41")", R"("\u123")", R"("\u123g")", R"("\uD83D\u123g")"}) {
        loia::JsonReader r(bad);
        loia::String out;
        CHECK(!r.read_string(out), "{}", bad.data());
        CHECK(r.error().code == loia::JsonErrorCode::InvalidEscape, "{}", bad.data());
    }

    // Lone / mismatched surrogates.
    for (loia::StrView bad :
         {R"("\uD800")", R"("\uD83Dabc")", R"("\uD83D\n")", R"("\uD83D\uD83D")", R"("\uD83D\u0041")", R"("\uDC00")", R"("\uDFFF")"}) {
        loia::JsonReader r(bad);
        loia::String out;
        CHECK(!r.read_string(out), "{}", bad.data());
        CHECK(r.error().code == loia::JsonErrorCode::InvalidSurrogate, "{}", bad.data());
    }

    // Truncated string / escape at EOF.
    for (loia::StrView bad : {"\"unterminated", "\"abc\\", "\"\\u12", "\"\\uD83D\\uDE"}) {
        loia::JsonReader r(bad);
        loia::String out;
        CHECK(!r.read_string(out), "{}", bad.data());
        CHECK(r.error().code == loia::JsonErrorCode::UnexpectedEof, "{}", bad.data());
    }

    // Raw invalid UTF-8 rejected by default, accepted when validate_utf8 = false.
    {
        const loia::StrView bad_fast = "\"abc\xFF"
                                       "def\"";
        loia::JsonReader r(bad_fast);
        loia::String out;
        CHECK(!r.read_string(out));
        CHECK(r.error().code == loia::JsonErrorCode::InvalidUtf8);
        CHECK(r.error().offset == 4u);

        loia::JsonReadOptions lax;
        lax.validate_utf8 = false;
        loia::JsonReader r2(bad_fast, lax);
        CHECK(r2.read_string(out));
        CHECK(out.view() == loia::StrView("abc\xFF"
                                          "def",
                                          7));
    }
    {
        const loia::StrView bad_slow = "\"\\n\xED\xA0\x80\"";
        loia::JsonReader r(bad_slow);
        loia::String out;
        CHECK(!r.read_string(out));
        CHECK(r.error().code == loia::JsonErrorCode::InvalidUtf8);
    }
    {
        // Invalid UTF-8 before an escape, and control char after an escape.
        loia::JsonReader r1("\"\xFF\\n\"");
        loia::String out;
        CHECK(!r1.read_string(out));
        CHECK(r1.error().code == loia::JsonErrorCode::InvalidUtf8);
        CHECK(r1.error().offset == 1u);

        loia::JsonReader r2("\"\\n\x01\"");
        CHECK(!r2.read_string(out));
        CHECK(r2.error().code == loia::JsonErrorCode::InvalidString);
        CHECK(r2.error().offset == 3u);
    }
}

TEST("JsonReaderTest/ContainersMaxDepthSkipAndRawSlice") {
    // Pull array + object streaming.
    {
        loia::JsonReader r(R"({"nums":[10,20,30],"empty_arr":[],"empty_obj":{}})");
        REQUIRE(r.begin_object());
        loia::String key;
        bool first_key = true;
        int seen_fields = 0;
        while (r.next_object_key(first_key, key)) {
            ++seen_fields;
            if (key == "nums") {
                REQUIRE(r.begin_array());
                bool first_elem = true;
                int sum = 0;
                while (r.next_array_elem(first_elem)) {
                    int v = 0;
                    REQUIRE(r.read_int(v));
                    sum += v;
                }
                CHECK(!r.has_error());
                CHECK(sum == 60);
            } else if (key == "empty_arr") {
                REQUIRE(r.begin_array());
                bool first_elem = true;
                CHECK(!r.next_array_elem(first_elem));
                CHECK(!r.has_error());
            } else if (key == "empty_obj") {
                REQUIRE(r.begin_object());
                bool first_inner = true;
                loia::String inner_key;
                CHECK(!r.next_object_key(first_inner, inner_key));
                CHECK(!r.has_error());
            } else {
                FAIL("unexpected key: {}", key.c_str());
            }
        }
        CHECK(!r.has_error());
        CHECK(seen_fields == 3);
        CHECK(r.expect_eof());
    }

    // Syntax errors in containers.
    for (loia::StrView bad :
         {"[1,]", "[,1]", "[1,,2]", "[1 2]", "[1", "{\"a\":1,}", "{\"a\" 1}", "{1:2}", "{\"a\":1 \"b\":2}", "{\"a\":1"}) {
        CHECK(!loia::parse_json(bad).has_value(), "{}", bad.data());
        loia::JsonReader sr(bad);
        CHECK(!(sr.skip_value() && sr.expect_eof()), "{}", bad.data());
    }

    // Max depth enforcement and sibling depth restoration.
    {
        loia::JsonReadOptions d0;
        d0.max_depth = 0;
        CHECK(loia::parse_json("42", d0).has_value());
        auto a0 = loia::parse_json("[]", d0);
        REQUIRE(!a0.has_value());
        CHECK(a0.error().code == loia::JsonErrorCode::DepthExceeded);
        auto o0 = loia::parse_json("{}", d0);
        REQUIRE(!o0.has_value());
        CHECK(o0.error().code == loia::JsonErrorCode::DepthExceeded);

        loia::JsonReadOptions d2;
        d2.max_depth = 2;
        CHECK(loia::parse_json(R"([[1], {"a": 2}, [3, 4]])", d2).has_value());
        auto too_deep = loia::parse_json("[[[]]]", d2);
        REQUIRE(!too_deep.has_value());
        CHECK(too_deep.error().code == loia::JsonErrorCode::DepthExceeded);

        loia::JsonReader sr("[[[]]]", d2);
        CHECK(!sr.skip_value());
        CHECK(sr.error().code == loia::JsonErrorCode::DepthExceeded);
    }

    // skip_value validates nested strings/numbers/surrogates.
    {
        loia::JsonReader r(R"({"bad":"\uD800"})");
        CHECK(!r.skip_value());
        CHECK(r.error().code == loia::JsonErrorCode::InvalidSurrogate);
    }
    {
        loia::JsonReader r(R"([1, 01, 2])");
        CHECK(!r.skip_value());
        CHECK(r.error().code == loia::JsonErrorCode::InvalidNumber);
    }

    // read_raw_value tagged-variant lookahead pattern.
    {
        const loia::StrView doc = R"([  {"type":"note","pitch":60} ,  {"type":"rest","dur":4}  ])";
        loia::JsonReader r(doc);
        REQUIRE(r.begin_array());
        bool first = true;
        loia::Vec<loia::StrView> slices;
        while (r.next_array_elem(first)) {
            loia::StrView raw;
            REQUIRE(r.read_raw_value(raw));
            slices.push_back(raw);
        }
        CHECK(!r.has_error());
        CHECK(r.expect_eof());
        REQUIRE(slices.size() == 2u);
        CHECK(slices[0] == R"({"type":"note","pitch":60})");
        CHECK(slices[1] == R"({"type":"rest","dur":4})");

        // Re-parse captured raw slice.
        auto note = loia::parse_json(slices[0]);
        REQUIRE(note.has_value());
        CHECK((*note)["type"].try_str() == loia::Optional<loia::StrView>("note"));
        CHECK((*note)["pitch"].try_i64() == loia::Optional<loia::i64>(60));
    }
}

// --- JsonWriter ---

TEST("JsonWriterTest/CompactPrettyAndNonOwningBuffer") {
    auto write_sample = [](loia::JsonWriter &w) {
        w.begin_object();
        w.key("a");
        w.write_int(1);
        w.key("b");
        w.begin_array();
        w.write_int(2);
        w.write_int(3);
        w.end_array();
        w.key("empty_obj");
        w.begin_object();
        w.end_object();
        w.key("empty_arr");
        w.begin_array();
        w.end_array();
        w.end_object();
    };

    // Compact (indent = -1).
    {
        loia::JsonWriter w;
        write_sample(w);
        CHECK(w.view() == R"({"a":1,"b":[2,3],"empty_obj":{},"empty_arr":[]})");
        loia::String out = w.take();
        CHECK(out == R"({"a":1,"b":[2,3],"empty_obj":{},"empty_arr":[]})");
        CHECK(w.view().empty());
    }

    // Pretty indent = 0.
    {
        loia::JsonWriter w({.indent = 0});
        write_sample(w);
        CHECK(w.view() == "{\n\"a\": 1,\n\"b\": [\n2,\n3\n],\n\"empty_obj\": {},\n\"empty_arr\": []\n}");
    }

    // Pretty indent = 1.
    {
        loia::JsonWriter w({.indent = 1});
        write_sample(w);
        CHECK(w.view() == "{\n \"a\": 1,\n \"b\": [\n  2,\n  3\n ],\n \"empty_obj\": {},\n \"empty_arr\": []\n}");
    }

    // Pretty indent = 2.
    {
        loia::JsonWriter w({.indent = 2});
        write_sample(w);
        CHECK(w.view() == "{\n  \"a\": 1,\n  \"b\": [\n    2,\n    3\n  ],\n  \"empty_obj\": {},\n  \"empty_arr\": []\n}");
    }

    // Pretty indent = 4.
    {
        loia::JsonWriter w({.indent = 4});
        write_sample(w);
        CHECK(w.view() ==
              "{\n    \"a\": 1,\n    \"b\": [\n        2,\n        3\n    ],\n    \"empty_obj\": {},\n    \"empty_arr\": []\n}");
    }

    // Non-owning StrBuf target preserves existing prefix.
    {
        loia::StrBuf buf;
        buf.append("data=");
        loia::JsonWriter w(buf);
        w.begin_array();
        w.write_bool(true);
        w.write_null();
        w.end_array();
        CHECK(buf.view() == "data=[true,null]");
        CHECK(w.view() == "data=[true,null]");
        w.clear();
        CHECK(buf.empty());
    }

    // Move preserves owning pointer binding cleanly.
    {
        loia::JsonWriter w1;
        w1.begin_array();
        w1.write_int(7);
        loia::JsonWriter w2 = loia::move(w1);
        w2.write_int(8);
        w2.end_array();
        CHECK(w2.view() == "[7,8]");
    }
}

TEST("JsonWriterTest/EscapingUtf8RepairNumbersAndRaw") {
    // Control chars 0x00..0x1F + quotes + backslash + slash + DEL.
    {
        loia::String all_ctrl;
        for (int c = 0; c < 0x20; ++c) all_ctrl.push_back(static_cast<char>(c));
        all_ctrl.append("\"\\/\x7F");

        loia::JsonWriter w;
        w.write_string(all_ctrl);
        CHECK(w.view() == "\"\\u0000\\u0001\\u0002\\u0003\\u0004\\u0005\\u0006\\u0007\\b\\t\\n\\u000b\\f\\r\\u000e\\u000f"
                          "\\u0010\\u0011\\u0012\\u0013\\u0014\\u0015\\u0016\\u0017\\u0018\\u0019\\u001a\\u001b\\u001c\\u001d\\u001e\\u001f"
                          "\\\"\\\\/\x7F\"");

        // Verify round-trip through JsonReader.
        loia::JsonReader r(w.view());
        loia::String decoded;
        REQUIRE(r.read_string(decoded));
        CHECK(decoded == all_ctrl);
    }

    // escape_slash and escape_del flags.
    {
        loia::JsonWriter w({.escape_slash = true, .escape_del = true});
        w.write_string("a/b\x7F"
                       "c");
        CHECK(w.view() == R"("a\/b\u007fc")");
    }

    // Default options repair invalid UTF-8 in both keys and values so output round-trips through parse_json.
    {
        const loia::String dumped_scalar = loia::dump_json(loia::Json("\xFF"));
        CHECK(dumped_scalar == "\"\xEF\xBF\xBD\"");
        CHECK(loia::is_valid_utf8(dumped_scalar));
        auto roundtrip = loia::parse_json(dumped_scalar);
        REQUIRE(roundtrip.has_value());
        CHECK(roundtrip->try_str() == loia::Optional<loia::StrView>("\xEF\xBF\xBD"));

        loia::JsonObject bad_obj;
        bad_obj["k\xFF"] = "v\xE2\x82!";
        const loia::String dumped_obj = loia::dump_json(loia::Json(loia::move(bad_obj)));
        CHECK(dumped_obj == "{\"k\xEF\xBF\xBD\":\"v\xEF\xBF\xBD!\"}");
        CHECK(loia::is_valid_utf8(dumped_obj));
        auto rt_obj = loia::parse_json(dumped_obj);
        REQUIRE(rt_obj.has_value());
        CHECK((*rt_obj)["k\xEF\xBF\xBD"].try_str() == loia::Optional<loia::StrView>("v\xEF\xBF\xBD!"));

        // Explicit repair_invalid_utf8 = false passes raw bytes through untouched.
        const loia::String raw_out = loia::dump_json(loia::Json("a\xFF"
                                                                "b"),
                                                     {.repair_invalid_utf8 = false});
        CHECK(raw_out.view() == loia::StrView("\"a\xFF"
                                              "b\"",
                                              5));
        CHECK(!loia::is_valid_utf8(raw_out));
    }

    // Numbers: i64/u64 extremes, shortest float round-trip, NaN/Inf -> null.
    {
        loia::JsonWriter w;
        w.begin_array();
        w.write_i64(std::numeric_limits<loia::i64>::min());
        w.write_i64(std::numeric_limits<loia::i64>::max());
        w.write_u64(std::numeric_limits<loia::u64>::max());
        w.write_f64(0.1 + 0.2);
        w.write_f64(std::numeric_limits<double>::max());
        w.write_f64(std::numeric_limits<double>::denorm_min());
        w.write_f64(std::numeric_limits<double>::quiet_NaN());
        w.write_f64(std::numeric_limits<double>::infinity());
        w.write_f64(-std::numeric_limits<double>::infinity());
        w.end_array();

        CHECK(w.view() == "[-9223372036854775808,9223372036854775807,18446744073709551615,"
                          "0.30000000000000004,1.7976931348623157e+308,5e-324,null,null,null]");

        // Verify float values round-trip bit-exactly.
        loia::JsonReader r(w.view());
        REQUIRE(r.begin_array());
        bool first = true;
        loia::i64 i0 = 0, i1 = 0;
        loia::u64 u2 = 0;
        loia::f64 f3 = 0, f4 = 0, f5 = 0;
        REQUIRE((r.next_array_elem(first) && r.read_i64(i0)));
        REQUIRE((r.next_array_elem(first) && r.read_i64(i1)));
        REQUIRE((r.next_array_elem(first) && r.read_u64(u2)));
        REQUIRE((r.next_array_elem(first) && r.read_f64(f3)));
        REQUIRE((r.next_array_elem(first) && r.read_f64(f4)));
        REQUIRE((r.next_array_elem(first) && r.read_f64(f5)));
        REQUIRE((r.next_array_elem(first) && r.read_null()));
        REQUIRE((r.next_array_elem(first) && r.read_null()));
        REQUIRE((r.next_array_elem(first) && r.read_null()));
        CHECK(!r.next_array_elem(first));
        CHECK(!r.has_error());
        CHECK(f3 == 0.1 + 0.2);
        CHECK(f4 == std::numeric_limits<double>::max());
        CHECK(f5 == std::numeric_limits<double>::denorm_min());
    }

    // write_raw respects comma & indent state in arrays and objects.
    {
        loia::JsonWriter w({.indent = 2});
        w.begin_object();
        w.key("first");
        w.write_raw("[1,2]");
        w.key("second");
        w.begin_array();
        w.write_raw("{\"x\":1}");
        w.write_raw("42");
        w.end_array();
        w.end_object();
        CHECK(w.view() == "{\n  \"first\": [1,2],\n  \"second\": [\n    {\"x\":1},\n    42\n  ]\n}");
    }

    // Nesting beyond 32 inline SmallVec slots spills cleanly to heap.
    {
        loia::JsonWriter w;
        for (int i = 0; i < 40; ++i) w.begin_array();
        w.write_int(99);
        for (int i = 0; i < 40; ++i) w.end_array();
        auto parsed = loia::parse_json(w.view());
        REQUIRE(parsed.has_value());
        loia::JsonRef cur = parsed->ref();
        for (int i = 0; i < 40; ++i) {
            REQUIRE(cur.is_array());
            cur = cur[0];
        }
        CHECK(cur.try_i64() == loia::Optional<loia::i64>(99));
    }

    // Self-aliasing write_string / write_raw / key when separator triggers reallocation.
    {
        auto pad_to_exact_cap = [](loia::StrBuf &buf) {
            // Ensure heap buffer is filled right to capacity so the next pushed byte reallocates.
            if (buf.size() <= loia::String::sso_capacity) {
                buf.append_repeated(' ', loia::String::sso_capacity + 1 - buf.size());
            }
            const loia::usize rem = buf.str().capacity() - buf.size();
            if (rem > 0) buf.append_repeated(' ', rem);
            REQUIRE(buf.size() == buf.str().capacity());
        };

        // Inside array: write_string and write_raw aliasing w.view() across separator reallocation.
        for (int indent : {-1, 2}) {
            loia::StrBuf buf;
            loia::JsonWriter w(buf, {.indent = indent});
            w.begin_array();
            w.write_int(1);
            pad_to_exact_cap(buf);
            const loia::String snap_before_str(w.view());
            w.write_string(w.view());

            pad_to_exact_cap(buf);
            const loia::Optional<loia::usize> raw_start = w.view().find('1');
            REQUIRE(raw_start.has_value());
            w.write_raw(w.view().substr(*raw_start, 1));
            w.end_array();

            auto parsed = loia::parse_json(w.view());
            REQUIRE(parsed.has_value(), "{}", w.view().data());
            REQUIRE(parsed->size() == 3u);
            CHECK((*parsed)[0].try_i64() == loia::Optional<loia::i64>(1));
            CHECK((*parsed)[1].try_str() == loia::Optional<loia::StrView>(snap_before_str.view()));
            CHECK((*parsed)[2].try_i64() == loia::Optional<loia::i64>(1));
        }

        // Inside object: key, write_string, and write_raw aliasing w.view() across separator reallocation.
        for (int indent : {-1, 2}) {
            loia::StrBuf buf;
            loia::JsonWriter w(buf, {.indent = indent});
            w.begin_object();
            w.key("seed");
            w.write_int(7);
            pad_to_exact_cap(buf);
            const loia::String expected_key(w.view());
            w.key(w.view());

            pad_to_exact_cap(buf);
            const loia::String expected_val(w.view());
            w.write_string(w.view());

            w.key("raw");
            pad_to_exact_cap(buf);
            const loia::Optional<loia::usize> digit_pos = w.view().find('7');
            REQUIRE(digit_pos.has_value());
            w.write_raw(w.view().substr(*digit_pos, 1));
            w.end_object();

            auto parsed = loia::parse_json(w.view());
            REQUIRE(parsed.has_value(), "{}", w.view().data());
            CHECK((*parsed)["seed"].try_i64() == loia::Optional<loia::i64>(7));
            CHECK((*parsed)[expected_key.view()].try_str() == loia::Optional<loia::StrView>(expected_val.view()));
            CHECK((*parsed)["raw"].try_i64() == loia::Optional<loia::i64>(7));
        }
    }
}

TEST("JsonWriterTest/SortKeysOption") {
    loia::JsonObject inner_a;
    inner_a["d"] = 4;
    inner_a["b"] = 2;
    inner_a["c"] = 3;

    loia::JsonObject m_obj;
    m_obj["beta"] = true;
    m_obj["alpha"] = false;
    loia::JsonArray m_arr;
    m_arr.push_back(loia::Json(loia::move(m_obj)));

    loia::JsonObject nested_obj;
    nested_obj["z"] = 1;
    nested_obj["a"] = loia::Json(loia::move(inner_a));
    nested_obj["m"] = loia::Json(loia::move(m_arr));
    loia::Json nested(loia::move(nested_obj));

    CHECK(loia::dump_json(nested) == R"({"z":1,"a":{"d":4,"b":2,"c":3},"m":[{"beta":true,"alpha":false}]})");
    CHECK(loia::dump_json(nested, {.sort_keys = true}) == R"({"a":{"b":2,"c":3,"d":4},"m":[{"alpha":false,"beta":true}],"z":1})");
    // Original DOM remains unsorted.
    CHECK(!nested.is_sorted_object());
    REQUIRE(nested.try_object() != nullptr);
    CHECK(nested.try_object()->data()[0].first == "z");

    // > 16 keys exercises SmallVec<usize, 16> heap spill in write_dom sort_keys path.
    loia::JsonObject wide_obj;
    for (int i = 19; i >= 0; --i) {
        wide_obj[loia::format("k{:02d}", i)] = i;
    }
    const loia::String sorted_wide = loia::dump_json(loia::Json(loia::move(wide_obj)), {.sort_keys = true});
    auto parsed = loia::parse_json(sorted_wide);
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->size() == 20u);
    REQUIRE(parsed->try_object() != nullptr);
    for (loia::usize i = 0; i < 20; ++i) {
        CHECK(parsed->try_object()->data()[i].first == loia::format("k{:02d}", i));
        CHECK(parsed->try_object()->data()[i].second.try_i64() == loia::Optional<loia::i64>(static_cast<loia::i64>(i)));
    }
}

// --- Compact Owned DOM ---

TEST("JsonDomTest/ConstructorsZeroAllocEmptyAndAccessors") {
    // Null, bool, signed/unsigned ints, floats, strings, std interop.
    loia::Json j_null;
    loia::Json j_nullptr(nullptr);
    const char *null_cstr = nullptr;
    loia::Json j_null_cstr(null_cstr);
    CHECK((j_null.is_null() && j_null.empty() && j_null.size() == 0));
    CHECK(j_nullptr.is_null());
    CHECK(j_null_cstr.is_null());
    CHECK(!j_null.try_bool().has_value());
    CHECK(!j_null.try_i64().has_value());
    CHECK(!j_null.try_u64().has_value());
    CHECK(!j_null.try_f64().has_value());
    CHECK(!j_null.try_str().has_value());
    CHECK(j_null.try_string() == nullptr);
    CHECK(j_null.try_array() == nullptr);
    CHECK(j_null.try_object() == nullptr);
    CHECK(!j_null.bool_or());
    CHECK(j_null.bool_or(true));
    CHECK(j_null.i64_or() == 0);
    CHECK(j_null.i64_or(-5) == -5);
    CHECK(j_null.u64_or() == 0u);
    CHECK(j_null.u64_or(7u) == 7u);
    CHECK(j_null.f64_or() == 0.0);
    CHECK(j_null.f64_or(2.5) == 2.5);
    CHECK(j_null.str_or() == "");
    CHECK(j_null.str_or("fallback") == "fallback");

    loia::Json j_bool(true);
    CHECK((j_bool.is_bool() && !j_bool.is_number() && !j_bool.empty()));
    REQUIRE(j_bool.try_bool().has_value());
    CHECK(*j_bool.try_bool());
    CHECK(j_bool.bool_or(false));
    CHECK(j_bool.i64_or(-1) == -1);
    CHECK(!j_bool.try_i64().has_value());

    loia::Json j_zero(0);
    CHECK((j_zero.is_int() && j_zero.is_number()));
    REQUIRE(j_zero.try_i64().has_value());
    CHECK(*j_zero.try_i64() == 0);
    REQUIRE(j_zero.try_u64().has_value());
    CHECK(*j_zero.try_u64() == 0u);
    REQUIRE(j_zero.try_f64().has_value());
    CHECK(*j_zero.try_f64() == 0.0);
    CHECK(j_zero.i64_or(-1) == 0);
    CHECK(j_zero.u64_or(99) == 0u);
    CHECK(j_zero.f64_or(-1.0) == 0.0);

    loia::Json j_i8(static_cast<loia::i8>(-5));
    loia::Json j_u8(static_cast<loia::u8>(200));
    CHECK((j_i8.is_int() && j_i8.try_i64() == loia::Optional<loia::i64>(-5)));
    CHECK((j_u8.is_uint() && j_u8.try_u64() == loia::Optional<loia::u64>(200u)));

    loia::Json j_neg(-42);
    CHECK(j_neg.is_int());
    CHECK(j_neg.try_i64() == loia::Optional<loia::i64>(-42));
    CHECK(!j_neg.try_u64().has_value());
    CHECK(j_neg.u64_or(99) == 99u);
    CHECK(j_neg.try_f64() == loia::Optional<loia::f64>(-42.0));

    loia::Json j_uint(std::numeric_limits<loia::u64>::max());
    CHECK(j_uint.is_uint());
    REQUIRE(j_uint.try_u64().has_value());
    CHECK(*j_uint.try_u64() == std::numeric_limits<loia::u64>::max());
    CHECK(!j_uint.try_i64().has_value());
    CHECK(j_uint.i64_or(-7) == -7);

    loia::Json j_dbl(3.5);
    CHECK((j_dbl.is_double() && j_dbl.is_number()));
    REQUIRE(j_dbl.try_f64().has_value());
    CHECK(*j_dbl.try_f64() == 3.5);
    CHECK(!j_dbl.try_i64().has_value());
    CHECK(!j_dbl.try_u64().has_value());
    CHECK(j_dbl.f64_or(-1.0) == 3.5);
    CHECK(j_dbl.i64_or(-1) == -1);
    CHECK(j_dbl.u64_or(99) == 99u);

    loia::Json j_whole_dbl(42.0);
    CHECK(j_whole_dbl.try_i64() == loia::Optional<loia::i64>(42));
    CHECK(j_whole_dbl.try_u64() == loia::Optional<loia::u64>(42u));
    CHECK(j_whole_dbl.i64_or(-1) == 42);
    CHECK(j_whole_dbl.u64_or(99) == 42u);

    loia::Json j_str_lit("hello");
    loia::Json j_str_sv(loia::StrView("world"));
    loia::Json j_str_std(std::string("std-str"));
    loia::Json j_str_stdsv(std::string_view("std-sv"));
    CHECK((j_str_lit.is_string() && j_str_lit.size() == 5 && !j_str_lit.empty()));
    CHECK(j_str_lit.str_or("fallback") == "hello");
    REQUIRE(j_str_lit.try_str().has_value());
    CHECK(*j_str_lit.try_str() == "hello");
    REQUIRE(j_str_lit.try_string() != nullptr);
    CHECK(*j_str_lit.try_string() == "hello");
    CHECK(!j_zero.try_str().has_value());
    CHECK(j_zero.try_string() == nullptr);
    CHECK(j_str_sv.try_str() == loia::Optional<loia::StrView>("world"));
    CHECK(j_str_std.try_str() == loia::Optional<loia::StrView>("std-str"));
    CHECK(j_str_stdsv.try_str() == loia::Optional<loia::StrView>("std-sv"));

    // Unambiguous zero-header comparisons against C-strings, base/std strings, scalars, and nullptr.
    CHECK((j_str_lit == "hello"));
    CHECK(("hello" == j_str_lit));
    CHECK((j_str_lit == std::string("hello")));
    CHECK((std::string("hello") == j_str_lit));
    CHECK((j_str_lit == std::string_view("hello")));
    CHECK((std::string_view("hello") == j_str_lit));
    CHECK((j_str_lit == loia::String("hello")));
    CHECK((j_str_lit == loia::StrView("hello")));
    CHECK((loia::Json(42) == 42));
    CHECK((42 == loia::Json(42)));
    CHECK((j_bool == true));
    CHECK((true == j_bool));
    CHECK((j_null == nullptr));
    CHECK((nullptr == j_null));

    REQUIRE(j_str_lit.try_string() != nullptr);
    j_str_lit.try_string()->append("!");
    CHECK(j_str_lit.try_str() == loia::Optional<loia::StrView>("hello!"));
    const loia::Json &const_str = j_str_lit;
    REQUIRE(const_str.try_string() != nullptr);
    CHECK(*const_str.try_string() == "hello!");

    // Empty arrays and objects live inline inside Json::Storage with zero heap allocation.
    const loia::Json empty_arr = loia::Json::array();
    const loia::Json empty_obj = loia::Json::object();
    const loia::Json empty_sorted = loia::Json::sorted_object();
    CHECK((empty_arr.is_array() && empty_arr.empty() && empty_arr.size() == 0));
    REQUIRE(empty_arr.try_array() != nullptr);
    CHECK(empty_arr.try_array()->data() == nullptr);
    CHECK(empty_arr.try_array()->capacity() == 0u);
    CHECK(empty_arr.try_object() == nullptr);
    CHECK((empty_obj.is_object() && !empty_obj.is_sorted_object() && empty_obj.empty()));
    REQUIRE(empty_obj.try_object() != nullptr);
    CHECK(empty_obj.try_object()->data() == nullptr);
    CHECK(empty_obj.try_object()->capacity() == 0u);
    CHECK(empty_obj.try_array() == nullptr);
    CHECK((empty_sorted.is_object() && empty_sorted.is_sorted_object() && empty_sorted.empty()));
    REQUIRE(empty_sorted.try_object() != nullptr);
    CHECK(empty_sorted.try_object()->is_sorted());
    CHECK(empty_sorted.try_object()->data() == nullptr);
    CHECK(empty_sorted.try_object()->capacity() == 0u);

    const loia::Json copied_empty_arr = empty_arr;
    const loia::Json copied_empty_sorted = empty_sorted;
    CHECK(copied_empty_arr.try_array()->data() == nullptr);
    CHECK(copied_empty_sorted.try_object()->data() == nullptr);
    CHECK(copied_empty_sorted.is_sorted_object());

    // Parsed empty containers also stay zero-alloc.
    auto parsed_empty_arr = loia::parse_json("[]");
    auto parsed_empty_obj = loia::parse_json("{}", {.sort_keys = true});
    REQUIRE((parsed_empty_arr.has_value() && parsed_empty_obj.has_value()));
    CHECK(parsed_empty_arr->try_array()->data() == nullptr);
    CHECK(parsed_empty_obj->try_object()->data() == nullptr);
    CHECK(parsed_empty_obj->is_sorted_object());

    // Explicit object/array construction + set/find/try_object/try_array accessors.
    loia::JsonObject obj_builder;
    obj_builder["x"] = 10;
    obj_builder.set("y", 20);
    loia::Json obj(loia::move(obj_builder));
    CHECK((obj.is_object() && !obj.is_sorted_object()));
    CHECK(obj["x"].try_i64() == loia::Optional<loia::i64>(10));
    CHECK(obj["y"].try_i64() == loia::Optional<loia::i64>(20));
    CHECK(obj.contains("x"));
    CHECK(!obj.contains("missing"));
    CHECK(obj.find("missing") == nullptr);
    REQUIRE(obj.try_object() != nullptr);
    CHECK(obj.try_object()->find_value("y")->try_i64() == loia::Optional<loia::i64>(20));
    CHECK(obj.try_object()->find_value("missing") == nullptr);

    const loia::Json &const_obj = obj;
    REQUIRE(const_obj.find("x") != nullptr);
    CHECK(const_obj.find("x")->try_i64() == loia::Optional<loia::i64>(10));
    CHECK(const_obj.find("missing") == nullptr);
    REQUIRE(const_obj.try_object() != nullptr);
    CHECK(const_obj.try_object()->find_value("x")->try_i64() == loia::Optional<loia::i64>(10));

    loia::JsonArray arr_builder;
    arr_builder.push_back(1);
    arr_builder.push_back("two");
    loia::Json arr(loia::move(arr_builder));
    REQUIRE(arr.try_array() != nullptr);
    arr.try_array()->emplace_back(true);
    CHECK((arr.is_array() && arr.size() == 3));
    CHECK(arr[0].try_i64() == loia::Optional<loia::i64>(1));
    CHECK(arr[1].try_str() == loia::Optional<loia::StrView>("two"));
    CHECK(arr[2].try_bool() == loia::Optional<bool>(true));
    CHECK(arr.try_array()->front().try_i64() == loia::Optional<loia::i64>(1));
    CHECK(arr.try_array()->back().try_bool() == loia::Optional<bool>(true));
    CHECK(arr.try_array()->get(1)->try_str() == loia::Optional<loia::StrView>("two"));
    CHECK(arr.try_array()->get(99) == nullptr);
    arr.try_array()->pop_back();
    CHECK(arr.size() == 2u);
}

TEST("JsonDomTest/AliasingSafeSelfAssignment") {
    // Copy-assign child object back into parent.
    {
        loia::JsonArray nums;
        nums.push_back(1);
        nums.push_back(2);
        loia::JsonObject child;
        child["name"] = "deep-heap-string-exceeding-23-byte-sso-buffer";
        child["nums"] = loia::Json(loia::move(nums));
        loia::JsonObject root_obj;
        root_obj["child"] = loia::Json(loia::move(child));
        root_obj["other"] = "discarded";
        loia::Json root(loia::move(root_obj));

        root = *root.find("child");
        CHECK(root.is_object());
        CHECK(root["name"].try_str() == loia::Optional<loia::StrView>("deep-heap-string-exceeding-23-byte-sso-buffer"));
        CHECK(root["nums"][1].try_i64() == loia::Optional<loia::i64>(2));
        CHECK(!root.contains("other"));
    }

    // Move-assign child object back into parent via find().
    {
        loia::JsonObject child;
        child["payload"] = "move-heap-string-exceeding-23-byte-sso-buffer";
        child["flag"] = true;
        loia::JsonObject root_obj;
        root_obj["child"] = loia::Json(loia::move(child));
        root_obj["sibling"] = 999;
        loia::Json root(loia::move(root_obj));

        root = loia::move(*root.find("child"));
        CHECK(root.is_object());
        CHECK(root["payload"].try_str() == loia::Optional<loia::StrView>("move-heap-string-exceeding-23-byte-sso-buffer"));
        CHECK(root["flag"].try_bool() == loia::Optional<bool>(true));
        CHECK(!root.contains("sibling"));
    }

    // Move-assign array element back into parent array via try_array()[0].
    {
        loia::JsonArray inner;
        inner.push_back("nested-long-string-exceeding-sso-threshold");
        loia::JsonArray arr_builder;
        arr_builder.push_back(loia::Json(loia::move(inner)));
        arr_builder.push_back(42);
        loia::Json arr(loia::move(arr_builder));

        arr = loia::move((*arr.try_array())[0]);
        CHECK((arr.is_array() && arr.size() == 1));
        CHECK(arr[0].try_str() == loia::Optional<loia::StrView>("nested-long-string-exceeding-sso-threshold"));
    }

    // Assign parent copy into its own child: RHS copies original root before LHS inserts "self" (no spurious "self": null).
    {
        loia::JsonObject root_obj;
        root_obj["a"] = 1;
        root_obj["msg"] = "original-root-heap-string-exceeding-sso-buffer";
        loia::Json root(loia::move(root_obj));
        const loia::Json expected_snapshot = root;
        (*root.try_object())["self"] = root;
        CHECK(*root.find("self") == expected_snapshot);
        CHECK(!root["self"].contains("self"));
        CHECK(root["self"].size() == 2u);
        CHECK(root["self"]["a"].try_i64() == loia::Optional<loia::i64>(1));
        CHECK(root["self"]["msg"].try_str() == loia::Optional<loia::StrView>("original-root-heap-string-exceeding-sso-buffer"));

        loia::JsonArray arr;
        arr.push_back("element-long-string-exceeding-sso-capacity");
        arr.push_back(arr[0]);
        CHECK(arr.size() == 2u);
        CHECK(arr[0] == arr[1]);
    }

    // Full-capacity JsonObject: obj["new"] = obj["old"] triggers reallocation on LHS after RHS by-value copy.
    for (bool sorted : {false, true}) {
        loia::JsonObject obj = sorted ? loia::JsonObject::sorted() : loia::JsonObject::unsorted();
        obj["old"] = "heap-string-value-exceeding-23-byte-sso-buffer";
        const loia::usize cap = obj.capacity();
        REQUIRE(cap > 0u);
        for (loia::usize i = 1; i < cap; ++i) {
            obj[loia::format("pad_{:02d}", i)] = loia::format("sibling-heap-payload-{:02d}-exceeding-sso", i);
        }
        REQUIRE(obj.size() == obj.capacity());
        obj["new"] = obj["old"];
        CHECK(obj.size() == cap + 1);
        CHECK(obj["old"].try_str() == loia::Optional<loia::StrView>("heap-string-value-exceeding-23-byte-sso-buffer"));
        CHECK(obj["new"].try_str() == loia::Optional<loia::StrView>("heap-string-value-exceeding-23-byte-sso-buffer"));
    }

    // Full-capacity JsonArray: emplace_back() = arr[0] and push_back(arr[0]) survive reallocation without UAF.
    {
        loia::JsonArray arr;
        arr.push_back("array-element-0-long-heap-string-exceeding-sso");
        const loia::usize cap = arr.capacity();
        REQUIRE(cap > 0u);
        for (loia::usize i = 1; i < cap; ++i) {
            arr.push_back(loia::format("array-pad-{:02d}-long-heap-string-exceeding-sso", i));
        }
        REQUIRE(arr.size() == arr.capacity());
        arr.emplace_back() = arr[0];
        CHECK(arr.size() == cap + 1);
        CHECK(arr[0].try_str() == loia::Optional<loia::StrView>("array-element-0-long-heap-string-exceeding-sso"));
        CHECK(arr[cap].try_str() == loia::Optional<loia::StrView>("array-element-0-long-heap-string-exceeding-sso"));

        while (arr.size() < arr.capacity()) {
            arr.push_back(0);
        }
        const loia::usize full_cap = arr.capacity();
        arr.push_back(arr[0]);
        CHECK(arr.size() == full_cap + 1);
        CHECK(arr[full_cap].try_str() == loia::Optional<loia::StrView>("array-element-0-long-heap-string-exceeding-sso"));
    }

    // Copy-assign and move-assign nested JsonArray directly via try_array() ([[1, "nested"]]).
    {
        loia::JsonArray inner;
        inner.push_back(1);
        inner.push_back("nested-copy-heap-string-exceeding-23-byte-sso");
        loia::JsonArray root_arr;
        root_arr.push_back(loia::Json(loia::move(inner)));
        root_arr.push_back("discarded-sibling");
        loia::Json root(loia::move(root_arr));

        *root.try_array() = *(*root.try_array())[0].try_array();
        REQUIRE(root.size() == 2u);
        CHECK(root[0].try_i64() == loia::Optional<loia::i64>(1));
        CHECK(root[1].try_str() == loia::Optional<loia::StrView>("nested-copy-heap-string-exceeding-23-byte-sso"));
    }
    {
        loia::JsonArray inner;
        inner.push_back(1);
        inner.push_back("nested-move-heap-string-exceeding-23-byte-sso");
        loia::JsonArray root_arr;
        root_arr.push_back(loia::Json(loia::move(inner)));
        root_arr.push_back("discarded-sibling");
        loia::Json root(loia::move(root_arr));

        *root.try_array() = loia::move(*(*root.try_array())[0].try_array());
        REQUIRE(root.size() == 2u);
        CHECK(root[0].try_i64() == loia::Optional<loia::i64>(1));
        CHECK(root[1].try_str() == loia::Optional<loia::StrView>("nested-move-heap-string-exceeding-23-byte-sso"));
    }

    // JsonObject child-to-parent copy/move assignment via try_object() and aliased key insertion.
    {
        loia::JsonObject child;
        child["k"] = "nested-val-long-enough-for-heap-allocation";
        loia::JsonObject root_obj;
        root_obj["child"] = loia::Json(loia::move(child));
        root_obj["other"] = 123;
        loia::Json root(loia::move(root_obj));
        *root.try_object() = *root.find("child")->try_object();
        CHECK(root.size() == 1u);
        CHECK(root["k"].try_str() == loia::Optional<loia::StrView>("nested-val-long-enough-for-heap-allocation"));
    }
    {
        loia::JsonObject child;
        child["k"] = "nested-move-obj-long-enough-for-heap-alloc";
        loia::JsonObject root_obj;
        root_obj["child"] = loia::Json(loia::move(child));
        root_obj["other"] = 123;
        loia::Json root(loia::move(root_obj));
        *root.try_object() = loia::move(*root.find("child")->try_object());
        CHECK(root.size() == 1u);
        CHECK(root["k"].try_str() == loia::Optional<loia::StrView>("nested-move-obj-long-enough-for-heap-alloc"));
    }
    {
        loia::JsonObject obj2;
        obj2["long_key_exceeding_sso_buffer_size"] = "target_key_exceeding_sso_buffer_size";
        obj2[obj2["long_key_exceeding_sso_buffer_size"].str_or()] = 77;
        CHECK(obj2["target_key_exceeding_sso_buffer_size"].try_i64() == loia::Optional<loia::i64>(77));
    }
}

TEST("JsonDomTest/InsertionOrderedVsSortedAndDuplicateKeyLastWins") {
    // Insertion-ordered object preserves insertion order.
    loia::JsonObject ordered_obj;
    ordered_obj["z"] = 1;
    ordered_obj["a"] = 2;
    ordered_obj["m"] = 3;
    ordered_obj["a"] = 20; // updates in-place keeping position
    loia::Json ordered(loia::move(ordered_obj));
    REQUIRE(ordered.size() == 3u);
    CHECK(loia::dump_json(ordered) == R"({"z":1,"a":20,"m":3})");

    // Sorted object maintains sorted order on operator[], insert_or_assign, set, find, erase.
    loia::JsonObject sorted_obj = loia::JsonObject::sorted();
    sorted_obj["z"] = 1;
    sorted_obj["a"] = 2;
    sorted_obj["m"] = 3;
    sorted_obj.insert_or_assign("b", 4);
    sorted_obj.set("m", 30);
    loia::Json sorted(loia::move(sorted_obj));
    CHECK(sorted.is_sorted_object());
    CHECK(loia::dump_json(sorted) == R"({"a":2,"b":4,"m":30,"z":1})");
    REQUIRE(sorted.try_object() != nullptr);
    CHECK(sorted.try_object()->find("b")->second.try_i64() == loia::Optional<loia::i64>(4));
    CHECK(sorted.try_object()->find("missing") == sorted.try_object()->end());
    CHECK(sorted.try_object()->erase("b"));
    CHECK(!sorted.try_object()->erase("b"));
    CHECK(loia::dump_json(sorted) == R"({"a":2,"m":30,"z":1})");

    // Calling sort_keys() on an insertion-ordered object updates is_sorted_object().
    ordered.try_object()->push_back("a", 99); // manual duplicate
    ordered.try_object()->sort_keys();
    CHECK(ordered.is_sorted_object());
    CHECK(loia::dump_json(ordered) == R"({"a":99,"m":3,"z":1})");

    // Duplicate-key last-wins in parse_json (both unsorted and sorted modes).
    const loia::StrView dup = R"({"b":1,"a":2,"b":3,"c":4,"a":5})";
    auto p_unsorted = loia::parse_json(dup);
    REQUIRE(p_unsorted.has_value());
    CHECK(!p_unsorted->is_sorted_object());
    CHECK(p_unsorted->size() == 3u);
    CHECK((*p_unsorted)["b"].try_i64() == loia::Optional<loia::i64>(3));
    CHECK((*p_unsorted)["a"].try_i64() == loia::Optional<loia::i64>(5));
    CHECK((*p_unsorted)["c"].try_i64() == loia::Optional<loia::i64>(4));
    CHECK(loia::dump_json(*p_unsorted) == R"({"b":3,"a":5,"c":4})");

    auto p_sorted = loia::parse_json(dup, {.sort_keys = true});
    REQUIRE(p_sorted.has_value());
    CHECK(p_sorted->is_sorted_object());
    CHECK(loia::dump_json(*p_sorted) == R"({"a":5,"b":3,"c":4})");

    loia::JsonReader sorted_reader(dup, {.sort_keys = true});
    loia::Json reader_dom;
    REQUIRE(sorted_reader.read_dom(reader_dom));
    REQUIRE(sorted_reader.expect_eof());
    CHECK(reader_dom.is_sorted_object());
    CHECK(loia::dump_json(reader_dom) == R"({"a":5,"b":3,"c":4})");
}

TEST("JsonDomTest/CrossTypeNumericAndOrderSensitiveEquality") {
    // Exact cross-type numeric equality.
    CHECK(loia::json_equal(loia::Json(42), loia::Json(42u)));
    CHECK(loia::json_equal(loia::Json(42), loia::Json(42.0)));
    CHECK(loia::json_equal(loia::Json(42u), loia::Json(42.0)));
    CHECK(loia::json_equal(loia::Json(0), loia::Json(-0.0)));
    CHECK(loia::json_equal(loia::Json(0u), loia::Json(-0.0)));
    CHECK(!loia::json_equal(loia::Json(-1), loia::Json(std::numeric_limits<loia::u64>::max())));
    CHECK(!loia::json_equal(loia::Json(42), loia::Json(42.5)));

    // Precision boundaries beyond 2^53 must NOT falsely compare equal.
    const loia::i64 two53_plus1_i = (1LL << 53) + 1;
    const loia::u64 two53_plus1_u = (1ULL << 53) + 1;
    const loia::f64 two53_d = 9007199254740992.0;
    CHECK(!loia::json_equal(loia::Json(two53_plus1_i), loia::Json(two53_d)));
    CHECK(!loia::json_equal(loia::Json(two53_plus1_u), loia::Json(two53_d)));
    CHECK(loia::json_equal(loia::Json(1LL << 53), loia::Json(two53_d)));

    // 64-bit integer boundary doubles.
    CHECK(loia::json_equal(loia::Json(std::numeric_limits<loia::i64>::min()), loia::Json(-9223372036854775808.0)));
    CHECK(!loia::json_equal(loia::Json(std::numeric_limits<loia::i64>::max()), loia::Json(9223372036854775808.0)));
    CHECK(!loia::json_equal(loia::Json(std::numeric_limits<loia::u64>::max()), loia::Json(18446744073709551616.0)));

    // NaN never equals anything.
    const loia::Json nan_j(std::numeric_limits<double>::quiet_NaN());
    CHECK(!loia::json_equal(nan_j, nan_j));
    CHECK(!loia::json_equal(nan_j, loia::Json(0)));

    // Object order sensitivity.
    auto a = loia::parse_json(R"({"x":1,"y":{"p":true,"q":false}})");
    auto b = loia::parse_json(R"({"y":{"q":false,"p":true},"x":1})");
    REQUIRE((a.has_value() && b.has_value()));
    CHECK(loia::json_equal(*a, *b, false));
    CHECK(*a == *b);
    CHECK(!loia::json_equal(*a, *b, true));

    // Huge integer falling back to double in parse_json.
    auto huge = loia::parse_json("100000000000000000000");
    REQUIRE(huge.has_value());
    CHECK(huge->is_double());
    CHECK(huge->try_f64() == loia::Optional<loia::f64>(1e20));
}

TEST("JsonDomTest/DuplicateKeyObjectEqualityIsSymmetric") {
    // Small (size <= 32) duplicate-key objects: ("x",1),("x",1) vs ("x",1),("x",2) must be false in both directions.
    {
        loia::JsonObject oa;
        oa.push_back("x", 1);
        oa.push_back("x", 1);
        loia::Json a(loia::move(oa));

        loia::JsonObject ob;
        ob.push_back("x", 1);
        ob.push_back("x", 2);
        loia::Json b(loia::move(ob));

        CHECK(!(a == b));
        CHECK(!(b == a));
        CHECK(!loia::json_equal(a, b, false));
        CHECK(!loia::json_equal(b, a, false));

        loia::JsonObject oc;
        oc.push_back("x", 2);
        oc.push_back("x", 1);
        loia::Json c(loia::move(oc));
        CHECK((b == c));
        CHECK((c == b));
        CHECK(!loia::json_equal(b, c, true));
        CHECK(!loia::json_equal(c, b, true));

        loia::JsonObject od;
        od.push_back("x", 1.0);
        od.push_back("x", 1u);
        loia::Json d(loia::move(od));
        CHECK((a == d));
        CHECK((d == a));

        loia::JsonObject oe;
        oe.push_back("x", 1);
        oe.push_back("y", 1);
        loia::Json e(loia::move(oe));
        CHECK(!(a == e));
        CHECK(!(e == a));
    }

    // Large (size > 32) duplicate-key objects exercising hash-table duplicate detection + matched-index fallback.
    {
        constexpr int kUnique = 38;
        loia::JsonObject oa;
        loia::JsonObject ob;
        loia::JsonObject oc;
        loia::JsonObject o_unique;
        for (int i = 0; i < kUnique; ++i) {
            oa.push_back(loia::format("k{:02d}", i), i);
            o_unique.push_back(loia::format("k{:02d}", i), i);
        }
        oa.push_back("x", 1);
        oa.push_back("x", 1);

        for (int i = kUnique - 1; i >= 0; --i) {
            ob.push_back(loia::format("k{:02d}", i), i);
            oc.push_back(loia::format("k{:02d}", i), i);
        }
        ob.push_back("x", 1);
        ob.push_back("x", 2);
        oc.push_back("x", 2);
        oc.push_back("x", 1);

        o_unique.push_back("x", 1);
        o_unique.push_back("y", 1);

        loia::Json big_a(loia::move(oa));
        loia::Json big_b(loia::move(ob));
        loia::Json big_c(loia::move(oc));
        loia::Json big_unique(loia::move(o_unique));

        REQUIRE(big_a.size() == 40u);
        REQUIRE(big_b.size() == 40u);
        CHECK(!(big_a == big_b));
        CHECK(!(big_b == big_a));
        CHECK((big_b == big_c));
        CHECK((big_c == big_b));
        CHECK(!(big_a == big_unique));
        CHECK(!(big_unique == big_a));
    }
}

TEST("JsonDomTest/ComplexRoundTrip") {
    const loia::StrView src = R"({
        "title": "Etude in C\u0023 minor \uD83C\uDFBC",
        "measures": [
            {"index": 1, "tempo": 120.5, "active": true, "notes": []},
            {"index": 2, "tempo": 60, "active": false, "extra": null, "meta": {}}
        ],
        "big_u64": 18446744073709551615,
        "min_i64": -9223372036854775808
    })";
    auto parsed = loia::parse_json(src);
    REQUIRE(parsed.has_value());

    const loia::String compact = loia::dump_json(*parsed);
    const loia::String pretty = loia::dump_json(*parsed, {.indent = 2});

    auto r1 = loia::parse_json(compact);
    auto r2 = loia::parse_json(pretty);
    REQUIRE((r1.has_value() && r2.has_value()));
    CHECK(loia::json_equal(*parsed, *r1, true));
    CHECK(loia::json_equal(*parsed, *r2, true));
}

TEST("JsonDomTest/RelocationStressAndLargeSortedDedup") {
    // Exercise TriviallyRelocatable<Json> realloc/memmove paths across Vec and SmallVec growth/erase.
    loia::SmallVec<loia::Json, 4> svec;
    for (int i = 0; i < 24; ++i) {
        loia::JsonArray arr;
        arr.push_back(i * 2);
        arr.push_back(static_cast<loia::u64>(i) + 1000u);
        loia::JsonObject item;
        item["id"] = i;
        item["label"] = loia::format("item-number-{:02d}-with-heap-backing-string", i);
        item["arr"] = loia::Json(loia::move(arr));
        svec.push_back(loia::Json(loia::move(item)));
    }
    svec.erase(svec.begin() + 5, svec.begin() + 10);
    REQUIRE(svec.size() == 19u);
    CHECK(svec[4]["id"].try_i64() == loia::Optional<loia::i64>(4));
    CHECK(svec[5]["id"].try_i64() == loia::Optional<loia::i64>(10));
    CHECK(svec[18]["label"].try_str() == loia::Optional<loia::StrView>("item-number-23-with-heap-backing-string"));

    // Exercise Json(JsonArray) and Json(JsonObject) ctors (empty zero-alloc + non-empty).
    loia::Json empty_from_arr{loia::JsonArray{}};
    loia::Json empty_from_obj{loia::JsonObject::sorted()};
    CHECK(empty_from_arr.try_array()->data() == nullptr);
    CHECK(empty_from_obj.try_object()->data() == nullptr);
    CHECK(empty_from_obj.is_sorted_object());

    // Namespace-scope loia::swap for Json, JsonArray, and JsonObject.
    {
        loia::JsonArray a_arr;
        a_arr.push_back(1);
        loia::Json a(loia::move(a_arr));
        loia::JsonObject b_obj = loia::JsonObject::sorted();
        b_obj.set("k", "val");
        loia::Json b(loia::move(b_obj));
        loia::swap(a, b);
        CHECK((a.is_sorted_object() && a["k"].try_str() == loia::Optional<loia::StrView>("val")));
        CHECK((b.is_array() && b.size() == 1u && b[0].try_i64() == loia::Optional<loia::i64>(1)));

        loia::JsonArray arr1;
        arr1.push_back(10);
        loia::JsonArray arr2;
        arr2.push_back(20);
        arr2.push_back(30);
        loia::swap(arr1, arr2);
        CHECK(arr1.size() == 2u);
        CHECK(arr2.size() == 1u);
        CHECK(arr1[1].try_i64() == loia::Optional<loia::i64>(30));
        CHECK(arr1 != arr2);

        loia::JsonObject obj1 = loia::JsonObject::sorted();
        obj1.set("a", 1);
        loia::JsonObject obj2 = loia::JsonObject::unsorted();
        obj2.set("z", 2);
        loia::swap(obj1, obj2);
        CHECK(!obj1.is_sorted());
        CHECK(obj2.is_sorted());
        CHECK(obj1.find_value("z")->try_i64() == loia::Optional<loia::i64>(2));
        CHECK(obj2.find_value("a")->try_i64() == loia::Optional<loia::i64>(1));
    }

    // 32-key object with duplicates across merge-sort threshold (> 16).
    loia::JsonWriter w;
    w.begin_object();
    for (int i = 25; i >= 0; --i) {
        w.key(loia::format("k{:02d}", i));
        w.write_int(i);
    }
    // Overwrite several keys later in the stream to verify stable sort + last-wins.
    for (int i = 0; i < 26; i += 5) {
        w.key(loia::format("k{:02d}", i));
        w.write_int(i + 1000);
    }
    w.end_object();

    auto sorted = loia::parse_json(w.view(), {.sort_keys = true});
    REQUIRE(sorted.has_value());
    CHECK(sorted->is_sorted_object());
    REQUIRE(sorted->size() == 26u);
    const auto *entries = sorted->try_object()->data();
    for (loia::usize i = 0; i < 26; ++i) {
        CHECK(entries[i].first == loia::format("k{:02d}", i));
        const loia::i64 expected = (i % 5 == 0) ? static_cast<loia::i64>(i + 1000) : static_cast<loia::i64>(i);
        CHECK(entries[i].second.try_i64() == loia::Optional<loia::i64>(expected));
    }
}

TEST("JsonWriterTest/ScopesRaiiAndMove") {
    // Nested ObjectScope + ArrayScope in compact and pretty modes.
    {
        loia::JsonWriter w;
        {
            auto root = w.object_scope();
            w.key("nums");
            {
                auto arr = w.array_scope();
                w.write_int(1);
                w.write_int(2);
            }
            w.key("meta");
            {
                auto moved_src = w.object_scope();
                auto moved_dst = loia::move(moved_src);
                w.key("ok");
                w.write_bool(true);
            }
        }
        CHECK(w.view() == R"({"nums":[1,2],"meta":{"ok":true}})");
    }
    {
        loia::JsonWriter w({.indent = 2});
        {
            auto arr = w.array_scope();
            {
                auto obj = w.object_scope();
                w.key("k");
                w.write_string("v");
            }
        }
        CHECK(w.view() == "[\n  {\n    \"k\": \"v\"\n  }\n]");
    }
}

TEST("JsonBoundaryTest/SwarBoundariesAllOffsetsAndLengths") {
    // Exercise 8-byte SWAR loops across lengths 0..65 and every alignment offset 0..7.
    for (loia::usize len = 0; len <= 65; ++len) {
        loia::String clean = loia::String::repeated('a', len);
        for (loia::usize i = 0; i < len; ++i) {
            clean[i] = static_cast<char>('A' + (i % 26));
        }

        // Clean ASCII write -> read -> skip round-trip.
        loia::JsonWriter w;
        w.write_string(clean.view());
        {
            loia::JsonReader r(w.view());
            loia::String decoded;
            REQUIRE(r.read_string(decoded), "len={}", len);
            REQUIRE(r.expect_eof(), "len={}", len);
            CHECK(decoded == clean);
        }
        {
            loia::JsonReader r(w.view());
            REQUIRE(r.skip_value(), "len={}", len);
            REQUIRE(r.expect_eof(), "len={}", len);
        }
    }

    // Place special characters (", \, /, DEL, ctrl 0x01, valid UTF-8, invalid UTF-8) at every byte offset 0..24.
    for (loia::usize pos = 0; pos <= 24; ++pos) {
        const loia::usize total = pos + 11; // ensures bytes both before and after the 8-byte SWAR boundary
        loia::String base_s = loia::String::repeated('x', total);

        // Quote and backslash escaping round-trip.
        for (char special : {'"', '\\', '\n', '\t', '\x01'}) {
            loia::String s = base_s;
            s[pos] = special;
            loia::JsonWriter w;
            w.write_string(s.view());
            loia::JsonReader r(w.view());
            loia::String out;
            REQUIRE(r.read_string(out), "pos={} ch={}", pos, static_cast<int>(special));
            CHECK(out == s);

            loia::JsonReader sr(w.view());
            REQUIRE(sr.skip_value());
            REQUIRE(sr.expect_eof());
        }

        // escape_slash and escape_del at every alignment offset.
        {
            loia::String s = base_s;
            s[pos] = '/';
            loia::JsonWriter w_no;
            w_no.write_string(s.view());
            CHECK(!w_no.view().contains("\\/"));

            loia::JsonWriter w_yes({.escape_slash = true});
            w_yes.write_string(s.view());
            CHECK(w_yes.view().contains("\\/"));
            loia::JsonReader r(w_yes.view());
            loia::String out;
            REQUIRE(r.read_string(out));
            CHECK(out == s);
        }
        {
            loia::String s = base_s;
            s[pos] = '\x7F';
            loia::JsonWriter w_no;
            w_no.write_string(s.view());
            CHECK(!w_no.view().contains("\\u007f"));

            loia::JsonWriter w_yes({.escape_del = true});
            w_yes.write_string(s.view());
            CHECK(w_yes.view().contains("\\u007f"));
            loia::JsonReader r(w_yes.view());
            loia::String out;
            REQUIRE(r.read_string(out));
            CHECK(out == s);
        }

        // Raw unescaped control char rejected at exact offset in both read_string and skip_value.
        {
            loia::String raw = loia::String("\"") + base_s + "\"";
            raw[pos + 1] = '\x07';
            loia::JsonReader r(raw.view());
            loia::String out;
            CHECK(!r.read_string(out));
            CHECK(r.error().code == loia::JsonErrorCode::InvalidString);
            CHECK(r.error().offset == pos + 1);

            loia::JsonReader sr(raw.view());
            CHECK(!sr.skip_value());
            CHECK(sr.error().code == loia::JsonErrorCode::InvalidString);
            CHECK(sr.error().offset == pos + 1);
        }

        // Valid UTF-8 multibyte sequence at every alignment offset.
        {
            loia::String s = base_s.substr(0, pos) + "\xC3\xA9\xF0\x9F\x98\x80" + base_s.substr(pos);
            loia::String raw = loia::String("\"") + s + "\"";
            loia::JsonReader r(raw.view());
            loia::String out;
            REQUIRE(r.read_string(out), "pos={}", pos);
            CHECK(out == s);
            CHECK(r.expect_eof());

            loia::JsonWriter w;
            w.write_string(s.view());
            CHECK(w.view() == raw.view());
        }

        // Invalid UTF-8 at every alignment offset rejected at exact offset and repaired by writer.
        {
            loia::String s = base_s;
            s[pos] = '\xFF';
            loia::String raw = loia::String("\"") + s + "\"";
            loia::JsonReader r(raw.view());
            loia::String out;
            CHECK(!r.read_string(out));
            CHECK(r.error().code == loia::JsonErrorCode::InvalidUtf8);
            CHECK(r.error().offset == pos + 1);

            loia::JsonWriter w;
            w.write_string(s.view());
            CHECK(loia::is_valid_utf8(w.view()));
            loia::JsonReader rt(w.view());
            REQUIRE(rt.read_string(out));
            CHECK(out == base_s.substr(0, pos) + "\xEF\xBF\xBD" + base_s.substr(pos + 1));
        }
    }

    // SWAR skip_ws across space runs 0..25 and mixed whitespace.
    for (loia::usize spaces = 0; spaces <= 25; ++spaces) {
        loia::String doc = loia::String::repeated(' ', spaces);
        doc.append("42");
        doc.append_repeated(' ', spaces);
        loia::JsonReader r(doc.view());
        loia::i64 v = 0;
        REQUIRE(r.read_i64(v), "spaces={}", spaces);
        CHECK(v == 42);
        CHECK(r.expect_eof());
    }
    {
        loia::JsonReader r("\n                \t        \r\n   true   ");
        bool b = false;
        REQUIRE(r.read_bool(b));
        CHECK(b);
        CHECK(r.expect_eof());
    }
}

TEST("JsonLargeObjectTest/Wide5000KeyObjectsDedupAlreadySortedAndHashEqual") {
    constexpr int kKeys = 5000;

    // 1. Wide 5,000-key unsorted object with duplicate keys (must preserve first-seen order & last-wins value).
    {
        loia::JsonWriter w;
        w.begin_object();
        // Emit keys in reversed order k4999..k0000, then overwrite every 10th key at the end.
        for (int i = kKeys - 1; i >= 0; --i) {
            w.key(loia::format("k{:04d}", i));
            w.write_int(i);
        }
        for (int i = 0; i < kKeys; i += 10) {
            w.key(loia::format("k{:04d}", i));
            w.write_int(i + 100000);
        }
        w.end_object();

        auto parsed_unsorted = loia::parse_json(w.view());
        REQUIRE(parsed_unsorted.has_value());
        CHECK(!parsed_unsorted->is_sorted_object());
        REQUIRE(parsed_unsorted->size() == static_cast<loia::usize>(kKeys));
        const auto *entries = parsed_unsorted->try_object()->data();
        for (int idx = 0; idx < kKeys; ++idx) {
            const int orig = (kKeys - 1) - idx;
            CHECK(entries[idx].first == loia::format("k{:04d}", orig));
            const loia::i64 expected = (orig % 10 == 0) ? static_cast<loia::i64>(orig + 100000) : static_cast<loia::i64>(orig);
            CHECK(entries[idx].second.try_i64() == loia::Optional<loia::i64>(expected));
        }

        // Same stream parsed with sort_keys = true: strictly ascending with last-wins values.
        auto parsed_sorted = loia::parse_json(w.view(), {.sort_keys = true});
        REQUIRE(parsed_sorted.has_value());
        CHECK(parsed_sorted->is_sorted_object());
        REQUIRE(parsed_sorted->size() == static_cast<loia::usize>(kKeys));
        const auto *sentries = parsed_sorted->try_object()->data();
        for (int i = 0; i < kKeys; ++i) {
            CHECK(sentries[i].first == loia::format("k{:04d}", i));
            const loia::i64 expected = (i % 10 == 0) ? static_cast<loia::i64>(i + 100000) : static_cast<loia::i64>(i);
            CHECK(sentries[i].second.try_i64() == loia::Optional<loia::i64>(expected));
        }

        // Unordered equality between wide unsorted and wide sorted (exercises O(N) hash equality > 32 keys).
        CHECK(loia::json_equal(*parsed_unsorted, *parsed_sorted, false));
        CHECK((*parsed_unsorted == *parsed_sorted));
        CHECK(!loia::json_equal(*parsed_unsorted, *parsed_sorted, true));
    }

    // 2. Already-sorted fast path in sort_keys(): zero reallocation when keys are already strictly ascending.
    {
        loia::JsonObject obj = loia::JsonObject::unsorted();
        obj.reserve(static_cast<loia::usize>(kKeys));
        for (int i = 0; i < kKeys; ++i) {
            obj.push_back(loia::format("k{:04d}", i), i);
        }
        CHECK(!obj.is_sorted());
        const auto *before_ptr = obj.data();
        obj.sort_keys();
        CHECK(obj.is_sorted());
        CHECK(obj.data() == before_ptr);
        CHECK(obj.size() == static_cast<loia::usize>(kKeys));
        CHECK(obj.find_value("k2500")->try_i64() == loia::Optional<loia::i64>(2500));
    }

    // 3. Large unsorted json_equal (> 64 keys): equal, value mismatch, key mismatch, and raw duplicate mismatch.
    {
        constexpr int kN = 128;
        loia::JsonObject oa;
        loia::JsonObject ob;
        oa.reserve(kN);
        ob.reserve(kN);
        for (int i = 0; i < kN; ++i) {
            oa.push_back(loia::format("field_{:03d}", i), i * 3);
        }
        for (int i = kN - 1; i >= 0; --i) {
            ob.push_back(loia::format("field_{:03d}", i), i * 3);
        }
        loia::Json a(loia::move(oa));
        loia::Json b(loia::move(ob));
        CHECK(loia::json_equal(a, b, false));
        CHECK(!loia::json_equal(a, b, true));

        // Value mismatch on one key.
        (*b.try_object())["field_077"] = -1;
        CHECK(!loia::json_equal(a, b, false));
        (*b.try_object())["field_077"] = 77 * 3;
        CHECK(loia::json_equal(a, b, false));

        // Key mismatch (same size).
        REQUIRE(b.try_object()->erase("field_000"));
        (*b.try_object())["field_999"] = 0;
        CHECK(!loia::json_equal(a, b, false));

        // Duplicate key in LHS vs distinct keys in RHS of equal size must NOT compare equal.
        loia::JsonObject o_dup;
        o_dup.reserve(kN);
        o_dup.push_back("field_001", 3);
        for (int i = 1; i < kN; ++i) {
            o_dup.push_back(loia::format("field_{:03d}", i), i * 3);
        }
        loia::Json dup_lhs(loia::move(o_dup));
        CHECK(dup_lhs.size() == a.size());
        CHECK(!loia::json_equal(dup_lhs, a, false));
        CHECK(!loia::json_equal(a, dup_lhs, false));
    }
}

TEST("JsonBoundaryTest/SinglePassIntegersAndTwoDigitDecimalFormatting") {
    // Exact DOM type classification on 64-bit integer boundaries.
    {
        auto p_min = loia::parse_json("-9223372036854775808");
        REQUIRE(p_min.has_value());
        CHECK(p_min->is_int());
        CHECK(p_min->try_i64() == loia::Optional<loia::i64>(std::numeric_limits<loia::i64>::min()));

        auto p_max = loia::parse_json("9223372036854775807");
        REQUIRE(p_max.has_value());
        CHECK(p_max->is_int());
        CHECK(p_max->try_i64() == loia::Optional<loia::i64>(std::numeric_limits<loia::i64>::max()));

        auto p_i64_over = loia::parse_json("9223372036854775808");
        REQUIRE(p_i64_over.has_value());
        CHECK(p_i64_over->is_uint());
        CHECK(p_i64_over->try_u64() == loia::Optional<loia::u64>(9223372036854775808ULL));

        auto p_u64_max = loia::parse_json("18446744073709551615");
        REQUIRE(p_u64_max.has_value());
        CHECK(p_u64_max->is_uint());
        CHECK(p_u64_max->try_u64() == loia::Optional<loia::u64>(std::numeric_limits<loia::u64>::max()));

        auto p_u64_over = loia::parse_json("18446744073709551616");
        REQUIRE(p_u64_over.has_value());
        CHECK(p_u64_over->is_double());
        CHECK(p_u64_over->try_f64() == loia::Optional<loia::f64>(18446744073709551616.0));

        auto p_i64_under = loia::parse_json("-9223372036854775809");
        REQUIRE(p_i64_under.has_value());
        CHECK(p_i64_under->is_double());
        CHECK(p_i64_under->try_f64() == loia::Optional<loia::f64>(-9223372036854775808.0));

        auto p_neg_zero = loia::parse_json("-0");
        REQUIRE(p_neg_zero.has_value());
        CHECK(p_neg_zero->is_int());
        CHECK(p_neg_zero->try_i64() == loia::Optional<loia::i64>(0));

        auto p_neg_zero_f = loia::parse_json("-0.0");
        REQUIRE(p_neg_zero_f.has_value());
        CHECK(p_neg_zero_f->is_double());
        REQUIRE(p_neg_zero_f->try_f64().has_value());
        CHECK(*p_neg_zero_f->try_f64() == 0.0);
        CHECK(std::signbit(*p_neg_zero_f->try_f64()));

        // Negative zero rejected by read_u64, accepted by read_i64.
        loia::JsonReader ru("-0");
        loia::u64 uv = 1;
        CHECK(!ru.read_u64(uv));
        CHECK(ru.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }

    // 2-digit decimal formatting table across 0..105, powers of 10, and signed/unsigned extremes.
    {
        for (int v = -105; v <= 105; ++v) {
            loia::JsonWriter w;
            w.write_int(v);
            CHECK(w.view() == loia::format("{}", v));
        }
        loia::u64 p10 = 1;
        for (int exp = 0; exp < 20; ++exp) {
            loia::JsonWriter w;
            w.write_u64(p10);
            loia::JsonReader r(w.view());
            loia::u64 parsed = 0;
            REQUIRE(r.read_u64(parsed));
            CHECK(parsed == p10);
            if (exp < 19) p10 *= 10ULL;
        }
    }
}

// --- v0.5.0 Total JsonRef, try_int<T>, visit, JsonDecodeError, and Table-Driven Runtime ---

TEST("JsonDomTest/TotalJsonRefChainingAndMissingVsNull") {
    auto parsed = loia::parse_json(R"({
        "explicit_null": null,
        "flag": true,
        "count": 7,
        "nested": {
            "items": [
                {"name": "first", "vals": [10, 20]},
                {"name": "second"}
            ]
        }
    })");
    REQUIRE(parsed.has_value());
    const loia::Json &root = *parsed;

    // Missing vs explicit null distinction.
    const loia::JsonRef missing = root["does_not_exist"];
    const loia::JsonRef nul = root["explicit_null"];
    CHECK(missing.is_missing());
    CHECK(!missing.exists());
    CHECK(!static_cast<bool>(missing));
    CHECK(missing.ptr() == nullptr);
    CHECK(missing.kind() == loia::JsonKind::Null);
    CHECK(!missing.is_null());
    CHECK(!missing.is_bool());
    CHECK(!missing.is_int());
    CHECK(!missing.is_uint());
    CHECK(!missing.is_double());
    CHECK(!missing.is_number());
    CHECK(!missing.is_string());
    CHECK(!missing.is_array());
    CHECK(!missing.is_object());
    CHECK(!missing.is_sorted_object());
    CHECK(missing.size() == 0u);
    CHECK(missing.empty());
    CHECK(missing.elements().empty());
    CHECK(missing.members().empty());
    CHECK(missing.find("x") == nullptr);
    CHECK(!missing.contains("x"));
    CHECK(!missing.try_bool().has_value());
    CHECK(!missing.try_i64().has_value());
    CHECK(!missing.try_u64().has_value());
    CHECK(!missing.try_f64().has_value());
    CHECK(!missing.try_int<int>().has_value());
    CHECK(!missing.try_str().has_value());
    CHECK(missing.try_string() == nullptr);
    CHECK(missing.try_array() == nullptr);
    CHECK(missing.try_object() == nullptr);
    CHECK(missing.bool_or(true));
    CHECK(missing.i64_or(-3) == -3);
    CHECK(missing.u64_or(9u) == 9u);
    CHECK(missing.f64_or(1.25) == 1.25);
    CHECK(missing.str_or("def") == "def");

    CHECK(!nul.is_missing());
    CHECK(nul.exists());
    CHECK(static_cast<bool>(nul));
    CHECK(nul.ptr() != nullptr);
    CHECK(nul.is_null());
    CHECK(nul.kind() == loia::JsonKind::Null);

    // Total chaining through valid, missing, OOB, and wrong-kind intermediates.
    CHECK(root["nested"]["items"][0]["vals"][1].try_i64() == loia::Optional<loia::i64>(20));
    CHECK(root["nested"]["items"][0]["name"].str_or() == "first");
    CHECK(root["nested"]["items"][99]["name"].is_missing());
    CHECK(root["nested"]["items"][1]["vals"][0].is_missing());
    CHECK(root["count"]["not_an_object"][0].is_missing());
    CHECK(root["flag"][0]["deep"].is_missing());
    CHECK(root["nested"]["missing"][0]["x"].i64_or(-1) == -1);

    // elements() and members() on both Json and JsonRef.
    CHECK(root.members().size() == 4u);
    CHECK(root.ref().members().size() == 4u);
    CHECK(root.elements().empty());
    CHECK(root["nested"]["items"].elements().size() == 2u);
    CHECK(root["nested"]["items"].members().empty());
    CHECK(root["nested"]["items"][0]["vals"].elements().size() == 2u);
    CHECK(root["nested"]["items"][0]["vals"].elements()[0].try_i64() == loia::Optional<loia::i64>(10));

    // JsonRef constructed from nullptr / pointer.
    const loia::JsonRef from_null(nullptr);
    CHECK(from_null.is_missing());
    const loia::JsonRef from_ptr(root.find("count"));
    CHECK(from_ptr.exists());
    CHECK(from_ptr.try_int<int>() == loia::Optional<int>(7));
}

TEST("JsonDomTest/StrictTryIntBoundsAndDoubleRejection") {
    // Signed 8-bit bounds: [-128, 127].
    CHECK(loia::Json(-128).try_int<loia::i8>() == loia::Optional<loia::i8>(-128));
    CHECK(loia::Json(127).try_int<loia::i8>() == loia::Optional<loia::i8>(127));
    CHECK(!loia::Json(-129).try_int<loia::i8>().has_value());
    CHECK(!loia::Json(128).try_int<loia::i8>().has_value());
    CHECK(loia::Json(127u).try_int<loia::i8>() == loia::Optional<loia::i8>(127));
    CHECK(!loia::Json(128u).try_int<loia::i8>().has_value());

    // Unsigned 8-bit bounds: [0, 255].
    CHECK(loia::Json(0).try_int<loia::u8>() == loia::Optional<loia::u8>(0u));
    CHECK(loia::Json(255).try_int<loia::u8>() == loia::Optional<loia::u8>(255u));
    CHECK(!loia::Json(-1).try_int<loia::u8>().has_value());
    CHECK(!loia::Json(256).try_int<loia::u8>().has_value());
    CHECK(loia::Json(255u).try_int<loia::u8>() == loia::Optional<loia::u8>(255u));
    CHECK(!loia::Json(256u).try_int<loia::u8>().has_value());

    // 16-bit, 32-bit, and 64-bit bounds (including cross-kind Int <-> Uint).
    CHECK(loia::Json(std::numeric_limits<loia::i16>::min()).try_int<loia::i16>() ==
          loia::Optional<loia::i16>(std::numeric_limits<loia::i16>::min()));
    CHECK(!loia::Json(static_cast<loia::i64>(std::numeric_limits<loia::i16>::max()) + 1).try_int<loia::i16>().has_value());
    CHECK(loia::Json(std::numeric_limits<loia::u32>::max()).try_int<loia::u32>() ==
          loia::Optional<loia::u32>(std::numeric_limits<loia::u32>::max()));
    CHECK(!loia::Json(static_cast<loia::u64>(std::numeric_limits<loia::u32>::max()) + 1).try_int<loia::u32>().has_value());
    CHECK(loia::Json(std::numeric_limits<loia::i64>::min()).try_int<loia::i64>() ==
          loia::Optional<loia::i64>(std::numeric_limits<loia::i64>::min()));
    CHECK(loia::Json(std::numeric_limits<loia::i64>::max()).try_int<loia::i64>() ==
          loia::Optional<loia::i64>(std::numeric_limits<loia::i64>::max()));
    CHECK(!loia::Json(std::numeric_limits<loia::u64>::max()).try_int<loia::i64>().has_value());
    CHECK(loia::Json(std::numeric_limits<loia::u64>::max()).try_int<loia::u64>() ==
          loia::Optional<loia::u64>(std::numeric_limits<loia::u64>::max()));
    CHECK(!loia::Json(-1).try_int<loia::u64>().has_value());

    // Strict Double rejection: even integral doubles like 0.0 and 42.0 are rejected by try_int<T>().
    for (double d : {0.0, -0.0, 1.0, 42.0, 1.5, -1.5, 1e300, std::numeric_limits<double>::quiet_NaN()}) {
        const loia::Json jd(d);
        CHECK(!jd.try_int<int>().has_value(), "{}", d);
        CHECK(!jd.try_int<loia::i64>().has_value(), "{}", d);
        CHECK(!jd.try_int<loia::u64>().has_value(), "{}", d);
        CHECK(!jd.ref().try_int<int>().has_value(), "{}", d);
    }

    // Non-numeric kinds rejected.
    CHECK(!loia::Json(nullptr).try_int<int>().has_value());
    CHECK(!loia::Json(true).try_int<int>().has_value());
    CHECK(!loia::Json("42").try_int<int>().has_value());
    CHECK(!loia::Json::array().try_int<int>().has_value());
    CHECK(!loia::Json::object().try_int<int>().has_value());
}

TEST("JsonDomTest/VisitConstMutableAndJsonRef") {
    auto tag_of = [](const auto &node) -> loia::StrView {
        return node.visit([](const auto &v) -> loia::StrView {
            using T = loia::remove_cvref_t<decltype(v)>;
            if constexpr (loia::SameAs<T, loia::nullptr_t>)
                return "null";
            else if constexpr (loia::SameAs<T, bool>)
                return v ? "true" : "false";
            else if constexpr (loia::SameAs<T, loia::i64>)
                return "i64";
            else if constexpr (loia::SameAs<T, loia::u64>)
                return "u64";
            else if constexpr (loia::SameAs<T, loia::f64>)
                return "f64";
            else if constexpr (loia::SameAs<T, loia::String>)
                return "string";
            else if constexpr (loia::SameAs<T, loia::JsonArray>)
                return "array";
            else if constexpr (loia::SameAs<T, loia::JsonObject>)
                return "object";
            else
                return "unexpected";
        });
    };

    const loia::Json j_null;
    const loia::Json j_true(true);
    const loia::Json j_i(-5);
    const loia::Json j_u(5u);
    const loia::Json j_d(2.5);
    const loia::Json j_s("hi");
    const loia::Json j_a = loia::Json::array();
    const loia::Json j_o = loia::Json::object();

    CHECK(tag_of(j_null) == "null");
    CHECK(tag_of(j_true) == "true");
    CHECK(tag_of(j_i) == "i64");
    CHECK(tag_of(j_u) == "u64");
    CHECK(tag_of(j_d) == "f64");
    CHECK(tag_of(j_s) == "string");
    CHECK(tag_of(j_a) == "array");
    CHECK(tag_of(j_o) == "object");

    // JsonRef dispatches nullptr_t for both missing and Null.
    CHECK(tag_of(loia::JsonRef{}) == "null");
    CHECK(tag_of(j_null.ref()) == "null");
    CHECK(tag_of(j_s.ref()) == "string");
    CHECK(tag_of(j_o.ref()) == "object");

    // Mutable visit allows in-place mutation.
    loia::Json mut_i(10);
    mut_i.visit([](auto &v) {
        if constexpr (loia::SameAs<loia::remove_cvref_t<decltype(v)>, loia::i64>) v += 5;
    });
    CHECK(mut_i.try_i64() == loia::Optional<loia::i64>(15));

    loia::Json mut_arr = loia::Json::array();
    mut_arr.visit([](auto &v) {
        if constexpr (loia::SameAs<loia::remove_cvref_t<decltype(v)>, loia::JsonArray>) v.push_back("added");
    });
    CHECK(mut_arr.size() == 1u);
    CHECK(mut_arr[0].try_str() == loia::Optional<loia::StrView>("added"));
}

TEST("JsonReaderTest/AccessorsAndKeyOffsetTracking") {
    const loia::StrView doc = "\xEF\xBB\xBF{\n  \"alpha\": 1,\n  \"\": 2,\n  \"b\\nc\": 3\n}";
    loia::JsonReadOptions opts;
    opts.max_depth = 32;
    loia::JsonReader r(doc, opts);
    CHECK(r.input() == doc);
    CHECK(r.options().max_depth == 32u);

    REQUIRE(r.begin_object());
    bool first = true;
    loia::String key;
    loia::usize key_start = 0;

    REQUIRE(r.next_object_key_with_offset(first, key, key_start));
    CHECK(key == "alpha");
    CHECK(doc[key_start] == 'a');
    CHECK(doc[key_start - 1] == '"');
    int v = 0;
    REQUIRE(r.read_int(v));
    CHECK(v == 1);

    REQUIRE(r.next_object_key_with_offset(first, key, key_start));
    CHECK(key == "");
    CHECK(doc[key_start] == '"');
    CHECK(doc[key_start - 1] == '"');
    REQUIRE(r.read_int(v));
    CHECK(v == 2);

    REQUIRE(r.next_object_key_with_offset(first, key, key_start));
    CHECK(key == "b\nc");
    CHECK(doc[key_start] == 'b');
    CHECK(doc[key_start - 1] == '"');
    REQUIRE(r.read_int(v));
    CHECK(v == 3);

    CHECK(!r.next_object_key_with_offset(first, key, key_start));
    CHECK(!r.has_error());
    CHECK(r.expect_eof());
}

TEST("JsonErrorTest/DecodeErrorPathPrependingAndFormatting") {
    CHECK(loia::json_error_code_name(loia::JsonErrorCode::DuplicateKey) == "DuplicateKey");

    loia::JsonDecodeError err;
    CHECK(!static_cast<bool>(err));
    err.code = loia::JsonErrorCode::NumberOutOfRange;
    err.offset = 24;
    err.detail = "integer out of range";
    CHECK(static_cast<bool>(err));

    err.prepend_field("volume_db");
    CHECK(err.path == "volume_db");
    err.prepend_index(1);
    CHECK(err.path == "[1].volume_db");
    err.prepend_index(0);
    CHECK(err.path == "[0][1].volume_db");
    err.prepend_field("tracks");
    CHECK(err.path == "tracks[0][1].volume_db");
    err.prepend_field("options");
    CHECK(err.path == "options.tracks[0][1].volume_db");

    // Empty path -> prepend_index.
    loia::JsonDecodeError idx_err;
    idx_err.prepend_index(3);
    CHECK(idx_err.path == "[3]");
    idx_err.prepend_field("arr");
    CHECK(idx_err.path == "arr[3]");

    // Formatting without source input (DOM decode error).
    const loia::String dom_fmt = loia::format_json_error(err);
    CHECK(dom_fmt == "NumberOutOfRange at options.tracks[0][1].volume_db: integer out of range");

    // Formatting with source input (text decode error with line:col and caret).
    const loia::StrView src = "{\"options\":{\"tracks\":[[{\"volume_db\":999999}]]}}";
    err.offset = 36;
    const loia::String text_fmt = loia::format_json_error(err, src);
    CHECK(text_fmt.starts_with("1:37: NumberOutOfRange at options.tracks[0][1].volume_db: integer out of range\n"));
    CHECK(text_fmt.ends_with("^"));
}

TEST("JsonTableRuntimeTest/DecodeEncodeObjectTextAndDom") {
    struct SampleObj {
        int id = 0;
        loia::String label{"default_label"};
        loia::Optional<int> opt{};
        int nullable_state = 0; // 0 = absent, 1 = null, 2 = value
        int nullable_val = 0;
        int skipped = 999;
    };

    auto read_id_text = [](loia::JsonReader &r, void *p, loia::JsonDecodeError &) -> bool {
        return r.read_int(static_cast<SampleObj *>(p)->id);
    };
    auto read_id_dom = [](loia::JsonRef ref, void *p, loia::JsonDecodeError &err) -> bool {
        if (auto v = ref.try_int<int>()) {
            static_cast<SampleObj *>(p)->id = *v;
            return true;
        }
        err.code = loia::JsonErrorCode::ExpectedInt;
        err.detail = "expected int";
        return false;
    };
    auto write_id = [](loia::JsonWriter &w, const void *p) { w.write_int(static_cast<const SampleObj *>(p)->id); };

    auto read_label_text = [](loia::JsonReader &r, void *p, loia::JsonDecodeError &) -> bool {
        return r.read_string(static_cast<SampleObj *>(p)->label);
    };
    auto read_label_dom = [](loia::JsonRef ref, void *p, loia::JsonDecodeError &err) -> bool {
        if (auto v = ref.try_str()) {
            static_cast<SampleObj *>(p)->label.assign(*v);
            return true;
        }
        err.code = loia::JsonErrorCode::ExpectedString;
        err.detail = "expected string";
        return false;
    };
    auto write_label = [](loia::JsonWriter &w, const void *p) { w.write_string(static_cast<const SampleObj *>(p)->label.view()); };

    auto read_opt_text = [](loia::JsonReader &r, void *p, loia::JsonDecodeError &) -> bool {
        auto &opt = static_cast<SampleObj *>(p)->opt;
        if (r.peek() == loia::JsonToken::Null) {
            opt.reset();
            return r.read_null();
        }
        int v = 0;
        if (!r.read_int(v)) return false;
        opt = v;
        return true;
    };
    auto read_opt_dom = [](loia::JsonRef ref, void *p, loia::JsonDecodeError &err) -> bool {
        auto &opt = static_cast<SampleObj *>(p)->opt;
        if (ref.is_null()) {
            opt.reset();
            return true;
        }
        if (auto v = ref.try_int<int>()) {
            opt = *v;
            return true;
        }
        err.code = loia::JsonErrorCode::ExpectedInt;
        err.detail = "expected int";
        return false;
    };
    auto write_opt = [](loia::JsonWriter &w, const void *p) { w.write_int(*static_cast<const SampleObj *>(p)->opt); };
    auto is_opt_present = [](const void *p) -> bool { return static_cast<const SampleObj *>(p)->opt.has_value(); };

    auto read_nullable_text = [](loia::JsonReader &r, void *p, loia::JsonDecodeError &) -> bool {
        auto *o = static_cast<SampleObj *>(p);
        if (r.peek() == loia::JsonToken::Null) {
            o->nullable_state = 1;
            return r.read_null();
        }
        if (!r.read_int(o->nullable_val)) return false;
        o->nullable_state = 2;
        return true;
    };
    auto read_nullable_dom = [](loia::JsonRef ref, void *p, loia::JsonDecodeError &err) -> bool {
        auto *o = static_cast<SampleObj *>(p);
        if (ref.is_null()) {
            o->nullable_state = 1;
            return true;
        }
        if (auto v = ref.try_int<int>()) {
            o->nullable_state = 2;
            o->nullable_val = *v;
            return true;
        }
        err.code = loia::JsonErrorCode::ExpectedInt;
        err.detail = "expected int";
        return false;
    };
    auto write_nullable = [](loia::JsonWriter &w, const void *p) {
        const auto *o = static_cast<const SampleObj *>(p);
        if (o->nullable_state == 1)
            w.write_null();
        else
            w.write_int(o->nullable_val);
    };
    auto is_nullable_present = [](const void *p) -> bool { return static_cast<const SampleObj *>(p)->nullable_state != 0; };

    const loia::detail::JsonFieldDesc fields[] = {
        {.name = "type", .flags = loia::detail::kFieldConstTag | loia::detail::kFieldRequired, .const_value = "sample"},
        {.name = "id", .flags = loia::detail::kFieldRequired, .read_text = read_id_text, .read_dom = read_id_dom, .write = write_id},
        {.name = "label",
         .flags = loia::detail::kFieldDefaultable,
         .read_text = read_label_text,
         .read_dom = read_label_dom,
         .write = write_label},
        {.name = "opt",
         .flags = loia::detail::kFieldOptional,
         .read_text = read_opt_text,
         .read_dom = read_opt_dom,
         .write = write_opt,
         .is_present = is_opt_present},
        {.name = "nullable",
         .flags = loia::detail::kFieldNullable | loia::detail::kFieldEmitNull,
         .read_text = read_nullable_text,
         .read_dom = read_nullable_dom,
         .write = write_nullable,
         .is_present = is_nullable_present},
        {.name = "skipped", .flags = loia::detail::kFieldSkip},
    };
    const loia::StrView ignored[] = {"_c"};
    loia::detail::JsonObjectDesc desc{};
    desc.fields = fields;
    desc.ignored_keys = ignored;
    desc.validate = [](const void *p, loia::JsonDecodeError &err) -> bool {
        if (static_cast<const SampleObj *>(p)->id < 0) {
            err.code = loia::JsonErrorCode::ConstraintViolated;
            err.detail = "id must be non-negative";
            return false;
        }
        return true;
    };

    // In-order & out-of-order + ignored key + defaultable + absent nullable + text/DOM parity.
    {
        const loia::StrView src = R"({"_c":"comment","id":42,"type":"sample","opt":null})";
        SampleObj t_obj{};
        loia::JsonReader r(src);
        loia::JsonDecodeError err;
        REQUIRE(loia::detail::decode_object_text(r, desc, &t_obj, err));
        CHECK(r.expect_eof());
        CHECK(t_obj.id == 42);
        CHECK(t_obj.label == "default_label");
        CHECK(!t_obj.opt.has_value());
        CHECK(t_obj.nullable_state == 0);

        auto dom = loia::parse_json(src);
        REQUIRE(dom.has_value());
        SampleObj d_obj{};
        loia::JsonDecodeError d_err;
        REQUIRE(loia::detail::decode_object_dom(dom->ref(), desc, &d_obj, d_err));
        CHECK(d_obj.id == 42);
        CHECK(d_obj.label == "default_label");
        CHECK(!d_obj.opt.has_value());
        CHECK(d_obj.nullable_state == 0);

        // Encode declared order: skips skipped, omits empty opt and absent nullable (even with kFieldEmitNull on nullable!).
        loia::JsonWriter w;
        loia::detail::encode_object(w, desc, &t_obj);
        CHECK(w.view() == R"({"type":"sample","id":42,"label":"default_label"})");

        // Encode sorted order via desc.sort_output + nullable explicit null.
        t_obj.nullable_state = 1;
        desc.sort_output = true;
        loia::JsonWriter ws;
        loia::detail::encode_object(ws, desc, &t_obj);
        CHECK(ws.view() == R"({"id":42,"label":"default_label","nullable":null,"type":"sample"})");
        desc.sort_output = false;

        // Encode sorted order via JsonWriter::options().sort_keys when desc.sort_output == false.
        loia::JsonWriter ws_opt({.sort_keys = true});
        CHECK(ws_opt.options().sort_keys);
        loia::detail::encode_object(ws_opt, desc, &t_obj);
        CHECK(ws_opt.view() == R"({"id":42,"label":"default_label","nullable":null,"type":"sample"})");
    }

    // kFieldOptional | kFieldEmitNull writes null when empty.
    {
        loia::detail::JsonFieldDesc emit_fields[6];
        for (loia::usize i = 0; i < 6; ++i) emit_fields[i] = fields[i];
        emit_fields[3].flags |= loia::detail::kFieldEmitNull;
        loia::detail::JsonObjectDesc emit_desc = desc;
        emit_desc.fields = emit_fields;
        SampleObj s{};
        s.id = 5;
        loia::JsonWriter w;
        loia::detail::encode_object(w, emit_desc, &s);
        CHECK(w.view() == R"({"type":"sample","id":5,"label":"default_label","opt":null})");
    }

    // Unknown key (and kFieldSkip key in input) rejected with exact key_start offset.
    {
        const loia::StrView src = R"({"type":"sample","id":1,"skipped":2})";
        SampleObj o{};
        loia::JsonReader r(src);
        loia::JsonDecodeError err;
        CHECK(!loia::detail::decode_object_text(r, desc, &o, err));
        CHECK(err.code == loia::JsonErrorCode::UnknownKey);
        CHECK(err.path == "skipped");
        CHECK(src[err.offset] == 's');
    }

    // Duplicate key rejected with exact key_start offset; allowed when allow_duplicate = true.
    {
        const loia::StrView src = R"({"type":"sample","id":1,"id":2})";
        SampleObj o{};
        loia::JsonReader r(src);
        loia::JsonDecodeError err;
        CHECK(!loia::detail::decode_object_text(r, desc, &o, err));
        CHECK(err.code == loia::JsonErrorCode::DuplicateKey);
        CHECK(err.path == "id");
        CHECK(err.offset == 25u);

        loia::detail::JsonObjectDesc dup_ok = desc;
        dup_ok.allow_duplicate = true;
        SampleObj o2{};
        loia::JsonReader r2(src);
        loia::JsonDecodeError err2;
        REQUIRE(loia::detail::decode_object_text(r2, dup_ok, &o2, err2));
        CHECK(o2.id == 2);
    }

    // Missing required key points to obj_start.
    {
        const loia::StrView src = R"(   {"type":"sample"})";
        SampleObj o{};
        loia::JsonReader r(src);
        loia::JsonDecodeError err;
        CHECK(!loia::detail::decode_object_text(r, desc, &o, err));
        CHECK(err.code == loia::JsonErrorCode::MissingKey);
        CHECK(err.path == "id");
        CHECK(err.offset == 3u);
    }

    // Const tag mismatch.
    {
        const loia::StrView src = R"({"type":"wrong","id":1})";
        SampleObj o{};
        loia::JsonReader r(src);
        loia::JsonDecodeError err;
        CHECK(!loia::detail::decode_object_text(r, desc, &o, err));
        CHECK(err.code == loia::JsonErrorCode::ConstraintViolated);
        CHECK(err.path == "type");
        CHECK(src[err.offset] == '"');
    }

    // Cross-field validate failure sets offset to obj_start when validate left it 0.
    {
        const loia::StrView src = R"(  {"type":"sample","id":-5})";
        SampleObj o{};
        loia::JsonReader r(src);
        loia::JsonDecodeError err;
        CHECK(!loia::detail::decode_object_text(r, desc, &o, err));
        CHECK(err.code == loia::JsonErrorCode::ConstraintViolated);
        CHECK(err.offset == 2u);
        CHECK(err.detail == "id must be non-negative");
    }

    // > 64 fields exercises heap/SmallVec bitset fallback.
    {
        constexpr loia::usize kWide = 70;
        loia::Vec<loia::String> names;
        loia::Vec<loia::detail::JsonFieldDesc> wide_fields;
        names.reserve(kWide);
        wide_fields.reserve(kWide);
        int seen_sum = 0;
        for (loia::usize i = 0; i < kWide; ++i) {
            names.push_back(loia::format("f{:02d}", static_cast<int>(i)));
        }
        auto read_any_int = [](loia::JsonReader &r, void *p, loia::JsonDecodeError &) -> bool {
            int v = 0;
            if (!r.read_int(v)) return false;
            *static_cast<int *>(p) += v;
            return true;
        };
        auto read_any_int_dom = [](loia::JsonRef ref, void *p, loia::JsonDecodeError &err) -> bool {
            if (auto v = ref.try_int<int>()) {
                *static_cast<int *>(p) += *v;
                return true;
            }
            err.code = loia::JsonErrorCode::ExpectedInt;
            return false;
        };
        for (loia::usize i = 0; i < kWide; ++i) {
            wide_fields.push_back(
                {.name = names[i].view(), .flags = loia::detail::kFieldRequired, .read_text = read_any_int, .read_dom = read_any_int_dom});
        }
        loia::detail::JsonObjectDesc wide_desc{};
        wide_desc.fields = loia::Span<const loia::detail::JsonFieldDesc>(wide_fields.data(), wide_fields.size());

        loia::JsonWriter w;
        w.begin_object();
        for (loia::usize i = 0; i < kWide; ++i) {
            w.key(names[i].view());
            w.write_int(1);
        }
        w.end_object();

        loia::JsonReader r(w.view());
        loia::JsonDecodeError err;
        REQUIRE(loia::detail::decode_object_text(r, wide_desc, &seen_sum, err));
        CHECK(seen_sum == static_cast<int>(kWide));

        // Duplicate on field #69 caught by >64 bitset.
        loia::JsonWriter w_dup;
        w_dup.begin_object();
        w_dup.key("f69");
        w_dup.write_int(1);
        w_dup.key("f69");
        w_dup.write_int(2);
        w_dup.end_object();
        loia::JsonReader r_dup(w_dup.view());
        loia::JsonDecodeError dup_err;
        CHECK(!loia::detail::decode_object_text(r_dup, wide_desc, &seen_sum, dup_err));
        CHECK(dup_err.code == loia::JsonErrorCode::DuplicateKey);
        CHECK(dup_err.path == "f69");
    }
}

TEST("JsonTableRuntimeTest/DecodeTaggedTextAndDom") {
    struct TaggedResult {
        loia::usize alt = 99;
        int val = 0;
    };

    const loia::StrView tags[] = {"note", "rest", ""};
    auto decode_alt_text = [](loia::usize idx, loia::JsonReader &sub, void *p, loia::JsonDecodeError &err) -> bool {
        auto *res = static_cast<TaggedResult *>(p);
        res->alt = idx;
        auto read_v = [](loia::JsonReader &r, void *q, loia::JsonDecodeError &) -> bool {
            return r.read_int(static_cast<TaggedResult *>(q)->val);
        };
        const loia::detail::JsonFieldDesc f_note[] = {
            {.name = "type", .flags = loia::detail::kFieldConstTag | loia::detail::kFieldRequired, .const_value = "note"},
            {.name = "pitch", .flags = loia::detail::kFieldRequired, .read_text = read_v},
        };
        const loia::detail::JsonFieldDesc f_rest[] = {
            {.name = "type", .flags = loia::detail::kFieldConstTag | loia::detail::kFieldRequired, .const_value = "rest"},
            {.name = "dur", .flags = loia::detail::kFieldRequired, .read_text = read_v},
        };
        const loia::detail::JsonFieldDesc f_untagged[] = {
            {.name = "val", .flags = loia::detail::kFieldRequired, .read_text = read_v},
        };
        loia::detail::JsonObjectDesc d{};
        if (idx == 0)
            d.fields = f_note;
        else if (idx == 1)
            d.fields = f_rest;
        else {
            d.fields = f_untagged;
            d.allow_unknown = true;
        }
        return loia::detail::decode_object_text(sub, d, res, err);
    };
    auto decode_alt_dom = [](loia::usize idx, loia::JsonRef sub, void *p, loia::JsonDecodeError &err) -> bool {
        auto *res = static_cast<TaggedResult *>(p);
        res->alt = idx;
        const loia::StrView key = (idx == 0) ? "pitch" : (idx == 1 ? "dur" : "val");
        if (auto v = sub[key].try_int<int>()) {
            res->val = *v;
            return true;
        }
        err.code = loia::JsonErrorCode::ExpectedInt;
        err.detail = "expected int";
        err.prepend_field(key);
        return false;
    };

    // Nested inside array: verify exact match AND inner error offset shifted by obj_start relative to outer input.
    {
        const loia::StrView doc = R"([ {"pitch":60,"type":"note"}, {"type":"rest","dur":"bad"} ])";
        loia::JsonReader r(doc);
        REQUIRE(r.begin_array());
        bool first = true;

        REQUIRE(r.next_array_elem(first));
        TaggedResult r0{};
        loia::JsonDecodeError e0;
        REQUIRE(loia::detail::decode_tagged_text(r, "type", tags, loia::Optional<loia::usize>(2), decode_alt_text, &r0, e0));
        CHECK(r0.alt == 0u);
        CHECK(r0.val == 60);

        REQUIRE(r.next_array_elem(first));
        TaggedResult r1{};
        loia::JsonDecodeError e1;
        CHECK(!loia::detail::decode_tagged_text(r, "type", tags, loia::Optional<loia::usize>(2), decode_alt_text, &r1, e1));
        CHECK(e1.code == loia::JsonErrorCode::ExpectedInt);
        CHECK(e1.path == "dur");
        // Verify err.offset points directly at `"bad"` in outer doc!
        CHECK(doc.substr(e1.offset, 5) == "\"bad\"");
    }

    // Absent tag and null tag both select default_idx when provided; fail cleanly when no default.
    for (loia::StrView src : {R"({"val":77})", R"({"type":null,"val":77})"}) {
        TaggedResult tr{};
        loia::JsonReader r(src);
        loia::JsonDecodeError err;
        REQUIRE(loia::detail::decode_tagged_text(r, "type", tags, loia::Optional<loia::usize>(2), decode_alt_text, &tr, err));
        CHECK(tr.alt == 2u);
        CHECK(tr.val == 77);

        auto dom = loia::parse_json(src);
        REQUIRE(dom.has_value());
        TaggedResult dr{};
        loia::JsonDecodeError derr;
        REQUIRE(loia::detail::decode_tagged_dom(dom->ref(), "type", tags, loia::Optional<loia::usize>(2), decode_alt_dom, &dr, derr));
        CHECK(dr.alt == 2u);
        CHECK(dr.val == 77);

        // Without default_idx: rejected.
        TaggedResult fail_tr{};
        loia::JsonReader fr(src);
        loia::JsonDecodeError ferr;
        CHECK(!loia::detail::decode_tagged_text(fr, "type", tags, loia::nullopt, decode_alt_text, &fail_tr, ferr));
        CHECK(ferr.path == "type");

        TaggedResult fail_dr{};
        loia::JsonDecodeError fderr;
        CHECK(!loia::detail::decode_tagged_dom(dom->ref(), "type", tags, loia::nullopt, decode_alt_dom, &fail_dr, fderr));
        CHECK(fderr.path == "type");
    }

    // Unknown tag and empty string tag (when "" is placeholder for default_idx) rejected.
    for (loia::StrView src : {R"({"type":"mystery"})", R"({"type":""})"}) {
        TaggedResult tr{};
        loia::JsonReader r(src);
        loia::JsonDecodeError err;
        CHECK(!loia::detail::decode_tagged_text(r, "type", tags, loia::Optional<loia::usize>(2), decode_alt_text, &tr, err));
        CHECK(err.code == loia::JsonErrorCode::ConstraintViolated);
        CHECK(err.path == "type");

        auto dom = loia::parse_json(src);
        REQUIRE(dom.has_value());
        TaggedResult dr{};
        loia::JsonDecodeError derr;
        CHECK(!loia::detail::decode_tagged_dom(dom->ref(), "type", tags, loia::Optional<loia::usize>(2), decode_alt_dom, &dr, derr));
        CHECK(derr.code == loia::JsonErrorCode::ConstraintViolated);
        CHECK(derr.path == "type");
    }

    // Duplicate tag key: rejected with DuplicateKey at second key offset when !allow_duplicate; last tag wins when allow_duplicate.
    {
        auto decode_alt_text_dup = [](loia::usize idx, loia::JsonReader &sub, void *p, loia::JsonDecodeError &err) -> bool {
            auto *res = static_cast<TaggedResult *>(p);
            res->alt = idx;
            auto read_v = [](loia::JsonReader &r, void *q, loia::JsonDecodeError &) -> bool {
                return r.read_int(static_cast<TaggedResult *>(q)->val);
            };
            const loia::detail::JsonFieldDesc f_note[] = {
                {.name = "pitch", .flags = loia::detail::kFieldRequired, .read_text = read_v},
            };
            const loia::detail::JsonFieldDesc f_rest[] = {
                {.name = "dur", .flags = loia::detail::kFieldRequired, .read_text = read_v},
            };
            const loia::detail::JsonFieldDesc f_untagged[] = {
                {.name = "val", .flags = loia::detail::kFieldRequired, .read_text = read_v},
            };
            loia::detail::JsonObjectDesc d{};
            d.allow_unknown = true;
            d.allow_duplicate = true;
            if (idx == 0) {
                d.fields = f_note;
            } else if (idx == 1) {
                d.fields = f_rest;
            } else {
                d.fields = f_untagged;
            }
            return loia::detail::decode_object_text(sub, d, res, err);
        };

        const loia::StrView dup_src = R"(  {"type":"note","dur":8,"type":"rest"})";
        {
            TaggedResult tr{};
            loia::JsonReader r(dup_src);
            loia::JsonDecodeError err;
            CHECK(!loia::detail::decode_tagged_text(r, "type", tags, loia::Optional<loia::usize>(2), decode_alt_text_dup, &tr, err,
                                                    /*allow_duplicate=*/false));
            CHECK(err.code == loia::JsonErrorCode::DuplicateKey);
            CHECK(err.path == "type");
            CHECK(dup_src.substr(err.offset, 4) == "type");
            CHECK(err.offset > 20u);
        }
        {
            TaggedResult tr{};
            loia::JsonReader r(dup_src);
            loia::JsonDecodeError err;
            REQUIRE(loia::detail::decode_tagged_text(r, "type", tags, loia::Optional<loia::usize>(2), decode_alt_text_dup, &tr, err,
                                                     /*allow_duplicate=*/true));
            CHECK(tr.alt == 1u);
            CHECK(tr.val == 8);
        }
        // Last-wins transitioning string -> null and null -> string.
        {
            const loia::StrView to_null = R"({"type":"note","val":5,"type":null})";
            TaggedResult tr{};
            loia::JsonReader r(to_null);
            loia::JsonDecodeError err;
            REQUIRE(loia::detail::decode_tagged_text(r, "type", tags, loia::Optional<loia::usize>(2), decode_alt_text_dup, &tr, err,
                                                     /*allow_duplicate=*/true));
            CHECK(tr.alt == 2u);
            CHECK(tr.val == 5);
        }
        {
            const loia::StrView from_null = R"({"type":null,"pitch":64,"type":"note"})";
            TaggedResult tr{};
            loia::JsonReader r(from_null);
            loia::JsonDecodeError err;
            REQUIRE(loia::detail::decode_tagged_text(r, "type", tags, loia::Optional<loia::usize>(2), decode_alt_text_dup, &tr, err,
                                                     /*allow_duplicate=*/true));
            CHECK(tr.alt == 0u);
            CHECK(tr.val == 64);
        }

        // DOM duplicate tag key parity using a raw JsonObject with duplicate "type" entries.
        loia::JsonObject dup_obj;
        dup_obj.push_back("type", "note");
        dup_obj.push_back("dur", 12);
        dup_obj.push_back("type", "rest");
        const loia::Json dup_dom(loia::move(dup_obj));
        {
            TaggedResult dr{};
            loia::JsonDecodeError derr;
            CHECK(!loia::detail::decode_tagged_dom(dup_dom.ref(), "type", tags, loia::Optional<loia::usize>(2), decode_alt_dom, &dr, derr,
                                                   /*allow_duplicate=*/false));
            CHECK(derr.code == loia::JsonErrorCode::DuplicateKey);
            CHECK(derr.path == "type");
        }
        {
            TaggedResult dr{};
            loia::JsonDecodeError derr;
            REQUIRE(loia::detail::decode_tagged_dom(dup_dom.ref(), "type", tags, loia::Optional<loia::usize>(2), decode_alt_dom, &dr, derr,
                                                    /*allow_duplicate=*/true));
            CHECK(dr.alt == 1u);
            CHECK(dr.val == 12);
        }
    }
}

TEST("JsonNumericFastPathTest/EiselLemireAndZmijBitExactParity") {
    auto bits_of = [](double d) noexcept -> loia::u64 { return __builtin_bit_cast(loia::u64, d); };

    auto verify_double = [&](double d) {
        loia::JsonWriter w;
        w.write_f64(d);
        const loia::StrView out = w.view();

        // Char-exact parity against std::to_chars(..., std::chars_format::general).
        char ref_buf[64];
        const auto tc = std::to_chars(ref_buf, ref_buf + sizeof(ref_buf), d, std::chars_format::general);
        REQUIRE(tc.ec == std::errc{});
        const loia::StrView ref(ref_buf, static_cast<loia::usize>(tc.ptr - ref_buf));
        REQUIRE(out == ref, "to_chars mismatch for bits=0x{:x}", bits_of(d));

        // Bit-exact round-trip through JsonReader::read_f64.
        loia::JsonReader r(out);
        double rt = 0.0;
        REQUIRE((r.read_f64(rt) && r.expect_eof()), "failed to re-parse: {}", std::string(out.data(), out.size()));
        REQUIRE(bits_of(rt) == bits_of(d), "round-trip mismatch for {}", std::string(out.data(), out.size()));

        // Bit-exact parse parity against std::from_chars.
        double std_rt = 0.0;
        const auto fc = std::from_chars(out.data(), out.data() + out.size(), std_rt);
        REQUIRE(fc.ec == std::errc{});
        REQUIRE(fc.ptr == out.data() + out.size());
        REQUIRE(bits_of(rt) == bits_of(std_rt));
    };

    // Exact general-format contract values, sci_exp boundaries, and ties.
    const std::pair<double, loia::StrView> exact_cases[] = {
        {0.0, "0"},
        {-0.0, "-0"},
        {1.0, "1"},
        {-1.0, "-1"},
        {0.25, "0.25"},
        {0.5, "0.5"},
        {0.75, "0.75"},
        {100000.0, "100000"},
        {999999.0, "999999"},
        {999999.9, "999999.9"},
        {1000000.0, "1e+06"},
        {-1000000.0, "-1e+06"},
        {1234567.0, "1.234567e+06"},
        {0.0001, "0.0001"},
        {9.999999999999999e-5, "9.999999999999999e-05"},
        {1e-5, "1e-05"},
        {-1e-5, "-1e-05"},
        {0.1 + 0.2, "0.30000000000000004"},
        {1.2246961703534379e+17, "1.2246961703534379e+17"},
        {std::numeric_limits<double>::min(), "2.2250738585072014e-308"},
        {-std::numeric_limits<double>::min(), "-2.2250738585072014e-308"},
        {std::numeric_limits<double>::max(), "1.7976931348623157e+308"},
        {-std::numeric_limits<double>::max(), "-1.7976931348623157e+308"},
        {std::numeric_limits<double>::denorm_min(), "5e-324"},
        {-std::numeric_limits<double>::denorm_min(), "-5e-324"},
    };
    for (const auto &[val, expected_str] : exact_cases) {
        loia::JsonWriter w;
        w.write_f64(val);
        CHECK(w.view() == expected_str);
        verify_double(val);
    }

    // All powers of 10 (1e-323 .. 1e+308) and +/- 1 ULP, both signs.
    for (int exp = -323; exp <= 308; ++exp) {
        const std::string s = "1e" + std::to_string(exp);
        double p10 = 0.0;
        const auto fc = std::from_chars(s.data(), s.data() + s.size(), p10);
        REQUIRE(fc.ec == std::errc{});
        const loia::u64 base_b = bits_of(p10);
        for (int delta = -1; delta <= 1; ++delta) {
            const loia::i64 b = static_cast<loia::i64>(base_b) + delta;
            if (b < 0 || static_cast<loia::u64>(b) >= (loia::u64{0x7FFu} << 52)) continue;
            verify_double(__builtin_bit_cast(double, static_cast<loia::u64>(b)));
            verify_double(__builtin_bit_cast(double, static_cast<loia::u64>(b) | (loia::u64{1} << 63)));
        }
    }

    // All powers of 2 and +/- 2 ULPs (both signs), plus subnormals near 0 and DBL_MIN.
    for (loia::u64 e = 0; e < 0x7FFu; ++e) {
        const loia::u64 base_bits = e << 52;
        for (int delta = -2; delta <= 2; ++delta) {
            const loia::i64 b = static_cast<loia::i64>(base_bits) + delta;
            if (b < 0 || static_cast<loia::u64>(b) >= (loia::u64{0x7FFu} << 52)) continue;
            verify_double(__builtin_bit_cast(double, static_cast<loia::u64>(b)));
            verify_double(__builtin_bit_cast(double, static_cast<loia::u64>(b) | (loia::u64{1} << 63)));
        }
    }
    for (loia::u64 sub = 1; sub <= 256; ++sub) {
        verify_double(__builtin_bit_cast(double, sub));
        verify_double(__builtin_bit_cast(double, sub | (loia::u64{1} << 63)));
        const loia::u64 hi_sub = (loia::u64{1} << 52) - sub;
        verify_double(__builtin_bit_cast(double, hi_sub));
        verify_double(__builtin_bit_cast(double, hi_sub | (loia::u64{1} << 63)));
    }

    // 100,000 deterministic random finite doubles covering normal, subnormal, fixed, scientific, and tie cases.
    loia::u64 rng = 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < 100000; ++i) {
        rng ^= rng >> 12;
        rng ^= rng << 25;
        rng ^= rng >> 27;
        const loia::u64 bits = rng * 0x2545F4914F6CDD1DULL;
        if (((bits >> 52) & 0x7FFu) == 0x7FFu) continue;
        verify_double(__builtin_bit_cast(double, bits));
    }

    // Buffer-boundary stress: emit worst-case fixed (-0.00012345678901234567, 23B) and scientific (-DBL_MAX, 24B + 3B scratch)
    // across varying initial buffer offsets to verify ensure_space(kDoubleBufferSize) never overruns under ASan.
    for (loia::usize pad = 0; pad <= 64; ++pad) {
        loia::StrBuf sb;
        for (loia::usize i = 0; i < pad; ++i) sb.push_back('x');
        loia::JsonWriter w(sb);
        w.begin_array();
        w.write_f64(-std::numeric_limits<double>::max());
        w.write_f64(-0.00012345678901234567);
        w.write_f64(-123456.78901234567);
        w.write_f64(-std::numeric_limits<double>::denorm_min());
        w.end_array();
        const loia::StrView tail = sb.view().substr(pad);
        CHECK(tail == "[-1.7976931348623157e+308,-0.00012345678901234567,-123456.78901234567,-5e-324]");
    }

    // Adversarial decimal strings testing 20+ digits, many fraction zeros, truncation fallback, underflow, overflow.
    for (loia::StrView lit : {
             "12345678901234567890",
             "12345678901234567895",
             "123456789012345678901234567890",
             "0.000000000000000000000001234567890123456789",
             "9007199254740991",
             "9007199254740992",
             "9007199254740993",
             "2.2250738585072014e-308",
             "2.225073858507201e-308",
             "1.7976931348623157e+308",
             "1e-324",
             "3e-324",
             "5e-324",
             "0.000000000000000000000e+999999",
             "-0.000000000000000000000e+999999",
         }) {
        loia::JsonReader r(lit);
        double got = 0.0;
        REQUIRE((r.read_f64(got) && r.expect_eof()), "{}", std::string(lit.data(), lit.size()));
        double expected = 0.0;
        const auto fc = std::from_chars(lit.data(), lit.data() + lit.size(), expected);
        if (fc.ec == std::errc{}) {
            CHECK(bits_of(got) == bits_of(expected), "{}", std::string(lit.data(), lit.size()));
        }
    }
    // Overflow must fail with NumberOutOfRange; underflow yields signed zero.
    {
        loia::JsonReader r("1e400");
        double v = 0.0;
        CHECK(!r.read_f64(v));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
    {
        loia::JsonReader r("-1e-400");
        double v = 1.0;
        REQUIRE(r.read_f64(v));
        CHECK(bits_of(v) == bits_of(-0.0));
    }
}

TEST("JsonNumericFastPathTest/SwarIntegerBoundariesAndDelimiters") {
    const std::pair<loia::StrView, loia::i64> signed_ok[] = {
        {"0", 0},
        {"-0", 0},
        {"7", 7},
        {"-7", -7},
        {"99999999", 99999999LL},
        {"100000000", 100000000LL},
        {"-123456789", -123456789LL},
        {"99999999999999999", 99999999999999999LL},
        {"123456789012345678", 123456789012345678LL},
        {"9223372036854775807", std::numeric_limits<loia::i64>::max()},
        {"-9223372036854775808", std::numeric_limits<loia::i64>::min()},
    };
    for (const auto &[lit, expected] : signed_ok) {
        for (loia::StrView suffix : {"", ",", "]", "}", " ", "\t", "\n"}) {
            std::string text(lit.data(), lit.size());
            text.append(suffix.data(), suffix.size());
            loia::JsonReader r(loia::StrView(text.data(), text.size()));
            loia::i64 got = -1;
            REQUIRE(r.read_i64(got), "{}", text);
            CHECK(got == expected, "{}", text);
        }
    }
    for (loia::StrView overflow_i64 : {"9223372036854775808", "-9223372036854775809", "99999999999999999999"}) {
        loia::JsonReader r(overflow_i64);
        loia::i64 v = 0;
        CHECK(!r.read_i64(v));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
    for (loia::StrView bad_int : {"12345678.5", "12345678e1"}) {
        loia::JsonReader r(bad_int);
        loia::i64 v = 0;
        CHECK(!r.read_i64(v));
        CHECK(r.error().code == loia::JsonErrorCode::ExpectedInt);
    }
    for (loia::StrView malformed : {"12345678_0", "12345678x", "012345678"}) {
        loia::JsonReader r(malformed);
        loia::i64 v = 0;
        CHECK(!r.read_i64(v));
        CHECK(r.error().code == loia::JsonErrorCode::InvalidNumber);
    }
    {
        loia::JsonReader r("18446744073709551615");
        loia::u64 u = 0;
        REQUIRE((r.read_u64(u) && r.expect_eof()));
        CHECK(u == std::numeric_limits<loia::u64>::max());
    }
    {
        loia::JsonReader r("18446744073709551616");
        loia::u64 u = 0;
        CHECK(!r.read_u64(u));
        CHECK(r.error().code == loia::JsonErrorCode::NumberOutOfRange);
    }
}

TEST("JsonSimdStringTest/BoundaryLengthsEscapesUtf8AndWhitespace") {
    // Test clean ASCII, escapes, and multibyte UTF-8 across every length 0..70 (covering 8/16/23/32/64 boundaries).
    for (loia::usize len = 0; len <= 70; ++len) {
        std::string plain(len, 'a');
        for (loia::usize k = 0; k < len; ++k) plain[k] = static_cast<char>('a' + (k % 26));

        loia::JsonWriter w;
        w.write_string(loia::StrView(plain.data(), plain.size()));
        loia::JsonReader r(w.view());
        loia::String decoded;
        REQUIRE((r.read_string(decoded) && r.expect_eof()), "len={}", len);
        CHECK(decoded.view() == loia::StrView(plain.data(), plain.size()));

        if (len > 0) {
            for (loia::usize pos : {loia::usize{0}, len / 2, len - 1}) {
                std::string with_esc = plain;
                with_esc[pos] = '\n';
                loia::JsonWriter we;
                we.write_string(loia::StrView(with_esc.data(), with_esc.size()));
                loia::JsonReader re(we.view());
                loia::String dec_esc;
                REQUIRE((re.read_string(dec_esc) && re.expect_eof()));
                CHECK(dec_esc.view() == loia::StrView(with_esc.data(), with_esc.size()));

                // Invalid UTF-8 byte at boundary must be rejected on parse and replaced with U+FFFD on write.
                std::string bad_utf8 = plain;
                bad_utf8[pos] = '\xFF';
                loia::JsonWriter wu;
                wu.write_string(loia::StrView(bad_utf8.data(), bad_utf8.size()));
                CHECK(wu.view().find("\xEF\xBF\xBD").has_value());

                std::string raw_quoted = "\"";
                raw_quoted.append(bad_utf8);
                raw_quoted.push_back('"');
                loia::JsonReader ru(loia::StrView(raw_quoted.data(), raw_quoted.size()));
                loia::String sink;
                CHECK(!ru.read_string(sink));
                CHECK(ru.error().code == loia::JsonErrorCode::InvalidUtf8);
            }
        }
    }

    // Long escaped string (> 512-byte stack staging buffer in read_string).
    {
        std::string big;
        for (int i = 0; i < 80; ++i) big += "line\"\\/\t\n\x1f\xE4\xB8\xAD\xF0\x9D\x84\x9E";
        loia::JsonWriter w;
        w.write_string(loia::StrView(big.data(), big.size()));
        loia::JsonReader r(w.view());
        loia::String decoded;
        REQUIRE((r.read_string(decoded) && r.expect_eof()));
        CHECK(decoded.view() == loia::StrView(big.data(), big.size()));
    }

    // Whitespace skip across 0..40 bytes with mixed whitespace and non-ws control byte stop.
    for (loia::usize n = 0; n <= 40; ++n) {
        std::string s;
        const char ws_chars[4] = {' ', '\t', '\n', '\r'};
        for (loia::usize i = 0; i < n; ++i) s.push_back(ws_chars[i & 3]);
        s.push_back('\x01');
        loia::JsonReader r(loia::StrView(s.data(), s.size()));
        r.skip_ws();
        CHECK(r.offset() == n);
    }
}

TEST("JsonNumericFastPathTest/RoundingModeIndependenceCancellingExponentsAndConstViewThreadSafety", loia::test::Serial) {
    // 1. Eisel-Lemire float parsing must be independent of active FP rounding mode (matches std::from_chars).
    const int saved_round = std::fegetround();
    auto restore_round = loia::make_defer([saved_round]() noexcept { (void) std::fesetround(saved_round); });

    const char *inputs[] = {
        "0.1", "0.2", "0.3", "-0.1", "1e-5", "123.456789", "1e22", "-3.141592653589793", "5e-324", "1.7976931348623157e308"};
    const int modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    for (const char *s : inputs) {
        REQUIRE(std::fesetround(FE_TONEAREST) == 0);
        double ref = 0.0;
        const std::string_view sv(s);
        REQUIRE(std::from_chars(sv.data(), sv.data() + sv.size(), ref).ec == std::errc{});
        const loia::u64 ref_bits = __builtin_bit_cast(loia::u64, ref);

        for (int mode : modes) {
            REQUIRE(std::fesetround(mode) == 0);
            loia::JsonReader r(loia::StrView(sv.data(), sv.size()));
            loia::f64 got = 0.0;
            REQUIRE((r.read_f64(got) && r.expect_eof()), "{} mode={}", s, mode);
            CHECK(__builtin_bit_cast(loia::u64, got) == ref_bits, "{} mode={}", s, mode);

            auto dom = loia::parse_json(loia::StrView(sv.data(), sv.size()));
            REQUIRE(dom.has_value(), "{} mode={}", s, mode);
            CHECK(__builtin_bit_cast(loia::u64, dom->f64_or()) == ref_bits, "{} mode={}", s, mode);
        }
    }
    (void) std::fesetround(saved_round);

    // 2. Large cancelling fractional zeros + explicit exponent must not lose precision to clamping.
    {
        std::string cancel_frac = "0.";
        cancel_frac.append(1000000, '0');
        cancel_frac += "1e1000000";
        loia::JsonReader r(loia::StrView(cancel_frac.data(), cancel_frac.size()));
        loia::f64 got = 0.0;
        REQUIRE((r.read_f64(got) && r.expect_eof()));
        CHECK(__builtin_bit_cast(loia::u64, got) == __builtin_bit_cast(loia::u64, 0.1));

        auto dom = loia::parse_json(loia::StrView(cancel_frac.data(), cancel_frac.size()));
        REQUIRE(dom.has_value());
        CHECK(__builtin_bit_cast(loia::u64, dom->f64_or()) == __builtin_bit_cast(loia::u64, 0.1));
    }
    {
        std::string cancel_int = "1";
        cancel_int.append(1000000, '0');
        cancel_int += "e-1000001";
        loia::JsonReader r(loia::StrView(cancel_int.data(), cancel_int.size()));
        loia::f64 got = 0.0;
        REQUIRE((r.read_f64(got) && r.expect_eof()));
        CHECK(__builtin_bit_cast(loia::u64, got) == __builtin_bit_cast(loia::u64, 0.1));
    }

    // 3. Concurrent const JsonWriter::view() calls on a finished writer must be data-race-free (verified under TSan).
    {
        loia::JsonWriter w;
        w.begin_object();
        w.key("msg");
        w.write_string("hello");
        w.key("num");
        w.write_i64(42);
        w.end_object();

        const loia::JsonWriter &cw = w;
        loia::String s1;
        loia::String s2;
        loia::Thread t1([&]() { s1 = loia::String(cw.view()); });
        loia::Thread t2([&]() { s2 = loia::String(cw.view()); });
        t1.join();
        t2.join();
        CHECK(s1.view() == R"({"msg":"hello","num":42})");
        CHECK(s2.view() == R"({"msg":"hello","num":42})");
    }
}

TEST("JsonWriterTest/DomPrettyParityPreReserveAndMultiEscapeDrain") {
    // Independent streaming reference using manual JsonWriter methods (does not invoke write_dom).
    auto stream_reference = [](loia::JsonWriter &w, const loia::Json &node, auto &self) -> void {
        switch (node.kind()) {
            case loia::JsonKind::Null: w.write_null(); break;
            case loia::JsonKind::Bool: w.write_bool(node.bool_or()); break;
            case loia::JsonKind::Int: w.write_i64(node.i64_or()); break;
            case loia::JsonKind::Uint: w.write_u64(node.u64_or()); break;
            case loia::JsonKind::Double: w.write_f64(node.f64_or()); break;
            case loia::JsonKind::String: w.write_string(node.str_or()); break;
            case loia::JsonKind::Array: {
                w.begin_array();
                for (const loia::Json &elem : node.elements()) {
                    self(w, elem, self);
                }
                w.end_array();
                break;
            }
            case loia::JsonKind::Object: {
                w.begin_object();
                const loia::JsonObject &obj = *node.try_object();
                if (w.options().sort_keys && !obj.is_sorted() && obj.size() > 1) {
                    const auto *entries = obj.data();
                    loia::SmallVec<loia::usize, 16> order;
                    for (loia::usize i = 0; i < obj.size(); ++i) order.push_back(i);
                    loia::sort(order.begin(), order.end(), [entries](loia::usize a, loia::usize b) noexcept {
                        const int cmp = entries[a].first.view().compare(entries[b].first.view());
                        return cmp != 0 ? (cmp < 0) : (a < b);
                    });
                    for (loia::usize idx : order) {
                        w.key(entries[idx].first.view());
                        self(w, entries[idx].second, self);
                    }
                } else {
                    for (const auto &[k, v] : obj) {
                        w.key(k.view());
                        self(w, v, self);
                    }
                }
                w.end_object();
                break;
            }
        }
    };

    loia::JsonObject inner;
    inner["z"] = "line1\nline2\"quoted\"\\slash/del\x7F\x01";
    inner["a"] = loia::Json(loia::JsonArray{});
    inner["m"] = loia::Json(loia::JsonObject{});
    inner["num"] = 123.5;

    loia::JsonObject deep_empty_obj = loia::JsonObject::sorted();
    deep_empty_obj.set("alpha", true);
    deep_empty_obj.set("beta", nullptr);

    loia::JsonArray arr;
    arr.push_back(loia::Json(loia::move(inner)));
    arr.push_back(loia::Json(loia::move(deep_empty_obj)));
    arr.push_back(loia::Json(loia::JsonArray{}));
    arr.push_back(loia::Json(static_cast<loia::u64>(18446744073709551615ULL)));
    arr.push_back(loia::Json(static_cast<loia::i64>(-9223372036854775807LL - 1)));
    arr.push_back(loia::Json("\xFF\xE2\x82!"));

    loia::JsonObject root;
    root["items"] = loia::Json(loia::move(arr));
    root["empty_arr"] = loia::Json(loia::JsonArray{});
    root["empty_obj"] = loia::Json(loia::JsonObject{});
    root["k/1"] = "ok";
    const loia::Json dom(loia::move(root));

    // Bit-exact parity across indent levels (including >16-space deep indent), sort_keys, escape_slash, escape_del, repair_invalid_utf8.
    for (int indent : {-1, 0, 1, 2, 4, 20}) {
        for (bool sort_keys : {false, true}) {
            for (bool esc_slash : {false, true}) {
                for (bool esc_del : {false, true}) {
                    for (bool repair : {true, false}) {
                        const loia::JsonWriteOptions opts{
                            .indent = indent,
                            .escape_slash = esc_slash,
                            .escape_del = esc_del,
                            .repair_invalid_utf8 = repair,
                            .sort_keys = sort_keys,
                        };
                        loia::JsonWriter ref_w(opts);
                        stream_reference(ref_w, dom, stream_reference);
                        const loia::String expected = ref_w.take();
                        const loia::String actual = loia::dump_json(dom, opts);
                        CHECK(actual == expected, "indent={} sort={}", indent, sort_keys);

                        // Also verify write_dom nested inside an existing writer + external StrBuf prefix + const view().
                        loia::StrBuf ext_ref;
                        ext_ref.append("p=");
                        loia::JsonWriter w_ref(ext_ref, opts);
                        w_ref.begin_object();
                        w_ref.key("head");
                        w_ref.write_int(1);
                        w_ref.key("dom");
                        stream_reference(w_ref, dom, stream_reference);
                        w_ref.key("empty");
                        w_ref.begin_array();
                        w_ref.end_array();
                        w_ref.end_object();

                        loia::StrBuf ext_act;
                        ext_act.append("p=");
                        loia::JsonWriter w_act(ext_act, opts);
                        w_act.begin_object();
                        w_act.key("head");
                        w_act.write_int(1);
                        w_act.key("dom");
                        w_act.write_dom(dom);
                        w_act.key("empty");
                        w_act.write_dom(loia::Json::array());
                        w_act.end_object();

                        CHECK(w_act.view() == w_ref.view());
                        CHECK(ext_act.view() == ext_ref.view());
                    }
                }
            }
        }
    }

    // Multi-escape bit-drain across 16B/32B SIMD boundaries, dense escapes, and UTF-8 sequences crossing chunk boundaries.
    {
        for (loia::usize prefix = 0; prefix <= 34; ++prefix) {
            // 1. Dense ASCII escapes at varying gaps (0, 1, 2, 7, 15).
            std::string dense(prefix, 'a');
            dense += "\"\\\n\t\r\b\f\x01x\"yy\\zzz\x1f"
                     "0123456789abcde\"\\";
            for (bool repair : {true, false}) {
                loia::JsonWriter w({.repair_invalid_utf8 = repair});
                w.write_string(loia::StrView(dense.data(), dense.size()));
                loia::JsonReader r(w.view());
                loia::String out;
                REQUIRE((r.read_string(out) && r.expect_eof()), "prefix={}", prefix);
                CHECK(out.view() == loia::StrView(dense.data(), dense.size()));
            }

            // 2. Multi-byte UTF-8 sequences crossing 16-byte / 32-byte boundaries followed by escapes in the same/next chunk.
            std::string utf8_cross(prefix, 'b');
            utf8_cross += "\xF0\x9D\x84\x9E\"mid\xE4\xB8\xAD\\end\xC3\xA9\n";
            utf8_cross.append(20, 'c');
            {
                loia::JsonWriter w({.repair_invalid_utf8 = true});
                w.write_string(loia::StrView(utf8_cross.data(), utf8_cross.size()));
                loia::JsonReader r(w.view());
                loia::String out;
                REQUIRE((r.read_string(out) && r.expect_eof()), "utf8 prefix={}", prefix);
                CHECK(out.view() == loia::StrView(utf8_cross.data(), utf8_cross.size()));
            }

            // 3. Invalid UTF-8 bytes crossing 16-byte / 32-byte boundaries alongside escapes.
            std::string bad_cross(prefix, 'k');
            bad_cross += "\xE2\x82\"after\xFF\\tail\x01";
            {
                const loia::String got = loia::dump_json(loia::Json(loia::StrView(bad_cross.data(), bad_cross.size())));
                CHECK(loia::is_valid_utf8(got), "bad prefix={}", prefix);
                auto parsed = loia::parse_json(got);
                REQUIRE(parsed.has_value(), "bad prefix={}", prefix);
                std::string expected(prefix, 'k');
                expected += "\xEF\xBF\xBD\"after\xEF\xBF\xBD\\tail\x01";
                CHECK(parsed->try_str() == loia::Optional<loia::StrView>(loia::StrView(expected.data(), expected.size())));

                const loia::String got_raw =
                    loia::dump_json(loia::Json(loia::StrView(bad_cross.data(), bad_cross.size())), {.repair_invalid_utf8 = false});
                std::string expected_raw = "\"";
                expected_raw.append(prefix, 'k');
                expected_raw += "\xE2\x82\\\"after\xFF\\\\tail\\u0001\"";
                CHECK(got_raw.view() == loia::StrView(expected_raw.data(), expected_raw.size()));
            }
        }
    }

    // Pre-reserve smoke check on large root String (ASCII + heavy escapes) and large Array/Object (compact & pretty).
    {
        loia::String big_ascii = loia::String::repeated('A', 128 * 1024);
        const loia::String dumped_ascii = loia::dump_json(loia::Json(big_ascii));
        CHECK(dumped_ascii.size() == big_ascii.size() + 2);
        CHECK(dumped_ascii.view().substr(1, big_ascii.size()) == big_ascii.view());

        std::string big_esc;
        big_esc.reserve(64 * 1024);
        for (int i = 0; i < 8192; ++i) big_esc += "a\"b\\c\nd\t";
        const loia::String dumped_esc = loia::dump_json(loia::Json(loia::StrView(big_esc.data(), big_esc.size())));
        auto parsed_esc = loia::parse_json(dumped_esc);
        REQUIRE(parsed_esc.has_value());
        CHECK(parsed_esc->str_or() == loia::StrView(big_esc.data(), big_esc.size()));

        loia::JsonObject big_obj;
        for (int i = 0; i < 200; ++i) {
            big_obj[loia::format("key_{:03d}", i)] = i;
        }
        const loia::Json big_dom(loia::move(big_obj));
        const loia::String big_compact = loia::dump_json(big_dom);
        const loia::String big_pretty = loia::dump_json(big_dom, {.indent = 2});
        auto p_c = loia::parse_json(big_compact);
        auto p_p = loia::parse_json(big_pretty);
        REQUIRE((p_c.has_value() && p_p.has_value()));
        CHECK(loia::json_equal(big_dom, *p_c, true));
        CHECK(loia::json_equal(big_dom, *p_p, true));
    }

    // Skewed DOM pre_reserve_dom cap: must not extrapolate 4 samples into GB OOM.
    {
        loia::JsonArray skewed;
        skewed.reserve(4096);
        skewed.push_back(loia::Json(loia::String::repeated('Z', 1u << 20)));
        for (int i = 1; i < 4096; ++i) skewed.push_back(loia::Json(nullptr));
        const loia::String out = loia::dump_json(loia::Json(loia::move(skewed)));
        CHECK(out.size() == 2u + (1u << 20) + 2u + 4095u * 5u);
        CHECK(out.capacity() <= (4u << 20) + 64u);

        loia::JsonArray sub;
        sub.reserve(10000);
        sub.push_back(loia::Json(loia::String::repeated('Q', 10240)));
        for (int i = 1; i < 10000; ++i) sub.push_back(loia::Json(nullptr));

        loia::JsonArray skewed_nested;
        skewed_nested.reserve(4096);
        skewed_nested.push_back(loia::Json(loia::move(sub)));
        for (int i = 1; i < 4096; ++i) skewed_nested.push_back(loia::Json(loia::JsonArray{}));
        const loia::String out_nested = loia::dump_json(loia::Json(loia::move(skewed_nested)));
        CHECK(out_nested.size() == 2u + (2u + 10242u + 9999u * 5u) + 4095u * 3u);
        CHECK(out_nested.capacity() <= (4u << 20) + 64u);
    }
}

} // namespace
