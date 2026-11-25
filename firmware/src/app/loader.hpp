#ifndef CALC_FIRMWARE_APP_LOADER_HPP
#define CALC_FIRMWARE_APP_LOADER_HPP

#include "app/cache.hpp"
#include "app/package_file.hpp"
#include "app/pinned_store.hpp"

#include <calc/application_memory.hpp>
#include <calc/package_validator.hpp>

namespace calc::app {

enum class PrepareStatus {
    ready,
    reused,
    package_error,
    install_error,
    memory_error,
    fixture_mismatch,
};

struct PrepareResult {
    PrepareStatus status{PrepareStatus::package_error};
    PackageOpenResult package_open{};
    CacheInstallResult cache_install{CacheInstallResult::invalid_argument};
    capp::ApplicationMemoryError memory_error{capp::ApplicationMemoryError::invalid_layout};
    capp::ApplicationMemoryPlan memory_plan{};
    capp::ApplicationPlacement placement{capp::ApplicationPlacement::xip};
    std::uint32_t xip_address{CALC_CAPP_XIP_ADDRESS_V0};
    capp::ValidatedPackage package{};
};

enum class PinStatus {
    ready,
    package_error,
    unsupported_package,
    store_error,
};

struct PinResult {
    PinStatus status{PinStatus::package_error};
    PackageOpenResult package_open{};
    PinnedStoreResult store_result{PinnedStoreResult::invalid_argument};
};

enum class CompactStatus {
    compacted,
    already_compact,
    no_pins,
    preflight_failed,
    no_space,
    storage_error,
    install_failed,
};

struct CompactResult {
    CompactStatus status{CompactStatus::preflight_failed};
    std::uint32_t total{};
    std::uint32_t completed{};
    std::uint32_t failed_slot{UINT32_MAX};
};

class Loader final {
public:
    [[nodiscard]] PrepareResult prepare(PackageFile& file, const char* path, CacheStorage storage,
                                        capp::ApplicationMemory memory,
                                        std::uint32_t shell_abi_version,
                                        const capp::Sha256Digest* expected_digest = nullptr,
                                        const capp::ApplicationPlacement* expected_placement = nullptr,
                                        WorkProgress progress = {});
    [[nodiscard]] PinResult pin(const char* path, std::uint32_t slot,
                                CacheStorage storage, std::uint32_t shell_abi_version,
                                WorkProgress progress = {});
    [[nodiscard]] CompactResult compact_pins(const char* app_root,
                                             CacheStorage storage,
                                             std::uint32_t shell_abi_version,
                                             WorkProgress progress = {});
    [[nodiscard]] PinnedStoreResult unpin(std::uint32_t slot, CacheStorage storage) {
        return remove_pin(storage, slot);
    }
};

}  // namespace calc::app

#endif
