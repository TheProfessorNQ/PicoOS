#ifndef CALC_POSTSCRIPT_HPP
#define CALC_POSTSCRIPT_HPP

#include <calc/api.h>
#include <calc/pdf.hpp>

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::postscript {

/* Allocation-free PostScript Level 2 stream using the same page model as PDF. */
class Writer final {
public:
    [[nodiscard]] CalcResult begin(pdf::Sink sink);
    [[nodiscard]] CalcResult begin_page(pdf::PageSize size);
    [[nodiscard]] CalcResult fill_rectangle(std::int32_t x, std::int32_t y,
                                            std::uint32_t width, std::uint32_t height,
                                            CalcColor color);
    [[nodiscard]] CalcResult stroke_rectangle(std::int32_t x, std::int32_t y,
                                              std::uint32_t width, std::uint32_t height,
                                              std::uint32_t line_width, CalcColor color);
    [[nodiscard]] CalcResult line(std::int32_t x1, std::int32_t y1,
                                  std::int32_t x2, std::int32_t y2,
                                  std::uint32_t line_width, CalcColor color);
    [[nodiscard]] CalcResult text(std::int32_t x, std::int32_t y,
                                  std::string_view utf8, std::uint32_t scale,
                                  CalcColor color);
    [[nodiscard]] CalcResult end_page();
    [[nodiscard]] CalcResult finish();

    [[nodiscard]] CalcResult result() const { return result_; }
    [[nodiscard]] std::uint64_t bytes_written() const { return bytes_written_; }
    [[nodiscard]] std::size_t page_count() const { return page_count_; }

private:
    [[nodiscard]] CalcResult fail(CalcResult result);
    [[nodiscard]] CalcResult write(std::string_view text);
    [[nodiscard]] CalcResult unsigned_value(std::uint64_t value,
                                            std::size_t minimum_digits = 0U);
    [[nodiscard]] CalcResult signed_value(std::int64_t value);
    [[nodiscard]] CalcResult color(CalcColor value);
    [[nodiscard]] CalcResult rectangle(std::int64_t x, std::int64_t y,
                                       std::uint64_t width, std::uint64_t height,
                                       std::string_view operation);

    pdf::Sink sink_{};
    pdf::PageSize page_size_{};
    std::uint64_t bytes_written_{};
    std::size_t page_count_{};
    CalcResult result_{CALC_ERROR_INVALID_STATE};
    bool begun_{};
    bool page_open_{};
    bool finished_{};
};

}  // namespace calc::postscript

#endif
