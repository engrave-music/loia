// Standalone -fno-exceptions -nostdinc -nostdinc++ test for:
// - <loia/json_meta.h> without pulling <loia/json.h>, <loia/reflect.h>, or <loia/json_reflect.h>
// - loia::types::* explicit using-declarations
// - owner-defined loia::RawLayout<Vec<T>> and loia::RawLayout<Optional<T>> across trivial,
//   non-trivial, empty, non-standard-layout, and niche-specialized types
// - loia::macro_rt + LOIA_ASSERT / LOIA_TRY* macros
#include <loia/macros/assert.h>
#include <loia/macros/try.h>

import loia.core;
import loia.mem;
import loia.test_json_meta_model;

namespace {

// All 14 types from loia::types::* must remain identical in namespace loia.
static_assert(loia::SameAs<loia::types::i8, loia::i8>);
static_assert(loia::SameAs<loia::types::i16, loia::i16>);
static_assert(loia::SameAs<loia::types::i32, loia::i32>);
static_assert(loia::SameAs<loia::types::i64, loia::i64>);
static_assert(loia::SameAs<loia::types::u8, loia::u8>);
static_assert(loia::SameAs<loia::types::u16, loia::u16>);
static_assert(loia::SameAs<loia::types::u32, loia::u32>);
static_assert(loia::SameAs<loia::types::u64, loia::u64>);
static_assert(loia::SameAs<loia::types::isize, loia::isize>);
static_assert(loia::SameAs<loia::types::usize, loia::usize>);
static_assert(loia::SameAs<loia::types::iptr, loia::iptr>);
static_assert(loia::SameAs<loia::types::uptr, loia::uptr>);
static_assert(loia::SameAs<loia::types::f32, loia::f32>);
static_assert(loia::SameAs<loia::types::f64, loia::f64>);

// macro_rt ABI version check.
static_assert(loia::macro_rt::abi_version == 1);

// Non-standard-layout polymorphic type (virtual destructor).
struct PolyType {
    loia::i32 value = 0;

    PolyType() noexcept = default;

    explicit PolyType(loia::i32 v) noexcept : value(v) {}

    PolyType(const PolyType &) = default;
    PolyType(PolyType &&) noexcept = default;
    PolyType &operator=(const PolyType &) = default;
    PolyType &operator=(PolyType &&) noexcept = default;
    virtual ~PolyType() noexcept = default;

    virtual loia::i32 get() const noexcept { return value; }
};

static_assert(!__is_standard_layout(PolyType));

// RawLayout<Vec<T>> is always compact and standard-layout, even for non-standard-layout T.
static_assert(loia::RawLayout<loia::Vec<int>>::is_compact);
static_assert(loia::RawLayout<loia::Vec<int>>::data_offset == 0);
static_assert(loia::RawLayout<loia::Vec<int>>::size_offset == sizeof(void *));
static_assert(loia::RawLayout<loia::Vec<loia::String>>::is_compact);
static_assert(loia::RawLayout<loia::Vec<json_meta_standalone::EmptyMarker>>::is_compact);
static_assert(loia::RawLayout<loia::Vec<json_meta_standalone::MixedAccessBox>>::is_compact);
static_assert(loia::RawLayout<loia::Vec<PolyType>>::is_compact);

// RawLayout<Optional<T>> distinguishes primary bool-tag layout from niche specializations
// and uses compile-time offsets for standard-layout T without triggering -Winvalid-offsetof
// for non-standard-layout T.
static_assert(loia::RawLayout<loia::Optional<int>>::has_bool_tag);
static_assert(loia::RawLayout<loia::Optional<int>>::has_static_offsets);
static_assert(loia::RawLayout<loia::Optional<loia::String>>::has_bool_tag);
static_assert(loia::RawLayout<loia::Optional<json_meta_standalone::EmptyMarker>>::has_bool_tag);
static_assert(loia::RawLayout<loia::Optional<json_meta_standalone::MixedAccessBox>>::has_bool_tag);
static_assert(!loia::RawLayout<loia::Optional<json_meta_standalone::MixedAccessBox>>::has_static_offsets);
static_assert(loia::RawLayout<loia::Optional<PolyType>>::has_bool_tag);
static_assert(!loia::RawLayout<loia::Optional<PolyType>>::has_static_offsets);

// Niche specializations do not claim bool-tag layout.
static_assert(!loia::RawLayout<loia::Optional<loia::Box<int>>>::has_bool_tag);
static_assert(!loia::RawLayout<loia::Optional<int &>>::has_bool_tag);
static_assert(!loia::RawLayout<loia::Optional<void>>::has_bool_tag);

// Constexpr verification for standard-layout Optional<int>.
consteval bool check_constexpr_opt_int_offset() noexcept {
    const loia::Optional<int> opt{};
    loia::usize off = 0;
    return loia::RawLayout<loia::Optional<int>>::engaged_offset(opt, off) && off >= sizeof(int) && off < sizeof(loia::Optional<int>);
}

static_assert(check_constexpr_opt_int_offset());

// Verify LOIA_TRY* macros route through loia::macro_rt under -fno-exceptions -nostdinc++.
loia::Expected<loia::i32, loia::i32> exercise_try_macros(bool fail) noexcept {
    auto step_void = [&](bool bad) noexcept -> loia::Expected<void, loia::i32> {
        if (bad) return loia::err(42);
        return {};
    };
    auto step_val = [&](loia::i32 v) noexcept -> loia::Expected<loia::i32, loia::i32> { return v + 10; };

    LOIA_TRY_VOID(step_void(fail));
    LOIA_TRY_LET(const loia::i32 a, step_val(5));
    loia::i32 b = 0;
    LOIA_TRY_ASSIGN(b, step_val(a));
    const loia::Expected<loia::i32, loia::i32> lval(b);
    LOIA_TRY_BORROW(const loia::i32 &ref, lval);
    LOIA_TRY(step_val(ref));
    return ref;
}

} // namespace

