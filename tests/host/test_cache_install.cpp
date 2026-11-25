#include "app/cache.hpp"
#include "app/flash_store.hpp"

#include <calc/api.h>
#include <calc/sha256.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>
#include <vector>

namespace {

class FlashEmulator final {
public:
    FlashEmulator() : bytes_(calc::app::cache_flash_limit, 0xffU) {}

    calc::app::CacheStorage interface() {
        return {this, static_cast<std::uint32_t>(bytes_.size()), erase_callback,
                program_callback, read_callback};
    }

    void fail_mutation(const std::size_t index, const bool tear_program = false) {
        mutation_count_ = 0;
        failed_mutation_ = index;
        tear_program_ = tear_program;
    }

    void allow_mutations() {
        mutation_count_ = 0;
        failed_mutation_ = no_failure;
        tear_program_ = false;
    }

    std::size_t mutation_count() const { return mutation_count_; }
    std::size_t record_sector_erase_count() const { return record_sector_erase_count_; }

    void corrupt(const std::uint32_t offset) { bytes_[offset] ^= 0x01U; }
    void fail_payload_reads(bool fail) { fail_payload_reads_ = fail; }

private:
    static constexpr std::size_t no_failure = std::numeric_limits<std::size_t>::max();

    static bool erase_callback(void* context, const std::uint32_t offset,
                               const std::uint32_t size) {
        return static_cast<FlashEmulator*>(context)->erase(offset, size);
    }

    static bool program_callback(void* context, const std::uint32_t offset,
                                 const std::span<const std::uint8_t> bytes) {
        return static_cast<FlashEmulator*>(context)->program(offset, bytes);
    }

    static bool read_callback(void* context, const std::uint32_t offset,
                              const std::span<std::uint8_t> bytes) {
        return static_cast<FlashEmulator*>(context)->read(offset, bytes);
    }

    bool erase(const std::uint32_t offset, const std::uint32_t size) {
        const std::size_t operation = mutation_count_++;
        if (operation == failed_mutation_) {
            return false;
        }
        if (offset % calc::app::cache_erase_size != 0U ||
            size % calc::app::cache_erase_size != 0U || offset > bytes_.size() ||
            size > bytes_.size() - offset) {
            return false;
        }
        if (offset >= calc::app::flash_store_metadata_offset &&
            offset < calc::app::flash_store_metadata_offset +
                         calc::app::flash_store_metadata_size)
            ++record_sector_erase_count_;
        std::fill(bytes_.begin() + offset, bytes_.begin() + offset + size,
                  std::uint8_t{0xffU});
        return true;
    }

    bool program(const std::uint32_t offset, const std::span<const std::uint8_t> bytes) {
        const std::size_t operation = mutation_count_++;
        if (offset % calc::app::cache_program_size != 0U ||
            bytes.size() != calc::app::cache_program_size || offset > bytes_.size() ||
            bytes.size() > bytes_.size() - offset) {
            return false;
        }
        std::size_t count = bytes.size();
        const bool fail = operation == failed_mutation_;
        if (fail && !tear_program_) {
            return false;
        }
        if (fail) {
            count /= 2U;
        }
        for (std::size_t index = 0; index < count; ++index) {
            if ((bytes_[offset + index] & bytes[index]) != bytes[index]) {
                return false;
            }
            bytes_[offset + index] &= bytes[index];
        }
        return !fail;
    }

    bool read(const std::uint32_t offset, const std::span<std::uint8_t> bytes) const {
        if (fail_payload_reads_ && offset >= calc::app::cache_xip_flash_offset) return false;
        if (offset > bytes_.size() || bytes.size() > bytes_.size() - offset) {
            return false;
        }
        std::copy_n(bytes_.begin() + offset, bytes.size(), bytes.begin());
        return true;
    }

