#ifndef CALC_FIRMWARE_APP_FLASH_STORE_HPP
#define CALC_FIRMWARE_APP_FLASH_STORE_HPP

#include "app/cache.hpp"
#include <calc/package_validator.hpp>

#include <algorithm>
#include <array>
#include <cstdint>

namespace calc::app {

// The resident image is held below the 1,392 KiB engineering budget and the
// 1,408 KiB hard boundary. The following 64 KiB is the OS-owned allocation
// journal; Bluetooth then owns two 4 KiB banks inside the remaining protected
// 1.5 MiB resident region. Application XIP begins at 0x00180000.
inline constexpr std::uint32_t flash_store_metadata_offset = 0x00160000U;
inline constexpr std::uint32_t flash_store_metadata_size = 0x00010000U;
inline constexpr std::uint32_t flash_store_snapshot_size = cache_erase_size;
inline constexpr std::uint32_t flash_store_snapshot_count =
    flash_store_metadata_size / flash_store_snapshot_size;

// Block zero is a 512 KiB transient head. Every following allocation unit is
// 64 KiB; pinned records are logical slots whose physical extents are selected
// dynamically. The pre-final flash-map change intentionally invalidates older
// packages and allocation journals rather than silently reinterpreting them.
inline constexpr std::uint32_t flash_store_block0_offset = cache_xip_flash_offset;
inline constexpr std::uint32_t flash_store_block0_size = 0x00080000U;
inline constexpr std::uint32_t flash_store_block_size = 0x00010000U;
inline constexpr std::uint32_t flash_store_first_persistent_offset = 0x00200000U;
inline constexpr std::uint32_t flash_store_max_blocks = 225U;
inline constexpr std::uint32_t flash_store_max_entries = 30U;
inline constexpr std::uint32_t flash_store_max_pins = flash_store_max_entries - 1U;

enum class FlashStoreEntryKind : std::uint16_t {
    empty = 0U,
    transient = 1U,
    pinned = 2U,
    rebuild_pending = 3U,
};

struct FlashStoreEntry {
    FlashStoreEntryKind kind{FlashStoreEntryKind::empty};
    std::uint16_t start_block{};
    std::uint16_t block_count{};
    std::uint32_t payload_size{};
    std::uint32_t entry_offset{};
    std::uint32_t abi_version{};
    std::uint32_t xip_address{};
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id{};
    capp::Sha256Digest package_digest{};
    capp::Sha256Digest payload_digest{};
    capp::PinLaunchTag launch_tag{};
};

struct FlashStoreTable {
    std::uint32_t generation{};
    std::uint16_t block_count{};
    std::array<FlashStoreEntry, flash_store_max_entries> entries{};
};

enum class FlashStoreLoadResult {
    empty,
    valid,
    storage_error,
};

struct FlashStoreState {
    FlashStoreTable table{};
    FlashStoreLoadResult result{FlashStoreLoadResult::empty};
    std::uint32_t active_snapshot{};
};

[[nodiscard]] constexpr std::uint32_t flash_store_block_count_for(
    const std::uint32_t flash_size) {
    return flash_size < flash_store_first_persistent_offset ? 0U
        : std::min<std::uint32_t>(
              1U + (flash_size - flash_store_first_persistent_offset) /
                       flash_store_block_size,
              flash_store_max_blocks);
}

[[nodiscard]] constexpr std::uint32_t flash_store_persistent_slot_count_for(
    const std::uint32_t flash_size) {
    const std::uint32_t blocks = flash_store_block_count_for(flash_size);
    return blocks <= 1U ? 0U
                        : std::min<std::uint32_t>(blocks - 1U,
                                                  flash_store_max_pins);
}

[[nodiscard]] constexpr std::uint32_t flash_store_block_offset(
    const std::uint32_t block) {
    return block == 0U ? flash_store_block0_offset
                       : flash_store_first_persistent_offset +
                             (block - 1U) * flash_store_block_size;
}

[[nodiscard]] constexpr std::uint32_t flash_store_extent_capacity(
    const std::uint32_t start_block, const std::uint32_t block_count) {
    return block_count == 0U ? 0U
        : start_block == 0U
            ? flash_store_block0_size + (block_count - 1U) * flash_store_block_size
            : block_count * flash_store_block_size;
}

[[nodiscard]] constexpr std::uint32_t flash_store_blocks_required(
    const std::uint32_t start_block, const std::uint32_t payload_size) {
    if (payload_size == 0U) return 0U;
    if (start_block == 0U) {
        if (payload_size <= flash_store_block0_size) return 1U;
        return 1U + (payload_size - flash_store_block0_size +
                     flash_store_block_size - 1U) / flash_store_block_size;
    }
    return (payload_size + flash_store_block_size - 1U) / flash_store_block_size;
}

static_assert(flash_store_metadata_offset + flash_store_metadata_size ==
              cache_bluetooth_store_offset);
static_assert(cache_bluetooth_store_offset + cache_bluetooth_store_size <=
              cache_xip_flash_offset);
static_assert(flash_store_block0_offset + flash_store_block0_size ==
              flash_store_block_offset(1U));
static_assert(flash_store_block_offset(33U) == 0x00400000U);
static_assert(flash_store_block_offset(225U) == 0x01000000U);
static_assert(flash_store_block_count_for(4U * 1024U * 1024U) == 33U);
static_assert(flash_store_block_count_for(16U * 1024U * 1024U) == 225U);
static_assert(flash_store_persistent_slot_count_for(4U * 1024U * 1024U) == 29U);
static_assert(flash_store_persistent_slot_count_for(16U * 1024U * 1024U) == 29U);

[[nodiscard]] FlashStoreState load_flash_store(CacheStorage storage);
[[nodiscard]] bool commit_flash_store(CacheStorage storage, FlashStoreState& state);
[[nodiscard]] const FlashStoreEntry* flash_store_entry_covering(
    const FlashStoreTable& table, std::uint32_t block);
[[nodiscard]] FlashStoreEntry* flash_store_entry_covering(FlashStoreTable& table,
                                                          std::uint32_t block);
[[nodiscard]] bool flash_store_range_free(const FlashStoreTable& table,
                                          std::uint32_t start_block,
                                          std::uint32_t block_count,
                                          std::uint32_t ignored_start = UINT32_MAX);

}  // namespace calc::app

#endif
