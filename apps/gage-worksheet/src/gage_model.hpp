#ifndef PICOOS_GAGE_WORKSHEET_MODEL_HPP
#define PICOOS_GAGE_WORKSHEET_MODEL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

namespace picoos::gage {

inline constexpr std::size_t max_worksheets = 6U;
inline constexpr std::size_t max_features = 16U;
inline constexpr std::size_t max_name_bytes = 24U;
inline constexpr std::size_t maximum_database_size = 24U * 1024U;
inline constexpr std::size_t maximum_csv_size = 32U * 1024U;

inline constexpr std::int64_t nanometers_per_mm = 1'000'000LL;
inline constexpr std::int64_t nanometers_per_inch = 25'400'000LL;

enum class LengthUnit : std::uint8_t { millimeter = 0U, inch = 1U };
enum class PartType : std::uint8_t { inside = 0U, outside = 1U };
enum class ShapeKind : std::uint8_t { round = 0U, slot = 1U };
enum class PinPlan : std::uint8_t { automatic = 0U, stab = 1U, go_nogo = 2U, both = 3U };
enum class ElementKind : std::uint8_t { stab = 0U, go = 1U, no_go = 2U };
enum class MeasurementState : std::uint8_t { empty = 0U, pass = 1U, fail = 2U };
enum class ParseError : std::uint8_t { none, empty, invalid, overflow, non_positive };

inline constexpr std::uint8_t measurement_has_a = 1U << 0U;
inline constexpr std::uint8_t measurement_has_b = 1U << 1U;

struct Measurement {
    std::int64_t actual_a_nm{};
    std::int64_t actual_b_nm{};
    std::uint8_t flags{};
};

struct Feature {
    std::array<char, max_name_bytes> name{};
    std::uint8_t name_length{};
    PartType part_type{PartType::inside};
    ShapeKind shape{ShapeKind::round};
    PinPlan pin_plan{PinPlan::automatic};
    std::int64_t size_a_nm{};
    std::int64_t size_b_nm{};
    std::int64_t size_tolerance_a_nm{};
    std::int64_t size_tolerance_b_nm{};
    std::int64_t position_tolerance_nm{};
    std::int64_t acceptance_tolerance_a_nm{};
    std::int64_t acceptance_tolerance_b_nm{};
    std::array<Measurement, 3U> measurements{};

    [[nodiscard]] std::string_view name_text() const {
        return {name.data(), name_length};
    }
};

struct Worksheet {
    std::array<char, max_name_bytes> name{};
    std::uint8_t name_length{};
    LengthUnit unit{LengthUnit::millimeter};
    std::uint8_t feature_count{};
    std::array<Feature, max_features> features{};

