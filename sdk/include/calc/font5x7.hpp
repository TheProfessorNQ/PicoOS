#ifndef CALC_FONT5X7_HPP
#define CALC_FONT5X7_HPP

#include <calc/font_symbols.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::font5x7 {

inline constexpr std::uint32_t glyph_width = 5U;
inline constexpr std::uint32_t glyph_height = 7U;
inline constexpr std::uint32_t character_advance = 6U;
inline constexpr std::uint32_t line_advance = 8U;
inline constexpr std::uint32_t replacement_character = 0xFFFDU;
using Glyph = std::array<std::uint8_t, glyph_height>;

struct DecodeResult {
    std::uint32_t codepoint{replacement_character};
    std::size_t bytes{1U};
    bool valid{};
};

[[nodiscard]] constexpr DecodeResult decode_utf8(const char* text, const std::size_t length) {
    if (text == nullptr || length == 0U) return {replacement_character, 0U, false};
    const auto first = static_cast<std::uint8_t>(text[0]);
    if (first < 0x80U) return {first, 1U, true};
    std::size_t count{};
    std::uint32_t value{};
    std::uint32_t minimum{};
    if (first >= 0xC2U && first <= 0xDFU) {
        count = 2U; value = first & 0x1FU; minimum = 0x80U;
    } else if (first >= 0xE0U && first <= 0xEFU) {
        count = 3U; value = first & 0x0FU; minimum = 0x800U;
    } else if (first >= 0xF0U && first <= 0xF4U) {
        count = 4U; value = first & 0x07U; minimum = 0x10000U;
    } else {
        return {replacement_character, 1U, false};
    }
    if (length < count) return {replacement_character, 1U, false};
    for (std::size_t index = 1U; index < count; ++index) {
        const auto byte = static_cast<std::uint8_t>(text[index]);
        if ((byte & 0xC0U) != 0x80U) return {replacement_character, 1U, false};
        value = (value << 6U) | (byte & 0x3FU);
    }
    if (value < minimum || value > 0x10FFFFU || (value >= 0xD800U && value <= 0xDFFFU))
        return {replacement_character, 1U, false};
    return {value, count, true};
}

[[nodiscard]] constexpr std::size_t encode_utf8(const std::uint32_t codepoint,
                                                 char (&output)[5]) {
    if (codepoint <= 0x7FU) {
        output[0] = static_cast<char>(codepoint); output[1] = '\0'; return 1U;
    }
    if (codepoint <= 0x7FFU) {
        output[0] = static_cast<char>(0xC0U | (codepoint >> 6U));
        output[1] = static_cast<char>(0x80U | (codepoint & 0x3FU)); output[2] = '\0'; return 2U;
    }
    if (codepoint <= 0xFFFFU && !(codepoint >= 0xD800U && codepoint <= 0xDFFFU)) {
        output[0] = static_cast<char>(0xE0U | (codepoint >> 12U));
        output[1] = static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3FU));
        output[2] = static_cast<char>(0x80U | (codepoint & 0x3FU)); output[3] = '\0'; return 3U;
    }
    if (codepoint <= 0x10FFFFU) {
        output[0] = static_cast<char>(0xF0U | (codepoint >> 18U));
        output[1] = static_cast<char>(0x80U | ((codepoint >> 12U) & 0x3FU));
        output[2] = static_cast<char>(0x80U | ((codepoint >> 6U) & 0x3FU));
        output[3] = static_cast<char>(0x80U | (codepoint & 0x3FU)); output[4] = '\0'; return 4U;
    }
    return encode_utf8(replacement_character, output);
}

[[nodiscard]] constexpr std::size_t byte_count_for_glyphs(const char* text,
                                                           const std::size_t length,
                                                           const std::size_t glyphs) {
    std::size_t offset{};
    for (std::size_t count = 0U; offset < length && count < glyphs; ++count) {
        const auto decoded = decode_utf8(text + offset, length - offset);
        offset += decoded.bytes == 0U ? 1U : decoded.bytes;
    }
    return offset;
}

[[nodiscard]] constexpr bool supported(const std::uint32_t codepoint) {
    if (codepoint >= 0x20U && codepoint <= 0x7EU) return true;
    if (codepoint == replacement_character) return true;
    for (const auto& symbol : font_symbols::catalog)
        if (symbol.codepoint == codepoint) return true;
    return false;
}

