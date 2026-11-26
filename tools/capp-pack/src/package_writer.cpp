#include <calc/resource_layout.hpp>

#include "package_writer.hpp"

#include <calc/sha256.hpp>

#include <calc/api.h>
#include <calc/capp_format.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace calc::capp {
namespace {

void write_u16(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1u] = static_cast<std::uint8_t>(value >> 8u);
}

void write_u32(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1u] = static_cast<std::uint8_t>(value >> 8u);
    bytes[offset + 2u] = static_cast<std::uint8_t>(value >> 16u);
    bytes[offset + 3u] = static_cast<std::uint8_t>(value >> 24u);
}

std::uint32_t align_up(const std::uint32_t value, const std::uint32_t alignment) {
    return (value + alignment - 1u) & ~(alignment - 1u);
}

void append_u16(std::vector<std::uint8_t>& bytes, const std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8u));
}

void append_u32(std::vector<std::uint8_t>& bytes, const std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8u));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16u));
    bytes.push_back(static_cast<std::uint8_t>(value >> 24u));
}

void append_metadata(std::vector<std::uint8_t>& metadata, const std::uint16_t type,
                     const std::string_view value) {
    append_u16(metadata, type);
    append_u16(metadata, 0u);
    append_u32(metadata, static_cast<std::uint32_t>(value.size()));
    metadata.insert(metadata.end(), value.begin(), value.end());
    while (metadata.size() % 4u != 0u) metadata.push_back(0u);
}

void write_segment(const std::span<std::uint8_t> bytes, const std::size_t offset,
                   const std::uint16_t type, const std::uint16_t flags,
                   const std::uint32_t file_offset, const std::uint32_t file_size,
                   const std::uint32_t memory_address, const std::uint32_t memory_size,
                   const std::uint32_t alignment) {
    write_u16(bytes, offset, type);
    write_u16(bytes, offset + 2u, flags);
    write_u32(bytes, offset + 4u, file_offset);
    write_u32(bytes, offset + 8u, file_size);
    write_u32(bytes, offset + 12u, memory_address);
    write_u32(bytes, offset + 16u, memory_size);
    write_u32(bytes, offset + 20u, alignment);
}

std::uint8_t fold_ascii(const std::uint8_t value) {
    return value >= 'A' && value <= 'Z'
        ? static_cast<std::uint8_t>(value + ('a' - 'A')) : value;
}

int folded_compare(const std::string_view left, const std::string_view right) {
    const std::size_t count = std::min(left.size(), right.size());
    for (std::size_t index = 0U; index < count; ++index) {
        const std::uint8_t a = fold_ascii(static_cast<std::uint8_t>(left[index]));
        const std::uint8_t b = fold_ascii(static_cast<std::uint8_t>(right[index]));
        if (a < b) return -1;
        if (a > b) return 1;
    }
    return left.size() < right.size() ? -1 : left.size() > right.size() ? 1 : 0;
}

bool valid_resource_name(const std::string_view name) {
    if (name.empty() || name.size() > CALC_CAPP_RESOURCE_NAME_BYTES_V0 ||
        name.front() == '/' || name.back() == '/') return false;
    std::size_t component = 0U;
    for (std::size_t index = 0U; index <= name.size(); ++index) {
        if (index != name.size() && name[index] != '/') {
            const auto byte = static_cast<unsigned char>(name[index]);
            if (name[index] == '\\' || byte < 0x20U || byte == 0x7fU) return false;
            continue;
        }
        const std::string_view part = name.substr(component, index - component);
        if (part.empty() || part == "." || part == "..") return false;
        component = index + 1U;
    }
    return true;
}

}  // namespace

