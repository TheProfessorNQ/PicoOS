#include "fixture_writer.hpp"
#include "../../firmware/src/hal/application_ram.hpp"

#include <calc/api.h>
#include <calc/application_memory.hpp>
#include <calc/package_validator.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

namespace {

bool read_vector(void* context, const std::uint32_t offset,
                 const std::span<std::uint8_t> destination) {
    const auto& bytes = *static_cast<const std::vector<std::uint8_t>*>(context);
    if (offset > bytes.size() || destination.size() > bytes.size() - offset) return false;
    std::copy_n(bytes.begin() + offset, destination.size(), destination.begin());
    return true;
}

struct Arena {
    std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(
        CALC_CAPP_APP_RAM_LIMIT_V0 - CALC_CAPP_APP_RAM_ADDRESS_V0,
        std::uint8_t{0xaaU});
};

bool write_arena(void* context, const std::uint32_t address,
                 const std::span<const std::uint8_t> source) {
    auto& arena = *static_cast<Arena*>(context);
    if (address < CALC_CAPP_APP_RAM_ADDRESS_V0) return false;
    const std::uint32_t offset = address - CALC_CAPP_APP_RAM_ADDRESS_V0;
    if (offset > arena.bytes.size() || source.size() > arena.bytes.size() - offset) return false;
    std::copy(source.begin(), source.end(), arena.bytes.begin() + offset);
    return true;
}

bool zero_arena(void* context, const std::uint32_t address, const std::uint32_t size) {
    auto& arena = *static_cast<Arena*>(context);
    if (address < CALC_CAPP_APP_RAM_ADDRESS_V0) return false;
    const std::uint32_t offset = address - CALC_CAPP_APP_RAM_ADDRESS_V0;
    if (offset > arena.bytes.size() || size > arena.bytes.size() - offset) return false;
    std::fill(arena.bytes.begin() + offset, arena.bytes.begin() + offset + size,
              std::uint8_t{0});
    return true;
}

bool expect(const bool condition, const std::string_view message) {
    if (!condition) std::cerr << "FAILED: " << message << '\n';
    return condition;
}

}  // namespace

int main() {
    bool passed = true;
    using Lease = calc::hal::ApplicationRamLease;
    {
        Lease app(Lease::Use::application);
        Lease scan(Lease::Use::launcher);
        passed &= expect(app && !scan, "live or suspended application excludes printer scratch");
        app.cleanup_pending(true);
    }
    {
        Lease scan(Lease::Use::launcher);
        Lease retry(Lease::Use::application);
        passed &= expect(!scan && retry, "only app cleanup can reclaim a pending arena");
        retry.cleanup_pending(false);
    }
    {
        Lease scan(Lease::Use::launcher);
        Lease duplicate(Lease::Use::launcher);
        Lease app(Lease::Use::application);
        passed &= expect(scan && !duplicate && !app, "scan excludes second scan and app loader");
    }
    {
        Lease app(Lease::Use::application);
        passed &= expect(static_cast<bool>(app), "app can start after scanner releases scratch");
    }
    auto package_bytes = calc::capp::create_loader_fixture();
    const auto validated = calc::capp::validate_package_stream(
        {&package_bytes, static_cast<std::uint32_t>(package_bytes.size()), read_vector},
        CALC_ABI_VERSION);
    passed &= expect(validated.valid(), "memory test fixture should validate");

    const auto planned = calc::capp::plan_application_memory(validated.package);
    passed &= expect(planned.valid(), "validated fixture should produce a RAM plan");
    passed &= expect((planned.plan.heap_start & 7U) == 0U &&
                         (planned.plan.stack_bottom & 7U) == 0U,
                     "heap and stack should remain 8-byte aligned");
    passed &= expect(planned.plan.stack_top == CALC_CAPP_APP_RAM_LIMIT_V0,
                     "stack should begin at the top of the app arena");

    Arena arena;
    calc::capp::ApplicationMemoryPlan initialized{};
    const auto initialization = calc::capp::initialize_application_memory(
        validated.package, {&package_bytes, read_vector},
        {&arena, write_arena, zero_arena}, initialized);
    passed &= expect(initialization == calc::capp::ApplicationMemoryError::none,
                     "application RAM initialization should succeed");
    const std::uint32_t data_offset =
        initialized.initialized_data.memory_address - CALC_CAPP_APP_RAM_ADDRESS_V0;
    passed &= expect(std::equal(
                         package_bytes.begin() + initialized.initialized_data.file_offset,
                         package_bytes.begin() + initialized.initialized_data.file_offset +
                             initialized.initialized_data.file_size,
                         arena.bytes.begin() + data_offset),
                     "initialized-data bytes should be copied exactly");
    const std::uint32_t bss_offset =
        initialized.bss.memory_address - CALC_CAPP_APP_RAM_ADDRESS_V0;
    passed &= expect(std::all_of(arena.bytes.begin() + bss_offset,
                                arena.bytes.begin() + bss_offset + initialized.bss.memory_size,
                                [](const std::uint8_t byte) { return byte == 0U; }),
                     "BSS should be zero initialized");
    passed &= expect(std::all_of(arena.bytes.begin() +
                                    (initialized.stack_bottom - CALC_CAPP_APP_RAM_ADDRESS_V0),
                                arena.bytes.end(),
                                [](const std::uint8_t byte) { return byte == 0U; }),
                     "stack region should not expose a prior app's data");

    auto impossible = validated.package;
    impossible.requested_heap_size =
        CALC_CAPP_APP_RAM_LIMIT_V0 - CALC_CAPP_APP_RAM_ADDRESS_V0;
    passed &= expect(!calc::capp::plan_application_memory(impossible).valid(),
                     "heap/stack collision should be rejected");

    if (!passed) return 1;
    std::cout << "Application memory planning tests passed.\n";
    return 0;
}
