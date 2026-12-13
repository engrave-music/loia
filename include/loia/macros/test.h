#pragma once

// Pure-preprocessor companion header for `loia.test` unit-test macros.
// Contains ONLY macro definitions — zero #include directives and zero C++ declarations.

#define LOIA_TEST_CAT_IMPL(a, b) a##b
#define LOIA_TEST_CAT(a, b) LOIA_TEST_CAT_IMPL(a, b)

#if defined(__clang__)
#define LOIA_TEST_DIAG_PUSH _Pragma("clang diagnostic push") _Pragma("clang diagnostic ignored \"-Wparentheses\"")
#define LOIA_TEST_DIAG_POP _Pragma("clang diagnostic pop")
#elif defined(__GNUC__)
#define LOIA_TEST_DIAG_PUSH _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic ignored \"-Wparentheses\"")
#define LOIA_TEST_DIAG_POP _Pragma("GCC diagnostic pop")
#else
#define LOIA_TEST_DIAG_PUSH
#define LOIA_TEST_DIAG_POP
#endif

#define LOIA_TEST_IMPL(fn_name, reg_name, test_name, ...)                                                                        \
    static void fn_name();                                                                                                       \
    static const ::loia::test::macro_rt::TestRegistrar reg_name{::loia::StrView(test_name), ::loia::StrView(__FILE__), __LINE__, \
                                                                (::loia::test::Tag::None __VA_OPT__(|) __VA_ARGS__), &fn_name};  \
    static void fn_name()

#define LOIA_TEST(test_name, ...) \
    LOIA_TEST_IMPL(LOIA_TEST_CAT(_loia_test_fn_, __LINE__), LOIA_TEST_CAT(_loia_test_reg_, __LINE__), test_name __VA_OPT__(, ) __VA_ARGS__)

#define LOIA_SUBCASE(name) \
    if (const ::loia::test::macro_rt::SubcaseGuard LOIA_TEST_CAT(_loia_sc_, __LINE__){__FILE__, __LINE__, ::loia::StrView(name)})

#define LOIA_CHECK(expr, ...)                                                                                                       \
    do {                                                                                                                            \
        LOIA_TEST_DIAG_PUSH                                                                                                         \
        ::loia::ignore =                                                                                                            \
            (::loia::test::macro_rt::Decomposer{} <= expr)                                                                          \
                .check(::loia::SourceLocation::current(), ::loia::StrView(#expr), false,                                            \
                       [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) { __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);) }); \
        LOIA_TEST_DIAG_POP                                                                                                          \
    } while (false)

#define LOIA_REQUIRE(expr, ...)                                                                                                     \
    do {                                                                                                                            \
        LOIA_TEST_DIAG_PUSH                                                                                                         \
        const bool _loia_ok =                                                                                                       \
            (::loia::test::macro_rt::Decomposer{} <= expr)                                                                          \
                .check(::loia::SourceLocation::current(), ::loia::StrView(#expr), true,                                             \
                       [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) { __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);) }); \
        LOIA_TEST_DIAG_POP                                                                                                          \
        if (!_loia_ok) [[unlikely]]                                                                                                 \
            return;                                                                                                                 \
    } while (false)

#define LOIA_CHECK_NEAR(lhs, rhs, eps, ...)                                                                                    \
    do {                                                                                                                       \
        ::loia::ignore = ::loia::test::macro_rt::check_near(                                                                   \
            (lhs), (rhs), (eps), ::loia::SourceLocation::current(), ::loia::StrView(#lhs " ~= " #rhs " (+/-" #eps ")"), false, \
            [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) { __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);) });       \
    } while (false)

#define LOIA_REQUIRE_NEAR(lhs, rhs, eps, ...)                                                                                     \
    do {                                                                                                                          \
        if (!::loia::test::macro_rt::check_near(                                                                                  \
                (lhs), (rhs), (eps), ::loia::SourceLocation::current(), ::loia::StrView(#lhs " ~= " #rhs " (+/-" #eps ")"), true, \
                [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) { __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);) }))      \
            [[unlikely]] {                                                                                                        \
            return;                                                                                                               \
        }                                                                                                                         \
    } while (false)

