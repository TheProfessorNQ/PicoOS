#include <calc/ipp.hpp>

#include <array>
#include <cstdlib>
#include <cstdio>
#include <string>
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

void u16(std::vector<std::uint8_t>& bytes, const std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
    bytes.push_back(static_cast<std::uint8_t>(value));
}

void attr(std::vector<std::uint8_t>& bytes, const std::uint8_t tag,
          const std::string_view name, const std::string_view value) {
    bytes.push_back(tag);
    u16(bytes, static_cast<std::uint16_t>(name.size()));
    bytes.insert(bytes.end(), name.begin(), name.end());
    u16(bytes, static_cast<std::uint16_t>(value.size()));
    bytes.insert(bytes.end(), value.begin(), value.end());
}

std::vector<std::uint8_t> response() {
    std::vector<std::uint8_t> bytes{2U, 0U, 0U, 0U, 0U, 0U, 0U, 1U, 4U};
    attr(bytes, 0x42U, "printer-name", "Inspection Printer");
    attr(bytes, 0x42U, "printer-make-and-model", "Precision Color 500");
    attr(bytes, 0x49U, "document-format-supported", "application/pdf");
    attr(bytes, 0x49U, {}, "application/postscript");
    attr(bytes, 0x49U, {}, "application/vnd.hp-PCL");
    attr(bytes, 0x49U, {}, "application/vnd.hp-PCLXL");
    attr(bytes, 0x44U, "media-supported", "na_letter_8.5x11in");
    attr(bytes, 0x44U, {}, "na_legal_8.5x14in");
    attr(bytes, 0x44U, {}, "iso_a4_210x297mm");
    bytes.push_back(0x22U);
    u16(bytes, 15U);
    const std::string_view color = "color-supported";
    bytes.insert(bytes.end(), color.begin(), color.end());
    u16(bytes, 1U);
    bytes.push_back(1U);
    attr(bytes, 0x44U, "sides-supported", "two-sided-long-edge");
    bytes.push_back(0x32U);
    u16(bytes, 28U);
    const std::string_view resolution = "printer-resolution-supported";
    bytes.insert(bytes.end(), resolution.begin(), resolution.end());
    u16(bytes, 9U);
    bytes.insert(bytes.end(), {0U, 0U, 2U, 88U, 0U, 0U, 2U, 88U, 3U});
    bytes.push_back(3U);
    return bytes;
}

}  // namespace

int main() {
    std::array<std::uint8_t, calc::ipp::maximum_request_bytes> request{};
    std::size_t request_size{};
    require(calc::ipp::build_get_printer_attributes(
                "ipp://192.168.2.54/ipp/print", request, request_size) == CALC_OK &&
                request_size > 200U && request[0] == 2U && request[3] == 0x0bU &&
                request[request_size - 1U] == 3U,
            "bounded Get-Printer-Attributes request is encoded");
    require(calc::ipp::build_get_printer_attributes({}, request, request_size) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "empty printer URI is rejected");

    const std::vector<std::uint8_t> bytes = response();
    calc::ipp::Capabilities capabilities{};
    require(calc::ipp::parse_get_printer_attributes(bytes, capabilities) ==
                calc::ipp::ParseError::none,
            "successful IPP response parses");
    require(std::string_view(capabilities.display_name.data()) == "Inspection Printer" &&
                std::string_view(capabilities.model.data()) == "Precision Color 500" &&
                (capabilities.languages & calc::print::language_bit(
                    calc::print::Language::pdf)) != 0U &&
                (capabilities.languages & calc::print::language_bit(
                    calc::print::Language::postscript)) != 0U &&
                (capabilities.languages & calc::print::language_bit(
                    calc::print::Language::pcl5e)) != 0U &&
                capabilities.paper_sizes == (calc::print::paper_letter |
                    calc::print::paper_legal | calc::print::paper_a4) &&
                capabilities.features == (calc::print::feature_color |
                    calc::print::feature_duplex) &&
                capabilities.resolution_dpi == 600U,
            "model, PDL, paper, color, duplex, and resolution are inferred");

    std::vector<uint8_t> canon{2,0,0,0,0,0,0,1,4};
    attr(canon,0x42,"printer-make-and-model","Canon TR7000 series");
    attr(canon,0x49,"document-format-supported","application/octet-stream");
    for (auto format : {"image/jpeg","image/urf","image/pwg-raster"}) attr(canon,0x49,{},format);
    canon.push_back(3);
    require(calc::ipp::parse_get_printer_attributes(canon,capabilities)==calc::ipp::ParseError::none &&
            capabilities.languages==calc::print::language_bit(calc::print::Language::pwg_raster),
            "reported TR7020a attribute set selects only PWG Raster");
    for (bool chunked : {false, true}) {
        std::string http = "HTTP/1.1 200 OK\r\n";
        if (chunked) {
            char size[12]{};
            std::snprintf(size, sizeof(size), "%zx", canon.size() - 5);
            http += "Transfer-Encoding: chunked\r\n\r\n5\r\n";
            http.append(reinterpret_cast<const char*>(canon.data()), 5);
            http += "\r\n" + std::string(size) + "\r\n";
            http.append(reinterpret_cast<const char*>(canon.data()+5), canon.size()-5);
            http += "\r\n0\r\n\r\n";
        } else {
            http += "Content-Length: " + std::to_string(canon.size()) + "\r\n\r\n";
            http.append(reinterpret_cast<const char*>(canon.data()), canon.size());
        }
        std::vector<uint8_t> envelope(http.begin(), http.end());
        require(calc::ipp::parse_http_attributes(envelope, capabilities) == calc::ipp::ParseError::none &&
                capabilities.languages == calc::print::language_bit(calc::print::Language::pwg_raster),
                "Canon discovery accepts counted or fragmented chunked IPP attributes");
    }
    canon.pop_back();
    attr(canon,0x44,"pwg-raster-document-type-supported","black_1");
    canon.push_back(3);
    require(calc::ipp::parse_get_printer_attributes(canon,capabilities)==calc::ipp::ParseError::none &&
            capabilities.languages==0, "a raster encoding we cannot produce remains unavailable");

    std::vector<std::uint8_t> pclxl{2U, 0U, 0U, 0U, 0U, 0U, 0U, 1U, 4U};
    attr(pclxl, 0x49U, "document-format-supported", "application/vnd.hp-PCLXL");
    pclxl.push_back(3U);
    require(calc::ipp::parse_get_printer_attributes(pclxl, capabilities) ==
                calc::ipp::ParseError::none && capabilities.languages == 0U,
            "PCL XL is not falsely treated as PCL5e");

    std::vector<std::uint8_t> error{2U, 0U, 4U, 4U, 0U, 0U, 0U, 1U, 3U};
    require(calc::ipp::parse_get_printer_attributes(error, capabilities) ==
                calc::ipp::ParseError::printer_error,
            "IPP error status is reported");
    require(calc::ipp::parse_get_printer_attributes(
                std::span<const std::uint8_t>(bytes.data(), 7U), capabilities) ==
                calc::ipp::ParseError::truncated,
            "truncated response fails closed");

    std::cout << "IPP capability tests passed\n";
    return 0;
}
