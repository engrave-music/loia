// Verifies importing ONLY loia.test + <loia/macros/test.h> (without import loia;)
// compiles and runs every test macro cleanly under -nostdinc -nostdinc++.

#include <loia/macros/test.h>

import loia.test;

namespace {

TEST("TestMacroStandalone/BasicAndSubcases") {
    int x = 40;
    INFO("standalone loia.test check");
    CAPTURE(x);
    CHECK(x == 40);
    REQUIRE(x + 2 == 42);
    CHECK_NEAR(1.0, 1.0 + 1e-9, 1e-6);

    int branch = 0;
    SUBCASE("a") {
        branch = 1;
        CHECK(branch == 1);
    }
    SUBCASE("b") {
        branch = 2;
        CHECK(branch == 2);
    }
}

} // namespace
