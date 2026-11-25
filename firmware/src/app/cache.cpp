#include "app/cache.hpp"
#include "app/flash_store.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::app {

#if defined(_MSC_VER)
#define PICOOS_CACHE_NOINLINE __declspec(noinline)
#else
#define PICOOS_CACHE_NOINLINE [[gnu::noinline]]
#endif

namespace {

bool storage_usable(const CacheStorage& storage) {
    return storage.size >= cache_flash_limit && storage.erase != nullptr &&
           storage.program != nullptr && storage.read != nullptr;
}

bool source_usable(const CacheStorage& storage, const CacheSource& source) {
    const std::uint32_t blocks = flash_store_block_count_for(storage.size);
    return source.read != nullptr && source.size != 0U &&
           source.size % cache_program_size == 0U && blocks != 0U &&
           source.size <= flash_store_extent_capacity(0U, blocks);
}

bool nonzero_id(const std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE>& id) {
    return std::any_of(id.begin(), id.end(), [](const std::uint8_t byte) {
        return byte != 0U;
    });
}

bool hash_source(const CacheSource& source, capp::Sha256Digest& digest) {
    capp::Sha256 hash;
    std::array<std::uint8_t, cache_program_size> page{};
    for (std::uint32_t offset = 0U; offset < source.size; offset += cache_program_size) {
        if (!source.read(source.context, offset, page)) return false;
        hash.update(page);
    }
    digest = hash.finish();
    return true;
}

bool hash_installed_payload(const CacheStorage& storage, const std::uint32_t offset,
                            const std::uint32_t size, capp::Sha256Digest& digest) {
    capp::Sha256 hash;
    std::array<std::uint8_t, cache_program_size> page{};
    for (std::uint32_t position = 0U; position < size;
         position += cache_program_size) {
        if (!storage.read(storage.context, offset + position, page)) return false;
        hash.update(page);
    }
    digest = hash.finish();
    return true;
}

CacheRecord cache_record(const FlashStoreEntry& entry) {
    return {entry.payload_size, entry.entry_offset, entry.abi_version,
            entry.application_id, entry.package_digest, entry.payload_digest};
}

bool records_match(const FlashStoreEntry& record, const CacheInstallRequest& request,
                   const capp::Sha256Digest& payload_digest) {
    return record.kind == FlashStoreEntryKind::transient &&
           record.start_block == 0U && record.payload_size == request.source.size &&
           record.entry_offset == request.entry_offset &&
           record.abi_version == request.abi_version &&
           record.application_id == request.application_id &&
           record.package_digest == request.package_digest &&
           record.payload_digest == payload_digest;
}

}  // namespace

PICOOS_CACHE_NOINLINE bool read_valid_cache(const CacheStorage storage, CacheRecord& record,
                      const bool verify_payload) {
    if (!storage_usable(storage)) return false;
    const FlashStoreState state = load_flash_store(storage);
    if (state.result != FlashStoreLoadResult::valid) return false;
    const FlashStoreEntry& entry = state.table.entries[0];
    if (entry.kind != FlashStoreEntryKind::transient || entry.start_block != 0U)
        return false;
    if (verify_payload) {
        capp::Sha256Digest digest{};
        if (!hash_installed_payload(storage, flash_store_block_offset(0U),
                                    entry.payload_size, digest) ||
            digest != entry.payload_digest) {
            return false;
        }
    }
    record = cache_record(entry);
    return true;
}