int main() {
    LOIA_ASSERT(loia::macro_rt::abi_version == 1);
    LOIA_DEBUG_ASSERT(true);

    // Runtime verification of RawLayout<Optional<T>>::engaged_offset across all categories.
    {
        loia::Optional<int> oi;
        loia::usize off = 0;
        if (!loia::RawLayout<loia::Optional<int>>::engaged_offset(oi, off)) return 1;
        bool eng = true;
        __builtin_memcpy(&eng, reinterpret_cast<const unsigned char *>(&oi) + off, sizeof(bool));
        if (eng) return 2;
        oi.emplace(99);
        __builtin_memcpy(&eng, reinterpret_cast<const unsigned char *>(&oi) + off, sizeof(bool));
        if (!eng) return 3;
    }

    {
        loia::Optional<loia::String> os;
        loia::usize off = 0;
        if (!loia::RawLayout<loia::Optional<loia::String>>::engaged_offset(os, off)) return 4;
        bool eng = true;
        __builtin_memcpy(&eng, reinterpret_cast<const unsigned char *>(&os) + off, sizeof(bool));
        if (eng) return 5;
        os.emplace("hello");
        __builtin_memcpy(&eng, reinterpret_cast<const unsigned char *>(&os) + off, sizeof(bool));
        if (!eng) return 6;
    }

    {
        loia::Optional<json_meta_standalone::EmptyMarker> oe;
        loia::usize off = 0;
        if (!loia::RawLayout<loia::Optional<json_meta_standalone::EmptyMarker>>::engaged_offset(oe, off)) return 7;
        bool eng = true;
        __builtin_memcpy(&eng, reinterpret_cast<const unsigned char *>(&oe) + off, sizeof(bool));
        if (eng) return 8;
        oe.emplace();
        __builtin_memcpy(&eng, reinterpret_cast<const unsigned char *>(&oe) + off, sizeof(bool));
        if (!eng) return 9;
    }

    {
        loia::Optional<json_meta_standalone::MixedAccessBox> om;
        loia::usize off = 123;
        // Non-standard-layout Optional<T> declines raw byte-offset inspection so callers use typed access.
        if (loia::RawLayout<loia::Optional<json_meta_standalone::MixedAccessBox>>::engaged_offset(om, off)) return 10;
        if (off != 123) return 11;
    }

    {
        loia::Optional<PolyType> op;
        loia::usize off = 123;
        if (loia::RawLayout<loia::Optional<PolyType>>::engaged_offset(op, off)) return 13;
        if (off != 123) return 14;
    }

    {
        // Ensure both macro_rt::assert_fail and legacy ABI loia::detail::assert_fail symbols link.
        auto *legacy_sym = &loia::detail::assert_fail;
        auto *macro_sym = &loia::macro_rt::assert_fail;
        if (!legacy_sym || !macro_sym) return 15;
    }

    {
        loia::Optional<loia::Box<int>> ob;
        loia::usize off = 123;
        if (loia::RawLayout<loia::Optional<loia::Box<int>>>::engaged_offset(ob, off)) return 16;

        loia::Optional<int &> oref;
        if (loia::RawLayout<loia::Optional<int &>>::engaged_offset(oref, off)) return 17;

        loia::Optional<void> ov;
        if (loia::RawLayout<loia::Optional<void>>::engaged_offset(ov, off)) return 18;
    }

    // Verify LOIA_TRY* macros.
    {
        auto ok = exercise_try_macros(false);
        if (!ok || *ok != 25) return 19;
        auto bad = exercise_try_macros(true);
        if (bad || bad.error() != 42) return 20;
    }

    // Verify cross-TU JSON decode/encode using specializations declared with ONLY <loia/json_meta.h>.
    return json_meta_standalone::run_cross_tu_json_codec_checks();
}
