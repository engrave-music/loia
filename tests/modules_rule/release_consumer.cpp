import modrule.noembed;

namespace modrule::noembed {

int call_from_release_tu(int x) noexcept { return noembed_calc(x) + 200; }

} // namespace modrule::noembed
