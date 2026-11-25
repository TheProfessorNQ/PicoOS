#ifndef CALC_FIRMWARE_APP_CACHE_HPP
#define CALC_FIRMWARE_APP_CACHE_HPP

#include <calc/capp_format.h>
#include <calc/sha256.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::app {

inline constexpr std::uint32_t cache_bluetooth_store_offset = 0x00170000U;
inline constexpr std::uint32_t cache_bluetooth_store_size = 0x00002000U;
inline constexpr std::uint32_t cache_xip_flash_offset = 0x00180000U;
inline constexpr std::uint32_t cache_flash_limit = 0x00400000U;
inline constexpr std::uint32_t cache_erase_size = 4096U;
inline constexpr std::uint32_t cache_program_size = 256U;

struct CacheRecord {
    std::uint32_t payload_size{};
    std::uint32_t entry_offset{};
    std::uint32_t abi_version{};
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id{};
    capp::Sha256Digest package_digest{};
    capp::Sha256Digest payload_digest{};
};

struct CacheStorage {
    void* context{};
    std::uint32_t size{};
    bool (*erase)(void* context, std::uint32_t offset, std::uint32_t size){};
    bool (*program)(void* context, std::uint32_t offset,
                    std::span<const std::uint8_t> bytes){};
    bool (*read)(void* context, std::uint32_t offset, std::span<std::uint8_t> bytes){};
};

struct CacheSource {
    void* context{};
    std::uint32_t size{};
    bool (*read)(void* context, std::uint32_t offset, std::span<std::uint8_t> bytes){};
};

struct CacheInstallRequest {
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id{};
    capp::Sha256Digest package_digest{};
    std::uint32_t entry_offset{};
    std::uint32_t abi_version{};
    CacheSource source{};
};

struct CacheWearEstimate {
    std::uint32_t erase_operations{};
    std::uint32_t erased_sectors{};
    std::uint32_t program_operations{};
    std::uint32_t programmed_pages{};
};

enum class CacheInstallResult {
    installed,
    reused,
    not_required,
    invalid_argument,
    source_error,
    no_space,
    storage_error,
    verification_failed,
};

enum class CacheRecoveryResult {
    empty,
    valid,
    corrupt_record_erased,
    storage_error,
};

[[nodiscard]] bool read_valid_cache(CacheStorage storage, CacheRecord& record,
                                    bool verify_payload);
[[nodiscard]] CacheInstallResult install_cache(CacheStorage storage,
                                               const CacheInstallRequest& request);
[[nodiscard]] CacheRecoveryResult recover_cache(CacheStorage storage);
[[nodiscard]] CacheWearEstimate estimate_cache_install(std::uint32_t payload_size);

}  // namespace calc::app

#endif
