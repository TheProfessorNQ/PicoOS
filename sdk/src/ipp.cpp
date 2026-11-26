#include <calc/ipp.hpp>

#include <algorithm>
#include <charconv>
#include <cstring>

namespace calc::ipp {
namespace {

std::uint16_t read_u16(const std::span<const std::uint8_t> data,
                       const std::size_t offset) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(data[offset]) << 8U |
        static_cast<std::uint16_t>(data[offset + 1U]));
}

std::uint32_t read_u32(const std::span<const std::uint8_t> data,
                       const std::size_t offset) {
    return static_cast<std::uint32_t>(data[offset]) << 24U |
           static_cast<std::uint32_t>(data[offset + 1U]) << 16U |
           static_cast<std::uint32_t>(data[offset + 2U]) << 8U |
           static_cast<std::uint32_t>(data[offset + 3U]);
}

bool append_byte(const std::span<std::uint8_t> output, std::size_t& size,
                 const std::uint8_t value) {
    if (size == output.size()) return false;
    output[size++] = value;
    return true;
}

bool append_u16(const std::span<std::uint8_t> output, std::size_t& size,
                const std::uint16_t value) {
    return append_byte(output, size, static_cast<std::uint8_t>(value >> 8U)) &&
           append_byte(output, size, static_cast<std::uint8_t>(value));
}

bool append_text(const std::span<std::uint8_t> output, std::size_t& size,
                 const std::string_view value) {
    if (value.size() > output.size() - size) return false;
    std::copy(value.begin(), value.end(), output.begin() +
              static_cast<std::ptrdiff_t>(size));
    size += value.size();
    return true;
}

bool attribute(const std::span<std::uint8_t> output, std::size_t& size,
               const std::uint8_t tag, const std::string_view name,
               const std::string_view value) {
    if (name.size() > 65'535U || value.size() > 65'535U) return false;
    return append_byte(output, size, tag) &&
           append_u16(output, size, static_cast<std::uint16_t>(name.size())) &&
           append_text(output, size, name) &&
           append_u16(output, size, static_cast<std::uint16_t>(value.size())) &&
           append_text(output, size, value);
}

char lower(const char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value - 'A' + 'a') : value;
}

bool equal_case_insensitive(const std::string_view left,
                            const std::string_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0U; index < left.size(); ++index)
        if (lower(left[index]) != lower(right[index])) return false;
    return true;
}

bool contains_case_insensitive(const std::string_view value,
                               const std::string_view needle) {
    if (needle.size() > value.size()) return false;
    for (std::size_t start = 0U; start + needle.size() <= value.size(); ++start)
        if (equal_case_insensitive(value.substr(start, needle.size()), needle)) return true;
    return false;
}

template <std::size_t Size>
void assign_text(std::array<char, Size>& destination, const std::string_view value) {
    if (value.empty() || value.size() >= Size) return;
    destination.fill('\0');
    std::copy(value.begin(), value.end(), destination.begin());
}

bool known_value_tag(const std::uint8_t tag) {
    return tag >= 0x10U && tag <= 0x5fU;
}

}  // namespace

CalcResult build_get_printer_attributes(const std::string_view printer_uri,
                                        const std::span<std::uint8_t> destination,
                                        std::size_t& size) {
    size = 0U;
    if (printer_uri.empty() || printer_uri.size() > 512U ||
        destination.size() < 8U) return CALC_ERROR_INVALID_ARGUMENT;
    // IPP/2.0, Get-Printer-Attributes (0x000b), request-id 1.
    constexpr std::array<std::uint8_t, 8U> header{
        0x02U, 0x00U, 0x00U, 0x0bU, 0x00U, 0x00U, 0x00U, 0x01U};
    for (const std::uint8_t byte : header)
        if (!append_byte(destination, size, byte)) return CALC_ERROR_NO_SPACE;
    if (!append_byte(destination, size, 0x01U) ||
        !attribute(destination, size, 0x47U, "attributes-charset", "utf-8") ||
        !attribute(destination, size, 0x48U, "attributes-natural-language", "en") ||
        !attribute(destination, size, 0x45U, "printer-uri", printer_uri))
        return CALC_ERROR_NO_SPACE;
    constexpr std::array<std::string_view, 9U> requested{
        "printer-name", "printer-make-and-model", "document-format-supported",
        "media-supported", "color-supported", "sides-supported",
        "printer-resolution-supported", "pwg-raster-document-resolution-supported",
        "pwg-raster-document-type-supported"};
    for (std::size_t index = 0U; index < requested.size(); ++index) {
        if (!attribute(destination, size, 0x44U,
                       index == 0U ? "requested-attributes" : std::string_view{},
                       requested[index])) return CALC_ERROR_NO_SPACE;
    }
    return append_byte(destination, size, 0x03U)
        ? static_cast<CalcResult>(CALC_OK)
        : static_cast<CalcResult>(CALC_ERROR_NO_SPACE);
}

