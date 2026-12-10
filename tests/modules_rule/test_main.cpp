#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tests/modules_rule/companion_macros.h"

import modrule.cross;
import modrule.intra;
import modrule.intpart;
import modrule.impldep;
import modrule.seam;
import modrule.twophase_consumer;

namespace modrule::noembed {
int call_from_debug_tu(int x) noexcept;
int call_from_release_tu(int x) noexcept;
} // namespace modrule::noembed

static int check_eq(const char *name, int actual, int expected) {
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: got %d expected %d\n", name, actual, expected);
        return 1;
    }
    return 0;
}

int main() {
    int fails = 0;

    // (a, b, g) Cross-target parallel partitions + impl unit + private header in srcs + C interop + macro companion
    fails += check_eq("cross_part_a", modrule::cross::part_a_val(4), 14);
    fails += check_eq("cross_part_b", modrule::cross::part_b_val(4), 8);
    fails += check_eq("cross_combined_impl", modrule::cross::combined_impl(4), 14 * 8 + 7);
    fails += check_eq("macro_companion", MODRULE_APPLY_PAIR(modrule::cross::part_a_val, 3), 13 + 14);

    // (b) Intra-target chained partitions
    fails += check_eq("intra_total", modrule::intra::intra_total(2), 7 + 21);

    // (b2) Intra-target internal (non-exported) implementation partitions + partition-scoped impl unit
    fails += check_eq("intpart_pub", modrule::intpart::pub_scale(4), 8);
    fails += check_eq("intpart_pub_only", modrule::intpart::pub_only_impl(4), 11);
    fails += check_eq("intpart_internal", modrule::intpart::compute_internal(4), 8 + 100 + 11);

    // (c) implementation_deps (private header lib + internal partition module M:detail)
    fails += check_eq("impldep", modrule::impldep::compute_with_private_deps(6), (6 * 4 + 2) + 100);

    // (d) two_phase = True (both reduced_bmi=True and reduced_bmi=False)
    fails += check_eq("twophase", modrule::tp::combined_twophase(5), 3 + 10 * 5 + 10);

    // (e) impl_copts ARCH_COPTS (-msse4.2/-mpopcnt/-mcx16/-msahf) on .cpp impl unit
    fails += check_eq("arch_popcount", modrule::cross::popcount_arch_impl(0xF055u), 8);

    // (f) export extern "C++" allocator-seam link interop with stock cc_library provider
    fails += check_eq("seam_alloc_tag", seam::seam_alloc_tag(5), 58);

    // (g) additional_compiler_inputs + $(execpath ...) in copts
    fails += check_eq("extra_inc_magic", MODRULE_EXTRA_INC_MAGIC, 19);

    // (g2) debug consumer (-g) + release consumer importing embed_sources="never" PCM
    fails += check_eq("noembed_debug_consumer", modrule::noembed::call_from_debug_tu(3), 122);
    fails += check_eq("noembed_release_consumer", modrule::noembed::call_from_release_tu(3), 222);

    // (h) cc_module_test env + data runfiles
    const char *env_val = getenv("LOIA_MOD_RULE_ENV");
    if (!env_val || strcmp(env_val, "verified_42") != 0) {
        fprintf(stderr, "FAIL env LOIA_MOD_RULE_ENV: got '%s'\n", env_val ? env_val : "<null>");
        fails += 1;
    }

    FILE *fp = fopen("tests/modules_rule/test_fixture.txt", "rb");
    if (!fp) {
        const char *manifest_path = getenv("RUNFILES_MANIFEST_FILE");
        if (manifest_path) {
            FILE *mf = fopen(manifest_path, "rb");
            if (mf) {
                char line[1024] = {};
                while (fgets(line, sizeof(line), mf)) {
                    const char *key = "_main/tests/modules_rule/test_fixture.txt ";
                    const size_t key_len = strlen(key);
                    if (strncmp(line, key, key_len) == 0) {
                        char *val = line + key_len;
                        size_t len = strlen(val);
                        while (len > 0 && (val[len - 1] == '\n' || val[len - 1] == '\r')) {
                            val[--len] = '\0';
                        }
                        fp = fopen(val, "rb");
                        break;
                    }
                }
                fclose(mf);
            }
        }
    }
    if (!fp) {
        fprintf(stderr, "FAIL data runfile tests/modules_rule/test_fixture.txt not readable\n");
        fails += 1;
    } else {
        char buf[64] = {};
        const size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
        fclose(fp);
        if (n == 0 || strstr(buf, "loia_modules_rule_fixture_ok") == nullptr) {
            fprintf(stderr, "FAIL data runfile content mismatch: '%s'\n", buf);
            fails += 1;
        }
    }

    if (fails == 0) {
        printf("ALL_MODULES_RULE_TESTS_PASSED\n");
    }
    return fails == 0 ? 0 : 1;
}