    [[nodiscard]] std::string_view name_text() const {
        return {name.data(), name_length};
    }
};

struct Document {
    std::uint8_t worksheet_count{};
    std::array<Worksheet, max_worksheets> worksheets{};
};

struct ParsedLength {
    ParseError error{ParseError::none};
    std::int64_t nanometers{};
    explicit operator bool() const { return error == ParseError::none; }
};

struct ParsedSize {
    ParseError error{ParseError::none};
    ShapeKind shape{ShapeKind::round};
    std::int64_t a_nm{};
    std::int64_t b_nm{};
    explicit operator bool() const { return error == ParseError::none; }
};

struct GeneratedElement {
    ElementKind kind{ElementKind::stab};
    ShapeKind shape{ShapeKind::round};
    std::int64_t nominal_a_nm{};
    std::int64_t nominal_b_nm{};
    std::int64_t tolerance_a_nm{};
    std::int64_t tolerance_b_nm{};
};

namespace detail {

inline bool space(const char value) {
    return value == ' ' || value == '\t' || value == '\r' || value == '\n';
}

inline char lower(const char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
}

inline std::string_view trim(std::string_view value) {
    while (!value.empty() && space(value.front())) value.remove_prefix(1U);
    while (!value.empty() && space(value.back())) value.remove_suffix(1U);
    return value;
}

inline bool valid_name(const std::string_view value) {
    if (value.empty() || value.size() >= max_name_bytes) return false;
    for (const unsigned char character : value) {
        if (character < 0x20U || character > 0x7eU) return false;
    }
    return true;
}

inline bool assign_name(std::array<char, max_name_bytes>& destination,
                        std::uint8_t& destination_length, const std::string_view value) {
    const std::string_view cleaned = trim(value);
    if (!valid_name(cleaned)) return false;
    destination.fill('\0');
    for (std::size_t index = 0U; index < cleaned.size(); ++index)
        destination[index] = cleaned[index];
    destination_length = static_cast<std::uint8_t>(cleaned.size());
    return true;
}

inline std::uint64_t absolute_difference(const std::int64_t left, const std::int64_t right) {
    if (left >= right) return static_cast<std::uint64_t>(left - right);
    return static_cast<std::uint64_t>(right - left);
}

inline void put32(std::uint8_t* output, const std::uint32_t value) {
    for (std::size_t index = 0U; index < 4U; ++index)
        output[index] = static_cast<std::uint8_t>(value >> (index * 8U));
}

inline std::uint32_t get32(const std::uint8_t* input) {
    std::uint32_t value{};
    for (std::size_t index = 0U; index < 4U; ++index)
        value |= static_cast<std::uint32_t>(input[index]) << (index * 8U);
    return value;
}

inline void put64(std::uint8_t* output, const std::uint64_t value) {
    for (std::size_t index = 0U; index < 8U; ++index)
        output[index] = static_cast<std::uint8_t>(value >> (index * 8U));
}

inline std::uint64_t get64(const std::uint8_t* input) {
    std::uint64_t value{};
    for (std::size_t index = 0U; index < 8U; ++index)
        value |= static_cast<std::uint64_t>(input[index]) << (index * 8U);
    return value;
}

inline std::uint32_t crc32(const std::span<const std::uint8_t> bytes) {
    std::uint32_t crc = 0xffffffffU;
    for (const std::uint8_t byte : bytes) {
        crc ^= byte;
        for (std::uint32_t bit = 0U; bit < 8U; ++bit)
            crc = (crc >> 1U) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}

class Writer final {
public:
    explicit Writer(const std::span<std::uint8_t> output) : output_(output) {}

    bool byte(const std::uint8_t value) {
        if (position_ >= output_.size()) return fail();
        output_[position_++] = value;
        return true;
    }

    bool bytes(const void* source, const std::size_t count) {
        if (!good_ || source == nullptr || count > output_.size() - position_) return fail();
        const auto* input = static_cast<const std::uint8_t*>(source);
        for (std::size_t index = 0U; index < count; ++index) output_[position_ + index] = input[index];
        position_ += count;
        return true;
    }

    bool i64(const std::int64_t value) {
        std::array<std::uint8_t, 8U> encoded{};
        put64(encoded.data(), static_cast<std::uint64_t>(value));
        return bytes(encoded.data(), encoded.size());
    }

    [[nodiscard]] bool good() const { return good_; }
    [[nodiscard]] std::size_t size() const { return position_; }

private:
    bool fail() { good_ = false; return false; }
    std::span<std::uint8_t> output_;
    std::size_t position_{};
    bool good_{true};
};

class Reader final {
public:
    explicit Reader(const std::span<const std::uint8_t> input) : input_(input) {}

    std::uint8_t byte() {
        if (position_ >= input_.size()) { good_ = false; return 0U; }
        return input_[position_++];
    }

    bool bytes(void* destination, const std::size_t count) {
        if (!good_ || destination == nullptr || count > input_.size() - position_) {
            good_ = false;
            return false;
        }
        auto* output = static_cast<std::uint8_t*>(destination);
        for (std::size_t index = 0U; index < count; ++index) output[index] = input_[position_ + index];
        position_ += count;
        return true;
    }

    std::int64_t i64() {
        std::array<std::uint8_t, 8U> encoded{};
        if (!bytes(encoded.data(), encoded.size())) return 0;
        return static_cast<std::int64_t>(get64(encoded.data()));
    }

    [[nodiscard]] bool good() const { return good_; }
    [[nodiscard]] std::size_t position() const { return position_; }

private:
    std::span<const std::uint8_t> input_;
    std::size_t position_{};
    bool good_{true};
};

inline bool append_char(char* output, const std::size_t capacity, std::size_t& position,
                        const char value) {
    if (output == nullptr || position + 1U >= capacity) return false;
    output[position++] = value;
    output[position] = '\0';
    return true;
}

inline bool append_text(char* output, const std::size_t capacity, std::size_t& position,
                        const std::string_view value) {
    for (const char character : value)
        if (!append_char(output, capacity, position, character)) return false;
    return true;
}

inline bool append_unsigned(char* output, const std::size_t capacity, std::size_t& position,
                            std::uint64_t value, const std::size_t minimum_digits = 1U) {
    std::array<char, 24U> reversed{};
    std::size_t count{};
    do {
        reversed[count++] = static_cast<char>('0' + value % 10U);
        value /= 10U;
    } while (value != 0U && count < reversed.size());
    while (count < minimum_digits && count < reversed.size()) reversed[count++] = '0';
    while (count > 0U)
        if (!append_char(output, capacity, position, reversed[--count])) return false;
    return true;
}

class CsvWriter final {
public:
    explicit CsvWriter(const std::span<char> output) : output_(output) {
        if (!output_.empty()) output_[0] = '\0';
    }

    bool raw(const std::string_view value) {
        if (!good_ || value.size() > output_.size() - position_) return fail();
        for (const char character : value) output_[position_++] = character;
        return true;
    }

    bool quoted(const std::string_view value) {
        if (!raw("\"")) return false;
        for (const char character : value) {
            if (character == '"' && !raw("\"")) return false;
            if (!raw({&character, 1U})) return false;
        }
        return raw("\"");
    }

    bool comma() { return raw(","); }
    bool newline() { return raw("\r\n"); }
    [[nodiscard]] bool good() const { return good_; }
    [[nodiscard]] std::size_t size() const { return position_; }

private:
    bool fail() { good_ = false; return false; }
    std::span<char> output_;
    std::size_t position_{};
    bool good_{true};
};

}  // namespace detail

inline bool set_name(Feature& feature, const std::string_view value) {
    return detail::assign_name(feature.name, feature.name_length, value);
}

inline bool set_name(Worksheet& worksheet, const std::string_view value) {
    return detail::assign_name(worksheet.name, worksheet.name_length, value);
}

inline ParsedLength parse_length(const std::string_view source, const LengthUnit default_unit,
                                 const bool allow_negative = false,
                                 const bool require_positive = false) {
    std::string_view text = detail::trim(source);
    if (text.empty()) return {ParseError::empty, 0};
    bool negative{};
    if (text.front() == '+' || text.front() == '-') {
        negative = text.front() == '-';
        text.remove_prefix(1U);
        if (negative && !allow_negative) return {ParseError::invalid, 0};
    }
    if (text.empty()) return {ParseError::invalid, 0};

    std::uint64_t whole{};
    bool have_digit{};
    std::size_t position{};
    while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
        have_digit = true;
        const std::uint64_t digit = static_cast<std::uint64_t>(text[position++] - '0');
        if (whole > (std::numeric_limits<std::uint64_t>::max() - digit) / 10U)
            return {ParseError::overflow, 0};
        whole = whole * 10U + digit;
    }
    std::uint64_t fraction{};
    std::uint64_t denominator{1U};
    if (position < text.size() && text[position] == '.') {
        ++position;
        std::size_t digits{};
        while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
            have_digit = true;
            if (digits < 9U) {
                fraction = fraction * 10U + static_cast<std::uint64_t>(text[position] - '0');
                denominator *= 10U;
                ++digits;
            }
            ++position;
        }
    }
    if (!have_digit) return {ParseError::invalid, 0};

