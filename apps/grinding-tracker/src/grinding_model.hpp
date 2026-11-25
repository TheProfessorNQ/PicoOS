#ifndef PICOOS_GRINDING_TRACKER_MODEL_HPP
#define PICOOS_GRINDING_TRACKER_MODEL_HPP

#include <calc/font5x7.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace picoos::grinding {

constexpr std::size_t max_blocks = 8U;
constexpr std::size_t max_vertices = 12U;
constexpr std::size_t max_stations = 24U;
constexpr std::size_t max_name_length = 20U;
constexpr std::size_t max_point_name_length = 16U;
constexpr std::uint32_t projection_scale = 1'000'000U;
constexpr std::size_t maximum_database_size = 12U * 1024U;

enum class LengthUnit : std::uint8_t { inch = 0U, millimeter = 1U };
enum class ShapeKind : std::uint8_t { rectangle = 0U, polygon = 1U };
enum class PointKind : std::uint8_t { measured = 0U, theoretical = 1U };

struct Point {
    std::uint16_t x{};  // Normalized 0..1000 across the block drawing.
    std::uint16_t y{};
};

enum PointFlags : std::uint8_t {
    point_has_profile = 1U << 0U,
    point_has_dial = 1U << 1U,
};

struct GrindPoint {
    Point location{};
    PointKind kind{PointKind::measured};
    std::uint8_t flags{};
    std::int64_t profile_nm{};
    std::int64_t dial_nm{};
    std::uint32_t projection_factor{projection_scale};
    std::array<char, max_point_name_length> name{};
    std::uint8_t name_length{};

    [[nodiscard]] std::string_view name_text() const { return {name.data(), name_length}; }
};

struct Block {
    std::uint32_t id{};
    ShapeKind shape{ShapeKind::rectangle};
    std::array<char, max_name_length + 1U> name{};
    std::uint8_t name_length{};
    std::int64_t nominal_width_nm{};
    std::int64_t nominal_height_nm{};
    std::array<Point, max_vertices> vertices{};
    std::uint8_t vertex_count{};
    std::array<GrindPoint, max_stations> points{};
    std::uint8_t point_count{};

    [[nodiscard]] std::string_view name_text() const {
        return {name.data(), name_length};
    }

    bool set_name(const std::string_view value) {
        if (value.empty() || value.size() > max_name_length) return false;
        std::fill(name.begin(), name.end(), '\0');
        std::copy(value.begin(), value.end(), name.begin());
        name_length = static_cast<std::uint8_t>(value.size());
        return true;
    }
};

struct Document {
    LengthUnit unit{LengthUnit::inch};
    std::uint32_t next_id{1U};
    std::array<Block, max_blocks> blocks{};
    std::uint8_t block_count{};
};

enum class ParseError : std::uint8_t { none, empty, invalid, unit, range };

struct ParsedLength {
    ParseError error{ParseError::invalid};
    std::int64_t nanometers{};
};

namespace detail {

inline char upper(const char value) {
    return value >= 'a' && value <= 'z' ? static_cast<char>(value - ('a' - 'A')) : value;
}

inline bool is_space(const char value) { return value == ' ' || value == '\t'; }

inline void skip_spaces(const std::string_view text, std::size_t& position) {
    while (position < text.size() && is_space(text[position])) ++position;
}

inline bool equals_case_insensitive(const std::string_view left,
                                    const std::string_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0U; index < left.size(); ++index)
        if (upper(left[index]) != upper(right[index])) return false;
    return true;
}

