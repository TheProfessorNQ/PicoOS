#ifndef CALC_PLAIN_TEXT_HPP
#define CALC_PLAIN_TEXT_HPP

#include <calc/api.h>
#include <calc/pdf.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::plain_text {

inline constexpr std::size_t columns = 80U;
inline constexpr std::size_t maximum_rows = 84U;

/*
 * Bounded text-only degradation of the common page model. One 80-column page
 * is retained in 6,720 bytes so text can be ordered by position before output.
 * Graphics are intentionally ignored and non-ASCII glyphs become '?'.
 */
class Writer final {
public:
    [[nodiscard]] CalcResult begin(pdf::Sink sink);
    [[nodiscard]] CalcResult begin_page(pdf::PageSize size);
    [[nodiscard]] CalcResult fill_rectangle(std::int32_t, std::int32_t,
                                            std::uint32_t, std::uint32_t, CalcColor);
    [[nodiscard]] CalcResult stroke_rectangle(std::int32_t, std::int32_t,
                                              std::uint32_t, std::uint32_t,
                                              std::uint32_t, CalcColor);
    [[nodiscard]] CalcResult line(std::int32_t, std::int32_t, std::int32_t, std::int32_t,
                                  std::uint32_t, CalcColor);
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

    pdf::Sink sink_{};
    std::array<char, columns * maximum_rows> page_{};
    pdf::PageSize page_size_{};
    std::uint64_t bytes_written_{};
    std::size_t page_count_{};
    std::size_t page_rows_{};
    CalcResult result_{CALC_ERROR_INVALID_STATE};
    bool begun_{};
    bool page_open_{};
    bool finished_{};
};

}  // namespace calc::plain_text

#endif
