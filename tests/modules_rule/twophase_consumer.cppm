export module modrule.twophase_consumer;

import modrule.twophase_reduced;
import modrule.twophase_full;

export namespace modrule::tp {

int combined_twophase(int x) noexcept { return full_bmi_chain(x) + fast_double(x); }

} // namespace modrule::tp
