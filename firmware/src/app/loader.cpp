#include "app/loader.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>

namespace calc::app {
namespace {

#if defined(_MSC_VER)
#define PICOOS_LOADER_NOINLINE __declspec(noinline)
#else
#define PICOOS_LOADER_NOINLINE [[gnu::noinline]]
#endif

constexpr std::size_t compaction_max_entries = 512U;
constexpr std::size_t compaction_max_depth = 8U;

struct CompactSource {
    bool required{};
    bool found{};
    PinnedRecord record{};
    std::array<char, 273> path{};
};

struct CompactWorkspace {
    std::array<CompactSource, pinned_slot_count> sources{};
    // Directory traversal is bounded, but nine recursive stack frames each
    // containing a FAT directory, filename and package reader exceed 16 KiB
    // once package validation is called. Retain only small recursion frames.
    std::array<DIR, compaction_max_depth + 1U> directories{};
    std::array<std::array<char, 273>, compaction_max_depth + 1U> paths{};
    FILINFO entry{};
    std::size_t visited{};
    bool ambiguous{};
};

CompactWorkspace compact_workspace;

PICOOS_LOADER_NOINLINE std::uint32_t committed_block_count(const CacheStorage storage) {
    const FlashStoreState state = load_flash_store(storage);
    return state.result == FlashStoreLoadResult::valid ? state.table.block_count : 0U;
}

bool has_capp_extension(const char* name) {
    if (name == nullptr) return false;
    const std::size_t length = std::strlen(name);
    if (length < 5U) return false;
    constexpr char extension[] = ".capp";
    for (std::size_t index = 0U; index < 5U; ++index) {
        const auto character = static_cast<unsigned char>(name[length - 5U + index]);
        if (static_cast<char>(std::tolower(character)) != extension[index]) return false;
    }
    return true;
}

bool package_matches_pin(const capp::ValidatedPackage& package,
                         const PinnedRecord& record,
                         const std::uint32_t shell_abi_version,
                         const std::uint32_t xip_size) {
    return package.format_minor >= 2U && package.relocation_count != 0U &&
           package.application_id == record.application_id &&
           package.executable_digest == record.package_digest &&
           package.entry_offset == record.entry_offset &&
           record.abi_version == shell_abi_version &&
           xip_size == record.payload_size;
}

PICOOS_LOADER_NOINLINE void inspect_compaction_package(const char* path,
                                                 const std::uint32_t shell_abi_version,
                                                 const WorkProgress progress) {
    PackageFile file;
    const PackageOpenResult opened = file.open(path, shell_abi_version, progress);
    if (opened.status != PackageOpenStatus::ready) return;
    const auto& package = file.package();
    const CacheSource xip = file.xip_source();
    for (auto& source : compact_workspace.sources) {
        if (!source.required ||
            package.application_id != source.record.application_id) continue;
        if (!package_matches_pin(package, source.record, shell_abi_version,
                                 xip.size) || source.found) {
            compact_workspace.ambiguous = true;
            continue;
        }
        source.found = true;
        static_cast<void>(std::snprintf(source.path.data(), source.path.size(), "%s", path));
    }
}

bool scan_compaction_sources(const char* directory_path, const std::size_t depth,
                             const std::uint32_t shell_abi_version, const WorkProgress progress) {
    if (directory_path == nullptr || depth > compaction_max_depth) return false;
    auto& directory = compact_workspace.directories[depth];
    if (f_opendir(&directory, directory_path) != FR_OK) return false;
    auto& entry = compact_workspace.entry;
    bool valid = true;
    while (valid) {
        const FRESULT read_result = f_readdir(&directory, &entry);
        if (read_result != FR_OK) {
            valid = false;
            break;
        }
        if (entry.fname[0] == '\0') break;
        progress.report();
        if (std::strcmp(entry.fname, ".") == 0 ||
            std::strcmp(entry.fname, "..") == 0) {
            continue;
        }
        if (++compact_workspace.visited > compaction_max_entries) {
            valid = false;
            break;
        }
        auto& path = compact_workspace.paths[depth];
        const int length = std::snprintf(path.data(), path.size(), "%s/%s",
                                         directory_path, entry.fname);
        if (length < 0 || static_cast<std::size_t>(length) >= path.size()) {
            valid = false;
            break;
        }
        if ((entry.fattrib & AM_DIR) != 0U) {
            valid = depth < compaction_max_depth &&
                    scan_compaction_sources(path.data(), depth + 1U,
                                            shell_abi_version, progress);
            continue;
        }
        if (!has_capp_extension(entry.fname)) continue;

        inspect_compaction_package(path.data(), shell_abi_version, progress);
    }
    static_cast<void>(f_closedir(&directory));
    return valid;
}

}  // namespace

PrepareResult Loader::prepare(PackageFile& file, const char* path, const CacheStorage original_storage,
                              const capp::ApplicationMemory memory,
                              const std::uint32_t shell_abi_version,
                              const capp::Sha256Digest* expected_digest,
                              const capp::ApplicationPlacement* expected_placement,
                              const WorkProgress progress) {
    ProgressStorage tracked(original_storage, progress);
    const auto storage = tracked.storage();
    LaunchPin pin_lookup{storage,shell_abi_version};
    const PackageOpenResult opened = file.open(path, shell_abi_version, progress,
        capp::ValidationScope::launch,{&pin_lookup,LaunchPin::lookup});
    if (opened.status != PackageOpenStatus::ready) {
        return {PrepareStatus::package_error, opened, CacheInstallResult::invalid_argument,
                capp::ApplicationMemoryError::invalid_layout, {},
                capp::ApplicationPlacement::xip, CALC_CAPP_XIP_ADDRESS_V0, {}};
    }
    const auto& package = file.package();
    if (expected_digest != nullptr && package.package_digest != *expected_digest)
        return {PrepareStatus::fixture_mismatch, opened};
    auto& pin=pin_lookup.record;
    bool pinned=pin_lookup.matched;
    if (!pinned && pin_lookup.candidate &&
        find_matching_pin(storage,package.application_id,package.executable_digest,
                          shell_abi_version,package.entry_offset,pin,true)) {
        // Earlier pins have no launch tag. A resource-only update can also
        // match the code. Verify the relocated image before binding this package.
        const auto relocated=file.relocated_xip_source(pin.xip_address);
        pinned=pinned_source_matches(relocated,pin);
        capp::PinLaunchTag tag{};
        if (pinned && capp::compute_pin_launch_tag(file.package_source(),package,tag))
            static_cast<void>(refresh_pin_tag(storage,pin,tag));
    }
    const auto placement = pinned ? capp::ApplicationPlacement::pinned_xip
        : package.execution_model == CALC_CAPP_EXECUTION_HYBRID_V0
            ? capp::ApplicationPlacement::sram : capp::ApplicationPlacement::xip;
    if (expected_placement != nullptr && placement != *expected_placement)
        return {PrepareStatus::fixture_mismatch, opened};
    const std::uint32_t xip_address = pinned
        ? pin.xip_address : static_cast<std::uint32_t>(CALC_CAPP_XIP_ADDRESS_V0);
    CacheInstallResult installed = CacheInstallResult::not_required;
    if (placement == capp::ApplicationPlacement::xip) {
        const CacheInstallRequest request{
            package.application_id, package.executable_digest, package.entry_offset,
            shell_abi_version, file.xip_source()};
        installed = install_cache(storage, request);
    }
    if (installed != CacheInstallResult::installed && installed != CacheInstallResult::reused &&
        installed != CacheInstallResult::not_required) {
        return {PrepareStatus::install_error, opened, installed,
                capp::ApplicationMemoryError::invalid_layout, {}, placement,
                xip_address, package};
    }
    capp::ApplicationMemoryPlan plan{};
    const auto initialized = capp::initialize_application_memory(
        package, file.segment_source(), memory, plan, placement);
    if (initialized != capp::ApplicationMemoryError::none) {
        return {PrepareStatus::memory_error, opened, installed, initialized, plan,
                placement, xip_address, package};
    }
    if (placement == capp::ApplicationPlacement::pinned_xip &&
        !file.apply_data_relocations(xip_address, memory)) {
        return {PrepareStatus::memory_error, opened, installed,
                capp::ApplicationMemoryError::memory_write, plan, placement,
                xip_address, package};
    }
    const PrepareStatus status = installed == CacheInstallResult::installed ||
                                 installed == CacheInstallResult::not_required
        ? PrepareStatus::ready
        : PrepareStatus::reused;
    return {status, opened, installed, initialized, plan, placement,
            xip_address, package};
}

PinResult Loader::pin(const char* path, const std::uint32_t slot,
                      const CacheStorage original_storage,
                      const std::uint32_t shell_abi_version,
                      const WorkProgress progress) {
    ProgressStorage tracked(original_storage, progress);
    const auto storage = tracked.storage();
    PackageFile file;
    const PackageOpenResult opened = file.open(path, shell_abi_version, progress);
    if (opened.status != PackageOpenStatus::ready)
        return {PinStatus::package_error, opened, PinnedStoreResult::invalid_argument};
    const auto& package = file.package();
    if (package.format_minor < 2U || package.relocation_count == 0U ||
        slot >= pinned_slot_count) {
        return {PinStatus::unsupported_package, opened,
                PinnedStoreResult::invalid_argument};
    }
    const CacheSource unrelocated = file.xip_source();
    const PinnedInstallPlan plan = plan_pinned_install(storage, slot, unrelocated.size);
    if (plan.result != PinnedStoreResult::installed) {
        return {PinStatus::store_error, opened, plan.result};
    }
    const CacheSource source = file.relocated_xip_source(plan.xip_address);
    PinnedInstallRequest request{
        slot, plan.xip_address, package.application_id, package.executable_digest,
        package.entry_offset, shell_abi_version, source};
    if (!capp::compute_pin_launch_tag(file.package_source(),package,request.launch_tag))
        return {PinStatus::store_error,opened,PinnedStoreResult::source_error};
    const PinnedStoreResult installed = install_pinned(storage, request);
    const bool ready = installed == PinnedStoreResult::installed ||
                       installed == PinnedStoreResult::reused;
    return {ready ? PinStatus::ready : PinStatus::store_error, opened, installed};
}

CompactResult Loader::compact_pins(const char* app_root,
                                   const CacheStorage original_storage,
                                   const std::uint32_t shell_abi_version,
                                   const WorkProgress progress) {
    ProgressStorage tracked(original_storage, progress);
    const auto storage = tracked.storage();
    CompactResult result{};
    // Value-initialize the existing workspace in place. Aggregate assignment
    // creates a large temporary at -O0, defeating the off-stack workspace.
    std::destroy_at(&compact_workspace);
    std::construct_at(&compact_workspace);
    const std::uint32_t slot_count = available_pinned_slot_count(storage);
    if (slot_count == 0U) {
        result.status = CompactStatus::storage_error;
        return result;
    }
    bool rebuild_pending = false;
    for (std::uint32_t slot = 0U; slot < slot_count; ++slot) {
        const PinnedSlotInspection inspection = inspect_pinned_slot(
            storage, slot, false);
        if (inspection.state != PinnedSlotState::valid &&
            inspection.state != PinnedSlotState::rebuild_pending) {
            continue;
        }
        auto& source = compact_workspace.sources[slot];
        source.required = true;
        source.record = inspection.record;
        rebuild_pending = rebuild_pending ||
                          inspection.state == PinnedSlotState::rebuild_pending;
        ++result.total;
    }
    if (result.total == 0U) {
        result.status = CompactStatus::no_pins;
        return result;
    }
    if (!scan_compaction_sources(app_root, 0U, shell_abi_version, progress) ||
        compact_workspace.ambiguous ||
        std::any_of(compact_workspace.sources.begin(),
                    compact_workspace.sources.end(), [](const CompactSource& source) {
                        return source.required && !source.found;
                    })) {
        result.status = CompactStatus::preflight_failed;
        return result;
    }

    std::printf("defrag sources checked entries=%u pins=%u\n",
                static_cast<unsigned>(compact_workspace.visited), static_cast<unsigned>(result.total));
    const std::uint32_t block_count = committed_block_count(storage);
    if (block_count == 0U) {
        result.status = CompactStatus::storage_error;
        return result;
    }
    std::uint32_t next_block = 1U;
    bool already_compact = !rebuild_pending;
    for (const auto& source : compact_workspace.sources) {
        if (!source.required) continue;
        const std::uint32_t blocks = flash_store_blocks_required(
            1U, source.record.payload_size);
        if (blocks == 0U || next_block + blocks > block_count) {
            result.status = CompactStatus::no_space;
            return result;
        }
        already_compact = already_compact &&
            source.record.block_count == blocks &&
            source.record.xip_address == pinned_xip_address_for_block(next_block);
        next_block += blocks;
    }
    if (already_compact) {
        result.status = CompactStatus::already_compact;
        result.completed = result.total;
        return result;
    }

    if (begin_pinned_rebuild(storage) != PinnedStoreResult::removed) {
        result.status = CompactStatus::storage_error;
        return result;
    }

    for (std::uint32_t slot = 0U; slot < slot_count; ++slot) {
        const auto& source_info = compact_workspace.sources[slot];
        if (!source_info.required) continue;
        PackageFile file;
        const PackageOpenResult opened = file.open(source_info.path.data(),
                                                   shell_abi_version, progress);
        if (opened.status != PackageOpenStatus::ready) {
            result.status = CompactStatus::install_failed;
            result.failed_slot = slot;
            return result;
        }
        const CacheSource original = file.xip_source();
        const PinnedInstallPlan plan = plan_pinned_install(storage, slot, original.size);
        if (plan.result != PinnedStoreResult::installed) {
            result.status = plan.result == PinnedStoreResult::storage_error
                ? CompactStatus::storage_error : CompactStatus::install_failed;
            result.failed_slot = slot;
            return result;
        }
        const CacheSource relocated = file.relocated_xip_source(plan.xip_address);
        std::printf("defrag relocate slot=%u from=0x%08lx to=0x%08lx\n",
                    static_cast<unsigned>(slot + 1U),
                    static_cast<unsigned long>(source_info.record.xip_address),
                    static_cast<unsigned long>(plan.xip_address));
        const auto& package = file.package();
        PinnedInstallRequest request{
            slot, plan.xip_address, package.application_id,
            package.executable_digest, package.entry_offset,
            shell_abi_version, relocated};
        if (!capp::compute_pin_launch_tag(file.package_source(),package,request.launch_tag)) {
            result.status=CompactStatus::install_failed;result.failed_slot=slot;return result;
        }
        const PinnedStoreResult installed = install_pinned(storage, request);
        if (installed != PinnedStoreResult::installed &&
            installed != PinnedStoreResult::reused) {
            result.status = installed == PinnedStoreResult::storage_error
                ? CompactStatus::storage_error : CompactStatus::install_failed;
            result.failed_slot = slot;
            return result;
        }
        ++result.completed;
    }
    result.status = CompactStatus::compacted;
    return result;
}

}  // namespace calc::app

#undef PICOOS_LOADER_NOINLINE
