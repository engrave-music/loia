module;

#include "tests/modules_rule/c_math.h"
#include "tests/modules_rule/private_helper.h"

module modrule.cross;

namespace modrule::cross {

int combined_impl(int x) noexcept { return modrule_c_mul_add(part_a_val(x), part_b_val(x), modrule::priv_src::private_header_bonus); }

int popcount_arch_impl(unsigned int x) noexcept { return __builtin_popcount(x); }

} // namespace modrule::cross
