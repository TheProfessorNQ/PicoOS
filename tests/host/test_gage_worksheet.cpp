#include "gage_model.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string_view>

namespace {

using namespace picoos::gage;

void require(const bool condition) {
    if (!condition) std::abort();
}

Feature sample_slot() {
    Feature feature{};
    require(set_name(feature, "LOCATOR SLOT"));
    feature.part_type = PartType::inside;
    feature.shape = ShapeKind::slot;
    feature.pin_plan = PinPlan::both;
    feature.size_a_nm = 8'100'000;
    feature.size_b_nm = 10'100'000;
    feature.size_tolerance_a_nm = 50'000;
    feature.size_tolerance_b_nm = 100'000;
    feature.position_tolerance_nm = 200'000;
    feature.acceptance_tolerance_a_nm = 10'000;
    feature.acceptance_tolerance_b_nm = 20'000;
    return feature;
}

void test_parsing_and_formatting() {
    const ParsedSize slot = parse_size(" 8.1x10.1 ", LengthUnit::millimeter);
    require(static_cast<bool>(slot));
    require(slot.shape == ShapeKind::slot);
    require(slot.a_nm == 8'100'000);
    require(slot.b_nm == 10'100'000);

    const ParsedSize round = parse_size(".5000in", LengthUnit::millimeter);
    require(static_cast<bool>(round));
    require(round.shape == ShapeKind::round);
    require(round.a_nm == 12'700'000);
    require(!parse_size("8.1x", LengthUnit::millimeter));
    require(!parse_size("8x10x12", LengthUnit::millimeter));

    char text[32]{};
    require(format_size(slot.a_nm, slot.b_nm, slot.shape, LengthUnit::millimeter,
                        text, sizeof(text)));
    require(std::string_view(text) == "8.100X10.100");
    require(format_length(12'700'000, LengthUnit::inch, text, sizeof(text)));
    require(std::string_view(text) == "0.5000");
}

void test_generation_and_measurements() {
    Feature feature = sample_slot();
    require(element_count(feature) == 3U);

    const GeneratedElement stab = generate_element(feature, ElementKind::stab);
    require(stab.nominal_a_nm == 7'850'000);
    require(stab.nominal_b_nm == 9'800'000);
    const GeneratedElement go = generate_element(feature, ElementKind::go);
    require(go.nominal_a_nm == 8'050'000);
    require(go.nominal_b_nm == 10'000'000);
    const GeneratedElement no_go = generate_element(feature, ElementKind::no_go);
    require(no_go.nominal_a_nm == 8'150'000);
    require(no_go.nominal_b_nm == 10'200'000);

    Measurement& measured = feature.measurements[measurement_index(ElementKind::stab)];
    require(measurement_state(feature, ElementKind::stab) == MeasurementState::empty);
    measured.actual_a_nm = stab.nominal_a_nm + 9'000;
    measured.flags = measurement_has_a;
    require(measurement_state(feature, ElementKind::stab) == MeasurementState::empty);
    measured.actual_b_nm = stab.nominal_b_nm - 20'000;
    measured.flags = measurement_has_a | measurement_has_b;
    require(measurement_state(feature, ElementKind::stab) == MeasurementState::pass);
    measured.actual_a_nm += 2'000;
    require(measurement_state(feature, ElementKind::stab) == MeasurementState::fail);

    feature.part_type = PartType::outside;
    const GeneratedElement outside_stab = generate_element(feature, ElementKind::stab);
    require(outside_stab.nominal_a_nm == 8'350'000);
    require(outside_stab.nominal_b_nm == 10'400'000);
    require(generate_element(feature, ElementKind::go).nominal_a_nm == 8'150'000);
    require(generate_element(feature, ElementKind::no_go).nominal_a_nm == 8'050'000);
}

void test_auto_plan() {
    Feature feature = sample_slot();
    feature.pin_plan = PinPlan::automatic;
    require(resolved_plan(feature) == PinPlan::both);
    feature.size_tolerance_a_nm = 0;
    feature.size_tolerance_b_nm = 0;
    require(resolved_plan(feature) == PinPlan::stab);
    feature.position_tolerance_nm = 0;
    require(resolved_plan(feature) == PinPlan::go_nogo);
}

void test_document_and_csv() {
    Document document{};
    Worksheet* worksheet = add_worksheet(document, "JOB 4187", LengthUnit::millimeter);
    require(worksheet != nullptr);
    Feature feature = sample_slot();
    const GeneratedElement stab = generate_element(feature, ElementKind::stab);
    feature.measurements[0].actual_a_nm = stab.nominal_a_nm;
    feature.measurements[0].actual_b_nm = stab.nominal_b_nm;
    feature.measurements[0].flags = measurement_has_a | measurement_has_b;
    require(add_feature(*worksheet, feature) != nullptr);

    std::array<std::uint8_t, maximum_database_size> bytes{};
    std::size_t size{};
    require(encode_document(document, bytes, size));
    require(size > 32U);
    Document decoded{};
    require(decode_document(std::span<const std::uint8_t>(bytes.data(), size), decoded));
    require(decoded.worksheet_count == 1U);
    require(decoded.worksheets[0].name_text() == "JOB 4187");
    require(decoded.worksheets[0].feature_count == 1U);
    require(decoded.worksheets[0].features[0].name_text() == "LOCATOR SLOT");
    require(measurement_state(decoded.worksheets[0].features[0], ElementKind::stab) ==
            MeasurementState::pass);

    bytes[20] ^= 0x40U;
    require(!decode_document(std::span<const std::uint8_t>(bytes.data(), size), decoded));

    std::array<char, maximum_csv_size> csv{};
    std::size_t csv_size{};
    require(encode_csv(document.worksheets[0], csv, csv_size));
    const std::string_view csv_text(csv.data(), csv_size);
    require(csv_text.find("Worksheet,Feature") == 0U);
    require(csv_text.find("\"JOB 4187\",\"LOCATOR SLOT\",ID,SLOT,STAB") !=
            std::string_view::npos);
    require(csv_text.find(",PASS,MM\r\n") != std::string_view::npos);
}

}  // namespace

int main() {
    test_parsing_and_formatting();
    test_generation_and_measurements();
    test_auto_plan();
    test_document_and_csv();
    return 0;
}
