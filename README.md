# loia

Zero-std, pure C++23 module foundational vocabulary library for `engrave-music`.

See [docs/contracts.md](docs/contracts.md) for the full value, comparison, hashing, relocation, and incomplete-type contracts.

## Design Principles

- **Zero C++ standard library includes in core `loia`**: None of the core module interfaces under `modules/` **or** implementation files under `src/` include any C++ standard library header (enforced by `-nostdinc -nostdinc++` on every non-STL `.cppm` and strict tests, and `-nostdinc++` on `src/`). Primitive types and type traits use Clang compiler builtins directly, in-place construction uses a tagged placement `operator new` (`export extern "C++"`) that never displaces global `::operator new(size_t, void*)`, and `src/` includes only minimal platform C/OS/SIMD headers in Global Module Fragments (`module;`). Three opt-in STL bridge modules — `loia.compare`, `loia.initializer_list`, and `loia.new_ops` — are provided outside umbrella `loia` for compiler-magic C++23 `= default` `<=>`, braced-init overloads, destroying delete, and global placement `new`.
- **Pure C++23 modules + zero-include macro companions**: Every API is exposed as composable named C++23 modules (`import loia;` or granular `import loia.<component>;`) built via `//bazel:cc_modules.bzl` (`cc_module_library` / `cc_module_test`). The only headers shipped are three zero-include, pure-`#define` companion headers under `include/loia/macros/{assert,try,test}.h` backed by exported `loia::macro_rt` / `loia::test::macro_rt` entry points.
- **Non-throwing, unwind-safe, nothrow-move & nothrow-comparison contract**: `loia` itself never throws exceptions (all failures use `Expected`/`Optional`/`IoResult`/`try_*`, and OOM is fatal via `oom_abort`), compiles cleanly with or without `-fno-exceptions`, and remains unwind-safe for consumer code with throwing constructors, copies, conversions, unary predicates, visitors, or callbacks. Sum types and containers forbid throwing destructors and throwing move operations at compile time (`NothrowMoveOrImmovable`, `NothrowRelocatable`), eliminating `valueless_by_exception` states and move-rollback complexity, and require `noexcept` on all binary comparisons, comparators, hashers, and key-equality predicates (`NothrowEqComparable`, `NothrowLtComparable`, `NothrowBinaryPredicate`, `NothrowHasher`). See [docs/contracts.md](docs/contracts.md).
- **Zero-header stdlib interop**: `loia::StrView`, `loia::Span`, `loia::FnRef`, and `loia.reflect` interoperate seamlessly with `std::string`, `std::string_view`, `std::vector`, `std::array`, `std::optional`, `std::variant`, and `std::reference_wrapper` via structural concepts without pulling in standard headers.
- **Triviality & niche optimization**: `loia::Optional<T>`, `loia::Optional<T &>`, `loia::Optional<void>`, `loia::Expected<T, E>`, `loia::Expected<T &, E>`, `loia::Variant<Ts...>`, `loia::ErrorSet<Es...>`, `loia::Pair<A, B>`, `loia::Array<T, N>`, `loia::Span<T>`, `loia::StrView`, and `loia::FnRef<Sig>` preserve trivial copy/move/destruction via C++20 constrained special members, with zero-overhead niches for `Optional<Box<T>>` (8 B), `Optional<Arc<T>>` (8 B), `Optional<FnRef<Sig>>` (16 B), `Optional<T &>` (8 B), `Optional<OffsetAlloc>` (8 B), `Optional<Empty>` / `Optional<void>` (1 B), `Expected<T, Never>` (`sizeof(T)`), `Expected<T &, Empty|void|Never>` (8 B), `Expected<Empty|void, Empty|void>` (1 B), `Variant<T, Never>` (`sizeof(T)`), `Variant<T &, Empty|void>` (8 B), and all-empty `Variant` / `ErrorSet` (1 B).
- **Centralized swappable allocator**: All owning types route heap allocations through `loia.alloc` (`export extern "C++"` `alloc_bytes`/`realloc_bytes`/`free_bytes`/`oom_abort` with `(size, align)`), backed by a Bazel `label_flag` (`//:allocator`, defaulting to `//:system_alloc`) so switching to `mimalloc` or a custom allocator requires a single flag. Infallible operations abort on OOM; fallible `try_*` APIs return `bool`/`nullptr`/`Optional` without throwing.
- **Trivial relocatability**: `loia::TriviallyRelocatable<T>` / `loia::is_trivially_relocatable_v<T>` combines explicit trait specialization, inheritance-safe intrusive opt-in (`using trivially_relocatable_self = MyType;`), trivially copyable detection, container propagation, and zero-bloat Clang structured-binding-pack inspection for plain aggregates — enabling `realloc`/`memmove` fast paths in `Vec` and `SmallVec`.