    while (position < text.size() && detail::space(text[position])) ++position;
    LengthUnit unit = default_unit;
    if (position < text.size()) {
        const std::string_view suffix = detail::trim(
            std::string_view(text.data() + position, text.size() - position));
        if (suffix.size() == 2U && detail::lower(suffix[0]) == 'm' &&
            detail::lower(suffix[1]) == 'm') unit = LengthUnit::millimeter;
        else if (suffix.size() == 2U && detail::lower(suffix[0]) == 'i' &&
                 detail::lower(suffix[1]) == 'n') unit = LengthUnit::inch;
        else return {ParseError::invalid, 0};
    }

    const std::uint64_t scale = static_cast<std::uint64_t>(
        unit == LengthUnit::inch ? nanometers_per_inch : nanometers_per_mm);
    if (whole > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) / scale)
        return {ParseError::overflow, 0};
    std::uint64_t value = whole * scale;
    if (fraction != 0U) {
        const std::uint64_t fraction_nm = (fraction * scale + denominator / 2U) / denominator;
        if (value > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) - fraction_nm)
            return {ParseError::overflow, 0};
        value += fraction_nm;
    }
    if (require_positive && value == 0U) return {ParseError::non_positive, 0};
    const std::int64_t signed_value = static_cast<std::int64_t>(value);
    return {ParseError::none, negative ? -signed_value : signed_value};
}

