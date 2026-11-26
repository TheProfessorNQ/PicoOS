#include "capp_reader.hpp"
#include "fixture_writer.hpp"
#include "package_writer.hpp"
#include "app/cache.hpp"

#include <calc/api.h>
#include <calc/application_memory.hpp>
#include <calc/package_validator.hpp>
#include <calc/sha256.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct VectorSource {
    std::vector<std::uint8_t>* bytes{};
    std::uint32_t fail_at{std::numeric_limits<std::uint32_t>::max()};
    std::size_t largest_read{};
};

class MemoryFlash final {
public:
    MemoryFlash() : bytes_(calc::app::cache_flash_limit, 0xffU) {}

    calc::app::CacheStorage storage() {
        return {this, static_cast<std::uint32_t>(bytes_.size()), erase_callback,
                program_callback, read_callback};
    }

private:
    static bool erase_callback(void* context, const std::uint32_t offset,
                               const std::uint32_t size) {
        auto& self = *static_cast<MemoryFlash*>(context);
        if (offset % calc::app::cache_erase_size != 0U ||
            size % calc::app::cache_erase_size != 0U || offset > self.bytes_.size() ||
            size > self.bytes_.size() - offset) return false;
        std::fill(self.bytes_.begin() + offset, self.bytes_.begin() + offset + size,
                  std::uint8_t{0xffU});
        return true;
    }

    static bool program_callback(void* context, const std::uint32_t offset,
                                 const std::span<const std::uint8_t> bytes) {
        auto& self = *static_cast<MemoryFlash*>(context);
        if (offset % calc::app::cache_program_size != 0U ||
            bytes.size() % calc::app::cache_program_size != 0U ||
            offset > self.bytes_.size() || bytes.size() > self.bytes_.size() - offset) {
            return false;
        }
        for (std::size_t index = 0; index < bytes.size(); ++index) {
            if ((self.bytes_[offset + index] & bytes[index]) != bytes[index]) return false;
            self.bytes_[offset + index] &= bytes[index];
        }
        return true;
    }

    static bool read_callback(void* context, const std::uint32_t offset,
                              const std::span<std::uint8_t> destination) {
        auto& self = *static_cast<MemoryFlash*>(context);
        if (offset > self.bytes_.size() || destination.size() > self.bytes_.size() - offset) {
            return false;
        }
        std::copy_n(self.bytes_.begin() + offset, destination.size(), destination.begin());
        return true;
    }

    std::vector<std::uint8_t> bytes_;
};

struct SegmentSource {
    std::vector<std::uint8_t>* bytes{};
    std::uint32_t base{};
    std::uint32_t size{};
};

struct AppArena {
    std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(
        CALC_CAPP_APP_RAM_LIMIT_V0 - CALC_CAPP_APP_RAM_ADDRESS_V0, 0xaaU);
};

bool write_arena(void* context, const std::uint32_t address,
                 const std::span<const std::uint8_t> source) {
    auto& arena = *static_cast<AppArena*>(context);
    if (address < CALC_CAPP_APP_RAM_ADDRESS_V0) return false;
    const std::size_t offset = address - CALC_CAPP_APP_RAM_ADDRESS_V0;
    if (offset > arena.bytes.size() || source.size() > arena.bytes.size() - offset) return false;
    std::copy(source.begin(), source.end(), arena.bytes.begin() + offset);
    return true;
}

bool zero_arena(void* context, const std::uint32_t address, const std::uint32_t size) {
    auto& arena = *static_cast<AppArena*>(context);
    if (address < CALC_CAPP_APP_RAM_ADDRESS_V0) return false;
    const std::size_t offset = address - CALC_CAPP_APP_RAM_ADDRESS_V0;
    if (offset > arena.bytes.size() || size > arena.bytes.size() - offset) return false;
    std::fill(arena.bytes.begin() + offset, arena.bytes.begin() + offset + size,
              std::uint8_t{0U});
    return true;
}

bool read_segment(void* context, const std::uint32_t offset,
                  const std::span<std::uint8_t> destination) {
    auto& source = *static_cast<SegmentSource*>(context);
    if (offset > source.size || destination.size() > source.size - offset) return false;
    std::copy_n(source.bytes->begin() + source.base + offset, destination.size(),
                destination.begin());
    return true;
}

