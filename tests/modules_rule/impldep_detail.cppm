// Internal (non-exported) module partition: visible ONLY via implementation_deps.
module modrule.impldep:detail;

namespace modrule::impldep {
constexpr int internal_partition_offset(int x) noexcept { return x * 4 + 2; }
} // namespace modrule::impldep
