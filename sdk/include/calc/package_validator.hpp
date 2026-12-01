#pragma once

#include <calc/capp_format.h>
#include <calc/sha256.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::capp {

struct PackageSource {
    void* context{};
    std::uint32_t size{};
    bool (*read)(void* context, std::uint32_t offset, std::span<std::uint8_t> destination){};
};

enum class PackageValidationError {
    none,
    invalid_source,
    source_read,
    unsupported_header,
    incompatible_abi,
    invalid_identity,
    invalid_sections,
    invalid_metadata,
    invalid_icon,
    invalid_segment,
    invalid_relocation,
    invalid_resource,
    overlapping_ranges,
    invalid_memory_request,
    hash_mismatch,
};

struct ValidatedPackage {
    std::uint32_t startup_flags{};
    std::uint16_t format_minor{};
    std::uint16_t segment_count{};
    std::uint32_t execution_model{};
    std::uint32_t file_size{};
    std::uint32_t abi_minimum{};
    std::uint32_t abi_maximum{};
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id{};
    std::array<CalcCappSegmentV0, CALC_CAPP_MAX_SEGMENTS_V0> segments{};
    std::uint32_t entry_offset{};
    std::uint32_t alternate_entry_offset{};
    std::uint32_t relocation_table_offset{};
    std::uint32_t relocation_count{};
    std::uint16_t relocation_entry_size{};
    std::uint32_t resource_payload_offset{};
    std::uint32_t resource_table_offset{};
    std::uint16_t resource_count{};
    std::uint16_t resource_entry_size{};
    std::uint32_t requested_stack_size{};
    std::uint32_t requested_heap_size{};
    std::uint32_t hash_offset{};
    Sha256Digest package_digest{};
    // Identity of the bytes installed in executable flash. Resources and
    // mutable SRAM initializers intentionally do not contribute to this value.
    Sha256Digest executable_digest{};
};

struct PackageValidationResult {
    PackageValidationError error{PackageValidationError::invalid_source};
    ValidatedPackage package{};

    [[nodiscard]] bool valid() const { return error == PackageValidationError::none; }
};

enum class ValidationScope { launch, entire_file };

using PinLaunchTag = std::array<std::uint8_t,16>;
// Binds the published package trailer and all startup bytes except the two
// code images. Only use with a structurally checked segment layout.
[[nodiscard]] bool compute_pin_launch_tag(PackageSource source, const ValidatedPackage& package,
                                          PinLaunchTag& tag);
struct PinLaunchLookup {
    void* context{};
    bool (*match)(void*, PackageSource, const ValidatedPackage&, Sha256Digest& executable){};
};

// Reads and authenticates a single chunk into caller-owned scratch space.
[[nodiscard]] bool read_resource_chunk(PackageSource source, const ValidatedPackage& package,
                                       std::uint32_t number, std::span<std::uint8_t> bytes);
[[nodiscard]] PackageValidationResult validate_package_stream(PackageSource source,
                                                              std::uint32_t shell_abi_version,
                                                              ValidationScope scope = ValidationScope::launch,
                                                              PinLaunchLookup pin = {});
[[nodiscard]] const char* package_validation_error_text(PackageValidationError error);

}  // namespace calc::capp
