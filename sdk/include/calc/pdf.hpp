#ifndef CALC_PDF_HPP
#define CALC_PDF_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::pdf {

struct Sink {
    void* context{};
    CalcResult (*write)(void* context, const std::uint8_t* data, std::size_t size){};
};

struct PageSize {
    std::uint32_t width_points{};
    std::uint32_t height_points{};
};

inline constexpr PageSize letter{612U, 792U};
inline constexpr PageSize legal{612U, 1008U};
inline constexpr PageSize a4{595U, 842U};
inline constexpr std::size_t maximum_pages = 32U;

/*
 * Allocation-free PDF 1.4 writer. Output is emitted sequentially through Sink;
 * only object offsets and page metadata remain in RAM. Drawing coordinates use
 * a top-left origin and integer PostScript points (1/72 inch).
 *
 * Text is rendered from PicoOS's resident 5x7 Unicode glyph set as vector
 * rectangles. This keeps every PicoOS symbol available without embedding an
 * external font and makes generated files independent of printer fonts.
 */
class Writer final {
public:
    [[nodiscard]] CalcResult begin(Sink sink);
    [[nodiscard]] CalcResult begin_page(PageSize size);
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
    [[nodiscard]] std::uint64_t bytes_written() const { return offset_; }
    [[nodiscard]] std::size_t page_count() const { return page_count_; }
    [[nodiscard]] bool page_open() const { return page_open_; }

private:
    static constexpr std::size_t object_capacity = 2U + maximum_pages * 3U;

    [[nodiscard]] CalcResult fail(CalcResult result);
    [[nodiscard]] CalcResult write(std::string_view text);
    [[nodiscard]] CalcResult write_bytes(const std::uint8_t* data, std::size_t size);
    [[nodiscard]] CalcResult write_unsigned(std::uint64_t value, std::size_t minimum_digits = 0U);
    [[nodiscard]] CalcResult write_signed(std::int64_t value);
    [[nodiscard]] CalcResult write_color(CalcColor color, bool stroke);
    [[nodiscard]] CalcResult write_object_begin(std::uint32_t object);
    [[nodiscard]] CalcResult write_rectangle(std::int64_t x, std::int64_t y,
                                             std::uint64_t width, std::uint64_t height);
    [[nodiscard]] std::int64_t pdf_y(std::int32_t top, std::uint32_t height) const;

    Sink sink_{};
    std::array<std::uint64_t, object_capacity + 1U> object_offsets_{};
    std::array<std::uint32_t, maximum_pages> page_objects_{};
    PageSize page_size_{};
    std::uint64_t offset_{};
    std::uint64_t content_begin_{};
    std::size_t page_count_{};
    std::uint32_t current_page_object_{};
    std::uint32_t current_content_object_{};
    std::uint32_t current_length_object_{};
    CalcResult result_{CALC_ERROR_INVALID_STATE};
    bool begun_{};
    bool page_open_{};
    bool finished_{};
};

/* Adapts an already-open CalcFilesApi handle to the streaming PDF sink. */
class FileSink final {
public:
    FileSink(const CalcFilesApi* files, CalcFileHandle handle) : files_(files), handle_(handle) {}
    [[nodiscard]] Sink sink() { return {this, write_callback}; }

private:
    static CalcResult write_callback(void* context, const std::uint8_t* data, std::size_t size);

    const CalcFilesApi* files_{};
    CalcFileHandle handle_{CALC_INVALID_FILE_HANDLE};
};

}  // namespace calc::pdf

#endif
