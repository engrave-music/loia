// No system module, test framework or standard headers.
import loia.core;
import loia.scan;

namespace {
using namespace loia;
using detail::is_valid_scan_string;
static_assert(is_valid_scan_string<>("{{}}"));
static_assert(is_valid_scan_string<i32, f64>("x={:d}, y={:f}"));
static_assert(!is_valid_scan_string<int>("{{}}"));
static_assert(!is_valid_scan_string<int>("{} {}"));
static_assert(!is_valid_scan_string<int>("{} }"));
static_assert(!is_valid_scan_string<int>("{"));
static_assert(!is_valid_scan_string<int>("{:}"));
static_assert(!is_valid_scan_string<int>("{0}"));
static_assert(!is_valid_scan_string<int, int>("{}{}"));
static_assert(!is_valid_scan_string<double>("{:x}"));
static_assert(!is_valid_scan_string<StrView>("{:d}"));
static_assert(!Scannable<int &> && !Scannable<const int> && !Scannable<void *>);

void values() {
    check(scan("{}", "{{}}").is_ok());
    check(scan("", "").is_ok());
    auto point = scan<int, double>("x=-42,\t  y=3.25e1", "x={}, y={}");
    check(point && get<0>(*point) == -42 && get<1>(*point) == 32.5);
    constexpr ScanString<u8, u32, i32, i32> numbers("{:x},{:b},{:o},{:d}");
    auto parsed = scan<u8, u32, i32, i32>("ff,101,17,-4", numbers);
    check(parsed && get<0>(*parsed) == 255 && get<1>(*parsed) == 5 && get<2>(*parsed) == 15 && get<3>(*parsed) == -4);
    StrView input = "{name: true} !";
    auto record = scan<StrView, bool, char>(input, "{{{:s}: {}}} {:c}");
    check(record && get<0>(*record) == "name" && get<0>(*record).data() == input.data() + 1);
    check(get<1>(*record) && get<2>(*record) == '!');
    auto multi = scan<StrView, int>("a-b->7", "{}->{}");
    check(multi && get<0>(*multi) == "a-b" && get<1>(*multi) == 7);
    auto prefix = scan_prefix<int, f32>("7, 2.5;tail", "{}, {}");
    check(prefix && get<0>(prefix->value) == 7 && get<1>(prefix->value) == 2.5f && prefix->rest == ";tail");
    auto ch = scan<char>(StrView("\0", 1), "{}");
    check(ch && get<0>(*ch) == 0);
}

void errors() {
    auto overflow = scan<int, u8>("1,256", "{},{}");
    check(!overflow && overflow.error().code == ScanErrorCode::Overflow);
    check(overflow.error().field == 1 && overflow.error().offset == 2);
    check(scan<f64>("1e-500", "{}").error().code == ScanErrorCode::Underflow);
    check(scan<u32>("-1", "{}").error().code == ScanErrorCode::InvalidValue);
    check(scan<bool>("1", "{}").error().code == ScanErrorCode::InvalidValue);
    check(scan<StrView>("", "{}").error().code == ScanErrorCode::MissingField);
    auto bad = scan<int, int>("12;34", "{},{}");
    check(!bad && bad.error().code == ScanErrorCode::LiteralMismatch && bad.error().offset == 2);
    auto extra = scan<int>("123x", "{}");
    check(!extra && extra.error().code == ScanErrorCode::TrailingInput && extra.error().offset == 3);
    auto missing = scan<int, int>("12,", "{},{}");
    check(!missing && missing.error().code == ScanErrorCode::MissingField && missing.error().field == 1);
}
} // namespace

int main() {
    values();
    errors();
}
