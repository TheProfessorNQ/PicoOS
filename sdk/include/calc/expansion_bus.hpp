#ifndef CALC_EXPANSION_BUS_HPP
#define CALC_EXPANSION_BUS_HPP

#include <calc/api.h>
#include <array>
#include <cstdint>

namespace calc::expansion {

// Resident implementation contract, NOT an app ABI or electrical approval.
enum class Profile : std::uint8_t {
    unknown, isolated_memory, external_only, aligned_memory_w5500
};
enum class Client : std::uint8_t { memory, generic_spi, generic_i2c, w5500, generic_gpio };
using Lease = std::uint64_t;
using Ticket = std::uint64_t;

// Protect only bounded metadata operations. Never call device I/O under this
// lock. Firmware uses a Pico critical section; host tests use std::mutex.
struct LockHooks {
    void* context{};
    void (*enter)(void*){};
    void (*leave)(void*){};
};

class Coordinator final {
public:
    explicit Coordinator(LockHooks hooks) : hooks_(hooks) {}
    Coordinator(const Coordinator&) = delete;
    Coordinator& operator=(const Coordinator&) = delete;

    // Only reviewed resident profile admission may call configure. No probing
    // or device detection is performed here. A live lease blocks any change.
    CalcResult configure(Profile profile);
    CalcResult can_acquire(Client client);
    CalcResult acquire(Client client, Lease& lease);
    CalcResult release(Lease lease);
    CalcResult begin(Lease lease, Ticket& ticket);
    CalcResult end(Ticket ticket);
    // Private HAL admission check. Caller serializes its own lifecycle and
    // retains its transaction until the HAL is quiescent.
    bool selected(Client client, Profile profile);

private:
    CalcResult admission(Client client) const;
    bool contains(Lease lease) const;
    std::uint64_t next_id();

    LockHooks hooks_;
    Profile profile_{Profile::unknown};
    std::array<Lease, 5> leases_{};
    Lease selected_{};
    Ticket ticket_{};
    std::uint64_t sequence_{};
};

} // namespace calc::expansion
#endif