#define LOIA_CHECK_OK(expr, ...)                                                                                         \
    do {                                                                                                                 \
        ::loia::ignore = ::loia::test::macro_rt::check_ok(                                                               \
            (expr), ::loia::SourceLocation::current(), ::loia::StrView(#expr), false,                                    \
            [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) { __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);) }); \
    } while (false)

#define LOIA_REQUIRE_OK(expr, ...)                                                                                     \
    do {                                                                                                               \
        if (!::loia::test::macro_rt::check_ok((expr), ::loia::SourceLocation::current(), ::loia::StrView(#expr), true, \
                                              [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) {                        \
                                                  __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);)               \
                                              })) [[unlikely]] {                                                       \
            return;                                                                                                    \
        }                                                                                                              \
    } while (false)

#define LOIA_CHECK_ERR(expr, ...)                                                                                        \
    do {                                                                                                                 \
        ::loia::ignore = ::loia::test::macro_rt::check_err(                                                              \
            (expr), ::loia::SourceLocation::current(), ::loia::StrView(#expr), false,                                    \
            [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) { __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);) }); \
    } while (false)

#define LOIA_REQUIRE_ERR(expr, ...)                                                                                     \
    do {                                                                                                                \
        if (!::loia::test::macro_rt::check_err((expr), ::loia::SourceLocation::current(), ::loia::StrView(#expr), true, \
                                               [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) {                        \
                                                   __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);)               \
                                               })) [[unlikely]] {                                                       \
            return;                                                                                                     \
        }                                                                                                               \
    } while (false)

#define LOIA_REQUIRE_UNWRAP(var, expr, ...)                                                                                             \
    auto LOIA_TEST_CAT(_loia_unwrap_, __LINE__) = (expr);                                                                               \
    if (!::loia::test::macro_rt::check_ok(                                                                                              \
            LOIA_TEST_CAT(_loia_unwrap_, __LINE__), ::loia::SourceLocation::current(), ::loia::StrView(#expr), true,                    \
            [&]([[maybe_unused]] ::loia::StrBuf &_loia_msg) { __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);) })) [[unlikely]] { \
        return;                                                                                                                         \
    }                                                                                                                                   \
    auto &&var = *LOIA_TEST_CAT(_loia_unwrap_, __LINE__)

#define LOIA_INFO(...)                                                                 \
    const ::loia::test::macro_rt::LazyInfoGuard LOIA_TEST_CAT(_loia_info_, __LINE__) { \
        [&](::loia::StrBuf &_loia_out) { ::loia::format_to(_loia_out, __VA_ARGS__); }  \
    }

#define LOIA_CAPTURE(expr)                                                            \
    const ::loia::test::macro_rt::LazyInfoGuard LOIA_TEST_CAT(_loia_cap_, __LINE__) { \
        [&](::loia::StrBuf &_loia_out) {                                              \
            _loia_out.append(::loia::StrView(#expr " = "));                           \
            ::loia::test::macro_rt::format_value(_loia_out, (expr));                  \
        }                                                                             \
    }

#define LOIA_FAIL(...)                                                                                                        \
    do {                                                                                                                      \
        ::loia::StrBuf _loia_msg;                                                                                             \
        __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);)                                                                \
        ::loia::test::macro_rt::record_failure(::loia::SourceLocation::current(), ::loia::StrView("FAIL"), ::loia::StrView(), \
                                               _loia_msg.view(), true);                                                       \
        return;                                                                                                               \
    } while (false)

#define LOIA_SKIP(...)                                                                            \
    do {                                                                                          \
        ::loia::StrBuf _loia_msg;                                                                 \
        __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);)                                    \
        ::loia::test::macro_rt::record_skip(::loia::SourceLocation::current(), _loia_msg.view()); \
        return;                                                                                   \
    } while (false)