## Modules (`v0.21.0`)

| Module (Bazel Target) | Contents |
| --- | --- |
| `loia.core` (`//:core`) | Partitions `:lang` (`types`, `traits` incl. `RawLayout<T>` & `IsTriviallyRelocatable<T>`, `utility`, `macro_rt::assert_fail`), `:num` (`limits`, `bit`, `ascii`, `math`, `atomic`, `time`), `:vocab` (`optional`, `span`, `array`, `str_view`, `bitset`, `panic`), `:sum` (`tuple`, `variant`, `expected`, `error_set`, `macro_rt::try_*`), `:fn` (`fn`, `effect`, `diag`). Exposes `include/loia/macros/{assert,try}.h`. |
| `loia.alloc` (`//:alloc`) | Centralized sized+aligned allocator seam (`default_align`, `export extern "C++"` `alloc_bytes`/`realloc_bytes`/`free_bytes`/`oom_abort`, overflow-checked `{alloc,realloc,free}_array`), paired with `label_flag("//:allocator")` (default `//:system_alloc`). |
| `loia.mem` (`//:mem`) | Re-exports `loia.alloc`; provides `Box<T>` / `Optional<Box<T>>`, `Arc<T>` / `Weak<T>` / `Optional<Arc<T>>`, `Arena` / `ArenaScope`, `OffsetAllocator` / `Optional<OffsetAlloc>`, `Dyn<Trait>` / `DynRef` / `Box<Dyn<Trait>>`, and `UniqueFn<Sig>`. |
| `loia.text` (`//:text`) | 24-byte SSO `String`, RFC 3629 `utf8`, zero-STL `charconv` (Eisel-Lemire + exact decimal + Zmij shortest floats), and `consteval`-checked `fmt` (`StrBuf`, `FormatString`, `format`, `format_to`, `Formatter<T>`). |
| `loia.containers` (`//:containers`) | Re-exports `loia.containers.seq` (`//:containers_seq`: `Vec`, `SmallVec`, `Ring`, `AlignedArray`/`AlignedVec`, `algo`, `rng`), `loia.containers.tree` (`//:containers_tree`: `FlatSet`/`FlatMap`, `BTree*`), and `loia.containers.hash` (`//:containers_hash`: `Hash`, `HashMap`/`HashSet`, `SegmentedHashMap`/`SegmentedHashSet`). |
| `loia.json_meta` (`//:json_meta`) | Lightweight JSON customization & metadata module (`JsonMeta<T>`, `JsonEnum<E>`, `JsonCodec<T>`, `JsonRaw`, `JsonNullable<T>`, `JsonKvMap<V>`, `JsonCase`, `JsonNullPolicy`, `JsonKindMask`, `json_fields`/`json_field`, and field modifiers) without pulling in `loia.json` or `loia.reflect`. |
| `loia.json` (`//:json`) | Re-exports `loia.json_meta`; provides strict RFC 8259 streaming `JsonReader`/`JsonWriter`, 32-byte `Json` DOM, `JsonRef`, `JsonArray`, `JsonObject`, `parse_json`, `dump_json`, `format_json_error`, and `json_equal`. |
| `loia.xml` (`//:xml`) | Opt-in zero-STL port of `pugixml 1.15` core DOM, in-situ parser, encoding transcoding (UTF-8/16/32/Latin-1), and serializer (`XmlDocument`, `XmlNode`, `XmlAttribute`, `XmlText`, `XmlWriter`, `XmlError`, `parse_xml`, `parse_xml_in_place`, `dump_xml`, `format_xml_error`). Routes all allocations through `loia.alloc`. |
| `loia.sys` (`//:sys`) | Re-exports `loia.sys.io_error` (`//:sys_io_error`: `IoErrorCode`, `IoError`, `IoResult<T>`, `io_error_from_os`); provides `path`, `io` (`write_stdout`/`write_stderr`, `print`/`println`/`eprint`/`eprintln`), `env`, `fs`, `sync` (`Mutex`, `StopSource`/`StopToken`, `CondVar`, `OnceFlag`), and `thread` (`Thread`, `ThreadId`, `this_thread`). |
| `loia` (`//:loia`) | Umbrella module re-exporting `loia.{core,mem,text,containers,json,sys}` (`-nostdinc -nostdinc++` clean) and exposing `include/loia/macros/{assert,try}.h`. Does **not** re-export `loia.xml`, `loia.reflect`, `loia.test`, or STL bridges. |
| `loia.reflect` (`//:reflect`) | Opt-in zero-macro compile-time aggregate reflection (`loia::reflect::*`) and table-driven JSON reflection codec (`from_json`, `from_json_dom`, `to_json`, `to_json_dom`). |
| `loia.test` (`//:test`, `//:test_main`) | Opt-in zero-STL, `-fno-exceptions`-native C++23 unit test framework (`loia::test::*`, `loia::test::macro_rt::*`) with companion `include/loia/macros/test.h`. |
| `loia.compare` (`//:compare`) | Opt-in C++23 three-way comparison bridge (`PartialOrdering`, `WeakOrdering`, `StrongOrdering`) wrapping `libc++`'s `<__compare/ordering.h>` (fallback `<compare>`). |
| `loia.initializer_list` (`//:initializer_list`) | Opt-in thin bridge re-exporting `<initializer_list>` (`loia::InitList<T>`). |
| `loia.new_ops` (`//:new_ops`) | Opt-in bridge re-exporting `std::destroying_delete_t` / `loia::DestroyingDeleteT` and global placement `::operator new` / `::operator delete`. |

