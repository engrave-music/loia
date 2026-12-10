#include <stdio.h>

import modrule.cross;
import modrule.twophase_consumer;

int main() {
    const int v = modrule::cross::combined_impl(4) + modrule::tp::combined_twophase(5);
    printf("MODRULE_BIN_OK=%d\n", v);
    return v == (14 * 8 + 7) + (3 + 10 * 5 + 10) ? 0 : 1;
}