ParseError parse_http_attributes(std::span<uint8_t> response, Capabilities& capabilities) {
    if (response.empty()) return ParseError::truncated;
    const std::string_view wire(reinterpret_cast<const char*>(response.data()), response.size());
    const auto separator = wire.find("\r\n\r\n");
    const auto status_end = wire.find("\r\n");
    if (separator == wire.npos || status_end == wire.npos) return ParseError::truncated;
    if (!wire.starts_with("HTTP/1.") || status_end < 12 || wire.substr(8,4) != " 200")
        return ParseError::protocol;
    bool chunked = false;
    size_t length = 0;
    bool has_length = false;
    for (auto start = status_end + 2; start < separator; ) {
        const auto end = wire.find("\r\n", start);
        const auto line = wire.substr(start, end-start);
        const auto colon = line.find(':');
        if (colon == line.npos) return ParseError::malformed;
        auto value = line.substr(colon+1);
        while (!value.empty() && (value.front()==' ' || value.front()=='\t')) value.remove_prefix(1);
        if (equal_case_insensitive(line.substr(0,colon), "transfer-encoding")) {
            if (!equal_case_insensitive(value, "chunked")) return ParseError::protocol;
            chunked = true;
        } else if (equal_case_insensitive(line.substr(0,colon),"content-length")) {
            const auto parsed = std::from_chars(value.data(),value.data()+value.size(),length);
            if (parsed.ec != std::errc{} || parsed.ptr != value.data()+value.size()) return ParseError::malformed;
            has_length = true;
        }
        start = end+2;
    }
    size_t cursor = separator+4;
    if (!chunked) {
        const auto body = response.subspan(cursor);
        if (has_length && length>body.size()) return ParseError::truncated;
        return parse_get_printer_attributes(body.first(has_length ? length : body.size()), capabilities);
    }
    size_t decoded = 0;
    while (cursor < wire.size()) {
        const auto end = wire.find("\r\n",cursor);
        if (end == wire.npos) return ParseError::truncated;
        const auto chunk_line = wire.substr(cursor,end-cursor);
        const auto token = chunk_line.substr(0,chunk_line.find(';'));
        size_t chunk{};
        const auto parsed=std::from_chars(token.data(),token.data()+token.size(),chunk,16);
        if (parsed.ec != std::errc{} || parsed.ptr != token.data()+token.size()) return ParseError::malformed;
        cursor=end+2;
        if (!chunk) return parse_get_printer_attributes(response.first(decoded),capabilities);
        if (chunk > wire.size()-cursor || wire.substr(cursor+chunk,2)!="\r\n") return ParseError::truncated;
        std::memmove(response.data()+decoded,response.data()+cursor,chunk);
        decoded+=chunk;
        cursor+=chunk+2;
    }
    return ParseError::truncated;
}