    std::vector<std::uint8_t> bytes_;
    std::size_t mutation_count_{};
    std::size_t record_sector_erase_count_{};
    std::size_t failed_mutation_{no_failure};
    bool tear_program_{};
    bool fail_payload_reads_{};
};

bool read_vector(void* context, const std::uint32_t offset,
                 const std::span<std::uint8_t> destination) {
    const auto& bytes = *static_cast<const std::vector<std::uint8_t>*>(context);
    if (offset > bytes.size() || destination.size() > bytes.size() - offset) {
        return false;
    }
    std::copy_n(bytes.begin() + offset, destination.size(), destination.begin());
    return true;
}

calc::app::CacheInstallRequest make_request(std::vector<std::uint8_t>& payload,
                                             const std::uint8_t identity_seed) {
    calc::app::CacheInstallRequest request{};
    for (std::size_t index = 0; index < request.application_id.size(); ++index) {
        request.application_id[index] = static_cast<std::uint8_t>(identity_seed + index);
    }
    std::array<std::uint8_t, 4> package_marker{identity_seed, 2U, 3U, 4U};
    request.package_digest = calc::capp::sha256(package_marker);
    request.entry_offset = 0U;
    request.abi_version = CALC_ABI_VERSION;
    request.source = {&payload, static_cast<std::uint32_t>(payload.size()), read_vector};
    return request;
}

bool expect(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
    }
    return condition;
}

}  // namespace

