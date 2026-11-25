#include <calc/pdf.hpp>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

CalcResult collect(void* context, const std::uint8_t* data, const std::size_t size) {
    auto& bytes = *static_cast<std::vector<std::uint8_t>*>(context);
    bytes.insert(bytes.end(), data, data + size);
    return CALC_OK;
}

std::size_t decimal_at(const std::string_view text, std::size_t offset, std::size_t digits) {
    std::size_t value{};
    for (std::size_t index = 0U; index < digits; ++index) {
        require(text[offset + index] >= '0' && text[offset + index] <= '9',
                "xref offset is decimal");
        value = value * 10U + static_cast<std::size_t>(text[offset + index] - '0');
    }
    return value;
}

}  // namespace

int main() {
    std::vector<std::uint8_t> bytes;
    calc::pdf::Writer writer;
    require(writer.begin({&bytes, collect}) == CALC_OK, "begin PDF");
    require(writer.begin_page(calc::pdf::letter) == CALC_OK, "begin letter page");
    require(writer.fill_rectangle(20, 20, 100, 30, CALC_COLOR_RGB(30, 60, 90)) == CALC_OK,
            "filled rectangle");
    require(writer.stroke_rectangle(20, 60, 100, 30, 2, CALC_COLOR_RGB(0, 0, 0)) == CALC_OK,
            "stroked rectangle");
    require(writer.line(20, 100, 200, 100, 1, CALC_COLOR_RGB(200, 0, 0)) == CALC_OK,
            "line");
    require(writer.text(20, 120, "PicoOS position \xE2\x8C\x96 0.25 \xC2\xB1 0.02 mm", 2,
                        CALC_COLOR_RGB(0, 0, 0)) == CALC_OK,
            "UTF-8 PicoOS glyph text");
    require(writer.end_page() == CALC_OK, "end first page");
    require(writer.begin_page(calc::pdf::a4) == CALC_OK, "begin A4 page");
    require(writer.text(24, 24, "lowercase, Greek: \xCE\xA3 \xCE\xBC", 3,
                        CALC_COLOR_RGB(0, 0, 0)) == CALC_OK,
            "second-page text");
    require(writer.end_page() == CALC_OK && writer.finish() == CALC_OK,
            "finish two-page PDF");

    const std::string_view pdf(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    require(pdf.starts_with("%PDF-1.4\n%PicoOS\n"), "PDF header");
    require(pdf.ends_with("%%EOF\n"), "PDF trailer");
    require(pdf.find("/Type /Pages /Count 2") != pdf.npos, "two-page tree");
    require(pdf.find("/MediaBox [0 0 612 792]") != pdf.npos, "letter media box");
    require(pdf.find("/MediaBox [0 0 595 842]") != pdf.npos, "A4 media box");
    require(pdf.find(" re\nf\n") != pdf.npos, "vector text/shape rectangles emitted");

    const std::size_t xref = pdf.find("xref\n0 9\n");
    require(xref != pdf.npos, "xref has all eight objects plus free object");
    std::size_t row = xref + std::string_view("xref\n0 9\n0000000000 65535 f \n").size();
    for (std::size_t object = 1U; object <= 8U; ++object, row += 20U) {
        const std::size_t object_offset = decimal_at(pdf, row, 10U);
        const std::string marker = std::to_string(object) + " 0 obj\n";
        require(object_offset < pdf.size() && pdf.substr(object_offset).starts_with(marker),
                "xref points to object header");
    }
    const std::size_t startxref = pdf.rfind("startxref\n");
    require(startxref != pdf.npos && decimal_at(pdf, startxref + 10U,
                                                 pdf.find('\n', startxref + 10U) -
                                                     (startxref + 10U)) == xref,
            "startxref points to xref table");
    require(writer.bytes_written() == bytes.size() && writer.page_count() == 2U,
            "writer reports streaming totals");

    calc::pdf::Writer invalid;
    require(invalid.begin_page(calc::pdf::letter) == CALC_ERROR_INVALID_STATE,
            "page cannot precede document");
    require(invalid.begin({&bytes, collect}) == CALC_OK &&
                invalid.finish() == CALC_ERROR_INVALID_STATE,
            "empty PDF is rejected");

    std::cout << "PDF writer tests passed\n";
    return 0;
}
