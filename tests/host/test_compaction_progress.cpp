#include "app/loader.hpp"
#include "fixture_writer.hpp"
#include "package_writer.hpp"
#include <calc/api.h>
#include <calc/sha256.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
struct Entry { std::string name; bool directory; };
std::map<std::string, Bytes> files;
std::map<std::string, std::vector<Entry>> directories;
std::uint64_t ticks{}, last_progress{}, longest_gap{};
unsigned reports{};
bool read_failure{};
std::uint64_t sd_bytes_read{};
std::uint32_t forbidden_start{}, forbidden_end{};
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
void completed(void*) {
    longest_gap = std::max(longest_gap, ticks - last_progress);
    last_progress = ticks;
    ++reports;
}
void reset_clock() { ticks = last_progress = longest_gap = 0U; reports = 0U; }
struct Flash {
    Bytes bytes = Bytes(4U * 1024U * 1024U, 0xffU);
    unsigned mutations{};
    std::uint32_t largest_erase{};
    unsigned erase_calls{}, fail_erase_call{};
    bool fail{};
    unsigned fail_mutation{std::numeric_limits<unsigned>::max()};
    unsigned failure_mode{}; // 0 before, 1 partially changed, 2 fully changed.
    calc::app::CacheStorage storage() {
        return {this, static_cast<std::uint32_t>(bytes.size()),
            [](void* context, std::uint32_t offset, std::uint32_t size) {
                auto& f = *static_cast<Flash*>(context); ticks += 2U;
                if (++f.erase_calls == f.fail_erase_call) return false;
                if (f.fail || offset > f.bytes.size() || size > f.bytes.size() - offset) return false;
                f.largest_erase = std::max(f.largest_erase, size);
                const bool interrupted = f.mutations++ == f.fail_mutation;
                if (interrupted && f.failure_mode == 0U) return false;
                const auto changed = interrupted && f.failure_mode == 1U ? size / 2U : size;
                std::fill_n(f.bytes.begin() + offset, changed, std::uint8_t{0xffU});
                return !interrupted;
            },
            [](void* context, std::uint32_t offset, std::span<const std::uint8_t> bytes) {
                auto& f = *static_cast<Flash*>(context); ticks += 2U;
                if (f.fail || offset > f.bytes.size() || bytes.size() > f.bytes.size() - offset) return false;
                const bool interrupted = f.mutations++ == f.fail_mutation;
                if (interrupted && f.failure_mode == 0U) return false;
                const auto changed = interrupted && f.failure_mode == 1U ? bytes.size() / 2U : bytes.size();
                for (std::size_t i = 0; i < changed; ++i) {
                    if ((f.bytes[offset + i] & bytes[i]) != bytes[i]) return false;
                    f.bytes[offset + i] &= bytes[i];
                }
                return !interrupted;
            },
            [](void* context, std::uint32_t offset, std::span<std::uint8_t> bytes) {
                auto& f = *static_cast<Flash*>(context); ticks += 2U;
                if (f.fail || offset > f.bytes.size() || bytes.size() > f.bytes.size() - offset) return false;
                std::copy_n(f.bytes.begin() + offset, bytes.size(), bytes.begin()); return true;
            }};
    }
};
Bytes fixture(unsigned id) {
    std::string error;
    auto bytes = calc::capp::create_resource_fixture(error);
    require(!bytes.empty(), "build native package fixture");
    bytes[28] = static_cast<std::uint8_t>(id);
    std::uint32_t payload_start{};
    for (unsigned i = 0; i < 4U; ++i)
        payload_start |= static_cast<std::uint32_t>(bytes[120U + i]) << (8U * i);
    const auto digest = calc::capp::sha256(std::span<const std::uint8_t>(bytes).first(payload_start));
    std::copy(digest.begin(), digest.end(), bytes.end() - 32);
    return bytes;
}