inline ParsedSize parse_size(const std::string_view source, const LengthUnit default_unit) {
    const std::string_view text = detail::trim(source);
    if (text.empty()) return {ParseError::empty, ShapeKind::round, 0, 0};
    std::size_t separator = std::string_view::npos;
    for (std::size_t index = 0U; index < text.size(); ++index) {
        if (text[index] == 'x' || text[index] == 'X') {
            if (separator != std::string_view::npos)
                return {ParseError::invalid, ShapeKind::round, 0, 0};
            separator = index;
        }
    }
    if (separator == std::string_view::npos) {
        const ParsedLength parsed = parse_length(text, default_unit, false, true);
        return {parsed.error, ShapeKind::round, parsed.nanometers, 0};
    }
    const ParsedLength a = parse_length(
        std::string_view(text.data(), separator), default_unit, false, true);
    if (!a) return {a.error, ShapeKind::slot, 0, 0};
    const ParsedLength b = parse_length(
        std::string_view(text.data() + separator + 1U, text.size() - separator - 1U),
        default_unit, false, true);
    if (!b) return {b.error, ShapeKind::slot, 0, 0};
    return {ParseError::none, ShapeKind::slot, a.nanometers, b.nanometers};
}

inline bool format_length(const std::int64_t nanometers, const LengthUnit unit,
                          char* output, const std::size_t capacity,
                          const bool force_sign = false) {
    if (output == nullptr || capacity == 0U) return false;
    output[0] = '\0';
    std::size_t position{};
    const bool negative = nanometers < 0;
    const std::uint64_t magnitude = negative
        ? static_cast<std::uint64_t>(-(nanometers + 1)) + 1U
        : static_cast<std::uint64_t>(nanometers);
    if (negative) {
        if (!detail::append_char(output, capacity, position, '-')) return false;
    } else if (force_sign) {
        if (!detail::append_char(output, capacity, position, '+')) return false;
    }
    const std::uint64_t scale = static_cast<std::uint64_t>(
        unit == LengthUnit::inch ? nanometers_per_inch : nanometers_per_mm);
    const std::size_t decimals = unit == LengthUnit::inch ? 4U : 3U;
    std::uint64_t decimal_scale{1U};
    for (std::size_t index = 0U; index < decimals; ++index) decimal_scale *= 10U;
    std::uint64_t whole = magnitude / scale;
    std::uint64_t fraction = ((magnitude % scale) * decimal_scale + scale / 2U) / scale;
    if (fraction == decimal_scale) {
        ++whole;
        fraction = 0U;
    }
    if (!detail::append_unsigned(output, capacity, position, whole) ||
        !detail::append_char(output, capacity, position, '.') ||
        !detail::append_unsigned(output, capacity, position, fraction, decimals))
        return false;
    return true;
}

inline bool format_size(const std::int64_t a_nm, const std::int64_t b_nm,
                        const ShapeKind shape, const LengthUnit unit,
                        char* output, const std::size_t capacity) {
    char a[32]{};
    char b[32]{};
    if (!format_length(a_nm, unit, a, sizeof(a))) return false;
    std::size_t position{};
    output[0] = '\0';
    if (!detail::append_text(output, capacity, position, a)) return false;
    if (shape == ShapeKind::slot) {
        if (!format_length(b_nm, unit, b, sizeof(b)) ||
            !detail::append_char(output, capacity, position, 'X') ||
            !detail::append_text(output, capacity, position, b)) return false;
    }
    return true;
}