std::vector<std::uint8_t> create_package(const PackageSpec& spec, std::string& error) {
    if (spec.image.xip.empty() || spec.image.xip.size() % 256u != 0u ||
        spec.image.data.empty() || spec.image.xip.size() > UINT32_MAX ||
        !calc_capp_valid_flags(CALC_CAPP_FLAG_EXECUTABLE | spec.startup_flags) ||
        spec.image.data.size() > UINT32_MAX || spec.abi_minimum > spec.abi_maximum ||
        spec.abi_maximum > CALC_ABI_VERSION ||
        !calc_abi_is_compatible(spec.abi_minimum, spec.abi_maximum)) {
        error = "ELF images are empty, oversized, or not aligned for version 0";
        return {};
    }
    const bool hybrid = !spec.sram_image.code.empty();
    const bool relocatable = !spec.image.relocations.empty();
    const bool resource_package = !spec.resources.empty();
    if (hybrid && (spec.sram_image.data.empty() ||
                   spec.sram_image.code.size() > UINT32_MAX ||
                   spec.sram_image.data.size() > UINT32_MAX ||
                   spec.image.relocations.size() > CALC_CAPP_MAX_RELOCATIONS_V0 ||
                   spec.sram_image.code_address != CALC_CAPP_APP_RAM_ADDRESS_V0 ||
                   spec.sram_image.data_address != CALC_CAPP_SRAM_DATA_ADDRESS_V0)) {
        error = "SRAM ELF images are empty, oversized, or outside the hybrid layout";
        return {};
    }
    if (resource_package && (!hybrid || !relocatable ||
                             spec.resources.size() > CALC_CAPP_MAX_RESOURCES_V0)) {
        error = "resources require a relocatable hybrid image and at most 32 entries";
        return {};
    }
    for (std::size_t index = 0U; index < spec.resources.size(); ++index) {
        const auto& resource = spec.resources[index];
        if (!valid_resource_name(resource.name) || resource.bytes.size() > UINT32_MAX ||
            (index != 0U && folded_compare(spec.resources[index - 1U].name,
                                           resource.name) >= 0)) {
            error = "resource names are invalid, duplicated, or not deterministically sorted";
            return {};
        }
    }

    std::vector<std::uint8_t> metadata(16u, 0u);
    std::copy(std::begin(CALC_CAPP_METADATA_MAGIC), std::end(CALC_CAPP_METADATA_MAGIC),
              metadata.begin());
    append_metadata(metadata, CALC_CAPP_METADATA_DISPLAY_NAME, spec.display_name);
    append_metadata(metadata, CALC_CAPP_METADATA_VERSION, spec.version);
    std::uint16_t entry_count = 2u;
    if (!spec.author.empty()) {
        append_metadata(metadata, CALC_CAPP_METADATA_AUTHOR, spec.author);
        ++entry_count;
    }
    if (!spec.description.empty()) {
        append_metadata(metadata, CALC_CAPP_METADATA_DESCRIPTION, spec.description);
        ++entry_count;
    }
    write_u32(metadata, 8u, static_cast<std::uint32_t>(metadata.size()));
    write_u16(metadata, 12u, entry_count);

    std::vector<std::uint8_t> icon(CALC_CAPP_ICON_BYTES_V0, 0u);
    std::copy(std::begin(CALC_CAPP_ICON_MAGIC), std::end(CALC_CAPP_ICON_MAGIC), icon.begin());
    write_u16(icon, 4u, CALC_CAPP_ICON_INDEXED4_RGB565);
    write_u16(icon, 6u, CALC_CAPP_ICON_WIDTH_V0);
    write_u16(icon, 8u, CALC_CAPP_ICON_HEIGHT_V0);
    write_u16(icon, 10u, CALC_CAPP_ICON_PALETTE_ENTRIES_V0);
    write_u32(icon, 12u, spec.icon.transparent_index_zero ? 1u : 0u);
    write_u16(icon, 16u, CALC_CAPP_ICON_HEADER_SIZE_V0);
    write_u16(icon, 18u, CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0);
    write_u32(icon, 20u, CALC_CAPP_ICON_BYTES_V0);
    for (std::size_t index = 0; index < spec.icon.palette.size(); ++index) {
        write_u16(icon, CALC_CAPP_ICON_HEADER_SIZE_V0 + index * 2u, spec.icon.palette[index]);
    }
    std::copy(spec.icon.pixels.begin(), spec.icon.pixels.end(),
              icon.begin() + CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0);

    const std::uint32_t metadata_offset = CALC_CAPP_HEADER_SIZE_V0;
    const std::uint32_t icon_offset =
        align_up(metadata_offset + static_cast<std::uint32_t>(metadata.size()), 4u);
    const std::uint32_t segment_table_offset = icon_offset + CALC_CAPP_ICON_BYTES_V0;
    const std::uint32_t segment_count = hybrid ? 6u : 3u;
    const std::uint32_t relocation_table_offset = relocatable
        ? align_up(segment_table_offset +
                       segment_count * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0, 4u)
        : 0u;
    const std::uint32_t relocation_count = relocatable
        ? static_cast<std::uint32_t>(spec.image.relocations.size()) : 0u;
    const std::uint32_t relocation_table_size =
        relocation_count * CALC_CAPP_RELOCATION_ENTRY_SIZE_V0;
    const std::uint32_t resource_table_offset = resource_package
        ? align_up(relocation_table_offset + relocation_table_size, 4U) : 0U;
    const std::uint32_t resource_table_size = resource_package
        ? static_cast<std::uint32_t>(spec.resources.size()) *
              CALC_CAPP_RESOURCE_ENTRY_SIZE_V0 : 0U;
    const std::uint32_t xip_offset = align_up(
        resource_package ? resource_table_offset + resource_table_size
                    : relocatable ? relocation_table_offset + relocation_table_size
                    : segment_table_offset +
                          segment_count * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
        256u);
    const std::uint32_t xip_size = static_cast<std::uint32_t>(spec.image.xip.size());
    const std::uint32_t data_offset = xip_offset + xip_size;
    const std::uint32_t data_size = static_cast<std::uint32_t>(spec.image.data.size());
    const std::uint32_t sram_code_offset = align_up(data_offset + data_size, 4u);
    const std::uint32_t sram_code_size =
        hybrid ? static_cast<std::uint32_t>(spec.sram_image.code.size()) : 0u;
    const std::uint32_t sram_data_offset = align_up(sram_code_offset + sram_code_size, 4u);
    const std::uint32_t sram_data_size =
        hybrid ? static_cast<std::uint32_t>(spec.sram_image.data.size()) : 0u;
    std::vector<std::uint32_t> resource_offsets(spec.resources.size());
    std::uint64_t payload_end = hybrid ? sram_data_offset + sram_data_size
                                       : data_offset + data_size;
    const auto index_offset = align_up(static_cast<std::uint32_t>(payload_end), 4U);
    if (resource_package) payload_end = index_offset;
    for (std::size_t index = 0U; index < spec.resources.size(); ++index) {
        payload_end = align_up(static_cast<std::uint32_t>(payload_end), 4U);
        resource_offsets[index] = static_cast<std::uint32_t>(payload_end);
        payload_end += spec.resources[index].bytes.size();
        if (payload_end > CALC_CAPP_MAX_FILE_SIZE_V0 - 32U) {
            error = "assembled package exceeds the version 0 file-size limit";
            return {};
        }
    }
    const auto index_size = resource_package
        ? resource_index_bytes(static_cast<std::uint32_t>(payload_end) - index_offset) : 0U;
    const auto payload_offset = index_offset + index_size;
    for (auto& offset : resource_offsets) offset += index_size;
    payload_end += index_size;
    const std::uint32_t hash_offset = static_cast<std::uint32_t>(payload_end);
    const std::uint32_t file_size = hash_offset + 32u;
    if (file_size > CALC_CAPP_MAX_FILE_SIZE_V0) {
        error = "assembled package exceeds the version 0 file-size limit";
        return {};
    }

    std::vector<std::uint8_t> bytes(file_size, 0u);
    std::copy(std::begin(CALC_CAPP_MAGIC), std::end(CALC_CAPP_MAGIC), bytes.begin());
    write_u16(bytes, 6u, resource_package ? CALC_CAPP_RESOURCE_FORMAT :
        hybrid ? (relocatable ? 2u : 1u) : (relocatable ? 4u : 0u));
    write_u32(bytes, 8u, CALC_CAPP_HEADER_SIZE_V0);
    write_u32(bytes, 12u, file_size);
    write_u32(bytes, 16u, CALC_CAPP_FLAG_EXECUTABLE | spec.startup_flags);
    write_u32(bytes, 20u, spec.abi_minimum);
    write_u32(bytes, 24u, spec.abi_maximum);
    std::copy(spec.application_id.begin(), spec.application_id.end(), bytes.begin() + 28u);
    write_u32(bytes, 44u, metadata_offset);
    write_u32(bytes, 48u, static_cast<std::uint32_t>(metadata.size()));
    write_u32(bytes, 52u, icon_offset);
    write_u32(bytes, 56u, CALC_CAPP_ICON_BYTES_V0);
    write_u32(bytes, 60u, segment_table_offset);
    write_u16(bytes, 64u, static_cast<std::uint16_t>(segment_count));
    write_u16(bytes, 66u, CALC_CAPP_SEGMENT_ENTRY_SIZE_V0);
    if (relocatable) {
        write_u32(bytes, 68u, relocation_table_offset);
        write_u32(bytes, 72u, relocation_count);
        write_u16(bytes, 76u, CALC_CAPP_RELOCATION_ENTRY_SIZE_V0);
    }
    write_u16(bytes, 78u, 0u);
    write_u32(bytes, 80u, spec.image.entry_offset);
    write_u32(bytes, 84u, spec.stack_size);
    write_u32(bytes, 88u, spec.heap_size);
    write_u32(bytes, 92u, hash_offset);
    write_u16(bytes, 96u, 32u);
    write_u16(bytes, 98u, CALC_CAPP_HASH_SHA256);
    write_u32(bytes, 100u, CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S);
    write_u32(bytes, 104u, hybrid ? CALC_CAPP_EXECUTION_HYBRID_V0
                                  : CALC_CAPP_EXECUTION_XIP_SLOT_V0);
    if (hybrid) write_u32(bytes, 108u, spec.sram_image.entry_offset);
    if (resource_package) {
        write_u32(bytes, 120U, payload_offset);
        write_u32(bytes, 112U, resource_table_offset);
        write_u16(bytes, 116U, static_cast<std::uint16_t>(spec.resources.size()));
        write_u16(bytes, 118U, CALC_CAPP_RESOURCE_ENTRY_SIZE_V0);
    }

    std::copy(metadata.begin(), metadata.end(), bytes.begin() + metadata_offset);
    std::copy(icon.begin(), icon.end(), bytes.begin() + icon_offset);
    write_segment(bytes, segment_table_offset, CALC_CAPP_SEGMENT_XIP_IMAGE,
                  CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_EXECUTE,
                  xip_offset, xip_size, CALC_CAPP_XIP_ADDRESS_V0, xip_size, 256u);
    write_segment(bytes, segment_table_offset + CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                  CALC_CAPP_SEGMENT_DATA, CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE,
                  data_offset, data_size, spec.image.data_address, data_size, 8u);
    write_segment(bytes, segment_table_offset + 2u * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                  CALC_CAPP_SEGMENT_BSS, CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE,
                  0u, 0u, spec.image.bss_address, spec.image.bss_size, 8u);
    if (hybrid) {
        write_segment(bytes, segment_table_offset + 3u * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                      CALC_CAPP_SEGMENT_SRAM_IMAGE,
                      CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_EXECUTE,
                      sram_code_offset, sram_code_size, spec.sram_image.code_address,
                      sram_code_size, 4u);
        write_segment(bytes, segment_table_offset + 4u * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                      CALC_CAPP_SEGMENT_SRAM_DATA,
                      CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE,
                      sram_data_offset, sram_data_size, spec.sram_image.data_address,
                      sram_data_size, 8u);
        write_segment(bytes, segment_table_offset + 5u * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                      CALC_CAPP_SEGMENT_SRAM_BSS,
                      CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE,
                      0u, 0u, spec.sram_image.bss_address, spec.sram_image.bss_size, 8u);
    }
    if (relocatable) {
        for (std::size_t index = 0U; index < spec.image.relocations.size(); ++index) {
            const auto& relocation = spec.image.relocations[index];
            const std::size_t offset = relocation_table_offset +
                index * CALC_CAPP_RELOCATION_ENTRY_SIZE_V0;
            write_u16(bytes, offset, relocation.location_segment_type);
            write_u16(bytes, offset + 2U, relocation.kind);
            write_u32(bytes, offset + 4U, relocation.offset);
        }
    }
    if (resource_package) {
        for (std::size_t index = 0U; index < spec.resources.size(); ++index) {
            const auto& resource = spec.resources[index];
            const std::size_t offset = resource_table_offset +
                index * CALC_CAPP_RESOURCE_ENTRY_SIZE_V0;
            write_u16(bytes, offset, static_cast<std::uint16_t>(resource.name.size()));
            write_u32(bytes, offset + 4U, resource_offsets[index]);
            write_u32(bytes, offset + 8U,
                      static_cast<std::uint32_t>(resource.bytes.size()));
            std::copy(resource.name.begin(), resource.name.end(), bytes.begin() + offset + 16U);
        }
    }
    std::copy(spec.image.xip.begin(), spec.image.xip.end(), bytes.begin() + xip_offset);
    std::copy(spec.image.data.begin(), spec.image.data.end(), bytes.begin() + data_offset);
    if (hybrid) {
        std::copy(spec.sram_image.code.begin(), spec.sram_image.code.end(),
                  bytes.begin() + sram_code_offset);
        std::copy(spec.sram_image.data.begin(), spec.sram_image.data.end(),
                  bytes.begin() + sram_data_offset);
    }
    for (std::size_t index = 0U; index < spec.resources.size(); ++index) {
        std::copy(spec.resources[index].bytes.begin(), spec.resources[index].bytes.end(),
                  bytes.begin() + resource_offsets[index]);
    }
    const std::span<const std::uint8_t> content(bytes);
    if (resource_package) {
        std::uint32_t digest_offset = index_offset;
        for (auto pos = payload_offset; pos < hash_offset; pos += CALC_CAPP_RESOURCE_CHUNK_BYTES) {
            const auto length = std::min<std::uint32_t>(CALC_CAPP_RESOURCE_CHUNK_BYTES, hash_offset - pos);
            const auto chunk_digest = sha256(content.subspan(pos, length));
            std::copy(chunk_digest.begin(), chunk_digest.end(), bytes.begin() + digest_offset);
            digest_offset += 32U;
        }
    }
    const Sha256Digest digest = sha256(content.first(resource_package ? payload_offset : hash_offset));
    std::copy(digest.begin(), digest.end(), bytes.begin() + hash_offset);

    const ParseResult parsed = parse_package(bytes);
    if (!parsed.valid) {
        error = "assembled package failed self-validation: " + parsed.error;
        return {};
    }
    return bytes;
}

}  // namespace calc::capp