// Keep the allocation-table frame out of the final independent journal/payload
// verification call. Both routines need a table, but never at the same time.
PICOOS_CACHE_NOINLINE static CacheInstallResult install_cache_payload(
    const CacheStorage storage, const CacheInstallRequest& request) {
    if (!storage_usable(storage) || !source_usable(storage, request.source) ||
        !nonzero_id(request.application_id) || request.abi_version == 0U ||
        request.entry_offset >= request.source.size || (request.entry_offset & 1U) != 0U) {
        return CacheInstallResult::invalid_argument;
    }

    capp::Sha256Digest source_digest{};
    if (!hash_source(request.source, source_digest))
        return CacheInstallResult::source_error;

    FlashStoreState state = load_flash_store(storage);
    if (state.result == FlashStoreLoadResult::storage_error)
        return CacheInstallResult::storage_error;
    const FlashStoreEntry& existing = state.table.entries[0];
    if (records_match(existing, request, source_digest)) {
        capp::Sha256Digest installed{};
        if (!hash_installed_payload(storage, flash_store_block_offset(0U),
                                    existing.payload_size, installed))
            return CacheInstallResult::storage_error;
        if (installed == existing.payload_digest) return CacheInstallResult::reused;
    }

    const std::uint32_t blocks = flash_store_blocks_required(0U, request.source.size);
    if (blocks == 0U || blocks > state.table.block_count ||
        !flash_store_range_free(state.table, 0U, blocks, 0U)) {
        return CacheInstallResult::no_space;
    }

    if (existing.kind != FlashStoreEntryKind::empty) {
        state.table.entries[0] = {};
        if (!commit_flash_store(storage, state)) return CacheInstallResult::storage_error;
    }

    const std::uint32_t payload_offset = flash_store_block_offset(0U);
    const std::uint32_t erase_size =
        (request.source.size + cache_erase_size - 1U) & ~(cache_erase_size - 1U);
    if (!storage.erase(storage.context, payload_offset, erase_size))
        return CacheInstallResult::storage_error;

    std::array<std::uint8_t, cache_program_size> source_page{};
    std::array<std::uint8_t, cache_program_size> verify_page{};
    for (std::uint32_t offset = 0U; offset < request.source.size;
         offset += cache_program_size) {
        if (!request.source.read(request.source.context, offset, source_page))
            return CacheInstallResult::source_error;
        if (!storage.program(storage.context, payload_offset + offset, source_page) ||
            !storage.read(storage.context, payload_offset + offset, verify_page)) {
            return CacheInstallResult::storage_error;
        }
        if (source_page != verify_page) return CacheInstallResult::verification_failed;
    }

    capp::Sha256Digest installed_digest{};
    if (!hash_installed_payload(storage, payload_offset, request.source.size,
                                installed_digest)) {
        return CacheInstallResult::storage_error;
    }
    if (installed_digest != source_digest)
        return CacheInstallResult::verification_failed;

    FlashStoreEntry committed{};
    committed.kind = FlashStoreEntryKind::transient;
    committed.start_block = 0U;
    committed.block_count = static_cast<std::uint16_t>(blocks);
    committed.payload_size = request.source.size;
    committed.entry_offset = request.entry_offset;
    committed.abi_version = request.abi_version;
    committed.xip_address = 0x10000000U + payload_offset;
    committed.application_id = request.application_id;
    committed.package_digest = request.package_digest;
    committed.payload_digest = source_digest;
    state.table.entries[0] = committed;
    if (!commit_flash_store(storage, state)) return CacheInstallResult::storage_error;

    return CacheInstallResult::installed;
}

CacheInstallResult install_cache(const CacheStorage storage,
                                 const CacheInstallRequest& request) {
    const auto installed = install_cache_payload(storage, request);
    if (installed != CacheInstallResult::installed) return installed;
    // The large installation frame has returned. Do not inline the verifier:
    // that would reserve its table across the preceding installation again.
    CacheRecord verified{};
    return read_valid_cache(storage, verified, true) &&
                   verified.application_id == request.application_id &&
                   verified.package_digest == request.package_digest
               ? CacheInstallResult::installed
               : CacheInstallResult::verification_failed;
}

CacheRecoveryResult recover_cache(const CacheStorage storage) {
    if (!storage_usable(storage)) return CacheRecoveryResult::storage_error;
    FlashStoreState state = load_flash_store(storage);
    if (state.result == FlashStoreLoadResult::storage_error)
        return CacheRecoveryResult::storage_error;
    if (state.result == FlashStoreLoadResult::empty ||
        state.table.entries[0].kind == FlashStoreEntryKind::empty) {
        return CacheRecoveryResult::empty;
    }
    const auto& entry = state.table.entries[0];
    capp::Sha256Digest digest{};
    if (!hash_installed_payload(storage, flash_store_block_offset(0U), entry.payload_size, digest))
        return CacheRecoveryResult::storage_error;
    if (digest == entry.payload_digest) return CacheRecoveryResult::valid;
    state.table.entries[0] = {};
    return commit_flash_store(storage, state)
               ? CacheRecoveryResult::corrupt_record_erased
               : CacheRecoveryResult::storage_error;
}

CacheWearEstimate estimate_cache_install(const std::uint32_t payload_size) {
    if (payload_size == 0U ||
        payload_size > flash_store_extent_capacity(
                           0U, flash_store_block_count_for(4U * 1024U * 1024U))) {
        return {};
    }
    const std::uint32_t payload_sectors =
        (payload_size + cache_erase_size - 1U) / cache_erase_size;
    const std::uint32_t payload_pages =
        (payload_size + cache_program_size - 1U) / cache_program_size;
    return {1U, payload_sectors, 32U + payload_pages, 32U + payload_pages};
}

}  // namespace calc::app