bool read_vector(void* context, const std::uint32_t offset,
                 const std::span<std::uint8_t> destination) {
    auto& source = *static_cast<VectorSource*>(context);
    source.largest_read = std::max(source.largest_read, destination.size());
    if (offset >= source.fail_at || destination.size() > source.fail_at - offset ||
        offset > source.bytes->size() || destination.size() > source.bytes->size() - offset) {
        return false;
    }
    std::copy_n(source.bytes->begin() + offset, destination.size(), destination.begin());
    return true;
}

calc::capp::PackageValidationResult validate(VectorSource& source,
                                             const std::uint32_t reported_size = 0U) {
    const auto size = reported_size == 0U
        ? static_cast<std::uint32_t>(source.bytes->size())
        : reported_size;
    return calc::capp::validate_package_stream(
        {&source, size, read_vector}, CALC_ABI_VERSION);
}

void write_u32(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    bytes[offset + 2U] = static_cast<std::uint8_t>(value >> 16U);
    bytes[offset + 3U] = static_cast<std::uint8_t>(value >> 24U);
}

void reseal(std::vector<std::uint8_t>& bytes) {
    const auto parsed = calc::capp::parse_package(bytes);
    const std::uint32_t hash_offset = parsed.header.hash_offset != 0U
        ? parsed.header.hash_offset
        : static_cast<std::uint32_t>(bytes.size() - 32U);
    const auto digest = calc::capp::sha256(
        std::span<const std::uint8_t>(bytes).first(hash_offset));
    std::copy(digest.begin(), digest.end(), bytes.begin() + hash_offset);
}

bool expect(const bool condition, const std::string_view message) {
    if (!condition) std::cerr << "FAILED: " << message << '\n';
    return condition;
}

}  // namespace

