#include "app/package_file.hpp"

#include <calc/capp_format.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace calc::app {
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

void write_u32(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    bytes[offset + 2U] = static_cast<std::uint8_t>(value >> 16U);
    bytes[offset + 3U] = static_cast<std::uint8_t>(value >> 24U);
}

}  // namespace

PackageFile::~PackageFile() {
    close();
}

PackageOpenResult PackageFile::open(const char* path, const std::uint32_t shell_abi_version,
                                     const WorkProgress progress, const capp::ValidationScope scope,
                                     const capp::PinLaunchLookup pin) {
    if (!close()) return {PackageOpenStatus::open_failed, capp::PackageValidationError::none};
    progress_ = progress;
    if (path == nullptr || f_open(&file_, path, FA_READ) != FR_OK) {
        return {PackageOpenStatus::open_failed, capp::PackageValidationError::none};
    }
    open_ = true;
    const FSIZE_t physical_size = f_size(&file_);
    if (physical_size < CALC_CAPP_HEADER_SIZE_V0 ||
        physical_size > CALC_CAPP_MAX_FILE_SIZE_V0 ||
        physical_size > std::numeric_limits<std::uint32_t>::max()) {
        close();
        return {PackageOpenStatus::invalid_size, capp::PackageValidationError::invalid_source};
    }

    const capp::PackageSource source{
        this, static_cast<std::uint32_t>(physical_size), read_package};
    const capp::PackageValidationResult validation =
        capp::validate_package_stream(source, shell_abi_version, scope, pin);
    if (!validation.valid()) {
        close();
        return {PackageOpenStatus::validation_failed, validation.error};
    }
    package_ = validation.package;
    const auto xip = std::find_if(package_.segments.begin(), package_.segments.end(),
                                  [](const CalcCappSegmentV0& segment) {
                                      return segment.type == CALC_CAPP_SEGMENT_XIP_IMAGE;
                                  });
    if (xip == package_.segments.end()) {
        close();
        return {PackageOpenStatus::validation_failed,
                capp::PackageValidationError::invalid_segment};
    }
    xip_file_offset_ = xip->file_offset;
    xip_size_ = xip->file_size;
    xip_relocation_count_ = 0U;
    std::uint32_t end = package_.relocation_count;
    while (xip_relocation_count_ < end) {
        const auto index = xip_relocation_count_ + (end-xip_relocation_count_) / 2U;
        CalcCappRelocationV0 relocation{};
        if (!read_relocation(index, relocation)) {
            close();
            return {PackageOpenStatus::validation_failed,
                    capp::PackageValidationError::invalid_relocation};
        }
        if (relocation.location_segment_type == CALC_CAPP_SEGMENT_XIP_IMAGE) xip_relocation_count_=index+1U;
        else end=index;
    }
    return {PackageOpenStatus::ready, capp::PackageValidationError::none};
}

bool PackageFile::close() {
    progress_ = {};
    if (open_ && f_close(&file_) != FR_OK) return false;
    file_ = {};
    open_ = false;
    package_ = {};
    xip_file_offset_ = 0U;
    xip_size_ = 0U;
    relocation_target_address_ = CALC_CAPP_XIP_ADDRESS_V0;
    xip_relocation_count_ = 0U;
    return true;
}

CacheSource PackageFile::xip_source() {
    return open_ ? CacheSource{this, xip_size_, read_xip} : CacheSource{};
}

CacheSource PackageFile::relocated_xip_source(const std::uint32_t target_xip_address) {
    if (!open_ || package_.format_minor < 2U ||
        target_xip_address < CALC_CAPP_XIP_ADDRESS_V0) {
        return {};
    }
    relocation_target_address_ = target_xip_address;
    return {this, xip_size_, read_relocated_xip};
}

capp::SegmentSource PackageFile::segment_source() {
    return open_ ? capp::SegmentSource{this, read_package} : capp::SegmentSource{};
}

bool PackageFile::read_segment(const CalcCappSegmentV0& segment, const std::uint32_t offset,
                               const std::span<std::uint8_t> destination) {
    if (!open_ || offset > segment.file_size ||
        destination.size() > segment.file_size - offset) {
        return false;
    }
    return read_at(segment.file_offset + offset, destination);
}

