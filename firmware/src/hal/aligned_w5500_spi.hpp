#pragma once
#include <calc/accessory_spi.hpp>
#include <calc/expansion_bus.hpp>
#include <calc/w5500.hpp>
#include <hardware/pio.h>

namespace calc::hal {
// Private candidate only. No production constructor/admission route uses it.
// Logical shared leases and pin handoff have host coverage. The resident
// memory owner still selects isolated mode; physical sharing is a separate gate.
class AlignedW5500Spi final {
public:
    AlignedW5500Spi() = default;
    AlignedW5500Spi(const AlignedW5500Spi&) = delete;
    AlignedW5500Spi& operator=(const AlignedW5500Spi&) = delete;
    CalcResult initialize(std::uint32_t requested_hz = 1'000'000U);
    // Resident owner serializes calls and brackets each complete Device/TcpStream
    // operation. Contention then occurs before any register/pointer mutations.
    // No waiting, I/O or bus seizure when begin_operation returns busy.
    // Keep the scope inside ONE bounded synchronous driver call; never hold it
    // across app polls, network waits, task yields or the lifetime of a socket.
    // end_operation is required even after a frame error/abort.
    CalcResult begin_operation();
    CalcResult end_operation();
    CalcResult begin();
    CalcResult transfer(const std::uint8_t* tx, std::uint8_t* rx, std::size_t size);
    CalcResult end();
    CalcResult abort();
    CalcResult close();
    // Module reset only; caller must reinitialize W5500 registers/network state.
    CalcResult hard_reset();
    network::w5500::SpiTransport interface();
    std::uint32_t actual_clock_hz() const { return actual_hz_; }
    bool initialized() const { return pio_!=nullptr && lease_!=0U; }
    bool healthy() const { return initialized() && healthy_; }
    std::uint32_t reset_requests() const { return reset_requests_; }
private:
    bool selected() const;
    void bind_pins();
    void quiesce();
    CalcResult release_turn();
    PIO pio_{};
    unsigned sm_{}, offset_{};
    pio_sm_config config_{};
    expansion::Lease lease_{};
    expansion::Ticket ticket_{};
    std::uint32_t system_hz_{}, actual_hz_{};
    std::uint32_t reset_requests_{};
    bool healthy_{};
    bool operation_{};
    accessory::SpiSession session_{};
};
}
