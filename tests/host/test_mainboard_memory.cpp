#include "app/mainboard_memory.hpp"
#include "app/application_session.hpp"
#include "hal/expansion_bus.hpp"
#include <calc/foreground_exit.hpp>
#include <hardware/gpio.h>
#include <cstdlib>
#include <iostream>
namespace {
void require(bool ok, const char* message) { if (!ok) { std::cerr << message << '\n'; std::exit(1); } }
struct Package { std::array<std::uint8_t, 16> application_id{}; };
struct Files {
    bool active{};
    CalcResult begin(const std::uint8_t*) { active = true; return CALC_OK; }
    CalcResult end() { active = false; return CALC_OK; }
};
struct Services {
    calc::app::MainboardMemory& memory;
    Files& files;
    bool fail_resources{};
    CalcResult begin_package_resources(const Package&) {
        const auto result = memory.begin_foreground();
        if (result != CALC_OK) return result;
        if (fail_resources) return CALC_ERROR_IO;
        return CALC_OK;
    }
    bool restore_after_application() {
        // Also called before a new file scope to retry an earlier failed teardown.
        return memory.restore_after_application() == CALC_OK;
    }
};
}
int main() {
    using namespace calc;
    hal::initialize_expansion_safety();
    auto& bus = hal::expansion_bus();
    app::MainboardMemory memory;
    expansion::Lease handle{}, old{}; std::uint32_t granted{};
    const auto initial_gpio = expansion_stub::count;
    require(memory.acquire(1, 0, handle, granted) == CALC_ERROR_INVALID_STATE, "no access outside foreground");
    require(memory.begin_foreground() == CALC_OK && memory.acquire(1, 0, handle, granted) == CALC_ERROR_PROFILE_RESTRICTION &&
            expansion_stub::count == initial_gpio && expansion_stub::claims == 0U, "foreground does not override physical gate");
    require(memory.restore_after_application() == CALC_OK, "empty foreground restore");
    require(bus.configure(expansion::Profile::isolated_memory) == CALC_OK, "isolated test profile");
    Files files;
    Services services{memory, files};
    Package package;
    // Actual driver+protocol+bank under the real ApplicationSession template.
    for (unsigned attempt = 0; attempt < 5U; ++attempt) {
        app::ApplicationSession session(files, services);
        require(session.begin(package) == CALC_OK, "begin foreground lifecycle");
        require(memory.begin_foreground() == CALC_ERROR_INVALID_STATE, "double begin cannot revoke app memory");
        expansion_stub::allow_pio = attempt != 0U;
        expansion_stub::complete_burst = attempt != 1U;
        const auto acquired = memory.acquire(1, 1024, handle, granted);
        if (attempt < 2U) {
            require(acquired == (attempt == 0U ? CALC_ERROR_WOULD_BLOCK : CALC_ERROR_IO) && handle == 0U && granted == 0U,
                    "failed claim/probe publishes no allocation");
            require(bus.configure(expansion::Profile::isolated_memory) == CALC_OK, "partial initialization releases PIO and bus ownership");
        } else {
            require(acquired == CALC_OK && handle != old && granted == 1024U, "fresh bounded allocation");
            require(memory.release(old) == CALC_ERROR_NOT_FOUND, "stale owner cannot close current device");
            std::array<std::uint8_t, 4> data{};
            require(memory.read(handle, 0, data.data(), data.size()) == CALC_OK && data[0] == 0x0dU && data[1] == 0x5dU, "actual read path through bank and driver");
            require(memory.write(handle, 1020, data.data(), data.size()) == CALC_OK, "actual write path through bank and driver");
            require(memory.write(handle, 1021, data.data(), data.size()) == CALC_ERROR_INVALID_ARGUMENT, "grant bounds enforced above physical device");
            if (attempt == 3U) {
                expansion_stub::complete_burst = false;
                require(memory.read(handle, 0, data.data(), 4) == CALC_ERROR_IO, "transfer fault quarantines bank");
            }
            if (attempt == 4U) {
                lifecycle::ForegroundExit exit;
                require(exit.consume(CALC_INPUT_EVENT_KEY_DOWN, CALC_KEY_FUNCTION_10) &&
                        exit.yield_result() == CALC_ERROR_EXIT_REQUESTED, "resident F10 requests cooperative return");
            }
            old = handle;
        }
        const auto removed = expansion_stub::removals;
        require(session.restore() && !files.active && !expansion_stub::enabled, "return/failure/F10 converges on quiescent cleanup");
        require(bus.configure(expansion::Profile::isolated_memory) == CALC_OK, "cleanup frees lease for subsequent app");
        require(session.restore() && expansion_stub::removals <= removed + 1U, "repeated exit does not re-close hardware");
        require(memory.release(old) == CALC_ERROR_INVALID_STATE, "retired foreground cannot access bank");
    }
    require(expansion_stub::claims == 5U && expansion_stub::removals == 4U, "every successful claim removed exactly once");
    services.fail_resources = true;
    {
        app::ApplicationSession session(files, services);
        require(session.begin(package) == CALC_ERROR_IO && !files.active, "later launch preparation failure unwinds memory scope");
        require(memory.acquire(1, 0, handle, granted) == CALC_ERROR_INVALID_STATE, "failed launch cannot leave memory service active");
    }
    std::cout << "Actual memory/driver/bank session lifecycle and cooperative F10 cleanup checks passed\n";
}
