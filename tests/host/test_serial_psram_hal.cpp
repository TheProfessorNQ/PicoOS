#include "hal/serial_psram.hpp"
#include "hal/expansion_bus.hpp"
#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <cstdlib>
#include <iostream>
namespace {
void require(bool ok, const char* message) { if (!ok) { std::cerr << message << '\n'; std::exit(1); } }
}
int main() {
    using namespace calc;
    hal::initialize_expansion_safety();
    auto& bus = hal::expansion_bus();
    hal::SerialPsram engine;
    const auto gpio_count = expansion_stub::count;
    require(engine.open() == CALC_ERROR_PROFILE_RESTRICTION && engine.close() == CALC_OK &&
            expansion_stub::count == gpio_count && expansion_stub::claims == 0U, "unknown profile does no hardware work");
    expansion::Lease lease{};
    expansion::Ticket ticket{};
    require(bus.configure(expansion::Profile::aligned_memory_w5500) == CALC_OK &&
            bus.acquire(expansion::Client::memory, lease) == CALC_OK && bus.begin(lease, ticket) == CALC_OK,
            "shared logical profile selected");
    require(engine.open() == CALC_ERROR_PROFILE_RESTRICTION && expansion_stub::claims == 0U,
            "exclusive engine cannot enable unproved sharing");
    require(bus.end(ticket) == CALC_OK && bus.release(lease) == CALC_OK &&
            bus.configure(expansion::Profile::isolated_memory) == CALC_OK &&
            bus.acquire(expansion::Client::memory, lease) == CALC_OK, "isolated lease");
    require(engine.open() == CALC_ERROR_PROFILE_RESTRICTION, "lease without transaction cannot touch pins");
    require(bus.begin(lease, ticket) == CALC_OK, "select memory");
    expansion_stub::system_hz = 48'000'000U;
    require(engine.open() == CALC_ERROR_UNSUPPORTED && expansion_stub::claims == 0U, "bad clock rejected before claim");
    expansion_stub::system_hz = 150'000'000U;
    require(engine.open() == CALC_ERROR_WOULD_BLOCK && expansion_stub::count == gpio_count, "exhausted PIO does no GPIO work");
    expansion_stub::allow_pio = true;
    require(engine.open() == CALC_OK && !expansion_stub::enabled, "engine initialized disabled");
    const auto c = expansion_stub::last_config;
    require(c.set_pin == 20U && c.side_pin == 21U && c.out_pin == 2U && c.in_pin == 3U &&
            c.autopull && c.autopush && !c.out_right && !c.in_right &&
            c.out_threshold == 32U && c.in_threshold == 32U && c.divider == 2U && c.fifo_join == PIO_FIFO_JOIN_NONE,
            "real HAL matches PIO proof configuration");
    auto transport = engine.transport();
    auto frame = memory::serial::identity_frame();
    std::array<std::uint32_t, 3> rx{};
    expansion_stub::complete_burst = true;
    require(transport.exchange(transport.context, frame, rx) == CALC_OK && rx[1] == 0x0d5d0000U &&
            !expansion_stub::enabled && !expansion_stub::bad_preload && expansion_stub::words == frame.tx,
            "all words preloaded while disabled, completion stops SM");
    // The clock stub reports an expired deadline. Model completion during a
    // task preemption between the first FIFO observation and timeout handling.
    expansion_stub::psram_incomplete_observations = 1U;
    require(transport.exchange(transport.context, frame, rx) == CALC_OK &&
            rx[1] == 0x0d5d0000U && !expansion_stub::enabled &&
            expansion_stub::psram_incomplete_observations == 0U,
            "completion during preemption wins over stale incomplete observation");
    const auto starts = expansion_stub::set_enables;
    frame.tx[1] = 0x35000000U;
    require(transport.exchange(transport.context, frame, rx) == CALC_ERROR_INVALID_ARGUMENT &&
            expansion_stub::set_enables == starts, "quad/invalid commands cannot start engine");
    frame = memory::serial::identity_frame();
    expansion_stub::system_hz = 125'000'000U;
    require(transport.exchange(transport.context, frame, rx) == CALC_ERROR_INVALID_STATE &&
            expansion_stub::set_enables == starts, "clock changes require reopen");
    expansion_stub::system_hz = 150'000'000U;
    expansion_stub::complete_burst = false;
    require(transport.exchange(transport.context, frame, rx) == CALC_ERROR_IO && !expansion_stub::enabled &&
            expansion_stub::queued == 0U && (expansion_stub::output_latches & ((1ULL << 20U) | (1ULL << 21U))) == (1ULL << 20U),
            "timeout disables engine, raises CE, lowers clock and clears FIFO");
    const auto before_close = expansion_stub::count;
    require(bus.end(ticket) == CALC_OK && engine.close() == CALC_ERROR_RESOURCE_BUSY &&
            expansion_stub::count == before_close, "cleanup needs ownership transaction");
    require(bus.begin(lease, ticket) == CALC_OK && engine.close() == CALC_OK &&
            expansion_stub::removals == 1U, "owned cleanup releases PIO");
    require(bus.end(ticket) == CALC_OK && bus.release(lease) == CALC_OK && engine.close() == CALC_OK,
            "lease released after engine closed; repeated close no-op");
    std::cout << "Actual PSRAM HAL admission, configuration, preload, timeout and cleanup checks passed\n";
}
