# `loia` Contracts

`loia` is a zero-std, macro-free C++23 foundational vocabulary and container library. To stay module-ready, work with or without `-fno-exceptions`, avoid `valueless_by_exception` states and move-rollback complexity, and keep comparison/lookup paths fast and `noexcept`, `loia` enforces strict compile-time contracts on stored types, comparators, hashers, and callables.

## Summary

| Rule | Who upholds it | Enforcement mechanism | Failure mode |
| --- | --- | --- | --- |
| Zero C++ stdlib headers in core `modules/` & `src/` | `loia` authors | `-nostdinc -nostdinc++` on all non-STL `.cppm` targets and strict tests | Build failure |
| Zero macros in module interfaces (pure `#define` companions in `include/loia/macros/{assert,try,test}.h`) | `loia` authors | Pure C++23 module interfaces + zero-include macro headers | Module / hygiene failure |
| No `operator<=>` / `<compare>` in core modules (`==`, `!=`, `<`, `<=`, `>`, `>=` only; opt-in `loia.compare` bridge outside `loia`) | `loia` authors | Design rule (core modules never include `<compare>`) | Compile overhead / ABI break |
| `loia` never throws; OOM aborts on infallible APIs | `loia` authors | `noexcept`, `Expected` / `Optional` / `try_*`, `oom_abort()` | Process abort on OOM (use `try_*` to handle) |
| Unwind safety for throwing consumer ctors, copies, conversions, unary predicates, visitors, monadic callbacks, and ADL `swap` | `loia` authors | Staging & cleanup guards on mutating paths | Exception propagates cleanly; invariants preserved |
| Nothrow destructor & move (`NothrowMoveOrImmovable` / `NothrowRelocatable`) | Consumer element & functor types | `static_assert` (class scope or deferred in dtor/destroy) | Compile error (`static_assert`) |
| Nothrow `==`, `<`, `Compare`, `Hash`, `KeyEqual` (including conversion to `bool` / `u64`) | Consumer element, key & functor types | `requires` (`NothrowEqComparable`, `NothrowLtComparable`, `NothrowBinaryPredicate`, `NothrowHasher`) or `static_assert` | Overload disabled or `static_assert` failure |
| Trivial relocatability (`TriviallyRelocatable<T>`) | Consumer types opting in | `trivially_relocatable_self`, `IsTriviallyRelocatable<T>`, aggregate probe | Undefined behavior if self-referential type opts in |
| Incomplete & recursive type support | Both | Deferred `static_assert` for completeness-requiring contracts; pure type-kind class-head `requires` only where completeness is not queried | Compile error if instantiated on incomplete by-value type |

---

## Zero-STL, Zero-Macro, and Comparison Surface (`<compare>` / `operator<=>`)

- **Zero C++ standard library includes**: All non-STL module interfaces under `modules/` and implementation files under `src/` never include C++ standard library headers. Type traits and primitives use compiler builtins directly; `src/` includes only minimal OS/C/SIMD headers in Global Module Fragments (`module;`).
- **Zero macros in module interfaces**: Every `loia.*` module interface is macro-free C++23. Companion preprocessor macros live strictly in three zero-include headers under `include/loia/macros/{assert,try,test}.h` backed by exported `loia::macro_rt` / `loia::test::macro_rt`.
- **Toolchain context**: `engrave-music` builds exclusively with hermetic `xclang` (Clang 23 + bundled `libc++` + `compiler-rt` + `lld`, Itanium ABI across both `x86_64-w64-mingw32` UCRT on Windows and `x86_64-unknown-linux-gnu` glibc on Linux — neither MSVC STL nor GCC `libstdc++` is used), while progressively migrating away from `libc++` to `loia`.
- **Why core `loia` exposes `==`, `!=`, `<`, `<=`, `>`, `>=` and isolates STL magic in opt-in bridges**:
  1. Including `<compare>` in `xclang`'s bundled `libc++` pulls 82 headers, 1,896 preprocessed lines, and 1,660 macros (+60.7 ms/TU on Windows).
  2. Defining a shadow `std::strong_ordering` inside `namespace std` fails in both include orders against `libc++`'s `std::__1::strong_ordering` and risks ABI mismatch across translation units.
  3. Returning a custom `loia::Ordering` from `operator<=>` breaks consumer types that write `std::strong_ordering operator<=>(const S &) const = default;`.
  4. Consumers that specifically need compiler-magic C++23 `<=>`, braced-init `std::initializer_list`, destroying delete, or global placement `new` can opt into the thin bridge modules `loia.compare`, `loia.initializer_list`, and `loia.new_ops` (excluded from umbrella `loia` so core builds stay `-nostdinc -nostdinc++`).
