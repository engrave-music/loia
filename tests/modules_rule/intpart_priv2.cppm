module modrule.intpart:priv2;

import :priv1;

namespace modrule::intpart::detail {
int stage2(int x) noexcept { return stage1(x) + 11; }
} // namespace modrule::intpart::detail