inline std::uint32_t crc32(const std::span<const std::uint8_t> bytes) {
    std::uint32_t value = 0xffff'ffffU;
    for (std::size_t index = 0U; index < bytes.size(); ++index) {
        const std::uint8_t byte = index >= 20U && index < 24U ? 0U : bytes[index];
        value ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            value = (value >> 1U) ^ (0xedb8'8320U & (0U - (value & 1U)));
    }
    return ~value;
}

class Writer final {
public:
    explicit Writer(const std::span<std::uint8_t> output) : output_(output) {}

    [[nodiscard]] bool good() const { return good_; }
    [[nodiscard]] std::size_t size() const { return position_; }

    void u8(const std::uint8_t value) { bytes(&value, 1U); }
    void u16(const std::uint16_t value) {
        u8(static_cast<std::uint8_t>(value));
        u8(static_cast<std::uint8_t>(value >> 8U));
    }
    void u32(const std::uint32_t value) {
        for (std::size_t index = 0U; index < 4U; ++index)
            u8(static_cast<std::uint8_t>(value >> (index * 8U)));
    }
    void i64(const std::int64_t value) {
        const auto encoded = static_cast<std::uint64_t>(value);
        for (std::size_t index = 0U; index < 8U; ++index)
            u8(static_cast<std::uint8_t>(encoded >> (index * 8U)));
    }
    void bytes(const void* source, const std::size_t length) {
        if (!good_ || source == nullptr || length > output_.size() - position_) {
            good_ = false;
            return;
        }
        const auto* input = static_cast<const std::uint8_t*>(source);
        std::copy(input, input + length, output_.begin() + static_cast<std::ptrdiff_t>(position_));
        position_ += length;
    }
    void patch_u16(const std::size_t offset, const std::uint16_t value) {
        if (offset + 2U > output_.size()) { good_ = false; return; }
        output_[offset] = static_cast<std::uint8_t>(value);
        output_[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    }
    void patch_u32(const std::size_t offset, const std::uint32_t value) {
        if (offset + 4U > output_.size()) { good_ = false; return; }
        for (std::size_t index = 0U; index < 4U; ++index)
            output_[offset + index] = static_cast<std::uint8_t>(value >> (index * 8U));
    }

private:
    std::span<std::uint8_t> output_;
    std::size_t position_{};
    bool good_{true};
};

class Reader final {
public:
    explicit Reader(const std::span<const std::uint8_t> input) : input_(input) {}

    [[nodiscard]] bool good() const { return good_; }
    [[nodiscard]] std::size_t position() const { return position_; }

    std::uint8_t u8() {
        if (!need(1U)) return 0U;
        return input_[position_++];
    }
    std::uint16_t u16() {
        std::uint16_t value{};
        for (std::size_t index = 0U; index < 2U; ++index)
            value |= static_cast<std::uint16_t>(u8()) << (index * 8U);
        return value;
    }
    std::uint32_t u32() {
        std::uint32_t value{};
        for (std::size_t index = 0U; index < 4U; ++index)
            value |= static_cast<std::uint32_t>(u8()) << (index * 8U);
        return value;
    }
    std::int64_t i64() {
        std::uint64_t value{};
        for (std::size_t index = 0U; index < 8U; ++index)
            value |= static_cast<std::uint64_t>(u8()) << (index * 8U);
        return static_cast<std::int64_t>(value);
    }
    void bytes(void* destination, const std::size_t length) {
        if (destination == nullptr || !need(length)) return;
        auto* output = static_cast<std::uint8_t*>(destination);
        std::copy(input_.begin() + static_cast<std::ptrdiff_t>(position_),
                  input_.begin() + static_cast<std::ptrdiff_t>(position_ + length), output);
        position_ += length;
    }

private:
    bool need(const std::size_t length) {
        if (!good_ || length > input_.size() - position_) {
            good_ = false;
            return false;
        }
        return true;
    }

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

inline bool append_unsigned(char* output, const std::size_t capacity, std::size_t& position,
                            std::uint64_t value, const std::size_t minimum_digits = 1U) {
    char reversed[24]{};
    std::size_t count{};
    do {
        reversed[count++] = static_cast<char>('0' + value % 10U);
        value /= 10U;
    } while (value != 0U && count < sizeof(reversed));
    while (count < minimum_digits && count < sizeof(reversed)) reversed[count++] = '0';
    while (count > 0U)
        if (!append_char(output, capacity, position, reversed[--count])) return false;
    return true;
}

}  // namespace detail

inline std::uint32_t parse_projection_factor(const std::string_view text) {
    std::uint32_t whole{};
    std::uint32_t fraction{};
    unsigned decimals{};
    bool dot{};
    bool digit{};
    for (const char ch : text) {
        if (ch == '.' && !dot) {
            dot = true;
        } else if (ch >= '0' && ch <= '9') {
            digit = true;
            const auto value = static_cast<std::uint32_t>(ch - '0');
            if (dot) {
                if (++decimals > 6U) return 0U;
                fraction = fraction * 10U + value;
            } else {
                whole = whole * 10U + value;
                if (whole > 1U) return 0U;
            }
        } else {
            return 0U;
        }
    }
    if (!digit) return 0U;
    for (; decimals < 6U; ++decimals) fraction *= 10U;
    const auto factor = whole * projection_scale + fraction;
    return factor <= projection_scale ? factor : 0U;
}

inline void format_projection_factor(const std::uint32_t factor, char (&text)[9]) {
    std::size_t size{};
    if (factor == projection_scale) {
        detail::append_char(text, sizeof(text), size, '1');
        return;
    }
    detail::append_char(text, sizeof(text), size, '0');
    detail::append_char(text, sizeof(text), size, '.');
    detail::append_unsigned(text, sizeof(text), size, factor, 6U);
    while (size > 3U && text[size - 1U] == '0') text[--size] = '\0';
}

inline ParsedLength parse_length(const std::string_view text, const LengthUnit default_unit,
                                 const bool allow_negative = true) {
    std::size_t position{};
    detail::skip_spaces(text, position);
    if (position == text.size()) return {ParseError::empty, 0};
    bool negative{};
    if (text[position] == '+' || text[position] == '-') {
        negative = text[position] == '-';
        ++position;
    }
    if (negative && !allow_negative) return {ParseError::range, 0};
    bool any_digit{};
    std::uint64_t whole{};
    while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
        any_digit = true;
        if (whole > 1'000'000U) return {ParseError::range, 0};
        whole = whole * 10U + static_cast<std::uint64_t>(text[position++] - '0');
    }
    std::uint64_t fraction{};
    std::uint64_t divisor{1U};
    if (position < text.size() && text[position] == '.') {
        ++position;
        while (position < text.size() && text[position] >= '0' && text[position] <= '9') {
            any_digit = true;
            if (divisor <= 100'000'000U) {
                fraction = fraction * 10U + static_cast<std::uint64_t>(text[position] - '0');
                divisor *= 10U;
            }
            ++position;
        }
    }
    if (!any_digit) return {ParseError::invalid, 0};
    detail::skip_spaces(text, position);
    const std::size_t suffix_start = position;
    while (position < text.size() && !detail::is_space(text[position])) ++position;
    const std::string_view suffix(text.data() + suffix_start, position - suffix_start);
    detail::skip_spaces(text, position);
    if (position != text.size()) return {ParseError::invalid, 0};
    LengthUnit unit = default_unit;
    if (!suffix.empty()) {
        if (detail::equals_case_insensitive(suffix, "IN")) unit = LengthUnit::inch;
        else if (detail::equals_case_insensitive(suffix, "MM")) unit = LengthUnit::millimeter;
        else return {ParseError::unit, 0};
    }
    const std::uint64_t scale = unit == LengthUnit::inch ? 25'400'000U : 1'000'000U;
    if (whole > static_cast<std::uint64_t>(INT64_MAX) / scale)
        return {ParseError::range, 0};
    std::uint64_t magnitude = whole * scale;
    if (divisor > 1U) magnitude += (fraction * scale + divisor / 2U) / divisor;
    if (magnitude > static_cast<std::uint64_t>(INT64_MAX))
        return {ParseError::range, 0};
    const auto signed_value = static_cast<std::int64_t>(magnitude);
    return {ParseError::none, negative ? -signed_value : signed_value};
}

inline bool format_length(const std::int64_t nanometers, const LengthUnit unit,
                          char* output, const std::size_t capacity,
                          const bool force_sign = false) {
    if (output == nullptr || capacity == 0U) return false;
    output[0] = '\0';
    const bool negative = nanometers < 0;
    const std::uint64_t magnitude = negative
        ? static_cast<std::uint64_t>(-(nanometers + 1)) + 1U
        : static_cast<std::uint64_t>(nanometers);
    const std::uint64_t denominator = unit == LengthUnit::inch ? 25'400'000U : 1'000'000U;
    const std::uint64_t decimal_scale = unit == LengthUnit::inch ? 100'000U : 10'000U;
    if (magnitude > UINT64_MAX / decimal_scale) return false;
    const std::uint64_t rounded = (magnitude * decimal_scale + denominator / 2U) / denominator;
    std::size_t position{};
    if (negative) {
        if (!detail::append_char(output, capacity, position, '-')) return false;
    } else if (force_sign) {
        if (!detail::append_char(output, capacity, position, '+')) return false;
    }
    const std::uint64_t whole = rounded / decimal_scale;
    const std::uint64_t fraction = rounded % decimal_scale;
    if (!detail::append_unsigned(output, capacity, position, whole) ||
        !detail::append_char(output, capacity, position, '.') ||
        !detail::append_unsigned(output, capacity, position, fraction,
                                 unit == LengthUnit::inch ? 5U : 4U)) return false;
    return true;
}

inline Block* add_rectangle(Document& document, const std::string_view name,
                            const std::int64_t width_nm, const std::int64_t height_nm) {
    if (document.block_count >= max_blocks || width_nm <= 0 || height_nm <= 0) return nullptr;
    Block block{};
    block.id = document.next_id++;
    if (block.id == 0U) block.id = document.next_id++;
    block.shape = ShapeKind::rectangle;
    if (!block.set_name(name)) return nullptr;
    block.nominal_width_nm = width_nm;
    block.nominal_height_nm = height_nm;
    block.vertex_count = 4U;
    block.vertices[0] = {0U, 0U};
    block.vertices[1] = {1000U, 0U};
    block.vertices[2] = {1000U, 1000U};
    block.vertices[3] = {0U, 1000U};
    document.blocks[document.block_count] = block;
    return &document.blocks[document.block_count++];
}

inline Block* add_polygon(Document& document, const std::string_view name,
                          const std::span<const Point> vertices) {
    if (document.block_count >= max_blocks || vertices.size() < 3U ||
        vertices.size() > max_vertices) return nullptr;
    Block block{};
    block.id = document.next_id++;
    if (block.id == 0U) block.id = document.next_id++;
    block.shape = ShapeKind::polygon;
    if (!block.set_name(name)) return nullptr;
    block.vertex_count = static_cast<std::uint8_t>(vertices.size());
    for (std::size_t index = 0U; index < vertices.size(); ++index) {
        if (vertices[index].x > 1000U || vertices[index].y > 1000U) return nullptr;
        block.vertices[index] = vertices[index];
    }
    document.blocks[document.block_count] = block;
    return &document.blocks[document.block_count++];
}

inline bool remove_block(Document& document, const std::size_t index) {
    if (index >= document.block_count) return false;
    for (std::size_t next = index + 1U; next < document.block_count; ++next)
        document.blocks[next - 1U] = document.blocks[next];
    document.blocks[--document.block_count] = {};
    return true;
}

inline bool point_on_segment(const Point point, const Point a, const Point b) {
    const std::int64_t px = point.x;
    const std::int64_t py = point.y;
    const std::int64_t ax = a.x;
    const std::int64_t ay = a.y;
    const std::int64_t bx = b.x;
    const std::int64_t by = b.y;
    const std::int64_t cross = (px - ax) * (by - ay) - (py - ay) * (bx - ax);
    if (cross != 0) return false;
    return px >= std::min(ax, bx) && px <= std::max(ax, bx) &&
           py >= std::min(ay, by) && py <= std::max(ay, by);
}

inline bool point_inside_block(const Block& block, const Point point) {
    if (block.vertex_count < 3U || point.x > 1000U || point.y > 1000U) return false;
    bool inside{};
    for (std::size_t index = 0U; index < block.vertex_count; ++index) {
        const Point a = block.vertices[index];
        const Point b = block.vertices[(index + 1U) % block.vertex_count];
        if (point_on_segment(point, a, b)) return true;
        if ((a.y > point.y) != (b.y > point.y)) {
            const double intersection = static_cast<double>(static_cast<std::int32_t>(b.x) - a.x) *
                static_cast<double>(static_cast<std::int32_t>(point.y) - a.y) /
                static_cast<double>(static_cast<std::int32_t>(b.y) - a.y) + a.x;
            if (static_cast<double>(point.x) < intersection) inside = !inside;
        }
    }
    return inside;
}

inline bool valid_point_name(const std::string_view name) {
    if (name.empty() || name.size() > max_point_name_length ||
        name.front() == ' ' || name.back() == ' ') return false;
    for (std::size_t offset = 0; offset < name.size();) {
        const auto glyph = calc::font5x7::decode_utf8(name.data() + offset, name.size() - offset);
        if (!glyph.valid || glyph.codepoint < 0x20U ||
            !calc::font5x7::supported(glyph.codepoint)) return false;
        offset += glyph.bytes;
    }
    return true;
}

inline bool point_name_in_use(const Block& block, const std::size_t except,
                              const std::string_view name) {
    for (std::size_t index = 0; index < block.point_count; ++index)
        if (index != except && detail::equals_case_insensitive(block.points[index].name_text(),
                                                               name)) return true;
    return false;
}

inline void assign_point_name(GrindPoint& point, const std::string_view name) {
    std::copy(name.begin(), name.end(), point.name.begin());
    point.name_length = static_cast<std::uint8_t>(name.size());
}

inline void assign_default_point_name(Block& block, const std::size_t index) {
    for (std::size_t number = 1U; number <= max_stations; ++number) {
        char label[8]{"P"};
        std::size_t size{1};
        detail::append_unsigned(label, sizeof(label), size, number);
        const std::string_view name(label, size);
        if (!point_name_in_use(block, index, name)) {
            assign_point_name(block.points[index], name);
            return;
        }
    }
}

inline std::uint32_t average_actual_projection(const Block& block) {
    std::uint64_t sum{};
    std::uint32_t count{};
    for (const auto& point : std::span(block.points).first(block.point_count)) {
        if (point.kind != PointKind::measured) continue;
        sum += point.projection_factor;
        ++count;
    }
    // No measured factors yet: retain the explicit flat-surface default.
    return count == 0U ? projection_scale : static_cast<std::uint32_t>((sum + count / 2U) / count);
}

inline GrindPoint* add_point(Block& block, const Point location, const PointKind kind) {
    if (block.point_count >= max_stations || !point_inside_block(block, location))
        return nullptr;
    GrindPoint& point = block.points[block.point_count++];
    point = {};
    point.location = location;
    point.kind = kind;
    if (kind == PointKind::theoretical) point.projection_factor = average_actual_projection(block);
    assign_default_point_name(block, block.point_count - 1U);
    return &point;
}

enum class AddPointsResult { added, already_present, no_room, unsupported, invalid_inset };
enum class InsetLayout { corners, edges };

inline AddPointsResult add_named_points(Block& block, const std::array<Point, 4U>& locations,
                                        const std::array<std::string_view, 4U>& names,
                                        const PointKind kind) {
    if (std::any_of(locations.begin(), locations.end(), [&](const Point point) {
            return !point_inside_block(block, point);
        })) return AddPointsResult::unsupported;
    std::array<bool, 4U> missing{};
    std::size_t missing_count{};
    for (std::size_t corner = 0U; corner < missing.size(); ++corner) {
        const auto vertex = locations[corner];
        const auto points = std::span(block.points).first(block.point_count);
        missing[corner] = std::none_of(points.begin(), points.end(), [vertex,kind](const auto& point) {
            return point.kind == kind &&
                   point.location.x == vertex.x && point.location.y == vertex.y;
        });
        if (missing[corner]) ++missing_count;
    }
    if (missing_count == 0U) return AddPointsResult::already_present;
    if (missing_count > max_stations - block.point_count) return AddPointsResult::no_room;

    for (std::size_t corner = 0U; corner < missing.size(); ++corner) {
        if (!missing[corner]) continue;
        const std::size_t point_index = block.point_count;
        auto& point = *add_point(block, locations[corner], kind);
        if (point_name_in_use(block, point_index, names[corner]))
            assign_default_point_name(block, point_index);
        else
            assign_point_name(point, names[corner]);
    }
    return AddPointsResult::added;
}

inline AddPointsResult add_corner_points(Block& block) {
    if (block.shape != ShapeKind::rectangle || block.vertex_count != 4U)
        return AddPointsResult::unsupported;
    return add_named_points(block, {{{0,0},{1000,0},{1000,1000},{0,1000}}},
                            {"Top Left", "Top Right", "Bottom Right", "Bottom Left"},
                            PointKind::theoretical);
}

inline AddPointsResult add_inset_points(Block& block, const InsetLayout layout,
                                        const std::int64_t inset_nm, const PointKind kind) {
    if (block.shape != ShapeKind::rectangle || block.vertex_count != 4U ||
        block.nominal_width_nm <= 0 || block.nominal_height_nm <= 0)
        return AddPointsResult::unsupported;
    const auto width = block.nominal_width_nm, height = block.nominal_height_nm;
    if (inset_nm < 0 || inset_nm >= width || inset_nm >= height ||
        inset_nm >= width - inset_nm || inset_nm >= height - inset_nm)
        return AddPointsResult::invalid_inset;
    const auto dx = static_cast<std::uint16_t>(static_cast<double>(inset_nm) / static_cast<double>(width) * 1000.0 + 0.5);
    const auto dy = static_cast<std::uint16_t>(static_cast<double>(inset_nm) / static_cast<double>(height) * 1000.0 + 0.5);
    // Reject a distance lost to the normalized coordinate resolution, or one
    // that rounds to a collapsed set. Do not silently place points on the edge.
    if (dx >= 500U || dy >= 500U || (inset_nm > 0 && (dx == 0U || dy == 0U)))
        return AddPointsResult::invalid_inset;
    const auto right = static_cast<std::uint16_t>(1000U - dx);
    const auto bottom = static_cast<std::uint16_t>(1000U - dy);
    if (layout == InsetLayout::corners)
        return add_named_points(block, {{{dx,dy},{right,dy},{right,bottom},{dx,bottom}}},
                                {"Inset TL", "Inset TR", "Inset BR", "Inset BL"}, kind);
    return add_named_points(block, {{{500,dy},{right,500},{500,bottom},{dx,500}}},
                            {"Inset Top", "Inset Right", "Inset Bottom", "Inset Left"}, kind);
}

inline bool remove_point(Block& block, const std::size_t index) {
    if (index >= block.point_count) return false;
    for (std::size_t next = index + 1U; next < block.point_count; ++next)
        block.points[next - 1U] = block.points[next];
    block.points[--block.point_count] = {};
    return true;
}

struct BestFitPlane {
    bool valid{};
    double x_slope_nm{};
    double y_slope_nm{};
    double intercept_nm{};
    std::uint8_t sample_count{};
};

inline double absolute(const double value) { return value < 0.0 ? -value : value; }

struct LevelLine {
    Point start{};
    Point end{};
    bool visible{};
};

inline LevelLine center_level_line(const Block& block, const BestFitPlane& plane) {
    const double slope = std::max(absolute(plane.x_slope_nm), absolute(plane.y_slope_nm));
    // Half a nanometer per normalized unit is below the stored profile resolution.
    if (!plane.valid || slope <= 0.5 || block.vertex_count < 3U) return {};

    double center_x = 500.0;
    double center_y = 500.0;
    if (block.shape == ShapeKind::polygon) {
        // Area centroid from the outline's signed edge cross products.
        std::int64_t area_twice{}, moment_x{}, moment_y{};
        for (std::size_t i = 0U; i < block.vertex_count; ++i) {
            const Point a = block.vertices[i];
            const Point b = block.vertices[(i + 1U) % block.vertex_count];
            const auto cross = static_cast<std::int64_t>(a.x) * b.y -
                               static_cast<std::int64_t>(b.x) * a.y;
            area_twice += cross;
            moment_x += (a.x + b.x) * cross;
            moment_y += (a.y + b.y) * cross;
        }
        if (area_twice == 0) return {};
        const double divisor = 3.0 * static_cast<double>(area_twice);
        center_x = static_cast<double>(moment_x) / divisor;
        center_y = static_cast<double>(moment_y) / divisor;
        if (center_x < 0.0 || center_x > 1000.0 || center_y < 0.0 || center_y > 1000.0)
            return {};
    }

    // The direction is perpendicular to the profile gradient. Raster drawing
    // clips this viewport-width segment further to the block interior.
    const auto endpoint = [center_x, center_y](const double dx, const double dy) {
        double distance = 2000.0;
        if (dx != 0.0) distance = std::min(distance, ((dx < 0.0 ? 0.0 : 1000.0) - center_x) / dx);
        if (dy != 0.0) distance = std::min(distance, ((dy < 0.0 ? 0.0 : 1000.0) - center_y) / dy);
        const auto round_coordinate = [](const double value) {
            return static_cast<std::uint16_t>(std::clamp(value + 0.5, 0.0, 1000.0));
        };
        return Point{round_coordinate(center_x + distance * dx),
                     round_coordinate(center_y + distance * dy)};
    };
    const double dx = -plane.y_slope_nm / slope;
    const double dy = plane.x_slope_nm / slope;
    return {endpoint(dx, dy), endpoint(-dx, -dy), true};
}

inline BestFitPlane best_fit_plane(const Block& block) {
    // Coordinates are centered and normalized to roughly -1..1. An affine
    // coordinate change does not alter the fitted surface values, and this
    // keeps the normal equations well-conditioned for the small bounded set.
    double normal[3][4]{};
    std::uint8_t samples{};
    for (std::size_t index = 0U; index < block.point_count; ++index) {
        const GrindPoint& point = block.points[index];
        if (point.kind != PointKind::measured ||
            (point.flags & point_has_profile) == 0U) continue;
        const double x = (static_cast<double>(point.location.x) - 500.0) / 500.0;
        const double y = (static_cast<double>(point.location.y) - 500.0) / 500.0;
        const double z = static_cast<double>(point.profile_nm);
        const double row[3]{x, y, 1.0};
        for (std::size_t r = 0U; r < 3U; ++r) {
            for (std::size_t c = 0U; c < 3U; ++c) normal[r][c] += row[r] * row[c];
            normal[r][3] += row[r] * z;
        }
        ++samples;
    }
    if (samples < 3U) return {};
    for (std::size_t column = 0U; column < 3U; ++column) {
        std::size_t pivot = column;
        for (std::size_t row = column + 1U; row < 3U; ++row)
            if (absolute(normal[row][column]) > absolute(normal[pivot][column])) pivot = row;
        if (absolute(normal[pivot][column]) < 1.0e-10) return {};
        if (pivot != column)
            for (std::size_t item = column; item < 4U; ++item)
                std::swap(normal[column][item], normal[pivot][item]);
        const double divisor = normal[column][column];
        for (std::size_t item = column; item < 4U; ++item) normal[column][item] /= divisor;
        for (std::size_t row = 0U; row < 3U; ++row) {
            if (row == column) continue;
            const double factor = normal[row][column];
            for (std::size_t item = column; item < 4U; ++item)
                normal[row][item] -= factor * normal[column][item];
        }
    }
    return {true, normal[0][3], normal[1][3], normal[2][3], samples};
}

inline bool plane_profile(const BestFitPlane& plane, const Point location,
                          std::int64_t& profile_nm) {
    if (!plane.valid) return false;
    const double x = (static_cast<double>(location.x) - 500.0) / 500.0;
    const double y = (static_cast<double>(location.y) - 500.0) / 500.0;
    const double value = plane.x_slope_nm * x + plane.y_slope_nm * y + plane.intercept_nm;
    if (value > static_cast<double>(INT64_MAX) || value < static_cast<double>(INT64_MIN))
        return false;
    profile_nm = value >= 0.0 ? static_cast<std::int64_t>(value + 0.5)
                              : static_cast<std::int64_t>(value - 0.5);
    return true;
}

inline bool point_profile(const GrindPoint& point, const BestFitPlane& plane,
                          std::int64_t& profile_nm) {
    if (point.kind == PointKind::theoretical)
        return plane_profile(plane, point.location, profile_nm);
    if ((point.flags & point_has_profile) == 0U) return false;
    profile_nm = point.profile_nm;
    return true;
}

struct ProfileRow {
    std::size_t point_index{};
    std::int64_t profile_nm{};
    bool available{};
};

inline auto points_by_profile(const Block& block) {
    std::array<ProfileRow, max_stations> rows{};
    const auto plane = best_fit_plane(block);
    for (std::size_t index = 0; index < block.point_count; ++index) {
        ProfileRow row{index};
        row.available = point_profile(block.points[index], plane, row.profile_nm);
        std::size_t destination = index;
        while (destination > 0 && row.available &&
               (!rows[destination - 1].available ||
                row.profile_nm > rows[destination - 1].profile_nm)) {
            rows[destination] = rows[destination - 1];
            --destination;
        }
        rows[destination] = row;
    }
    return rows;
}

struct TargetSummary {
    std::uint8_t completed{};
    std::int64_t sum_nm{};

    [[nodiscard]] bool valid() const { return completed != 0U; }
    [[nodiscard]] std::int64_t average_nm() const {
        if (completed == 0U) return 0;
        const auto remainder = (sum_nm % completed) * 2;
        return sum_nm / completed + (remainder >= completed ? 1 : 0) -
               (remainder <= -static_cast<std::int64_t>(completed) ? 1 : 0);
    }
};

inline bool project_profile(const std::int64_t profile, const std::uint32_t factor,
                            std::int64_t& projected) {
    if (factor == 0U || factor > projection_scale) return false;
    if (factor == projection_scale) {
        projected = profile;
        return true;
    }
    const bool negative = profile < 0;
    const auto magnitude = negative ? static_cast<std::uint64_t>(-(profile + 1)) + 1U
                                    : static_cast<std::uint64_t>(profile);
    const auto whole = magnitude / factor;
    const auto fraction = ((magnitude % factor) * projection_scale + factor / 2U) / factor;
    const auto limit = static_cast<std::uint64_t>(INT64_MAX) + (negative ? 1U : 0U);
    if (whole > (limit - fraction) / projection_scale) return false;
    const auto rounded = whole * projection_scale + fraction;
    if (negative && rounded == limit) projected = INT64_MIN;
    else projected = static_cast<std::int64_t>(rounded) * (negative ? -1 : 1);
    return true;
}

inline bool point_target(const GrindPoint& point, const BestFitPlane& plane,
                         std::int64_t& target_nm) {
    if ((point.flags & point_has_dial) == 0U) return false;
    std::int64_t profile_nm{};
    if (!point_profile(point, plane, profile_nm) ||
        !project_profile(profile_nm, point.projection_factor, profile_nm)) return false;
    if ((profile_nm > 0 && point.dial_nm > INT64_MAX - profile_nm) ||
        (profile_nm < 0 && point.dial_nm < INT64_MIN - profile_nm))
        return false;
    target_nm = point.dial_nm + profile_nm;
    return true;
}

inline TargetSummary target_summary(const Block& block) {
    TargetSummary summary{};
    const BestFitPlane plane = best_fit_plane(block);
    for (std::size_t index = 0U; index < block.point_count; ++index) {
        std::int64_t target{};
        if (!point_target(block.points[index], plane, target)) continue;
        if ((target > 0 && summary.sum_nm > INT64_MAX - target) ||
            (target < 0 && summary.sum_nm < INT64_MIN - target)) continue;
        summary.sum_nm += target;
        ++summary.completed;
    }
    return summary;
}

inline bool encode_document(const Document& document, const std::span<std::uint8_t> output,
                            std::size_t& encoded_size) {
    encoded_size = 0U;
    if (document.block_count > max_blocks || output.size() < 24U) return false;
    std::fill(output.begin(), output.end(), std::uint8_t{0U});
    detail::Writer writer(output);
    constexpr std::array<std::uint8_t, 4U> magic{'G', 'R', 'N', 'D'};
    writer.bytes(magic.data(), magic.size());
    writer.u16(2U);
    writer.u16(0U);
    writer.u32(0U);  // File size, patched below.
    writer.u16(document.block_count);
    writer.u8(static_cast<std::uint8_t>(document.unit));
    writer.u8(0U);
    writer.u32(document.next_id);
    writer.u32(0U);  // CRC, patched below.
    for (std::size_t block_index = 0U; block_index < document.block_count; ++block_index) {
        const Block& block = document.blocks[block_index];
        if (block.vertex_count > max_vertices || block.point_count > max_stations ||
            block.name_length > max_name_length) return false;
        const std::size_t record_start = writer.size();
        writer.u16(0U);
        writer.u8(static_cast<std::uint8_t>(block.shape));
        writer.u8(block.vertex_count);
        writer.u8(block.point_count);
        writer.u8(block.name_length);
        writer.u16(0U);
        writer.u32(block.id);
        writer.i64(block.nominal_width_nm);
        writer.i64(block.nominal_height_nm);
        writer.bytes(block.name.data(), block.name_length);
        for (std::size_t index = 0U; index < block.vertex_count; ++index) {
            writer.u16(block.vertices[index].x);
            writer.u16(block.vertices[index].y);
        }
        for (std::size_t index = 0U; index < block.point_count; ++index) {
            const GrindPoint& point = block.points[index];
            if (point.name_length > max_point_name_length ||
                !valid_point_name(point.name_text()) ||
                point.projection_factor == 0U || point.projection_factor > projection_scale ||
                point_name_in_use(block, index, point.name_text())) return false;
            writer.u16(point.location.x);
            writer.u16(point.location.y);
            writer.u8(static_cast<std::uint8_t>(point.kind));
            writer.u8(point.flags);
            writer.u8(point.name_length); writer.u8(0U);
            writer.i64(point.profile_nm);
            writer.i64(point.dial_nm);
            writer.u32(point.projection_factor);
            writer.bytes(point.name.data(), point.name_length);
        }
        const std::size_t record_size = writer.size() - record_start;
        if (record_size > UINT16_MAX) return false;
        writer.patch_u16(record_start, static_cast<std::uint16_t>(record_size));
    }
    if (!writer.good() || writer.size() > maximum_database_size || writer.size() > UINT32_MAX)
        return false;
    encoded_size = writer.size();
    writer.patch_u32(8U, static_cast<std::uint32_t>(encoded_size));
    writer.patch_u32(20U, detail::crc32(output.first(encoded_size)));
    return writer.good();
}

inline bool decode_document(const std::span<const std::uint8_t> input, Document& document) {
    if (input.size() < 24U || input.size() > maximum_database_size) return false;
    detail::Reader reader(input);
    std::array<std::uint8_t, 4U> magic{};
    reader.bytes(magic.data(), magic.size());
    const std::uint16_t version = reader.u16();
    if (magic != std::array<std::uint8_t, 4U>{'G', 'R', 'N', 'D'} ||
        (version != 1U && version != 2U) || reader.u16() != 0U ||
        reader.u32() != input.size()) return false;
    const std::uint16_t block_count = reader.u16();
    const std::uint8_t unit = reader.u8();
    if (reader.u8() != 0U || block_count > max_blocks || unit > 1U) return false;
    Document decoded{};
    decoded.block_count = static_cast<std::uint8_t>(block_count);
    decoded.unit = static_cast<LengthUnit>(unit);
    decoded.next_id = reader.u32();
    const std::uint32_t stored_crc = reader.u32();
    if (!reader.good() || stored_crc != detail::crc32(input)) return false;
    std::uint32_t largest_id{};
    for (std::size_t block_index = 0U; block_index < block_count; ++block_index) {
        const std::size_t record_start = reader.position();
        const std::uint16_t record_size = reader.u16();
        if (record_size < 28U || record_size > input.size() - record_start) return false;
        Block block{};
        const std::uint8_t shape = reader.u8();
        block.vertex_count = reader.u8();
        block.point_count = reader.u8();
        block.name_length = reader.u8();
        if (reader.u16() != 0U || shape > 1U || block.vertex_count < 3U ||
            block.vertex_count > max_vertices || block.point_count > max_stations ||
            block.name_length == 0U || block.name_length > max_name_length) return false;
        block.shape = static_cast<ShapeKind>(shape);
        block.id = reader.u32();
        block.nominal_width_nm = reader.i64();
        block.nominal_height_nm = reader.i64();
        if (block.id == 0U || (block.shape == ShapeKind::rectangle &&
            (block.vertex_count != 4U || block.nominal_width_nm <= 0 ||
             block.nominal_height_nm <= 0))) return false;
        reader.bytes(block.name.data(), block.name_length);
        for (std::size_t index = 0U; index < block.name_length; ++index)
            if (static_cast<unsigned char>(block.name[index]) < 0x20U ||
                static_cast<unsigned char>(block.name[index]) > 0x7eU) return false;
        block.name[block.name_length] = '\0';
        for (std::size_t index = 0U; index < block.vertex_count; ++index) {
            block.vertices[index] = {reader.u16(), reader.u16()};
            if (block.vertices[index].x > 1000U || block.vertices[index].y > 1000U) return false;
        }
        for (std::size_t index = 0U; index < block.point_count; ++index) {
            GrindPoint& point = block.points[index];
            point.location = {reader.u16(), reader.u16()};
            const std::uint8_t kind = reader.u8();
            point.flags = reader.u8();
            point.name_length = reader.u8();
            if (reader.u8() != 0U || kind > 1U ||
                (version == 1U && point.name_length != 0U) ||
                point.name_length > max_point_name_length ||
                point.location.x > 1000U || point.location.y > 1000U ||
                (point.flags & ~(point_has_profile | point_has_dial)) != 0U) return false;
            point.kind = static_cast<PointKind>(kind);
            point.profile_nm = reader.i64();
            point.dial_nm = reader.i64();
            if (version == 1U) {
                assign_default_point_name(block, index);
            } else {
                point.projection_factor = reader.u32();
                if (point.projection_factor == 0U || point.projection_factor > projection_scale)
                    return false;
                reader.bytes(point.name.data(), point.name_length);
                if (!valid_point_name(point.name_text()) ||
                    point_name_in_use(block, index, point.name_text())) return false;
            }
        }
        if (!reader.good() || reader.position() != record_start + record_size) return false;
        decoded.blocks[block_index] = block;
        if (block.id > largest_id) largest_id = block.id;
    }
    if (!reader.good() || reader.position() != input.size()) return false;
    if (decoded.next_id == 0U || decoded.next_id <= largest_id) decoded.next_id = largest_id + 1U;
    document = decoded;
    return true;
}

}  // namespace picoos::grinding

#endif
