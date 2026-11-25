#include <calc/lab_test_protocol.hpp>

namespace calc::lab {
namespace {

int hex_value(const char character) {
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}

}  // namespace

std::uint8_t pattern_byte(const std::uint32_t offset) {
    return static_cast<std::uint8_t>((offset * 131U + (offset >> 8U) + 0x5aU) & 0xffU);
}

std::uint32_t crc32_update(std::uint32_t state,
                           const std::span<const std::uint8_t> bytes) {
    for (const std::uint8_t byte : bytes) {
        state ^= byte;
        for (int bit = 0; bit < 8; ++bit)
            state = (state >> 1U) ^ (0xedb8'8320U & (0U - (state & 1U)));
    }
    return state;
}

std::uint32_t pattern_crc32(const std::uint32_t size) {
    std::uint32_t crc = 0xffff'ffffU;
    for (std::uint32_t offset = 0U; offset < size; ++offset) {
        const std::uint8_t byte = pattern_byte(offset);
        crc = crc32_update(crc, std::span<const std::uint8_t>(&byte, 1U));
    }
    return ~crc;
}

bool decode_hex_text(const std::string_view encoded,
                     const std::span<char> destination,
                     std::size_t& decoded_size) {
    decoded_size = 0U;
    if (destination.empty()) return false;
    if (encoded == "-") {
        destination[0] = '\0';
        return true;
    }
    if ((encoded.size() & 1U) != 0U || encoded.size() / 2U >= destination.size())
        return false;
    for (std::size_t index = 0U; index < encoded.size(); index += 2U) {
        const int high = hex_value(encoded[index]);
        const int low = hex_value(encoded[index + 1U]);
        if (high < 0 || low < 0) return false;
        const char value = static_cast<char>((high << 4) | low);
        if (value == '\0') return false;
        destination[decoded_size++] = value;
    }
    destination[decoded_size] = '\0';
    return true;
}

bool validate_ssh_identification(const std::string_view identification) {
    constexpr std::string_view version_2 = "SSH-2.0-";
    constexpr std::string_view version_compatibility = "SSH-1.99-";
    const std::size_t prefix_size = identification.starts_with(version_2)
                                        ? version_2.size()
                                        : identification.starts_with(version_compatibility)
                                              ? version_compatibility.size()
                                              : 0U;
    if (prefix_size == 0U || identification.size() <= prefix_size ||
        identification.size() > maximum_ssh_identification_bytes)
        return false;
    for (const unsigned char value : identification) {
        if (value < 0x20U || value > 0x7eU || value == '|') return false;
    }
    return true;
}

}  // namespace calc::lab
