#include "elf_reader.hpp"

#include "capp_reader.hpp"

#include <calc/capp_format.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace calc::capp {
namespace {

constexpr std::uint32_t pt_load = 1u;
constexpr std::uint32_t pf_execute = 1u;
constexpr std::uint32_t pf_write = 2u;
constexpr std::uint32_t pf_read = 4u;
constexpr std::uint32_t sht_rel = 9u;
constexpr std::uint32_t r_arm_abs32 = 2u;
constexpr std::uint32_t r_arm_target1 = 38u;

std::uint16_t read_u16(const std::span<const std::uint8_t> bytes, const std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1u]) << 8u);
}

std::uint32_t read_u32(const std::span<const std::uint8_t> bytes, const std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1u]) << 8u) |
           (static_cast<std::uint32_t>(bytes[offset + 2u]) << 16u) |
           (static_cast<std::uint32_t>(bytes[offset + 3u]) << 24u);
}

bool range_valid(const std::size_t offset, const std::size_t size, const std::size_t total) {
    return offset <= total && size <= total - offset;
}

struct LoadSegment {
    std::uint32_t offset{};
    std::uint32_t address{};
    std::uint32_t file_size{};
    std::uint32_t memory_size{};
    std::uint32_t flags{};
};

bool collect_relocations(const std::span<const std::uint8_t> bytes,
                         const LoadSegment& xip, const LoadSegment& ram,
                         std::vector<CalcCappRelocationV0>& relocations,
                         std::string& error) {
    const std::uint32_t section_offset = read_u32(bytes, 32u);
    const std::uint16_t section_entry_size = read_u16(bytes, 46u);
    const std::uint16_t section_count = read_u16(bytes, 48u);
    if (section_entry_size != 40u || section_count == 0u ||
        !range_valid(section_offset,
                     static_cast<std::size_t>(section_count) * section_entry_size,
                     bytes.size())) {
        error = "ELF section-header table is missing or malformed";
        return false;
    }

    const std::uint64_t xip_end = static_cast<std::uint64_t>(xip.address) + xip.file_size;
    const std::uint64_t ram_end = static_cast<std::uint64_t>(ram.address) + ram.file_size;
    for (std::uint16_t section = 0U; section < section_count; ++section) {
        const std::size_t header = section_offset +
            static_cast<std::size_t>(section) * section_entry_size;
        if (read_u32(bytes, header + 4U) != sht_rel) continue;
        const std::uint32_t offset = read_u32(bytes, header + 16U);
        const std::uint32_t size = read_u32(bytes, header + 20U);
        const std::uint32_t entry_size = read_u32(bytes, header + 36U);
        if (entry_size != 8U || size % entry_size != 0U ||
            !range_valid(offset, size, bytes.size())) {
            error = "ELF relocation section is malformed";
            return false;
        }
        for (std::uint32_t cursor = 0U; cursor < size; cursor += entry_size) {
            const std::size_t entry = offset + cursor;
            const std::uint32_t location = read_u32(bytes, entry);
            const std::uint32_t type = read_u32(bytes, entry + 4U) & 0xffU;
            std::uint16_t location_segment{};
            std::uint32_t location_offset{};
            std::uint32_t file_offset{};
            if (location >= xip.address &&
                static_cast<std::uint64_t>(location) + 4U <= xip_end) {
                location_segment = CALC_CAPP_SEGMENT_XIP_IMAGE;
                location_offset = location - xip.address;
                file_offset = xip.offset + location_offset;
            } else if (location >= ram.address &&
                       static_cast<std::uint64_t>(location) + 4U <= ram_end) {
                location_segment = CALC_CAPP_SEGMENT_DATA;
                location_offset = location - ram.address;
                file_offset = ram.offset + location_offset;
            } else {
                continue;
            }

            if (type == r_arm_abs32 || type == r_arm_target1) {
                if ((location_offset & 3U) != 0U) {
                    error = "ELF has an unaligned 32-bit absolute relocation";
                    return false;
                }
                const std::uint32_t target = read_u32(bytes, file_offset) & ~1U;
                if (target >= xip.address && target <= xip_end) {
                    relocations.push_back({location_segment,
                                           CALC_CAPP_RELOCATION_XIP_DELTA_32,
                                           location_offset});
                }
                continue;
            }
            switch (type) {
                case 0U:   // R_ARM_NONE
                case 1U:   // R_ARM_PC24
                case 3U:   // R_ARM_REL32
                case 4U:   // R_ARM_LDR_PC_G0
                case 10U:  // R_ARM_THM_CALL
                case 30U:  // R_ARM_THM_JUMP24
                case 40U:  // R_ARM_V4BX
                case 42U:  // R_ARM_PREL31
                    break;
                default:
                    error = "ELF uses an unsupported relocation in a loadable segment";
                    return false;
            }
        }
    }
    std::sort(relocations.begin(), relocations.end(),
              [](const CalcCappRelocationV0& left, const CalcCappRelocationV0& right) {
                  return left.location_segment_type < right.location_segment_type ||
                         (left.location_segment_type == right.location_segment_type &&
                          left.offset < right.offset);
              });
    if (relocations.size() > CALC_CAPP_MAX_RELOCATIONS_V0 ||
        std::adjacent_find(relocations.begin(), relocations.end(),
                           [](const CalcCappRelocationV0& left,
                              const CalcCappRelocationV0& right) {
                               return left.location_segment_type == right.location_segment_type &&
                                      left.offset == right.offset;
                           }) != relocations.end()) {
        error = "ELF relocation set is duplicated or exceeds the format limit";
        return false;
    }
    return true;
}

}  // namespace

