#include <calc/plain_text.hpp>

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
    calc::plain_text::Writer writer;
    require(writer.begin({&bytes, collect}) == CALC_OK &&
                writer.begin_page(calc::pdf::letter) == CALC_OK,
            "plain-text page begins");
    require(writer.fill_rectangle(0, 0, 100, 20, CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                writer.line(0, 20, 100, 20, 1, CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                writer.text(0, 0, "PicoOS report", 2, CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                writer.text(0, 24, "lowercase \xC2\xB1 \xE2\x8C\x96", 1,
                            CALC_COLOR_RGB(0, 0, 0)) == CALC_OK,
            "plain-text degradation accepts drawing calls and positioned text");
    require(writer.end_page() == CALC_OK && writer.finish() == CALC_OK,
            "plain-text stream finishes");
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    require(text == "PicoOS report\r\n\r\nlowercase ? ?\r\n\f",
            "plain-text output preserves ASCII and explicitly degrades non-ASCII");
    require(writer.bytes_written() == bytes.size() && writer.page_count() == 1U,
            "plain-text streaming totals");
    require(sizeof(calc::plain_text::Writer) < 7'000U,
            "plain-text page buffer stays below seven KiB");
    std::cout << "Plain-text writer tests passed\n";
    return 0;
}
