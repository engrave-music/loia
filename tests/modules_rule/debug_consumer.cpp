import modrule.noembed;

namespace modrule::noembed {

int call_from_debug_tu(int x) noexcept { return noembed_calc(x) + 100; }

} // namespace modrule::noembed
