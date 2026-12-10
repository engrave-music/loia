export module modrule.intpart:pub;

export namespace modrule::intpart {
constexpr int pub_scale(int x) noexcept { return x * 2; }
int pub_only_impl(int x) noexcept;
} // namespace modrule::intpart
