#include "app/cache.hpp"
#include "app/pinned_store.hpp"
#include "app/flash_store.hpp"

#include <calc/api.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>
#include <vector>

namespace {

class FlashEmulator {
public:
    enum class Failure { before, partial, after };
    explicit FlashEmulator(const std::uint32_t size) : bytes_(size, 0xffU) {}

    calc::app::CacheStorage storage() {
        return {this, static_cast<std::uint32_t>(bytes_.size()), erase, program, read};
    }
    void fail_mutation(const std::size_t index, const Failure mode = Failure::before) {
        mutation_count_ = 0U;
        failed_mutation_ = index;
        failure_mode_ = mode;
    }
    void allow_mutations() {
        mutation_count_ = 0U;
        failed_mutation_ = no_failure;
    }
    [[nodiscard]] std::size_t mutation_count() const { return mutation_count_; }
    [[nodiscard]] std::uint32_t record_erases() const { return record_erases_; }
    void probe_reentrant_read() { probe_reentrant_ = true; }
    [[nodiscard]] bool reentrant_rejected() const { return reentrant_rejected_; }

private:
    static constexpr std::size_t no_failure =
        std::numeric_limits<std::size_t>::max();

    static bool erase(void* context, const std::uint32_t offset,
                      const std::uint32_t size) {
        auto& self = *static_cast<FlashEmulator*>(context);
        const std::size_t operation = self.mutation_count_++;
        const bool failing = operation == self.failed_mutation_;
        if (failing && self.failure_mode_ == Failure::before) return false;
        if (offset > self.bytes_.size() || size > self.bytes_.size() - offset ||
            size == 0U || offset % calc::app::cache_erase_size != 0U ||
            size % calc::app::cache_erase_size != 0U) {
            return false;
        }
        if (offset >= calc::app::flash_store_metadata_offset &&
            offset < calc::app::flash_store_metadata_offset +
                         calc::app::flash_store_metadata_size) {
            ++self.record_erases_;
        }
        const auto changed = failing && self.failure_mode_ == Failure::partial
                                 ? size / 2U : size;
        std::fill(self.bytes_.begin() + offset, self.bytes_.begin() + offset + changed,
                  std::uint8_t{0xffU});
        return !failing;
    }

    static bool program(void* context, const std::uint32_t offset,
                        const std::span<const std::uint8_t> bytes) {
        auto& self = *static_cast<FlashEmulator*>(context);
        const std::size_t operation = self.mutation_count_++;
        const bool failing = operation == self.failed_mutation_;
        if (failing && self.failure_mode_ == Failure::before) return false;
        if (offset > self.bytes_.size() || bytes.size() > self.bytes_.size() - offset ||
            bytes.empty() || offset % calc::app::cache_program_size != 0U ||
            bytes.size() % calc::app::cache_program_size != 0U) {
            return false;
        }
        const auto changed = failing && self.failure_mode_ == Failure::partial
                                 ? bytes.size() / 2U : bytes.size();
        for (std::size_t index = 0U; index < changed; ++index) {
            if ((self.bytes_[offset + index] & bytes[index]) != bytes[index]) return false;
            self.bytes_[offset + index] &= bytes[index];
        }
        return !failing;
    }

    static bool read(void* context, const std::uint32_t offset,
                     const std::span<std::uint8_t> bytes) {
        auto& self = *static_cast<FlashEmulator*>(context);
        if (self.probe_reentrant_) {
            self.probe_reentrant_ = false;
            self.reentrant_rejected_ =
                calc::app::load_flash_store(self.storage()).result ==
                calc::app::FlashStoreLoadResult::storage_error;
        }
        if (offset > self.bytes_.size() || bytes.size() > self.bytes_.size() - offset)
            return false;
        std::copy_n(self.bytes_.begin() + offset, bytes.size(), bytes.begin());
        return true;
    }

    std::vector<std::uint8_t> bytes_;
    std::size_t mutation_count_{};
    std::size_t failed_mutation_{no_failure};
    Failure failure_mode_{Failure::before};
    std::uint32_t record_erases_{};
    bool probe_reentrant_{};
    bool reentrant_rejected_{};
};

struct Source {
    std::vector<std::uint8_t> bytes;

