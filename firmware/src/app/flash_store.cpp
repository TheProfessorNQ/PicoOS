#include "app/flash_store.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::app {
namespace {

constexpr std::array<std::uint8_t, 4> table_magic{'P', 'A', 'S', '4'};
constexpr std::array<std::uint8_t, 4> commit_magic{'P', 'A', 'C', '4'};
constexpr std::size_t header_size = 64U;
constexpr std::size_t entry_size = 112U;
constexpr std::size_t footer_offset = flash_store_snapshot_size - 16U;
constexpr std::size_t tags_offset = header_size + entry_size * flash_store_max_entries;
static_assert(tags_offset + sizeof(capp::PinLaunchTag) * flash_store_max_entries <= footer_offset);
constexpr std::size_t crc_offset = flash_store_snapshot_size - 4U;

// Flash-store operations are foreground-owned. Keep their large scratch storage
// off the 16 KiB shell stack and reject overlapping access to that workspace.
struct Workspace {
    std::array<std::uint8_t, flash_store_snapshot_size> bytes{};
    FlashStoreTable candidate{};
    std::atomic_flag busy = ATOMIC_FLAG_INIT;
};

Workspace workspace;

class WorkspaceLease {
public:
    WorkspaceLease() : acquired_(!workspace.busy.test_and_set(std::memory_order_acquire)) {}
    ~WorkspaceLease() { if (acquired_) workspace.busy.clear(std::memory_order_release); }
    bool acquired() const { return acquired_; }
private:
    bool acquired_;
};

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

void write_u16(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
}

void write_u32(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    bytes[offset + 2U] = static_cast<std::uint8_t>(value >> 16U);
    bytes[offset + 3U] = static_cast<std::uint8_t>(value >> 24U);
}

std::uint32_t crc32(const std::span<const std::uint8_t> bytes) {
    std::uint32_t crc = 0xffffffffU;
    for (const std::uint8_t byte : bytes) {
        crc ^= byte;
        for (std::uint32_t bit = 0U; bit < 8U; ++bit) {
            const std::uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1U) ^ (0xedb88320U & mask);
        }
    }
    return ~crc;
}

bool storage_usable(const CacheStorage& storage) {
    return storage.size >= cache_flash_limit && storage.erase != nullptr &&
           storage.program != nullptr && storage.read != nullptr;
}

bool erased(const std::span<const std::uint8_t> bytes) {
    return std::all_of(bytes.begin(), bytes.end(), [](const std::uint8_t byte) {
        return byte == 0xffU;
    });
}

bool nonzero_id(const std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE>& id) {
    return std::any_of(id.begin(), id.end(), [](const std::uint8_t byte) {
        return byte != 0U;
    });
}

bool entry_empty(const FlashStoreEntry& entry) {
    return entry.kind == FlashStoreEntryKind::empty;
}