ParseError parse_get_printer_attributes(const std::span<const std::uint8_t> body,
                                        Capabilities& capabilities) {
    capabilities = {};
    if (body.size() < 9U) return ParseError::truncated;
    if (body[0] == 0U || body[0] > 2U) return ParseError::protocol;
    const std::uint16_t status = read_u16(body, 2U);
    if (status >= 0x0400U) return ParseError::printer_error;
    std::size_t offset = 8U;
    bool has_modes{}, srgb{}, gray{}, has_resolutions{};
    std::string_view current_name;
    while (offset < body.size()) {
        const std::uint8_t tag = body[offset++];
        if (tag == 0x03U) {
            if ((has_modes && !srgb && !gray) || (has_resolutions && !capabilities.pwg_dpi))
                capabilities.languages &= ~print::language_bit(print::Language::pwg_raster);
            if (!capabilities.pwg_dpi) capabilities.pwg_dpi = 300;
            capabilities.pwg_gray = has_modes ? !srgb : !(capabilities.features & print::feature_color);
            return ParseError::none;
        }
        if (tag <= 0x0fU) {
            current_name = {};
            continue;
        }
        if (!known_value_tag(tag) || offset + 2U > body.size())
            return ParseError::malformed;
        const std::size_t name_size = read_u16(body, offset);
        offset += 2U;
        if (offset + name_size + 2U > body.size()) return ParseError::truncated;
        if (name_size != 0U)
            current_name = {reinterpret_cast<const char*>(body.data() + offset), name_size};
        else if (current_name.empty())
            return ParseError::malformed;
        offset += name_size;
        const std::size_t value_size = read_u16(body, offset);
        offset += 2U;
        if (offset + value_size > body.size()) return ParseError::truncated;
        const std::string_view value(
            reinterpret_cast<const char*>(body.data() + offset), value_size);

        if (equal_case_insensitive(current_name, "printer-name")) {
            assign_text(capabilities.display_name, value);
        } else if (equal_case_insensitive(current_name, "printer-make-and-model")) {
            assign_text(capabilities.model, value);
        } else if (equal_case_insensitive(current_name, "document-format-supported")) {
            if (equal_case_insensitive(value, "image/pwg-raster"))
                capabilities.languages |= print::language_bit(print::Language::pwg_raster);
            else if (equal_case_insensitive(value, "application/pdf"))
                capabilities.languages |= print::language_bit(print::Language::pdf);
            else if (equal_case_insensitive(value, "application/postscript") ||
                    equal_case_insensitive(value, "application/vnd.cups-postscript"))
                capabilities.languages |= print::language_bit(print::Language::postscript);
            else if (equal_case_insensitive(value, "application/vnd.hp-pcl") ||
                    equal_case_insensitive(value, "application/pcl") ||
                    equal_case_insensitive(value, "application/x-pcl"))
                capabilities.languages |= print::language_bit(print::Language::pcl5e);
            else if (equal_case_insensitive(value, "text/plain"))
                capabilities.languages |= print::language_bit(print::Language::plain_text);
        } else if (equal_case_insensitive(current_name, "pwg-raster-document-type-supported") && tag == 0x44U) {
            has_modes = true;
            srgb |= value == "srgb_8";
            gray |= value == "sgray_8";
        } else if (equal_case_insensitive(current_name, "pwg-raster-document-resolution-supported") && tag == 0x32U && value_size == 9U) {
            has_resolutions = true;
            auto dpi = read_u32(body, offset);
            if (dpi == read_u32(body, offset + 4) && body[offset+8] == 3 && dpi >= 72 && dpi <= 1200 &&
                (!capabilities.pwg_dpi || dpi < capabilities.pwg_dpi))
                capabilities.pwg_dpi = static_cast<uint16_t>(dpi);
        } else if (equal_case_insensitive(current_name, "media-supported")) {
            if (contains_case_insensitive(value, "na_letter"))
                capabilities.paper_sizes |= print::paper_letter;
            if (contains_case_insensitive(value, "na_legal"))
                capabilities.paper_sizes |= print::paper_legal;
            if (contains_case_insensitive(value, "iso_a4"))
                capabilities.paper_sizes |= print::paper_a4;
        } else if (equal_case_insensitive(current_name, "color-supported") &&
                   tag == 0x22U && value_size == 1U && body[offset] != 0U) {
            capabilities.features |= print::feature_color;
        } else if (equal_case_insensitive(current_name, "sides-supported") &&
                   contains_case_insensitive(value, "two-sided")) {
            capabilities.features |= print::feature_duplex;
        } else if (equal_case_insensitive(current_name,
                                          "printer-resolution-supported") &&
                   tag == 0x32U && value_size == 9U && body[offset + 8U] == 3U) {
            capabilities.resolution_dpi = std::max(
                read_u32(body, offset), read_u32(body, offset + 4U));
        }
        offset += value_size;
    }
    return ParseError::truncated;
}

}  // namespace calc::ipp
