#ifndef CALC_FIRMWARE_HAL_W5500_TRANSPORT_HPP
#define CALC_FIRMWARE_HAL_W5500_TRANSPORT_HPP

#include "hal/accessory_spi.hpp"

#include <calc/w5500.hpp>

namespace calc::hal {

// Adapts the private, OS-owned J703 PIO-SPI transport to the W5500 device
// driver. This does not expose the accessory bus or W5500 registers to apps.
class W5500Transport final {
public:
    explicit W5500Transport(AccessorySpi& spi) : spi_(spi) {}

    [[nodiscard]] network::w5500::SpiTransport interface();

private:
    static CalcResult begin(void* context);
    static CalcResult transfer(void* context, const std::uint8_t* transmit,
                               std::uint8_t* receive, std::size_t size);
    static CalcResult end(void* context);
    static void abort(void* context);

    AccessorySpi& spi_;
};

}  // namespace calc::hal

#endif
