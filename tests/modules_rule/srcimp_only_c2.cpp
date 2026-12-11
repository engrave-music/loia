import modrule.srcimp.c;

int srcimp_only_c2(int x) noexcept;

int srcimp_only_c2(int x) noexcept { return modrule::srcimp::c_val(x) * 2; }
