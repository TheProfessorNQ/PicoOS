#include <calc/pcl5.hpp>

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
    calc::pcl5::Writer writer;
    require(writer.begin({&bytes, collect}) == CALC_OK &&
                writer.begin_page(calc::pdf::letter) == CALC_OK,
            "PCL5 letter page begins");
    require(writer.fill_rectangle(20, 20, 100, 30, CALC_COLOR_RGB(16, 108, 255)) == CALC_OK &&
                writer.stroke_rectangle(20, 60, 100, 30, 2, CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                writer.line(20, 100, 200, 100, 1, CALC_COLOR_RGB(255, 112, 8)) == CALC_OK &&
                writer.line(20, 105, 25, 110, 1, CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                writer.text(20, 120, "Position \xE2\x8C\x96 0.25 \xC2\xB1 0.02", 2,
                            CALC_COLOR_RGB(0, 0, 0)) == CALC_OK,
            "PCL5 renderer accepts the common drawing model");
    require(writer.end_page() == CALC_OK && writer.finish() == CALC_OK,
            "PCL5 stream finishes");
    const std::string_view pcl(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    require(pcl.starts_with("\x1b" "E\x1b&l2A\x1b&l0O\x1b&l0E") &&
                pcl.ends_with("\f\x1b" "E") &&
                pcl.find("\x1b&a200h200V\x1b*c1000h300v0P") != pcl.npos &&
                pcl.find("v1P") == pcl.npos,
            "PCL5 output contains reset, page selection, decipoint rules, and form feed");
    require(writer.bytes_written() == bytes.size() && writer.page_count() == 1U,
            "PCL5 streaming totals");

    std::vector<std::uint8_t> white_bytes;
    calc::pcl5::Writer white_writer;
    require(white_writer.begin({&white_bytes, collect}) == CALC_OK &&
                white_writer.begin_page(calc::pdf::a4) == CALC_OK &&
                white_writer.fill_rectangle(-10, -10, 20, 20,
                                            CALC_COLOR_RGB(255, 255, 255)) == CALC_OK &&
                white_writer.end_page() == CALC_OK && white_writer.finish() == CALC_OK,
            "PCL5 clips and emits a white rule");
    const std::string_view white_pcl(reinterpret_cast<const char*>(white_bytes.data()),
                                     white_bytes.size());
    require(white_pcl.find("\x1b&l26A") != white_pcl.npos &&
                white_pcl.find("\x1b&a0h0V\x1b*c100h100v1P") != white_pcl.npos,
            "PCL5 maps A4 and clipped white rules");
    std::cout << "PCL5 writer tests passed\n";
    return 0;
}
