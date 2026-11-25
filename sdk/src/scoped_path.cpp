#include <calc/scoped_path.hpp>

#include <cstdint>
#include <cstring>

namespace calc::files {
namespace {

bool valid_utf8(const std::string_view value) {
    std::size_t index = 0U;
    while (index < value.size()) {
        const auto first = static_cast<std::uint8_t>(value[index++]);
        if (first < 0x80U) {
            continue;
        }
        std::size_t continuation_count{};
        std::uint32_t codepoint{};
        if (first >= 0xc2U && first <= 0xdfU) {
            continuation_count = 1U;
            codepoint = first & 0x1fU;
        } else if (first >= 0xe0U && first <= 0xefU) {
            continuation_count = 2U;
            codepoint = first & 0x0fU;
        } else if (first >= 0xf0U && first <= 0xf4U) {
            continuation_count = 3U;
            codepoint = first & 0x07U;
        } else {
            return false;
        }
        if (continuation_count > value.size() - index) {
            return false;
        }
        for (std::size_t count = 0U; count < continuation_count; ++count) {
            const auto byte = static_cast<std::uint8_t>(value[index++]);
            if ((byte & 0xc0U) != 0x80U) {
                return false;
            }
            codepoint = (codepoint << 6U) | (byte & 0x3fU);
        }
        if ((continuation_count == 2U && codepoint < 0x800U) ||
            (continuation_count == 3U && codepoint < 0x10000U) ||
            codepoint > 0x10ffffU || (codepoint >= 0xd800U && codepoint <= 0xdfffU)) {
            return false;
        }
    }
    return true;
}

}  // namespace

ScopedPathError make_scoped_path(const std::string_view root,
                                 const std::string_view relative, char* output,
                                 const std::size_t output_capacity,
                                 std::size_t& output_length) {
    output_length = 0U;
    if (relative.empty()) {
        return ScopedPathError::empty;
    }
    if (relative.size() > maximum_relative_path) {
        return ScopedPathError::too_long;
    }
    if (relative.front() == '/' || relative.front() == '\\') {
        return ScopedPathError::absolute;
    }
    if (!valid_utf8(relative)) {
        return ScopedPathError::invalid_utf8;
    }

    std::size_t component_start = 0U;
    for (std::size_t index = 0U; index <= relative.size(); ++index) {
        if (index < relative.size()) {
            const auto character = static_cast<unsigned char>(relative[index]);
            if (character == '\\' || character == ':' || character < 0x20U || character == 0x7fU) {
                return ScopedPathError::invalid_character;
            }
            if (character != '/') {
                continue;
            }
        }
        const std::string_view component = relative.substr(component_start, index - component_start);
        if (component.empty() || component == "." || component == "..") {
            return ScopedPathError::invalid_component;
        }
        component_start = index + 1U;
    }

    const bool separator_needed = !root.empty() && root.back() != '/';
    const std::size_t required = root.size() + (separator_needed ? 1U : 0U) + relative.size();
    if (required > maximum_scoped_path) {
        return ScopedPathError::too_long;
    }
    if (output == nullptr || output_capacity <= required) {
        return ScopedPathError::output_too_small;
    }
    std::memcpy(output, root.data(), root.size());
    std::size_t cursor = root.size();
    if (separator_needed) {
        output[cursor++] = '/';
    }
    std::memcpy(output + cursor, relative.data(), relative.size());
    cursor += relative.size();
    output[cursor] = '\0';
    output_length = cursor;
    return ScopedPathError::none;
}

}  // namespace calc::files