Bytes large_fixture() {
    using namespace calc::capp;
    PackageSpec spec{};
    spec.application_id[0] = 99U;
    spec.display_name = "Four-unit pin";
    spec.version = "0.1.0";
    spec.author = "PicoOS";
    spec.description = "Long relocated pin regression";
    spec.abi_minimum = spec.abi_maximum = CALC_ABI_VERSION;
    spec.stack_size = 4096U;
    spec.heap_size = 1024U;
    spec.image.xip.resize(228352U, 0U); // Calculator-sized: four allocation units.
    for (std::uint32_t offset = 0; offset < spec.image.xip.size(); offset += 64U) {
        const auto address = CALC_CAPP_XIP_ADDRESS_V0 + offset;
        for (unsigned i = 0; i < 4U; ++i)
            spec.image.xip[offset + i] = static_cast<std::uint8_t>(address >> (8U * i));
        spec.image.relocations.push_back(
            {CALC_CAPP_SEGMENT_XIP_IMAGE, CALC_CAPP_RELOCATION_XIP_DELTA_32, offset});
    }
    spec.image.data.resize(8U, 0x5aU);
    spec.image.data_address = CALC_CAPP_APP_RAM_ADDRESS_V0;
    spec.image.bss_address = CALC_CAPP_APP_RAM_ADDRESS_V0 + 8U;
    spec.image.bss_size = 8U;
    std::string error;
    auto bytes = create_package(spec, error);
    require(!bytes.empty(), error.c_str());
    return bytes;
}
}
FRESULT f_open(FIL* file, const char* path, unsigned) {
    const auto found = files.find(path);
    if (found == files.end()) return FR_NO_FILE;
    *file = {&found->second, 0}; return FR_OK;
}
FRESULT f_close(FIL*) { return FR_OK; }
FSIZE_t f_size(FIL* file) { return static_cast<FSIZE_t>(static_cast<const Bytes*>(file->bytes)->size()); }
FRESULT f_lseek(FIL* file, FSIZE_t offset) { file->offset = offset; return FR_OK; }
FRESULT f_read(FIL* file, void* output, UINT count, UINT* read) {
    ticks += 50U; *read = 0;
    if (read_failure) return FR_DISK_ERR;
    if (forbidden_end && file->offset < forbidden_end && file->offset + count > forbidden_start)
        return FR_DISK_ERR;
    const auto& bytes = *static_cast<const Bytes*>(file->bytes);
    if (file->offset > bytes.size()) return FR_DISK_ERR;
    *read = static_cast<UINT>(std::min<std::size_t>(count, bytes.size() - file->offset));
    sd_bytes_read+=*read;
    std::memcpy(output, bytes.data() + file->offset, *read);
    file->offset += *read; return FR_OK;
}
FRESULT f_opendir(DIR* directory, const char* path) {
    const auto found = directories.find(path);
    if (found == directories.end()) return FR_NO_FILE;
    *directory = {&found->second, 0}; return FR_OK;
}
FRESULT f_closedir(DIR*) { return FR_OK; }
FRESULT f_readdir(DIR* directory, FILINFO* info) {
    ticks += 10U; *info = {};
    const auto& entries = *static_cast<const std::vector<Entry>*>(directory->entries);
    if (directory->offset == entries.size()) return FR_OK;
    const auto& entry = entries[directory->offset++];
    std::copy(entry.name.begin(), entry.name.end(), info->fname);
    info->fattrib = entry.directory ? AM_DIR : 0U; return FR_OK;
}

