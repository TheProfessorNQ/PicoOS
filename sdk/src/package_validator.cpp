#include <calc/resource_layout.hpp>

#include <calc/package_validator.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::capp {
namespace {

constexpr std::size_t maximum_metadata_size = 4U * 1024U;
constexpr std::array<std::uint32_t, 5> metadata_value_limits{0U, 32U, 16U, 64U, 160U};
// Only these four unique TLVs are accepted. Their header, padded values and
// section header can occupy at most 320 bytes, even though the outer section
// envelope permits 4 KiB. Reject impossible metadata before allocating/reading
// it; do not keep an unnecessary 4 KiB buffer on every loader call stack.
constexpr std::size_t maximum_known_metadata_size = [] {
    std::size_t size = 16U;
    for (std::size_t i = 1; i < metadata_value_limits.size(); ++i)
        size += 8U + ((metadata_value_limits[i] + 3U) & ~std::size_t{3U});
    return size;
}();
static_assert(maximum_known_metadata_size == 320U);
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

bool all_zero(const std::span<const std::uint8_t> bytes) {
    return std::all_of(bytes.begin(), bytes.end(), [](const std::uint8_t byte) {
        return byte == 0U;
    });
}

bool aligned(const std::uint32_t value, const std::uint32_t alignment) {
    return alignment != 0U && value % alignment == 0U;
}

bool range_valid(const std::uint32_t offset, const std::uint32_t size,
                 const std::uint32_t limit) {
    return offset <= limit && size <= limit - offset;
}

bool read_source(const PackageSource& source, const std::uint32_t offset,
                 const std::span<std::uint8_t> destination) {
    return source.read != nullptr && range_valid(offset, static_cast<std::uint32_t>(destination.size()),
                                                  source.size) &&
           source.read(source.context, offset, destination);
}

bool valid_utf8_text(const std::span<const std::uint8_t> bytes) {
    std::size_t index = 0;
    while (index < bytes.size()) {
        const std::uint8_t first = bytes[index];
        if (first <= 0x7fU) {
            if (first < 0x20U || first == 0x7fU) return false;
            ++index;
            continue;
        }
        std::size_t continuations{};
        std::uint32_t code_point{};
        std::uint32_t minimum{};
        if ((first & 0xe0U) == 0xc0U) {
            continuations = 1U;
            code_point = first & 0x1fU;
            minimum = 0x80U;
        } else if ((first & 0xf0U) == 0xe0U) {
            continuations = 2U;
            code_point = first & 0x0fU;
            minimum = 0x800U;
        } else if ((first & 0xf8U) == 0xf0U) {
            continuations = 3U;
            code_point = first & 0x07U;
            minimum = 0x10000U;
        } else {
            return false;
        }
        if (continuations > bytes.size() - index - 1U) return false;
        for (std::size_t continuation = 0; continuation < continuations; ++continuation) {
            const std::uint8_t next = bytes[index + continuation + 1U];
            if ((next & 0xc0U) != 0x80U) return false;
            code_point = (code_point << 6U) | (next & 0x3fU);
        }
        if (code_point < minimum || code_point > 0x10ffffU ||
            (code_point >= 0xd800U && code_point <= 0xdfffU)) {
            return false;
        }
        index += continuations + 1U;
    }
    return true;
}

bool valid_resource_name(const std::span<const std::uint8_t> name) {
    if (name.empty() || name.size() > CALC_CAPP_RESOURCE_NAME_BYTES_V0 ||
        name.front() == '/' || name.back() == '/' || !valid_utf8_text(name)) return false;
    std::size_t component_begin = 0U;
    for (std::size_t index = 0U; index <= name.size(); ++index) {
        if (index != name.size() && name[index] != '/') {
            if (name[index] == '\\') return false;
            continue;
        }
        const std::size_t component_size = index - component_begin;
        if (component_size == 0U ||
            (component_size == 1U && name[component_begin] == '.') ||
            (component_size == 2U && name[component_begin] == '.' &&
             name[component_begin + 1U] == '.')) return false;
        component_begin = index + 1U;
    }
    return true;
}

int folded_name_compare(const std::span<const std::uint8_t> left,
                        const std::span<const std::uint8_t> right) {
    const std::size_t count = std::min(left.size(), right.size());
    for (std::size_t index = 0U; index < count; ++index) {
        const auto fold = [](const std::uint8_t value) {
            return value >= 'A' && value <= 'Z'
                ? static_cast<std::uint8_t>(value + ('a' - 'A')) : value;
        };
        const std::uint8_t a = fold(left[index]);
        const std::uint8_t b = fold(right[index]);
        if (a < b) return -1;
        if (a > b) return 1;
    }
    if (left.size() < right.size()) return -1;
    if (left.size() > right.size()) return 1;
    return 0;
}

bool validate_metadata(const std::span<const std::uint8_t> section) {
    if (section.size() < 16U ||
        !std::equal(std::begin(CALC_CAPP_METADATA_MAGIC), std::end(CALC_CAPP_METADATA_MAGIC),
                    section.begin()) ||
        read_u16(section, 4U) != 0U || read_u16(section, 6U) != 0U ||
        read_u32(section, 8U) != section.size() || read_u16(section, 14U) != 0U) {
        return false;
    }
    const std::uint16_t count = read_u16(section, 12U);
    if (count < 2U || count > 16U) return false;
    std::array<bool, 5> seen{};
    std::size_t cursor = 16U;
    for (std::uint16_t index = 0; index < count; ++index) {
        if (section.size() - cursor < 8U) return false;
        const std::uint16_t type = read_u16(section, cursor);
        const std::uint16_t flags = read_u16(section, cursor + 2U);
        const std::uint32_t size = read_u32(section, cursor + 4U);
        cursor += 8U;
        if (type < CALC_CAPP_METADATA_DISPLAY_NAME || type > CALC_CAPP_METADATA_DESCRIPTION ||
            flags != 0U || seen[type] || size > section.size() - cursor ||
            size > metadata_value_limits[type]) {
            return false;
        }
        const auto value = section.subspan(cursor, size);
        if ((type == CALC_CAPP_METADATA_DISPLAY_NAME || type == CALC_CAPP_METADATA_VERSION) &&
            value.empty()) {
            return false;
        }
        if (!value.empty() && !valid_utf8_text(value)) return false;
        seen[type] = true;
        cursor += size;
        const std::size_t padded = (cursor + 3U) & ~std::size_t{3U};
        if (padded > section.size() || !all_zero(section.subspan(cursor, padded - cursor))) {
            return false;
        }
        cursor = padded;
    }
    return cursor == section.size() && seen[CALC_CAPP_METADATA_DISPLAY_NAME] &&
           seen[CALC_CAPP_METADATA_VERSION];
}

bool validate_icon(const std::span<const std::uint8_t> section) {
    if (section.size() != CALC_CAPP_ICON_BYTES_V0 ||
        !std::equal(std::begin(CALC_CAPP_ICON_MAGIC), std::end(CALC_CAPP_ICON_MAGIC),
                    section.begin())) {
        return false;
    }
    const std::uint32_t flags = read_u32(section, 12U);
    return read_u16(section, 4U) == CALC_CAPP_ICON_INDEXED4_RGB565 &&
           read_u16(section, 6U) == CALC_CAPP_ICON_WIDTH_V0 &&
           read_u16(section, 8U) == CALC_CAPP_ICON_HEIGHT_V0 &&
           read_u16(section, 10U) == CALC_CAPP_ICON_PALETTE_ENTRIES_V0 &&
           (flags & ~1U) == 0U && read_u16(section, 14U) == 0U &&
           read_u16(section, 16U) == CALC_CAPP_ICON_HEADER_SIZE_V0 &&
           read_u16(section, 18U) ==
               CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0 &&
           read_u32(section, 20U) == CALC_CAPP_ICON_BYTES_V0;
}

PackageValidationResult failure(const PackageValidationError error) {
    PackageValidationResult result{};
    result.error = error;
    return result;
}

template <typename Value, std::size_t Size, typename Less>
void sort_prefix(std::array<Value, Size>& values, const std::size_t count, Less less) {
    for (std::size_t index = 1U; index < count; ++index) {
        Value value = values[index];
        std::size_t destination = index;
        while (destination > 0U && less(value, values[destination - 1U])) {
            values[destination] = values[destination - 1U];
            --destination;
        }
        values[destination] = value;
    }
}

}  // namespace

