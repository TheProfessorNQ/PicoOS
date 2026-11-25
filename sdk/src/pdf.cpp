#include <calc/pdf.hpp>

#include <calc/font5x7.hpp>

#include <algorithm>
#include <array>
#include <limits>

namespace calc::pdf {
namespace {

constexpr std::uint64_t maximum_xref_offset = 9'999'999'999ULL;
constexpr std::size_t maximum_text_bytes_per_call = 4'096U;

std::uint8_t color_component(const CalcColor color, const unsigned shift) {
    return static_cast<std::uint8_t>((color >> shift) & 0xffU);
}

}  // namespace

CalcResult Writer::begin(const Sink sink) {
    if (begun_ || sink.write == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    sink_ = sink;
    begun_ = true;
    result_ = CALC_OK;
    return write("%PDF-1.4\n%PicoOS\n");
}

CalcResult Writer::begin_page(const PageSize size) {
    if (!begun_ || finished_ || page_open_) return CALC_ERROR_INVALID_STATE;
    if (result_ != CALC_OK) return result_;
    if (page_count_ >= maximum_pages) return fail(CALC_ERROR_NO_SPACE);
    if (size.width_points == 0U || size.height_points == 0U ||
        size.width_points > 100'000U || size.height_points > 100'000U) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const std::uint32_t base = 3U + static_cast<std::uint32_t>(page_count_) * 3U;
    current_page_object_ = base;
    current_content_object_ = base + 1U;
    current_length_object_ = base + 2U;
    page_objects_[page_count_] = current_page_object_;
    page_size_ = size;
    CalcResult write_result = write_object_begin(current_content_object_);
    if (write_result != CALC_OK) return write_result;
    write_result = write("<< /Length ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(current_length_object_);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" 0 R >>\nstream\n");
    if (write_result != CALC_OK) return write_result;
    content_begin_ = offset_;
    page_open_ = true;
    return CALC_OK;
}

CalcResult Writer::fill_rectangle(const std::int32_t x, const std::int32_t y,
                                  const std::uint32_t width, const std::uint32_t height,
                                  const CalcColor color) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (width == 0U || height == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult write_result = write_color(color, false);
    if (write_result != CALC_OK) return write_result;
    write_result = write_rectangle(x, pdf_y(y, height), width, height);
    if (write_result != CALC_OK) return write_result;
    return write("f\n");
}

CalcResult Writer::stroke_rectangle(const std::int32_t x, const std::int32_t y,
                                    const std::uint32_t width, const std::uint32_t height,
                                    const std::uint32_t line_width, const CalcColor color) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (width == 0U || height == 0U || line_width == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult write_result = write_color(color, true);
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(line_width);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" w\n");
    if (write_result != CALC_OK) return write_result;
    write_result = write_rectangle(x, pdf_y(y, height), width, height);
    if (write_result != CALC_OK) return write_result;
    return write("S\n");
}

CalcResult Writer::line(const std::int32_t x1, const std::int32_t y1,
                        const std::int32_t x2, const std::int32_t y2,
                        const std::uint32_t line_width, const CalcColor color) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (line_width == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult write_result = write_color(color, true);
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(line_width);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" w\n");
    if (write_result != CALC_OK) return write_result;
    write_result = write_signed(x1);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_signed(static_cast<std::int64_t>(page_size_.height_points) - y1);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" m ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_signed(x2);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_signed(static_cast<std::int64_t>(page_size_.height_points) - y2);
    if (write_result != CALC_OK) return write_result;
    return write(" l S\n");
}

CalcResult Writer::text(const std::int32_t x, const std::int32_t y,
                        const std::string_view utf8, const std::uint32_t scale,
                        const CalcColor color) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (scale == 0U || scale > 64U || utf8.size() > maximum_text_bytes_per_call)
        return CALC_ERROR_INVALID_ARGUMENT;
    if (utf8.empty()) return CALC_OK;
    CalcResult write_result = write_color(color, false);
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
                const auto run_width = static_cast<std::uint64_t>(column - run_begin) * scale;
                const auto left = cursor_x + static_cast<std::int64_t>(run_begin) * scale;
                const auto top = cursor_y + static_cast<std::int64_t>(row) * scale;
                write_result = write_rectangle(left,
                    static_cast<std::int64_t>(page_size_.height_points) - top - scale,
                    run_width, scale);
                if (write_result != CALC_OK) return write_result;
            }
        }
        cursor_x += static_cast<std::int64_t>(font5x7::character_advance) * scale;
    }
    return write("f\n");
}

