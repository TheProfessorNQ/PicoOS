#ifndef PICOOS_THERMAL_ADJUST_MODEL_HPP
#define PICOOS_THERMAL_ADJUST_MODEL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace picoos::thermal {

enum class LengthUnit : std::uint8_t { inch, millimeter };
enum class TemperatureUnit : std::uint8_t { fahrenheit, celsius };

struct Material {
    const char* name;
    double cte_um_per_m_c;
};

// Nominal room-temperature values. The UI always exposes the selected number
// and provides Custom for certificate- or supplier-specific coefficients.
inline constexpr std::array<Material, 10U> materials{{
    {"Custom", 11.5},
    {"Gage steel", 11.5},
    {"Aluminum", 23.1},
    {"304 stainless", 17.2},
    {"316 stainless", 16.0},
    {"Brass", 18.7},
    {"Copper", 16.6},
    {"Invar", 1.2},
    {"Tungsten carbide", 4.5},
    {"Fused silica", 0.5},
}};

enum class ParseError : std::uint8_t { none, empty, invalid, unit, range };

struct ParsedValue {
    ParseError error{ParseError::invalid};
    double value{};
};

namespace detail {

inline char upper(const char value) {
    return value >= 'a' && value <= 'z' ? static_cast<char>(value - ('a' - 'A')) : value;
}

inline bool space(const char value) { return value == ' ' || value == '\t'; }

inline void skip_spaces(const std::string_view text, std::size_t& position) {
    while (position < text.size() && space(text[position])) ++position;
}

inline ParsedValue number(const std::string_view text, std::size_t& position) {
    skip_spaces(text, position);
    if (position == text.size()) return {ParseError::empty, 0.0};
    bool negative{};
    if (text[position] == '+' || text[position] == '-') {
        negative = text[position] == '-';
        ++position;
    }
    bool any_digit{};
    double value{};
    while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
        any_digit = true;
        value = value * 10.0 + static_cast<double>(text[position++] - '0');
        if (value > 1.0e100) return {ParseError::range, 0.0};
    }
    if (position < text.size() && text[position] == '.') {
        ++position;
        double place = 0.1;
        while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
            any_digit = true;
            value += static_cast<double>(text[position++] - '0') * place;
            place *= 0.1;
        }
    }
    if (!any_digit) return {ParseError::invalid, 0.0};
    if (position < text.size() && (text[position] == 'e' || text[position] == 'E')) {
        ++position;
        bool exponent_negative{};
        if (position < text.size() && (text[position] == '+' || text[position] == '-')) {
            exponent_negative = text[position] == '-';
            ++position;
        }
        if (position == text.size() || text[position] < '0' || text[position] > '9')
            return {ParseError::invalid, 0.0};
        int exponent{};
        while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
            exponent = exponent * 10 + (text[position++] - '0');
            if (exponent > 100) return {ParseError::range, 0.0};
        }
        for (int count = 0; count < exponent; ++count)
            value = exponent_negative ? value / 10.0 : value * 10.0;
    }
    return {ParseError::none, negative ? -value : value};
}

inline std::string_view suffix(const std::string_view text, std::size_t& position) {
    skip_spaces(text, position);
    const std::size_t start = position;
    while (position < text.size() && !space(text[position])) ++position;
    const std::string_view result(text.data() + start, position - start);
    skip_spaces(text, position);
    return result;
}

inline bool equals(const std::string_view left, const std::string_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0U; index < left.size(); ++index)
        if (upper(left[index]) != upper(right[index])) return false;
    return true;
}

}  // namespace detail

inline ParsedValue parse_temperature(const std::string_view text,
                                     const TemperatureUnit default_unit) {
    std::size_t position{};
    ParsedValue parsed = detail::number(text, position);
    if (parsed.error != ParseError::none) return parsed;
    const std::string_view unit = detail::suffix(text, position);
    if (position != text.size()) return {ParseError::invalid, 0.0};
    TemperatureUnit selected = default_unit;
    if (!unit.empty()) {
        if (detail::equals(unit, "C") || detail::equals(unit, "°C"))
            selected = TemperatureUnit::celsius;
        else if (detail::equals(unit, "F") || detail::equals(unit, "°F"))
            selected = TemperatureUnit::fahrenheit;
        else return {ParseError::unit, 0.0};
    }
    const double celsius = selected == TemperatureUnit::fahrenheit
                               ? (parsed.value - 32.0) * (5.0 / 9.0) : parsed.value;
    if (celsius < -273.15 || celsius > 1000.0) return {ParseError::range, 0.0};
    return {ParseError::none, celsius};
}

