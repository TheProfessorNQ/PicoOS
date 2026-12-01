#ifndef CALC_FIRMWARE_APP_PINNED_STORE_HPP
#define CALC_FIRMWARE_APP_PINNED_STORE_HPP

#include "app/flash_store.hpp"

#include <array>
#include <cstdint>

namespace calc::app {

inline constexpr std::uint32_t pinned_slot_count = flash_store_max_pins;

[[nodiscard]] constexpr std::uint32_t pinned_xip_address_for_block(
    const std::uint32_t start_block) {
    return 0x10000000U + flash_store_block_offset(start_block);
}

struct PinnedRecord {
    std::uint32_t slot{};
    std::uint32_t block_count{};
    std::uint32_t payload_size{};
    std::uint32_t entry_offset{};
    std::uint32_t abi_version{};
    std::uint32_t xip_address{};
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id{};
    capp::Sha256Digest package_digest{};
    capp::Sha256Digest payload_digest{};
    capp::PinLaunchTag launch_tag{};
};

struct PinnedInstallRequest {
    std::uint32_t slot{};
    std::uint32_t xip_address{};
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id{};
    capp::Sha256Digest package_digest{};
    std::uint32_t entry_offset{};
    std::uint32_t abi_version{};
    CacheSource relocated_source{};
    capp::PinLaunchTag launch_tag{};
};

enum class PinnedSlotState {
    unavailable,
    empty,
    valid,
    continuation,
    transient,
    rebuild_pending,
    invalid,
};

struct PinnedSlotInspection {
    PinnedSlotState state{PinnedSlotState::unavailable};
    PinnedRecord record{};
};

enum class PinnedStoreResult {
    installed,
    reused,
    removed,
    empty,
    not_found,
    no_space,
    invalid_argument,
    source_error,
    storage_error,
    verification_failed,
};

struct PinnedInstallPlan {
    PinnedStoreResult result{PinnedStoreResult::invalid_argument};
    std::uint32_t slot{};
    std::uint32_t start_block{};
    std::uint32_t block_count{};
    std::uint32_t xip_address{};
};

[[nodiscard]] std::uint32_t available_pinned_slot_count(CacheStorage storage);
[[nodiscard]] bool read_pinned_slot(CacheStorage storage, std::uint32_t slot,
                                    PinnedRecord& record, bool verify_payload);
[[nodiscard]] PinnedSlotInspection inspect_pinned_slot(CacheStorage storage,
                                                       std::uint32_t slot,
                                                       bool verify_payload = false);
[[nodiscard]] bool find_matching_pin(
    CacheStorage storage,
    const std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE>& application_id,
    const capp::Sha256Digest& package_digest, std::uint32_t abi_version,
    std::uint32_t entry_offset, PinnedRecord& record, bool verify_payload = true);
[[nodiscard]] PinnedInstallPlan plan_pinned_install(CacheStorage storage,
                                                    std::uint32_t slot,
                                                    std::uint32_t payload_size);
struct LaunchPin {
    CacheStorage storage;
    std::uint32_t abi;
    PinnedRecord record{};
    bool candidate{}, matched{};
    static bool lookup(void* context, capp::PackageSource source, const capp::ValidatedPackage& package,
                       capp::Sha256Digest& executable);
};
[[nodiscard]] bool pinned_source_matches(CacheSource source,const PinnedRecord& pin);
[[nodiscard]] bool refresh_pin_tag(CacheStorage storage,const PinnedRecord& pin,
                                   const capp::PinLaunchTag& tag);
[[nodiscard]] PinnedStoreResult install_pinned(CacheStorage storage,
                                               const PinnedInstallRequest& request);
[[nodiscard]] PinnedStoreResult remove_pin(CacheStorage storage, std::uint32_t slot);
[[nodiscard]] PinnedStoreResult begin_pinned_rebuild(CacheStorage storage);

}  // namespace calc::app

#endif