bool encode_table(const FlashStoreTable& table, const std::uint32_t flash_size,
                  const std::span<std::uint8_t> bytes) {
    if (bytes.size() != flash_store_snapshot_size || table.generation == 0U ||
        table.block_count != flash_store_block_count_for(flash_size)) {
        return false;
    }
    std::fill(bytes.begin(), bytes.end(), std::uint8_t{0U});
    std::copy(table_magic.begin(), table_magic.end(), bytes.begin());
    write_u16(bytes, 4U, 0U);
    write_u16(bytes, 6U, 0U);
    write_u32(bytes, 8U, flash_store_snapshot_size);
    write_u32(bytes, 12U, table.generation);
    write_u16(bytes, 16U, table.block_count);
    std::uint16_t occupied{};
    for (const auto& entry : table.entries) {
        if (!entry_empty(entry)) ++occupied;
    }
    write_u16(bytes, 18U, occupied);
    write_u32(bytes, 20U, flash_store_block0_size);
    write_u32(bytes, 24U, flash_store_block_size);
    write_u32(bytes, 28U, flash_size);

    for (std::size_t index = 0U; index < table.entries.size(); ++index) {
        const auto& entry = table.entries[index];
        const std::size_t offset = header_size + index * entry_size;
        write_u16(bytes, offset, static_cast<std::uint16_t>(entry.kind));
        if (entry_empty(entry)) continue;
        write_u16(bytes, offset + 2U, entry.start_block);
        write_u16(bytes, offset + 4U, entry.block_count);
        write_u32(bytes, offset + 8U, entry.payload_size);
        write_u32(bytes, offset + 12U, entry.entry_offset);
        write_u32(bytes, offset + 16U, entry.abi_version);
        write_u32(bytes, offset + 20U, entry.xip_address);
        std::copy(entry.application_id.begin(), entry.application_id.end(),
                  bytes.begin() + static_cast<std::ptrdiff_t>(offset + 24U));
        std::copy(entry.package_digest.begin(), entry.package_digest.end(),
                  bytes.begin() + static_cast<std::ptrdiff_t>(offset + 40U));
        std::copy(entry.payload_digest.begin(), entry.payload_digest.end(),
                  bytes.begin() + static_cast<std::ptrdiff_t>(offset + 72U));
        std::copy(entry.launch_tag.begin(),entry.launch_tag.end(),
                  bytes.begin() + tags_offset + index * entry.launch_tag.size());
    }
    std::copy(commit_magic.begin(), commit_magic.end(),
              bytes.begin() + static_cast<std::ptrdiff_t>(footer_offset));
    write_u32(bytes, crc_offset, crc32(bytes.first(crc_offset)));
    return true;
}