bool read_resource_chunk(const PackageSource source, const ValidatedPackage& package,
                         const std::uint32_t number, const std::span<std::uint8_t> bytes) {
    const auto payload = package.resource_payload_offset;
    const auto size = package.hash_offset - payload;
    if (size == 0U || number > (size - 1U) / CALC_CAPP_RESOURCE_CHUNK_BYTES) return false;
    const auto offset = number * CALC_CAPP_RESOURCE_CHUNK_BYTES;
    if (bytes.size() != std::min<std::uint32_t>(CALC_CAPP_RESOURCE_CHUNK_BYTES, size - offset)) return false;
    const auto index = payload - resource_index_bytes(size);
    Sha256Digest expected{};
    return read_source(source, index + number * 32U, expected) &&
           read_source(source, payload + offset, bytes) && sha256(bytes) == expected;
}

bool compute_pin_launch_tag(const PackageSource source, const ValidatedPackage& package,
                            PinLaunchTag& tag) {
    const auto end = package.resource_count ? package.resource_payload_offset : package.hash_offset;
    std::array<FileRange,2> code{};
    std::size_t count{};
    for (const auto& segment : package.segments) {
        if (segment.type != CALC_CAPP_SEGMENT_XIP_IMAGE && segment.type != CALC_CAPP_SEGMENT_SRAM_IMAGE)
            continue;
        if (count == code.size() || !range_valid(segment.file_offset,segment.file_size,end)) return false;
        code[count++] = {segment.file_offset,segment.file_size};
    }
    if (!count) return false;
    if (count == 2 && code[1].offset < code[0].offset) std::swap(code[0],code[1]);
    Sha256 hash;
    hash.update(package.package_digest);
    for (const auto& range : code) {
        for (auto value : {range.offset,range.size}) {
            const std::array<std::uint8_t,4> encoded{static_cast<std::uint8_t>(value),
                static_cast<std::uint8_t>(value>>8),static_cast<std::uint8_t>(value>>16),
                static_cast<std::uint8_t>(value>>24)};
            hash.update(encoded);
        }
    }
    std::array<std::uint8_t,512> buffer{};
    std::uint32_t cursor{};
    for (std::size_t i=0; i<=count; ++i) {
        const auto stop = i<count ? code[i].offset : end;
        if (cursor>stop) return false;
        while (cursor<stop) {
            auto part=std::span(buffer).first(std::min<std::size_t>(stop-cursor,buffer.size()));
            if (!read_source(source,cursor,part)) return false;
            hash.update(part);
            cursor+=static_cast<std::uint32_t>(part.size());
        }
        if (i<count) cursor+=code[i].size;
    }
    const auto digest=hash.finish();
    std::copy_n(digest.begin(),tag.size(),tag.begin());
    return true;
}

