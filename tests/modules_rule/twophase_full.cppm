export module modrule.twophase_full;

import modrule.twophase_reduced;

export namespace modrule::tp {

int full_bmi_chain(int x) noexcept {
    Accumulator acc{3};
    return acc.apply(fast_double(x));
}

} // namespace modrule::tp
