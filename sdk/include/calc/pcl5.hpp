#ifndef CALC_PCL5_HPP
#define CALC_PCL5_HPP

#include <calc/api.h>
#include <calc/pdf.hpp>

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::pcl5 {

/*
 * Allocation-free monochrome PCL 5e stream. Coordinates use the common
 * top-left, 1/72-inch page model and are emitted as PCL decipoint rules.
 */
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
    [[nodiscard]] CalcResult unsigned_value(std::uint64_t value);
    [[nodiscard]] CalcResult rectangle(std::int64_t x, std::int64_t y,
                                       std::uint64_t width, std::uint64_t height,
                                       bool white);

    pdf::Sink sink_{};
    pdf::PageSize page_size_{};
    std::uint64_t bytes_written_{};
    std::size_t page_count_{};
    CalcResult result_{CALC_ERROR_INVALID_STATE};
    bool begun_{};
    bool page_open_{};
    bool finished_{};
};

}  // namespace calc::pcl5

#endif
