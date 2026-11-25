#include <calc/resource_layout.hpp>

#include "capp_reader.hpp"

#include <calc/sha256.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace calc::capp {
namespace {

constexpr std::size_t minimum_header_size = CALC_CAPP_HEADER_SIZE_V0;
constexpr std::uint32_t maximum_metadata_size = 4U * 1024U;
constexpr std::uint32_t minimum_stack_size = 4U * 1024U;
constexpr std::uint32_t maximum_stack_size = 64U * 1024U;

struct FileRange {
    std::uint32_t offset{};
    std::uint32_t size{};
};

struct MemoryRange {
    std::uint32_t address{};
    std::uint32_t size{};
};

std::uint16_t read_u16(const std::span<const std::uint8_t> bytes, const std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1U]) << 8U);
}

std::uint32_t read_u32(const std::span<const std::uint8_t> bytes, const std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (static_cast<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (static_cast<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

bool range_is_valid(const std::uint32_t offset, const std::uint32_t size,
                    const std::uint32_t file_size) {
    return offset <= file_size && size <= (file_size - offset);
}

bool aligned(const std::uint32_t value, const std::uint32_t alignment) {
    return alignment != 0U && (alignment & (alignment - 1U)) == 0U &&
           (value & (alignment - 1U)) == 0U;
}

bool all_zero(const std::span<const std::uint8_t> bytes) {
    return std::all_of(bytes.begin(), bytes.end(), [](const std::uint8_t value) { return value == 0U; });
}

bool valid_utf8_text(const std::span<const std::uint8_t> bytes) {
    std::size_t index = 0;
    while (index < bytes.size()) {
        const std::uint8_t first = bytes[index];
        if (first <= 0x7fU) {
            if (first < 0x20U || first == 0x7fU) {
                return false;
            }
            ++index;
            continue;
        }

        std::size_t continuation_count{};
        std::uint32_t code_point{};
        std::uint32_t minimum{};
        if ((first & 0xe0U) == 0xc0U) {
            continuation_count = 1;
            code_point = first & 0x1fU;
            minimum = 0x80U;
        } else if ((first & 0xf0U) == 0xe0U) {
            continuation_count = 2;
            code_point = first & 0x0fU;
            minimum = 0x800U;
        } else if ((first & 0xf8U) == 0xf0U) {
            continuation_count = 3;
            code_point = first & 0x07U;
            minimum = 0x10000U;
        } else {
            return false;
        }

        if (continuation_count > bytes.size() - index - 1U) {
            return false;
        }
        for (std::size_t continuation = 0; continuation < continuation_count; ++continuation) {
            const std::uint8_t next = bytes[index + continuation + 1U];
            if ((next & 0xc0U) != 0x80U) {
                return false;
            }
            code_point = (code_point << 6U) | (next & 0x3fU);
        }
        if (code_point < minimum || code_point > 0x10ffffU ||
            (code_point >= 0xd800U && code_point <= 0xdfffU)) {
            return false;
        }
        index += continuation_count + 1U;
    }
    return true;
}

bool valid_resource_name(const std::span<const std::uint8_t> name) {
    if (name.empty() || name.size() > CALC_CAPP_RESOURCE_NAME_BYTES_V0 ||
        name.front() == '/' || name.back() == '/' || !valid_utf8_text(name)) return false;
    std::size_t component = 0U;
    for (std::size_t index = 0U; index <= name.size(); ++index) {
        if (index != name.size() && name[index] != '/') {
            if (name[index] == '\\') return false;
            continue;
        }
        const auto part = name.subspan(component, index - component);
        if (part.empty() || (part.size() == 1U && part[0] == '.') ||
            (part.size() == 2U && part[0] == '.' && part[1] == '.')) return false;
        component = index + 1U;
    }
    return true;
}

int folded_compare(const std::span<const std::uint8_t> left,
                   const std::span<const std::uint8_t> right) {
    const std::size_t count = std::min(left.size(), right.size());
    for (std::size_t index = 0U; index < count; ++index) {
        const auto fold = [](const std::uint8_t value) {
            return value >= 'A' && value <= 'Z'
                ? static_cast<std::uint8_t>(value + ('a' - 'A')) : value;
        };
        const auto a = fold(left[index]);
        const auto b = fold(right[index]);
        if (a < b) return -1;
        if (a > b) return 1;
    }
    return left.size() < right.size() ? -1 : left.size() > right.size() ? 1 : 0;
}

bool parse_metadata(const std::span<const std::uint8_t> section, MetadataV0& metadata,
                    std::string& error) {
    if (section.size() < 16U || section.size() > maximum_metadata_size) {
        error = "metadata section has an invalid size";
        return false;
    }
    if (!std::equal(std::begin(CALC_CAPP_METADATA_MAGIC), std::end(CALC_CAPP_METADATA_MAGIC),
                    section.begin())) {
        error = "invalid META magic";
        return false;
    }
    if (read_u16(section, 4) != 0U || read_u16(section, 6) != 0U ||
        read_u32(section, 8) != section.size() || read_u16(section, 14) != 0U) {
        error = "unsupported or malformed META header";
        return false;
    }
    const std::uint16_t entry_count = read_u16(section, 12);
    if (entry_count < 2U || entry_count > 16U) {
        error = "metadata entry count is outside the version 0 range";
        return false;
    }

    std::array<bool, 5> seen{};
    std::size_t cursor = 16;
    for (std::uint16_t entry_index = 0; entry_index < entry_count; ++entry_index) {
        if (section.size() - cursor < 8U) {
            error = "metadata entry header is truncated";
            return false;
        }
        const std::uint16_t type = read_u16(section, cursor);
        const std::uint16_t flags = read_u16(section, cursor + 2U);
        const std::uint32_t value_size = read_u32(section, cursor + 4U);
        cursor += 8U;
        if (type < CALC_CAPP_METADATA_DISPLAY_NAME || type > CALC_CAPP_METADATA_DESCRIPTION ||
            flags != 0U || seen[type]) {
            error = "metadata contains an unknown type, flags, or duplicate";
            return false;
        }

        const std::array<std::uint32_t, 5> limits = {0U, 32U, 16U, 64U, 160U};
        const bool required = type == CALC_CAPP_METADATA_DISPLAY_NAME ||
                              type == CALC_CAPP_METADATA_VERSION;
        if (value_size > limits[type] || (required && value_size == 0U) ||
            value_size > section.size() - cursor) {
            error = "metadata value has an invalid size";
            return false;
        }

        const auto value = section.subspan(cursor, value_size);
        if (!valid_utf8_text(value)) {
            error = "metadata value is not permitted UTF-8 text";
            return false;
        }
        std::string decoded(reinterpret_cast<const char*>(value.data()), value.size());
        switch (type) {
            case CALC_CAPP_METADATA_DISPLAY_NAME: metadata.display_name = std::move(decoded); break;
            case CALC_CAPP_METADATA_VERSION: metadata.version = std::move(decoded); break;
            case CALC_CAPP_METADATA_AUTHOR: metadata.author = std::move(decoded); break;
            case CALC_CAPP_METADATA_DESCRIPTION: metadata.description = std::move(decoded); break;
            default: break;
        }
        seen[type] = true;
        cursor += value_size;
        const std::size_t padded_cursor = (cursor + 3U) & ~std::size_t{3U};
        if (padded_cursor > section.size() ||
            !all_zero(section.subspan(cursor, padded_cursor - cursor))) {
            error = "metadata padding is malformed";
            return false;
        }
        cursor = padded_cursor;
    }
    if (cursor != section.size() || !seen[CALC_CAPP_METADATA_DISPLAY_NAME] ||
        !seen[CALC_CAPP_METADATA_VERSION]) {
        error = "metadata is missing required fields or has trailing bytes";
        return false;
    }
    return true;
}

bool parse_icon(const std::span<const std::uint8_t> section, IconV0& icon,
                std::string& error) {
    if (section.size() != CALC_CAPP_ICON_BYTES_V0 ||
        !std::equal(std::begin(CALC_CAPP_ICON_MAGIC), std::end(CALC_CAPP_ICON_MAGIC),
                    section.begin())) {
        error = "icon section has invalid size or magic";
        return false;
    }
    const std::uint32_t flags = read_u32(section, 12);
    if (read_u16(section, 4) != CALC_CAPP_ICON_INDEXED4_RGB565 ||
        read_u16(section, 6) != CALC_CAPP_ICON_WIDTH_V0 ||
        read_u16(section, 8) != CALC_CAPP_ICON_HEIGHT_V0 ||
        read_u16(section, 10) != CALC_CAPP_ICON_PALETTE_ENTRIES_V0 ||
        (flags & ~1U) != 0U || read_u16(section, 14) != 0U ||
        read_u16(section, 16) != CALC_CAPP_ICON_HEADER_SIZE_V0 ||
        read_u16(section, 18) != CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0 ||
        read_u32(section, 20) != CALC_CAPP_ICON_BYTES_V0) {
        error = "unsupported or malformed ICON descriptor";
        return false;
    }

    icon.transparent_index_zero = (flags & 1U) != 0U;
    for (std::size_t index = 0; index < icon.palette.size(); ++index) {
        icon.palette[index] = read_u16(section, CALC_CAPP_ICON_HEADER_SIZE_V0 + index * 2U);
    }
    std::copy_n(section.begin() + CALC_CAPP_ICON_HEADER_SIZE_V0 +
                    CALC_CAPP_ICON_PALETTE_BYTES_V0,
                icon.pixels.size(), icon.pixels.begin());
    return true;
}

}  // namespace

bool parse_launcher_sections(const std::span<const std::uint8_t> metadata_bytes,
                             const std::span<const std::uint8_t> icon_bytes,
                             MetadataV0& metadata, IconV0& icon) {
    std::string error;
    return parse_metadata(metadata_bytes, metadata, error) && parse_icon(icon_bytes, icon, error);
}

ParseResult parse_package(const std::span<const std::uint8_t> bytes) {
    ParseResult result;
    if (bytes.size() < minimum_header_size) {
        result.error = "file is smaller than the version 0 header";
        return result;
    }
    if (bytes.size() > CALC_CAPP_MAX_FILE_SIZE_V0) {
        result.error = "file exceeds the version 0 size limit";
        return result;
    }
    if (!std::equal(std::begin(CALC_CAPP_MAGIC), std::end(CALC_CAPP_MAGIC), bytes.begin())) {
        result.error = "invalid CAPP magic";
        return result;
    }

    auto& header = result.header;
    header.format_major = read_u16(bytes, 4);
    header.format_minor = read_u16(bytes, 6);
    header.header_size = read_u32(bytes, 8);
    header.file_size = read_u32(bytes, 12);
    header.flags = read_u32(bytes, 16);
    header.abi_minimum = read_u32(bytes, 20);
    header.abi_maximum = read_u32(bytes, 24);
    std::copy_n(bytes.begin() + 28, CALC_CAPP_APPLICATION_ID_SIZE, header.application_id);
    header.metadata_offset = read_u32(bytes, 44);
    header.metadata_size = read_u32(bytes, 48);
    header.icon_offset = read_u32(bytes, 52);
    header.icon_size = read_u32(bytes, 56);
    header.segment_table_offset = read_u32(bytes, 60);
    header.segment_count = read_u16(bytes, 64);
    header.segment_entry_size = read_u16(bytes, 66);
    header.relocation_table_offset = read_u32(bytes, 68);
    header.relocation_count = read_u32(bytes, 72);
    header.relocation_entry_size = read_u16(bytes, 76);
    header.entry_segment_index = read_u16(bytes, 78);
    header.entry_offset = read_u32(bytes, 80);
    header.requested_stack_size = read_u32(bytes, 84);
    header.requested_heap_size = read_u32(bytes, 88);
    header.hash_offset = read_u32(bytes, 92);
    header.hash_size = read_u16(bytes, 96);
    header.hash_algorithm = read_u16(bytes, 98);
    header.target_id = read_u32(bytes, 100);
    header.execution_model = read_u32(bytes, 104);
    header.alternate_entry_offset = read_u32(bytes, 108);
    header.resource_table_offset = read_u32(bytes, 112);
    header.resource_count = read_u16(bytes, 116);
    header.resource_entry_size = read_u16(bytes, 118);

    const bool xip_only = (header.format_minor == 0U || header.format_minor == 4U) &&
        header.execution_model == CALC_CAPP_EXECUTION_XIP_SLOT_V0;
    const bool hybrid = (header.format_minor == 1U || header.format_minor == 2U ||
                         header.format_minor == CALC_CAPP_RESOURCE_FORMAT) &&
        header.execution_model == CALC_CAPP_EXECUTION_HYBRID_V0;
    const bool relocatable = header.format_minor == 2U || header.format_minor == CALC_CAPP_RESOURCE_FORMAT ||
                             header.format_minor == 4U;
    const bool resource_package = header.format_minor == CALC_CAPP_RESOURCE_FORMAT;
    header.resource_payload_offset = read_u32(bytes, 120U);
    const auto prefix_end = resource_package ? header.resource_payload_offset : header.hash_offset;
    if (resource_package && !valid_resource_layout(prefix_end, header.hash_offset)) {
        result.error = "invalid resource payload boundary";
        return result;
    }
    const auto control_end = resource_package
        ? prefix_end - resource_index_bytes(header.hash_offset - prefix_end) : prefix_end;

    const bool application_id_is_zero =
        std::all_of(std::begin(header.application_id), std::end(header.application_id),
                    [](const std::uint8_t value) { return value == 0U; });
    if (header.format_major != 0U || (!xip_only && !hybrid) ||
        header.header_size != CALC_CAPP_HEADER_SIZE_V0) {
        result.error = "unsupported CAPP format or header size";
        return result;
    }
    if (header.file_size != bytes.size() || header.file_size > CALC_CAPP_MAX_FILE_SIZE_V0) {
        result.error = "declared file size does not match the physical file";
        return result;
    }
    if (header.flags != CALC_CAPP_FLAG_EXECUTABLE || header.abi_minimum > header.abi_maximum ||
        application_id_is_zero || header.target_id != CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S ||
        (xip_only ? !all_zero(bytes.subspan(108, 20))
                : resource_package ? !all_zero(bytes.subspan(124, 4))
                                   : !all_zero(bytes.subspan(112, 16)))) {
        result.error = "header flags, ABI, identity, target, or reserved fields are invalid";
        return result;
    }
    if ((!relocatable && (header.relocation_table_offset != 0U ||
                          header.relocation_count != 0U ||
                          header.relocation_entry_size != 0U)) ||
        (relocatable && (header.relocation_count == 0U ||
                         header.relocation_count > CALC_CAPP_MAX_RELOCATIONS_V0 ||
                         header.relocation_entry_size != CALC_CAPP_RELOCATION_ENTRY_SIZE_V0 ||
                         !aligned(header.relocation_table_offset, 4U)))) {
        result.error = "relocation-table descriptor is invalid";
        return result;
    }
    if ((!resource_package && (header.resource_table_offset != 0U ||
                               header.resource_count != 0U ||
                               header.resource_entry_size != 0U)) ||
        (resource_package && (header.resource_count == 0U ||
                              header.resource_count > CALC_CAPP_MAX_RESOURCES_V0 ||
                              header.resource_entry_size != CALC_CAPP_RESOURCE_ENTRY_SIZE_V0 ||
                              !aligned(header.resource_table_offset, 4U)))) {
        result.error = "resource-directory descriptor is invalid";
        return result;
    }
    if (header.hash_algorithm != CALC_CAPP_HASH_SHA256 || header.hash_size != 32U ||
        header.hash_offset != header.file_size - 32U) {
        result.error = "version 0 requires a final SHA-256 digest";
        return result;
    }
    if (header.metadata_size == 0U || header.metadata_size > maximum_metadata_size ||
        header.icon_size != CALC_CAPP_ICON_BYTES_V0 ||
        header.segment_count != (hybrid ? 6U : 3U) ||
        header.segment_entry_size != CALC_CAPP_SEGMENT_ENTRY_SIZE_V0 ||
        !aligned(header.metadata_offset, 4U) || !aligned(header.icon_offset, 4U) ||
        !aligned(header.segment_table_offset, 4U)) {
        result.error = "top-level section descriptor is invalid";
        return result;
    }

    const std::uint32_t segment_table_size =
        static_cast<std::uint32_t>(header.segment_count) * header.segment_entry_size;
    const std::uint32_t relocation_table_size =
        header.relocation_count * header.relocation_entry_size;
    const std::uint32_t resource_table_size =
        static_cast<std::uint32_t>(header.resource_count) * header.resource_entry_size;
    if (!range_is_valid(header.metadata_offset, header.metadata_size, header.file_size) ||
        !range_is_valid(header.icon_offset, header.icon_size, header.file_size) ||
        !range_is_valid(header.segment_table_offset, segment_table_size, header.file_size) ||
        (relocatable && !range_is_valid(header.relocation_table_offset,
                                        relocation_table_size, header.file_size)) ||
        (resource_package && !range_is_valid(header.resource_table_offset,
                                             resource_table_size, header.file_size)) ||
        !range_is_valid(header.hash_offset, header.hash_size, header.file_size)) {
        result.error = "top-level section range is outside the file";
        return result;
    }

    if (!parse_metadata(bytes.subspan(header.metadata_offset, header.metadata_size),
                        result.metadata, result.error) ||
        !parse_icon(bytes.subspan(header.icon_offset, header.icon_size), result.icon,
                    result.error)) {
        return result;
    }

    std::vector<FileRange> ranges = {
        {0U, CALC_CAPP_HEADER_SIZE_V0},
        {header.metadata_offset, header.metadata_size},
        {header.icon_offset, header.icon_size},
        {header.segment_table_offset, segment_table_size}};
    if (relocatable)
        ranges.push_back({header.relocation_table_offset, relocation_table_size});
    if (resource_package)
        ranges.push_back({header.resource_table_offset, resource_table_size});
    result.segments.reserve(header.segment_count);
    std::array<bool, 7> segment_type_seen{};
    std::vector<MemoryRange> xip_mutable_ranges;
    std::vector<MemoryRange> sram_mutable_ranges;
    std::uint64_t xip_mutable_end = CALC_CAPP_APP_RAM_ADDRESS_V0;
    std::uint64_t sram_mutable_end = CALC_CAPP_SRAM_DATA_ADDRESS_V0;
    for (std::uint16_t index = 0; index < header.segment_count; ++index) {
        const std::size_t offset = header.segment_table_offset +
                                   static_cast<std::size_t>(index) * header.segment_entry_size;
        CalcCappSegmentV0 segment{};
        segment.type = read_u16(bytes, offset);
        segment.flags = read_u16(bytes, offset + 2U);
        segment.file_offset = read_u32(bytes, offset + 4U);
        segment.file_size = read_u32(bytes, offset + 8U);
        segment.memory_address = read_u32(bytes, offset + 12U);
        segment.memory_size = read_u32(bytes, offset + 16U);
        segment.alignment = read_u32(bytes, offset + 20U);
        segment.reserved_0 = read_u32(bytes, offset + 24U);
        segment.reserved_1 = read_u32(bytes, offset + 28U);

        if (segment.type < CALC_CAPP_SEGMENT_XIP_IMAGE ||
            segment.type > (hybrid ? CALC_CAPP_SEGMENT_SRAM_BSS : CALC_CAPP_SEGMENT_BSS) ||
            segment_type_seen[segment.type] || segment.reserved_0 != 0U ||
            segment.reserved_1 != 0U || !aligned(segment.memory_address, segment.alignment)) {
            result.error = "segment type, reserved field, or alignment is invalid";
            return result;
        }
        segment_type_seen[segment.type] = true;

        const std::uint64_t memory_end =
            static_cast<std::uint64_t>(segment.memory_address) + segment.memory_size;
        if (segment.type == CALC_CAPP_SEGMENT_XIP_IMAGE) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_EXECUTE) ||
                segment.memory_address != CALC_CAPP_XIP_ADDRESS_V0 ||
                segment.file_size == 0U || segment.file_size != segment.memory_size ||
                segment.alignment != 256U || !aligned(segment.file_offset, 256U) ||
                !aligned(segment.file_size, 256U) || memory_end > CALC_CAPP_XIP_LIMIT_V0) {
                result.error = "XIP segment violates the version 0 layout";
                return result;
            }
        } else if (segment.type == CALC_CAPP_SEGMENT_DATA) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE) ||
                segment.file_size == 0U || segment.file_size > segment.memory_size ||
                segment.alignment < 8U || !aligned(segment.file_offset, 4U) ||
                segment.memory_address < CALC_CAPP_APP_RAM_ADDRESS_V0 ||
                memory_end > CALC_CAPP_APP_RAM_LIMIT_V0) {
                result.error = "initialized-data segment violates the version 0 layout";
                return result;
            }
            xip_mutable_end = std::max(xip_mutable_end, memory_end);
            xip_mutable_ranges.push_back({segment.memory_address, segment.memory_size});
        } else if (segment.type == CALC_CAPP_SEGMENT_BSS) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE) ||
                segment.file_offset != 0U || segment.file_size != 0U ||
                segment.alignment < 8U || segment.memory_address < CALC_CAPP_APP_RAM_ADDRESS_V0 ||
                memory_end > CALC_CAPP_APP_RAM_LIMIT_V0) {
                result.error = "BSS segment violates the version 0 layout";
                return result;
            }
            xip_mutable_end = std::max(xip_mutable_end, memory_end);
            if (segment.memory_size != 0U) {
                xip_mutable_ranges.push_back({segment.memory_address, segment.memory_size});
            }
        } else if (segment.type == CALC_CAPP_SEGMENT_SRAM_IMAGE) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_EXECUTE) ||
                segment.memory_address != CALC_CAPP_APP_RAM_ADDRESS_V0 ||
                segment.file_size == 0U || segment.file_size != segment.memory_size ||
                segment.alignment < 4U || !aligned(segment.file_offset, 4U) ||
                memory_end > CALC_CAPP_SRAM_CODE_LIMIT_V0) {
                result.error = "SRAM code segment violates the hybrid layout";
                return result;
            }
        } else if (segment.type == CALC_CAPP_SEGMENT_SRAM_DATA) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE) ||
                segment.memory_address != CALC_CAPP_SRAM_DATA_ADDRESS_V0 ||
                segment.file_size == 0U || segment.file_size > segment.memory_size ||
                segment.alignment < 8U || !aligned(segment.file_offset, 4U) ||
                memory_end > CALC_CAPP_APP_RAM_LIMIT_V0) {
                result.error = "SRAM data segment violates the hybrid layout";
                return result;
            }
            sram_mutable_end = std::max(sram_mutable_end, memory_end);
            sram_mutable_ranges.push_back({segment.memory_address, segment.memory_size});
        } else {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE) ||
                segment.file_offset != 0U || segment.file_size != 0U ||
                segment.alignment < 8U || segment.memory_address < CALC_CAPP_SRAM_DATA_ADDRESS_V0 ||
                memory_end > CALC_CAPP_APP_RAM_LIMIT_V0) {
                result.error = "SRAM BSS segment violates the hybrid layout";
                return result;
            }
            sram_mutable_end = std::max(sram_mutable_end, memory_end);
            if (segment.memory_size != 0U)
                sram_mutable_ranges.push_back({segment.memory_address, segment.memory_size});
        }

        if (segment.file_size != 0U) {
            if (!range_is_valid(segment.file_offset, segment.file_size, header.file_size)) {
                result.error = "segment payload is outside the file";
                return result;
            }
            ranges.push_back({segment.file_offset, segment.file_size});
        }
        result.segments.push_back(segment);
    }

    if (relocatable) {
        const auto xip = std::find_if(result.segments.begin(), result.segments.end(),
                                      [](const CalcCappSegmentV0& segment) {
                                          return segment.type == CALC_CAPP_SEGMENT_XIP_IMAGE;
                                      });
        const auto data = std::find_if(result.segments.begin(), result.segments.end(),
                                       [](const CalcCappSegmentV0& segment) {
                                           return segment.type == CALC_CAPP_SEGMENT_DATA;
                                       });
        result.relocations.reserve(header.relocation_count);
        std::uint16_t previous_segment{};
        std::uint32_t previous_offset{};
        for (std::uint32_t index = 0U; index < header.relocation_count; ++index) {
            const std::size_t offset = header.relocation_table_offset +
                static_cast<std::size_t>(index) * header.relocation_entry_size;
            const CalcCappRelocationV0 relocation{
                read_u16(bytes, offset), read_u16(bytes, offset + 2U),
                read_u32(bytes, offset + 4U)};
            const CalcCappSegmentV0* location =
                relocation.location_segment_type == CALC_CAPP_SEGMENT_XIP_IMAGE ? &*xip
                : relocation.location_segment_type == CALC_CAPP_SEGMENT_DATA ? &*data
                                                                             : nullptr;
            if (location == nullptr ||
                relocation.kind != CALC_CAPP_RELOCATION_XIP_DELTA_32 ||
                !aligned(relocation.offset, 4U) || relocation.offset > location->file_size ||
                location->file_size - relocation.offset < 4U ||
                (index != 0U &&
                 (relocation.location_segment_type < previous_segment ||
                  (relocation.location_segment_type == previous_segment &&
                   relocation.offset <= previous_offset)))) {
                result.error = "relocation entry is invalid or out of order";
                return result;
            }
            const std::uint32_t target =
                read_u32(bytes, location->file_offset + relocation.offset) & ~1U;
            const std::uint64_t xip_end =
                static_cast<std::uint64_t>(xip->memory_address) + xip->memory_size;
            if (target < xip->memory_address || target > xip_end) {
                result.error = "relocation target is outside the linked XIP image";
                return result;
            }
            result.relocations.push_back(relocation);
            previous_segment = relocation.location_segment_type;
            previous_offset = relocation.offset;
        }
    }

    for (std::size_t i = 0; i < ranges.size(); ++i) {
        if (!range_is_valid(ranges[i].offset, ranges[i].size, control_end)) {
            result.error = "control section outside verified prefix";
            return result;
        }
    }
    if (resource_package) {
        result.resources.reserve(header.resource_count);
        std::array<std::uint8_t, CALC_CAPP_RESOURCE_NAME_BYTES_V0> previous{};
        std::size_t previous_size{};
        for (std::uint32_t index = 0U; index < header.resource_count; ++index) {
            const std::size_t offset = header.resource_table_offset +
                static_cast<std::size_t>(index) * header.resource_entry_size;
            const std::uint16_t name_size = read_u16(bytes, offset);
            const std::uint16_t flags = read_u16(bytes, offset + 2U);
            const std::uint32_t file_offset = read_u32(bytes, offset + 4U);
            const std::uint32_t file_size = read_u32(bytes, offset + 8U);
            const std::uint32_t reserved = read_u32(bytes, offset + 12U);
            if (name_size == 0U || name_size > CALC_CAPP_RESOURCE_NAME_BYTES_V0 ||
                flags != 0U || reserved != 0U || file_offset < prefix_end || !aligned(file_offset, 4U) ||
                !range_is_valid(file_offset, file_size, header.hash_offset)) {
                result.error = "resource entry is invalid";
                return result;
            }
            const auto name = bytes.subspan(offset + 16U, name_size);
            if (!valid_resource_name(name) ||
                !all_zero(bytes.subspan(offset + 16U + name_size,
                                        CALC_CAPP_RESOURCE_NAME_BYTES_V0 - name_size)) ||
                (index != 0U && folded_compare(
                    std::span<const std::uint8_t>(previous).first(previous_size), name) >= 0)) {
                result.error = "resource name is invalid, duplicated, or out of order";
                return result;
            }
            std::copy(name.begin(), name.end(), previous.begin());
            previous_size = name.size();
            result.resources.push_back({
                std::string(reinterpret_cast<const char*>(name.data()), name.size()),
                file_offset, file_size});
            if (file_size != 0U) ranges.push_back({file_offset, file_size});
        }
    }

    const auto ranges_overlap = [](std::vector<MemoryRange>& mutable_ranges) {
        std::sort(mutable_ranges.begin(), mutable_ranges.end(),
              [](const MemoryRange& left, const MemoryRange& right) {
                  return left.address < right.address;
              });
        for (std::size_t index = 1; index < mutable_ranges.size(); ++index) {
            const std::uint64_t previous_end =
                static_cast<std::uint64_t>(mutable_ranges[index - 1U].address) +
                mutable_ranges[index - 1U].size;
            if (mutable_ranges[index].address < previous_end) return true;
        }
        return false;
    };
    if (ranges_overlap(xip_mutable_ranges) || ranges_overlap(sram_mutable_ranges)) {
        result.error = "mutable segment memory ranges overlap";
        return result;
    }

    if (header.entry_segment_index >= result.segments.size() ||
        result.segments[header.entry_segment_index].type != CALC_CAPP_SEGMENT_XIP_IMAGE ||
        (header.entry_offset & 1U) != 0U ||
        header.entry_offset >= result.segments[header.entry_segment_index].memory_size ||
        header.requested_stack_size < minimum_stack_size ||
        header.requested_stack_size > maximum_stack_size ||
        !aligned(header.requested_stack_size, 8U) ||
        !aligned(header.requested_heap_size, 8U) ||
        xip_mutable_end + header.requested_heap_size + header.requested_stack_size >
            CALC_CAPP_APP_RAM_LIMIT_V0 ||
        (hybrid && (header.alternate_entry_offset & 1U) != 0U) ||
        (hybrid && header.alternate_entry_offset >= result.segments[3].memory_size) ||
        (hybrid && sram_mutable_end + header.requested_heap_size +
                       header.requested_stack_size > CALC_CAPP_APP_RAM_LIMIT_V0)) {
        result.error = "entry point or application SRAM request is invalid";
        return result;
    }

    std::sort(ranges.begin(), ranges.end(), [](const FileRange& left, const FileRange& right) {
        return left.offset < right.offset;
    });
    for (std::size_t index = 1; index < ranges.size(); ++index) {
        const std::uint64_t previous_end =
            static_cast<std::uint64_t>(ranges[index - 1U].offset) + ranges[index - 1U].size;
        if (ranges[index].offset < previous_end) {
            result.error = "package sections overlap";
            return result;
        }
    }

    // Offline validation also checks resource bytes, including a partial final chunk.
    if (resource_package) {
        auto digest_offset = control_end;
        for (auto pos = prefix_end; pos < header.hash_offset; pos += CALC_CAPP_RESOURCE_CHUNK_BYTES) {
            const auto length = std::min<std::uint32_t>(CALC_CAPP_RESOURCE_CHUNK_BYTES, header.hash_offset - pos);
            const auto actual = sha256(bytes.subspan(pos, length));
            if (!std::equal(actual.begin(), actual.end(), bytes.begin() + digest_offset)) {
                result.error = "resource chunk SHA-256 mismatch";
                return result;
            }
            digest_offset += 32U;
        }
    }
    const Sha256Digest calculated = sha256(bytes.first(prefix_end));
    if (!std::equal(calculated.begin(), calculated.end(), bytes.begin() + header.hash_offset)) {
        result.error = "SHA-256 digest does not match package contents";
        return result;
    }

    result.valid = true;
    return result;
}

ParseResult parse_header(const std::span<const std::uint8_t> bytes) {
    return parse_package(bytes);
}

std::vector<std::uint8_t> read_file(const std::string& path, std::string& error) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        error = "could not open file";
        return {};
    }

    const auto end = stream.tellg();
    if (end < 0) {
        error = "could not determine file size";
        return {};
    }

    const auto unsigned_size = static_cast<unsigned long long>(end);
    if (unsigned_size > static_cast<unsigned long long>(std::numeric_limits<std::size_t>::max())) {
        error = "file is too large for this host";
        return {};
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(unsigned_size));
    stream.seekg(0, std::ios::beg);
    if (!bytes.empty()) {
        stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    if (!stream) {
        error = "could not read complete file";
        return {};
    }
    return bytes;
}

std::string format_application_id(const std::uint8_t* id) {
    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (std::size_t index = 0; index < CALC_CAPP_APPLICATION_ID_SIZE; ++index) {
        output << std::setw(2) << static_cast<unsigned int>(id[index]);
        if (index == 3U || index == 5U || index == 7U || index == 9U) {
            output << '-';
        }
    }
    return output.str();
}

}  // namespace calc::capp
