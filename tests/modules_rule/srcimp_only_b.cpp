import modrule.srcimp.b;

int srcimp_only_b(int x) noexcept;

int srcimp_only_b(int x) noexcept { return modrule::srcimp::b_val(x); }
