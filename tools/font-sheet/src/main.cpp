#include <calc/font5x7.hpp>
#include <calc/font_symbols.hpp>

#include <array>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace {

constexpr int width = 1280;
constexpr int columns = 10;
constexpr int card_width = 124;
constexpr int card_height = 88;
constexpr int gap = 4;

std::string escaped(const char* value) {
    std::string result;
    while (*value != '\0') {
        if (*value == '&') result += "&amp;";
        else if (*value == '<') result += "&lt;";
        else if (*value == '>') result += "&gt;";
        else result += *value;
        ++value;
    }
    return result;
}

std::string code(std::uint32_t value) {
    std::ostringstream stream;
    stream << "U+" << std::uppercase << std::hex << std::setfill('0')
           << std::setw(value > 0xFFFFU ? 6 : 4) << value;
    return stream.str();
}

void glyph(std::ostream& out, int x, int y, std::uint32_t codepoint) {
    constexpr int scale = 7;
    const auto rows = calc::font5x7::glyph(codepoint);
    for (std::size_t row = 0; row < rows.size(); ++row)
        for (std::uint32_t column = 0; column < calc::font5x7::glyph_width; ++column)
            if ((rows[row] & (1U << (calc::font5x7::glyph_width - 1U - column))) != 0U)
                out << "<rect class=\"pixel\" x=\"" << x + static_cast<int>(column) * scale
                    << "\" y=\"" << y + static_cast<int>(row) * scale
                    << "\" width=\"" << scale << "\" height=\"" << scale << "\"/>";
}

void card(std::ostream& out, int index, int y, std::uint32_t codepoint, const char* name) {
    const int x = 4 + (index % columns) * (card_width + gap);
    const int card_y = y + (index / columns) * (card_height + gap);
    out << "<g><rect class=\"tile\" x=\"" << x << "\" y=\"" << card_y
        << "\" width=\"" << card_width << "\" height=\"" << card_height << "\" rx=\"4\"/>";
    glyph(out, x + 10, card_y + 10, codepoint);
    out << "<text class=\"code\" x=\"" << x + 53 << "\" y=\"" << card_y + 27
        << "\">" << code(codepoint) << "</text>";
    std::string label = escaped(name);
    if (label.size() > 12U) label = label.substr(0U, 11U) + "…";
    out << "<text class=\"name\" x=\"" << x + 53 << "\" y=\"" << card_y + 49
        << "\">" << label << "</text></g>";
}

int section_height(int count) { return 42 + ((count + columns - 1) / columns) * (card_height + gap); }

int symbol_count(calc::font_symbols::Category category) {
    int count{};
    for (const auto& symbol : calc::font_symbols::catalog)
        if (symbol.category == category) ++count;
    return count;
}

int total_height() {
    int result = 72 + section_height(95);
    for (unsigned value = 0; value < 4U; ++value)
        result += section_height(symbol_count(static_cast<calc::font_symbols::Category>(value)));
    return result + 12;
}

void render(std::ostream& out, bool fragment) {
    const int height = total_height();
    if (!fragment) out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    if (fragment) out << "<div id=\"picoos-font-specimen\"><style>#picoos-font-specimen svg{width:100%;height:auto;display:block}</style>";
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " << width << ' ' << height
        << "\" role=\"img\" aria-label=\"Complete PicoOS 5 by 7 bitmap font specimen\">"
        << "<style>.sheet-bg{fill:var(--background,#08101c)}.tile{fill:var(--card,#182136);stroke:var(--border,#5a6984);stroke-width:1}.pixel{fill:var(--orange,#ff7008)}.title,.heading,.code,.name{fill:var(--foreground,#ebeff7);font-family:ui-monospace,monospace}.title{font-size:26px;font-weight:500}.heading{font-size:19px}.code{font-size:14px}.name{font-size:9px;fill:var(--muted-foreground,#97a3b8)}</style>"
        << "<rect class=\"sheet-bg\" width=\"100%\" height=\"100%\"/>"
        << "<text class=\"title\" x=\"8\" y=\"35\">PicoOS 5×7 font — complete specimen</text>"
        << "<text class=\"name\" x=\"8\" y=\"56\">Actual resident glyph bitmaps · orange pixels are the rendered 5×7 cells</text>";
    int y = 74;
    out << "<text class=\"heading\" x=\"8\" y=\"" << y + 22 << "\">PRINTABLE ASCII · uppercase, true lowercase, numerals, punctuation</text>";
    y += 42;
    for (int value = 0x20; value <= 0x7E; ++value) {
        std::array<char, 2> name{static_cast<char>(value), '\0'};
        if (value == 0x20) name = {'S', '\0'};
        card(out, value - 0x20, y, static_cast<std::uint32_t>(value), value == 0x20 ? "Space" : name.data());
    }
    y += ((95 + columns - 1) / columns) * (card_height + gap);
    for (unsigned category_value = 0; category_value < 4U; ++category_value) {
        const auto category = static_cast<calc::font_symbols::Category>(category_value);
        out << "<text class=\"heading\" x=\"8\" y=\"" << y + 22 << "\">"
            << escaped(calc::font_symbols::category_name(category)) << "</text>";
        y += 42;
        int index{};
        for (const auto& symbol : calc::font_symbols::catalog)
            if (symbol.category == category) card(out, index++, y, symbol.codepoint, symbol.name);
        y += ((index + columns - 1) / columns) * (card_height + gap);
    }
    out << "</svg>";
    if (fragment) out << "</div>";
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: picoos-font-sheet output.svg output.html\n";
        return 2;
    }
    std::ofstream svg(argv[1], std::ios::binary | std::ios::trunc);
    std::ofstream html(argv[2], std::ios::binary | std::ios::trunc);
    if (!svg || !html) return 1;
    render(svg, false);
    render(html, true);
    return svg && html ? 0 : 1;
}