- **Consumer recipe for defaulted `operator<=>`**: When a consumer struct holds `loia::` members and wants a defaulted spaceship operator, import `loia.compare` (or include `<compare>`), always specify an explicit comparison category (never `auto`, because `loia` types provide `<` and `==` rather than `<=>`), and mark it `noexcept`:

```cpp
struct ScoreKey {
    loia::String name;
    loia::i32 index = 0;

    friend bool operator==(const ScoreKey &, const ScoreKey &) noexcept = default;
    friend std::strong_ordering operator<=>(const ScoreKey &, const ScoreKey &) noexcept = default;
};
```

Use `std::weak_ordering` or `std::partial_ordering` when member types have weaker ordering (e.g., `f32`/`f64`).

---

## Module Boundaries and Re-Exports

- **`loia.algo.seq` (`//:algo_seq`)** owns `Less`, `min`/`max`/`minmax`/`clamp`, `gcd`/`lcm`, and the sequence algorithms previously defined in `loia.containers.seq`. It depends on `loia.core` and `loia.alloc` (`stable_sort` can allocate temporary storage when the caller supplies no buffer).
- **`loia.random` (`//:random`)** owns `SplitMix64`, `Xoshiro256`, and `os_random_bytes`. It depends on `loia.core` and uses `//:win32_internal` privately.
- **`loia.scan` (`//:scan`)** owns compile-time-checked pattern scanning (`Scannable`, `ScanString`, `ScanError`, `ScanErrorCode`, `scan`, `scan_prefix`). It depends only on `loia.core` and `loia.text` with no allocations or OS calls.
- **`loia.io` (`//:io`)** owns the generic streaming reader API (`loia::io::Reader`, `MemoryReader`, `BufferedReader<R, Fixed>`, `buffered`, `buffered_ref`, `InputError`, `InputResult`) and re-exports `loia.scan` (`//:scan`) and `loia.sys.io_error` (`//:sys_io_error`). It depends only on `loia.core`, `loia.containers.seq`, `loia.text`, `loia.scan`, and `loia.sys.io_error` with no OS calls.
- **`loia.sys` (`//:sys`)** re-exports `loia.io` (and transitively `loia.scan` and `loia.sys.io_error`) and adds OS-backed readers and stdin helpers (`Stdin`, `StdinReader`, `stdin_reader()`, `FileReader`, `read_stdin`, `read_stdin_all`) alongside `process`, `path`, `io`, `env`, `fs`, `sync`, and `thread`.

The sequence module `loia.containers.seq` re-exports `loia.algo.seq` and `loia.random` for compatibility (preserving access through `loia.containers` and `loia`), and umbrella `loia` re-exports `loia.sys` (transitively exposing `loia.io` and `loia.scan`). When importing granular modules directly, import `loia.core` explicitly for core types such as `loia::Span` and `loia::u64`.

---

## Non-Throwing Library and Fatal OOM

`loia` itself never throws C++ exceptions and compiles cleanly with or without `-fno-exceptions`:

- Expected/recoverable failures use `loia::Expected<T, E>`, `loia::IoResult<T>`, or `loia::Optional<T>`.
- Heap allocations route through `loia.alloc` (`alloc_bytes`, `realloc_bytes`, `free_bytes`).
- Infallible operations abort via `loia::oom_abort()` on allocation failure.
- Fallible `try_*` APIs (`try_make_box`, `try_reserve`, `try_push`, `try_spawn`, `try_create`, etc.) return `bool`, `nullptr`, or `Optional` without throwing or aborting on OOM.

---

## Unwind Safety for Caller Exceptions

When exceptions are enabled in consumer code, `loia` remains unwind-safe across all user operations that are explicitly permitted to throw:

- Value, key, and element constructors (default, converting, copy constructors, and copy assignment)
- Implicit conversions triggered by `emplace`, `insert`, `push_back`, etc.
- Unary predicates passed to algorithms and containers (`find_if`, `find_index_if`, `any_of`, `all_of`, `none_of`, `count_if`, `erase_if`, `retain`)
- Visitors (`Variant::visit`, `Variant::visit_with_index`, `Json::visit`)
- Monadic callbacks (`Optional` / `Expected` `and_then`, `transform`, `or_else`, `transform_error`, `filter`, `inspect`, `inspect_error`, `value_or_else`, `error_or_else`, `ok_or_else`)
- Non-`noexcept` `FnRef<Sig>` and `UniqueFn<Sig>` targets
- Custom ADL `swap` implementations (when not marked `noexcept`)