bool decode_table(const std::span<const std::uint8_t> bytes,
                  const std::uint32_t flash_size, FlashStoreTable& decoded) {
    const std::uint32_t expected_blocks = flash_store_block_count_for(flash_size);
    if (bytes.size() != flash_store_snapshot_size ||
        !std::equal(table_magic.begin(), table_magic.end(), bytes.begin()) ||
        !std::equal(commit_magic.begin(), commit_magic.end(),
                    bytes.begin() + static_cast<std::ptrdiff_t>(footer_offset)) ||
        read_u16(bytes, 4U) != 0U || read_u16(bytes, 6U) != 0U ||
        read_u32(bytes, 8U) != flash_store_snapshot_size ||
        read_u32(bytes, 12U) == 0U || read_u16(bytes, 16U) != expected_blocks ||
        read_u32(bytes, 20U) != flash_store_block0_size ||
        read_u32(bytes, 24U) != flash_store_block_size ||
        read_u32(bytes, 28U) != flash_size ||
        read_u32(bytes, crc_offset) != crc32(bytes.first(crc_offset)) ||
        !std::all_of(bytes.begin() + 32, bytes.begin() + header_size,
                     [](const std::uint8_t byte) { return byte == 0U; }) ||
        !std::all_of(bytes.begin() + footer_offset + 4U, bytes.begin() + crc_offset,
                     [](const std::uint8_t byte) { return byte == 0U; })) {
        return false;
    }

    // Both callers decode into the guarded scratch candidate. Publish only
    // after success; a second full table here would consume the loader stack.
    decoded.entries.fill({});
    decoded.generation = read_u32(bytes, 12U);
    decoded.block_count = static_cast<std::uint16_t>(expected_blocks);
    std::uint16_t occupied{};
    for (std::size_t index = 0U; index < decoded.entries.size(); ++index) {
        const std::size_t offset = header_size + index * entry_size;
        const auto kind = static_cast<FlashStoreEntryKind>(read_u16(bytes, offset));
        if (kind == FlashStoreEntryKind::empty) {
            if (!std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
                             bytes.begin() + static_cast<std::ptrdiff_t>(offset + entry_size),
                             [](const std::uint8_t byte) { return byte == 0U; })) {
                return false;
            }
            continue;
        }
        if ((kind != FlashStoreEntryKind::transient &&
             kind != FlashStoreEntryKind::pinned &&
             kind != FlashStoreEntryKind::rebuild_pending) ||
            read_u16(bytes, offset + 6U) != 0U ||
            !std::all_of(bytes.begin() + static_cast<std::ptrdiff_t>(offset + 104U),
                         bytes.begin() + static_cast<std::ptrdiff_t>(offset + entry_size),
                         [](const std::uint8_t byte) { return byte == 0U; })) {
            return false;
        }
        FlashStoreEntry entry{};
        entry.kind = kind;
        std::copy_n(bytes.begin() + tags_offset + index * entry.launch_tag.size(),
                    entry.launch_tag.size(),entry.launch_tag.begin());
        entry.start_block = read_u16(bytes, offset + 2U);
        entry.block_count = read_u16(bytes, offset + 4U);
        entry.payload_size = read_u32(bytes, offset + 8U);
        entry.entry_offset = read_u32(bytes, offset + 12U);
        entry.abi_version = read_u32(bytes, offset + 16U);
        entry.xip_address = read_u32(bytes, offset + 20U);
        std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(offset + 24U),
                    entry.application_id.size(), entry.application_id.begin());
        std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(offset + 40U),
                    entry.package_digest.size(), entry.package_digest.begin());
        std::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(offset + 72U),
                    entry.payload_digest.size(), entry.payload_digest.begin());
        if (entry.block_count == 0U ||
            static_cast<std::uint32_t>(entry.start_block) + entry.block_count >
                expected_blocks ||
            entry.payload_size == 0U ||
            entry.payload_size % cache_program_size != 0U ||
            entry.payload_size > flash_store_extent_capacity(entry.start_block,
                                                              entry.block_count) ||
            entry.entry_offset >= entry.payload_size || (entry.entry_offset & 1U) != 0U ||
            entry.abi_version == 0U || !nonzero_id(entry.application_id) ||
            entry.xip_address != 0x10000000U +
                                     flash_store_block_offset(entry.start_block) ||
            (kind == FlashStoreEntryKind::transient &&
             (index != 0U || entry.start_block != 0U)) ||
            (kind == FlashStoreEntryKind::pinned &&
             (index == 0U || entry.start_block == 0U)) ||
            (kind == FlashStoreEntryKind::rebuild_pending &&
             (index == 0U || entry.start_block == 0U))) {
            return false;
        }
        const std::uint32_t entry_end =
            static_cast<std::uint32_t>(entry.start_block) + entry.block_count;
        for (std::size_t prior = 0U; prior < index; ++prior) {
            const auto& prior_entry = decoded.entries[prior];
            if (entry_empty(prior_entry) ||
                entry.kind == FlashStoreEntryKind::rebuild_pending ||
                prior_entry.kind == FlashStoreEntryKind::rebuild_pending) {
                continue;
            }
            const std::uint32_t prior_end =
                static_cast<std::uint32_t>(prior_entry.start_block) +
                prior_entry.block_count;
            if (entry.start_block < prior_end && prior_entry.start_block < entry_end)
                return false;
        }
        decoded.entries[index] = entry;
        ++occupied;
    }
    if (occupied != read_u16(bytes, 18U)) return false;
    return true;
}

}  // namespace

FlashStoreState load_flash_store(const CacheStorage storage) {
    FlashStoreState state{};
    const WorkspaceLease lease;
    state.table.block_count = static_cast<std::uint16_t>(
        flash_store_block_count_for(storage.size));
    if (!lease.acquired() || !storage_usable(storage) || state.table.block_count == 0U) {
        state.result = FlashStoreLoadResult::storage_error;
        return state;
    }
    auto& bytes = workspace.bytes;
    bool found = false;
    for (std::uint32_t sector = 0U; sector < flash_store_snapshot_count; ++sector) {
        if (!storage.read(storage.context,
                          flash_store_metadata_offset + sector * flash_store_snapshot_size,
                          bytes)) {
            state.result = FlashStoreLoadResult::storage_error;
            return state;
        }
        if (erased(bytes)) continue;
        auto& candidate = workspace.candidate;
        if (!decode_table(bytes, storage.size, candidate)) continue;
        // At most sixteen consecutive snapshots coexist. Serial-number
        // comparison keeps the newest one selected when UINT32_MAX wraps to 1.
        const std::uint32_t age = candidate.generation - state.table.generation;
        if (!found || (age != 0U && age < 0x80000000U)) {
            found = true;
            state.table = candidate;
            state.active_snapshot = sector;
        }
    }
    state.result = found ? FlashStoreLoadResult::valid : FlashStoreLoadResult::empty;
    return state;
}