[[nodiscard]] constexpr Glyph glyph(const std::uint32_t c) {
    switch (c) {
        case 'A': return {14,17,17,31,17,17,17}; case 'B': return {30,17,17,30,17,17,30};
        case 'C': return {14,17,16,16,16,17,14}; case 'D': return {30,17,17,17,17,17,30};
        case 'E': return {31,16,16,30,16,16,31}; case 'F': return {31,16,16,30,16,16,16};
        case 'G': return {14,17,16,23,17,17,15}; case 'H': return {17,17,17,31,17,17,17};
        case 'I': return {31,4,4,4,4,4,31}; case 'J': return {7,2,2,2,18,18,12};
        case 'K': return {17,18,20,24,20,18,17}; case 'L': return {16,16,16,16,16,16,31};
        case 'M': return {17,27,21,21,17,17,17}; case 'N': return {17,25,21,19,17,17,17};
        case 'O': return {14,17,17,17,17,17,14}; case 'P': return {30,17,17,30,16,16,16};
        case 'Q': return {14,17,17,17,21,18,13}; case 'R': return {30,17,17,30,20,18,17};
        case 'S': return {15,16,16,14,1,1,30}; case 'T': return {31,4,4,4,4,4,4};
        case 'U': return {17,17,17,17,17,17,14}; case 'V': return {17,17,17,17,17,10,4};
        case 'W': return {17,17,17,21,21,21,10}; case 'X': return {17,17,10,4,10,17,17};
        case 'Y': return {17,17,10,4,4,4,4}; case 'Z': return {31,1,2,4,8,16,31};
        case 'a': return {0,0,14,1,15,17,15}; case 'b': return {16,16,30,17,17,17,30};
        case 'c': return {0,0,15,16,16,16,15}; case 'd': return {1,1,15,17,17,17,15};
        case 'e': return {0,0,14,17,31,16,14}; case 'f': return {6,9,8,28,8,8,8};
        case 'g': return {0,15,17,17,15,1,14}; case 'h': return {16,16,30,17,17,17,17};
        case 'i': return {4,0,12,4,4,4,14}; case 'j': return {2,0,6,2,2,18,12};
        case 'k': return {16,16,18,20,24,20,18}; case 'l': return {12,4,4,4,4,4,14};
        case 'm': return {0,0,26,21,21,17,17}; case 'n': return {0,0,30,17,17,17,17};
        case 'o': return {0,0,14,17,17,17,14}; case 'p': return {0,30,17,17,30,16,16};
        case 'q': return {0,15,17,17,15,1,1}; case 'r': return {0,0,22,25,16,16,16};
        case 's': return {0,0,15,16,14,1,30}; case 't': return {8,8,28,8,8,9,6};
        case 'u': return {0,0,17,17,17,19,13}; case 'v': return {0,0,17,17,17,10,4};
        case 'w': return {0,0,17,17,21,21,10}; case 'x': return {0,0,17,10,4,10,17};
        case 'y': return {0,17,17,17,15,1,14}; case 'z': return {0,0,31,2,4,8,31};
        case '0': return {14,17,19,21,25,17,14}; case '1': return {4,12,20,4,4,4,31};
        case '2': return {14,17,1,2,4,8,31}; case '3': return {30,1,1,14,1,1,30};
        case '4': return {2,6,10,18,31,2,2}; case '5': return {31,16,16,30,1,1,30};
        case '6': return {14,16,16,30,17,17,14}; case '7': return {31,1,2,4,8,8,8};
        case '8': return {14,17,17,14,17,17,14}; case '9': return {14,17,17,15,1,1,14};
        case ' ': return {}; case '!': return {4,4,4,4,4,0,4}; case '"': return {10,10,10,0,0,0,0};
        case '#': return {10,10,31,10,31,10,10}; case '$': return {4,15,20,14,5,30,4};
        case '%': return {25,25,2,4,8,19,19}; case '&': return {12,18,20,8,21,18,13};
        case '\'': return {4,4,8,0,0,0,0}; case '(': return {2,4,8,8,8,4,2};
        case ')': return {8,4,2,2,2,4,8}; case '*': return {0,17,10,31,10,17,0};
        case '+': return {0,4,4,31,4,4,0}; case ',': return {0,0,0,0,12,12,8};
        case '-': return {0,0,0,31,0,0,0}; case '.': return {0,0,0,0,0,12,12};
        case '/': return {1,2,2,4,8,8,16}; case ':': return {0,12,12,0,12,12,0};
        case ';': return {0,12,12,0,12,12,8}; case '<': return {2,4,8,16,8,4,2};
        case '=': return {0,0,31,0,31,0,0}; case '>': return {8,4,2,1,2,4,8};
        case '?': return {14,17,1,2,4,0,4}; case '@': return {14,17,23,21,23,16,15};
        case '[': return {14,8,8,8,8,8,14}; case '\\': return {16,8,8,4,2,2,1};
        case ']': return {14,2,2,2,2,2,14}; case '^': return {4,10,17,0,0,0,0};
        case '_': return {0,0,0,0,0,0,31}; case '`': return {8,4,2,0,0,0,0};
        case '{': return {2,4,4,8,4,4,2}; case '|': return {4,4,4,4,4,4,4};
        case '}': return {8,4,4,2,4,4,8}; case '~': return {0,0,8,21,2,0,0};

        case 0x00B0: return {6,9,9,6,0,0,0}; case 0x00B1: return {4,4,31,4,4,0,31};
        case 0x00D7: return {0,17,10,4,10,17,0}; case 0x00F7: return {0,4,0,31,0,4,0};
        case 0x00AC: return {0,0,31,1,1,0,0}; case 0x00B2: return {6,9,2,4,15,0,0};
        case 0x00B3: return {14,1,6,1,14,0,0}; case 0x00B5: return {0,0,17,17,19,29,16};
        case 0x00BC: return {17,18,4,9,19,7,1}; case 0x00BD: return {17,18,4,9,2,4,15};
        case 0x00BE: return {25,2,12,5,11,7,1};
        case 0x0393: return {31,16,16,16,16,16,16}; case 0x0394: return {4,10,10,17,17,31,0};
        case 0x0398: return {14,17,17,31,17,17,14}; case 0x039B: return {4,10,10,17,17,17,17};
        case 0x039E: return {31,0,14,0,14,0,31}; case 0x03A0: return {31,17,17,17,17,17,17};
        case 0x03A3: return {31,16,8,4,8,16,31}; case 0x03A6: return {4,14,21,21,14,4,4};
        case 0x03A8: return {17,17,17,10,4,4,4}; case 0x03A9: return {14,17,17,17,10,27,0};
        case 0x03B1: return {0,0,10,21,21,21,10}; case 0x03B2: return {12,18,18,28,18,18,28};
        case 0x03B3: return {0,0,17,10,4,4,4}; case 0x03B4: return {6,8,14,17,17,17,14};
        case 0x03B5: return {0,0,14,16,12,16,14}; case 0x03B8: return {14,17,17,31,17,17,14};
        case 0x03BB: return {8,4,4,10,10,17,17}; case 0x03BC: return {0,0,17,17,19,29,16};
        case 0x03C0: return {0,0,31,10,10,10,9}; case 0x03C1: return {0,0,14,17,17,30,16};
        case 0x03C3: return {0,0,15,20,18,17,14}; case 0x03C4: return {0,0,31,4,4,4,3};
        case 0x03C6: return {0,0,21,21,14,4,4}; case 0x03C7: return {0,17,10,4,10,17,1};
        case 0x03C8: return {0,17,17,21,14,4,4}; case 0x03C9: return {0,0,17,17,21,21,10};
        case 0x2013: return {0,0,0,14,0,0,0}; case 0x2014: case 0x2212: case 0x23E4: return {0,0,0,31,0,0,0};
        case 0x2018: return {4,4,2,0,0,0,0}; case 0x2019: case 0x2032: return {4,4,8,0,0,0,0};
        case 0x201C: return {10,10,5,0,0,0,0}; case 0x201D: case 0x2033: return {10,10,20,0,0,0,0};
        case 0x2022: return {0,0,14,31,31,14,0}; case 0x2026: return {0,0,0,0,0,21,21};
        case 0x2070: return {6,9,9,6,0,0,0}; case 0x207A: return {4,14,4,0,0,0,0};
        case 0x207B: return {0,14,0,0,0,0,0};
        case 0x2080: return {0,0,0,6,9,9,6}; case 0x2081: return {0,0,0,4,12,4,14};
        case 0x2082: return {0,0,0,14,2,4,14}; case 0x2083: return {0,0,0,14,2,2,14};
        case 0x2084: return {0,0,0,10,14,2,2}; case 0x2085: return {0,0,0,14,8,2,12};
        case 0x2086: return {0,0,0,6,8,14,14}; case 0x2087: return {0,0,0,14,2,4,4};
        case 0x2088: return {0,0,0,14,10,10,14}; case 0x2089: return {0,0,0,14,14,2,12};
        case 0x2103: return {6,9,6,14,16,16,14}; case 0x2109: return {6,9,6,31,16,28,16};
        case 0x212B: return {14,17,14,17,31,17,17};
        case 0x2190: return {0,4,8,31,8,4,0}; case 0x2191: return {4,14,21,4,4,4,0};
        case 0x2192: return {0,4,2,31,2,4,0}; case 0x2193: return {4,4,4,21,14,4,0};
        case 0x2194: return {0,10,17,31,17,10,0}; case 0x21A7: return {4,4,4,31,14,4,0};
        case 0x2202: return {6,9,2,14,17,17,14}; case 0x2206: return {4,10,17,17,31,0,0};
        case 0x2207: return {31,17,17,10,10,4,0}; case 0x2208: return {14,16,30,16,14,0,0};
        case 0x2209: return {17,2,14,22,14,8,17}; case 0x220F: return {31,10,10,10,10,10,0};
        case 0x2211: return {31,16,8,4,8,16,31}; case 0x2213: return {31,0,4,31,4,4,0};
        case 0x221A: return {1,2,2,20,8,8,16}; case 0x221B: return {7,1,2,20,8,8,16};
        case 0x221C: return {9,6,2,20,8,8,16}; case 0x221D: return {0,0,13,18,18,13,0};
        case 0x221E: return {0,0,10,21,21,10,0}; case 0x2220: return {0,0,1,2,4,8,31};
        case 0x2225: return {10,10,10,10,10,10,10}; case 0x2227: return {0,0,17,17,10,10,4};
        case 0x2228: return {4,10,10,17,17,0,0}; case 0x2229: return {14,17,17,17,17,0,0};
        case 0x222A: return {0,17,17,17,14,0,0}; case 0x222B: return {6,8,8,8,8,8,12};
        case 0x2248: return {0,10,21,0,10,21,0}; case 0x2260: return {1,2,31,4,31,8,16};
        case 0x2261: return {0,31,0,31,0,31,0}; case 0x2264: return {2,4,8,16,8,4,31};
        case 0x2265: return {8,4,2,1,2,4,31}; case 0x22C5: return {0,0,0,4,0,0,0};
        case 0x2300: return {1,14,19,21,25,14,16}; case 0x2312: return {0,0,14,17,0,0,0};
        case 0x2316: return {4,14,21,31,21,14,4}; case 0x232D: return {14,17,31,17,14,4,31};
        case 0x232E: return {14,17,17,14,4,14,4}; case 0x232F: return {17,10,4,10,17,0,31};
        case 0x2330: return {14,17,14,4,14,17,14}; case 0x2331: return {31,16,20,20,20,16,31};
        case 0x2332: return {16,24,20,18,20,24,16}; case 0x2334: return {17,17,31,17,14,0,0};
        case 0x2335: return {17,10,4,14,17,0,0}; case 0x23E5: return {0,0,31,17,31,0,0};
        case 0x24BB: return {14,21,20,28,20,21,14}; case 0x24C1: return {14,21,20,20,20,21,14};
        case 0x24C2: return {14,21,31,21,21,21,14}; case 0x24C5: return {14,29,21,29,17,17,14};
        case 0x24C8: return {14,29,20,14,5,29,14}; case 0x24C9: return {14,31,4,4,4,4,14};
        case 0x25A1: return {31,17,17,17,17,17,31}; case 0x25CB: return {14,17,17,17,17,17,14};
        case 0x25CE: return {14,17,21,27,21,17,14}; case 0x27C2: return {16,16,16,16,16,31,0};
        default: return {14,17,1,2,4,0,4};
    }
}

[[nodiscard]] constexpr Glyph glyph(const char character) {
    return glyph(static_cast<std::uint32_t>(static_cast<std::uint8_t>(character)));
}

}  // namespace calc::font5x7

#endif
