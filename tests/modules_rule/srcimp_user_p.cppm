export module modrule.srcimp.user:p;

import modrule.srcimp.a;

export namespace modrule::srcimp {
constexpr int p_val(int x) noexcept { return a_val(x) * 3; }

int part_impl(int x) noexcept;
} // namespace modrule::srcimp