inline PinPlan resolved_plan(const Feature& feature) {
    if (feature.pin_plan != PinPlan::automatic) return feature.pin_plan;
    const bool has_position = feature.position_tolerance_nm > 0;
    const bool has_size = feature.size_tolerance_a_nm > 0 ||
                          (feature.shape == ShapeKind::slot && feature.size_tolerance_b_nm > 0);
    if (has_position && has_size) return PinPlan::both;
    return has_position ? PinPlan::stab : PinPlan::go_nogo;
}

inline std::size_t element_count(const Feature& feature) {
    switch (resolved_plan(feature)) {
        case PinPlan::stab: return 1U;
        case PinPlan::go_nogo: return 2U;
        case PinPlan::both: return 3U;
        case PinPlan::automatic: break;
    }
    return 0U;
}

inline ElementKind element_kind_at(const Feature& feature, const std::size_t index) {
    const PinPlan plan = resolved_plan(feature);
    if (plan == PinPlan::stab) return ElementKind::stab;
    if (plan == PinPlan::go_nogo) return index == 0U ? ElementKind::go : ElementKind::no_go;
    return index == 0U ? ElementKind::stab : (index == 1U ? ElementKind::go : ElementKind::no_go);
}

inline std::size_t measurement_index(const ElementKind kind) {
    return static_cast<std::size_t>(kind);
}

inline GeneratedElement generate_element(const Feature& feature, const ElementKind kind) {
    GeneratedElement result{};
    result.kind = kind;
    result.shape = feature.shape;
    result.tolerance_a_nm = feature.acceptance_tolerance_a_nm;
    result.tolerance_b_nm = feature.shape == ShapeKind::slot
        ? feature.acceptance_tolerance_b_nm : 0;
    const std::int64_t low_a = feature.size_a_nm - feature.size_tolerance_a_nm;
    const std::int64_t high_a = feature.size_a_nm + feature.size_tolerance_a_nm;
    const std::int64_t low_b = feature.size_b_nm - feature.size_tolerance_b_nm;
    const std::int64_t high_b = feature.size_b_nm + feature.size_tolerance_b_nm;
    const bool inside = feature.part_type == PartType::inside;
    if (kind == ElementKind::stab) {
        result.nominal_a_nm = inside ? low_a - feature.position_tolerance_nm
                                     : high_a + feature.position_tolerance_nm;
        result.nominal_b_nm = inside ? low_b - feature.position_tolerance_nm
                                     : high_b + feature.position_tolerance_nm;
    } else if (kind == ElementKind::go) {
        result.nominal_a_nm = inside ? low_a : high_a;
        result.nominal_b_nm = inside ? low_b : high_b;
    } else {
        result.nominal_a_nm = inside ? high_a : low_a;
        result.nominal_b_nm = inside ? high_b : low_b;
    }
    if (feature.shape == ShapeKind::round) result.nominal_b_nm = 0;
    return result;
}

inline MeasurementState measurement_state(const Feature& feature, const ElementKind kind) {
    const Measurement& measurement = feature.measurements[measurement_index(kind)];
    const GeneratedElement element = generate_element(feature, kind);
    if ((measurement.flags & measurement_has_a) == 0U ||
        (feature.shape == ShapeKind::slot && (measurement.flags & measurement_has_b) == 0U))
        return MeasurementState::empty;
    const bool a_ok = detail::absolute_difference(measurement.actual_a_nm,
                                                   element.nominal_a_nm) <=
                      static_cast<std::uint64_t>(element.tolerance_a_nm);
    const bool b_ok = feature.shape == ShapeKind::round ||
                      detail::absolute_difference(measurement.actual_b_nm,
                                                  element.nominal_b_nm) <=
                      static_cast<std::uint64_t>(element.tolerance_b_nm);
    return a_ok && b_ok ? MeasurementState::pass : MeasurementState::fail;
}

inline Worksheet* add_worksheet(Document& document, const std::string_view name,
                                const LengthUnit unit) {
    if (document.worksheet_count >= document.worksheets.size()) return nullptr;
    Worksheet worksheet{};
    if (!set_name(worksheet, name)) return nullptr;
    worksheet.unit = unit;
    document.worksheets[document.worksheet_count] = worksheet;
    return &document.worksheets[document.worksheet_count++];
}

