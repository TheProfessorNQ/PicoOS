#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace calc::capp {

struct AppManifest {
    std::uint32_t startup_flags{};
    std::array<std::uint8_t, 16> application_id{};
    std::string display_name;
    std::string version;
    std::string author;
    std::string description;
    std::uint32_t abi_minimum{};
    std::uint32_t stack_size{};
    std::uint32_t heap_size{};
    std::filesystem::path icon_path;
    std::filesystem::path resource_directory;
    bool has_resources{};
};

[[nodiscard]] bool read_manifest(const std::filesystem::path& path,
                                 AppManifest& manifest, std::string& error);

}  // namespace calc::capp
