#include "manifest_reader.hpp"

#include <calc/api.h>
#include <calc/capp_format.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <fstream>
#include <set>
#include <string_view>

namespace calc::capp {
namespace {

std::string_view trim(std::string_view value) {
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())) != 0)
        value.remove_prefix(1U);
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())) != 0)
        value.remove_suffix(1U);
    return value;
}

std::string_view uncomment(std::string_view line) {
    bool quoted{};
    bool escaped{};
    for (std::size_t index = 0U; index < line.size(); ++index) {
        if (escaped) {
            escaped = false;
        } else if (line[index] == '\\' && quoted) {
            escaped = true;
        } else if (line[index] == '"') {
            quoted = !quoted;
        } else if (line[index] == '#' && !quoted) {
            return line.substr(0U, index);
        }
    }
    return line;
}

bool quoted_string(std::string_view value, std::string& output) {
    value = trim(value);
    if (value.size() < 2U || value.front() != '"' || value.back() != '"') return false;
    output.clear();
    for (std::size_t index = 1U; index + 1U < value.size(); ++index) {
        char character = value[index];
        if (character == '\\') {
            if (++index + 1U >= value.size()) return false;
            const char escaped = value[index];
            if (escaped == 'n') character = '\n';
            else if (escaped == '"' || escaped == '\\') character = escaped;
            else return false;
        }
        if (static_cast<unsigned char>(character) < 0x20U) return false;
        output.push_back(character);
    }
    return true;
}

bool unsigned_integer(const std::string_view value, std::uint32_t& output) {
    const std::string_view cleaned = trim(value);
    const auto parsed = std::from_chars(cleaned.data(), cleaned.data() + cleaned.size(), output, 10);
    return !cleaned.empty() && parsed.ec == std::errc{} &&
           parsed.ptr == cleaned.data() + cleaned.size();
}

bool uuid(const std::string_view text, std::array<std::uint8_t, 16>& id) {
    std::array<char, 32> digits{};
    std::size_t count{};
    for (const char value : text) {
        if (value == '-') continue;
        if (count >= digits.size()) return false;
        digits[count++] = value;
    }
    if (count != digits.size()) return false;
    for (std::size_t index = 0U; index < id.size(); ++index) {
        unsigned int value{};
        const char* begin = digits.data() + index * 2U;
        const auto parsed = std::from_chars(begin, begin + 2U, value, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != begin + 2U || value > 0xffU) return false;
        id[index] = static_cast<std::uint8_t>(value);
    }
    return std::any_of(id.begin(), id.end(), [](std::uint8_t value) { return value != 0U; });
}

bool abi_version(std::string_view text, std::uint32_t& output) {
    const std::size_t dot = text.find('.');
    if (dot == std::string_view::npos || text.find('.', dot + 1U) != std::string_view::npos)
        return false;
    std::uint32_t major{};
    std::uint32_t minor{};
    if (!unsigned_integer(text.substr(0U, dot), major) ||
        !unsigned_integer(text.substr(dot + 1U), minor) || major > 0xffffU || minor > 0xffffU)
        return false;
    output = (major << 16U) | minor;
    return calc_abi_is_compatible(output, CALC_ABI_VERSION) != 0;
}

}  // namespace

