#include <calc/release_info.hpp>

#include <array>
#include <cstddef>
#include <string_view>

namespace calc::release {
namespace {
constexpr std::string_view header = "PICOOS_RELEASE_V1";
constexpr std::size_t maximum_size = 256U;

bool parse_component(const std::string_view text, std::size_t& cursor, std::uint16_t& value) {
    if (cursor >= text.size() || text[cursor] < '0' || text[cursor] > '9') return false;
    std::uint32_t parsed{};
    std::size_t digits{};
    while (cursor < text.size() && text[cursor] >= '0' && text[cursor] <= '9') {
        parsed = parsed * 10U + static_cast<std::uint32_t>(text[cursor] - '0');
        if (parsed > UINT16_MAX) return false;
        ++cursor;
        ++digits;
    }
    if (digits > 1U && text[cursor - digits] == '0') return false;
    value = static_cast<std::uint16_t>(parsed);
    return true;
}

bool parse_version_view(const std::string_view text, Version& version) {
    std::size_t cursor{};
    Version parsed{};
    if (!parse_component(text, cursor, parsed.major) || cursor >= text.size() ||
        text[cursor++] != '.' || !parse_component(text, cursor, parsed.minor) ||
        cursor >= text.size() || text[cursor++] != '.' ||
        !parse_component(text, cursor, parsed.patch) || cursor != text.size())
        return false;
    version = parsed;
    return true;
}

int compare(const Version& left, const Version& right) {
    if (left.major != right.major) return left.major < right.major ? -1 : 1;
    if (left.minor != right.minor) return left.minor < right.minor ? -1 : 1;
    if (left.patch != right.patch) return left.patch < right.patch ? -1 : 1;
    return 0;
}
}  // namespace

bool parse_version(const char* text, Version& version) {
    return text != nullptr && parse_version_view(text, version);
}

ParseError parse_info(const std::span<const char> text, Info& info) {
    if (text.empty() || text.size() > maximum_size) return ParseError::size;
    std::array<bool, 4> seen{};
    Info parsed{};
    std::size_t cursor{};
    std::size_t line_index{};
    while (cursor < text.size()) {
        const std::size_t start = cursor;
        while (cursor < text.size() && text[cursor] != '\n' && text[cursor] != '\r') ++cursor;
        const std::string_view line(text.data() + start, cursor - start);
        if (cursor < text.size() && text[cursor] == '\r') {
            ++cursor;
            if (cursor >= text.size() || text[cursor] != '\n') return ParseError::syntax;
        }
        if (cursor < text.size() && text[cursor] == '\n') ++cursor;
        if (line.empty()) return ParseError::syntax;
        if (line_index++ == 0U) {
            if (line != header) return ParseError::header;
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos || equals == 0U || equals + 1U >= line.size())
            return ParseError::syntax;
        const std::string_view key = line.substr(0U, equals);
        const std::string_view value = line.substr(equals + 1U);
        std::size_t slot{};
        if (key == "firmware") slot = 0U;
        else if (key == "abi") slot = 1U;
        else if (key == "package") slot = 2U;
        else if (key == "target") slot = 3U;
        else return ParseError::unknown_key;
        if (seen[slot]) return ParseError::duplicate;
        seen[slot] = true;
        if (slot == 3U) {
            if (value != "picocalc-rp2350") return ParseError::target;
        } else {
            Version* destination = slot == 0U ? &parsed.firmware
                                 : slot == 1U ? &parsed.abi : &parsed.package;
            if (!parse_version_view(value, *destination)) return ParseError::syntax;
        }
    }
    if (line_index == 0U || !seen[0] || !seen[1] || !seen[2] || !seen[3])
        return ParseError::missing;
    info = parsed;
    return ParseError::none;
}

Compatibility evaluate(const Version& installed_firmware, const Version& supported_abi,
                       const Version& supported_package, const Info& bundle) {
    if (bundle.abi.major != supported_abi.major || bundle.abi.minor > supported_abi.minor ||
        bundle.package.major != supported_package.major ||
        bundle.package.minor > supported_package.minor)
        return Compatibility::incompatible;
    const int order = compare(bundle.firmware, installed_firmware);
    return order == 0 ? Compatibility::current
         : order > 0 ? Compatibility::update_available : Compatibility::bundle_older;
}

}  // namespace calc::release
