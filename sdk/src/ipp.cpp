#include <calc/ipp.hpp>

#include <algorithm>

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
    constexpr std::array<std::string_view, 7U> requested{
        "printer-name", "printer-make-and-model", "document-format-supported",
        "media-supported", "color-supported", "sides-supported",
        "printer-resolution-supported"};
    for (std::size_t index = 0U; index < requested.size(); ++index) {
        if (!attribute(destination, size, 0x44U,
                       index == 0U ? "requested-attributes" : std::string_view{},
                       requested[index])) return CALC_ERROR_NO_SPACE;
    }
    return append_byte(destination, size, 0x03U)
        ? static_cast<CalcResult>(CALC_OK)
        : static_cast<CalcResult>(CALC_ERROR_NO_SPACE);
}

ParseError parse_get_printer_attributes(const std::span<const std::uint8_t> body,
                                        Capabilities& capabilities) {
    capabilities = {};
    if (body.size() < 9U) return ParseError::truncated;
    if (body[0] == 0U || body[0] > 2U) return ParseError::protocol;
    const std::uint16_t status = read_u16(body, 2U);
    if (status >= 0x0400U) return ParseError::printer_error;
    std::size_t offset = 8U;
    std::string_view current_name;
    while (offset < body.size()) {
        const std::uint8_t tag = body[offset++];
        if (tag == 0x03U) return ParseError::none;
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
            if (equal_case_insensitive(value, "application/pdf"))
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