Mutating `loia` operations stage new elements or hold local cleanup guards (`Defer`, `clone_subtree` rollback in `BTree`, copy-construction rollback in `SegmentedHashCore`) so caller exceptions never leak allocations or leave sum types/containers in a `valueless_by_exception` or structurally corrupt state.

---

## Nothrow Move and Destroy

Forbidding throwing destructors and throwing move operations eliminates `valueless_by_exception` in sum types, move-rollback branches during container growth/rehashing, and exception paths during teardown.

`loia.core` defines two admission concepts:

- **`NothrowMoveOrImmovable<T>`**: requires `is_nothrow_destructible_v<T>`, plus `is_nothrow_move_constructible_v<T>` if move-constructible, plus `is_nothrow_move_assignable_v<T>` if move-assignable. Immovable types (`= delete` move operations) satisfy this concept.
- **`NothrowRelocatable<T>`**: requires `is_nothrow_destructible_v<T>`, `is_nothrow_move_constructible_v<T>`, and (if move-assignable) `is_nothrow_move_assignable_v<T>`. Used by containers that relocate elements on growth or erasure.

### Enforcement placement

| Type | Contract | Where enforced | Incomplete `T` / `V` allowed? |
| --- | --- | --- | --- |
| `Optional<T>` | `NothrowMoveOrImmovable<T>` | Class scope | No (use `Optional<Box<T>>` or `Optional<T &>`) |
| `Optional<T &>` | Pointer-sized reference | — | Yes |
| `Ok<T>`, `Unexpected<E>`, `Expected<T, E>`, `Expected<void, E>` | `NothrowMoveOrImmovable` | Class scope | No (`Expected<T &, E>` allows incomplete `T`) |
| `Variant<Ts...>`, `ErrorSet<Es...>` | `NothrowMoveOrImmovable` per non-ref, non-`void`, non-`Never` alternative | Class scope | No (reference alternatives may name incomplete `T`) |
| `Box<T>`, `Optional<Box<T>>`, `Box<Dyn<Trait>>`, `Optional<Box<Dyn<Trait>>>` | `is_nothrow_destructible_v<T>` | `destroy_owned()`, `operator=(Box &&)`, `make_box`/`try_make_box`, `Box<Dyn<Trait>>` adoption | Yes (`Box<Incomplete>`) |
| `Arc<T>`, `Weak<T>` | `is_nothrow_destructible_v<T>` | Destroy/release & factory paths | Yes (`Arc<Incomplete>`, `Weak<Incomplete>`) |
| `Vec<T>`, `Ring<T>` | `NothrowRelocatable<T>` | `~Vec()` / `~Ring()` | Declarations (`Vec<I> *`, `Vec<I> f();`) only; by-value `Vec<I>` fails copyability constraint evaluation |
| `SmallVec<T, N>` | `NothrowRelocatable<T>` | Class scope | No (inline buffer requires complete `T`) |
| `InplaceVec<T, N, SizeT>` | `NothrowRelocatable<T>` | Class scope | No (inline storage and element contract require complete `T`) |
| `FlatSet<K, Compare>`, `FlatMap<K, V, Compare>` | `NothrowMoveOrImmovable<Compare>`, `NothrowBinaryPredicate<const Compare, const K &>` (+ `Vec` element check) | `~FlatSet()` / `~FlatMap()` | Declarations only; by-value `FlatSet<I>` / `FlatMap<K, I>` fails copyability constraint evaluation |
| `BTreeMap`, `BTreeSet`, `BTreeMultiMap`, `BTreeMultiSet` | `NothrowRelocatable<value_type>`, `NothrowMoveOrImmovable<key_compare>`, `NothrowBinaryPredicate<const key_compare, const key_type &>` | Class scope (`BTree`) | Declarations only (node sizing and copyability constraints require complete `value_type` on instantiation) |
| `HashMap`, `HashSet` (`DenseHashCore`) | `NothrowRelocatable<ValueType>`, `NothrowMoveOrImmovable<H/Eq>`, `NothrowHasher`, `NothrowBinaryPredicate` | `~DenseHashCore()` | Declarations only; by-value `HashMap<K, I>` fails copyability constraint evaluation |
| `SegmentedHashMap`, `SegmentedHashSet` (`SegmentedHashCore`) | `NothrowMoveOrImmovable<ValueType>` (allows immovable values), `NothrowMoveOrImmovable<H/Eq>`, `NothrowHasher`, `NothrowBinaryPredicate` | `~SegmentedHashCore()` | Declarations only; by-value `SegmentedHashMap<K, I>` fails copyability constraint evaluation |
| `UniqueFn<Sig>` | `is_nothrow_destructible_v<Decayed>` (`valid_target`); 24-byte SBO requires `is_nothrow_move_constructible_v<Decayed>` | Constructor / `assign` | — |

