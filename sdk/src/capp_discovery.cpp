#include <calc/resource_layout.hpp>

#include <calc/capp_discovery.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::capp {
namespace {

std::uint16_t read_u16(const std::span<const std::uint8_t> bytes,
                       const std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1U]) << 8U);
}

std::uint32_t read_u32(const std::span<const std::uint8_t> bytes,
                       const std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (static_cast<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (static_cast<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

bool all_zero(const std::span<const std::uint8_t> bytes) {
    return std::all_of(bytes.begin(), bytes.end(),
                       [](const std::uint8_t value) { return value == 0U; });
}

bool range_valid(const std::uint32_t offset, const std::uint32_t size,
                 const std::uint32_t limit) {
    return offset <= limit && size <= limit - offset;
}

bool aligned(const std::uint32_t value, const std::uint32_t alignment) {
    return value % alignment == 0U;
}

}  // namespace

bool decode_discovery_header(const std::span<const std::uint8_t> bytes,
                             const std::uint32_t physical_size,
                             const std::uint32_t shell_abi_version,
                             DiscoveryHeader& header) {
    if (bytes.size() != CALC_CAPP_HEADER_SIZE_V0 ||
        physical_size < CALC_CAPP_HEADER_SIZE_V0 ||
        physical_size > CALC_CAPP_MAX_FILE_SIZE_V0 ||
        !std::equal(std::begin(CALC_CAPP_MAGIC), std::end(CALC_CAPP_MAGIC),
                    bytes.begin())) {
        return false;
    }

    const std::uint16_t format_major = read_u16(bytes, 4U);
    const std::uint16_t format_minor = read_u16(bytes, 6U);
    const std::uint32_t abi_minimum = read_u32(bytes, 20U);
    const std::uint32_t abi_maximum = read_u32(bytes, 24U);
    const std::uint32_t metadata_offset = read_u32(bytes, 44U);
    const std::uint32_t metadata_size = read_u32(bytes, 48U);
    const std::uint32_t icon_offset = read_u32(bytes, 52U);
    const std::uint32_t icon_size = read_u32(bytes, 56U);
    const std::uint32_t segment_table_offset = read_u32(bytes, 60U);
    const std::uint16_t segment_count = read_u16(bytes, 64U);
    const std::uint16_t segment_entry_size = read_u16(bytes, 66U);
    const std::uint32_t relocation_table_offset = read_u32(bytes, 68U);
    const std::uint32_t relocation_count = read_u32(bytes, 72U);
    const std::uint16_t relocation_entry_size = read_u16(bytes, 76U);
    const std::uint32_t hash_offset = read_u32(bytes, 92U);
    const std::uint16_t hash_size = read_u16(bytes, 96U);
    const std::uint16_t hash_algorithm = read_u16(bytes, 98U);
    const std::uint32_t execution_model = read_u32(bytes, 104U);
    const std::uint32_t alternate_entry = read_u32(bytes, 108U);
    const std::uint32_t resource_table_offset = read_u32(bytes, 112U);
    const std::uint16_t resource_count = read_u16(bytes, 116U);
    const std::uint16_t resource_entry_size = read_u16(bytes, 118U);
    const bool xip_only = (format_minor == 0U || format_minor == 4U) &&
        execution_model == CALC_CAPP_EXECUTION_XIP_SLOT_V0;
    const bool hybrid = (format_minor == 1U || format_minor == 2U ||
                         format_minor == CALC_CAPP_RESOURCE_FORMAT) &&
        execution_model == CALC_CAPP_EXECUTION_HYBRID_V0;
    const bool relocatable = format_minor == 2U || format_minor == CALC_CAPP_RESOURCE_FORMAT || format_minor == 4U;
    const bool resource_package = format_minor == CALC_CAPP_RESOURCE_FORMAT;

    if (format_major != 0U || (!xip_only && !hybrid) ||
        read_u32(bytes, 8U) != CALC_CAPP_HEADER_SIZE_V0 ||
        read_u32(bytes, 12U) != physical_size ||
        !calc_capp_valid_flags(read_u32(bytes, 16U)) ||
        abi_minimum > abi_maximum || shell_abi_version < abi_minimum ||
        shell_abi_version > abi_maximum ||
        read_u32(bytes, 100U) != CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S ||
        (xip_only ? !all_zero(bytes.subspan(108U, 20U))
                : ((alternate_entry & 1U) != 0U ||
                   (resource_package ? !all_zero(bytes.subspan(124U, 4U))
                                     : !all_zero(bytes.subspan(112U, 16U)))))) {
        return false;
    }

    const bool id_is_zero = all_zero(bytes.subspan(28U, CALC_CAPP_APPLICATION_ID_SIZE));
    const std::uint32_t expected_segment_count = hybrid ? 6U : 3U;
    const std::uint32_t segment_table_size =
        expected_segment_count * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0;
    if (id_is_zero || metadata_size < 16U || metadata_size > 4U * 1024U ||
        icon_size != CALC_CAPP_ICON_BYTES_V0 || segment_count != expected_segment_count ||
        segment_entry_size != CALC_CAPP_SEGMENT_ENTRY_SIZE_V0 ||
        !aligned(metadata_offset, 4U) || !aligned(icon_offset, 4U) ||
        !aligned(segment_table_offset, 4U) ||
        hash_size != 32U || hash_algorithm != CALC_CAPP_HASH_SHA256 ||
        hash_offset != physical_size - 32U) {
        return false;
    }

    std::uint32_t relocation_table_size{};
    if (!relocatable) {
        if (relocation_table_offset != 0U || relocation_count != 0U ||
            relocation_entry_size != 0U) {
            return false;
        }
    } else {
        if (relocation_count == 0U || relocation_count > CALC_CAPP_MAX_RELOCATIONS_V0 ||
            relocation_entry_size != CALC_CAPP_RELOCATION_ENTRY_SIZE_V0 ||
            !aligned(relocation_table_offset, 4U)) {
            return false;
        }
        relocation_table_size = relocation_count * CALC_CAPP_RELOCATION_ENTRY_SIZE_V0;
    }

    std::uint32_t resource_table_size{};
    if (!resource_package) {
        if (resource_table_offset != 0U || resource_count != 0U ||
            resource_entry_size != 0U) return false;
    } else {
        if (resource_count == 0U || resource_count > CALC_CAPP_MAX_RESOURCES_V0 ||
            resource_entry_size != CALC_CAPP_RESOURCE_ENTRY_SIZE_V0 ||
            !aligned(resource_table_offset, 4U)) return false;
        resource_table_size = static_cast<std::uint32_t>(resource_count) *
            CALC_CAPP_RESOURCE_ENTRY_SIZE_V0;
    }

    const auto payload = read_u32(bytes, 120U);
    if (resource_package && !valid_resource_layout(payload, hash_offset)) return false;
    const auto control_end = resource_package
        ? payload - resource_index_bytes(hash_offset - payload) : hash_offset;
    if (!range_valid(metadata_offset, metadata_size, control_end) ||
        !range_valid(icon_offset, icon_size, control_end) ||
        !range_valid(segment_table_offset, segment_table_size, control_end) ||
        (relocatable && !range_valid(relocation_table_offset, relocation_table_size,
                                     control_end)) ||
        (resource_package && !range_valid(resource_table_offset, resource_table_size,
                                          control_end))) {
        return false;
    }

    DiscoveryHeader decoded{};
    decoded.format_minor = format_minor;
    decoded.startup_flags = read_u32(bytes, 16U) & ~static_cast<std::uint32_t>(CALC_CAPP_FLAG_EXECUTABLE);
    decoded.metadata_offset = metadata_offset;
    decoded.metadata_size = metadata_size;
    decoded.icon_offset = icon_offset;
    decoded.icon_size = icon_size;
    std::copy_n(bytes.begin() + 28U, decoded.application_id.size(),
                decoded.application_id.begin());
    header = decoded;
    return true;
}

}  // namespace calc::capp