### Companion Macro Headers (`include/loia/macros/`)

| Header | Contents |
| --- | --- |
| `<loia/macros/assert.h>` | Pure-`#define` `LOIA_ASSERT` / `LOIA_DEBUG_ASSERT` backed by `::loia::macro_rt::assert_fail`. |
| `<loia/macros/try.h>` | Pure-`#define` `LOIA_TRY`, `LOIA_TRY_VOID`, `LOIA_TRY_ASSIGN`, `LOIA_TRY_LET`, `LOIA_TRY_BORROW`, `LOIA_CONSTEVAL_FAIL`, `LOIA_COLD_ERROR`, `LOIA_PRESERVE_MOST` backed by `::loia::macro_rt`. |
| `<loia/macros/test.h>` | Pure-`#define` `TEST`, `CHECK`, `REQUIRE`, `CHECK_NEAR`, `CHECK_OK`, `REQUIRE_UNWRAP`, `SUBCASE`, `INFO`, `CAPTURE`, `CHECK_DEATH` backed by `::loia::test::macro_rt`. |

## v0.21.0

- **Per-source module inputs (`src_imports`)**: `cc_module_library` / `cc_module_test` accept `src_imports = {"a.cpp": ["M", "N:part"]}` so each C++ source compiles against only the BMI closure of the modules it imports, resolved across `deps`, `implementation_deps`, and the target's own partitions; missing or unknown entries fail analysis. Sources with the same closure share one content-named `.modmap.rsp`, so an import edit in one source leaves its siblings' compile actions unchanged.
- **Removed depprune**: the `//bazel/depprune` wrapper and the `--@loia//bazel:prune_module_inputs` / `--@loia//bazel:prune_header_inputs` flags are gone. Consumers that set these flags must drop them.

## v0.20.0

- **Pure C++23 XML module (`loia.xml` / `@loia//:xml`)**: Opt-in zero-STL port of `pugixml 1.15` core DOM, in-situ parser, encoding transcoding (UTF-8/16/32/Latin-1), and serializer routing all allocations through `loia.alloc` (MIT notice preserved in `THIRD_PARTY.md`; `@pugixml` kept `dev_dependency = True` solely for differential oracle testing).
- **Depfile-driven BMI input pruning (`//bazel/depprune` + `unused_inputs_list`)**: `cc_modules.bzl` prunes unused transitive `.pcm` BMIs per TU by default (`--@loia//bazel:prune_module_inputs`, opt-in textual header pruning via `--@loia//bazel:prune_header_inputs` to preserve `.incbin`/`.include` safety), supports `internal_partitions = {...}` and partition-scoped `.cpp` implementation units (`module M:impl_part;`), and safely retains non-ASCII case variants on Windows.

