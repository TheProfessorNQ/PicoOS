#include "hal/accessory_i2c.hpp"

#include "hal/picocalc_board.hpp"
#include "hal/expansion_bus.hpp"

#include <hardware/gpio.h>
#include <hardware/i2c.h>

#include <cstdint>

namespace calc::hal {
namespace {
constexpr std::uint32_t minimum_clock_hz = 10'000U;
constexpr std::uint32_t maximum_clock_hz = 400'000U;
constexpr std::size_t maximum_transfer_bytes = 4'096U;
}

CalcResult AccessoryI2c::initialize(const std::uint32_t clock_hz) {
    if (clock_hz < minimum_clock_hz || clock_hz > maximum_clock_hz)
        return CALC_ERROR_INVALID_ARGUMENT;
    if (available_ && clock_hz_ == clock_hz) return CALC_OK;
    shutdown();
    const CalcResult admitted = expansion_bus().acquire(expansion::Client::generic_i2c, lease_);
    if (admitted != CALC_OK) return admitted;
    i2c_init(i2c0, clock_hz);
    gpio_set_function(board::accessory_i2c_sda_pin, GPIO_FUNC_I2C);
    gpio_set_function(board::accessory_i2c_scl_pin, GPIO_FUNC_I2C);
    gpio_pull_up(board::accessory_i2c_sda_pin);
    gpio_pull_up(board::accessory_i2c_scl_pin);
    available_ = true;
    clock_hz_ = clock_hz;
    return CALC_OK;
}

CalcResult AccessoryI2c::execute(const CalcAccessoryI2cTransfer& transfer) {
    if (transfer.struct_size < sizeof(transfer) || transfer.address < 0x08U ||
        transfer.address > 0x77U || transfer.flags != 0U ||
        transfer.timeout_milliseconds == 0U ||
        transfer.write_size > maximum_transfer_bytes ||
        transfer.read_size > maximum_transfer_bytes ||
        (transfer.write_size == 0U && transfer.read_size == 0U) ||
        (transfer.write_size != 0U && transfer.write_data == nullptr) ||
        (transfer.read_size != 0U && transfer.read_data == nullptr))
        return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult result = initialize(transfer.clock_hz);
    if (result != CALC_OK) return result;
    expansion::Ticket ticket{};
    result = expansion_bus().begin(lease_, ticket);
    if (result != CALC_OK) { shutdown(); return result; }
    const std::uint64_t timeout64 = static_cast<std::uint64_t>(transfer.timeout_milliseconds) * 1'000U;
    const std::uint32_t timeout_us = timeout64 > UINT32_MAX ? UINT32_MAX : static_cast<std::uint32_t>(timeout64);
    if (transfer.write_size != 0U) {
        const int written = i2c_write_timeout_us(
            i2c0, static_cast<std::uint8_t>(transfer.address), static_cast<const std::uint8_t*>(transfer.write_data),
            transfer.write_size, transfer.read_size != 0U, timeout_us);
        if (written != static_cast<int>(transfer.write_size)) result = CALC_ERROR_IO;
    }
    if (result == CALC_OK && transfer.read_size != 0U) {
        const int read = i2c_read_timeout_us(
            i2c0, static_cast<std::uint8_t>(transfer.address), static_cast<std::uint8_t*>(transfer.read_data),
            transfer.read_size, false, timeout_us);
        if (read != static_cast<int>(transfer.read_size)) result = CALC_ERROR_IO;
    }
    // Quiesce hardware before relinquishing the transaction or logical lease.
    i2c_deinit(i2c0);
    available_ = false;
    leave_pins_safe();
    const CalcResult ended = expansion_bus().end(ticket);
    shutdown();
    return result != CALC_OK ? result : ended;
}

void AccessoryI2c::shutdown() {
    if (lease_ == 0U) return;
    if (available_) i2c_deinit(i2c0);
    available_ = false;
    clock_hz_ = 0U;
    leave_pins_safe();
    static_cast<void>(expansion_bus().release(lease_));
    lease_ = 0U;
}

void AccessoryI2c::leave_pins_safe() {
    gpio_set_function(board::accessory_i2c_sda_pin, GPIO_FUNC_SIO);
    gpio_set_dir(board::accessory_i2c_sda_pin, GPIO_IN);
    gpio_disable_pulls(board::accessory_i2c_sda_pin);
    gpio_set_function(board::accessory_i2c_scl_pin, GPIO_FUNC_SIO);
    gpio_set_dir(board::accessory_i2c_scl_pin, GPIO_IN);
    gpio_disable_pulls(board::accessory_i2c_scl_pin);
}

AccessoryI2c& accessory_i2c() {
    static AccessoryI2c instance;
    return instance;
}

}  // namespace calc::hal