### Common pitfall: user-declared copy suppressing move

In C++, declaring a copy constructor or copy assignment operator (`T(const T &)` or `T &operator=(const T &)`) suppresses the implicitly declared move constructor and move assignment operator. If the copy operation is not `noexcept`, any move of `T` falls back to a throwing copy and fails `NothrowRelocatable<T>` / `NothrowMoveOrImmovable<T>`.

Fix: explicitly default or write `noexcept` move operations whenever you declare a copy operation:

```cpp
struct MyValue {
    MyValue(const MyValue &other);
    MyValue &operator=(const MyValue &other);
    MyValue(MyValue &&other) noexcept = default;
    MyValue &operator=(MyValue &&other) noexcept = default;
    ~MyValue() noexcept = default;
};
```

---

## Nothrow Comparison, Hashing, and Equality

Every binary ordering/equality operator, comparator, key-equality predicate, and hasher invoked by `loia` must be `noexcept`, including implicit conversion of the return value to `bool` or `u64`:

- `loia.core`:
  - `NothrowConvertibleTo<From, To>`
  - `NothrowEqComparable<T, U = T>`: `{ t == u } noexcept -> NothrowConvertibleTo<bool>`
  - `NothrowLtComparable<T, U = T>`: `{ t < u } noexcept -> NothrowConvertibleTo<bool>`
  - `NothrowBinaryPredicate<F, A, B = A>`: `{ f(a, b) } noexcept -> NothrowConvertibleTo<bool>`
- `loia.containers.hash`:
  - `NothrowHasher<H, K>`: `{ h(k) } noexcept -> NothrowConvertibleTo<u64>`

Because proxy return types can have a `noexcept` conversion to `bool` paired with a throwing `operator!`, `loia` always converts predicate and comparison results with `static_cast<bool>(expr)` before negating.

### Guarantees and consumer requirements

- **Vocabulary & container comparisons**: `operator==`, `!=`, `<`, `<=`, `>`, `>=` on `Pair`, `Tuple`, `Optional`, `Expected`, `Variant`, `ErrorSet`, `Box`, `Array`, `Vec`, `SmallVec`, `Ring`, `FlatSet`, `FlatMap`, `BTree*`, `Hash*`, and `SegmentedHash*` are constrained by `NothrowEqComparable` / `NothrowLtComparable` and are unconditionally `noexcept`.
- **Container lookups & comparator-only mutations**: `find`, `contains`, `count`, `lower_bound`, `upper_bound`, `equal_range`, `at`, `get`, `rehash`, `reserve`, `erase(key/pos/range)`, `BTree::merge`, and rvalue-key `insert` are unconditionally `noexcept` with no comparator/hasher rollback guards.
- **Algorithms (`loia.algo.seq`, re-exported by `loia.containers.seq`, `loia.containers`, and `loia`)**: `Less`, `min`, `max`, `minmax`, `clamp`, `find`, `find_index`, `contains`, `lower_bound`, `upper_bound`, `equal`, `lexicographical_compare`, `insertion_sort`, `sort`, `stable_sort`, `unique`, `min_element`, `max_element`, `minmax_element`, `count`, `remove`, `merge`, and `set_difference` require `NothrowEqComparable`, `NothrowLtComparable`, or `NothrowBinaryPredicate` (both operand directions for `Tuple` `<`, `lexicographical_compare`, and sort comparators).
- **Lambdas & function pointers**:
  - Mark every comparator, equality, and hash lambda `noexcept`:
    ```cpp
    loia::sort(items.begin(), items.end(), [](const Item &a, const Item &b) noexcept {
        return a.id < b.id;
    });
    ```
  - Include `noexcept` in function-pointer comparator types: `loia::BTreeSet<int, bool (*)(int, int) noexcept>`.
- **Standard-library functors & keys**: `std::greater<T>` and `std::pair<A, B>` comparisons may not satisfy `NothrowLtComparable` / `NothrowEqComparable` (and `std::pair` pulls `<utility>`). Prefer `loia::Pair<A, B>` for composite keys and write `noexcept` functors.
- **Transparent lookup (`using is_transparent = void;`)**: Heterogeneous calls (`c(k, key)` and `c(key, k)` for ordered containers; `h(key)`, `eq(k, key)`, and `eq(key, k)` for hash containers) must also be `noexcept`.
- **Recursive types**: When a recursive type uses a defaulted comparison operator, explicitly spell `noexcept`:
  ```cpp
  struct Node {
      loia::Vec<loia::Box<Node>> children;
      bool operator==(const Node &) const noexcept = default;
  };
  ```
