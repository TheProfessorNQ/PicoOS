#include "icon_reader.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>

namespace calc::capp {
namespace {

bool parse_hex(const std::string& text, std::uint32_t& value) {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value, 16);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

std::uint16_t rgb888_to_rgb565(const std::uint32_t color) {
    const std::uint32_t red = (color >> 16u) & 0xffu;
    const std::uint32_t green = (color >> 8u) & 0xffu;
    const std::uint32_t blue = color & 0xffu;
    return static_cast<std::uint16_t>(((red * 31u / 255u) << 11u) |
                                      ((green * 63u / 255u) << 5u) |
                                      (blue * 31u / 255u));
}

}  // namespace

bool read_picon(const std::string& path, IconV0& icon, std::string& error) {
    std::ifstream input(path);
    if (!input) {
        error = "could not open icon source";
        return false;
    }
    std::string line;
    if (!std::getline(input, line) || line != "PICOOS_ICON_V0") {
        error = "icon source must begin with PICOOS_ICON_V0";
        return false;
    }
    if (!std::getline(input, line) || (line != "transparent 0" && line != "opaque")) {
        error = "icon source must declare 'transparent 0' or 'opaque'";
        return false;
    }
    icon.transparent_index_zero = line == "transparent 0";
    if (!std::getline(input, line) || line != "palette") {
        error = "icon source is missing its palette marker";
        return false;
    }
    for (std::size_t index = 0; index < icon.palette.size(); ++index) {
        std::uint32_t color{};
        if (!std::getline(input, line) || line.size() != 6u || !parse_hex(line, color) ||
            color > 0xffffffu) {
            error = "icon palette must contain exactly 16 six-digit RGB colors";
            return false;
        }
        icon.palette[index] = rgb888_to_rgb565(color);
    }
    if (!std::getline(input, line) || line != "pixels") {
        error = "icon source is missing its pixels marker";
        return false;
    }
    for (std::size_t row = 0; row < 32u; ++row) {
        if (!std::getline(input, line) || line.size() != 32u) {
            error = "icon source must contain exactly 32 rows of 32 palette indexes";
            return false;
        }
        for (std::size_t column = 0; column < 32u; column += 2u) {
            const auto decode = [](const char value) -> int {
                if (value >= '0' && value <= '9') return value - '0';
                if (value >= 'A' && value <= 'F') return value - 'A' + 10;
                if (value >= 'a' && value <= 'f') return value - 'a' + 10;
                return -1;
            };
            const int left = decode(line[column]);
            const int right = decode(line[column + 1u]);
            if (left < 0 || right < 0) {
                error = "icon pixels may contain only hexadecimal palette indexes";
                return false;
            }
            icon.pixels[row * 16u + column / 2u] =
                static_cast<std::uint8_t>((static_cast<unsigned int>(left) << 4u) |
                                          static_cast<unsigned int>(right));
        }
    }
    while (std::getline(input, line)) {
        if (!line.empty()) {
            error = "icon source has trailing content";
            return false;
        }
    }
    return true;
}

}  // namespace calc::capp
