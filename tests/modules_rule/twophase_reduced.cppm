export module modrule.twophase_reduced;

export namespace modrule::tp {

struct Accumulator {
    int base = 0;

    int apply(int x) const noexcept;
};

int Accumulator::apply(int x) const noexcept { return base + x * 5; }

inline int fast_double(int x) noexcept { return x * 2; }

} // namespace modrule::tp
