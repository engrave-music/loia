module modrule.intpart;

import :priv2;

namespace modrule::intpart {

int compute_internal(int x) noexcept { return detail::stage2(x); }

} // namespace modrule::intpart