bool commit_flash_store(const CacheStorage storage, FlashStoreState& state) {
    const WorkspaceLease lease;
    if (!lease.acquired() || !storage_usable(storage) || state.result == FlashStoreLoadResult::storage_error ||
        state.table.block_count != flash_store_block_count_for(storage.size)) {
        return false;
    }
    auto& candidate = workspace.candidate;
    candidate = state.table;
    candidate.generation = state.result == FlashStoreLoadResult::valid
        ? state.table.generation + 1U : 1U;
    if (candidate.generation == 0U) candidate.generation = 1U;
    auto& bytes = workspace.bytes;
    if (!encode_table(candidate, storage.size, bytes)) return false;
    if (!decode_table(bytes, storage.size, candidate)) return false;

    const std::uint32_t target = state.result == FlashStoreLoadResult::valid
        ? (state.active_snapshot + 1U) % flash_store_snapshot_count : 0U;
    std::array<std::uint8_t, cache_program_size> page{};
    const std::uint32_t target_offset =
        flash_store_metadata_offset + target * flash_store_snapshot_size;
    bool target_erased = true;
    for (std::uint32_t offset = 0U; offset < flash_store_snapshot_size;
         offset += cache_program_size) {
        if (!storage.read(storage.context, target_offset + offset, page)) return false;
        target_erased = target_erased && erased(page);
    }
    if (!target_erased &&
        !storage.erase(storage.context, target_offset, flash_store_snapshot_size)) {
        return false;
    }
    for (std::uint32_t offset = 0U; offset < flash_store_snapshot_size;
         offset += cache_program_size) {
        if (!storage.program(storage.context, target_offset + offset,
                             std::span<const std::uint8_t>(bytes).subspan(
                                 offset, cache_program_size))) {
            return false;
        }
    }
    for (std::uint32_t offset = 0U; offset < flash_store_snapshot_size;
         offset += cache_program_size) {
        if (!storage.read(storage.context, target_offset + offset, page) ||
            !std::equal(page.begin(), page.end(), bytes.begin() + offset)) return false;
    }
    state.table = candidate;
    state.result = FlashStoreLoadResult::valid;
    state.active_snapshot = target;
    return true;
}

const FlashStoreEntry* flash_store_entry_covering(const FlashStoreTable& table,
                                                   const std::uint32_t block) {
    for (const auto& entry : table.entries) {
        if ((entry.kind == FlashStoreEntryKind::transient ||
             entry.kind == FlashStoreEntryKind::pinned) &&
            block >= entry.start_block &&
            block < static_cast<std::uint32_t>(entry.start_block) +
                        entry.block_count) {
            return &entry;
        }
    }
    return nullptr;
}

FlashStoreEntry* flash_store_entry_covering(FlashStoreTable& table,
                                            const std::uint32_t block) {
    for (auto& entry : table.entries) {
        if ((entry.kind == FlashStoreEntryKind::transient ||
             entry.kind == FlashStoreEntryKind::pinned) &&
            block >= entry.start_block &&
            block < static_cast<std::uint32_t>(entry.start_block) +
                        entry.block_count) {
            return &entry;
        }
    }
    return nullptr;
}

bool flash_store_range_free(const FlashStoreTable& table,
                            const std::uint32_t start_block,
                            const std::uint32_t block_count,
                            const std::uint32_t ignored_start) {
    if (block_count == 0U || start_block >= table.block_count ||
        block_count > table.block_count - start_block) {
        return false;
    }
    for (std::uint32_t block = start_block; block < start_block + block_count; ++block) {
        const FlashStoreEntry* entry = flash_store_entry_covering(table, block);
        if (entry != nullptr && entry->start_block != ignored_start) return false;
    }
    return true;
}

}  // namespace calc::app
