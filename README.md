# loia

Zero-std, pure C++23 module foundational vocabulary library for `engrave-music`.

See [docs/contracts.md](docs/contracts.md) for value, comparison, hashing, relocation, and incomplete-type contracts, and [CHANGELOG.md](CHANGELOG.md) for release history.

## Design Principles

- **Zero C++ standard library includes in core `loia`**: None of the core module interfaces under `modules/` **or** implementation files under `src/` include any C++ standard library header (enforced by `-nostdinc -nostdinc++` on every non-STL `.cppm` and strict tests, and `-nostdinc++` on `src/`). Primitive types and type traits use Clang compiler builtins directly, in-place construction uses a tagged placement `operator new` (`export extern "C++"`) that never displaces global `::operator new(size_t, void*)`, and `src/` includes only minimal platform C/OS/SIMD headers in Global Module Fragments (`module;`). Four opt-in STL bridge modules — `loia.compare`, `loia.coroutine`, `loia.initializer_list`, and `loia.new_ops` — are provided outside umbrella `loia` for compiler-magic C++23 `= default` `<=>`, coroutines, braced-init overloads, destroying delete, and global placement `new`.
- **Pure C++23 modules + zero-include macro companions**: Every API is exposed as composable named C++23 modules (`import loia;` or granular `import loia.<component>;`) built via `//bazel:cc_modules.bzl` (`cc_module_library` / `cc_module_test`). The only headers shipped are three zero-include, pure-`#define` companion headers under `include/loia/macros/{assert,try,test}.h` backed by exported `loia::macro_rt` / `loia::test::macro_rt` entry points.
- **Non-throwing, unwind-safe, nothrow-move & nothrow-comparison contract**: `loia` itself never throws exceptions (all failures use `Expected`/`Optional`/`IoResult`/`try_*`, and OOM is fatal via `oom_abort`), compiles cleanly with or without `-fno-exceptions`, and remains unwind-safe for consumer code with throwing constructors, copies, conversions, unary predicates, visitors, or callbacks. Sum types and containers forbid throwing destructors and throwing move operations at compile time (`NothrowMoveOrImmovable`, `NothrowRelocatable`), eliminating `valueless_by_exception` states and move-rollback complexity, and require `noexcept` on all binary comparisons, comparators, hashers, and key-equality predicates (`NothrowEqComparable`, `NothrowLtComparable`, `NothrowBinaryPredicate`, `NothrowHasher`). See [docs/contracts.md](docs/contracts.md).
- **Zero-header stdlib interop**: `loia::StrView`, `loia::Span`, `loia::FnRef`, and `loia.reflect` interoperate seamlessly with `std::string`, `std::string_view`, `std::vector`, `std::array`, `std::optional`, `std::variant`, and `std::reference_wrapper` via structural concepts without pulling in standard headers.
- **Triviality & niche optimization**: `loia::Optional<T>`, `loia::Optional<T &>`, `loia::Optional<void>`, `loia::Expected<T, E>`, `loia::Expected<T &, E>`, `loia::Variant<Ts...>`, `loia::ErrorSet<Es...>`, `loia::Pair<A, B>`, `loia::Array<T, N>`, `loia::Span<T>`, `loia::StrView`, and `loia::FnRef<Sig>` preserve trivial copy/move/destruction via C++20 constrained special members, with zero-overhead niches for `Optional<Box<T>>` (8 B), `Optional<Arc<T>>` (8 B), `Optional<FnRef<Sig>>` (16 B), `Optional<T &>` (8 B), `Optional<OffsetAlloc>` (8 B), `Optional<Empty>` / `Optional<void>` (1 B), `Expected<T, Never>` (`sizeof(T)`), `Expected<T &, Empty|void|Never>` (8 B), `Expected<Empty|void, Empty|void>` (1 B), `Variant<T, Never>` (`sizeof(T)`), `Variant<T &, Empty|void>` (8 B), and all-empty `Variant` / `ErrorSet` (1 B).
- **Centralized swappable allocator**: All owning types route heap allocations through `loia.alloc` (`export extern "C++"` `alloc_bytes`/`realloc_bytes`/`free_bytes` and a no-argument `oom_abort` provider hook), backed by a Bazel `label_flag` (`//:allocator`, defaulting to `//:system_alloc`) so switching to `mimalloc` or a custom allocator requires a single flag. Infallible operations abort on OOM; fallible `try_*` APIs return `bool`/`nullptr`/`Optional` without throwing.
- **Trivial relocatability**: `loia::TriviallyRelocatable<T>` / `loia::is_trivially_relocatable_v<T>` combines explicit trait specialization, inheritance-safe intrusive opt-in (`using trivially_relocatable_self = MyType;`), trivially copyable detection, container propagation, and zero-bloat Clang structured-binding-pack inspection for plain aggregates — enabling `realloc`/`memmove` fast paths in `Vec` and `SmallVec`.