## v0.19.0

- **Pure C++23 modules**: Retired legacy `include/loia/*.h` and `src/*_internal.h` headers in favor of composable named C++23 modules under `modules/` built via zero-scan `//bazel:cc_modules.bzl` (`cc_module_library` / `cc_module_test`) and zero-include macro headers under `include/loia/macros/{assert,try,test}.h`.
- **ISA-clean interfaces**: All non-STL `.cppm` interfaces compile with `-nostdinc -nostdinc++` and zero per-target `-m*` ISA flags (enabling seamless BMI reuse across `-march=x86-64-v3` and default consumers); `ARCH_COPTS` applies exclusively to `src/*.cpp` implementation units (`impl_copts`).
- **Owner-defined `RawLayout<T>` & `loia.json_meta`**: Eliminated cross-module friend backdoors (`VecLayoutAccess`/`OptionalLayoutAccess`) via `RawLayout<Vec<T>>`/`RawLayout<Optional<T>>`, and split lightweight `loia.json_meta` from `loia.json` and `loia.reflect`.

## v0.11.0

- **Macro-free fat-pointer traits (`<loia/dyn.h>`)**: added `Dyn<Trait>`, `DynTrait`, `DynImpl`, `DynMutable`, 16-byte trivially copyable `DynRef<[const] Trait>` (with supertrait upcasting and 16-byte niche `Optional`), and 16-byte non-null deep-`const` `TriviallyRelocatable` `Box<Dyn<Trait>>` (zero-reallocation adoption from `Box<T>`, `<loia/alloc.h>` allocation, `make_box`/`try_make_box`, and 16-byte niche `Optional<Box<Dyn<Trait>>>`).
- **Call-once & configurable SBO `UniqueFn`**: extended `UniqueFn<Sig, InlineBytes = 24>` with `R(Args...) &&` / `R(Args...) && noexcept`, configurable SBO buffer size, `is_inline()`, and `TriviallyRelocatable` fast-path inline relocation.

## v0.10.1

- **SFINAE-friendly monadics & class-head type-kind concepts**: added `ObjectType` and `SingleObjectType` in `loia/traits.h`; converted `Optional`/`Expected` monadic `and_then`/`or_else`/`transform`/`transform_error` checks to `requires` clauses; removed redundant `Variant::visit` `static_assert`s; lifted completeness-free class-head type-kind guards onto `Box`, `Arc`, `Weak`, `SmallVec`, `Ok`, `Variant`, and `ErrorSet` while preserving incomplete-type support.

## v0.10.0

- **Sum-type upgrades**: balanced binary-tree `Variant<Ts...>` storage with direct switch visitation, `T &`/`void`/`Never` alternatives, single-live/pointer/all-empty niches, `Optional<void>`, `Expected<T, void|Never>`, and `ErrorSet<Es...>` with subset widening.
- **Nothrow move/destroy, comparison, hashing & equality contracts** (see [docs/contracts.md](docs/contracts.md)): added public concepts (`NothrowConvertibleTo`, `NothrowMoveOrImmovable`, `NothrowRelocatable`, `NothrowEqComparable`, `NothrowLtComparable`, `NothrowBinaryPredicate`, `NothrowHasher`); removed `valueless_by_exception` and move/comparator/rehash rollback paths; promoted comparison operators, lookups, erasures, rehash/reserve, and fatal-OOM APIs to unconditional `noexcept`; enforced `-nostdinc -nostdinc++` on `noexcept_zero_std_test`.

## v0.7.1

- Rebranded module, include directory (`<loia/...>`), umbrella header (`<loia/loia.h>`), and namespace (`loia::` / `loia::types`) from `base` to `loia`.

## v0.7.0 Breaking Changes

