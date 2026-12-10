// Cross-target partition B (parallel with part A)
export module modrule.cross:part_b;

export namespace modrule::cross {
constexpr int part_b_val(int x) noexcept { return x * 2; }
} // namespace modrule::cross
