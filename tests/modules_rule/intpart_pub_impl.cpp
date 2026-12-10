// Partition-scoped implementation unit (`module M:pub_impl;`):
// Does NOT implicitly import primary `modrule.intpart` or `:priv1`/`:priv2`;
// imports only `:pub` so depprune prunes all other partition BMIs.
module modrule.intpart:pub_impl;

import :pub;

namespace modrule::intpart {

int pub_only_impl(int x) noexcept { return pub_scale(x) + 3; }

} // namespace modrule::intpart
