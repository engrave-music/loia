#include <source_location>

#include <loia/macros/test.h>

import loia;
import loia.test;

namespace {

using loia::SourceLocation;

struct Compatible {
    constexpr const char *file_name() const { return "compatible.cpp"; }

    constexpr const char *function_name() const { return "some_function"; }

    constexpr int line() const { return 22; }

    constexpr unsigned column() const { return 0; }
};

static_assert(!loia::is_constructible_v<SourceLocation, int>);
static_assert(!SourceLocation{}.valid());
static_assert(SourceLocation(Compatible{}) == SourceLocation("compatible.cpp", "some_function", 22));
static_assert(SourceLocation("a", "f", 1) != SourceLocation("a", "g", 1));
static_assert(SourceLocation("a", "f", 1) != SourceLocation("a", "f", 1, 2));

constexpr SourceLocation capture(SourceLocation loc = SourceLocation::current()) { return loc; }

struct Capture {
    SourceLocation location;

    constexpr Capture(SourceLocation loc = SourceLocation::current()) : location(loc) {}
};

template <class T>
struct CaptureTemplate {
    SourceLocation location;

    constexpr CaptureTemplate(T, SourceLocation loc = SourceLocation::current()) : location(loc) {}
};

template <class T>
constexpr SourceLocation capture_template(T, SourceLocation loc = SourceLocation::current()) {
    return loc;
}

template <class T>
constexpr bool check_nested_calls(T value) {
    const auto line = __LINE__;
    const auto a = capture();
    const Capture b;
    const CaptureTemplate<T> c(value);
    const auto d = capture_template(value);
    return a.line() == line + 1 && b.location.line() == line + 2 && c.location.line() == line + 3 && d.line() == line + 4 && a.column() &&
           b.location.column() && c.location.column() && d.column() && loia::StrView(d.function_name()) == "check_nested_calls" &&
           loia::StrView(a.file_name()) == __FILE__;
}

static_assert(check_nested_calls(1));

TEST("source_location/default_arguments_and_std_conversion") {
    CHECK(check_nested_calls(1.0));
    const auto line = __LINE__;
    const auto first = capture();
    const auto second = capture();
    CHECK(first.line() == line + 1);
    CHECK(second.line() == line + 2);
    CHECK(first.column() > 0);
    CHECK(first != second);
    constexpr auto std_loc = std::source_location::current();
    constexpr SourceLocation converted = std_loc;
    static_assert(converted.line() == std_loc.line() && converted.column() == std_loc.column());
    CHECK(loia::StrView(converted.file_name()) == std_loc.file_name());
    CHECK(loia::StrView(converted.function_name()) == std_loc.function_name());
}

TEST("source_location/format") {
    CHECK(loia::format("{}", SourceLocation{}) == "<unknown>");
    CHECK(loia::format("{}", SourceLocation(Compatible{})) == "compatible.cpp:22");
    CHECK(loia::format("{}", SourceLocation("file.cpp", "fn", 12, 7)) == "file.cpp:12:7");
}

} // namespace