- **Callables (`loia.core`, `loia.mem`)**: `FnRef<R(Args...) [const] [noexcept]>` and `UniqueFn<R(Args...) [const | &&] [noexcept], InlineBytes>` distinguish `noexcept` call signatures from throwing ones; non-`noexcept` signatures remain open to throwing consumer callbacks. Consuming `&&` / `&& noexcept` `UniqueFn` signatures destroy their stored target before returning and reject reference return types.
- **Fat-pointer traits (`loia.mem`)**: `DynTrait` requires a trivially destructible `VTable` and a stateless, trivially copyable/destructible, non-final `Interface`; `Box<Dyn<Trait>>` requires `is_nothrow_destructible_v<T>`.

---

## Trivial Relocatability

`loia::TriviallyRelocatable<T>` (`loia::is_trivially_relocatable_v<T>` in `loia.core`) enables `realloc_array`, `mem_copy`, and `mem_move` fast paths in `Vec`, `SmallVec`, and `Ring`.

A type qualifies if any of the following hold:

1. **Explicit specialization**: `template <> struct loia::IsTriviallyRelocatable<MyType> : loia::true_type {};`
2. **Inheritance-safe intrusive opt-in**: `using trivially_relocatable_self = MyType;` inside `MyType` (automatically ignored by derived classes where `trivially_relocatable_self` does not match `Derived`).
3. **Trivially copyable**: `__is_trivially_copyable(T) && is_move_constructible_v<T> && is_destructible_v<T>`.
4. **Plain aggregates**: Base-free aggregates without reference members whose fields are all `TriviallyRelocatable` (detected automatically via Clang structured-binding packs).
5. **Container propagation**: `Pair`, `Tuple`, `Array`, `Optional`, `Expected`, `Variant`, `ErrorSet`, `Vec`, `SmallVec`, `InplaceVec`, `Ring`, `String`, `Box`, `Arc`, `Weak`, `BTree*`, `Flat*`, `Hash*`, and `SegmentedHash*` propagate relocatability from their elements/functors (`Vec`, `String`, `Box`, `Arc`, `Weak` are unconditionally `TriviallyRelocatable`).

**Invariant**: A `TriviallyRelocatable` type must never store pointers into its own inline buffer (self-referential SSO/SBO types must not opt in).

---

## Incomplete and Recursive Types

`loia` avoids completeness-requiring class-head `requires` constraints on containers and wrappers because evaluating completeness-sensitive concepts at template-argument formation prevents naming `Vec<Fwd> f();`, `Optional<Fwd> *`, or `BTreeMap<Fwd, Fwd> *` and causes compilers to memoize concept checks as `false` while `Fwd` is incomplete. Completeness-requiring admission contracts (`NothrowMoveOrImmovable`, `NothrowRelocatable`, `NothrowBinaryPredicate`, `NothrowHasher`, `is_nothrow_destructible_v`) therefore use `static_assert` inside class bodies or deferred inside destructors and member operations. Pure syntactic type-kind and non-type constraints that never require complete types (`SingleObjectType` on `Box`/`Arc`/`Weak`, `ObjectType` on `Ok`, `N > 0` on `SmallVec`, `ValidVariantTypes` on `Variant`, `ValidErrorSetTypes` on `ErrorSet`) are enforced on the class head so invalid template arguments SFINAE cleanly without restricting incomplete types.

- **Works with incomplete `I` or recursive `Node`**:
  - `Box<I>`, `Optional<Box<I>>`, `Arc<I>`, `Weak<I>`, `Optional<I &>` (and `Expected<I &, E>`, `Variant<I &, ...>`)
  - Pointer, reference, and function declarations naming `Vec<I>`, `Ring<I>`, `Optional<I>`, `BTreeMap<I, I>`, `HashMap<int, I>`, etc.
  - Recursive definitions through indirection:
    - `struct Node { loia::Vec<loia::Box<Node>> children; bool operator==(const Node &) const noexcept = default; };`
