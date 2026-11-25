#pragma once
#include "hal/serial_psram.hpp"
#include <calc/buffered_memory_service.hpp>

namespace calc::app {
// Resident foreground owner. Public ABI/profile admission remain gated.
// The app task is joined before restore_after_application is called.
class MainboardMemory final {
public:
    // The resident explicitly chooses wiring; ordinary construction remains
    // isolated. A shared candidate still requires coordinator admission.
    explicit MainboardMemory(hal::SerialPsram::Mode mode=hal::SerialPsram::Mode::isolated);
    MainboardMemory(const MainboardMemory&) = delete;
    MainboardMemory& operator=(const MainboardMemory&) = delete;
    CalcResult begin_foreground();
    CalcResult restore_after_application();
    // Restricted resident test admission only; never persisted or app-owned.
    // Refuse changes until foreground cleanup has completed successfully.
    CalcResult set_shared_admission(bool enabled);
    CalcResult acquire(std::uint32_t minimum, std::uint32_t preferred,
                       expansion::Lease& handle, std::uint32_t& granted);
    CalcResult read(expansion::Lease handle, std::uint32_t offset, void* data, std::size_t size);
    CalcResult write(expansion::Lease handle, std::uint32_t offset, const void* data, std::size_t size);
    CalcResult release(expansion::Lease handle);
    const CalcBufferedMemoryApi* api() const { return service_.api(); }
private:
    memory::BufferedBackend backend();
    hal::SerialPsram engine_;
    memory::serial::Device device_;
    memory::BufferedService service_;
    std::array<std::uint8_t, 4> identity_{};
    bool shared_{};
    bool admitted_{};
    bool foreground_{};
};
}
