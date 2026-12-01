#include "app/pinned_store.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::app {
namespace {

bool storage_usable(const CacheStorage& storage) {
    return storage.size >= cache_flash_limit && storage.erase != nullptr &&
           storage.program != nullptr && storage.read != nullptr;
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

bool hash_payload(const CacheStorage& storage, const FlashStoreEntry& entry,
                  capp::Sha256Digest& digest) {
    capp::Sha256 hash;
    std::array<std::uint8_t, cache_program_size> page{};
    const std::uint32_t base = flash_store_block_offset(entry.start_block);
    for (std::uint32_t offset = 0U; offset < entry.payload_size;
         offset += cache_program_size) {
        if (!storage.read(storage.context, base + offset, page)) return false;
        hash.update(page);
    }
    digest = hash.finish();
    return true;
}

bool ranges_overlap(const std::uint32_t first_start, const std::uint32_t first_count,
                    const std::uint32_t second_start,
                    const std::uint32_t second_count) {
    return first_start < second_start + second_count &&
           second_start < first_start + first_count;
}

FlashStoreEntry& slot_entry(FlashStoreTable& table, const std::uint32_t slot) {
    return table.entries[slot + 1U];
}

const FlashStoreEntry& slot_entry(const FlashStoreTable& table,
                                  const std::uint32_t slot) {
    return table.entries[slot + 1U];
}

PinnedRecord pinned_record(const FlashStoreEntry& entry, const std::uint32_t slot) {
    return {slot, entry.block_count, entry.payload_size, entry.entry_offset,
            entry.abi_version, entry.xip_address, entry.application_id,
            entry.package_digest, entry.payload_digest, entry.launch_tag};
}

bool records_match(const FlashStoreEntry& record, const PinnedInstallRequest& request,
                   const PinnedInstallPlan& plan,
                   const capp::Sha256Digest& digest) {
    return record.kind == FlashStoreEntryKind::pinned &&
           record.start_block == plan.start_block &&
           record.block_count == plan.block_count &&
           record.payload_size == request.relocated_source.size &&
           record.entry_offset == request.entry_offset &&
           record.abi_version == request.abi_version &&
           record.xip_address == plan.xip_address &&
           record.application_id == request.application_id &&
           record.package_digest == request.package_digest &&
           record.payload_digest == digest;
}

bool range_available_for_slot(const FlashStoreTable& table,
                              const std::uint32_t logical_slot,
                              const std::uint32_t start_block,
                              const std::uint32_t block_count) {
    if (start_block == 0U || block_count == 0U ||
        start_block >= table.block_count ||
        block_count > table.block_count - start_block) {
        return false;
    }
    for (std::size_t index = 1U; index < table.entries.size(); ++index) {
        if (index == logical_slot + 1U) continue;
        const auto& entry = table.entries[index];
        if (entry.kind != FlashStoreEntryKind::pinned) continue;
        if (ranges_overlap(start_block, block_count, entry.start_block,
                           entry.block_count)) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::uint32_t available_pinned_slot_count(const CacheStorage storage) {
    return storage_usable(storage)
        ? flash_store_persistent_slot_count_for(storage.size) : 0U;
}

bool read_pinned_slot(const CacheStorage storage, const std::uint32_t slot,
                      PinnedRecord& record, const bool verify_payload) {
    const std::uint32_t count = available_pinned_slot_count(storage);
    if (slot >= count) return false;
    const FlashStoreState state = load_flash_store(storage);
    if (state.result != FlashStoreLoadResult::valid) return false;
    const FlashStoreEntry& entry = slot_entry(state.table, slot);
    if (entry.kind != FlashStoreEntryKind::pinned) return false;
    if (verify_payload) {
        capp::Sha256Digest digest{};
        if (!hash_payload(storage, entry, digest) || digest != entry.payload_digest)
            return false;
    }
    record = pinned_record(entry, slot);
    return true;
}

PinnedSlotInspection inspect_pinned_slot(const CacheStorage storage,
                                         const std::uint32_t slot,
                                         const bool verify_payload) {
    const std::uint32_t count = available_pinned_slot_count(storage);
    if (slot >= count) return {};
    const FlashStoreState state = load_flash_store(storage);
    if (state.result == FlashStoreLoadResult::storage_error) return {};
    if (state.result == FlashStoreLoadResult::empty)
        return {PinnedSlotState::empty, {}};
    const FlashStoreEntry& entry = slot_entry(state.table, slot);
    if (entry.kind == FlashStoreEntryKind::empty)
        return {PinnedSlotState::empty, {}};
    if (entry.kind == FlashStoreEntryKind::rebuild_pending)
        return {PinnedSlotState::rebuild_pending, pinned_record(entry, slot)};
    if (entry.kind != FlashStoreEntryKind::pinned)
        return {PinnedSlotState::invalid, {}};
    const PinnedRecord record = pinned_record(entry, slot);
    if (verify_payload) {
        capp::Sha256Digest digest{};
        if (!hash_payload(storage, entry, digest) || digest != entry.payload_digest)
            return {PinnedSlotState::invalid, record};
    }
    return {PinnedSlotState::valid, record};
}

bool find_matching_pin(
    const CacheStorage storage,
    const std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE>& application_id,
    const capp::Sha256Digest& package_digest, const std::uint32_t abi_version,
    const std::uint32_t entry_offset, PinnedRecord& record, const bool verify_payload) {
    if (!nonzero_id(application_id) || abi_version == 0U) return false;
    const FlashStoreState state = load_flash_store(storage);
    if (state.result != FlashStoreLoadResult::valid) return false;
    for (std::size_t index = 1U; index < state.table.entries.size(); ++index) {
        const auto& entry = state.table.entries[index];
        if (entry.kind != FlashStoreEntryKind::pinned ||
            entry.application_id != application_id ||
            entry.package_digest != package_digest || entry.abi_version != abi_version ||
            entry.entry_offset != entry_offset) {
            continue;
        }
        if (verify_payload) {
            capp::Sha256Digest digest{};
            if (!hash_payload(storage, entry, digest) || digest != entry.payload_digest)
                continue;
        }
        record = pinned_record(entry, static_cast<std::uint32_t>(index - 1U));
        return true;
    }
    return false;
}

bool LaunchPin::lookup(void* context, const capp::PackageSource source,
                       const capp::ValidatedPackage& package, capp::Sha256Digest& executable) {
    auto& pin=*static_cast<LaunchPin*>(context);
    const auto state=load_flash_store(pin.storage);
    if (state.result!=FlashStoreLoadResult::valid) return false;
    capp::PinLaunchTag tag{};
    bool computed=false;
    for (std::size_t i=1; i<state.table.entries.size(); ++i) {
        const auto& entry=state.table.entries[i];
        if (entry.kind!=FlashStoreEntryKind::pinned || entry.application_id!=package.application_id ||
            entry.entry_offset!=package.entry_offset || entry.abi_version!=pin.abi) continue;
        pin.candidate=true;
        if (entry.launch_tag==capp::PinLaunchTag{}) continue;
        if (!computed && !capp::compute_pin_launch_tag(source,package,tag)) return false;
        computed=true;
        if (entry.launch_tag!=tag) continue;
        capp::Sha256Digest installed{};
        if (!hash_payload(pin.storage,entry,installed) || installed!=entry.payload_digest) continue;
        pin.record=pinned_record(entry,static_cast<std::uint32_t>(i-1));
        executable=entry.package_digest;
        pin.matched=true;
        return true;
    }
    return false;
}

bool pinned_source_matches(const CacheSource source,const PinnedRecord& pin) {
    capp::Sha256Digest digest{};
    return source.read && source.size==pin.payload_size && hash_source(source,digest) && digest==pin.payload_digest;
}

bool refresh_pin_tag(const CacheStorage storage,const PinnedRecord& pin,const capp::PinLaunchTag& tag) {
    auto state=load_flash_store(storage);
    if (state.result!=FlashStoreLoadResult::valid || pin.slot>=pinned_slot_count) return false;
    auto& entry=slot_entry(state.table,pin.slot);
    if (entry.kind!=FlashStoreEntryKind::pinned || entry.xip_address!=pin.xip_address ||
        entry.application_id!=pin.application_id || entry.package_digest!=pin.package_digest ||
        entry.payload_digest!=pin.payload_digest) return false;
    entry.launch_tag=tag;
    return commit_flash_store(storage,state);
}

PinnedInstallPlan plan_pinned_install(const CacheStorage storage,
                                      const std::uint32_t slot,
                                      const std::uint32_t payload_size) {
    PinnedInstallPlan plan{};
    plan.slot = slot;
    if (!storage_usable(storage) || slot >= available_pinned_slot_count(storage) ||
        payload_size == 0U || payload_size % cache_program_size != 0U) {
        return plan;
    }
    const FlashStoreState state = load_flash_store(storage);
    if (state.result == FlashStoreLoadResult::storage_error) {
        plan.result = PinnedStoreResult::storage_error;
        return plan;
    }
    const std::uint32_t blocks = flash_store_blocks_required(1U, payload_size);
    if (blocks == 0U || blocks >= state.table.block_count) {
        plan.result = PinnedStoreResult::no_space;
        return plan;
    }

    const FlashStoreEntry& existing = slot_entry(state.table, slot);
    if (existing.kind == FlashStoreEntryKind::pinned &&
        range_available_for_slot(state.table, slot, existing.start_block, blocks)) {
        plan.result = PinnedStoreResult::installed;
        plan.start_block = existing.start_block;
        plan.block_count = blocks;
        plan.xip_address = pinned_xip_address_for_block(existing.start_block);
        return plan;
    }

    for (std::uint32_t start = 1U; start + blocks <= state.table.block_count; ++start) {
        if (!range_available_for_slot(state.table, slot, start, blocks)) continue;
        plan.result = PinnedStoreResult::installed;
        plan.start_block = start;
        plan.block_count = blocks;
        plan.xip_address = pinned_xip_address_for_block(start);
        return plan;
    }
    plan.result = PinnedStoreResult::no_space;
    return plan;
}

PinnedStoreResult install_pinned(const CacheStorage storage,
                                 const PinnedInstallRequest& request) {
    if (request.relocated_source.read == nullptr ||
        !nonzero_id(request.application_id) || request.abi_version == 0U ||
        request.entry_offset >= request.relocated_source.size ||
        (request.entry_offset & 1U) != 0U) {
        return PinnedStoreResult::invalid_argument;
    }
    const PinnedInstallPlan plan = plan_pinned_install(
        storage, request.slot, request.relocated_source.size);
    if (plan.result != PinnedStoreResult::installed) return plan.result;
    if (request.xip_address != plan.xip_address)
        return PinnedStoreResult::invalid_argument;

    capp::Sha256Digest source_digest{};
    if (!hash_source(request.relocated_source, source_digest))
        return PinnedStoreResult::source_error;
    FlashStoreState state = load_flash_store(storage);
    if (state.result == FlashStoreLoadResult::storage_error)
        return PinnedStoreResult::storage_error;
    FlashStoreEntry& exact = slot_entry(state.table, request.slot);
    if (records_match(exact, request, plan, source_digest)) {
        capp::Sha256Digest installed{};
        if (hash_payload(storage, exact, installed) && installed == source_digest) {
            if (exact.launch_tag!=request.launch_tag) {
                exact.launch_tag=request.launch_tag;
                if (!commit_flash_store(storage,state)) return PinnedStoreResult::storage_error;
            }
            return PinnedStoreResult::reused;
        }
    }

    bool table_changed = false;
    FlashStoreEntry& transient = state.table.entries[0];
    if (transient.kind == FlashStoreEntryKind::transient &&
        ranges_overlap(plan.start_block, plan.block_count, transient.start_block,
                       transient.block_count)) {
        transient = {};
        table_changed = true;
    }
    if (exact.kind != FlashStoreEntryKind::empty &&
        exact.kind != FlashStoreEntryKind::rebuild_pending) {
        exact = {};
        table_changed = true;
    }
    if (table_changed && !commit_flash_store(storage, state))
        return PinnedStoreResult::storage_error;

    const std::uint32_t payload_offset = flash_store_block_offset(plan.start_block);
    const std::uint32_t erase_size =
        (request.relocated_source.size + cache_erase_size - 1U) &
        ~(cache_erase_size - 1U);
    if (!storage.erase(storage.context, payload_offset, erase_size))
        return PinnedStoreResult::storage_error;
    std::array<std::uint8_t, cache_program_size> source_page{};
    std::array<std::uint8_t, cache_program_size> verify_page{};
    for (std::uint32_t offset = 0U; offset < request.relocated_source.size;
         offset += cache_program_size) {
        if (!request.relocated_source.read(request.relocated_source.context, offset,
                                           source_page)) {
            return PinnedStoreResult::source_error;
        }
        if (!storage.program(storage.context, payload_offset + offset, source_page) ||
            !storage.read(storage.context, payload_offset + offset, verify_page)) {
            return PinnedStoreResult::storage_error;
        }
        if (source_page != verify_page) return PinnedStoreResult::verification_failed;
    }

    FlashStoreEntry committed{};
    committed.kind = FlashStoreEntryKind::pinned;
    committed.start_block = static_cast<std::uint16_t>(plan.start_block);
    committed.block_count = static_cast<std::uint16_t>(plan.block_count);
    committed.payload_size = request.relocated_source.size;
    committed.entry_offset = request.entry_offset;
    committed.abi_version = request.abi_version;
    committed.xip_address = plan.xip_address;
    committed.application_id = request.application_id;
    committed.package_digest = request.package_digest;
    committed.payload_digest = source_digest;
    committed.launch_tag = request.launch_tag;
    slot_entry(state.table, request.slot) = committed;
    if (!commit_flash_store(storage, state)) return PinnedStoreResult::storage_error;

    PinnedRecord verified{};
    return read_pinned_slot(storage, request.slot, verified, true) &&
                   verified.application_id == request.application_id &&
                   verified.package_digest == request.package_digest
               ? PinnedStoreResult::installed
               : PinnedStoreResult::verification_failed;
}

PinnedStoreResult remove_pin(const CacheStorage storage, const std::uint32_t slot) {
    if (slot >= available_pinned_slot_count(storage))
        return PinnedStoreResult::invalid_argument;
    FlashStoreState state = load_flash_store(storage);
    if (state.result == FlashStoreLoadResult::storage_error)
        return PinnedStoreResult::storage_error;
    if (state.result == FlashStoreLoadResult::empty) return PinnedStoreResult::empty;
    FlashStoreEntry& entry = slot_entry(state.table, slot);
    if (entry.kind != FlashStoreEntryKind::pinned &&
        entry.kind != FlashStoreEntryKind::rebuild_pending) {
        return PinnedStoreResult::empty;
    }
    entry = {};
    return commit_flash_store(storage, state) ? PinnedStoreResult::removed
                                               : PinnedStoreResult::storage_error;
}

PinnedStoreResult begin_pinned_rebuild(const CacheStorage storage) {
    FlashStoreState state = load_flash_store(storage);
    if (state.result == FlashStoreLoadResult::storage_error)
        return PinnedStoreResult::storage_error;
    if (state.result == FlashStoreLoadResult::empty) return PinnedStoreResult::empty;
    const bool occupied = std::any_of(
        state.table.entries.begin(), state.table.entries.end(),
        [](const FlashStoreEntry& entry) {
            return entry.kind == FlashStoreEntryKind::transient ||
                   entry.kind == FlashStoreEntryKind::pinned ||
                   entry.kind == FlashStoreEntryKind::rebuild_pending;
        });
    if (!occupied) return PinnedStoreResult::empty;
    state.table.entries[0] = {};
    for (std::size_t index = 1U; index < state.table.entries.size(); ++index) {
        auto& entry = state.table.entries[index];
        if (entry.kind == FlashStoreEntryKind::pinned)
            entry.kind = FlashStoreEntryKind::rebuild_pending;
    }
    return commit_flash_store(storage, state) ? PinnedStoreResult::removed
                                               : PinnedStoreResult::storage_error;
}

}  // namespace calc::app