CalcResult Writer::end_page() {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (result_ != CALC_OK) return result_;
    const std::uint64_t content_length = offset_ - content_begin_;
    CalcResult write_result = write("endstream\nendobj\n");
    if (write_result != CALC_OK) return write_result;
    write_result = write_object_begin(current_length_object_);
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(content_length);
    if (write_result != CALC_OK) return write_result;
    write_result = write("\nendobj\n");
    if (write_result != CALC_OK) return write_result;
    write_result = write_object_begin(current_page_object_);
    if (write_result != CALC_OK) return write_result;
    write_result = write("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(page_size_.width_points);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(page_size_.height_points);
    if (write_result != CALC_OK) return write_result;
    write_result = write("] /Resources << >> /Contents ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(current_content_object_);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" 0 R >>\nendobj\n");
    if (write_result != CALC_OK) return write_result;
    ++page_count_;
    page_open_ = false;
    return CALC_OK;
}

CalcResult Writer::finish() {
    if (!begun_ || finished_ || page_open_) return CALC_ERROR_INVALID_STATE;
    if (result_ != CALC_OK) return result_;
    if (page_count_ == 0U) return CALC_ERROR_INVALID_STATE;
    CalcResult write_result = write_object_begin(2U);
    if (write_result != CALC_OK) return write_result;
    write_result = write("<< /Type /Pages /Count ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(page_count_);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" /Kids [");
    if (write_result != CALC_OK) return write_result;
    for (std::size_t index = 0U; index < page_count_; ++index) {
        write_result = write_unsigned(page_objects_[index]);
        if (write_result != CALC_OK) return write_result;
        write_result = write(" 0 R ");
        if (write_result != CALC_OK) return write_result;
    }
    write_result = write("] >>\nendobj\n");
    if (write_result != CALC_OK) return write_result;
    write_result = write_object_begin(1U);
    if (write_result != CALC_OK) return write_result;
    write_result = write("<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    if (write_result != CALC_OK) return write_result;

    const std::uint64_t xref_offset = offset_;
    const std::uint32_t object_count = 2U + static_cast<std::uint32_t>(page_count_) * 3U;
    write_result = write("xref\n0 ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(static_cast<std::uint64_t>(object_count) + 1U);
    if (write_result != CALC_OK) return write_result;
    write_result = write("\n0000000000 65535 f \n");
    if (write_result != CALC_OK) return write_result;
    for (std::uint32_t object = 1U; object <= object_count; ++object) {
        if (object_offsets_[object] == 0U || object_offsets_[object] > maximum_xref_offset)
            return fail(CALC_ERROR_NO_SPACE);
        write_result = write_unsigned(object_offsets_[object], 10U);
        if (write_result != CALC_OK) return write_result;
        write_result = write(" 00000 n \n");
        if (write_result != CALC_OK) return write_result;
    }
    write_result = write("trailer\n<< /Size ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(static_cast<std::uint64_t>(object_count) + 1U);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" /Root 1 0 R >>\nstartxref\n");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(xref_offset);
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
    return write_bytes(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
}

CalcResult Writer::write_bytes(const std::uint8_t* data, const std::size_t size) {
    if (result_ != CALC_OK) return result_;
    if (size == 0U) return CALC_OK;
    if (data == nullptr || sink_.write == nullptr) return fail(CALC_ERROR_INVALID_ARGUMENT);
    if (offset_ > maximum_xref_offset - size) return fail(CALC_ERROR_NO_SPACE);
    const CalcResult sink_result = sink_.write(sink_.context, data, size);
    if (sink_result != CALC_OK) return fail(sink_result);
    offset_ += size;
    return CALC_OK;
}

CalcResult Writer::write_unsigned(std::uint64_t value, const std::size_t minimum_digits) {
    std::array<char, 32> buffer{};
    std::size_t position = buffer.size();
    do {
        buffer[--position] = static_cast<char>('0' + value % 10U);
        value /= 10U;
    } while (value != 0U);
    while (buffer.size() - position < minimum_digits) buffer[--position] = '0';
    return write({buffer.data() + position, buffer.size() - position});
}

CalcResult Writer::write_signed(const std::int64_t value) {
    if (value >= 0) return write_unsigned(static_cast<std::uint64_t>(value));
    CalcResult write_result = write("-");
    if (write_result != CALC_OK) return write_result;
    const std::uint64_t magnitude = static_cast<std::uint64_t>(-(value + 1)) + 1U;
    return write_unsigned(magnitude);
}

CalcResult Writer::write_color(const CalcColor color, const bool stroke) {
    const std::array<std::uint8_t, 3> components{
        color_component(color, 16U), color_component(color, 8U), color_component(color, 0U)};
    for (std::size_t index = 0U; index < components.size(); ++index) {
        const std::uint8_t component = components[index];
        CalcResult write_result{};
        if (component == 0U) write_result = write("0");
        else if (component == 255U) write_result = write("1");
        else {
            write_result = write("0.");
            if (write_result != CALC_OK) return write_result;
            write_result = write_unsigned((static_cast<std::uint32_t>(component) * 1000U + 127U) /
                                          255U, 3U);
        }
        if (write_result != CALC_OK) return write_result;
        write_result = write(index + 1U == components.size() ? (stroke ? " RG\n" : " rg\n") : " ");
        if (write_result != CALC_OK) return write_result;
    }
    return CALC_OK;
}

CalcResult Writer::write_object_begin(const std::uint32_t object) {
    if (object == 0U || object >= object_offsets_.size() || object_offsets_[object] != 0U)
        return fail(CALC_ERROR_INVALID_STATE);
    object_offsets_[object] = offset_;
    CalcResult write_result = write_unsigned(object);
    if (write_result != CALC_OK) return write_result;
    return write(" 0 obj\n");
}

CalcResult Writer::write_rectangle(const std::int64_t x, const std::int64_t y,
                                   const std::uint64_t width, const std::uint64_t height) {
    CalcResult write_result = write_signed(x);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_signed(y);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(width);
    if (write_result != CALC_OK) return write_result;
    write_result = write(" ");
    if (write_result != CALC_OK) return write_result;
    write_result = write_unsigned(height);
    if (write_result != CALC_OK) return write_result;
    return write(" re\n");
}

std::int64_t Writer::pdf_y(const std::int32_t top, const std::uint32_t height) const {
    return static_cast<std::int64_t>(page_size_.height_points) - top - height;
}

CalcResult FileSink::write_callback(void* context, const std::uint8_t* data,
                                    const std::size_t size) {
    auto& self = *static_cast<FileSink*>(context);
    if (self.files_ == nullptr || self.files_->write == nullptr ||
        self.handle_ == CALC_INVALID_FILE_HANDLE || (data == nullptr && size != 0U)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    std::size_t offset{};
    while (offset < size) {
        std::size_t written{};
        const CalcResult result = self.files_->write(self.files_->context, self.handle_,
                                                     data + offset, size - offset, &written);
        if (result != CALC_OK) return result;
        if (written == 0U || written > size - offset) return CALC_ERROR_IO;
        offset += written;
    }
    return CALC_OK;
}

}  // namespace calc::pdf
