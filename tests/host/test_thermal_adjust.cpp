#include "thermal_model.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

bool near(const double left, const double right, const double tolerance = 1.0e-9) {
    const double difference = left > right ? left - right : right - left;
    return difference <= tolerance;
}

}  // namespace

int main() {
    using namespace picoos::thermal;

    auto value = parse_temperature("68", TemperatureUnit::fahrenheit);
    require(value.error == ParseError::none && near(value.value, 20.0),
            "configured Fahrenheit input converts to Celsius");
    value = parse_temperature(" 20 c ", TemperatureUnit::fahrenheit);
    require(value.error == ParseError::none && near(value.value, 20.0),
            "C suffix overrides Fahrenheit display units");
    value = parse_temperature("72.5F", TemperatureUnit::celsius);
    require(value.error == ParseError::none && near(value.value, 22.5),
            "F suffix overrides Celsius display units");
    value = parse_temperature("72.5°F", TemperatureUnit::celsius);
    require(value.error == ParseError::none && near(value.value, 22.5),
            "displayed degree-Fahrenheit suffix can be committed again");
    value = parse_temperature("20°C", TemperatureUnit::fahrenheit);
    require(value.error == ParseError::none && near(value.value, 20.0),
            "displayed degree-Celsius suffix can be committed again");
    require(parse_temperature("20 K", TemperatureUnit::celsius).error == ParseError::unit,
            "unsupported temperature unit is rejected");

    value = parse_length("1", LengthUnit::inch);
    require(value.error == ParseError::none && near(value.value, 25.4),
            "configured inch input converts to millimeters");
    value = parse_length("25.4mm", LengthUnit::inch);
    require(value.error == ParseError::none && near(value.value, 25.4),
            "mm suffix overrides inch display units");
    value = parse_length("1 IN", LengthUnit::millimeter);
    require(value.error == ParseError::none && near(value.value, 25.4),
            "IN suffix is case insensitive");
    require(parse_length("0mm", LengthUnit::millimeter).error == ParseError::range,
            "zero dimension is rejected");

    const Correction warm_uut = calculate(100.0, 100.035, 11.5, 23.0, 11.5, 20.0);
    require(warm_uut.valid && near(warm_uut.uut_correction_mm, 0.0034512075) &&
                near(warm_uut.correction_mm, -0.0034512075) &&
                near(warm_uut.adjusted_mm, 100.0315487925) &&
                near(warm_uut.deviation_mm, 0.0315487925),
            "warm UUT correction subtracts expansion from the reading");
    const Correction warm_instrument = calculate(100.0, 100.0, 11.5, 20.0, 11.5, 23.0);
    require(warm_instrument.valid && near(warm_instrument.correction_mm, 0.00345),
            "warm instrument correction enlarges a scale reading");
    require(!calculate(0.0, 100.0, 11.5, 20.0, 11.5, 20.0).valid,
            "calculation requires nominal and measured dimensions");
    const auto unequal = calculate(100.0, 200.0, 10.0, 25.0, 20.0, 22.0);
    const auto different_nominal = calculate(50.0, 200.0, 10.0, 25.0, 20.0, 22.0);
    require(unequal.valid && near(unequal.instrument_correction_mm, 0.008) &&
                near(unequal.uut_correction_mm, 0.010) &&
                near(unequal.adjusted_mm, 199.998) && near(unequal.deviation_mm, 99.998),
            "both expansion terms use the actual reading; deviation uses the adjusted result");
    require(near(different_nominal.correction_mm, unequal.correction_mm) &&
                near(different_nominal.adjusted_mm, unequal.adjusted_mm) &&
                near(different_nominal.deviation_mm, 149.998),
            "changing nominal only changes deviation");
    require(near(calculate(100, 99, 11.5, 20, 11.5, 20).deviation_mm, -1) &&
                near(calculate(100, 100, 11.5, 20, 11.5, 20).deviation_mm, 0),
            "negative and zero deviations retain their meaning at reference temperature");

    char text[32]{};
    require(format_fixed(-0.00345, 5U, text, sizeof(text), true) &&
                std::string(text) == "-0.00345",
            "signed fixed formatter preserves correction precision");
    require(format_fixed(1.0, 6U, text, sizeof(text)) &&
                std::string(text) == "1.000000",
            "fixed formatter pads measurement decimals");

    std::cout << "thermal adjustment tests passed\n";
    return 0;
}