int main() {
    bool passed = true;
    auto valid_bytes = calc::capp::create_loader_fixture();
    VectorSource valid_source{&valid_bytes};
    const auto valid = validate(valid_source);
    passed &= expect(valid.valid(), "loader fixture should pass streaming validation");
    passed &= expect(valid.package.segments[0].type == CALC_CAPP_SEGMENT_XIP_IMAGE,
                     "validated package should expose its XIP segment");
    passed &= expect(valid.package.requested_stack_size == 4096U,
                     "validated package should expose its memory request");
    passed &= expect(valid_source.largest_read <= 4096U,
                     "streaming validator should use bounded reads");

    calc::capp::PackageSpec hybrid_spec{};
    hybrid_spec.startup_flags=CALC_CAPP_STARTUP_ROUTED|CALC_CAPP_STARTUP_BLUETOOTH;
    hybrid_spec.application_id[0] = 0x42U;
    hybrid_spec.display_name = "Hybrid";
    hybrid_spec.version = "0.1";
    hybrid_spec.abi_minimum = CALC_ABI_VERSION;
    hybrid_spec.abi_maximum = CALC_ABI_VERSION;
    hybrid_spec.stack_size = 4096U;
    hybrid_spec.heap_size = 1024U;
    hybrid_spec.image.xip.assign(256U, 0x11U);
    hybrid_spec.image.data.assign(8U, 0x22U);
    write_u32(hybrid_spec.image.xip, 0U, CALC_CAPP_XIP_ADDRESS_V0 + 4U);
    write_u32(hybrid_spec.image.data, 0U, CALC_CAPP_XIP_ADDRESS_V0 + 8U);
    hybrid_spec.image.relocations = {
        {CALC_CAPP_SEGMENT_XIP_IMAGE, CALC_CAPP_RELOCATION_XIP_DELTA_32, 0U},
        {CALC_CAPP_SEGMENT_DATA, CALC_CAPP_RELOCATION_XIP_DELTA_32, 0U}};
    hybrid_spec.image.data_address = CALC_CAPP_APP_RAM_ADDRESS_V0;
    hybrid_spec.image.bss_address = CALC_CAPP_APP_RAM_ADDRESS_V0 + 8U;
    hybrid_spec.image.bss_size = 8U;
    hybrid_spec.sram_image.code.assign(64U, 0x33U);
    hybrid_spec.sram_image.data.assign(8U, 0x44U);
    hybrid_spec.sram_image.code_address = CALC_CAPP_APP_RAM_ADDRESS_V0;
    hybrid_spec.sram_image.data_address = CALC_CAPP_SRAM_DATA_ADDRESS_V0;
    hybrid_spec.sram_image.bss_address = CALC_CAPP_SRAM_DATA_ADDRESS_V0 + 8U;
    hybrid_spec.sram_image.bss_size = 8U;
    std::string hybrid_error;
    auto hybrid_bytes = calc::capp::create_package(hybrid_spec, hybrid_error);
    auto maximum_metadata_spec = hybrid_spec;
    maximum_metadata_spec.display_name.assign(32,'N');
    maximum_metadata_spec.version.assign(16,'V');
    maximum_metadata_spec.author.assign(64,'A');
    maximum_metadata_spec.description.assign(160,'D');
    auto maximum_metadata_bytes = calc::capp::create_package(maximum_metadata_spec,hybrid_error);
    VectorSource maximum_metadata_source{&maximum_metadata_bytes};
    const auto maximum_metadata_host = calc::capp::parse_package(maximum_metadata_bytes);
    passed &= expect(maximum_metadata_host.valid && maximum_metadata_host.header.metadata_size == 320U &&
                         validate(maximum_metadata_source).valid(),
                     "all four maximum-size metadata fields remain accepted by both validators");
    auto oversized_metadata = maximum_metadata_bytes;
    write_u32(oversized_metadata,48U,324U);
    reseal(oversized_metadata);
    VectorSource oversized_metadata_source{&oversized_metadata};
    passed &= expect(validate(oversized_metadata_source).error == calc::capp::PackageValidationError::invalid_metadata,
                     "impossible metadata size rejected before bounded buffer read");
    VectorSource hybrid_source{&hybrid_bytes};
    const auto hybrid = validate(hybrid_source);
    passed &= expect(hybrid.valid() &&
                         hybrid.package.startup_flags==hybrid_spec.startup_flags &&
                         hybrid.package.execution_model == CALC_CAPP_EXECUTION_HYBRID_V0 &&
                         hybrid.package.segment_count == 6U &&
                         hybrid.package.format_minor == 2U &&
                         hybrid.package.relocation_count == 2U,
                     "relocatable hybrid package should pass streaming validation");
    passed &= expect(calc::capp::plan_application_memory(
                         hybrid.package, calc::capp::ApplicationPlacement::sram).valid(),
                     "hybrid package should expose a valid SRAM launch plan");
    AppArena hybrid_arena;
    calc::capp::ApplicationMemoryPlan hybrid_plan{};
    passed &= expect(calc::capp::initialize_application_memory(
                         hybrid.package, {&hybrid_source, read_vector},
                         {&hybrid_arena, write_arena, zero_arena}, hybrid_plan,
                         calc::capp::ApplicationPlacement::sram) ==
                         calc::capp::ApplicationMemoryError::none &&
                         std::all_of(hybrid_arena.bytes.begin(),
                                     hybrid_arena.bytes.begin() + 64U,
                                     [](const std::uint8_t byte) { return byte == 0x33U; }),
                     "SRAM initialization should copy executable bytes without flash");

    auto bad_relocation = hybrid_bytes;
    const auto parsed_hybrid = calc::capp::parse_package(bad_relocation);
    write_u32(bad_relocation, parsed_hybrid.header.relocation_table_offset + 4U, 2U);
    reseal(bad_relocation);
    VectorSource bad_relocation_source{&bad_relocation};
    passed &= expect(validate(bad_relocation_source).error ==
                         calc::capp::PackageValidationError::invalid_relocation,
                     "unaligned relocation should be rejected after hash validation");

    hybrid_spec.sram_image = {};
    auto xip_only_bytes = calc::capp::create_package(hybrid_spec, hybrid_error);
    VectorSource xip_only_source{&xip_only_bytes};
    const auto xip_only = validate(xip_only_source);
    const auto xip_only_host = calc::capp::parse_package(xip_only_bytes);
    passed &= expect(xip_only.valid() && xip_only_host.valid &&
                         xip_only.package.format_minor == 4U &&
                         xip_only.package.execution_model == CALC_CAPP_EXECUTION_XIP_SLOT_V0 &&
                         xip_only.package.segment_count == 3U &&
                         xip_only.package.relocation_count == 2U,
                     "XIP-only relocations survive both validators without SRAM sections");
    if (xip_only.valid() && xip_only_host.valid) {
        write_u32(xip_only_bytes, xip_only_host.header.relocation_table_offset + 4U, 2U);
        reseal(xip_only_bytes);
        passed &= expect(validate(xip_only_source).error ==
                             calc::capp::PackageValidationError::invalid_relocation &&
                             !calc::capp::parse_package(xip_only_bytes).valid,
                         "malformed XIP-only relocations fail closed in both validators");
    }

    VectorSource failed_read{&valid_bytes, 0U};
    passed &= expect(validate(failed_read).error == calc::capp::PackageValidationError::source_read,
                     "source I/O failure should be distinct from malformed data");

    VectorSource truncated{&valid_bytes};
    passed &= expect(validate(truncated, 127U).error ==
                         calc::capp::PackageValidationError::invalid_source,
                     "truncated header should be rejected before reading");

    auto stale_hash = valid_bytes;
    stale_hash[1024U] ^= 0x80U;
    VectorSource stale_source{&stale_hash};
    passed &= expect(validate(stale_source).error ==
                         calc::capp::PackageValidationError::hash_mismatch,
                     "stale package hash should be rejected");

    auto bad_abi = valid_bytes;
    write_u32(bad_abi, 20U, CALC_ABI_VERSION + 1U);
    write_u32(bad_abi, 24U, CALC_ABI_VERSION + 1U);
    reseal(bad_abi);
    VectorSource abi_source{&bad_abi};
    passed &= expect(validate(abi_source).error ==
                         calc::capp::PackageValidationError::incompatible_abi,
                     "incompatible ABI should be rejected");

    const auto parsed = calc::capp::parse_package(valid_bytes);
    auto overlapping = valid_bytes;
    const std::uint32_t segment_table = parsed.header.segment_table_offset;
    write_u32(overlapping, segment_table + 4U, 768U);
    reseal(overlapping);
    VectorSource overlap_source{&overlapping};
    passed &= expect(validate(overlap_source).error ==
                         calc::capp::PackageValidationError::overlapping_ranges,
                     "overlapping segment payload should be rejected");

    auto bad_memory = valid_bytes;
    write_u32(bad_memory, 84U, 3U);
    reseal(bad_memory);
    VectorSource memory_source{&bad_memory};
    passed &= expect(validate(memory_source).error ==
                         calc::capp::PackageValidationError::invalid_memory_request,
                     "invalid stack request should be rejected");

    const auto xip = std::find_if(valid.package.segments.begin(), valid.package.segments.end(),
                                  [](const CalcCappSegmentV0& segment) {
                                      return segment.type == CALC_CAPP_SEGMENT_XIP_IMAGE;
                                  });
    SegmentSource xip_source{&valid_bytes, xip->file_offset, xip->file_size};
    const calc::app::CacheInstallRequest install_request{
        valid.package.application_id, valid.package.package_digest,
        valid.package.entry_offset, CALC_ABI_VERSION,
        {&xip_source, xip_source.size, read_segment}};
    MemoryFlash flash;
    passed &= expect(calc::app::install_cache(flash.storage(), install_request) ==
                         calc::app::CacheInstallResult::installed,
                     "validated package XIP stream should install into the cache");
    calc::app::CacheRecord installed_record{};
    passed &= expect(calc::app::read_valid_cache(flash.storage(), installed_record, true) &&
                         installed_record.application_id == valid.package.application_id,
                     "installed package stream should produce a valid matching cache record");

    if (!passed) return 1;
    std::cout << "Streaming package validation tests passed.\n";
    return 0;
}