- **Does not work with incomplete `I` by value**:
  - Instantiating `Vec<I>`, `Ring<I>`, `SmallVec<I, N>`, `InplaceVec<I, N, SizeT>`, `FlatSet<I>`, `FlatMap<K, I>`, `BTreeMap<K, I>`, `HashMap<K, I>`, `SegmentedHashMap<K, I>`, `Optional<I>`, `Expected<I, E>`, or `Variant<I, ...>` as by-value members while `I` is incomplete (`Vec`/`Ring`/`Flat*`/`BTree*`/`Hash*` evaluate copyability constraints such as `Vec(const Vec &) requires(is_copy_constructible_v<T>)` at class instantiation). Break the cycle with `Box<I>` or `Arc<I>`.
- **Concept memoization pitfall**: Never evaluate `NothrowEqComparable<Node>` or `NothrowRelocatable<Node>` while `Node` is still incomplete (for example, do not place `static_assert(NothrowEqComparable<Node>)` inside `Node`'s own body, and spell `noexcept` explicitly on `Node::operator==` so `= default` does not probe `Box<Node>::operator==` mid-definition).

---

## InplaceVec Contract

`loia::InplaceVec<T, N, SizeT>` in `loia.containers.seq` provides fixed-capacity inline storage with no pointer or heap overhead. Unlike `SmallVec<T, N>`, it never spills to `loia.alloc`, omits pointer and capacity fields, and supports `N = 0`.

- **Length type and inline storage.** `SizeT` defaults to the smallest of `u8`, `u16`, `u32`, or `usize` able to hold `N`. An explicit `SizeT` must be an unqualified unsigned integer type excluding `bool` that fits `N`. `size()` always returns `usize`, and unused slots never require a user-defined constructor. For trivial typed storage the first slot is value-initialized to activate the array, and constant evaluation initializes the tail as well.
- **Automatic selection.** Elements must satisfy `NothrowRelocatable<T>`. Move-only types are supported. The fourth template parameter defaults to `InplaceVecCopy::Auto`. It selects `Trivial` at compile time when `T` is trivially copyable and `N * sizeof(T) <= 64`, excluding the length counter and container padding. All other cases select `Active`. Increasing capacity from 16 to 17 for `u32` changes the vector's trivial copyability and move behavior.
- **Active copies.** Specify `InplaceVecCopy::Active` to force this behavior at any capacity. Copies process only the live prefix, using a single runtime byte copy for trivially copyable elements. Moves relocate the live prefix and empty the source. The vector itself has custom copy and move operations and is not trivially copyable.
- **Active assignment.** This policy clears the destination before rebuilding it, without a capacity-sized temporary. Self-assignment has no effect. For distinct vectors, the source must remain alive through assignment, including destruction of the old destination elements. If an element copy throws, the destination contains the successfully copied prefix. A failed copy constructor destroys its prefix.
- **Trivial snapshots.** Use `TrivialInplaceVec<T, N, SizeT>` when an enclosing type needs trivial copyability. This alias selects `InplaceVecCopy::Trivial` at any capacity and accepts the same optional length type. This requires trivially copyable elements. Defaulted copies and moves may copy the entire capacity and leave the source unchanged. Neither policy guarantees deterministic spare bytes or prevents pointer members in `T`. Serialize the count and live elements only.
- **Constant evaluation.** C++23 supports scalar elements and plain structs such as `struct Point { int x, y; };` with trivial default construction, trivial move assignment and trivial copyability. Default member initializers can make default construction nontrivial. Other types use raw storage and require runtime insertion.
- **Insertion and overflow.** `try_emplace_back` and `try_push_back` return `T *` on success or `nullptr` when full without consuming their arguments, and throwing element construction can propagate without corrupting the container. `emplace_back` returns `T &`, `push_back` returns `void`, and both panic when full.
- **Removal and access.** `swap_remove` replaces the removed slot with the last element and changes order. `pop_back`, `clear`, `as_span`, `get`, and iterators operate directly on the inline elements.

---

## Streaming I/O Contract

`loia::io::Reader<R>` requires a `noexcept` method `IoResult<usize> read(Span<u8>)`. On a nonempty request, zero means EOF. A short read is valid progress. A count larger than the requested size yields `InvalidInput`. The built-in sources include `io::MemoryReader`, `io::Stdin`, `fs::File`, and `io::BufferedReader` itself.

### Ownership and buffering

- `io::buffered(loia::move(source))` owns its source. `io::buffered_ref(source)` borrows it. The reader supports move construction only. Moving it invalidates views and leaves the old reader at EOF.
- The default `BufferedReader<R>` uses `SmallVec<u8, 8192>`. A long record can grow the buffer. If growth fails, the reader reports `OutOfMemory` and preserves the buffered input.
- Passing a writable `Span<u8>` as the last argument selects `BufferedReader<R, true>`. Its buffer never grows or allocates. Empty storage yields `InvalidInput` on refill. Keep borrowed sources, memory spans, and storage alive for the reader's lifetime.
- `fill_buf()` returns `IoResult<Span<const u8>>`. An empty span means EOF. `consume(n)` advances over buffered bytes and panics if `n` exceeds the available count. Use borrowed spans and string views before the next mutating call, move, or destruction.
- Buffered reads can advance the source beyond the last returned record. Avoid mixing them with direct reads, seeks, or C stdio on the same stream.

### Records

Each method returns `IoResult<Optional<StrView>>`. A present empty view is an empty record. Clean EOF returns `nullopt` after any final unterminated record. Source errors propagate separately.

| Method | Delimiter behavior |
|---|---|
| `read_until(char)` | Excludes and consumes the specified byte. |
| `next_line()` | Consumes LF and strips one CR immediately before LF. A lone CR at EOF remains in the result. |
| `next_token()` | Skips leading ASCII whitespace and consumes one trailing separator. CRLF counts as a single separator even across reads. A lone CR completes the token immediately. |

Fixed capacity counts bytes before the delimiter, including CR in a CRLF line. An exact fit succeeds with a one-byte probe for the delimiter or EOF. On `FileTooLarge`, use `fill_buf()` and `consume(n)` to process the buffered prefix. The reader retains the probed byte for the next refill.

### Typed reads

`io::InputResult<T>` is `Expected<Optional<T>, io::InputError>`, where `InputError` is `ErrorSet<IoError, ScanError>`. Clean EOF yields an empty `Optional`. After checking for errors, use `result->has_value()` to test for a value. This works even for `next<bool>()`, where a present `false` is valid data.

- `next<T>()` parses one complete token. A parse error consumes that token.
- `scan<Ts...>(fmt)` matches one complete line and returns an `InputResult<Tuple<Ts...>>`. A parse error consumes that line.
- An I/O failure preserves the buffered record for retry or recovery. A returned `StrView` borrows the buffer until the next mutating call, move, or destruction.

### Raw stdin

`io::read_stdin(buffer)` reads from the OS handle, retries interrupted POSIX reads, and treats Windows pipe closure as EOF. An empty destination returns zero without reading. `io::read_stdin_all(max_bytes = nullopt)` collects bytes in a `Vec<u8>` until EOF. A bounded call may consume one extra byte to detect `FileTooLarge`.

---

## Scanning Contract

`loia.scan` (`//:scan`, re-exported by `loia.io`, `loia.sys`, and `loia`) provides `noexcept`, zero-allocation pattern scanning over `StrView`.

- `scan_prefix<Ts...>(input, fmt)` returns `Expected<Parsed<Tuple<Ts...>>, ScanError>`, leaving any unconsumed suffix in `Parsed::rest`. Import `loia.text` to name `loia::Parsed` explicitly.
- `scan<Ts...>(input, fmt)` calls `scan_prefix` and requires `rest.empty()`, returning `ScanErrorCode::TrailingInput` otherwise.
- `loia::Tuple` does not specialize `std::tuple_size` in zero-STL builds; extract fields with `loia::get<I>(tuple)`.

### Compile-time pattern checking

`ScanString<Ts...>` validates the format string in `consteval` (failing compilation via `loia::consteval_fail` on invalid patterns) and stores pre-split literal/specifier parts so runtime scanning never reparses the pattern:

- The number of placeholders must equal `sizeof...(Ts)`. Zero-field patterns (`scan<>(input, "literal")`) are allowed.
- `{{` and `}}` escape literal `{` and `}`. Unmatched `}` or malformed `{...}` fails compilation.
- Adjacent fields (`"{}{}"`) are rejected. Separate fields with a literal or ASCII whitespace.
- Each placeholder is `{}` or `{:<spec>}` (a single specifier character; no field indices, widths, or flags), and `<spec>` must be valid for the corresponding `Ts` type.

### ASCII whitespace and literals

- ASCII whitespace is defined by `loia::is_ascii_space` (`' '`, `'\t'`, `'\n'`, `'\v'`, `'\f'`, `'\r'`).
- Any contiguous run of ASCII whitespace in a pattern literal matches **one or more** ASCII whitespace bytes in the input. Missing whitespace yields `LiteralMismatch`.
- Non-whitespace characters (and escaped `{{` / `}}`) match byte-for-byte.

### Supported types and formats (`Scannable<T>`)

`Scannable<T>` accepts unqualified (`remove_cv_t<T>`) types from the table below:

| Type | Valid specifiers | Parsing rules |
| --- | --- | --- |
| Integers (`CharconvInt`: signed/unsigned `<= 64`-bit, excluding `bool` and char types) | `{}`, `{:d}` (base 10), `{:x}`/`{:X}` (base 16), `{:o}` (base 8), `{:b}` (base 2) | Parsed via `loia::from_chars_prefix<T>(rest, radix)`. Optional leading `-` for signed types; no leading `+`, no `0x`/`0o`/`0b` prefixes, and no implicit leading whitespace skipping. Hex digits are case-insensitive. |
| Floats (`f32`, `f64`) | `{}`, `{:f}`, `{:g}` | Parsed via `loia::from_chars_prefix<T>(rest)`. Decimal notation with optional leading `-`, integer/fractional digits with optional `.`, and optional `e`/`E` exponent with optional `+`/`-`. No leading `+`, no `inf`/`nan`, and no hex floats. |
| `bool` | `{}` only | Matches exact lowercase `"true"` or `"false"`; anything else yields `InvalidValue`. |
| `char` | `{}`, `{:c}` | Consumes exactly one byte (including whitespace). |
| `StrView` | `{}`, `{:s}` | Borrows a nonempty slice directly from `input` without allocating, stopping at the first ASCII whitespace byte or the first full match of the immediately following literal (so `"{}->{}"` matches `"a-b"` in `"a-b->7"`, and `"{}: {}"` stops at `": "`). Zero matched bytes yields `MissingField`. The slice shares `input`'s lifetime. |

### Errors and recovery

`ScanError` carries `{ ScanErrorCode code; usize offset; usize field; }`, where `offset` is the byte offset in `input` where matching failed (the mismatching literal byte, the start of the failed field, or the start of trailing input) and `field` is the count of fields already matched (`0..sizeof...(Ts)`):

| `ScanErrorCode` | Meaning |
| --- | --- |
| `LiteralMismatch` | Input did not match a literal character or lacked required ASCII whitespace. |
| `MissingField` | Input ended where a field was expected, or a `StrView` field matched zero bytes. |
| `InvalidValue` | Malformed integer, float, or `bool` token. |
| `Overflow` | Integer outside `[min(T), max(T)]`, or float magnitude rounding to `±infinity`. |
| `Underflow` | Non-zero float magnitude rounding to `±0.0`. |
| `TrailingInput` | `scan` reports bytes remaining after the final literal. `scan_prefix` returns them in `Parsed::rest`. |

`scan` and `scan_prefix` never mutate `input` or allocate; callers can inspect `offset`/`field`, retry with an alternate pattern, or advance through `Parsed::rest`. For stream recovery on `BufferedReader`, see [Typed reads](#typed-reads).

---

## Diagnostics Cookbook

| Compiler error | Cause | Fix |
| --- | --- | --- |
| `no matching function for call to 'sort'` / `'lower_bound'` / `'equal'` (`NothrowBinaryPredicate` / `NothrowElementOrder` not satisfied) | Comparator lambda or functor is missing `noexcept`, or returns a proxy without `noexcept` conversion to `bool`. | Add `noexcept` to the lambda or `operator()`, e.g. `[](const T &a, const T &b) noexcept { ... }`. |
| `no match for 'operator=='` or `'operator<'` on `Pair`, `Optional`, `Expected`, `Variant`, `Vec`, etc. | Element/member `operator==` or `operator<` is not `noexcept`. | Mark element comparison operators `noexcept` (including `noexcept = default`). |
| `static_assert` failed: `NothrowHasher` or `NothrowBinaryPredicate` in `HashMap` / `BTreeMap` / `FlatSet` | Custom `Hash`, `Eq`, or `Compare` functor lacks `noexcept`, function pointer omits `noexcept`, `std::greater` is used, or key `operator<`/`operator==` is non-`noexcept`. | Add `noexcept` to functor `operator()`, use `bool (*)(K, K) noexcept`, replace `std::pair` keys with `loia::Pair`, and mark key comparisons `noexcept`. |
| `static_assert` failed: `NothrowRelocatable` or `NothrowMoveOrImmovable` | Type has a throwing destructor (`~T()`), throwing move, or a user-declared copy ctor/assign that suppressed implicit `noexcept` move. | Mark `~T() noexcept` and explicitly `= default` (or mark `noexcept`) move ctor and move assignment. |
| `operator==` fails to compile or is not found on recursive `struct Node` | `= default` omitted `noexcept`, triggering a recursive constraint check while `Node` is incomplete. | Write `bool operator==(const Node &) const noexcept = default;`. |