bool read_application_elf(
    const std::string& path,
    ElfApplicationImage& image,
    std::string& error) {
    const std::vector<std::uint8_t> storage = read_file(path, error);
    if (!error.empty()) return false;
    const std::span<const std::uint8_t> bytes(storage);
    if (bytes.size() < 52u || bytes[0] != 0x7fu || bytes[1] != 'E' || bytes[2] != 'L' ||
        bytes[3] != 'F' || bytes[4] != 1u || bytes[5] != 1u || bytes[6] != 1u) {
        error = "input is not a little-endian ELF32 file";
        return false;
    }
    if (read_u16(bytes, 16u) != 2u || read_u16(bytes, 18u) != 40u ||
        read_u16(bytes, 40u) != 52u) {
        error = "ELF must be an ARM executable with a standard ELF32 header";
        return false;
    }

    const std::uint32_t entry_address = read_u32(bytes, 24u) & ~1u;
    const std::uint32_t program_offset = read_u32(bytes, 28u);
    const std::uint16_t program_entry_size = read_u16(bytes, 42u);
    const std::uint16_t program_count = read_u16(bytes, 44u);
    if (program_entry_size != 32u || program_count == 0u ||
        !range_valid(program_offset, static_cast<std::size_t>(program_count) * program_entry_size,
                     bytes.size())) {
        error = "ELF program-header table is missing or malformed";
        return false;
    }

    LoadSegment xip;
    LoadSegment ram;
    bool found_xip = false;
    bool found_ram = false;
    for (std::uint16_t index = 0; index < program_count; ++index) {
        const std::size_t offset = program_offset + static_cast<std::size_t>(index) * program_entry_size;
        if (read_u32(bytes, offset) != pt_load) continue;
        const LoadSegment segment{
            read_u32(bytes, offset + 4u),
            read_u32(bytes, offset + 8u),
            read_u32(bytes, offset + 16u),
            read_u32(bytes, offset + 20u),
            read_u32(bytes, offset + 24u)};
        if (!range_valid(segment.offset, segment.file_size, bytes.size()) ||
            segment.memory_size < segment.file_size) {
            error = "ELF LOAD segment is outside the file or has invalid sizes";
            return false;
        }
        if (segment.address == CALC_CAPP_XIP_ADDRESS_V0 &&
            segment.flags == (pf_read | pf_execute)) {
            if (found_xip) {
                error = "ELF has more than one XIP LOAD segment";
                return false;
            }
            xip = segment;
            found_xip = true;
        } else if (segment.address >= CALC_CAPP_APP_RAM_ADDRESS_V0 &&
                   (segment.flags & (pf_read | pf_write)) == (pf_read | pf_write) &&
                   (segment.flags & pf_execute) == 0u) {
            if (found_ram) {
                error = "ELF has more than one writable RAM LOAD segment";
                return false;
            }
            ram = segment;
            found_ram = true;
        } else if (segment.file_size != 0u || segment.memory_size != 0u) {
            error = "ELF contains an unexpected LOAD segment";
            return false;
        }
    }

    if (!found_xip || !found_ram || xip.file_size == 0u || xip.memory_size != xip.file_size ||
        ram.file_size == 0u) {
        error = "ELF must contain one non-empty RX XIP segment and one initialized RW RAM segment";
        return false;
    }
    const std::uint64_t xip_end = static_cast<std::uint64_t>(xip.address) + xip.memory_size;
    const std::uint64_t ram_end = static_cast<std::uint64_t>(ram.address) + ram.memory_size;
    if (xip_end > CALC_CAPP_XIP_LIMIT_V0 || ram_end > CALC_CAPP_APP_RAM_LIMIT_V0 ||
        entry_address < xip.address || entry_address >= xip_end) {
        error = "ELF entry point or LOAD segment exceeds the version 0 memory layout";
        return false;
    }

    image.xip.assign(bytes.begin() + xip.offset, bytes.begin() + xip.offset + xip.file_size);
    image.xip.resize((image.xip.size() + 255u) & ~std::size_t{255u}, 0u);
    image.data.assign(bytes.begin() + ram.offset, bytes.begin() + ram.offset + ram.file_size);
    image.data_address = ram.address;
    image.bss_address = ram.address + ram.file_size;
    image.bss_size = ram.memory_size - ram.file_size;
    image.entry_offset = entry_address - xip.address;
    if (!collect_relocations(bytes, xip, ram, image.relocations, error)) return false;
    return true;
}