bool PackageFile::read_relocation(const std::uint32_t index,
                                  CalcCappRelocationV0& relocation) {
    if (!open_ || index >= package_.relocation_count ||
        package_.relocation_entry_size != CALC_CAPP_RELOCATION_ENTRY_SIZE_V0) {
        return false;
    }
    std::array<std::uint8_t, CALC_CAPP_RELOCATION_ENTRY_SIZE_V0> bytes{};
    if (!read_at(package_.relocation_table_offset +
                     index * CALC_CAPP_RELOCATION_ENTRY_SIZE_V0, bytes)) {
        return false;
    }
    relocation.location_segment_type = read_u16(bytes, 0U);
    relocation.kind = read_u16(bytes, 2U);
    relocation.offset = read_u32(bytes, 4U);
    return true;
}

bool PackageFile::apply_data_relocations(const std::uint32_t target_xip_address,
                                         const capp::ApplicationMemory memory) {
    if (!open_ || target_xip_address < CALC_CAPP_XIP_ADDRESS_V0 ||
        memory.write == nullptr) {
        return false;
    }
    if (target_xip_address == CALC_CAPP_XIP_ADDRESS_V0) return true;
    const auto data = std::find_if(package_.segments.begin(), package_.segments.end(),
                                   [](const CalcCappSegmentV0& segment) {
                                       return segment.type == CALC_CAPP_SEGMENT_DATA;
                                   });
    if (data == package_.segments.end()) return false;
    const std::uint32_t delta = target_xip_address - CALC_CAPP_XIP_ADDRESS_V0;
    std::array<std::uint8_t, 4> bytes{};
    for (std::uint32_t index = xip_relocation_count_; index < package_.relocation_count;
         ++index) {
        CalcCappRelocationV0 relocation{};
        if (!read_relocation(index, relocation) ||
            relocation.location_segment_type != CALC_CAPP_SEGMENT_DATA ||
            relocation.kind != CALC_CAPP_RELOCATION_XIP_DELTA_32 ||
            !read_segment(*data, relocation.offset, bytes)) {
            return false;
        }
        write_u32(bytes, 0U, read_u32(bytes, 0U) + delta);
        if (!memory.write(memory.context, data->memory_address + relocation.offset, bytes))
            return false;
    }
    return true;
}

bool PackageFile::read_at(const std::uint32_t offset,
                          const std::span<std::uint8_t> destination) {
    if (!open_ || destination.size() > std::numeric_limits<UINT>::max() ||
        f_lseek(&file_, offset) != FR_OK) {
        return false;
    }
    UINT bytes_read{};
    const bool complete = f_read(&file_, destination.data(), static_cast<UINT>(destination.size()),
                                 &bytes_read) == FR_OK && bytes_read == destination.size();
    if (complete && !destination.empty()) progress_.report();
    return complete;
}

bool PackageFile::read_package(void* context, const std::uint32_t offset,
                               const std::span<std::uint8_t> destination) {
    return static_cast<PackageFile*>(context)->read_at(offset, destination);
}

bool PackageFile::read_xip(void* context, const std::uint32_t offset,
                           const std::span<std::uint8_t> destination) {
    auto& package = *static_cast<PackageFile*>(context);
    if (offset > package.xip_size_ || destination.size() > package.xip_size_ - offset) {
        return false;
    }
    return package.read_at(package.xip_file_offset_ + offset, destination);
}

bool PackageFile::read_relocated_xip(void* context, const std::uint32_t offset,
                                     const std::span<std::uint8_t> destination) {
    auto& package = *static_cast<PackageFile*>(context);
    if ((offset & 3U) != 0U || (destination.size() & 3U) != 0U ||
        !read_xip(context, offset, destination)) {
        return false;
    }
    const std::uint32_t delta =
        package.relocation_target_address_ - CALC_CAPP_XIP_ADDRESS_V0;
    if (delta == 0U || package.xip_relocation_count_ == 0U) return true;

    std::uint32_t first = 0U;
    std::uint32_t last = package.xip_relocation_count_;
    while (first < last) {
        const std::uint32_t middle = first + (last - first) / 2U;
        CalcCappRelocationV0 relocation{};
        if (!package.read_relocation(middle, relocation)) return false;
        if (relocation.offset < offset) first = middle + 1U;
        else last = middle;
    }
    const std::uint64_t end = static_cast<std::uint64_t>(offset) + destination.size();
    for (std::uint32_t index = first; index < package.xip_relocation_count_; ++index) {
        CalcCappRelocationV0 relocation{};
        if (!package.read_relocation(index, relocation)) return false;
        if (relocation.offset >= end) break;
        if (relocation.offset < offset || relocation.offset + 4U > end) return false;
        const std::size_t local = relocation.offset - offset;
        write_u32(destination, local, read_u32(destination, local) + delta);
    }
    return true;
}

}  // namespace calc::app
