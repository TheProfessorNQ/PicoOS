#include "hal/expansion_bus.hpp"
#include "hal/accessory_spi.hpp"
#include "hal/accessory_i2c.hpp"
#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
}
int main() {
    using namespace calc;
    hal::initialize_expansion_safety();
    auto& bus = hal::expansion_bus();
    hal::AccessorySpi spi;
    hal::AccessoryI2c i2c;
    std::uint8_t byte{};
    CalcAccessoryI2cTransfer transfer{};
    transfer.struct_size = sizeof(transfer);
    transfer.address = 0x30;
    transfer.clock_hz = 100000;
    transfer.write_data = &byte;
    transfer.write_size = 1;
    transfer.timeout_milliseconds = 10;
    const auto initial = expansion_stub::count;
    require(spi.initialize({1000000}) == CALC_ERROR_PROFILE_RESTRICTION, "unknown SPI blocked");
    require(i2c.execute(transfer) == CALC_ERROR_PROFILE_RESTRICTION, "unknown I2C blocked");
    spi.shutdown(); i2c.shutdown(); spi.abort_transaction();
    require(expansion_stub::count == initial && expansion_stub::claims == 0U &&
            expansion_stub::i2c_inits == 0U, "rejected/unowned HAL must never touch hardware");

    require(bus.configure(expansion::Profile::aligned_memory_w5500) == CALC_OK, "shared profile");
    expansion::Lease memory{}, ethernet{};
    require(bus.acquire(expansion::Client::memory, memory) == CALC_OK &&
            bus.acquire(expansion::Client::w5500, ethernet) == CALC_OK, "both approved devices leased");
    require(spi.initialize({1000000}) == CALC_ERROR_PROFILE_RESTRICTION &&
            i2c.execute(transfer) == CALC_ERROR_PROFILE_RESTRICTION,
            "old HAL cannot drive new shared wiring");
    require(expansion_stub::count == initial, "shared clients remain electrically untouched");
    require(bus.release(memory) == CALC_OK && bus.release(ethernet) == CALC_OK, "release devices");

    require(bus.configure(expansion::Profile::external_only) == CALC_OK, "exclusive old profile");
    require(spi.initialize({1000000}) == CALC_ERROR_WOULD_BLOCK, "PIO exhaustion injected");
    require(bus.configure(expansion::Profile::isolated_memory) == CALC_OK,
            "failed SPI init releases ownership");
    require(bus.configure(expansion::Profile::external_only) == CALC_OK, "external retry");
    expansion_stub::allow_pio = true;
    require(spi.initialize({1000000}) == CALC_OK, "SPI admission succeeds for old exclusive profile");
    const auto owned = expansion_stub::count;
    require(i2c.execute(transfer) == CALC_ERROR_RESOURCE_BUSY, "I2C denied while SPI leased");
    i2c.shutdown();
    require(expansion_stub::count == owned && expansion_stub::i2c_inits == 0U,
            "failed competing I2C shutdown does not remux SPI");
    require(spi.begin_transaction() == CALC_OK, "SPI selected");
    require(bus.configure(expansion::Profile::isolated_memory) == CALC_ERROR_RESOURCE_BUSY,
            "live SPI cannot be taken away");
    require(spi.transfer(&byte, nullptr, 1) == CALC_ERROR_IO, "stalled FIFO aborts");
    spi.shutdown();
    require(bus.configure(expansion::Profile::external_only) == CALC_OK,
            "SPI timeout cleanup releases transaction and lease");
    require(expansion_stub::removals == 1U, "claimed PIO released once");
    expansion_stub::fail_i2c = true;
    require(i2c.execute(transfer) == CALC_ERROR_IO, "I2C error injected");
    require(bus.configure(expansion::Profile::external_only) == CALC_OK, "I2C failure releases lease");
    expansion_stub::fail_i2c = false;
    require(i2c.execute(transfer) == CALC_OK, "I2C retry succeeds");
    require(bus.configure(expansion::Profile::isolated_memory) == CALC_OK,
            "successful bounded I2C also releases ownership");
    const auto final_count = expansion_stub::count;
    spi.shutdown(); i2c.shutdown();
    require(expansion_stub::count == final_count, "repeated cleanup does not drive pins");
    std::cout << "Actual SPI/I2C HAL admission, conflict, rollback and cleanup checks passed\n";
}
