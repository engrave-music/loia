module;

#include "tests/modules_rule/priv_dep_hdr.h"

module modrule.impldep;

import :detail;

namespace modrule::impldep {

int compute_with_private_deps(int x) noexcept { return internal_partition_offset(x) + modrule::priv_dep::impl_dep_secret; }

} // namespace modrule::impldep