- **Zero C++ STL in `src/` as well as `include/`**: `src/fmt.cpp` no longer includes `<charconv>`, `<cmath>`, or `<system_error>`; all formatted floats route through `loia/charconv.h`.
- **`Optional<bool>` / `Expected<bool, E>` truthiness blocked**: `operator bool()` is constrained with `!SameAs<remove_cv_t<T>, bool>`; use `.has_value()` or `.is_ok()` / `.is_err()`. Non-`void` `Expected<T, E>` no longer has a default constructor.
- **Non-null `Box<T>` and `FnRef<Sig>`**: Removed default/`nullptr` constructors, `operator bool()`, `reset()`, and `release()` (use `into_raw() &&` for FFI ownership handoff). Use niche-optimized `Optional<Box<T>>` (8 B) and `Optional<FnRef<Sig>>` (16 B) for nullable slots; `Box<T>` is now deep-`const` and compares by value (`*a == *b`).
- **`npos`-free strings and unambiguous repeat factories**: Removed `StrView::npos` and `String::npos`; all `find*`/`rfind*` return `Optional<usize>`. Removed `String(usize, char)`, `String::append(usize, char)`, `String::assign(usize, char)`, `Vec(usize, val)`, and `SmallVec(usize, val)` in favor of `String::repeated(ch, count)`, `append_repeated(ch, count)`, `assign_repeated(ch, count)`, `Vec::filled(count, val)`, and `SmallVec::filled(count, val)`.
- **Safe indexing & algorithms**: `Array::get`, `Span::get`, `Vec::get`, and `SmallVec::get` return `Optional<T &>` / `Optional<const T &>`; removed unsafe 3-iterator `loia::equal`.
- **Opaque `OffsetAlloc` & `Arena::Mark`**: `OffsetAllocator::allocate()` returns niche-optimized `Optional<OffsetAlloc>` (8 B); `OffsetAlloc::k_no_space` / `valid()` removed; `Arena::Mark` fields are private with reset-generation checks.
- **Data-owning `Mutex<T>`, predicate-required `CondVar`, `SystemTime`, no `Thread::detach()`**: Replaced raw `Mutex`/`LockGuard`/`UniqueLock` and bare `CondVar::wait(lock)` with `Mutex<T>`/`Mutex<void>`, `MutexGuard<T>`, `StopSource`, and predicate-required/stoppable `CondVar` waits; replaced `SystemClock::now_unix_ns()` with `SystemClock::now() -> SystemTime`; removed `Thread::detach()` in favor of `Thread::spawn_detached(...)`.
- **`fmt.h` compile-time spec-vs-type checking**: `FormatString<Args...>` rejects mismatched format specifiers at `consteval`; `vformat_to` moved to `loia::detail`.
- **Strict JSON optional null policy**: Opt-in `JsonMeta<T>::null_policy = JsonNullPolicy::Reject` and per-field `json_reject_null` reject explicit JSON `null` on `Optional<U>` fields (including `Optional<Json>`) while keeping absent keys empty and `JsonNullable<U>` 3-state.

## Building and Testing (Bazel)

Requires Bazel 9 (`9.3.2`) and C++23 (`xclang` 23.1.6.1, Itanium ABI on both `x86_64-w64-mingw32` and `x86_64-unknown-linux-gnu`):

```sh
bazel test --config=release //...
bazel test --config=asan //...
bazel test --config=tsan //...
```

### `cc_modules.bzl` per-source imports and internal partitions

- `src_imports = {"a.cpp": ["M", "N:part"], "b.cpp": []}` gives each C++ source in `srcs` only the BMIs of the import closure of the modules it lists, resolved across `deps` (including stock `cc_library`/`alias`/`label_flag` wrappers), `implementation_deps`, and the target's own primary module, partitions, and internal partitions. Keys are package-relative source paths; a `module M;` unit lists `M`; `[]` means no module inputs. Once `src_imports` is set, every C++ source needs an entry, and unknown keys or modules fail analysis. Without it, every source sees all of those modules. Sources with the same closure share one `.modmap.rsp`.
- `internal_partitions = {"x.cppm": "M:part"}` builds non-exported implementation partitions (`module M:part;`) inside one target. These partitions are visible to later internal partitions and to `srcs`, and never appear in `CcModuleInfo`. Partition-scoped implementation units (`module M:unit_impl;` `.cpp` files in `srcs`) compile without implicitly importing primary `M`. If a non-exported partition belongs to a different target, use a separate `cc_module_library` consumed through `implementation_deps` (see `tests/modules_rule:impldep`).

## License

[MIT](LICENSE) — see [THIRD_PARTY.md](THIRD_PARTY.md) for third-party attributions.
