#include <stdio.h>

#include "tests/modules_rule/companion_macros.h"

import modrule.cross;

int main() {
    const int v = MODRULE_APPLY_PAIR(modrule::cross::part_a_val, 2) + modrule::cross::combined_impl(4);
    if (v != (12 + 13) + (14 * 8 + 7)) {
        fprintf(stderr, "FAIL cc_lib_bridge_test: got %d\n", v);
        return 1;
    }
    printf("CC_LIB_BRIDGE_TEST_PASSED\n");
    return 0;
}