inline Feature* add_feature(Worksheet& worksheet, const Feature& feature) {
    if (worksheet.feature_count >= worksheet.features.size() ||
        feature.name_length == 0U || feature.size_a_nm <= 0 ||
        (feature.shape == ShapeKind::slot && feature.size_b_nm <= 0)) return nullptr;
    worksheet.features[worksheet.feature_count] = feature;
    return &worksheet.features[worksheet.feature_count++];
}

inline void remove_worksheet(Document& document, const std::size_t index) {
    if (index >= document.worksheet_count) return;
    for (std::size_t cursor = index + 1U; cursor < document.worksheet_count; ++cursor)
        document.worksheets[cursor - 1U] = document.worksheets[cursor];
    document.worksheets[--document.worksheet_count] = {};
}

inline void remove_feature(Worksheet& worksheet, const std::size_t index) {
    if (index >= worksheet.feature_count) return;
    for (std::size_t cursor = index + 1U; cursor < worksheet.feature_count; ++cursor)
        worksheet.features[cursor - 1U] = worksheet.features[cursor];
    worksheet.features[--worksheet.feature_count] = {};
}

inline std::size_t total_elements(const Worksheet& worksheet) {
    std::size_t count{};
    for (std::size_t index = 0U; index < worksheet.feature_count; ++index)
        count += element_count(worksheet.features[index]);
    return count;
}

inline bool element_by_flat_index(Worksheet& worksheet, std::size_t index,
                                  Feature*& feature, ElementKind& kind) {
    for (std::size_t feature_index = 0U; feature_index < worksheet.feature_count; ++feature_index) {
        Feature& candidate = worksheet.features[feature_index];
        const std::size_t count = element_count(candidate);
        if (index < count) {
            feature = &candidate;
            kind = element_kind_at(candidate, index);
            return true;
        }
        index -= count;
    }
    feature = nullptr;
    return false;
}

inline bool encode_document(const Document& document, const std::span<std::uint8_t> output,
                            std::size_t& output_size) {
    output_size = 0U;
    if (document.worksheet_count > document.worksheets.size() || output.size() < 12U) return false;
    detail::Writer writer(std::span<std::uint8_t>(output.data(), output.size() - 4U));
    constexpr std::array<std::uint8_t, 4U> magic{'G', 'W', 'S', '1'};
    writer.bytes(magic.data(), magic.size());
    writer.byte(1U);
    writer.byte(document.worksheet_count);
    writer.byte(0U);
    writer.byte(0U);
    for (std::size_t worksheet_index = 0U; worksheet_index < document.worksheet_count; ++worksheet_index) {
        const Worksheet& worksheet = document.worksheets[worksheet_index];
        if (!detail::valid_name(worksheet.name_text()) ||
            worksheet.feature_count > worksheet.features.size()) return false;
        writer.byte(worksheet.name_length);
        writer.bytes(worksheet.name.data(), worksheet.name.size());
        writer.byte(static_cast<std::uint8_t>(worksheet.unit));
        writer.byte(worksheet.feature_count);
        for (std::size_t feature_index = 0U; feature_index < worksheet.feature_count; ++feature_index) {
            const Feature& feature = worksheet.features[feature_index];
            if (!detail::valid_name(feature.name_text())) return false;
            writer.byte(feature.name_length);
            writer.bytes(feature.name.data(), feature.name.size());
            writer.byte(static_cast<std::uint8_t>(feature.part_type));
            writer.byte(static_cast<std::uint8_t>(feature.shape));
            writer.byte(static_cast<std::uint8_t>(feature.pin_plan));
            writer.i64(feature.size_a_nm);
            writer.i64(feature.size_b_nm);
            writer.i64(feature.size_tolerance_a_nm);
            writer.i64(feature.size_tolerance_b_nm);
            writer.i64(feature.position_tolerance_nm);
            writer.i64(feature.acceptance_tolerance_a_nm);
            writer.i64(feature.acceptance_tolerance_b_nm);
            for (const Measurement& measurement : feature.measurements) {
                writer.byte(measurement.flags);
                writer.i64(measurement.actual_a_nm);
                writer.i64(measurement.actual_b_nm);
            }
        }
    }
    if (!writer.good() || writer.size() + 4U > output.size()) return false;
    const std::uint32_t crc = detail::crc32(
        std::span<const std::uint8_t>(output.data(), writer.size()));
    detail::put32(output.data() + writer.size(), crc);
    output_size = writer.size() + 4U;
    return true;
}

