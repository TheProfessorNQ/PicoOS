#include <calc/print_renderer.hpp>

#include <algorithm>
#include <array>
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

template <std::size_t Size>
void assign(std::array<char, Size>& destination, const std::string_view source) {
    std::copy(source.begin(), source.end(), destination.begin());
    destination[source.size()] = '\0';
}

struct Bytes {
    std::vector<std::uint8_t> value;
    static CalcResult write(void* context, const std::uint8_t* data, const std::size_t size) {
        auto& self = *static_cast<Bytes*>(context);
        self.value.insert(self.value.end(), data, data + size);
        return CALC_OK;
    }
};

calc::print::Profile profile(const calc::print::Language language) {
    calc::print::Profile value{};
    assign(value.id, "printer.test");
    assign(value.display_name, "Test Printer");
    assign(value.host, "127.0.0.1");
    value.evidence = calc::print::evidence_raw_port;
    value.languages = calc::print::language_bit(language);
    value.paper_sizes = calc::print::paper_letter;
    value.default_paper = calc::print::paper_letter;
    return value;
}

std::vector<std::uint8_t> render(const calc::print::Language language) {
    Bytes bytes;
    calc::print::Renderer renderer;
    auto target = profile(language);
    if (language == calc::print::Language::pwg_raster) {
        require(target.set_ipp_endpoint(631, "/ipp/print"), "raster queue valid");
        target.pwg_dpi = 300;
    }
    require(renderer.begin(target, {&bytes, Bytes::write}) == CALC_OK &&
                renderer.language() == language,
            "profile selects the expected concrete renderer");
    require(renderer.begin_page(calc::pdf::letter) == CALC_OK,
            "semantic print page begins");
    require(renderer.text(36, 36, "PicoOS inspection report", 2U,
                          CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                renderer.line(36, 58, 360, 58, 1U, CALC_COLOR_RGB(0, 0, 0)) == CALC_OK,
            "semantic text and graphics are accepted");
    require(renderer.end_page() == CALC_OK && renderer.finish() == CALC_OK,
            "selected wire document finishes");
    return bytes.value;
}

bool starts_with(const std::vector<std::uint8_t>& bytes, const std::string_view prefix) {
    return bytes.size() >= prefix.size() &&
           std::equal(prefix.begin(), prefix.end(), bytes.begin());
}

}  // namespace

int main() {
    const auto pdf = render(calc::print::Language::pdf);
    const auto postscript = render(calc::print::Language::postscript);
    const auto pcl = render(calc::print::Language::pcl5e);
    const auto text = render(calc::print::Language::plain_text);
    require(starts_with(pdf, "%PDF-1.4"), "PDF printer receives a PDF document");
    require(starts_with(postscript, "%!PS-Adobe-3.0"),
            "PostScript printer receives a PostScript document");
    require(pcl.size() > 2U && pcl[0] == 0x1bU,
            "PCL printer receives an escape-sequence PCL document");
    constexpr std::string_view expected_text = "PicoOS inspection report";
    require(std::search(text.begin(), text.end(), expected_text.begin(),
                        expected_text.end()) != text.end(),
            "text-only printer receives readable degraded text");

    const auto raster = render(calc::print::Language::pwg_raster);
    require(starts_with(raster,"RaS2PwgRaster"), "PWG file signature and media class");
    const auto word = [&](size_t field) {
        const uint8_t* b = raster.data()+4+field;
        return (uint32_t(b[0])<<24)|(uint32_t(b[1])<<16)|(uint32_t(b[2])<<8)|b[3];
    };
    require(word(276)==300 && word(372)==2550 && word(376)==3300 &&
            word(388)==24 && word(392)==7650 && word(400)==19, "Letter page dimensions and sRGB");
    unsigned y=0;
    size_t pos=1800;
    bool black_line=false, white_margin=false;
    while (pos<raster.size()) {
        unsigned rows=1U+raster[pos++], x=0;
        while (x<2550) {
            require(pos+4<=raster.size() && raster[pos]<128,"complete PWG repeat run");
            unsigned n=1U+raster[pos++];
            bool white=raster[pos]==255 && raster[pos+1]==255 && raster[pos+2]==255;
            bool black=raster[pos]==0 && raster[pos+1]==0 && raster[pos+2]==0;
            if (y==0 && x==0) white_margin=white;
            if (y<=242 && y+rows>242 && x<=500 && x+n>500) black_line=black;
            pos+=3; x+=n;
        }
        require(x==2550,"decoded strip width");
        y+=rows;
    }
    require(y==3300 && white_margin && black_line,"entire raster decodes including the requested line");

    Bytes preferred_bytes;
    auto preferred = profile(calc::print::Language::pcl5e);
    preferred.languages |= calc::print::language_bit(calc::print::Language::pdf);
    calc::print::Renderer preferred_renderer;
    require(preferred_renderer.begin(preferred, {&preferred_bytes, Bytes::write}) == CALC_OK &&
                preferred_renderer.language() == calc::print::Language::pdf,
            "automatic policy selects direct PDF before PCL");

    std::cout << "print renderer tests passed\n";
    return 0;
}