inline ParsedValue parse_length(const std::string_view text, const LengthUnit default_unit) {
    std::size_t position{};
    ParsedValue parsed = detail::number(text, position);
    if (parsed.error != ParseError::none) return parsed;
    const std::string_view unit = detail::suffix(text, position);
    if (position != text.size()) return {ParseError::invalid, 0.0};
    LengthUnit selected = default_unit;
    if (!unit.empty()) {
        if (detail::equals(unit, "MM")) selected = LengthUnit::millimeter;
        else if (detail::equals(unit, "IN")) selected = LengthUnit::inch;
        else return {ParseError::unit, 0.0};
    }
    const double millimeters = selected == LengthUnit::inch ? parsed.value * 25.4 : parsed.value;
    if (millimeters <= 0.0 || millimeters > 1.0e9)
        return {ParseError::range, 0.0};
    return {ParseError::none, millimeters};
}

inline ParsedValue parse_cte(const std::string_view text) {
    std::size_t position{};
    ParsedValue parsed = detail::number(text, position);
    detail::skip_spaces(text, position);
    if (parsed.error != ParseError::none) return parsed;
    if (position != text.size()) return {ParseError::unit, 0.0};
    if (parsed.value < 0.0 || parsed.value > 1000.0)
        return {ParseError::range, 0.0};
    return parsed;
}

struct Correction {
    bool valid{};
    double adjusted_mm{};
    double correction_mm{};
    double instrument_correction_mm{};
    double uut_correction_mm{};
    double deviation_mm{};
};

inline Correction calculate(const double nominal_mm, const double measured_mm,
                            const double uut_cte, const double uut_temperature_c,
                            const double instrument_cte,
                            const double instrument_temperature_c) {
    if (nominal_mm <= 0.0 || measured_mm <= 0.0 || uut_cte < 0.0 ||
        instrument_cte < 0.0)
        return {};
    const double instrument = measured_mm * instrument_cte * 1.0e-6 *
                              (instrument_temperature_c - 20.0);
    const double uut = measured_mm * uut_cte * 1.0e-6 * (uut_temperature_c - 20.0);
    const double correction = instrument - uut;
    const double adjusted = measured_mm + correction;
    return {true, adjusted, correction, instrument, uut, adjusted - nominal_mm};
}

inline bool format_fixed(const double input, const std::uint32_t decimals,
                         char* const output, const std::size_t capacity,
                         const bool force_sign = false) {
    if (output == nullptr || capacity == 0U || decimals > 9U || input != input ||
        input < -1.0e12 || input > 1.0e12)
        return false;
    std::uint64_t factor = 1U;
    for (std::uint32_t index = 0U; index < decimals; ++index) factor *= 10U;
    const bool negative = input < 0.0;
    const double magnitude = negative ? -input : input;
    const auto scaled = static_cast<std::uint64_t>(magnitude * static_cast<double>(factor) + 0.5);
    const std::uint64_t whole = scaled / factor;
    std::uint64_t fraction = scaled % factor;

    char reverse[32]{};
    std::size_t count{};
    std::uint64_t remaining = whole;
    do {
        reverse[count++] = static_cast<char>('0' + remaining % 10U);
        remaining /= 10U;
    } while (remaining != 0U && count < sizeof(reverse));
    const std::size_t sign_count = negative || force_sign ? 1U : 0U;
    const std::size_t needed = sign_count + count + (decimals == 0U ? 0U : decimals + 1U) + 1U;
    if (needed > capacity) return false;
    std::size_t position{};
    if (negative) output[position++] = '-';
    else if (force_sign) output[position++] = '+';
    while (count > 0U) output[position++] = reverse[--count];
    if (decimals != 0U) {
        output[position++] = '.';
        std::uint64_t divisor = factor / 10U;
        for (std::uint32_t index = 0U; index < decimals; ++index) {
            output[position++] = static_cast<char>('0' + (fraction / divisor) % 10U);
            if (divisor > 1U) divisor /= 10U;
        }
    }
    output[position] = '\0';
    return true;
}

inline double display_length(const double millimeters, const LengthUnit unit) {
    return unit == LengthUnit::inch ? millimeters / 25.4 : millimeters;
}

inline double display_temperature(const double celsius, const TemperatureUnit unit) {
    return unit == TemperatureUnit::fahrenheit ? celsius * (9.0 / 5.0) + 32.0 : celsius;
}

}  // namespace picoos::thermal

#endif