inline bool decode_document(const std::span<const std::uint8_t> input, Document& document) {
    document = {};
    if (input.size() < 12U || input[0] != 'G' || input[1] != 'W' || input[2] != 'S' ||
        input[3] != '1' || input[4] != 1U) return false;
    const std::uint32_t expected = detail::get32(input.data() + input.size() - 4U);
    const std::span<const std::uint8_t> payload(input.data(), input.size() - 4U);
    if (detail::crc32(payload) != expected) return false;
    detail::Reader reader(payload);
    std::array<std::uint8_t, 4U> magic{};
    reader.bytes(magic.data(), magic.size());
    static_cast<void>(reader.byte());
    const std::uint8_t worksheet_count = reader.byte();
    static_cast<void>(reader.byte());
    static_cast<void>(reader.byte());
    if (worksheet_count > max_worksheets) return false;
    document.worksheet_count = worksheet_count;
    for (std::size_t worksheet_index = 0U; worksheet_index < worksheet_count; ++worksheet_index) {
        Worksheet& worksheet = document.worksheets[worksheet_index];
        worksheet.name_length = reader.byte();
        reader.bytes(worksheet.name.data(), worksheet.name.size());
        const std::uint8_t unit = reader.byte();
        worksheet.feature_count = reader.byte();
        if (worksheet.name_length >= worksheet.name.size() ||
            !detail::valid_name(worksheet.name_text()) || unit > 1U ||
            worksheet.feature_count > max_features) return false;
        worksheet.unit = static_cast<LengthUnit>(unit);
        for (std::size_t feature_index = 0U; feature_index < worksheet.feature_count; ++feature_index) {
            Feature& feature = worksheet.features[feature_index];
            feature.name_length = reader.byte();
            reader.bytes(feature.name.data(), feature.name.size());
            const std::uint8_t part_type = reader.byte();
            const std::uint8_t shape = reader.byte();
            const std::uint8_t plan = reader.byte();
            feature.size_a_nm = reader.i64();
            feature.size_b_nm = reader.i64();
            feature.size_tolerance_a_nm = reader.i64();
            feature.size_tolerance_b_nm = reader.i64();
            feature.position_tolerance_nm = reader.i64();
            feature.acceptance_tolerance_a_nm = reader.i64();
            feature.acceptance_tolerance_b_nm = reader.i64();
            for (Measurement& measurement : feature.measurements) {
                measurement.flags = reader.byte();
                measurement.actual_a_nm = reader.i64();
                measurement.actual_b_nm = reader.i64();
            }
            if (feature.name_length >= feature.name.size() ||
                !detail::valid_name(feature.name_text()) || part_type > 1U || shape > 1U ||
                plan > 3U || feature.size_a_nm <= 0 ||
                (shape == 1U && feature.size_b_nm <= 0) ||
                feature.size_tolerance_a_nm < 0 || feature.size_tolerance_b_nm < 0 ||
                feature.position_tolerance_nm < 0 || feature.acceptance_tolerance_a_nm < 0 ||
                feature.acceptance_tolerance_b_nm < 0) return false;
            feature.part_type = static_cast<PartType>(part_type);
            feature.shape = static_cast<ShapeKind>(shape);
            feature.pin_plan = static_cast<PinPlan>(plan);
        }
    }
    if (!reader.good() || reader.position() != input.size() - 4U) return false;
    return true;
}

inline std::string_view part_type_text(const PartType type) {
    return type == PartType::inside ? "ID" : "OD";
}

inline std::string_view shape_text(const ShapeKind shape) {
    return shape == ShapeKind::round ? "ROUND" : "SLOT";
}