## Modules (current checkout)

| Module (Bazel Target) | Contents |
| --- | --- |
| `loia.core` (`//:core`) | Partitions `:lang` (`types`, `traits` incl. `RawLayout<T>`, `IsTriviallyRelocatable<T>`, and `has_unique_object_representations[_v]`, `utility`, `bit_cast`, `SourceLocation`, `bench`, `macro_rt::assert_fail`), `:num` (`limits`, `bit`, `ascii`, `math`, `atomic`, `time`), `:vocab` (`optional`, `checked_{add,sub,mul}`, `span`, `array`, `str_view`, `bitset`, `panic`, `abort`, `check`), `:sum` (`tuple`, `variant`, `expected`, `error_set`, `macro_rt::try_*`), `:fn` (`fn`, `effect`, `diag`). Exposes `include/loia/macros/{assert,try}.h`. |
| `loia.alloc` (`//:alloc`) | Centralized sized+aligned allocator seam (`default_align`, `export extern "C++"` `alloc_bytes`/`realloc_bytes`/`free_bytes`, location-aware `oom_abort`, overflow-checked `{alloc,realloc,free}_array`), paired with `label_flag("//:allocator")` (default `//:system_alloc`). |
| `loia.mem` (`//:mem`) | Re-exports `loia.alloc`; provides `Box<T>` / `Optional<Box<T>>`, `Arc<T>` / `Weak<T>` / `Optional<Arc<T>>`, `Arena` / `ArenaScope`, `OffsetAllocator` / `Optional<OffsetAlloc>`, `Dyn<Trait>` / `DynRef` / `Box<Dyn<Trait>>`, and `UniqueFn<Sig>`. |
| `loia.text` (`//:text`) | 24-byte SSO `String`, RFC 3629 `utf8`, zero-STL `charconv` (Eisel-Lemire + exact decimal + Zmij shortest floats), and `consteval`-checked `fmt` (`StrBuf`, `FormatString`, `format`, `format_to`, `Formatter<T>`). |
| `loia.algo.seq` (`//:algo_seq`) | `Less`, `min`/`max`/`minmax`/`clamp`, `gcd`/`lcm`, and sequence algorithms (`find*`, `contains`, `any_of`/`all_of`/`none_of`, `count*`, `lower_bound`/`upper_bound`, `equal`, `copy`, `fill`, `reverse`, `rotate`, `lexicographical_compare`, `insertion_sort`, `sort`, `stable_sort`, `unique`, `min_element`/`max_element`/`minmax_element`, `remove*`, `accumulate`, `merge`, `set_difference`). Depends on `loia.core` and `loia.alloc` (`stable_sort` can allocate temporary storage when the caller supplies no buffer). |
| `loia.random` (`//:random`) | `SplitMix64`, `Xoshiro256`, and `os_random_bytes`. Depends on `loia.core` and privately `//:win32_internal`. |
| `loia.containers` (`//:containers`) | Re-exports `loia.containers.seq` (`//:containers_seq`: `Vec`, `SmallVec`, `InplaceVec`, `Ring`, `AlignedArray`/`AlignedVec`, also re-exports `loia.algo.seq` and `loia.random` to preserve existing imports), `loia.containers.tree` (`//:containers_tree`: `FlatSet`/`FlatMap`, `BTree*`), and `loia.containers.hash` (`//:containers_hash`: `Hash`, `HashMap`/`HashSet`, `SegmentedHashMap`/`SegmentedHashSet`). |
| `loia.json_meta` (`//:json_meta`) | Lightweight JSON customization & metadata module (`JsonMeta<T>`, `JsonEnum<E>`, `JsonCodec<T>`, `JsonRaw`, `JsonNullable<T>`, `JsonKvMap<V>`, `JsonCase`, `JsonNullPolicy`, `JsonKindMask`, `json_fields`/`json_field`, and field modifiers) without pulling in `loia.json` or `loia.reflect`. |
| `loia.json` (`//:json`) | Re-exports `loia.json_meta`; provides strict RFC 8259 streaming `JsonReader`/`JsonWriter`, 32-byte `Json` DOM, `JsonRef`, `JsonArray`, `JsonObject`, `parse_json`, `dump_json`, `format_json_error`, and `json_equal`. |
| `loia.xml` (`//:xml`) | Opt-in zero-STL port of `pugixml 1.15` core DOM, in-situ parser, encoding transcoding (UTF-8/16/32/Latin-1), and serializer (`XmlDocument`, `XmlNode`, `XmlAttribute`, `XmlText`, `XmlWriter`, `XmlError`, `parse_xml`, `parse_xml_in_place`, `dump_xml`, `format_xml_error`). Routes all allocations through `loia.alloc`. |
| `loia.scan` (`//:scan`) | `consteval`-checked pattern scanning (`Scannable`, `ScanString`, `ScanError` / `ScanErrorCode`, `scan`, `scan_prefix`) for integers, floats, `bool`, `char`, and borrowed `StrView`. Depends on `loia.core` and `loia.text`. |
| `loia.io` (`//:io`) | Re-exports `loia.scan` (`//:scan`) and `loia.sys.io_error` (`//:sys_io_error`); provides `InputError` / `InputResult`, the `Reader` concept, `MemoryReader`, move-only `BufferedReader<R, Fixed>`, and `buffered` / `buffered_ref` helpers (`fill_buf`/`consume`, `read`, `read_until`, `next_line`, `next_token`, `next<T>()`, `scan<Ts...>()`). |
| `loia.sys` (`//:sys`) | Re-exports `loia.io` (and transitively `loia.scan` and `loia.sys.io_error`), and provides `process` (`loia::process::exit`), `path`, `io` (`Stdin`, `StdinReader`, `stdin_reader()`, `FileReader`, raw `read_stdin`/`read_stdin_all`, `write_stdout`/`write_stderr`, `print`/`println`/`eprint`/`eprintln`), `env`, `fs` (incl. `read_file_string`, `read_file_bytes`, `write_file_*`), `sync` (`Mutex`, `StopSource`/`StopToken`, `CondVar`, `OnceFlag`), and `thread` (`Thread`, `ThreadId`, `this_thread`). |
| `loia` (`//:loia`) | Umbrella module re-exporting `loia.{core,mem,text,containers,json,sys}` (which transitively exposes `loia.algo.seq`, `loia.random`, `loia.scan`, and `loia.io`, `-nostdinc -nostdinc++` clean) and exposing `include/loia/macros/{assert,try}.h`. Does **not** re-export `loia.xml`, `loia.reflect`, `loia.test`, or STL bridges. |
| `loia.reflect` (`//:reflect`) | Opt-in zero-macro compile-time aggregate reflection (`loia::reflect::*`) and table-driven JSON reflection codec (`from_json`, `from_json_dom`, `to_json`, `to_json_dom`). Struct descriptors instantiate separate callbacks for encoding, text decoding, and DOM decoding. |
| `loia.test` (`//:test`, `//:test_main`) | Opt-in zero-STL, `-fno-exceptions`-native C++23 unit test framework (`loia::test::*`, `loia::test::macro_rt::*`) with companion `include/loia/macros/test.h`. |
| `loia.compare` (`//:compare`) | Opt-in C++23 three-way comparison bridge (`PartialOrdering`, `WeakOrdering`, `StrongOrdering`) wrapping `libc++`'s `<__compare/ordering.h>` (fallback `<compare>`). |
| `loia.coroutine` (`//:coroutine`) | Opt-in standard coroutine types and operators, `CoroutineHandle<Promise = void>`, `CoroutineTraits<R, Args...>`, `NoopCoroutineHandle`, `NoopCoroutinePromise`, `SuspendAlways`, `SuspendNever`, and `noop_coroutine`. |
| `loia.initializer_list` (`//:initializer_list`) | Opt-in thin bridge re-exporting `<initializer_list>` (`loia::InitList<T>`). |
| `loia.new_ops` (`//:new_ops`) | Opt-in bridge re-exporting `std::destroying_delete_t` / `loia::DestroyingDeleteT` and global placement `::operator new` / `::operator delete`. |

