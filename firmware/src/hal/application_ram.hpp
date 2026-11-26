#ifndef CALC_FIRMWARE_HAL_APPLICATION_RAM_HPP
#define CALC_FIRMWARE_HAL_APPLICATION_RAM_HPP

#include <calc/application_memory.hpp>
#include <atomic>

namespace calc::hal {

// Foreground apps, including suspended apps, own this RAM until shell cleanup.
// Launcher-only operations can borrow it while no app or cleanup owns it.
class ApplicationRamLease final {
public:
    enum class Use { application, launcher };
    explicit ApplicationRamLease(Use use) {
        auto expected = State::idle;
        owned_ = state_.compare_exchange_strong(expected, State::busy);
        if (!owned_ && use == Use::application && expected == State::cleanup) {
            owned_ = state_.compare_exchange_strong(expected, State::busy);
            cleanup_ = owned_;
        }
    }
    ~ApplicationRamLease() { if (owned_) state_.store(cleanup_ ? State::cleanup : State::idle); }
    ApplicationRamLease(const ApplicationRamLease&) = delete;
    ApplicationRamLease& operator=(const ApplicationRamLease&) = delete;
    explicit operator bool() const { return owned_; }
    void cleanup_pending(bool pending) { cleanup_ = pending; }
private:
    enum class State : unsigned { idle, busy, cleanup };
    inline static std::atomic<State> state_{State::idle};
    bool owned_{}, cleanup_{};
};

class ApplicationRam final {
public:
    [[nodiscard]] capp::ApplicationMemory memory();

private:
    static bool write(void* context, std::uint32_t address,
                      std::span<const std::uint8_t> source);
    static bool zero(void* context, std::uint32_t address, std::uint32_t size);
};

}  // namespace calc::hal

#endif
