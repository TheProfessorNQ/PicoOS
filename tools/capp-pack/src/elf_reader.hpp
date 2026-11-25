#pragma once

#include <calc/capp_format.h>

#include <cstdint>
#include <string>
#include <vector>

namespace calc::capp {

struct ElfApplicationImage {
    std::vector<std::uint8_t> xip;
    std::vector<std::uint8_t> data;
    std::uint32_t data_address{};
    std::uint32_t bss_address{};
    std::uint32_t bss_size{};
    std::uint32_t entry_offset{};
    std::vector<CalcCappRelocationV0> relocations;
};

struct ElfSramApplicationImage {
    std::vector<std::uint8_t> code;
    std::vector<std::uint8_t> data;
    std::uint32_t code_address{};
    std::uint32_t data_address{};
    std::uint32_t bss_address{};
    std::uint32_t bss_size{};
    std::uint32_t entry_offset{};
};

[[nodiscard]] bool read_application_elf(
    const std::string& path,
    ElfApplicationImage& image,
    std::string& error);
[[nodiscard]] bool read_sram_application_elf(
    const std::string& path,
    ElfSramApplicationImage& image,
    std::string& error);

}  // namespace calc::capp
