module;

#include "tests/modules_rule/priv_dep_hdr.h"

module modrule.intpart:priv1;

import :pub;

namespace modrule::intpart::detail {
constexpr int stage1(int x) noexcept { return pub_scale(x) + modrule::priv_dep::impl_dep_secret; }
} // namespace modrule::intpart::detail