bool read_sram_application_elf(
    const std::string& path,
    ElfSramApplicationImage& image,
    std::string& error) {
    const std::vector<std::uint8_t> storage = read_file(path, error);
    if (!error.empty()) return false;
    const std::span<const std::uint8_t> bytes(storage);
    if (bytes.size() < 52u || bytes[0] != 0x7fu || bytes[1] != 'E' || bytes[2] != 'L' ||
        bytes[3] != 'F' || bytes[4] != 1u || bytes[5] != 1u || bytes[6] != 1u ||
        read_u16(bytes, 16u) != 2u || read_u16(bytes, 18u) != 40u ||
        read_u16(bytes, 40u) != 52u) {
        error = "SRAM input is not a little-endian ARM ELF32 executable";
        return false;
    }

    const std::uint32_t entry_address = read_u32(bytes, 24u) & ~1u;
    const std::uint32_t program_offset = read_u32(bytes, 28u);
    const std::uint16_t program_entry_size = read_u16(bytes, 42u);
    const std::uint16_t program_count = read_u16(bytes, 44u);
    if (program_entry_size != 32u || program_count == 0u ||
        !range_valid(program_offset, static_cast<std::size_t>(program_count) * program_entry_size,
                     bytes.size())) {
        error = "SRAM ELF program-header table is missing or malformed";
        return false;
    }

    LoadSegment code;
    LoadSegment ram;
    bool found_code = false;
    bool found_ram = false;
    for (std::uint16_t index = 0; index < program_count; ++index) {
        const std::size_t offset = program_offset + static_cast<std::size_t>(index) * program_entry_size;
        if (read_u32(bytes, offset) != pt_load) continue;
        const LoadSegment segment{
            read_u32(bytes, offset + 4u), read_u32(bytes, offset + 8u),
            read_u32(bytes, offset + 16u), read_u32(bytes, offset + 20u),
            read_u32(bytes, offset + 24u)};
        if (!range_valid(segment.offset, segment.file_size, bytes.size()) ||
            segment.memory_size < segment.file_size) {
            error = "SRAM ELF LOAD segment is outside the file or has invalid sizes";
            return false;
        }
        if (segment.address == CALC_CAPP_APP_RAM_ADDRESS_V0 &&
            segment.flags == (pf_read | pf_execute)) {
            if (found_code) {
                error = "SRAM ELF has more than one executable LOAD segment";
                return false;
            }
            code = segment;
            found_code = true;
        } else if (segment.address == CALC_CAPP_SRAM_DATA_ADDRESS_V0 &&
                   (segment.flags & (pf_read | pf_write)) == (pf_read | pf_write) &&
                   (segment.flags & pf_execute) == 0u) {
            if (found_ram) {
                error = "SRAM ELF has more than one writable LOAD segment";
                return false;
            }
            ram = segment;
            found_ram = true;
        } else if (segment.file_size != 0u || segment.memory_size != 0u) {
            error = "SRAM ELF contains an unexpected LOAD segment";
            return false;
        }
    }

    const std::uint64_t code_end = static_cast<std::uint64_t>(code.address) + code.memory_size;
    const std::uint64_t ram_end = static_cast<std::uint64_t>(ram.address) + ram.memory_size;
    if (!found_code || !found_ram || code.file_size == 0u ||
        code.memory_size != code.file_size || ram.file_size == 0u ||
        code_end > CALC_CAPP_SRAM_CODE_LIMIT_V0 || ram_end > CALC_CAPP_APP_RAM_LIMIT_V0 ||
        entry_address < code.address || entry_address >= code_end) {
        error = "SRAM ELF exceeds the version 0 SRAM execution layout";
        return false;
    }

    image.code.assign(bytes.begin() + code.offset, bytes.begin() + code.offset + code.file_size);
    image.data.assign(bytes.begin() + ram.offset, bytes.begin() + ram.offset + ram.file_size);
    image.code_address = code.address;
    image.data_address = ram.address;
    image.bss_address = ram.address + ram.file_size;
    image.bss_size = ram.memory_size - ram.file_size;
    image.entry_offset = entry_address - code.address;
    return true;
}

}  // namespace calc::capp
