export module modrule.intra:p2;

import :p1;

export namespace modrule::intra {
constexpr int chained_step(int x) noexcept { return base_step(x) * 3; }
} // namespace modrule::intra