int main(int argc,char** argv) {
    calc::app::PackageFile launch_file;
    using namespace calc::app;
    const WorkProgress progress{nullptr, completed};
    {
        Flash refresh_flash;
        Loader refresh_loader;
        std::string error;
        auto base = calc::capp::create_pin_refresh_fixture(false, error);
        auto update = calc::capp::create_pin_refresh_fixture(true, error);
        require(!base.empty() && !update.empty(), "build both pin refresh versions");
        files["0:/refresh.capp"] = base;
        files["0:/neighbour.capp"] = large_fixture();
        require(refresh_loader.pin("0:/neighbour.capp", 1U, refresh_flash.storage(),
            CALC_ABI_VERSION, progress).status == PinStatus::ready, "preserve a neighbouring four-unit pin");
        const auto neighbour = inspect_pinned_slot(refresh_flash.storage(), 1U, true);
        require(refresh_loader.pin("0:/refresh.capp", 0U, refresh_flash.storage(),
            CALC_ABI_VERSION, progress).status == PinStatus::ready, "base fixture pin");
        const auto old_pin = inspect_pinned_slot(refresh_flash.storage(), 0U, true);
        require(old_pin.state == PinnedSlotState::valid && old_pin.record.block_count == 1U,
                "base fixture uses one allocation unit");
        Bytes arena(CALC_CAPP_APP_RAM_LIMIT_V0 - CALC_CAPP_APP_RAM_ADDRESS_V0);
        const calc::capp::ApplicationMemory memory{&arena,
            [](void* context, std::uint32_t address, std::span<const std::uint8_t> source) {
                auto& bytes = *static_cast<Bytes*>(context);
                if (address < CALC_CAPP_APP_RAM_ADDRESS_V0) return false;
                const auto offset = address - CALC_CAPP_APP_RAM_ADDRESS_V0;
                if (offset > bytes.size() || source.size() > bytes.size() - offset) return false;
                std::copy(source.begin(), source.end(), bytes.begin() + offset); return true;
            },
            [](void* context, std::uint32_t address, std::uint32_t size) {
                auto& bytes = *static_cast<Bytes*>(context);
                if (address < CALC_CAPP_APP_RAM_ADDRESS_V0) return false;
                const auto offset = address - CALC_CAPP_APP_RAM_ADDRESS_V0;
                if (offset > bytes.size() || size > bytes.size() - offset) return false;
                std::fill_n(bytes.begin() + offset, size, std::uint8_t{}); return true;
            }};
        {
            Flash transient;
            reset_clock();
            auto launch = refresh_loader.prepare(launch_file, "0:/neighbour.capp", transient.storage(), memory,
                CALC_ABI_VERSION, nullptr, nullptr, progress);
            require(launch.status == PrepareStatus::ready &&
                    launch.placement == calc::capp::ApplicationPlacement::xip,
                    "large unpinned app installs in the transient cache");
            require(ticks > 8000U && reports > 0U && longest_gap < 8000U &&
                    ticks - last_progress < 8000U,
                    "long transient launch reports completed work before watchdog deadline");
            require(transient.largest_erase <= 64U * 1024U,
                    "transient launch bounds each erase operation");
            const auto mutations = transient.mutations;
            reset_clock();
            launch = refresh_loader.prepare(launch_file, "0:/neighbour.capp", transient.storage(), memory,
                CALC_ABI_VERSION, nullptr, nullptr, progress);
            require(launch.status == PrepareStatus::reused && transient.mutations == mutations,
                    "repeat launch reuses verified transient bytes without flash writes");
            require(reports > 0U && longest_gap < 8000U && ticks - last_progress < 8000U,
                    "cache validation also reports completed work");
            reset_clock();
            read_failure = true;
            launch = refresh_loader.prepare(launch_file, "0:/neighbour.capp", transient.storage(), memory,
                CALC_ABI_VERSION, nullptr, nullptr, progress);
            read_failure = false;
            require(launch.status == PrepareStatus::package_error && reports == 0U &&
                    transient.mutations == mutations,
                    "failed source read does not feed progress or modify cached app");
        }
        auto prepared = refresh_loader.prepare(launch_file, "0:/refresh.capp", refresh_flash.storage(), memory, CALC_ABI_VERSION);
        require(prepared.status == PrepareStatus::ready &&
                prepared.placement == calc::capp::ApplicationPlacement::pinned_xip,
                "base runs from its verified pin");
        const auto old_package = prepared.package;
        if (argc==2) {
            std::ifstream input(argv[1],std::ios::binary);
            require(input.good(),"open supplied built package");
            const char* path="0:/measurement.capp";
            files[path].assign(std::istreambuf_iterator<char>(input),{});
            Flash measured;
            sd_bytes_read=0;
            const auto normal=refresh_loader.prepare(launch_file,path,measured.storage(),memory,CALC_ABI_VERSION);
            require(normal.status==PrepareStatus::ready,"unpin measurement launch");
            const auto unpinned_bytes=sd_bytes_read;
            require(refresh_loader.pin(path,0,measured.storage(),CALC_ABI_VERSION).status==PinStatus::ready,"pin measured package");
            sd_bytes_read=0;
            const auto pinned=refresh_loader.prepare(launch_file,path,measured.storage(),memory,CALC_ABI_VERSION);
            require(pinned.placement==calc::capp::ApplicationPlacement::pinned_xip && pinned.status==PrepareStatus::ready,
                    "pinned measurement launch");
            std::cout<<"Loader SD bytes: unpinned="<<unpinned_bytes<<" pinned="<<sd_bytes_read<<"\n";
        }
        const auto& image=*std::find_if(old_package.segments.begin(),old_package.segments.end(),
            [](const auto& s){return s.type==CALC_CAPP_SEGMENT_XIP_IMAGE;});
        forbidden_start=image.file_offset;forbidden_end=image.file_offset+image.file_size;
        const auto before_fast_launch=refresh_flash.mutations;
        prepared=refresh_loader.prepare(launch_file,"0:/refresh.capp",refresh_flash.storage(),memory,CALC_ABI_VERSION);
        require(prepared.status==PrepareStatus::ready && prepared.placement==calc::capp::ApplicationPlacement::pinned_xip &&
                refresh_flash.mutations==before_fast_launch,"matching pin launches without any read of SD code or flash write");
        forbidden_end=0;
        const auto& data=*std::find_if(old_package.segments.begin(),old_package.segments.end(),
            [](const auto& s){return s.type==CALC_CAPP_SEGMENT_DATA;});
        files["0:/refresh.capp"][data.file_offset]^=1;
        prepared=refresh_loader.prepare(launch_file,"0:/refresh.capp",refresh_flash.storage(),memory,CALC_ABI_VERSION);
        require(prepared.status==PrepareStatus::package_error,"altered SD initializer with old trailer rejected");
        files["0:/refresh.capp"]=base;
        require(refresh_pin_tag(refresh_flash.storage(),old_pin.record,{}),"simulate a pre-upgrade pin");
        prepared=refresh_loader.prepare(launch_file,"0:/refresh.capp",refresh_flash.storage(),memory,CALC_ABI_VERSION);
        require(prepared.placement==calc::capp::ApplicationPlacement::pinned_xip &&
                inspect_pinned_slot(refresh_flash.storage(),0).record.launch_tag!=calc::capp::PinLaunchTag{},
                "old pin gains its tag on first verified launch");
        {
            Flash resource_flash;
            const char* path="0:/resource.capp";
            files[path]=calc::capp::create_resource_fixture(error);
            require(refresh_loader.pin(path,0,resource_flash.storage(),CALC_ABI_VERSION).status==PinStatus::ready,
                    "install resource-bearing hybrid pin");
            auto hybrid=refresh_loader.prepare(launch_file,path,resource_flash.storage(),memory,CALC_ABI_VERSION);
            const auto verify_skipped_range=[&](std::uint32_t offset,std::uint32_t length){
                forbidden_start=offset;forbidden_end=offset+length;
                const auto run=refresh_loader.prepare(launch_file,path,resource_flash.storage(),memory,CALC_ABI_VERSION);
                forbidden_end=0;
                require(run.status==PrepareStatus::ready && run.placement==calc::capp::ApplicationPlacement::pinned_xip,
                        "pinned hybrid skips both SD code images and resource payload");
            };
            for(const auto& s:hybrid.package.segments)
                if(s.type==CALC_CAPP_SEGMENT_XIP_IMAGE || s.type==CALC_CAPP_SEGMENT_SRAM_IMAGE)
                    verify_skipped_range(s.file_offset,s.file_size);
            verify_skipped_range(hybrid.package.resource_payload_offset,hybrid.package.hash_offset-hybrid.package.resource_payload_offset);
            files[path][hybrid.package.resource_payload_offset-1]^=1;
            require(refresh_loader.prepare(launch_file,path,resource_flash.storage(),memory,CALC_ABI_VERSION).status==
                    PrepareStatus::package_error,"altered resource digest index rejected on pinned launch");
        }
        files["0:/refresh.capp"] = update;
        prepared = refresh_loader.prepare(launch_file, "0:/refresh.capp", refresh_flash.storage(), memory, CALC_ABI_VERSION);
        require(prepared.status == PrepareStatus::ready && prepared.placement == calc::capp::ApplicationPlacement::xip &&
                prepared.package.application_id == old_package.application_id &&
                prepared.package.executable_digest != old_package.executable_digest,
                "changed executable uses new transient copy, never stale same-ID pin");
        const auto retained = inspect_pinned_slot(refresh_flash.storage(), 0U, true);
        require(retained.state == PinnedSlotState::valid && retained.record.package_digest == old_pin.record.package_digest,
                "normal launch does not silently replace old pin");
        require(refresh_loader.pin("0:/refresh.capp", 0U, refresh_flash.storage(), CALC_ABI_VERSION,
            progress).store_result == PinnedStoreResult::installed, "explicit refresh installs changed bytes");
        const auto new_pin = inspect_pinned_slot(refresh_flash.storage(), 0U, true);
        require(new_pin.state == PinnedSlotState::valid && new_pin.record.block_count == 2U &&
                new_pin.record.xip_address == old_pin.record.xip_address &&
                new_pin.record.package_digest == prepared.package.executable_digest,
                "refreshed pin grows to two units at existing address with new digest");
        const auto payload = new_pin.record.xip_address - 0x10000000U;
        const auto& bytes = refresh_flash.bytes;
        const auto pointer = static_cast<std::uint32_t>(bytes[payload + 8U]) |
            (static_cast<std::uint32_t>(bytes[payload + 9U]) << 8U) |
            (static_cast<std::uint32_t>(bytes[payload + 10U]) << 16U) |
            (static_cast<std::uint32_t>(bytes[payload + 11U]) << 24U);
        require(pointer == new_pin.record.xip_address + 12U && bytes[payload + 4U] == 2U &&
                bytes[payload + 12U] == 2U, "updated executable loads matching revision through relocated pointer");
        prepared = refresh_loader.prepare(launch_file, "0:/refresh.capp", refresh_flash.storage(), memory, CALC_ABI_VERSION);
        require(prepared.status == PrepareStatus::ready && prepared.placement == calc::capp::ApplicationPlacement::pinned_xip,
                "new package now runs from refreshed pin");
        const auto mutations = refresh_flash.mutations;
        require(refresh_loader.pin("0:/refresh.capp", 0U, refresh_flash.storage(), CALC_ABI_VERSION,
            progress).store_result == PinnedStoreResult::reused && refresh_flash.mutations == mutations,
                "refreshed version reuses without writes");
        const auto still_neighbour = inspect_pinned_slot(refresh_flash.storage(), 1U, true);
        require(still_neighbour.state == PinnedSlotState::valid &&
                still_neighbour.record.payload_digest == neighbour.record.payload_digest &&
                still_neighbour.record.xip_address == neighbour.record.xip_address,
                "refresh preserves neighbouring pin and payload");
        // Exercise the exact optional hardware fixtures through the real Loader.
        // Four occupied units plus27 filler units put the last logical pin in
        // the last physical unit, with its entry and data on the final page.
        Flash edge_flash;
        Loader edge_loader;
        files["0:/filler.capp"] = calc::capp::create_flash_edge_fixture(true, error);
        files["0:/edge.capp"] = calc::capp::create_flash_edge_fixture(false, error);
        require(!files["0:/filler.capp"].empty() && !files["0:/edge.capp"].empty(),
                "build exact physical edge fixtures");
        require(edge_loader.pin("0:/neighbour.capp", 1U, edge_flash.storage(),
            CALC_ABI_VERSION, progress).status == PinStatus::ready, "four-unit edge neighbour");
        const auto neighbour_before = inspect_pinned_slot(edge_flash.storage(), 1U, true);
        reset_clock();
        require(edge_loader.pin("0:/filler.capp", 27U, edge_flash.storage(),
            CALC_ABI_VERSION, progress).status == PinStatus::ready, "27-unit filler installs");
        require(longest_gap < 8000U && ticks - last_progress < 8000U,
                "largest fixture retains completed-work progress");
        const auto filler_pin = inspect_pinned_slot(edge_flash.storage(), 27U, true);
        require(filler_pin.state == PinnedSlotState::valid && filler_pin.record.block_count == 27U &&
                filler_pin.record.xip_address == 0x10240000U, "filler occupies exactly units5 through31");
        require(edge_loader.pin("0:/edge.capp", 28U, edge_flash.storage(),
            CALC_ABI_VERSION, progress).status == PinStatus::ready, "last logical pin installs");
        const auto edge_pin = inspect_pinned_slot(edge_flash.storage(), 28U, true);
        require(edge_pin.state == PinnedSlotState::valid && edge_pin.record.xip_address == 0x103f0000U &&
                edge_pin.record.payload_size == 65536U && edge_pin.record.entry_offset == 65520U,
                "edge fills final physical unit and entry is in final16 bytes");
        auto word = [&edge_flash](const std::size_t offset) {
            std::uint32_t value{};
            for (unsigned i = 0; i < 4U; ++i)
                value |= static_cast<std::uint32_t>(edge_flash.bytes[offset + i]) << (8U * i);
            return value;
        };
        require(word(0x3ffff8U) == 0x103ffffcU && word(0x3ffffcU) == 77U,
                "final relocated pointer reaches last flash word with intact marker");
        const auto edge_prepared = edge_loader.prepare(launch_file, "0:/edge.capp", edge_flash.storage(), memory, CALC_ABI_VERSION);
        require(edge_prepared.status == PrepareStatus::ready &&
                edge_prepared.placement == calc::capp::ApplicationPlacement::pinned_xip &&
                edge_prepared.xip_address == 0x103f0000U,
                "last-unit package prepares using verified pin");
        const auto before_full_attempt = edge_flash.bytes;
        require(edge_loader.pin("0:/refresh.capp", 0U, edge_flash.storage(), CALC_ABI_VERSION,
            progress).store_result == PinnedStoreResult::no_space && edge_flash.bytes == before_full_attempt,
                "full pin area refuses another app without any mutation");
        require(edge_loader.unpin(28U, edge_flash.storage()) == PinnedStoreResult::removed &&
                edge_loader.unpin(27U, edge_flash.storage()) == PinnedStoreResult::removed,
                "optional edge fixture pins cleanly removed");
        const auto neighbour_after = inspect_pinned_slot(edge_flash.storage(), 1U, true);
        require(neighbour_after.state == PinnedSlotState::valid &&
                neighbour_after.record.payload_digest == neighbour_before.record.payload_digest &&
                neighbour_after.record.xip_address == neighbour_before.record.xip_address,
                "edge fill/no-space/cleanup preserves neighbouring pin");
    }
    {
        Flash failed_erase;
        failed_erase.fail_erase_call = 2U;
        std::fill(failed_erase.bytes.begin(), failed_erase.bytes.end(), std::uint8_t{0x55U});
        ProgressStorage tracked(failed_erase.storage(), progress);
        const auto storage = tracked.storage();
        reset_clock();
        require(!storage.erase(storage.context, 0x200000U, 4U * 65536U) &&
                reports == 1U && failed_erase.mutations == 1U && failed_erase.erase_calls == 2U,
                "partial erase reports only completed first chunk and stops on failure");
        require(failed_erase.bytes[0x200000U] == 0xffU && failed_erase.bytes[0x210000U] == 0x55U,
                "failed erase leaves later chunks untouched");
    }
    {
        Flash large_flash;
        Loader large_loader;
        files["0:/large.capp"] = large_fixture();
        reset_clock();
        const auto pinned = large_loader.pin("0:/large.capp", 0U,
            large_flash.storage(), CALC_ABI_VERSION, progress);
        require(pinned.status == PinStatus::ready && pinned.store_result == PinnedStoreResult::installed,
                "four-unit relocated package pins successfully");
        require(ticks > 8'000U && reports > 100U && longest_gap < 8'000U &&
                ticks - last_progress < 8'000U, "long pin services watchdog throughout completed work");
        require(large_flash.largest_erase <= 65536U, "erase work is bounded between progress callbacks");
        const auto installed = inspect_pinned_slot(large_flash.storage(), 0U, true);
        require(installed.state == PinnedSlotState::valid && installed.record.block_count == 4U,
                "published four-unit pin independently verifies");
        const auto mutations_before_reuse = large_flash.mutations;
        reset_clock();
        require(large_loader.pin("0:/large.capp", 0U, large_flash.storage(), CALC_ABI_VERSION,
            progress).store_result == PinnedStoreResult::reused, "long current-pin check reuses payload");
        require(large_flash.mutations == mutations_before_reuse && ticks > 8'000U &&
                longest_gap < 8'000U && ticks - last_progress < 8'000U && reports > 100U,
                "long reuse check has progress without flash writes");
        reset_clock(); read_failure = true;
        require(large_loader.pin("0:/large.capp", 1U, large_flash.storage(), CALC_ABI_VERSION,
            progress).status == PinStatus::package_error && reports == 0U &&
            large_flash.mutations == mutations_before_reuse, "failed validation neither feeds nor writes");
        read_failure = false;
    }
    directories["0:/apps"] = {{"first.capp", false}, {"second.capp", false}, {"nested", true}};
    files["0:/apps/first.capp"] = fixture(1U);
    files["0:/apps/second.capp"] = fixture(2U);
    for (unsigned i = 3; i < 35; ++i) {
        const auto name = "other" + std::to_string(i) + ".capp";
        directories["0:/apps/nested"].push_back({name, false});
        files["0:/apps/nested/" + name] = fixture(i);
    }
    Flash flash;
    Loader loader;
    require(loader.pin("0:/apps/first.capp", 0U, flash.storage(), CALC_ABI_VERSION).status == PinStatus::ready,
            "first real package pin");
    require(loader.pin("0:/apps/second.capp", 1U, flash.storage(), CALC_ABI_VERSION).status == PinStatus::ready,
            "second real package pin");
    const auto before = inspect_pinned_slot(flash.storage(), 1U, true);
    require(loader.unpin(0U, flash.storage()) == PinnedStoreResult::removed, "create actual gap");
    const auto fragmented = flash;
    reset_clock();
    const auto result = loader.compact_pins("0:/apps", flash.storage(), CALC_ABI_VERSION, progress);
    require(result.status == CompactStatus::compacted && result.completed == 1U, "real compaction succeeds");
    require(ticks > 8'000U && reports > 100U && longest_gap < 8'000U,
            "long scan and rebuild have completed-work heartbeats inside watchdog interval");
    const auto after = inspect_pinned_slot(flash.storage(), 1U, true);
    require(after.state == PinnedSlotState::valid && after.record.xip_address < before.record.xip_address,
            "same logical slot moves into the physical gap and verifies payload");
    const auto compact_mutations = flash.mutations - fragmented.mutations;
    unsigned recovery_cases{};
    for (unsigned mode = 0; mode < 3U; ++mode) {
        for (unsigned boundary = 0; boundary < compact_mutations; ++boundary) {
            auto interrupted = fragmented;
            interrupted.mutations = 0U;
            interrupted.fail_mutation = boundary;
            interrupted.failure_mode = mode;
            Loader attempt;
            const auto failed = attempt.compact_pins("0:/apps", interrupted.storage(), CALC_ABI_VERSION);
            require(failed.status != CompactStatus::compacted && failed.status != CompactStatus::already_compact,
                    "interrupted compaction does not report success");
            interrupted.fail_mutation = std::numeric_limits<unsigned>::max();
            const auto recovered = inspect_pinned_slot(interrupted.storage(), 1U, true);
            require((recovered.state == PinnedSlotState::valid ||
                        recovered.state == PinnedSlotState::rebuild_pending) &&
                        recovered.record.application_id == before.record.application_id,
                    "interrupted defrag retains verified code or a non-executable durable intent");
            require(std::equal(interrupted.bytes.begin(),
                        interrupted.bytes.begin() + flash_store_metadata_offset,
                        fragmented.bytes.begin()), "interrupted compaction never alters resident flash");
            Loader rebooted;
            const auto resumed = rebooted.compact_pins("0:/apps", interrupted.storage(), CALC_ABI_VERSION);
            require(resumed.status == CompactStatus::compacted || resumed.status == CompactStatus::already_compact,
                    "new loader resumes defrag after interrupted erase/program/commit");
            const auto verified = inspect_pinned_slot(interrupted.storage(), 1U, true);
            require(verified.state == PinnedSlotState::valid &&
                        verified.record.application_id == after.record.application_id &&
                        verified.record.xip_address == after.record.xip_address &&
                        verified.record.payload_digest == after.record.payload_digest,
                    "resumed defrag matches independently completed relocation and payload hash");
            ++recovery_cases;
        }
    }
    const auto mutations = flash.mutations;
    require(loader.compact_pins("0:/apps", flash.storage(), CALC_ABI_VERSION, progress).status ==
            CompactStatus::already_compact && flash.mutations == mutations,
            "already compact performs no writes");
    // Missing and ambiguous sources must fail before mutating flash.
    const auto second = files["0:/apps/second.capp"];
    files.erase("0:/apps/second.capp");
    require(loader.compact_pins("0:/apps", flash.storage(), CALC_ABI_VERSION, progress).status ==
            CompactStatus::preflight_failed && flash.mutations == mutations, "missing source fails closed");
    files["0:/apps/second.capp"] = second;
    directories["0:/apps/nested"].push_back({"duplicate.capp", false});
    files["0:/apps/nested/duplicate.capp"] = second;
    require(loader.compact_pins("0:/apps", flash.storage(), CALC_ABI_VERSION, progress).status ==
            CompactStatus::preflight_failed && flash.mutations == mutations, "duplicate source fails closed");
    reset_clock(); read_failure = true;
    PackageFile failed;
    require(failed.open("0:/apps/second.capp", CALC_ABI_VERSION, progress).status != PackageOpenStatus::ready &&
            reports == 0U, "failed SD read does not feed maintenance watchdog");
    read_failure = false; flash.fail = true;
    ProgressStorage tracked(flash.storage(), progress);
    std::array<std::uint8_t, 256U> bytes{};
    const auto storage = tracked.storage();
    require(!storage.read(storage.context, 0U, bytes) &&
            !storage.program(storage.context, 0U, bytes) &&
            !storage.erase(storage.context, 0U, 4096U) && reports == 0U,
            "failed flash operations do not feed watchdog");
    std::cout << "compaction progress and real relocation tests passed; " << recovery_cases
              << " interrupted defrag recovery cases\n";
}
