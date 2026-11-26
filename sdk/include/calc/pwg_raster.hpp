#pragma once
#include <calc/pdf.hpp>

namespace calc::pwg {

// Rasterize in drawing order, one point-high strip at a time. All per-page
// storage fits inside the renderer memory already reserved for plain text.
class Writer {
  public:
    CalcResult begin(pdf::Sink sink, unsigned dpi, bool grayscale);
    CalcResult begin_page(pdf::PageSize size);
    CalcResult fill_rectangle(int x, int y, unsigned w, unsigned h, CalcColor color);
    CalcResult stroke_rectangle(int x, int y, unsigned w, unsigned h, unsigned weight, CalcColor color);
    CalcResult line(int x, int y, int x2, int y2, unsigned weight, CalcColor color);
    CalcResult text(int x, int y, std::string_view utf8, unsigned scale, CalcColor color);
    CalcResult end_page();
    CalcResult finish();

  private:
    enum class Kind { fill, stroke, line, text };
    struct Mark {
        Kind kind;
        int x, y, a, b;
        unsigned weight;
        CalcColor color;
    };
    CalcResult add(Mark mark);
    void paint(const Mark &mark, int y);
    void span(int64_t left, int64_t right, CalcColor color);
    unsigned page_pixels(unsigned points, bool horizontal) const;
    unsigned pixels(unsigned points) const;
    CalcResult emit(const uint8_t *data, size_t size);
    std::array<Mark, 88> marks_{};
    std::array<char, 1536> strings_{};
    std::array<CalcColor, 612> row_{};
    pdf::PageSize page_{};
    pdf::Sink sink_{};
    size_t marks_used_{}, text_used_{}, pages_{};
    unsigned dpi_{};
    bool gray_{};
    CalcResult error_{CALC_OK};
};
} // namespace calc::pwg
