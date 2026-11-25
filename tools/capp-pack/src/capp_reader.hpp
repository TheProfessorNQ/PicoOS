#pragma once

#include <calc/capp_format.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace calc::capp {

struct MetadataV0 {
    std::string display_name;
    std::string version;
    std::string author;
    std::string description;
};

struct IconV0 {
    bool transparent_index_zero{};
    std::array<std::uint16_t, CALC_CAPP_ICON_PALETTE_ENTRIES_V0> palette{};
    std::array<std::uint8_t, CALC_CAPP_ICON_PIXEL_BYTES_V0> pixels{};
};

struct ResourceV0 {
    std::string name;
    std::uint32_t file_offset{};
    std::uint32_t file_size{};
};

struct ParseResult {
    bool valid{};
    CalcCappHeaderV0 header{};
    MetadataV0 metadata;
    IconV0 icon;
    std::vector<CalcCappSegmentV0> segments;
    std::vector<CalcCappRelocationV0> relocations;
    std::vector<ResourceV0> resources;
    std::string error;
};

[[nodiscard]] bool parse_launcher_sections(std::span<const std::uint8_t> metadata_bytes,
                                           std::span<const std::uint8_t> icon_bytes,
                                           MetadataV0& metadata, IconV0& icon);
[[nodiscard]] ParseResult parse_package(std::span<const std::uint8_t> bytes);
[[nodiscard]] ParseResult parse_header(std::span<const std::uint8_t> bytes);
[[nodiscard]] std::vector<std::uint8_t> read_file(const std::string& path, std::string& error);
[[nodiscard]] std::string format_application_id(const std::uint8_t* id);

}  // namespace calc::capp
