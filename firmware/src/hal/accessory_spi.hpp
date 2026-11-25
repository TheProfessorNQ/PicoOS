#ifndef CALC_FIRMWARE_HAL_ACCESSORY_SPI_HPP
#define CALC_FIRMWARE_HAL_ACCESSORY_SPI_HPP

#include <calc/accessory_spi.hpp>
#include <calc/expansion_bus.hpp>
#include <hardware/pio.h>

#include <cstddef>
#include <cstdint>

namespace calc::hal {

class AccessorySpi final {
public:
    AccessorySpi() = default;
    AccessorySpi(const AccessorySpi&) = delete;
    AccessorySpi& operator=(const AccessorySpi&) = delete;

    [[nodiscard]] CalcResult initialize(const accessory::SpiConfiguration& configuration);
    [[nodiscard]] CalcResult begin_transaction();
    [[nodiscard]] CalcResult transfer(const std::uint8_t* transmit,
                                      std::uint8_t* receive,
                                      std::size_t bytes);
    [[nodiscard]] CalcResult end_transaction();
    [[nodiscard]] CalcResult execute(const CalcAccessorySpiTransfer& transfer);
    void abort_transaction();
    void shutdown();

    [[nodiscard]] bool available() const;
    [[nodiscard]] accessory::SpiState state() const { return session_.state(); }
    [[nodiscard]] std::uint32_t actual_clock_hz() const { return actual_clock_hz_; }

private:
    void leave_pins_safe();

    accessory::SpiSession session_{};
    PIO pio_{};
    unsigned state_machine_{};
    unsigned program_offset_{};
    std::uint32_t actual_clock_hz_{};
    expansion::Lease lease_{};
    expansion::Ticket ticket_{};
};

AccessorySpi& accessory_spi();

}  // namespace calc::hal

#endif