#if defined(__cpp_exceptions)
#define LOIA_CHECK_THROWS(stmt, ExcType, ...)                                                                                     \
    do {                                                                                                                          \
        bool _loia_caught = false;                                                                                                \
        bool _loia_wrong_type = false;                                                                                            \
        try {                                                                                                                     \
            stmt;                                                                                                                 \
        } catch (const ExcType &) {                                                                                               \
            _loia_caught = true;                                                                                                  \
        } catch (...) {                                                                                                           \
            _loia_wrong_type = true;                                                                                              \
        }                                                                                                                         \
        if (_loia_caught) [[likely]] {                                                                                            \
            ::loia::test::macro_rt::record_pass();                                                                                \
        } else {                                                                                                                  \
            ::loia::StrBuf _loia_msg;                                                                                             \
            __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);)                                                                \
            ::loia::test::macro_rt::record_failure(::loia::SourceLocation::current(), ::loia::StrView(#stmt " throws " #ExcType), \
                                                   _loia_wrong_type ? ::loia::StrView("threw different exception type") :         \
                                                                      ::loia::StrView("did not throw"),                           \
                                                   _loia_msg.view(), false);                                                      \
        }                                                                                                                         \
    } while (false)
#else
#define LOIA_CHECK_THROWS(stmt, ExcType, ...)                                                                                \
    do {                                                                                                                     \
        static_assert(::loia::test::macro_rt::always_false_v<ExcType>, "LOIA_CHECK_THROWS requires C++ exceptions enabled"); \
    } while (false)
#endif

#define LOIA_CHECK_DEATH(stmt, expected_substr, ...)                                                                          \
    do {                                                                                                                      \
        ::loia::u32 _loia_death_occ = 0;                                                                                      \
        const auto _loia_death_loc = ::loia::SourceLocation::current();                                                       \
        const auto _loia_death_act = ::loia::test::macro_rt::death_begin(                                                     \
            _loia_death_loc.file_name(), static_cast<::loia::i32>(_loia_death_loc.line()), _loia_death_occ);                  \
        if (_loia_death_act == ::loia::test::macro_rt::DeathAction::ChildExecute) {                                           \
            stmt;                                                                                                             \
            ::loia::test::macro_rt::death_child_survived();                                                                   \
        } else if (_loia_death_act == ::loia::test::macro_rt::DeathAction::ParentRun) {                                       \
            auto _loia_death_fn = [&]() { stmt; };                                                                            \
            ::loia::StrBuf _loia_msg;                                                                                         \
            __VA_OPT__(::loia::format_to(_loia_msg, __VA_ARGS__);)                                                            \
            ::loia::test::macro_rt::death_run_parent(                                                                         \
                _loia_death_loc, _loia_death_occ, ::loia::StrView(#stmt), ::loia::StrView(expected_substr), _loia_msg.view(), \
                [](const void *_p) { (*static_cast<const decltype(_loia_death_fn) *>(_p))(); }, &_loia_death_fn);             \
        }                                                                                                                     \
    } while (false)

#ifndef LOIA_TEST_NO_SHORT_MACROS
#define TEST LOIA_TEST
#define SUBCASE LOIA_SUBCASE
#define CHECK LOIA_CHECK
#define REQUIRE LOIA_REQUIRE
#define CHECK_NEAR LOIA_CHECK_NEAR
#define REQUIRE_NEAR LOIA_REQUIRE_NEAR
#define CHECK_OK LOIA_CHECK_OK
#define REQUIRE_OK LOIA_REQUIRE_OK
#define CHECK_ERR LOIA_CHECK_ERR
#define REQUIRE_ERR LOIA_REQUIRE_ERR
#define REQUIRE_UNWRAP LOIA_REQUIRE_UNWRAP
#define INFO LOIA_INFO
#define CAPTURE LOIA_CAPTURE
#define FAIL LOIA_FAIL
#define SKIP LOIA_SKIP
#define CHECK_THROWS LOIA_CHECK_THROWS
#define CHECK_DEATH LOIA_CHECK_DEATH
#endif
