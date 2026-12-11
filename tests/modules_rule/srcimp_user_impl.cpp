module modrule.srcimp.user;

import modrule.srcimp.c;

namespace modrule::srcimp {

int user_impl(int x) noexcept { return p_val(x) + c_val(x); }

} // namespace modrule::srcimp
