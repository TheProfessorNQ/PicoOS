#include "hal/w5500_transport.hpp"

namespace calc::hal {

network::w5500::SpiTransport W5500Transport::interface() {
    return {this, begin, transfer, end, abort};
}

CalcResult W5500Transport::begin(void* context) {
    auto& transport = *static_cast<W5500Transport*>(context);
    return transport.spi_.begin_transaction();
}

CalcResult W5500Transport::transfer(void* context,
                                    const std::uint8_t* transmit,
                                    std::uint8_t* receive,
                                    const std::size_t size) {
    auto& transport = *static_cast<W5500Transport*>(context);
    return transport.spi_.transfer(transmit, receive, size);
}

CalcResult W5500Transport::end(void* context) {
    auto& transport = *static_cast<W5500Transport*>(context);
    return transport.spi_.end_transaction();
}

void W5500Transport::abort(void* context) {
    auto& transport = *static_cast<W5500Transport*>(context);
    transport.spi_.abort_transaction();
}

}  // namespace calc::hal
