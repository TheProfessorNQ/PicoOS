#include <calc/postscript.hpp>

#include <calc/font5x7.hpp>

#include <algorithm>
#include <array>

namespace calc::postscript {
namespace {

constexpr std::size_t maximum_text_bytes_per_call = 4'096U;

std::uint8_t component(const CalcColor color, const unsigned shift) {
    return static_cast<std::uint8_t>((color >> shift) & 0xffU);
}

}  // namespace

CalcResult Writer::begin(const pdf::Sink sink) {
    if (begun_ || sink.write == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    sink_ = sink;
    begun_ = true;
    result_ = CALC_OK;
    return write("%!PS-Adobe-3.0\n%%Creator: PicoOS\n%%Pages: (atend)\n");
}

CalcResult Writer::begin_page(const pdf::PageSize size) {
    if (!begun_ || finished_ || page_open_) return CALC_ERROR_INVALID_STATE;
    if (result_ != CALC_OK) return result_;
    if (page_count_ >= pdf::maximum_pages) return fail(CALC_ERROR_NO_SPACE);
    if (size.width_points == 0U || size.height_points == 0U ||
        size.width_points > 100'000U || size.height_points > 100'000U)
        return CALC_ERROR_INVALID_ARGUMENT;
    page_size_ = size;
    CalcResult write_result = write("%%Page: ");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(page_count_ + 1U);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(page_count_ + 1U);
    if (write_result != CALC_OK) return write_result;
    write_result = write("\n<< /PageSize [");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(size.width_points);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(size.height_points);
    if (write_result != CALC_OK) return write_result;
    write_result = write("] >> setpagedevice\ngsave\n0 ");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(size.height_points);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" translate\n1 -1 scale\n");
    if (write_result == CALC_OK) page_open_ = true;
    return write_result;
}

CalcResult Writer::fill_rectangle(const std::int32_t x, const std::int32_t y,
                                  const std::uint32_t width, const std::uint32_t height,
                                  const CalcColor value) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (width == 0U || height == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult write_result = color(value);
    if (write_result != CALC_OK) return write_result;
    return rectangle(x, y, width, height, "rectfill\n");
}

CalcResult Writer::stroke_rectangle(const std::int32_t x, const std::int32_t y,
                                    const std::uint32_t width, const std::uint32_t height,
                                    const std::uint32_t line_width, const CalcColor value) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (width == 0U || height == 0U || line_width == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult write_result = color(value);
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(line_width);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" setlinewidth\n");
    if (write_result != CALC_OK) return write_result;
    return rectangle(x, y, width, height, "rectstroke\n");
}

CalcResult Writer::line(const std::int32_t x1, const std::int32_t y1,
                        const std::int32_t x2, const std::int32_t y2,
                        const std::uint32_t line_width, const CalcColor value) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (line_width == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult write_result = color(value);
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(line_width);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" setlinewidth\nnewpath ");
    if (write_result != CALC_OK) return write_result;
    write_result = signed_value(x1);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = signed_value(y1);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" moveto ");
    if (write_result != CALC_OK) return write_result;
    write_result = signed_value(x2);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = signed_value(y2);
    if (write_result != CALC_OK) return write_result;
    return write(" lineto stroke\n");
}

CalcResult Writer::text(const std::int32_t x, const std::int32_t y,
                        const std::string_view utf8, const std::uint32_t scale,
                        const CalcColor value) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (scale == 0U || scale > 64U || utf8.size() > maximum_text_bytes_per_call)
        return CALC_ERROR_INVALID_ARGUMENT;
    if (utf8.empty()) return CALC_OK;
    CalcResult write_result = color(value);
    if (write_result != CALC_OK) return write_result;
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
                const unsigned run_begin = column;
                while (column < font5x7::glyph_width &&
                       (glyph[row] & (1U << (font5x7::glyph_width - 1U - column))) != 0U)
                    ++column;
                write_result = rectangle(cursor_x + static_cast<std::int64_t>(run_begin) * scale,
                    cursor_y + static_cast<std::int64_t>(row) * scale,
                    static_cast<std::uint64_t>(column - run_begin) * scale, scale,
                    "rectfill\n");
                if (write_result != CALC_OK) return write_result;
            }
        }
        cursor_x += static_cast<std::int64_t>(font5x7::character_advance) * scale;
    }
    return CALC_OK;
}

CalcResult Writer::end_page() {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    const CalcResult write_result = write("grestore\nshowpage\n");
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
    CalcResult write_result = write("%%Trailer\n%%Pages: ");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(page_count_);
    if (write_result != CALC_OK) return write_result;
    write_result = write("\n%%EOF\n");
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

CalcResult Writer::unsigned_value(std::uint64_t value, const std::size_t minimum_digits) {
    std::array<char, 32> buffer{};
    std::size_t position = buffer.size();
    do {
        buffer[--position] = static_cast<char>('0' + value % 10U);
        value /= 10U;
    } while (value != 0U);
    while (buffer.size() - position < minimum_digits) buffer[--position] = '0';
    return write({buffer.data() + position, buffer.size() - position});
}

CalcResult Writer::signed_value(const std::int64_t value) {
    if (value >= 0) return unsigned_value(static_cast<std::uint64_t>(value));
    CalcResult write_result = write("-");
    if (write_result != CALC_OK) return write_result;
    return unsigned_value(static_cast<std::uint64_t>(-(value + 1)) + 1U);
}

CalcResult Writer::color(const CalcColor value) {
    const std::array components{component(value, 16U), component(value, 8U), component(value, 0U)};
    for (std::size_t index = 0U; index < components.size(); ++index) {
        CalcResult write_result{};
        if (components[index] == 0U) write_result = write("0");
        else if (components[index] == 255U) write_result = write("1");
        else {
            write_result = write("0.");
            if (write_result != CALC_OK) return write_result;
            write_result = unsigned_value((static_cast<std::uint32_t>(components[index]) * 1000U +
                                           127U) / 255U, 3U);
        }
        if (write_result != CALC_OK) return write_result;
        write_result = write(index + 1U == components.size() ? " setrgbcolor\n" : " ");
        if (write_result != CALC_OK) return write_result;
    }
    return CALC_OK;
}

CalcResult Writer::rectangle(const std::int64_t x, const std::int64_t y,
                             const std::uint64_t width, const std::uint64_t height,
                             const std::string_view operation) {
    CalcResult write_result = signed_value(x);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = signed_value(y);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(width);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = unsigned_value(height);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    return write(operation);
}

}  // namespace calc::postscript
