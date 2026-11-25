#include <calc/postscript.hpp>

#include <cstdlib>
#include <iostream>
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
}

int main() {
    std::vector<std::uint8_t> bytes;
    calc::postscript::Writer writer;
    require(writer.begin({&bytes, collect}) == CALC_OK &&
                writer.begin_page(calc::pdf::letter) == CALC_OK,
            "PostScript page begins");
    require(writer.fill_rectangle(20, 20, 100, 30, CALC_COLOR_RGB(16, 108, 255)) == CALC_OK &&
                writer.stroke_rectangle(20, 60, 100, 30, 2, CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                writer.line(20, 100, 200, 100, 1, CALC_COLOR_RGB(255, 112, 8)) == CALC_OK &&
                writer.text(20, 120, "Position \xE2\x8C\x96 0.25 \xC2\xB1 0.02", 2,
                            CALC_COLOR_RGB(0, 0, 0)) == CALC_OK,
            "PostScript renderer accepts the common drawing model");
    require(writer.end_page() == CALC_OK && writer.finish() == CALC_OK,
            "PostScript stream finishes");
    const std::string_view ps(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    require(ps.starts_with("%!PS-Adobe-3.0\n") && ps.ends_with("%%EOF\n") &&
                ps.find("<< /PageSize [612 792] >> setpagedevice") != ps.npos &&
                ps.find("1 -1 scale") != ps.npos && ps.find("rectfill") != ps.npos &&
                ps.find("rectstroke") != ps.npos && ps.find("lineto stroke") != ps.npos &&
                ps.find("%%Pages: 1\n") != ps.npos,
            "PostScript output contains page, vector glyph, and shape commands");
    require(writer.bytes_written() == bytes.size() && writer.page_count() == 1U,
            "PostScript streaming totals");
    std::cout << "PostScript writer tests passed\n";
    return 0;
}
