#pragma once
#include <calc/serial_psram.hpp>
#include <hardware/pio.h>

namespace calc::hal {
// Private, dormant engine. All calls require the caller's selected memory
// transaction in the matching profile. Default mode admits isolated_memory;
// shared_candidate is private and has no production activation path.
// Keep its lease while open;
// close under that transaction before releasing the lease. No auto-probing.
class SerialPsram final {
public:
    enum class Mode { isolated, shared_candidate };
    explicit SerialPsram(Mode mode=Mode::isolated) : mode_(mode) {}
    SerialPsram(const SerialPsram&) = delete;
    SerialPsram& operator=(const SerialPsram&) = delete;
    CalcResult open();
    CalcResult close();
    memory::serial::Transport transport();
private:
    CalcResult exchange(const memory::serial::Frame&, std::array<std::uint32_t, 3>&);
    void quiesce();
    bool admitted() const;
    void bind_pins();
    PIO pio_{};
    unsigned sm_{};
    unsigned offset_{};
    pio_sm_config config_{};
    memory::serial::Timing timing_{};
    Mode mode_;
};
}
