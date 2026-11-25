#ifndef CALC_FONT_SYMBOLS_HPP
#define CALC_FONT_SYMBOLS_HPP

#include <array>
#include <cstdint>

namespace calc::font_symbols {

enum class Category : std::uint8_t { metrology, mathematics, greek, technical };

struct SymbolInfo {
    std::uint32_t codepoint;
    Category category;
    const char* name;
};

inline constexpr std::uint32_t degree = 0x00B0U;
inline constexpr std::uint32_t plus_minus = 0x00B1U;
inline constexpr std::uint32_t micro = 0x00B5U;
inline constexpr std::uint32_t diameter = 0x2300U;
inline constexpr std::uint32_t position = 0x2316U;
inline constexpr std::uint32_t perpendicular = 0x27C2U;
inline constexpr std::uint32_t parallel = 0x2225U;

inline constexpr std::array catalog{
    SymbolInfo{0x00B0U, Category::metrology, "Degree"},
    SymbolInfo{0x00B1U, Category::metrology, "Plus-minus"},
    SymbolInfo{0x00B5U, Category::metrology, "Micro sign"},
    SymbolInfo{0x2032U, Category::metrology, "Prime / foot"},
    SymbolInfo{0x2033U, Category::metrology, "Double prime / inch"},
    SymbolInfo{0x21A7U, Category::metrology, "Depth"},
    SymbolInfo{0x2225U, Category::metrology, "Parallelism"},
    SymbolInfo{0x2300U, Category::metrology, "Diameter"},
    SymbolInfo{0x2312U, Category::metrology, "Profile of a line"},
    SymbolInfo{0x2316U, Category::metrology, "Position"},
    SymbolInfo{0x232DU, Category::metrology, "Cylindricity"},
    SymbolInfo{0x232EU, Category::metrology, "All-around profile"},
    SymbolInfo{0x232FU, Category::metrology, "Symmetry"},
    SymbolInfo{0x2330U, Category::metrology, "Total runout"},
    SymbolInfo{0x2331U, Category::metrology, "Dimension origin"},
    SymbolInfo{0x2332U, Category::metrology, "Conical taper"},
    SymbolInfo{0x2334U, Category::metrology, "Counterbore"},
    SymbolInfo{0x2335U, Category::metrology, "Countersink"},
    SymbolInfo{0x23E4U, Category::metrology, "Straightness"},
    SymbolInfo{0x23E5U, Category::metrology, "Flatness"},
    SymbolInfo{0x24BBU, Category::metrology, "Free state modifier"},
    SymbolInfo{0x24C1U, Category::metrology, "Least material condition"},
    SymbolInfo{0x24C2U, Category::metrology, "Maximum material condition"},
    SymbolInfo{0x24C5U, Category::metrology, "Projected tolerance zone"},
    SymbolInfo{0x24C8U, Category::metrology, "Regardless of feature size"},
    SymbolInfo{0x24C9U, Category::metrology, "Tangent plane"},
    SymbolInfo{0x25A1U, Category::metrology, "Square"},
    SymbolInfo{0x25CBU, Category::metrology, "Circularity"},
    SymbolInfo{0x25CEU, Category::metrology, "Concentricity"},
    SymbolInfo{0x27C2U, Category::metrology, "Perpendicularity"},

    SymbolInfo{0x00ACU, Category::mathematics, "Logical not"},
    SymbolInfo{0x00B2U, Category::mathematics, "Superscript two"},
    SymbolInfo{0x00B3U, Category::mathematics, "Superscript three"},
    SymbolInfo{0x00BCU, Category::mathematics, "One quarter"},
    SymbolInfo{0x00BDU, Category::mathematics, "One half"},
    SymbolInfo{0x00BEU, Category::mathematics, "Three quarters"},
    SymbolInfo{0x00D7U, Category::mathematics, "Multiplication"},
    SymbolInfo{0x00F7U, Category::mathematics, "Division"},
    SymbolInfo{0x2070U, Category::mathematics, "Superscript zero"},
    SymbolInfo{0x207AU, Category::mathematics, "Superscript plus"},
    SymbolInfo{0x207BU, Category::mathematics, "Superscript minus"},
    SymbolInfo{0x2080U, Category::mathematics, "Subscript zero"},
    SymbolInfo{0x2081U, Category::mathematics, "Subscript one"},
    SymbolInfo{0x2082U, Category::mathematics, "Subscript two"},
    SymbolInfo{0x2083U, Category::mathematics, "Subscript three"},
    SymbolInfo{0x2084U, Category::mathematics, "Subscript four"},
    SymbolInfo{0x2085U, Category::mathematics, "Subscript five"},
    SymbolInfo{0x2086U, Category::mathematics, "Subscript six"},
    SymbolInfo{0x2087U, Category::mathematics, "Subscript seven"},
    SymbolInfo{0x2088U, Category::mathematics, "Subscript eight"},
    SymbolInfo{0x2089U, Category::mathematics, "Subscript nine"},
    SymbolInfo{0x2190U, Category::mathematics, "Left arrow"},
    SymbolInfo{0x2191U, Category::mathematics, "Up arrow"},
    SymbolInfo{0x2192U, Category::mathematics, "Right arrow"},
    SymbolInfo{0x2193U, Category::mathematics, "Down arrow"},
    SymbolInfo{0x2194U, Category::mathematics, "Left-right arrow"},
    SymbolInfo{0x2202U, Category::mathematics, "Partial differential"},
    SymbolInfo{0x2206U, Category::mathematics, "Increment"},
    SymbolInfo{0x2207U, Category::mathematics, "Nabla"},
    SymbolInfo{0x2208U, Category::mathematics, "Element of"},
    SymbolInfo{0x2209U, Category::mathematics, "Not an element of"},
    SymbolInfo{0x220FU, Category::mathematics, "Product"},
    SymbolInfo{0x2211U, Category::mathematics, "Summation"},
    SymbolInfo{0x2212U, Category::mathematics, "Minus"},
    SymbolInfo{0x2213U, Category::mathematics, "Minus-plus"},
    SymbolInfo{0x221AU, Category::mathematics, "Square root"},
    SymbolInfo{0x221BU, Category::mathematics, "Cube root"},
    SymbolInfo{0x221CU, Category::mathematics, "Fourth root"},
    SymbolInfo{0x221DU, Category::mathematics, "Proportional to"},
    SymbolInfo{0x221EU, Category::mathematics, "Infinity"},
    SymbolInfo{0x2220U, Category::mathematics, "Angle"},
    SymbolInfo{0x2227U, Category::mathematics, "Logical and"},
    SymbolInfo{0x2228U, Category::mathematics, "Logical or"},
    SymbolInfo{0x2229U, Category::mathematics, "Intersection"},
    SymbolInfo{0x222AU, Category::mathematics, "Union"},
    SymbolInfo{0x222BU, Category::mathematics, "Integral"},
    SymbolInfo{0x2248U, Category::mathematics, "Approximately equal"},
    SymbolInfo{0x2260U, Category::mathematics, "Not equal"},
    SymbolInfo{0x2261U, Category::mathematics, "Identical to"},
    SymbolInfo{0x2264U, Category::mathematics, "Less than or equal"},
    SymbolInfo{0x2265U, Category::mathematics, "Greater than or equal"},
    SymbolInfo{0x22C5U, Category::mathematics, "Dot operator"},

    SymbolInfo{0x0393U, Category::greek, "Greek capital gamma"},
    SymbolInfo{0x0394U, Category::greek, "Greek capital delta"},
    SymbolInfo{0x0398U, Category::greek, "Greek capital theta"},
    SymbolInfo{0x039BU, Category::greek, "Greek capital lambda"},
    SymbolInfo{0x039EU, Category::greek, "Greek capital xi"},
    SymbolInfo{0x03A0U, Category::greek, "Greek capital pi"},
    SymbolInfo{0x03A3U, Category::greek, "Greek capital sigma"},
    SymbolInfo{0x03A6U, Category::greek, "Greek capital phi"},
    SymbolInfo{0x03A8U, Category::greek, "Greek capital psi"},
    SymbolInfo{0x03A9U, Category::greek, "Greek capital omega"},
    SymbolInfo{0x03B1U, Category::greek, "Greek small alpha"},
    SymbolInfo{0x03B2U, Category::greek, "Greek small beta"},
    SymbolInfo{0x03B3U, Category::greek, "Greek small gamma"},
    SymbolInfo{0x03B4U, Category::greek, "Greek small delta"},
    SymbolInfo{0x03B5U, Category::greek, "Greek small epsilon"},
    SymbolInfo{0x03B8U, Category::greek, "Greek small theta"},
    SymbolInfo{0x03BBU, Category::greek, "Greek small lambda"},
    SymbolInfo{0x03BCU, Category::greek, "Greek small mu"},
    SymbolInfo{0x03C0U, Category::greek, "Greek small pi"},
    SymbolInfo{0x03C1U, Category::greek, "Greek small rho"},
    SymbolInfo{0x03C3U, Category::greek, "Greek small sigma"},
    SymbolInfo{0x03C4U, Category::greek, "Greek small tau"},
    SymbolInfo{0x03C6U, Category::greek, "Greek small phi"},
    SymbolInfo{0x03C7U, Category::greek, "Greek small chi"},
    SymbolInfo{0x03C8U, Category::greek, "Greek small psi"},
    SymbolInfo{0x03C9U, Category::greek, "Greek small omega"},

    SymbolInfo{0x2013U, Category::technical, "En dash"},
    SymbolInfo{0x2014U, Category::technical, "Em dash"},
    SymbolInfo{0x2018U, Category::technical, "Left single quote"},
    SymbolInfo{0x2019U, Category::technical, "Right single quote"},
    SymbolInfo{0x201CU, Category::technical, "Left double quote"},
    SymbolInfo{0x201DU, Category::technical, "Right double quote"},
    SymbolInfo{0x2022U, Category::technical, "Bullet"},
    SymbolInfo{0x2026U, Category::technical, "Ellipsis"},
    SymbolInfo{0x2103U, Category::technical, "Degrees Celsius"},
    SymbolInfo{0x2109U, Category::technical, "Degrees Fahrenheit"},
    SymbolInfo{0x212BU, Category::technical, "Angstrom sign"},
    SymbolInfo{0xFFFDU, Category::technical, "Replacement character"},
};

[[nodiscard]] constexpr const char* category_name(const Category category) {
    switch (category) {
        case Category::metrology: return "METROLOGY / GD&T";
        case Category::mathematics: return "MATHEMATICS";
        case Category::greek: return "GREEK";
        case Category::technical: return "TECHNICAL";
    }
    return "UNKNOWN";
}

}  // namespace calc::font_symbols

#endif
