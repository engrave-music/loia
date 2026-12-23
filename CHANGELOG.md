# Changelog

Historical release notes moved out of `README.md`.

## v0.24.0

- Extracted `loia.algo.seq` (`@loia//:algo_seq`) and `loia.random` (`@loia//:random`) into standalone modules for selective imports. `loia.containers.seq` (`@loia//:containers_seq`), `loia.containers`, and `loia` continue to re-export both modules so existing imports remain source-compatible.
- Added `InplaceVec<T, N, SizeT, Copy>` and `TrivialInplaceVec<T, N, SizeT>` in `loia.containers.seq` with compact automatic length sizing, inline element lifetimes, `try_push_back`/`try_emplace_back`, `swap_remove`, and `constexpr` support for trivial PODs. `InplaceVecCopy::Auto` selects trivial copies for up to 64 bytes of trivially copyable elements and copies or relocates only live elements above that threshold.
- Added `loia.scan` (`@loia//:scan`) with `noexcept`, zero-allocation `scan` and `scan_prefix` over `StrView`, `consteval`-checked `ScanString<Ts...>`, `Scannable` support for integers, floats, `bool`, `char`, and borrowed `StrView`, and structured `ScanError` diagnostics.
- Added `loia.io` (`@loia//:io`) with the `Reader` concept, `MemoryReader`, move-only `BufferedReader<R, Fixed>` (growable 8 KiB inline buffer or fixed caller `Span<u8>`), `buffered`/`buffered_ref`, `fill_buf`/`consume`/`read`, record readers (`read_until`, `next_line`, `next_token`), and typed `next<T>()` / `scan<Ts...>()` returning `InputResult<T>` (`InputError`). `loia.io` re-exports `loia.scan` and `loia.sys.io_error`, and `loia.sys` re-exports `loia.io` (preserving existing `loia.sys.io_error` visibility and exposing both through `loia`).
- Added raw stdin helpers (`read_stdin`, `read_stdin_all`, `Stdin`, `StdinReader`, `stdin_reader`) and `FileReader` in `loia::io`, plus `loia::process::exit` in `loia.sys`.
- Added `checked_add`, `checked_sub`, and `checked_mul`, `has_unique_object_representations` / `has_unique_object_representations_v`, and `loia::bench::{do_not_optimize,clobber_memory}` in `loia.core`, along with default construction and bounded `SplitMix64::uniform_u64` in `loia.random`.

## v0.23.0

- **Breaking change** — The raw nanosecond constructor of `Duration` is private. Migrate `Duration(n)` to `Duration::ns(n)`.
- Added constexpr `CivilDateTime`, `civil_from_unix_seconds`, and `SystemTime::to_civil` with fixed UTC offsets and nanosecond precision. The default formatter prints `YYYY-MM-DD HH:MM:SS`.
- Split reflection descriptors by operation so text and DOM decoding each instantiate only their own field readers, including nested objects and tagged variants.
- Bazel `internal_partitions` now inherit `impl_copts`. Set `internal_partition_copts` to override those flags. Public partitions continue to use `interface_copts`.
- Moved Windows API declarations into the private, header-free `loia.internal.win32` module. Windows implementation units no longer include the Windows SDK headers.

## v0.22.0

- Fixed aggregate reflection for allocating default member initializers. Field names and offsets use addresses only. The JSON writer accepts `skip_defaults` to omit matching optional and defaultable fields while retaining required keys.
- Added the opt-in `loia.coroutine` bridge (`@loia//:coroutine`) with standard coroutine types, operators, and Loia aliases. It interoperates with `<coroutine>` and stays outside the umbrella module.
- Added `loia::SourceLocation` in `loia.core` and its formatter in `loia.text`. `panic`, `abort`, `check`, `oom_abort`, and `LOIA_ASSERT` now report caller locations without allocating. Panic messages retain their original first line.
- Added stackable `loia::test::call_site` guards and macro-free `expect`, `expect_eq`, `fail`, and `skip` helpers. Assertion diagnostics include columns, function names, and the helper call chain.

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
