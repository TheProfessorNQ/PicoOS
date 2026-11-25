#include <calc/pcl5.hpp>

#include <calc/font5x7.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>

namespace calc::pcl5 {
namespace {

constexpr std::size_t maximum_text_bytes_per_call = 4'096U;
constexpr std::uint64_t maximum_diagonal_steps = 8'192U;
constexpr char escape = '\x1b';

bool white(const CalcColor color) {
    return (color & 0x00ff'ffffU) == 0x00ff'ffffU;
}

std::uint32_t page_code(const pdf::PageSize size) {
    if (size.width_points == pdf::letter.width_points &&
        size.height_points == pdf::letter.height_points) return 2U;
    if (size.width_points == pdf::legal.width_points &&
        size.height_points == pdf::legal.height_points) return 3U;
    if (size.width_points == pdf::a4.width_points &&
        size.height_points == pdf::a4.height_points) return 26U;
    return 0U;
}

}  // namespace

CalcResult Writer::begin(const pdf::Sink sink) {
    if (begun_ || sink.write == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    sink_ = sink;
    begun_ = true;
    result_ = CALC_OK;
    return write({&escape, 1U}) == CALC_OK ? write("E") : result_;
}

CalcResult Writer::begin_page(const pdf::PageSize size) {
    if (!begun_ || finished_ || page_open_) return CALC_ERROR_INVALID_STATE;
    if (result_ != CALC_OK) return result_;
    if (page_count_ >= pdf::maximum_pages) return fail(CALC_ERROR_NO_SPACE);
    const std::uint32_t code = page_code(size);
    if (code == 0U) return CALC_ERROR_UNSUPPORTED;
    page_size_ = size;
    CalcResult write_result = write({&escape, 1U});
    if (write_result != CALC_OK) return write_result;
    write_result = write("&l");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(code);
    if (write_result != CALC_OK) return write_result;
    write_result = write("A");
    if (write_result != CALC_OK) return write_result;
    write_result = write({&escape, 1U});
    if (write_result != CALC_OK) return write_result;
    write_result = write("&l0O");
    if (write_result != CALC_OK) return write_result;
    write_result = write({&escape, 1U});
    if (write_result != CALC_OK) return write_result;
    write_result = write("&l0E");
    if (write_result == CALC_OK) page_open_ = true;
    return write_result;
}

CalcResult Writer::fill_rectangle(const std::int32_t x, const std::int32_t y,
                                  const std::uint32_t width, const std::uint32_t height,
                                  const CalcColor color) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (width == 0U || height == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    return rectangle(x, y, width, height, white(color));
}

CalcResult Writer::stroke_rectangle(const std::int32_t x, const std::int32_t y,
                                    const std::uint32_t width, const std::uint32_t height,
                                    const std::uint32_t line_width, const CalcColor color) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (width == 0U || height == 0U || line_width == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    const std::uint32_t horizontal = std::min(line_width, height);
    const std::uint32_t vertical = std::min(line_width, width);
    const bool erase = white(color);
    CalcResult write_result = rectangle(x, y, width, horizontal, erase);
    if (write_result != CALC_OK) return write_result;
    if (height > horizontal) {
        write_result = rectangle(x, static_cast<std::int64_t>(y) + height - horizontal,
                                 width, horizontal, erase);
        if (write_result != CALC_OK) return write_result;
    }
    write_result = rectangle(x, y, vertical, height, erase);
    if (write_result != CALC_OK) return write_result;
    if (width > vertical)
        write_result = rectangle(static_cast<std::int64_t>(x) + width - vertical, y,
                                 vertical, height, erase);
    return write_result;
}

CalcResult Writer::line(const std::int32_t x1, const std::int32_t y1,
                        const std::int32_t x2, const std::int32_t y2,
                        const std::uint32_t line_width, const CalcColor color) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (line_width == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    const bool erase = white(color);
    const std::int64_t half = static_cast<std::int64_t>(line_width / 2U);
    if (y1 == y2) {
        const std::int64_t begin = std::min<std::int64_t>(x1, x2);
        const std::uint64_t length = static_cast<std::uint64_t>(
            std::max<std::int64_t>(x1, x2) - begin) + line_width;
        return rectangle(begin, static_cast<std::int64_t>(y1) - half,
                         length, line_width, erase);
    }
    if (x1 == x2) {
        const std::int64_t begin = std::min<std::int64_t>(y1, y2);
        const std::uint64_t length = static_cast<std::uint64_t>(
            std::max<std::int64_t>(y1, y2) - begin) + line_width;
        return rectangle(static_cast<std::int64_t>(x1) - half, begin,
                         line_width, length, erase);
    }

    const std::int64_t dx = std::llabs(static_cast<std::int64_t>(x2) - x1);
    const std::int64_t dy = std::llabs(static_cast<std::int64_t>(y2) - y1);
    if (static_cast<std::uint64_t>(std::max(dx, dy)) > maximum_diagonal_steps)
        return CALC_ERROR_NO_SPACE;
    const std::int64_t sx = x1 < x2 ? 1 : -1;
    const std::int64_t sy = y1 < y2 ? 1 : -1;
    std::int64_t x = x1;
    std::int64_t y = y1;
    std::int64_t error = dx - dy;
    for (;;) {
        const CalcResult write_result = rectangle(x - half, y - half,
                                                  line_width, line_width, erase);
        if (write_result != CALC_OK) return write_result;
        if (x == x2 && y == y2) break;
        const std::int64_t twice = error * 2;
        if (twice > -dy) { error -= dy; x += sx; }
        if (twice < dx) { error += dx; y += sy; }
    }
    return CALC_OK;
}

CalcResult Writer::text(const std::int32_t x, const std::int32_t y,
                        const std::string_view utf8, const std::uint32_t scale,
                        const CalcColor color) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (scale == 0U || scale > 64U || utf8.size() > maximum_text_bytes_per_call)
        return CALC_ERROR_INVALID_ARGUMENT;
    std::int64_t cursor_x = x;
    std::int64_t cursor_y = y;
    std::size_t offset{};
    while (offset < utf8.size()) {
        const auto decoded = font5x7::decode_utf8(utf8.data() + offset, utf8.size() - offset);
        const std::size_t consumed = decoded.bytes == 0U ? 1U : decoded.bytes;
        offset += std::min(consumed, utf8.size() - offset);
        if (decoded.valid && decoded.codepoint == '\r') continue;
        if (decoded.valid && decoded.codepoint == '\n') {
            cursor_x = x;
            cursor_y += static_cast<std::int64_t>(font5x7::line_advance) * scale;
            continue;
        }
        const std::uint32_t codepoint = decoded.valid && font5x7::supported(decoded.codepoint)
                                            ? decoded.codepoint
                                            : font5x7::replacement_character;
        const auto glyph = font5x7::glyph(codepoint);
        for (std::size_t row = 0U; row < glyph.size(); ++row) {
            unsigned column{};
            while (column < font5x7::glyph_width) {
                while (column < font5x7::glyph_width &&
                       (glyph[row] & (1U << (font5x7::glyph_width - 1U - column))) == 0U)
                    ++column;
                if (column >= font5x7::glyph_width) break;
                const unsigned begin = column;
                while (column < font5x7::glyph_width &&
                       (glyph[row] & (1U << (font5x7::glyph_width - 1U - column))) != 0U)
                    ++column;
                const CalcResult write_result = rectangle(
                    cursor_x + static_cast<std::int64_t>(begin) * scale,
                    cursor_y + static_cast<std::int64_t>(row) * scale,
                    static_cast<std::uint64_t>(column - begin) * scale,
                    scale, white(color));
                if (write_result != CALC_OK) return write_result;
            }
        }
        cursor_x += static_cast<std::int64_t>(font5x7::character_advance) * scale;
    }
    return CALC_OK;
}

CalcResult Writer::end_page() {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    const CalcResult write_result = write("\f");
    if (write_result == CALC_OK) {
        page_open_ = false;
        ++page_count_;
    }
    return write_result;
}

CalcResult Writer::finish() {
    if (!begun_ || finished_ || page_open_ || page_count_ == 0U)
        return CALC_ERROR_INVALID_STATE;
    if (result_ != CALC_OK) return result_;
    CalcResult write_result = write({&escape, 1U});
    if (write_result == CALC_OK) write_result = write("E");
    if (write_result == CALC_OK) finished_ = true;
    return write_result;
}

CalcResult Writer::fail(const CalcResult result) {
    if (result_ == CALC_OK) result_ = result;
    return result_;
}

CalcResult Writer::write(const std::string_view text) {
    if (result_ != CALC_OK) return result_;
    if (text.empty()) return CALC_OK;
    const CalcResult sink_result = sink_.write(
        sink_.context, reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    if (sink_result != CALC_OK) return fail(sink_result);
    bytes_written_ += text.size();
    return CALC_OK;
}

CalcResult Writer::unsigned_value(std::uint64_t value) {
    std::array<char, 32> buffer{};
    std::size_t position = buffer.size();
    do {
        buffer[--position] = static_cast<char>('0' + value % 10U);
        value /= 10U;
    } while (value != 0U);
    return write({buffer.data() + position, buffer.size() - position});
}

CalcResult Writer::rectangle(std::int64_t x, std::int64_t y,
                             std::uint64_t width, std::uint64_t height,
                             const bool erase) {
    const std::int64_t page_width = page_size_.width_points;
    const std::int64_t page_height = page_size_.height_points;
    const std::int64_t right = x + static_cast<std::int64_t>(
        std::min<std::uint64_t>(width, static_cast<std::uint64_t>(INT64_MAX)));
    const std::int64_t bottom = y + static_cast<std::int64_t>(
        std::min<std::uint64_t>(height, static_cast<std::uint64_t>(INT64_MAX)));
    const std::int64_t clipped_x = std::max<std::int64_t>(0, x);
    const std::int64_t clipped_y = std::max<std::int64_t>(0, y);
    const std::int64_t clipped_right = std::min(page_width, right);
    const std::int64_t clipped_bottom = std::min(page_height, bottom);
    if (clipped_x >= clipped_right || clipped_y >= clipped_bottom) return CALC_OK;

    CalcResult write_result = write({&escape, 1U});
    if (write_result != CALC_OK) return write_result;
    write_result = write("&a");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(static_cast<std::uint64_t>(clipped_x) * 10U);
    if (write_result != CALC_OK) return write_result;
    write_result = write("h");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(static_cast<std::uint64_t>(clipped_y) * 10U);
    if (write_result != CALC_OK) return write_result;
    write_result = write("V");
    if (write_result != CALC_OK) return write_result;
    write_result = write({&escape, 1U});
    if (write_result != CALC_OK) return write_result;
    write_result = write("*c");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(static_cast<std::uint64_t>(clipped_right - clipped_x) * 10U);
    if (write_result != CALC_OK) return write_result;
    write_result = write("h");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(static_cast<std::uint64_t>(clipped_bottom - clipped_y) * 10U);
    if (write_result != CALC_OK) return write_result;
    return write(erase ? "v1P" : "v0P");
}

}  // namespace calc::pcl5
