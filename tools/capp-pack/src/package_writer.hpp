#pragma once

#include "capp_reader.hpp"
#include "elf_reader.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace calc::capp {

struct PackageResource {
    std::string name;
    std::vector<std::uint8_t> bytes;
};

struct PackageSpec {
    std::uint32_t startup_flags{};
    std::array<std::uint8_t, 16> application_id{};
    std::string display_name;
    std::string version;
    std::string author;
    std::string description;
    std::uint32_t abi_minimum{};
    std::uint32_t abi_maximum{};
    std::uint32_t stack_size{};
    std::uint32_t heap_size{};
    IconV0 icon;
    ElfApplicationImage image;
    ElfSramApplicationImage sram_image;
    std::vector<PackageResource> resources;
};

[[nodiscard]] std::vector<std::uint8_t> create_package(
    const PackageSpec& spec,
    std::string& error);

}  // namespace calc::capp
