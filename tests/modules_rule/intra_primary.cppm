export module modrule.intra;

export import :p1;
export import :p2;

export namespace modrule::intra {
constexpr int intra_total(int x) noexcept { return base_step(x) + chained_step(x); }
} // namespace modrule::intra
