export module modrule.srcimp.b;

import modrule.srcimp.a;

export namespace modrule::srcimp {
constexpr int b_val(int x) noexcept { return a_val(x) * 2; }
} // namespace modrule::srcimp