    calc::app::CacheSource source() {
        return {this, static_cast<std::uint32_t>(bytes.size()), read};
    }

    static bool read(void* context, const std::uint32_t offset,
                     const std::span<std::uint8_t> destination) {
        auto& self = *static_cast<Source*>(context);
        if (offset > self.bytes.size() || destination.size() > self.bytes.size() - offset)
            return false;
        std::copy_n(self.bytes.begin() + offset, destination.size(), destination.begin());
        return true;
    }
};

bool expect(const bool condition, const char* message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool plan_request(const calc::app::CacheStorage storage,
                  calc::app::PinnedInstallRequest& request) {
    const auto plan = calc::app::plan_pinned_install(
        storage, request.slot, request.relocated_source.size);
    if (plan.result != calc::app::PinnedStoreResult::installed) return false;
    request.xip_address = plan.xip_address;
    return true;
}

}  // namespace

int main() {
    bool passed = true;
    FlashEmulator wrap_flash(4U * 1024U * 1024U);
    auto wrap_state = calc::app::load_flash_store(wrap_flash.storage());
    wrap_state.result = calc::app::FlashStoreLoadResult::valid;
    wrap_state.table.generation = std::numeric_limits<std::uint32_t>::max() - 1U;
    wrap_state.active_snapshot = calc::app::flash_store_snapshot_count - 1U;
    passed &= expect(calc::app::commit_flash_store(wrap_flash.storage(), wrap_state) &&
                         wrap_state.table.generation == std::numeric_limits<std::uint32_t>::max() &&
                         calc::app::commit_flash_store(wrap_flash.storage(), wrap_state) &&
                         wrap_state.table.generation == 1U &&
                         calc::app::load_flash_store(wrap_flash.storage()).table.generation == 1U,
                     "journal recovery selects the newest snapshot across generation wrap");
    wrap_flash.probe_reentrant_read();
    passed &= expect(calc::app::load_flash_store(wrap_flash.storage()).table.generation == 1U &&
                         wrap_flash.reentrant_rejected(),
                     "overlapping workspace access fails without changing the outer recovery");
    FlashEmulator flash(16U * 1024U * 1024U);
    Source source{{}};
    source.bytes.resize(512U);
    for (std::size_t index = 0U; index < source.bytes.size(); ++index)
        source.bytes[index] = static_cast<std::uint8_t>(index * 17U + 3U);

    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> id{};
    id[0] = 0x42U;
    calc::capp::Sha256Digest package_digest{};
    package_digest[0] = 0xa5U;
    calc::app::PinnedInstallRequest request{
        0U, 0U, id, package_digest, 2U, CALC_ABI_VERSION, source.source()};

    passed &= expect(plan_request(flash.storage(), request),
                     "first pin should receive a dynamic extent");
    passed &= expect(calc::app::install_pinned(flash.storage(), request) ==
                         calc::app::PinnedStoreResult::installed,
                     "first pin should install");
    calc::app::PinnedRecord record{};
    passed &= expect(calc::app::read_pinned_slot(flash.storage(), 0U, record, true),
                     "installed pin should validate");
    passed &= expect(record.xip_address == request.xip_address &&
                         record.application_id == id,
                     "pin record should preserve slot and identity");
    passed &= expect(calc::app::inspect_pinned_slot(flash.storage(), 0U).state ==
                         calc::app::PinnedSlotState::valid,
                     "installed slot should inspect as valid without payload hashing");
    passed &= expect(calc::app::find_matching_pin(flash.storage(), id, package_digest,
                                                  CALC_ABI_VERSION, 2U, record),
                     "matching package should find its pin");
    passed &= expect(calc::app::install_pinned(flash.storage(), request) ==
                         calc::app::PinnedStoreResult::reused,
                     "identical pin should not rewrite flash");

    source.bytes[0] ^= 0x55U;
    package_digest[1] = 0x3cU;
    request.package_digest = package_digest;
    passed &= expect(calc::app::install_pinned(flash.storage(), request) ==
                         calc::app::PinnedStoreResult::installed,
                     "changed package should safely replace its slot");
    passed &= expect(flash.record_erases() == 0U,
                     "journaled replacement should not erase metadata sector");
    passed &= expect(calc::app::remove_pin(flash.storage(), 0U) ==
                         calc::app::PinnedStoreResult::removed,
                     "manual unpin should append an invalidation");
    passed &= expect(!calc::app::read_pinned_slot(flash.storage(), 0U, record, false),
                     "invalidated slot should not be launchable");
    passed &= expect(calc::app::inspect_pinned_slot(flash.storage(), 0U).state ==
                         calc::app::PinnedSlotState::empty,
                     "invalidated slot should inspect as empty");

    for (std::uint32_t slot = 0U; slot < calc::app::pinned_slot_count; ++slot) {
        request.slot = slot;
        request.application_id[1] = static_cast<std::uint8_t>(slot + 1U);
        request.package_digest[2] = static_cast<std::uint8_t>(slot + 9U);
        passed &= expect(plan_request(flash.storage(), request),
                         "each logical pin should receive a dynamic extent");
        passed &= expect(calc::app::install_pinned(flash.storage(), request) ==
                             calc::app::PinnedStoreResult::installed,
                         "each Plus persistent slot should install independently");
        passed &= expect(calc::app::read_pinned_slot(flash.storage(), slot, record, true),
                         "each Plus persistent slot should validate independently");
    }

    FlashEmulator standard_flash(4U * 1024U * 1024U);
    passed &= expect(calc::app::available_pinned_slot_count(standard_flash.storage()) == 29U,
                     "standard board should expose twenty-nine logical pin entries");
    passed &= expect(calc::app::inspect_pinned_slot(standard_flash.storage(), 0U).state ==
                         calc::app::PinnedSlotState::empty,
                     "standard-board persistent position should begin empty");

    Source spanning_source{{}};
    spanning_source.bytes.resize(calc::app::flash_store_block_size + 256U);
    for (std::size_t index = 0U; index < spanning_source.bytes.size(); ++index)
        spanning_source.bytes[index] = static_cast<std::uint8_t>(index * 29U + 7U);
    calc::app::PinnedInstallRequest spanning_request{
        0U, 0U, id, package_digest, 2U, CALC_ABI_VERSION,
        spanning_source.source()};
    passed &= expect(plan_request(standard_flash.storage(), spanning_request),
                     "multi-unit pin should receive a dynamic extent");
    passed &= expect(calc::app::install_pinned(standard_flash.storage(),
                                               spanning_request) ==
                         calc::app::PinnedStoreResult::installed,
                     "a pin larger than 64 KiB should consume adjacent units");
    const auto spanning_head =
        calc::app::inspect_pinned_slot(standard_flash.storage(), 0U, true);
    passed &= expect(spanning_head.state == calc::app::PinnedSlotState::valid &&
                         spanning_head.record.block_count == 2U,
                     "a multi-unit pin should remain one logical app entry");

    Source small_source{{}};
    small_source.bytes.resize(512U, 0x5aU);
    calc::app::PinnedInstallRequest conflicting_request{
        1U, 0U, id, package_digest, 2U, CALC_ABI_VERSION,
        small_source.source()};
    passed &= expect(plan_request(standard_flash.storage(), conflicting_request),
                     "second logical pin should be placed after the spanning extent");
    passed &= expect(calc::app::install_pinned(standard_flash.storage(),
                                               conflicting_request) ==
                         calc::app::PinnedStoreResult::installed,
                     "dynamic placement should skip occupied units");
    passed &= expect(calc::app::remove_pin(standard_flash.storage(), 1U) ==
                         calc::app::PinnedStoreResult::removed &&
                         calc::app::inspect_pinned_slot(standard_flash.storage(), 0U).state ==
                             calc::app::PinnedSlotState::valid &&
                         calc::app::inspect_pinned_slot(standard_flash.storage(), 1U).state ==
                             calc::app::PinnedSlotState::empty,
                     "removing one logical pin should preserve neighboring extents");

    conflicting_request.slot = 28U;
    passed &= expect(plan_request(standard_flash.storage(), conflicting_request),
                     "last logical pin entry should receive free flash");
    passed &= expect(calc::app::install_pinned(standard_flash.storage(),
                                               conflicting_request) ==
                         calc::app::PinnedStoreResult::installed &&
                         calc::app::read_pinned_slot(standard_flash.storage(), 28U,
                                                     record, true),
                     "the twenty-ninth logical pin entry should work on standard");
    conflicting_request.slot = 29U;
    passed &= expect(calc::app::install_pinned(standard_flash.storage(),
                                               conflicting_request) ==
                         calc::app::PinnedStoreResult::invalid_argument,
                     "a logical pin entry beyond twenty-nine should be rejected");

    FlashEmulator shared_flash(4U * 1024U * 1024U);
    Source transient_source{{}};
    transient_source.bytes.resize(calc::app::flash_store_block0_size + 256U, 0x96U);
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> transient_id{};
    transient_id[0] = 0x91U;
    calc::capp::Sha256Digest transient_package{};
    transient_package[0] = 0x73U;
    calc::app::CacheInstallRequest transient_request{
        transient_id, transient_package, 2U, CALC_ABI_VERSION,
        transient_source.source()};
    passed &= expect(calc::app::install_cache(shared_flash.storage(), transient_request) ==
                         calc::app::CacheInstallResult::installed,
                     "a large transient app should borrow the first 64 KiB unit");

    calc::app::PinnedInstallRequest shared_pin{
        0U, 0U, id, package_digest, 2U, CALC_ABI_VERSION, small_source.source()};
    passed &= expect(plan_request(shared_flash.storage(), shared_pin),
                     "a pin may plan over replaceable transient space");
    passed &= expect(calc::app::install_pinned(shared_flash.storage(), shared_pin) ==
                         calc::app::PinnedStoreResult::installed,
                     "pinning over borrowed transient space should invalidate the cache");
    calc::app::CacheRecord cache_record{};
    passed &= expect(!calc::app::read_valid_cache(shared_flash.storage(), cache_record,
                                                  false),
                     "a pin must never leave an overlapping transient record valid");
    passed &= expect(calc::app::install_cache(shared_flash.storage(), transient_request) ==
                         calc::app::CacheInstallResult::no_space,
                     "a large transient app should refuse to overwrite a persistent pin");

    FlashEmulator rebuild_flash(4U * 1024U * 1024U);
    calc::app::PinnedInstallRequest rebuild_pin{
        7U, 0U, id, package_digest, 2U, CALC_ABI_VERSION, small_source.source()};
    passed &= expect(plan_request(rebuild_flash.storage(), rebuild_pin) &&
                         calc::app::install_pinned(rebuild_flash.storage(), rebuild_pin) ==
                             calc::app::PinnedStoreResult::installed,
                     "rebuild test should install a logical pin");
    passed &= expect(calc::app::begin_pinned_rebuild(rebuild_flash.storage()) ==
                         calc::app::PinnedStoreResult::removed &&
                         !calc::app::read_pinned_slot(rebuild_flash.storage(), 7U,
                                                     record, false) &&
                         calc::app::inspect_pinned_slot(rebuild_flash.storage(), 7U).state ==
                             calc::app::PinnedSlotState::rebuild_pending,
                     "rebuild start should retain a non-executable durable intent");
    const auto rebuilt_plan = calc::app::plan_pinned_install(
        rebuild_flash.storage(), 7U, small_source.source().size);
    passed &= expect(rebuilt_plan.result == calc::app::PinnedStoreResult::installed &&
                         rebuilt_plan.xip_address ==
                             calc::app::pinned_xip_address_for_block(1U),
                     "rebuild should restart compact placement at the first unit");
    rebuild_pin.xip_address = rebuilt_plan.xip_address;
    passed &= expect(calc::app::install_pinned(rebuild_flash.storage(), rebuild_pin) ==
                         calc::app::PinnedStoreResult::installed &&
                         calc::app::read_pinned_slot(rebuild_flash.storage(), 7U,
                                                    record, true),
                     "a pending rebuild should resume into a valid compact pin");

    FlashEmulator interrupted_rebuild(4U * 1024U * 1024U);
    rebuild_pin.xip_address = 0U;
    passed &= expect(plan_request(interrupted_rebuild.storage(), rebuild_pin) &&
                         calc::app::install_pinned(interrupted_rebuild.storage(),
                                                  rebuild_pin) ==
                             calc::app::PinnedStoreResult::installed,
                     "interrupted rebuild test should install its old pin");
    interrupted_rebuild.fail_mutation(0U);
    passed &= expect(calc::app::begin_pinned_rebuild(interrupted_rebuild.storage()) ==
                         calc::app::PinnedStoreResult::storage_error &&
                         calc::app::read_pinned_slot(interrupted_rebuild.storage(), 7U,
                                                    record, true),
                     "failed rebuild invalidation should preserve the old committed pin");

    Source old_pin_source{{}};
    Source new_pin_source{{}};
    old_pin_source.bytes.resize(512U, 0x19U);
    new_pin_source.bytes.resize(512U, 0xe3U);
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> old_pin_id{};
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> new_pin_id{};
    old_pin_id[0] = 0x31U;
    new_pin_id[0] = 0x32U;
    calc::capp::Sha256Digest old_pin_package{};
    calc::capp::Sha256Digest new_pin_package{};
    old_pin_package[0] = 0x41U;
    new_pin_package[0] = 0x42U;
    calc::app::PinnedInstallRequest old_pin_request{
        0U, 0U, old_pin_id, old_pin_package, 2U, CALC_ABI_VERSION,
        old_pin_source.source()};
    calc::app::PinnedInstallRequest new_pin_request{
        0U, 0U, new_pin_id, new_pin_package, 2U, CALC_ABI_VERSION,
        new_pin_source.source()};

    FlashEmulator pin_probe(4U * 1024U * 1024U);
    passed &= expect(plan_request(pin_probe.storage(), old_pin_request),
                     "old interruption-test pin should plan");
    new_pin_request.xip_address = old_pin_request.xip_address;
    passed &= expect(calc::app::install_pinned(pin_probe.storage(), old_pin_request) ==
                         calc::app::PinnedStoreResult::installed,
                     "pin interruption probe should install its old app");
    pin_probe.allow_mutations();
    passed &= expect(calc::app::install_pinned(pin_probe.storage(), new_pin_request) ==
                         calc::app::PinnedStoreResult::installed,
                     "pin interruption probe should replace its app");
    const std::size_t pin_replacement_mutations = pin_probe.mutation_count();
    for (std::size_t failed = 0U; failed < pin_replacement_mutations; ++failed) {
        FlashEmulator interrupted_pin(4U * 1024U * 1024U);
        passed &= expect(calc::app::install_pinned(interrupted_pin.storage(),
                                                   old_pin_request) ==
                             calc::app::PinnedStoreResult::installed,
                         "pin interruption setup should install");
        interrupted_pin.fail_mutation(failed);
        passed &= expect(calc::app::install_pinned(interrupted_pin.storage(),
                                                   new_pin_request) ==
                             calc::app::PinnedStoreResult::storage_error,
                         "interrupted pin replacement should report storage failure");
        const bool valid_after_failure = calc::app::read_pinned_slot(
            interrupted_pin.storage(), 0U, record, true);
        passed &= expect(!valid_after_failure || record.application_id == old_pin_id,
                         "interruption may retain only the old complete pin");
    }

    // Recreate the store from flash after every possible interrupted mutation.
    // Partial NOR mutations and completed writes whose acknowledgement was lost
    // are distinct from the pre-mutation failures above. No in-memory journal
    // state is carried into recovery, and every case must remain repairable.
    std::size_t recovery_cases = 0U;
    for (const bool rotated : {false, true}) {
        FlashEmulator baseline(4U * 1024U * 1024U);
        auto neighbor = old_pin_request;
        neighbor.slot = 1U;
        neighbor.application_id[3] = 0x79U;
        passed &= expect(plan_request(baseline.storage(), old_pin_request) &&
                             calc::app::install_pinned(baseline.storage(), old_pin_request) ==
                                 calc::app::PinnedStoreResult::installed &&
                             plan_request(baseline.storage(), neighbor) &&
                             calc::app::install_pinned(baseline.storage(), neighbor) ==
                                 calc::app::PinnedStoreResult::installed,
                         "recovery matrix starts with two independently valid pins");
        new_pin_request.xip_address = old_pin_request.xip_address;
        if (rotated) {
            // Fill the journal so the next mutation must erase an old snapshot.
            auto state = calc::app::load_flash_store(baseline.storage());
            for (std::uint32_t n = 0; n < calc::app::flash_store_snapshot_count; ++n)
                passed &= expect(calc::app::commit_flash_store(baseline.storage(), state),
                                 "journal rotation setup commits successfully");
        }
        for (unsigned action = 0; action < 3U; ++action) {
            const auto mutate = [&](FlashEmulator& target) {
                if (action == 0U) {
                    if (!plan_request(target.storage(), new_pin_request))
                        return calc::app::PinnedStoreResult::invalid_argument;
                    return calc::app::install_pinned(target.storage(), new_pin_request);
                }
                if (action == 1U)
                    return calc::app::remove_pin(target.storage(), 0U);
                return calc::app::begin_pinned_rebuild(target.storage());
            };
            auto complete = baseline;
            complete.allow_mutations();
            const auto completed = mutate(complete);
            passed &= expect(completed == (action == 0U
                                 ? calc::app::PinnedStoreResult::installed
                                 : calc::app::PinnedStoreResult::removed),
                             "recovery matrix reference mutation succeeds");
            const auto mutations = complete.mutation_count();
            for (const auto mode : {FlashEmulator::Failure::before,
                                    FlashEmulator::Failure::partial,
                                    FlashEmulator::Failure::after}) {
                for (std::size_t boundary = 0; boundary < mutations; ++boundary) {
                    auto interrupted = baseline;
                    interrupted.fail_mutation(boundary, mode);
                    const auto result = mutate(interrupted);
                    passed &= expect(result == calc::app::PinnedStoreResult::storage_error,
                                     "interrupted operation reports lost write acknowledgement");
                    interrupted.allow_mutations();
                    calc::app::PinnedRecord recovered{};
                    if (calc::app::read_pinned_slot(interrupted.storage(), 0U, recovered, true)) {
                        const bool old_complete = recovered.application_id == old_pin_id &&
                                                  recovered.package_digest == old_pin_package;
                        const bool new_complete = action == 0U &&
                                                  recovered.application_id == new_pin_id &&
                                                  recovered.package_digest == new_pin_package;
                        passed &= expect(old_complete || new_complete,
                                         "only a complete old or new payload can be executable");
                    } else {
                        const auto state = calc::app::inspect_pinned_slot(interrupted.storage(), 0U);
                        passed &= expect(state.state == calc::app::PinnedSlotState::empty ||
                                             state.state == calc::app::PinnedSlotState::rebuild_pending,
                                         "incomplete payload remains non-executable with valid metadata");
                    }
                    const auto adjacent = calc::app::inspect_pinned_slot(interrupted.storage(), 1U, true);
                    passed &= expect((adjacent.state == calc::app::PinnedSlotState::valid ||
                                         (action == 2U && adjacent.state ==
                                             calc::app::PinnedSlotState::rebuild_pending)) &&
                                         adjacent.record.application_id == neighbor.application_id,
                                     "neighbor identity survives interruption or durable rebuild intent");
                    if (action == 2U) {
                        // A completed rebuild-intent commit intentionally disables
                        // every pin; reconstruct both from their authoritative source.
                        passed &= expect(plan_request(interrupted.storage(), neighbor),
                                         "neighbor rebuild can be planned after interruption");
                        const auto repaired = calc::app::install_pinned(interrupted.storage(), neighbor);
                        passed &= expect(repaired == calc::app::PinnedStoreResult::installed ||
                                             repaired == calc::app::PinnedStoreResult::reused,
                                         "neighbor can resume from retained rebuild intent");
                    }
                    passed &= expect(plan_request(interrupted.storage(), new_pin_request),
                                     "interrupted target remains installable");
                    const auto repaired = calc::app::install_pinned(interrupted.storage(), new_pin_request);
                    passed &= expect((repaired == calc::app::PinnedStoreResult::installed ||
                                          repaired == calc::app::PinnedStoreResult::reused) &&
                                         calc::app::read_pinned_slot(interrupted.storage(), 0U, recovered, true) &&
                                         recovered.application_id == new_pin_id &&
                                         calc::app::read_pinned_slot(interrupted.storage(), 1U, recovered, true) &&
                                         recovered.application_id == neighbor.application_id,
                                     "retry restores target and retains a hash-valid neighbor");
                    ++recovery_cases;
                }
            }
        }
    }

    if (!passed) return 1;
    std::cout << "pinned store tests passed; " << recovery_cases
              << " torn/completed-write recovery cases\n";
    return 0;
}