For a kernel that uses `Span`, `lower_bound`, and `SplitMix64`, declare Bazel dependencies on `@loia//:core`, `@loia//:algo_seq`, and `@loia//:random`. Import `loia.core` explicitly for types such as `Span` and `u64`.

```cpp
import loia.core;
import loia.algo.seq;
import loia.random;
```

Existing `loia.containers.seq`, `loia.containers`, and `loia` imports continue to expose both capabilities.

### Companion Macro Headers (`include/loia/macros/`)

| Header | Contents |
| --- | --- |
| `<loia/macros/assert.h>` | Pure-`#define` `LOIA_ASSERT` / `LOIA_DEBUG_ASSERT` backed by `::loia::macro_rt::assert_fail_at`. The original three-argument `assert_fail` remains available. |
| `<loia/macros/try.h>` | Pure-`#define` `LOIA_TRY`, `LOIA_TRY_VOID`, `LOIA_TRY_ASSIGN`, `LOIA_TRY_LET`, `LOIA_TRY_BORROW`, `LOIA_CONSTEVAL_FAIL`, `LOIA_COLD_ERROR`, `LOIA_PRESERVE_MOST` backed by `::loia::macro_rt`. |
| `<loia/macros/test.h>` | Pure-`#define` `TEST`, `CHECK`, `REQUIRE`, `CHECK_NEAR`, `CHECK_OK`, `REQUIRE_UNWRAP`, `SUBCASE`, `INFO`, `CAPTURE`, `CHECK_DEATH` backed by `::loia::test::macro_rt`. |

