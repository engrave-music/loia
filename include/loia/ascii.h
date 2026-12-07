#pragma once

#include "loia/types.h"

namespace loia {

[[nodiscard]] constexpr bool is_ascii(char c) noexcept { return static_cast<unsigned char>(c) <= 0x7f; }

[[nodiscard]] constexpr bool is_ascii_space(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b == ' ' || (b >= '\t' && b <= '\r');
}

[[nodiscard]] constexpr bool is_ascii_digit(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b >= '0' && b <= '9';
}

[[nodiscard]] constexpr bool is_ascii_lower(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b >= 'a' && b <= 'z';
}

[[nodiscard]] constexpr bool is_ascii_upper(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b >= 'A' && b <= 'Z';
}

[[nodiscard]] constexpr bool is_ascii_alpha(char c) noexcept { return is_ascii_lower(c) || is_ascii_upper(c); }

[[nodiscard]] constexpr bool is_ascii_alnum(char c) noexcept { return is_ascii_alpha(c) || is_ascii_digit(c); }

[[nodiscard]] constexpr bool is_ascii_print(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b >= 0x20 && b <= 0x7e;
}

[[nodiscard]] constexpr bool is_ascii_graph(char c) noexcept { return c != ' ' && is_ascii_print(c); }

[[nodiscard]] constexpr bool is_ascii_punct(char c) noexcept { return is_ascii_graph(c) && !is_ascii_alnum(c); }

[[nodiscard]] constexpr bool is_ascii_cntrl(char c) noexcept {
    const auto b = static_cast<unsigned char>(c);
    return b < 0x20 || b == 0x7f;
}

[[nodiscard]] constexpr char to_ascii_lower(char c) noexcept { return is_ascii_upper(c) ? static_cast<char>(c + ('a' - 'A')) : c; }

[[nodiscard]] constexpr char to_ascii_upper(char c) noexcept { return is_ascii_lower(c) ? static_cast<char>(c - ('a' - 'A')) : c; }

[[nodiscard]] constexpr int ascii_hex_value(char c) noexcept {
    if (is_ascii_digit(c)) return c - '0';
    const auto b = static_cast<unsigned char>(to_ascii_lower(c));
    return b >= 'a' && b <= 'f' ? b - 'a' + 10 : -1;
}

[[nodiscard]] constexpr bool is_ascii_xdigit(char c) noexcept { return ascii_hex_value(c) >= 0; }

[[nodiscard]] constexpr bool ascii_iequal(const char *a, const char *b, usize n) noexcept {
    for (usize i = 0; i < n; ++i) {
        if (to_ascii_lower(a[i]) != to_ascii_lower(b[i])) return false;
    }
    return true;
}

} // namespace loia