PackageValidationResult validate_package_stream(const PackageSource source,
                                                const std::uint32_t shell_abi_version,
                                                const ValidationScope scope, const PinLaunchLookup pin) {
    if (source.read == nullptr || source.size < CALC_CAPP_HEADER_SIZE_V0 ||
        source.size > CALC_CAPP_MAX_FILE_SIZE_V0 || shell_abi_version == 0U) {
        return failure(PackageValidationError::invalid_source);
    }

    std::array<std::uint8_t, CALC_CAPP_HEADER_SIZE_V0> header{};
    if (!read_source(source, 0U, header)) return failure(PackageValidationError::source_read);
    const std::uint16_t format_minor = read_u16(header, 6U);
    const std::uint32_t execution_model = read_u32(header, 104U);
    const bool xip_only = (format_minor == 0U || format_minor == 4U) &&
        execution_model == CALC_CAPP_EXECUTION_XIP_SLOT_V0;
    const bool hybrid = (format_minor == 1U || format_minor == 2U || format_minor == CALC_CAPP_RESOURCE_FORMAT) &&
        execution_model == CALC_CAPP_EXECUTION_HYBRID_V0;
    const bool relocatable = format_minor == 2U || format_minor == CALC_CAPP_RESOURCE_FORMAT || format_minor == 4U;
    const bool resource_package = format_minor == CALC_CAPP_RESOURCE_FORMAT;
    if (!std::equal(std::begin(CALC_CAPP_MAGIC), std::end(CALC_CAPP_MAGIC), header.begin()) ||
        read_u16(header, 4U) != 0U || (!xip_only && !hybrid) ||
        read_u32(header, 8U) != CALC_CAPP_HEADER_SIZE_V0 ||
        read_u32(header, 12U) != source.size ||
        !calc_capp_valid_flags(read_u32(header, 16U)) ||
        read_u32(header, 100U) != CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S ||
        (xip_only ? !all_zero(std::span<const std::uint8_t>(header).subspan(108U, 20U))
                : resource_package
                    ? !all_zero(std::span<const std::uint8_t>(header).subspan(124U, 4U))
                    : !all_zero(std::span<const std::uint8_t>(header).subspan(112U, 16U)))) {
        return failure(PackageValidationError::unsupported_header);
    }

    PackageValidationResult result{};
    auto& package = result.package;
    package.format_minor = format_minor;
    package.startup_flags = read_u32(header, 16U) & ~static_cast<std::uint32_t>(CALC_CAPP_FLAG_EXECUTABLE);
    package.execution_model = execution_model;
    package.file_size = source.size;
    package.abi_minimum = read_u32(header, 20U);
    package.abi_maximum = read_u32(header, 24U);
    if (package.abi_minimum > package.abi_maximum || package.abi_minimum > shell_abi_version ||
        package.abi_maximum < shell_abi_version) {
        return failure(PackageValidationError::incompatible_abi);
    }
    std::copy_n(header.begin() + 28, package.application_id.size(), package.application_id.begin());
    if (all_zero(package.application_id)) return failure(PackageValidationError::invalid_identity);

    const std::uint32_t metadata_offset = read_u32(header, 44U);
    const std::uint32_t metadata_size = read_u32(header, 48U);
    const std::uint32_t icon_offset = read_u32(header, 52U);
    const std::uint32_t icon_size = read_u32(header, 56U);
    const std::uint32_t segment_table_offset = read_u32(header, 60U);
    const std::uint16_t segment_count = read_u16(header, 64U);
    const std::uint16_t segment_entry_size = read_u16(header, 66U);
    const std::uint16_t entry_segment_index = read_u16(header, 78U);
    package.entry_offset = read_u32(header, 80U);
    package.alternate_entry_offset = read_u32(header, 108U);
    package.relocation_table_offset = read_u32(header, 68U);
    package.relocation_count = read_u32(header, 72U);
    package.relocation_entry_size = read_u16(header, 76U);
    package.resource_table_offset = read_u32(header, 112U);
    package.resource_count = read_u16(header, 116U);
    package.resource_entry_size = read_u16(header, 118U);
    package.segment_count = segment_count;
    package.requested_stack_size = read_u32(header, 84U);
    package.requested_heap_size = read_u32(header, 88U);
    package.hash_offset = read_u32(header, 92U);
    package.resource_payload_offset = read_u32(header, 120U);
    if (resource_package && !valid_resource_layout(package.resource_payload_offset, package.hash_offset))
        return failure(PackageValidationError::invalid_resource);
    const auto prefix_end = resource_package ? package.resource_payload_offset : package.hash_offset;
    const auto control_end = resource_package
        ? prefix_end - resource_index_bytes(package.hash_offset - prefix_end) : prefix_end;
    const std::uint32_t relocation_table_size =
        package.relocation_count <= CALC_CAPP_MAX_RELOCATIONS_V0 &&
                package.relocation_entry_size == CALC_CAPP_RELOCATION_ENTRY_SIZE_V0
            ? package.relocation_count * CALC_CAPP_RELOCATION_ENTRY_SIZE_V0
            : 0U;
    const std::uint32_t resource_table_size =
        package.resource_count <= CALC_CAPP_MAX_RESOURCES_V0 &&
                package.resource_entry_size == CALC_CAPP_RESOURCE_ENTRY_SIZE_V0
            ? static_cast<std::uint32_t>(package.resource_count) *
                  CALC_CAPP_RESOURCE_ENTRY_SIZE_V0
            : 0U;
    if ((!relocatable && (package.relocation_table_offset != 0U ||
                          package.relocation_count != 0U ||
                          package.relocation_entry_size != 0U)) ||
        (relocatable && (package.relocation_count == 0U ||
                         package.relocation_count > CALC_CAPP_MAX_RELOCATIONS_V0 ||
                         package.relocation_entry_size != CALC_CAPP_RELOCATION_ENTRY_SIZE_V0 ||
                         !aligned(package.relocation_table_offset, 4U))) ||
        (!resource_package && (package.resource_table_offset != 0U ||
                               package.resource_count != 0U ||
                               package.resource_entry_size != 0U)) ||
        (resource_package && (package.resource_count == 0U ||
                              package.resource_count > CALC_CAPP_MAX_RESOURCES_V0 ||
                              package.resource_entry_size != CALC_CAPP_RESOURCE_ENTRY_SIZE_V0 ||
                              !aligned(package.resource_table_offset, 4U))) ||
        read_u16(header, 96U) != 32U ||
        read_u16(header, 98U) != CALC_CAPP_HASH_SHA256 ||
        package.hash_offset != source.size - 32U || metadata_size < 16U ||
        metadata_size > maximum_metadata_size || icon_size != CALC_CAPP_ICON_BYTES_V0 ||
        segment_count != (hybrid ? 6U : 3U) ||
        segment_entry_size != CALC_CAPP_SEGMENT_ENTRY_SIZE_V0 ||
        !aligned(metadata_offset, 4U) || !aligned(icon_offset, 4U) ||
        !aligned(segment_table_offset, 4U) ||
        !range_valid(metadata_offset, metadata_size, source.size) ||
        !range_valid(icon_offset, icon_size, source.size) ||
        !range_valid(segment_table_offset,
                     static_cast<std::uint32_t>(segment_count) * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                     source.size) ||
        (relocatable && !range_valid(package.relocation_table_offset,
                                     relocation_table_size, source.size)) ||
        (resource_package && !range_valid(package.resource_table_offset,
                                          resource_table_size, source.size)) ||
        !range_valid(package.hash_offset, 32U, source.size)) {
        return failure(PackageValidationError::invalid_sections);
    }

    if (metadata_size > maximum_known_metadata_size)
        return failure(PackageValidationError::invalid_metadata);
    // Neither section is retained after validation. Reuse their bounded scratch
    // buffer instead of keeping both on the loader stack (also in Debug builds).
    static_assert(CALC_CAPP_ICON_BYTES_V0 >= maximum_known_metadata_size);
    std::array<std::uint8_t, CALC_CAPP_ICON_BYTES_V0> section_scratch{};
    const auto metadata = std::span<std::uint8_t>(section_scratch).first(metadata_size);
    if (!read_source(source, metadata_offset, metadata)) {
        return failure(PackageValidationError::source_read);
    }
    if (!validate_metadata(metadata)) {
        return failure(PackageValidationError::invalid_metadata);
    }
    if (!read_source(source, icon_offset, section_scratch)) return failure(PackageValidationError::source_read);
    if (!validate_icon(section_scratch)) return failure(PackageValidationError::invalid_icon);

    std::array<std::uint8_t, CALC_CAPP_MAX_SEGMENTS_V0 * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0> table{};
    const auto table_bytes = std::span<std::uint8_t>(table).first(
        static_cast<std::size_t>(segment_count) * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0);
    if (!read_source(source, segment_table_offset, table_bytes)) {
        return failure(PackageValidationError::source_read);
    }
    std::array<bool, 7> seen{};
    std::array<FileRange, 48> file_ranges{{
        {0U, CALC_CAPP_HEADER_SIZE_V0}, {metadata_offset, metadata_size},
        {icon_offset, icon_size}, {segment_table_offset, static_cast<std::uint32_t>(table_bytes.size())}}};
    std::size_t file_range_count = 4U;
    if (relocatable) {
        file_ranges[file_range_count++] = {package.relocation_table_offset,
                                           relocation_table_size};
    }
    if (resource_package) {
        file_ranges[file_range_count++] = {package.resource_table_offset,
                                           resource_table_size};
    }
    std::array<MemoryRange, 2> xip_mutable_ranges{};
    std::array<MemoryRange, 2> sram_mutable_ranges{};
    std::size_t xip_mutable_count = 0U;
    std::size_t sram_mutable_count = 0U;
    std::uint64_t xip_mutable_end = CALC_CAPP_APP_RAM_ADDRESS_V0;
    std::uint64_t sram_mutable_end = CALC_CAPP_SRAM_DATA_ADDRESS_V0;
    for (std::size_t index = 0; index < segment_count; ++index) {
        const std::size_t offset = index * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0;
        auto& segment = package.segments[index];
        segment.type = read_u16(table, offset);
        segment.flags = read_u16(table, offset + 2U);
        segment.file_offset = read_u32(table, offset + 4U);
        segment.file_size = read_u32(table, offset + 8U);
        segment.memory_address = read_u32(table, offset + 12U);
        segment.memory_size = read_u32(table, offset + 16U);
        segment.alignment = read_u32(table, offset + 20U);
        segment.reserved_0 = read_u32(table, offset + 24U);
        segment.reserved_1 = read_u32(table, offset + 28U);
        if (segment.type < CALC_CAPP_SEGMENT_XIP_IMAGE ||
            segment.type > (hybrid ? CALC_CAPP_SEGMENT_SRAM_BSS : CALC_CAPP_SEGMENT_BSS) ||
            seen[segment.type] ||
            segment.reserved_0 != 0U || segment.reserved_1 != 0U ||
            !aligned(segment.memory_address, segment.alignment)) {
            return failure(PackageValidationError::invalid_segment);
        }
        seen[segment.type] = true;
        const std::uint64_t memory_end =
            static_cast<std::uint64_t>(segment.memory_address) + segment.memory_size;
        if (segment.type == CALC_CAPP_SEGMENT_XIP_IMAGE) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_EXECUTE) ||
                segment.memory_address != CALC_CAPP_XIP_ADDRESS_V0 || segment.file_size == 0U ||
                segment.file_size != segment.memory_size || segment.alignment != 256U ||
                !aligned(segment.file_offset, 256U) || !aligned(segment.file_size, 256U) ||
                memory_end > CALC_CAPP_XIP_LIMIT_V0) {
                return failure(PackageValidationError::invalid_segment);
            }
        } else if (segment.type == CALC_CAPP_SEGMENT_DATA) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE) ||
                segment.file_size == 0U || segment.file_size > segment.memory_size ||
                segment.alignment < 8U || !aligned(segment.file_offset, 4U) ||
                segment.memory_address < CALC_CAPP_APP_RAM_ADDRESS_V0 ||
                memory_end > CALC_CAPP_APP_RAM_LIMIT_V0) {
                return failure(PackageValidationError::invalid_segment);
            }
            xip_mutable_ranges[xip_mutable_count++] = {segment.memory_address, segment.memory_size};
            xip_mutable_end = std::max(xip_mutable_end, memory_end);
        } else if (segment.type == CALC_CAPP_SEGMENT_BSS) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE) ||
                segment.file_offset != 0U || segment.file_size != 0U ||
                segment.alignment < 8U || segment.memory_address < CALC_CAPP_APP_RAM_ADDRESS_V0 ||
                memory_end > CALC_CAPP_APP_RAM_LIMIT_V0) {
                return failure(PackageValidationError::invalid_segment);
            }
            if (segment.memory_size != 0U) {
                xip_mutable_ranges[xip_mutable_count++] = {segment.memory_address,
                                                            segment.memory_size};
            }
            xip_mutable_end = std::max(xip_mutable_end, memory_end);
        } else if (segment.type == CALC_CAPP_SEGMENT_SRAM_IMAGE) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_EXECUTE) ||
                segment.memory_address != CALC_CAPP_APP_RAM_ADDRESS_V0 ||
                segment.file_size == 0U || segment.file_size != segment.memory_size ||
                segment.alignment < 4U || !aligned(segment.file_offset, 4U) ||
                memory_end > CALC_CAPP_SRAM_CODE_LIMIT_V0) {
                return failure(PackageValidationError::invalid_segment);
            }
        } else if (segment.type == CALC_CAPP_SEGMENT_SRAM_DATA) {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE) ||
                segment.memory_address != CALC_CAPP_SRAM_DATA_ADDRESS_V0 ||
                segment.file_size == 0U || segment.file_size > segment.memory_size ||
                segment.alignment < 8U || !aligned(segment.file_offset, 4U) ||
                memory_end > CALC_CAPP_APP_RAM_LIMIT_V0) {
                return failure(PackageValidationError::invalid_segment);
            }
            sram_mutable_ranges[sram_mutable_count++] = {segment.memory_address,
                                                          segment.memory_size};
            sram_mutable_end = std::max(sram_mutable_end, memory_end);
        } else {
            if (segment.flags != (CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE) ||
                segment.file_offset != 0U || segment.file_size != 0U ||
                segment.alignment < 8U || segment.memory_address < CALC_CAPP_SRAM_DATA_ADDRESS_V0 ||
                memory_end > CALC_CAPP_APP_RAM_LIMIT_V0) {
                return failure(PackageValidationError::invalid_segment);
            }
            if (segment.memory_size != 0U) {
                sram_mutable_ranges[sram_mutable_count++] = {segment.memory_address,
                                                              segment.memory_size};
            }
            sram_mutable_end = std::max(sram_mutable_end, memory_end);
        }
        if (segment.file_size != 0U) {
            if (!range_valid(segment.file_offset, segment.file_size, source.size) ||
                file_range_count >= file_ranges.size()) {
                return failure(PackageValidationError::invalid_segment);
            }
            file_ranges[file_range_count++] = {segment.file_offset, segment.file_size};
        }
    }

    // Every executable, relocation target, descriptor, icon and metadata byte
    // must be covered by the startup hash and disjoint from its digest index.
    for (std::size_t i = 0; i < file_range_count; ++i) {
        if (!range_valid(file_ranges[i].offset, file_ranges[i].size, control_end))
            return failure(PackageValidationError::invalid_sections);
    }
    if (resource_package) {
        std::array<std::uint8_t, CALC_CAPP_RESOURCE_ENTRY_SIZE_V0> entry{};
        std::array<std::uint8_t, CALC_CAPP_RESOURCE_NAME_BYTES_V0> previous_name{};
        std::size_t previous_size{};
        for (std::uint32_t index = 0U; index < package.resource_count; ++index) {
            if (!read_source(source, package.resource_table_offset +
                                 index * CALC_CAPP_RESOURCE_ENTRY_SIZE_V0, entry))
                return failure(PackageValidationError::source_read);
            const std::uint16_t name_size = read_u16(entry, 0U);
            const std::uint16_t flags = read_u16(entry, 2U);
            const std::uint32_t file_offset = read_u32(entry, 4U);
            const std::uint32_t file_size = read_u32(entry, 8U);
            const std::uint32_t reserved = read_u32(entry, 12U);
            if (name_size == 0U || name_size > CALC_CAPP_RESOURCE_NAME_BYTES_V0 ||
                flags != 0U || reserved != 0U || file_offset < prefix_end || !aligned(file_offset, 4U) ||
                !range_valid(file_offset, file_size, package.hash_offset))
                return failure(PackageValidationError::invalid_resource);
            const auto name = std::span<const std::uint8_t>(entry).subspan(16U, name_size);
            if (!valid_resource_name(name) ||
                !all_zero(std::span<const std::uint8_t>(entry).subspan(
                    16U + name_size, CALC_CAPP_RESOURCE_NAME_BYTES_V0 - name_size)) ||
                (index != 0U && folded_name_compare(
                    std::span<const std::uint8_t>(previous_name).first(previous_size), name) >= 0))
                return failure(PackageValidationError::invalid_resource);
            std::copy(name.begin(), name.end(), previous_name.begin());
            previous_size = name.size();
            if (file_size != 0U) {
                if (file_range_count >= file_ranges.size())
                    return failure(PackageValidationError::invalid_resource);
                file_ranges[file_range_count++] = {file_offset, file_size};
            }
        }
    }

    sort_prefix(xip_mutable_ranges, xip_mutable_count,
                [](const MemoryRange& left, const MemoryRange& right) {
                    return left.address < right.address;
                });
    sort_prefix(sram_mutable_ranges, sram_mutable_count,
                [](const MemoryRange& left, const MemoryRange& right) {
                    return left.address < right.address;
                });
    for (std::size_t index = 1; index < xip_mutable_count; ++index) {
        const std::uint64_t previous_end =
            static_cast<std::uint64_t>(xip_mutable_ranges[index - 1U].address) +
            xip_mutable_ranges[index - 1U].size;
        if (xip_mutable_ranges[index].address < previous_end) {
            return failure(PackageValidationError::overlapping_ranges);
        }
    }
    for (std::size_t index = 1; index < sram_mutable_count; ++index) {
        const std::uint64_t previous_end =
            static_cast<std::uint64_t>(sram_mutable_ranges[index - 1U].address) +
            sram_mutable_ranges[index - 1U].size;
        if (sram_mutable_ranges[index].address < previous_end)
            return failure(PackageValidationError::overlapping_ranges);
    }
    if (entry_segment_index >= segment_count ||
        package.segments[entry_segment_index].type != CALC_CAPP_SEGMENT_XIP_IMAGE ||
        (package.entry_offset & 1U) != 0U ||
        package.entry_offset >= package.segments[entry_segment_index].memory_size ||
        package.requested_stack_size < minimum_stack_size ||
        package.requested_stack_size > maximum_stack_size ||
        !aligned(package.requested_stack_size, 8U) ||
        !aligned(package.requested_heap_size, 8U) ||
        xip_mutable_end + package.requested_heap_size + package.requested_stack_size >
            CALC_CAPP_APP_RAM_LIMIT_V0 ||
        (hybrid && ((package.alternate_entry_offset & 1U) != 0U ||
                    package.alternate_entry_offset >= package.segments[3].memory_size ||
                    sram_mutable_end + package.requested_heap_size +
                        package.requested_stack_size > CALC_CAPP_APP_RAM_LIMIT_V0))) {
        return failure(PackageValidationError::invalid_memory_request);
    }
    sort_prefix(file_ranges, file_range_count,
                [](const FileRange& left, const FileRange& right) {
                    return left.offset < right.offset;
                });
    for (std::size_t index = 1; index < file_range_count; ++index) {
        const std::uint64_t previous_end =
            static_cast<std::uint64_t>(file_ranges[index - 1U].offset) +
            file_ranges[index - 1U].size;
        if (file_ranges[index].offset < previous_end) {
            return failure(PackageValidationError::overlapping_ranges);
        }
    }

    if (!read_source(source, package.hash_offset, package.package_digest))
        return failure(PackageValidationError::source_read);
    if (scope == ValidationScope::launch && relocatable && pin.match &&
        pin.match(pin.context, source, package, package.executable_digest)) {
        result.error = PackageValidationError::none;
        return result;
    }

    if (relocatable) {
        const CalcCappSegmentV0* xip_segment = nullptr;
        const CalcCappSegmentV0* data_segment = nullptr;
        for (std::size_t index = 0U; index < segment_count; ++index) {
            if (package.segments[index].type == CALC_CAPP_SEGMENT_XIP_IMAGE)
                xip_segment = &package.segments[index];
            else if (package.segments[index].type == CALC_CAPP_SEGMENT_DATA)
                data_segment = &package.segments[index];
        }
        if (xip_segment == nullptr || data_segment == nullptr)
            return failure(PackageValidationError::invalid_relocation);
        std::array<std::uint8_t, CALC_CAPP_RELOCATION_ENTRY_SIZE_V0> relocation_bytes{};
        std::array<std::uint8_t, 4> target_bytes{};
        std::uint16_t previous_segment{};
        std::uint32_t previous_offset{};
        for (std::uint32_t index = 0U; index < package.relocation_count; ++index) {
            const std::uint32_t entry_offset = package.relocation_table_offset +
                index * CALC_CAPP_RELOCATION_ENTRY_SIZE_V0;
            if (!read_source(source, entry_offset, relocation_bytes))
                return failure(PackageValidationError::source_read);
            const CalcCappRelocationV0 relocation{
                read_u16(relocation_bytes, 0U), read_u16(relocation_bytes, 2U),
                read_u32(relocation_bytes, 4U)};
            const CalcCappSegmentV0* location =
                relocation.location_segment_type == CALC_CAPP_SEGMENT_XIP_IMAGE ? xip_segment
                : relocation.location_segment_type == CALC_CAPP_SEGMENT_DATA ? data_segment
                                                                             : nullptr;
            if (location == nullptr ||
                relocation.kind != CALC_CAPP_RELOCATION_XIP_DELTA_32 ||
                !aligned(relocation.offset, 4U) || relocation.offset > location->file_size ||
                location->file_size - relocation.offset < target_bytes.size() ||
                (index != 0U &&
                 (relocation.location_segment_type < previous_segment ||
                  (relocation.location_segment_type == previous_segment &&
                   relocation.offset <= previous_offset)))) {
                return failure(PackageValidationError::invalid_relocation);
            }
            if (!read_source(source, location->file_offset + relocation.offset, target_bytes))
                return failure(PackageValidationError::source_read);
            const std::uint32_t target = read_u32(target_bytes, 0U) & ~1U;
            const std::uint64_t xip_end =
                static_cast<std::uint64_t>(xip_segment->memory_address) +
                xip_segment->memory_size;
            if (target < xip_segment->memory_address || target > xip_end)
                return failure(PackageValidationError::invalid_relocation);
            previous_segment = relocation.location_segment_type;
            previous_offset = relocation.offset;
        }
    }

    Sha256 hash;
    Sha256 executable_hash;
    const auto& executable = package.segments[entry_segment_index];
    const auto executable_end = executable.file_offset + executable.file_size;
    std::array<std::uint8_t, 1024> chunk{};
    std::uint32_t cursor = 0U;
    while (cursor < prefix_end) {
        const std::uint32_t remaining = prefix_end - cursor;
        const std::uint32_t count = std::min<std::uint32_t>(
            remaining, static_cast<std::uint32_t>(chunk.size()));
        if (!read_source(source, cursor, std::span<std::uint8_t>(chunk).first(count))) {
            return failure(PackageValidationError::source_read);
        }
        const auto bytes = std::span<const std::uint8_t>(chunk).first(count);
        hash.update(bytes);
        const auto first = std::max(cursor, executable.file_offset);
        const auto last = std::min(cursor + count, executable_end);
        if (first < last) executable_hash.update(bytes.subspan(first - cursor, last - first));
        cursor += count;
    }
    if (hash.finish() != package.package_digest) {
        return failure(PackageValidationError::hash_mismatch);
    }
    package.executable_digest = executable_hash.finish();
    if (resource_package && scope == ValidationScope::entire_file) {
        for (auto pos = prefix_end; pos < package.hash_offset; pos += CALC_CAPP_RESOURCE_CHUNK_BYTES) {
            const auto length = std::min<std::uint32_t>(CALC_CAPP_RESOURCE_CHUNK_BYTES, package.hash_offset - pos);
            if (!read_resource_chunk(source, package, (pos - prefix_end) / CALC_CAPP_RESOURCE_CHUNK_BYTES,
                                     std::span(chunk).first(length)))
                return failure(PackageValidationError::hash_mismatch);
        }
    }
    result.error = PackageValidationError::none;
    return result;
}

const char* package_validation_error_text(const PackageValidationError error) {
    switch (error) {
        case PackageValidationError::none: return "valid";
        case PackageValidationError::invalid_source: return "invalid package source";
        case PackageValidationError::source_read: return "package read failed";
        case PackageValidationError::unsupported_header: return "unsupported package header";
        case PackageValidationError::incompatible_abi: return "incompatible Calc ABI";
        case PackageValidationError::invalid_identity: return "invalid application identity";
        case PackageValidationError::invalid_sections: return "invalid package sections";
        case PackageValidationError::invalid_metadata: return "invalid package metadata";
        case PackageValidationError::invalid_icon: return "invalid package icon";
        case PackageValidationError::invalid_segment: return "invalid executable segment";
        case PackageValidationError::invalid_relocation: return "invalid relocation table";
        case PackageValidationError::invalid_resource: return "invalid resource directory";
        case PackageValidationError::overlapping_ranges: return "overlapping package ranges";
        case PackageValidationError::invalid_memory_request: return "invalid application memory request";
        case PackageValidationError::hash_mismatch: return "package SHA-256 mismatch";
        default: return "unknown package validation error";
    }
}

}  // namespace calc::capp