int main() {
    bool passed = true;
    std::vector<std::uint8_t> app_a(512U);
    std::vector<std::uint8_t> app_b(512U);
    for (std::size_t index = 0; index < app_a.size(); ++index) {
        app_a[index] = static_cast<std::uint8_t>(index);
        app_b[index] = static_cast<std::uint8_t>(255U - (index & 0xffU));
    }
    auto request_a = make_request(app_a, 0x10U);
    auto request_b = make_request(app_b, 0x40U);
    const auto wear = calc::app::estimate_cache_install(512U);
    passed &= expect(wear.erase_operations == 1U && wear.erased_sectors == 1U &&
                         wear.program_operations == 34U && wear.programmed_pages == 34U,
                     "wear estimate accounts for two table snapshots and payload pages");
    passed &= expect(calc::app::estimate_cache_install(0U).erase_operations == 0U,
                     "invalid payload has no wear estimate");

    FlashEmulator flash;
    passed &= expect(calc::app::install_cache(flash.interface(), request_a) ==
                         calc::app::CacheInstallResult::installed,
                     "first cache install should commit");
    calc::app::CacheRecord record{};
    passed &= expect(calc::app::read_valid_cache(flash.interface(), record, true),
                     "committed cache and payload hash should validate");
    passed &= expect(record.application_id == request_a.application_id,
                     "cache record should identify the installed application");
    passed &= expect(calc::app::recover_cache(flash.interface()) ==
                         calc::app::CacheRecoveryResult::valid,
                     "boot recovery accepts a fully verified cache");

    flash.allow_mutations();
    passed &= expect(calc::app::install_cache(flash.interface(), request_a) ==
                         calc::app::CacheInstallResult::reused,
                     "identical package should reuse the cache");
    passed &= expect(flash.mutation_count() == 0U,
                     "cache reuse should not erase or program flash");

    flash.fail_payload_reads(true);
    passed &= expect(calc::app::recover_cache(flash.interface()) ==
                         calc::app::CacheRecoveryResult::storage_error &&
                         calc::app::install_cache(flash.interface(), request_a) ==
                         calc::app::CacheInstallResult::storage_error &&
                         flash.mutation_count() == 0U,
                     "an unreadable payload fails without rewriting the allocation journal");
    flash.fail_payload_reads(false);
    passed &= expect(calc::app::read_valid_cache(flash.interface(), record, true),
                     "a cache remains valid when flash reads resume");

    flash.corrupt(calc::app::cache_xip_flash_offset + 17U);
    passed &= expect(!calc::app::read_valid_cache(flash.interface(), record, true),
                     "payload corruption should invalidate the cache");
    flash.allow_mutations();
    passed &= expect(calc::app::recover_cache(flash.interface()) ==
                         calc::app::CacheRecoveryResult::corrupt_record_erased,
                     "boot recovery erases a corrupt validity record");
    flash.allow_mutations();
    passed &= expect(calc::app::recover_cache(flash.interface()) ==
                         calc::app::CacheRecoveryResult::empty,
                     "erased corrupt cache is no longer considered runnable");
    flash.allow_mutations();
    passed &= expect(calc::app::install_cache(flash.interface(), request_a) ==
                         calc::app::CacheInstallResult::installed,
                     "corrupt payload should be rebuilt");

    FlashEmulator operation_probe;
    passed &= expect(calc::app::install_cache(operation_probe.interface(), request_a) ==
                         calc::app::CacheInstallResult::installed,
                     "operation-count setup should install");
    operation_probe.allow_mutations();
    passed &= expect(calc::app::install_cache(operation_probe.interface(), request_b) ==
                         calc::app::CacheInstallResult::installed,
                     "operation-count replacement should install");
    const std::size_t replacement_mutations = operation_probe.mutation_count();
    for (std::size_t failed_operation = 0; failed_operation < replacement_mutations;
         ++failed_operation) {
        FlashEmulator interrupted;
        passed &= expect(calc::app::install_cache(interrupted.interface(), request_a) ==
                             calc::app::CacheInstallResult::installed,
                         "test setup cache should install");
        interrupted.fail_mutation(failed_operation, failed_operation == 4U);
        passed &= expect(calc::app::install_cache(interrupted.interface(), request_b) ==
                             calc::app::CacheInstallResult::storage_error,
                         "interrupted replacement should report storage failure");
        const bool valid_after_failure =
            calc::app::read_valid_cache(interrupted.interface(), record, true);
        passed &= expect(!valid_after_failure ||
                             record.application_id == request_a.application_id,
                         "interruption may retain only the old complete cache");
        interrupted.allow_mutations();
        const auto recovered = calc::app::recover_cache(interrupted.interface());
        passed &= expect(recovered == (valid_after_failure ? calc::app::CacheRecoveryResult::valid
                                                          : calc::app::CacheRecoveryResult::empty),
                         "reboot recovers the old complete cache or leaves it empty");
        passed &= expect(calc::app::install_cache(interrupted.interface(), request_b) ==
                             calc::app::CacheInstallResult::installed &&
                             calc::app::read_valid_cache(interrupted.interface(), record, true) &&
                             record.application_id == request_b.application_id,
                         "the next installation succeeds after reboot");
    }

    FlashEmulator completed;
    passed &= expect(calc::app::install_cache(completed.interface(), request_a) ==
                         calc::app::CacheInstallResult::installed,
                     "final-boundary setup should install");
    completed.fail_mutation(replacement_mutations);
    passed &= expect(calc::app::install_cache(completed.interface(), request_b) ==
                         calc::app::CacheInstallResult::installed,
                     "replacement should commit after every required mutation succeeds");
    passed &= expect(calc::app::read_valid_cache(completed.interface(), record, true) &&
                         record.application_id == request_b.application_id,
                     "completed replacement should validate as the new app");

    FlashEmulator journaled;
    passed &= expect(calc::app::install_cache(journaled.interface(), request_a) ==
                         calc::app::CacheInstallResult::installed,
                     "journal wear test should install its first app");
    for (std::size_t replacement = 0; replacement < 7U; ++replacement) {
        auto& request = (replacement & 1U) == 0U ? request_b : request_a;
        passed &= expect(calc::app::install_cache(journaled.interface(), request) ==
                             calc::app::CacheInstallResult::installed,
                         "record journal should accept an append-only replacement");
    }
    passed &= expect(journaled.record_sector_erase_count() == 0U,
                     "seven replacements should not erase the record sector");
    passed &= expect(calc::app::install_cache(journaled.interface(), request_a) ==
                         calc::app::CacheInstallResult::installed &&
                         journaled.record_sector_erase_count() == 1U,
                     "journal should erase only when its record pages are exhausted");

    if (!passed) {
        return 1;
    }
    std::cout << "Cache install and interruption tests passed.\n";
    return 0;
}
