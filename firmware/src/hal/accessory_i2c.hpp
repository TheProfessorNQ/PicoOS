#ifndef CALC_FIRMWARE_HAL_ACCESSORY_I2C_HPP
#define CALC_FIRMWARE_HAL_ACCESSORY_I2C_HPP

#include <calc/api.h>
#include <calc/expansion_bus.hpp>

#include <cstdint>

namespace calc::hal {

class AccessoryI2c final {
public:
    [[nodiscard]] CalcResult execute(const CalcAccessoryI2cTransfer& transfer);
    void shutdown();
    [[nodiscard]] bool available() const { return available_; }

private:
    [[nodiscard]] CalcResult initialize(std::uint32_t clock_hz);
    void leave_pins_safe();

    bool available_{};
    std::uint32_t clock_hz_{};
    expansion::Lease lease_{};
};

AccessoryI2c& accessory_i2c();

}  // namespace calc::hal

#endif
