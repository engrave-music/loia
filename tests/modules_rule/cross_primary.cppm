export module modrule.cross;

export import :part_a;
export import :part_b;

export namespace modrule::cross {
int combined_impl(int x) noexcept;
int popcount_arch_impl(unsigned int x) noexcept;
} // namespace modrule::cross
