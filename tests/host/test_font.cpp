#include <calc/font5x7.hpp>
#include <calc/font_symbols.hpp>

#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
}

int main() {
    for (std::uint32_t codepoint = 0x20U; codepoint <= 0x7EU; ++codepoint)
        require(calc::font5x7::supported(codepoint), "printable ASCII is supported");
    require(calc::font5x7::glyph('a') != calc::font5x7::glyph('A'),
            "lowercase has its own glyphs");
    for (const auto& symbol : calc::font_symbols::catalog) {
        require(calc::font5x7::supported(symbol.codepoint), "catalog glyph is supported");
        char bytes[5]{};
        const auto size = calc::font5x7::encode_utf8(symbol.codepoint, bytes);
        const auto decoded = calc::font5x7::decode_utf8(bytes, size);
        require(decoded.valid && decoded.bytes == size && decoded.codepoint == symbol.codepoint,
                "catalog UTF-8 round trip");
    }
    constexpr char sample[] = {'A', static_cast<char>(0xC2), static_cast<char>(0xB1), 'B'};
    require(calc::font5x7::byte_count_for_glyphs(sample, sizeof(sample), 2U) == 3U,
            "UTF-8 fitting does not split a symbol");
    constexpr char overlong[] = {static_cast<char>(0xC0), static_cast<char>(0xAF)};
    const auto invalid = calc::font5x7::decode_utf8(overlong, sizeof(overlong));
    require(!invalid.valid && invalid.bytes == 1U, "invalid UTF-8 advances safely");
    require(calc::font5x7::supported(calc::font_symbols::position),
            "GD&T position is included");
    require(calc::font5x7::supported(calc::font_symbols::plus_minus),
            "plus-minus is included");
    std::cout << "font tests passed: " << calc::font_symbols::catalog.size()
              << " extended symbols\n";
    return 0;
}