bool read_manifest(const std::filesystem::path& path, AppManifest& manifest,
                   std::string& error) {
    manifest = {};
    error.clear();
    std::ifstream input(path);
    if (!input) {
        error = "could not open manifest";
        return false;
    }
    enum class Section { root, runtime, icon, resources } section = Section::root;
    std::set<std::string> seen;
    std::string icon_source;
    std::string icon_format;
    std::string resource_directory;
    std::string line;
    std::size_t line_number{};
    while (std::getline(input, line)) {
        ++line_number;
        std::string_view cleaned = trim(uncomment(line));
        if (cleaned.empty()) continue;
        if (cleaned.front() == '[') {
            if (cleaned == "[runtime]") section = Section::runtime;
            else if (cleaned == "[icon]") section = Section::icon;
            else if (cleaned == "[resources]") section = Section::resources;
            else {
                error = "line " + std::to_string(line_number) + ": unknown section";
                return false;
            }
            continue;
        }
        const std::size_t equals = cleaned.find('=');
        if (equals == std::string_view::npos) {
            error = "line " + std::to_string(line_number) + ": expected key = value";
            return false;
        }
        const std::string key(trim(cleaned.substr(0U, equals)));
        const std::string scoped_key = std::to_string(static_cast<int>(section)) + ":" + key;
        if (key.empty() || !seen.insert(scoped_key).second) {
            error = "line " + std::to_string(line_number) + ": duplicate or empty key";
            return false;
        }
        const std::string_view value = trim(cleaned.substr(equals + 1U));
        std::string text;
        bool accepted{};
        if (section == Section::root) {
            if (key == "id") accepted = quoted_string(value, text) && uuid(text, manifest.application_id);
            else if (key == "name") accepted = quoted_string(value, manifest.display_name);
            else if (key == "version") accepted = quoted_string(value, manifest.version);
            else if (key == "author") accepted = quoted_string(value, manifest.author);
            else if (key == "description") accepted = quoted_string(value, manifest.description);
            else {
                error = "line " + std::to_string(line_number) + ": unknown root key";
                return false;
            }
        } else if (section == Section::runtime) {
            if (key == "abi_minimum") accepted = quoted_string(value, text) &&
                                                   abi_version(text, manifest.abi_minimum);
            else if (key == "stack_bytes") accepted = unsigned_integer(value, manifest.stack_size);
            else if (key == "heap_bytes") accepted = unsigned_integer(value, manifest.heap_size);
            else if (key == "startup_network" && quoted_string(value, text)) {
                if (text == "routed") manifest.startup_flags |= CALC_CAPP_STARTUP_ROUTED;
                else if (text == "ethernet") manifest.startup_flags |= CALC_CAPP_STARTUP_ETHERNET;
                else if (text == "wifi") manifest.startup_flags |= CALC_CAPP_STARTUP_WIFI;
                accepted = text == "routed" || text == "ethernet" || text == "wifi";
            } else if (key == "startup_bluetooth") {
                accepted = value == "true" || value == "false";
                if (value == "true") manifest.startup_flags |= CALC_CAPP_STARTUP_BLUETOOTH;
            }
            else {
                error = "line " + std::to_string(line_number) + ": unknown runtime key";
                return false;
            }
        } else if (section == Section::icon) {
            if (key == "source") accepted = quoted_string(value, icon_source);
            else if (key == "format") accepted = quoted_string(value, icon_format);
            else {
                error = "line " + std::to_string(line_number) + ": unknown icon key";
                return false;
            }
        } else {
            if (key == "directory") accepted = quoted_string(value, resource_directory);
            else {
                error = "line " + std::to_string(line_number) + ": unknown resources key";
                return false;
            }
        }
        if (!accepted) {
            error = "line " + std::to_string(line_number) + ": invalid value for " + key;
            return false;
        }
    }
    constexpr std::array required = {"0:id", "0:name", "0:version", "0:author",
        "0:description", "1:abi_minimum", "1:stack_bytes", "1:heap_bytes",
        "2:source", "2:format"};
    for (const char* key : required) {
        if (!seen.contains(key)) {
            error = std::string("missing required key ") + key;
            return false;
        }
    }
    if (icon_format != "indexed4-rgb565" || icon_source.empty() ||
        manifest.display_name.empty() || manifest.display_name.size() > 32U ||
        manifest.version.empty() || manifest.version.size() > 16U ||
        manifest.author.size() > 64U || manifest.description.size() > 160U ||
        manifest.stack_size < 4U * 1024U || manifest.stack_size > 64U * 1024U ||
        manifest.stack_size % 8U != 0U || manifest.heap_size % 8U != 0U) {
        error = "manifest values exceed the version 0 contract";
        return false;
    }
    const std::filesystem::path relative_icon = std::filesystem::path(icon_source);
    if (relative_icon.is_absolute() || relative_icon.has_root_name()) {
        error = "icon source must be relative to app.toml";
        return false;
    }
    for (const auto& component : relative_icon) {
        if (component == ".." || component == ".") {
            error = "icon source may not traverse outside the application directory";
            return false;
        }
    }
    manifest.icon_path = path.parent_path() / relative_icon;
    if (seen.contains("3:directory")) {
        if (resource_directory != "resources") {
            error = "resource directory must be the application-local resources directory";
            return false;
        }
        manifest.resource_directory = path.parent_path() / resource_directory;
        manifest.has_resources = true;
    }
    return true;
}

}  // namespace calc::capp