## Durations and civil time

Read monotonic timestamps with `SteadyClock::now()` (and `TimePoint::elapsed()` for elapsed spans) or wall-clock timestamps with `SystemClock::now()`. Use `Duration::ns(n)`, `us(n)`, `ms(n)`, `s(n)`, or `from_seconds_f64(seconds)` to specify units. Replace direct `Duration(n)` construction with `Duration::ns(n)`.

`civil_from_unix_seconds(seconds, offset_minutes)` and `SystemTime::to_civil(offset_minutes)` return a proleptic Gregorian `CivilDateTime`. Both default to UTC and accept a fixed offset east of UTC in minutes, without time zone or daylight saving rules. The resulting year must fit in `i32`. Formatting shows whole seconds and leaves the nanosecond field available separately.

```cpp
import loia;

constexpr auto t = loia::SystemTime::from_unix_epoch(loia::Duration::ns(-1));
static_assert(t.to_civil().nanosecond == 999'999'999);
auto local_time = loia::format("{}", t.to_civil(480)); // 1970-01-01 07:59:59
```

## Caller locations and diagnostics

`loia::SourceLocation::current()` captures file, function, line, and column using compiler builtins. Use it as a default argument to capture a caller. The names are borrowed and must remain valid for the lifetime of the location. A `std::source_location` or a type with compatible accessors converts directly. `loia::format("{}", loc)` prints `file:line:column`, omits a zero column, and prints `<unknown>` for an invalid location.

`loia::check(condition, message)` stays active in release builds and calls `panic` on failure. `loia::panic(message)` preserves `loia panic: <message>` on the first line and appends the caller when available. `loia::abort()` accepts an optional message. All three accept an explicit trailing location. Fatal diagnostics, including `LOIA_ASSERT` and `oom_abort()`, write to stderr without allocating. Custom allocator providers keep their existing no-argument termination hook.

## Test helpers

```cpp
import loia.test;

void check_total(int actual, loia::SourceLocation loc = loia::SourceLocation::current()) {
    const auto caller = loia::test::call_site(loc);
    if (!loia::test::expect(actual >= 0, "negative total")) return;
    loia::test::expect_eq(actual, 42, "unexpected total");
}
```

`expect` and `expect_eq` return a boolean. Failed comparisons show both operands. Nested guards print the assertion location followed by `called from` lines, starting at the nearest caller. Passing checks allocate no diagnostic storage. Use `return loia::test::fail("reason")` or `return loia::test::skip("reason")` in a void test to record the outcome and leave the function. The `FAIL` and `SKIP` macros still return automatically.

