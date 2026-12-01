#ifndef CALC_FIRMWARE_APP_PACKAGE_FILE_HPP
#define CALC_FIRMWARE_APP_PACKAGE_FILE_HPP

#include "app/cache.hpp"
#include "app/work_progress.hpp"

#include <calc/application_memory.hpp>
#include <calc/package_validator.hpp>
#include <ff.h>

#include <cstdint>
#include <span>

namespace calc::app {

enum class PackageOpenStatus {
    ready,
    open_failed,
    invalid_size,
    validation_failed,
};

struct PackageOpenResult {
    PackageOpenStatus status{PackageOpenStatus::open_failed};
    capp::PackageValidationError validation_error{capp::PackageValidationError::none};
};

class PackageFile final {
public:
    PackageFile() = default;
    ~PackageFile();

    PackageFile(const PackageFile&) = delete;
    PackageFile& operator=(const PackageFile&) = delete;

    [[nodiscard]] PackageOpenResult open(const char* path, std::uint32_t shell_abi_version,
                                         WorkProgress progress = {},
                                         capp::ValidationScope scope = capp::ValidationScope::launch,
                                         capp::PinLaunchLookup pin = {});
    // Failed FAT closure retains the object so a caller can retry or fail closed.
    bool close();
    void finish_loading() { progress_ = {}; }

    [[nodiscard]] bool is_open() const { return open_; }
    [[nodiscard]] const capp::ValidatedPackage& package() const { return package_; }
    [[nodiscard]] CacheSource xip_source();
    [[nodiscard]] CacheSource relocated_xip_source(std::uint32_t target_xip_address);
    [[nodiscard]] capp::SegmentSource segment_source();
    [[nodiscard]] capp::PackageSource package_source() {
        return open_ ? capp::PackageSource{this, package_.file_size, read_package}
                     : capp::PackageSource{};
    }
    [[nodiscard]] bool read_relocation(std::uint32_t index,
                                       CalcCappRelocationV0& relocation);
    [[nodiscard]] bool apply_data_relocations(std::uint32_t target_xip_address,
                                              capp::ApplicationMemory memory);
    [[nodiscard]] bool read_segment(const CalcCappSegmentV0& segment, std::uint32_t offset,
                                    std::span<std::uint8_t> destination);

private:
    [[nodiscard]] bool read_at(std::uint32_t offset, std::span<std::uint8_t> destination);
    static bool read_package(void* context, std::uint32_t offset,
                             std::span<std::uint8_t> destination);
    static bool read_xip(void* context, std::uint32_t offset,
                         std::span<std::uint8_t> destination);
    static bool read_relocated_xip(void* context, std::uint32_t offset,
                                   std::span<std::uint8_t> destination);

    FIL file_{};
    bool open_{};
    capp::ValidatedPackage package_{};
    std::uint32_t xip_file_offset_{};
    std::uint32_t xip_size_{};
    std::uint32_t relocation_target_address_{CALC_CAPP_XIP_ADDRESS_V0};
    std::uint32_t xip_relocation_count_{};
    WorkProgress progress_{};
};

}  // namespace calc::app

#endif