inline std::string_view plan_text(const PinPlan plan) {
    switch (plan) {
        case PinPlan::automatic: return "AUTO";
        case PinPlan::stab: return "STAB";
        case PinPlan::go_nogo: return "GO-NOGO";
        case PinPlan::both: return "BOTH";
    }
    return "?";
}

inline std::string_view element_text(const ElementKind kind) {
    switch (kind) {
        case ElementKind::stab: return "STAB";
        case ElementKind::go: return "GO";
        case ElementKind::no_go: return "NO-GO";
    }
    return "?";
}

inline bool encode_csv(const Worksheet& worksheet, const std::span<char> output,
                       std::size_t& output_size) {
    output_size = 0U;
    detail::CsvWriter writer(output);
    if (!writer.raw("Worksheet,Feature,Part Type,Shape,Element,Part Diameter/Width,Part Length,") ||
        !writer.raw("Size Tol Diameter/Width (+/-),Size Tol Length (+/-),Position Tol,") ||
        !writer.raw("Generated Diameter/Width,Generated Length,") ||
        !writer.raw("Acceptance Tol Diameter/Width (+/-),Acceptance Tol Length (+/-),") ||
        !writer.raw("Actual Diameter/Width,Actual Length,Status,Units") || !writer.newline())
        return false;
    for (std::size_t feature_index = 0U; feature_index < worksheet.feature_count; ++feature_index) {
        const Feature& feature = worksheet.features[feature_index];
        for (std::size_t element_index = 0U; element_index < element_count(feature); ++element_index) {
            const ElementKind kind = element_kind_at(feature, element_index);
            const GeneratedElement element = generate_element(feature, kind);
            const Measurement& measurement = feature.measurements[measurement_index(kind)];
            const MeasurementState state = measurement_state(feature, kind);
            char values[12U][32U]{};
            format_length(feature.size_a_nm, worksheet.unit, values[0], sizeof(values[0]));
            if (feature.shape == ShapeKind::slot)
                format_length(feature.size_b_nm, worksheet.unit, values[1], sizeof(values[1]));
            format_length(feature.size_tolerance_a_nm, worksheet.unit, values[2], sizeof(values[2]));
            if (feature.shape == ShapeKind::slot)
                format_length(feature.size_tolerance_b_nm, worksheet.unit, values[3], sizeof(values[3]));
            format_length(feature.position_tolerance_nm, worksheet.unit, values[4], sizeof(values[4]));
            format_length(element.nominal_a_nm, worksheet.unit, values[5], sizeof(values[5]));
            if (feature.shape == ShapeKind::slot)
                format_length(element.nominal_b_nm, worksheet.unit, values[6], sizeof(values[6]));
            format_length(element.tolerance_a_nm, worksheet.unit, values[7], sizeof(values[7]));
            if (feature.shape == ShapeKind::slot)
                format_length(element.tolerance_b_nm, worksheet.unit, values[8], sizeof(values[8]));
            if ((measurement.flags & measurement_has_a) != 0U)
                format_length(measurement.actual_a_nm, worksheet.unit, values[9], sizeof(values[9]));
            if ((measurement.flags & measurement_has_b) != 0U)
                format_length(measurement.actual_b_nm, worksheet.unit, values[10], sizeof(values[10]));
            const std::string_view state_text = state == MeasurementState::empty ? "NOT ENTERED" :
                                                (state == MeasurementState::pass ? "PASS" : "FAIL");
            if (!writer.quoted(worksheet.name_text()) || !writer.comma() ||
                !writer.quoted(feature.name_text()) || !writer.comma() ||
                !writer.raw(part_type_text(feature.part_type)) || !writer.comma() ||
                !writer.raw(shape_text(feature.shape)) || !writer.comma() ||
                !writer.raw(element_text(kind)) || !writer.comma()) return false;
            for (std::size_t value_index = 0U; value_index < 11U; ++value_index) {
                if (!writer.raw(values[value_index]) || !writer.comma()) return false;
            }
            if (!writer.raw(state_text) || !writer.comma() ||
                !writer.raw(worksheet.unit == LengthUnit::inch ? "IN" : "MM") ||
                !writer.newline()) return false;
        }
    }
    if (!writer.good()) return false;
    output_size = writer.size();
    return true;
}

}  // namespace picoos::gage

#endif