## Reflection and coroutines

`loia.reflect` discovers field names and offsets without constructing an aggregate. Initializers may allocate, including non-empty vectors and long strings. `to_json(value, {.skip_defaults = true})` compares fields against a live default object and omits matching optionals and defaultable fields (`json_default` or `JsonMissingPolicy::Keep`). Required keys and fields without a usable comparison are retained. A cleared optional with an engaged initializer is written as `null` when the field accepts null. The option defaults to `false`.

For coroutine support add `@loia//:coroutine` and `import loia.coroutine;` explicitly. The bridge uses libc++'s coroutine headers when available and falls back to `<coroutine>`. Handles can cross translation units that include the standard header directly. The umbrella module keeps its zero-STL build.

## Checked arithmetic, bits, traits, and benchmarks

The checked arithmetic helpers, representation trait, benchmark barriers, bounded SplitMix64 sampling, default SplitMix64 constructor, process exit helper, and `loia.algo.seq` / `loia.random` module split are new since 0.23.0.

`loia.core` provides `loia::has_unique_object_representations<T>` and `loia::has_unique_object_representations_v<T>` alongside bit operations (`loia::bit_cast`, `popcount`, `countl_zero`, `countr_zero`, `countl_one`, `countr_one`, `bit_width`, `has_single_bit`, `bit_ceil`, `bit_floor`, `rotl`, `rotr`, and `byteswap`).

`loia::checked_add(a, b)`, `loia::checked_sub(a, b)`, and `loia::checked_mul(a, b)` return `loia::Optional<T>` for same-type integers (excluding `bool`) and yield `nullopt` on overflow. Specify an explicit destination type such as `loia::checked_mul<loia::i16>(a, b)` to check whether the exact mathematical result fits in that destination without narrowing either input.

`loia::bench::do_not_optimize(T &)` and `loia::bench::clobber_memory()` in `loia.core` provide compiler barriers for microbenchmarks. `do_not_optimize` makes the compiler treat a mutable lvalue as read and potentially modified. The computation producing the value can still be constant-folded. `clobber_memory` tells the compiler that externally accessible memory may have changed. Neither operation synchronizes threads.

## Random numbers, comparators, and system helpers

In `loia.random`, `loia::SplitMix64{}` default-constructs with a zero seed. `SplitMix64::uniform_u64(bound)` uses the same multiply-high rejection sampling as `Xoshiro256::uniform_u64(bound)` to draw uniformly from `[0, bound)`. Both require `bound > 0`, and a bound of `1` returns `0` without consuming a draw. Replays that previously used modulo reduction (`next_u64() % bound`) may produce different sequences.

Sorting and sequence algorithms in `loia.algo.seq` (`//:algo_seq`, e.g. `loia::sort`, `stable_sort`, `lower_bound`, `upper_bound`) and ordered or hash containers (`Flat*`, `BTree*`, `Hash*`) require `noexcept` comparators, hashers, and equality predicates, for example `[](const T &a, const T &b) noexcept { return a.key < b.key; }`. See [docs/contracts.md](docs/contracts.md) for the full contract and diagnostics cookbook.

`loia::process::exit(i32)` in `loia.sys` exits with normal C `exit` semantics, running registered `atexit` handlers and flushing stdio streams without destroying automatic objects on the stack. For whole-file I/O, `loia.sys` provides `loia::fs::read_file_string(path, max_bytes)` alongside `read_file_bytes`, `write_file_string`, `write_file_bytes`, and `write_file_atomic`.

## InplaceVec

`loia::InplaceVec<T, N, SizeT>` in `loia.containers.seq` (re-exported by `loia.containers` and `loia`) is an inline fixed-capacity vector with no pointer or heap overhead. Unused elements are not default-constructed, and `N = 0` is supported. `SizeT` defaults to the smallest of `u8`, `u16`, `u32`, or `usize` able to hold `N`. An explicit `SizeT` must be an unqualified unsigned integer type excluding `bool` that can hold `N`, while `size()` always returns `usize`.

