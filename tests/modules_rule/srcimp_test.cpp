#include <stdio.h>

import modrule.srcimp.user;

int srcimp_only_b(int x) noexcept;
int srcimp_only_c(int x) noexcept;
int srcimp_only_c2(int x) noexcept;
int srcimp_none(int x) noexcept;

int main() {
    // user_impl(1) = (1 + 1) * 3 + (1 + 100); part_impl(1) = (1 + 1) * 3 + 5; b_val(1) = (1 + 1) * 2.
    const int got = modrule::srcimp::user_impl(1) + modrule::srcimp::part_impl(1) + srcimp_only_b(1) + srcimp_only_c(1) +
                    srcimp_only_c2(1) + srcimp_none(1);
    const int want = 107 + 11 + 4 + 101 + 202 + 0;
    if (got != want) {
        fprintf(stderr, "FAIL srcimp_test: got %d, want %d\n", got, want);
        return 1;
    }
    printf("SRCIMP_TEST_PASSED\n");
    return 0;
}
