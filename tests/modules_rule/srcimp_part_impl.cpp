module modrule.srcimp.user:part_impl;

import :p;

namespace modrule::srcimp {

int part_impl(int x) noexcept { return p_val(x) + 5; }

} // namespace modrule::srcimp