Elements must satisfy `NothrowRelocatable<T>`. Move-only elements are supported. The default `InplaceVecCopy::Auto` selects trivial copying when `T` is trivially copyable and `N * sizeof(T) <= 64`. Otherwise, copies and moves process only live elements. Use `loia::TrivialInplaceVec<Action, 512>` when a snapshot must remain trivially copyable regardless of capacity. See the [assignment and constexpr guarantees](docs/contracts.md#inplacevec-contract).

`try_emplace_back` and `try_push_back` return `T *` on success or `nullptr` when full without consuming arguments, and throwing element construction can propagate. `emplace_back` returns `T &`, `push_back` returns `void`, and both panic when full. Other operations include `swap_remove` (which replaces the removed slot with the last element and changes order), `pop_back`, `clear`, `as_span`, `get`, and iterators.

Use `InplaceVec<T, N, SizeT>` when the maximum element count is fixed and you want compact inline storage without heap fallback or pointer metadata. Use `SmallVec<T, N>` (`N > 0`) when the vector may grow past `N` by spilling to `loia.alloc`.

```cpp
import loia.containers.seq;

int main() {
    loia::InplaceVec<int, 3> buf;
    buf.push_back(10);
    buf.emplace_back(20);
    if (!buf.try_push_back(30)) return 1;
    buf.swap_remove(0); // Moves 30 into the first slot.
    auto view = buf.as_span();
    return view.size() == 2 && view[0] == 30 && view[1] == 20 ? 0 : 1;
}
```

## Streaming I/O

Use `loia::io::stdin_reader()` from `loia.sys` for token, line, or typed input. The reader keeps 8 KiB inline and grows for long records. Pass a nonempty `Span<u8>` to `stdin_reader(storage)` for a fixed buffer. The reader returns `FileTooLarge` if a record exceeds that storage. For raw bytes, use `read_stdin(buffer)` or `read_stdin_all(max_bytes)`.

For files, use `io::buffered(loia::move(file))` to transfer ownership or `io::buffered_ref(file)` to borrow. Use `io::buffered(io::MemoryReader(bytes))` for a borrowed byte span.

`reader.next<T>()` reads one token. `reader.scan<Ts...>(fmt)` reads one line into a tuple. Both distinguish clean EOF from an I/O failure or a parse error.

The reader can read ahead, so keep one reader per stream. Use each returned view before the next read, move, or destruction of the reader. See [streaming I/O contracts](docs/contracts.md#streaming-io-contract) for delimiter rules, EOF, typed recovery, and overflow handling.

This zero-STL program reads signed integers token-by-token until EOF, distinguishing I/O failures from bad tokens.

```cpp
import loia.core;
import loia.text;
import loia.sys;

int main() {
    auto in = loia::io::stdin_reader();
    for (;;) {
        auto n = in.next<loia::i64>();
        if (!n) {
            if (const auto *io_err = n.error().get_if<loia::IoError>()) {
                loia::eprintln("read error: {}", loia::io_error_code_name(io_err->code));
                return 1;
            }
            const auto &scan_err = n.error().get<loia::ScanError>();
            loia::eprintln("skipping bad token at byte {}", scan_err.offset);
            continue; // Bad token is already consumed; resume at the next token.
        }
        if (!*n) break; // EOF
        loia::println("{}", **n);
    }
    return 0;
}
```

## Scanning

`loia.scan` (`//:scan`) checks patterns at compile time. Use `loia::scan<Ts...>(input, fmt)` for a full match or `loia::scan_prefix<Ts...>(input, fmt)` to keep the remaining suffix in `result->rest`. Access tuple fields with `loia::get<I>`. The module is also available through `loia.io`, `loia.sys`, and `loia`.

Supported `Scannable` types are integers, `f32`/`f64`, `bool`, `char`, and borrowed `StrView`. See [scanning contracts](docs/contracts.md#scanning-contract) for compile-time pattern validation, numeric formats, ASCII whitespace rules, error codes, and recovery behavior.

```cpp
import loia.core;
import loia.scan;

int main() {
    auto entry = loia::scan<loia::StrView, loia::u32, bool>("flag=ff enabled=true", "{}={:x} enabled={}");
    if (!entry) return 1;
    loia::StrView name = loia::get<0>(*entry); // Borrows directly from input
    loia::u32 mask = loia::get<1>(*entry);     // 255
    bool enabled = loia::get<2>(*entry);       // true

    auto head = loia::scan_prefix<loia::f64, char>("3.5,rest", "{},{}");
    if (!head) return 1;
    // loia::get<0>(head->value) == 3.5, loia::get<1>(head->value) == 'r', head->rest == "est"
    return name == "flag" && mask == 255 && enabled && head->rest == "est" ? 0 : 1;
}
```

This example reads a key and an integer from each line and skips malformed records.

```cpp
import loia.core;
import loia.text;
import loia.sys;

int main() {
    auto in = loia::io::stdin_reader();
    for (;;) {
        auto row = in.scan<loia::StrView, loia::i64>("{}: {}");
        if (!row) {
            if (const auto *io_err = row.error().get_if<loia::IoError>()) {
                loia::eprintln("read error: {}", loia::io_error_code_name(io_err->code));
                return 1;
            }
            const auto &scan_err = row.error().get<loia::ScanError>();
            loia::eprintln("skipping bad line (field {}, byte {})", scan_err.field, scan_err.offset);
            continue; // Bad line is already consumed; resume at the next line.
        }
        if (!*row) break; // EOF
        loia::StrView key = loia::get<0>(**row); // Borrowed until next reader call
        loia::i64 value = loia::get<1>(**row);
        loia::println("{} = {}", key, value);
    }
    return 0;
}
```

## Building and Testing

Requires Bazel 9 (`9.3.2`, e.g. via `bazelisk`). The C++23 toolchain (`xclang` 23.1.7.1, Itanium ABI on both `x86_64-w64-mingw32` and `x86_64-unknown-linux-gnu`) is fetched hermetically by Bazel.

```sh
# Build all modules and tests
bazel build --config=release //...

# Run the test suite
bazel test --config=release //...
bazel test --config=release --config=noexcept //...

# Sanitizers (TSan is Linux-only)
bazel test --config=asan //...
bazel test --config=tsan //...

# Custom allocator swap test
bazel test --config=release --@loia//:allocator=//:custom_alloc_provider //:custom_allocator_test
```

Local cache or registry overrides can be placed in a gitignored `user.bazelrc` (auto-imported by `.bazelrc`).

## IDE / `clice` IntelliSense (`compile_commands.json`)

This repository ships [clice.toml](clice.toml) configured for a root `compile_commands.json`. Generate or refresh it with:

```sh
python scripts/compdb.py
```

The script queries Bazel (`aquery`), expands `xclang` `.cfg` files to absolute paths, and strips Bazel-only BMI/modmap flags so `clice` indexes all `.cppm` module interfaces and `.cpp` sources cleanly.

Common options:

```sh
# Use another Bazel config (repeatable, default: release)
python scripts/compdb.py --config=asan

# Specify an explicit bazelisk/bazel binary (or set $BAZEL)
python scripts/compdb.py --bazel /path/to/bazelisk

# Index a subset of targets
python scripts/compdb.py //:loia //:loia_test
```

## `cc_modules.bzl` Rules

- `src_imports = {"a.cpp": ["M", "N:part"], "b.cpp": []}` gives each C++ source in `srcs` only the BMIs of the import closure of the modules it lists, resolved across `deps` (including stock `cc_library`/`alias`/`label_flag` wrappers), `implementation_deps`, and the target's own primary module, partitions, and internal partitions. Keys are package-relative source paths; a `module M;` unit lists `M`; `[]` means no module inputs. Once `src_imports` is set, every C++ source needs an entry, and unknown keys or modules fail analysis. Without it, every source sees all of those modules. Sources with the same closure share one `.modmap.rsp`.
- `internal_partitions = {"x.cppm": "M:part"}` builds non-exported implementation partitions (`module M:part;`) inside one target. They inherit `impl_copts` and can include C headers in their global module fragments while public interfaces keep `-nostdinc -nostdinc++`. Set `internal_partition_copts` to replace the inherited flags, including `[]` to clear them. These partitions are visible to later internal partitions and to `srcs`, and never appear in `CcModuleInfo`. Partition-scoped implementation units (`module M:unit_impl;` `.cpp` files in `srcs`) compile without implicitly importing primary `M`. If a non-exported partition belongs to a different target, use a separate `cc_module_library` consumed through `implementation_deps` (see `tests/modules_rule:impldep`).

## License

[MIT](LICENSE) — see [THIRD_PARTY.md](THIRD_PARTY.md) for third-party attributions.
