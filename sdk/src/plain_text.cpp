#include <calc/plain_text.hpp>

#include <calc/font5x7.hpp>

#include <algorithm>

namespace calc::plain_text {
namespace {

constexpr std::size_t maximum_text_bytes_per_call = 4'096U;
constexpr std::uint32_t points_per_text_row = 12U;

bool supported_page(const pdf::PageSize size) {
    return (size.width_points == pdf::letter.width_points &&
            size.height_points == pdf::letter.height_points) ||
           (size.width_points == pdf::legal.width_points &&
            size.height_points == pdf::legal.height_points) ||
           (size.width_points == pdf::a4.width_points &&
            size.height_points == pdf::a4.height_points);
}

}  // namespace

CalcResult Writer::begin(const pdf::Sink sink) {
    if (begun_ || sink.write == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    sink_ = sink;
    begun_ = true;
    result_ = CALC_OK;
    return CALC_OK;
}

CalcResult Writer::begin_page(const pdf::PageSize size) {
    if (!begun_ || finished_ || page_open_) return CALC_ERROR_INVALID_STATE;
    if (result_ != CALC_OK) return result_;
    if (page_count_ >= pdf::maximum_pages) return fail(CALC_ERROR_NO_SPACE);
    if (!supported_page(size)) return CALC_ERROR_UNSUPPORTED;
    page_size_ = size;
    page_rows_ = std::min<std::size_t>(maximum_rows,
        (size.height_points + points_per_text_row - 1U) / points_per_text_row);
    std::fill(page_.begin(), page_.end(), ' ');
    page_open_ = true;
    return CALC_OK;
}

CalcResult Writer::fill_rectangle(std::int32_t, std::int32_t, const std::uint32_t width,
                                  const std::uint32_t height, CalcColor) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    return width == 0U || height == 0U ? CALC_ERROR_INVALID_ARGUMENT : CALC_OK;
}

CalcResult Writer::stroke_rectangle(std::int32_t, std::int32_t, const std::uint32_t width,
                                    const std::uint32_t height,
                                    const std::uint32_t line_width, CalcColor) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    return width == 0U || height == 0U || line_width == 0U
               ? CALC_ERROR_INVALID_ARGUMENT
               : CALC_OK;
}

CalcResult Writer::line(std::int32_t, std::int32_t, std::int32_t, std::int32_t,
                        const std::uint32_t line_width, CalcColor) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    return line_width == 0U ? CALC_ERROR_INVALID_ARGUMENT : CALC_OK;
}

CalcResult Writer::text(const std::int32_t x, const std::int32_t y,
                        const std::string_view utf8, const std::uint32_t scale,
                        CalcColor) {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    if (scale == 0U || scale > 64U || utf8.size() > maximum_text_bytes_per_call)
        return CALC_ERROR_INVALID_ARGUMENT;
    if (x >= static_cast<std::int32_t>(page_size_.width_points) ||
        y >= static_cast<std::int32_t>(page_size_.height_points)) return CALC_OK;

    std::size_t column = x <= 0 ? 0U : std::min<std::size_t>(columns - 1U,
        static_cast<std::uint64_t>(x) * columns / page_size_.width_points);
    std::size_t row = y <= 0 ? 0U : std::min<std::size_t>(page_rows_,
        static_cast<std::uint64_t>(y) / points_per_text_row);
    const std::size_t initial_column = column;
    std::size_t offset{};
    while (offset < utf8.size() && row < page_rows_) {
        const auto decoded = font5x7::decode_utf8(utf8.data() + offset, utf8.size() - offset);
        const std::size_t consumed = decoded.bytes == 0U ? 1U : decoded.bytes;
        offset += std::min(consumed, utf8.size() - offset);
        if (decoded.valid && decoded.codepoint == '\r') continue;
        if (decoded.valid && decoded.codepoint == '\n') {
            ++row;
            column = initial_column;
            continue;
        }
        if (column >= columns) continue;
        char output = '?';
        if (decoded.valid && decoded.codepoint >= 0x20U && decoded.codepoint <= 0x7eU)
            output = static_cast<char>(decoded.codepoint);
        else if (decoded.valid && decoded.codepoint == '\t') {
            column = std::min(columns, (column + 8U) & ~std::size_t{7U});
            continue;
        }
        page_[row * columns + column] = output;
        ++column;
    }
    return CALC_OK;
}

CalcResult Writer::end_page() {
    if (!page_open_) return CALC_ERROR_INVALID_STATE;
    std::size_t last_row{};
    bool any{};
    for (std::size_t row = 0U; row < page_rows_; ++row) {
        const auto begin = page_.begin() + static_cast<std::ptrdiff_t>(row * columns);
        if (std::find_if(begin, begin + static_cast<std::ptrdiff_t>(columns),
                         [](const char value) { return value != ' '; }) !=
            begin + static_cast<std::ptrdiff_t>(columns)) {
            last_row = row;
            any = true;
        }
    }
    for (std::size_t row = 0U; row <= (any ? last_row : 0U); ++row) {
        const char* begin = page_.data() + row * columns;
        std::size_t length = columns;
        while (length > 0U && begin[length - 1U] == ' ') --length;
        CalcResult write_result = write({begin, length});
        if (write_result != CALC_OK) return write_result;
        write_result = write("\r\n");
        if (write_result != CALC_OK) return write_result;
    }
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
    finished_ = true;
    return CALC_OK;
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

}  // namespace calc::plain_text
