// Cross-target partition A (parallel with part B)
export module modrule.cross:part_a;

export namespace modrule::cross {
constexpr int part_a_val(int x) noexcept { return x + 10; }
} // namespace modrule::cross
