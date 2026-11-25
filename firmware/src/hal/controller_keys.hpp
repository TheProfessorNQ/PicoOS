#ifndef CALC_HAL_CONTROLLER_KEYS_HPP
#define CALC_HAL_CONTROLLER_KEYS_HPP

#include <calc/input_policy.hpp>
#include <picoos/stm32/client.hpp>
#include <picoos/stm32/f103_rtc.hpp>
#include <array>

namespace calc::hal {

struct ControllerKeySample {
    input::RawEvent raw{};
    bool reset{};
};

// Called only under Keyboard's I2C lock. Input polling never sends power
// commands or reads the legacy FIFO. Optional services share this wire session.
class ControllerKeys final {
public:
    explicit ControllerKeys(picoos::stm32::ClientIo io);
    void configure(std::uint32_t build);
    void restart();
    bool poll(std::uint64_t now_us, ControllerKeySample& sample);
    [[nodiscard]] bool caps_lock() const { return caps_; }
    [[nodiscard]] bool ready() const { return ready_; }
    [[nodiscard]] std::uint32_t recoveries() const { return recoveries_; }
    static constexpr std::uint32_t required_capabilities =
        PICOOS_STM32_CAPABILITY_KEY_EVENTS | PICOOS_STM32_CAPABILITY_HELD_SNAPSHOT;
    static std::uint8_t key_code(std::uint8_t id);
    bool read_rtc(picoos::stm32::HardwareRtcSnapshot& value);
    bool set_rtc(std::uint32_t seconds);
    bool refresh_capabilities();
    [[nodiscard]] bool soft_off_available() const {
        return ready_ && (capabilities_ & PICOOS_STM32_CAPABILITY_SOFT_OFF) != 0;
    }
    [[nodiscard]] bool suspend_ui_available() const {
        return ready_ && (capabilities_ & PICOOS_STM32_CAPABILITY_SUSPEND_UI) != 0;
    }
    bool prepare_soft_off(std::uint32_t& token, std::uint16_t& expires_ms);
    bool commit_soft_off(std::uint32_t token);
    bool cancel_soft_off();
    bool power_running();
    bool take_power_request() { const bool value=power_pending_;power_pending_=false;return value; }

private:
    bool command(std::uint8_t command, PicoOsStm32Frame& response,
                 const std::uint8_t* payload = nullptr, std::uint8_t size = 0);
    bool synchronize();
    bool read_power_request(bool baseline);
    bool snapshot();
    bool status();
    bool next();
    void fail(std::uint64_t now_us);
    void modifiers(std::uint8_t bits);
    void append(std::uint8_t code, input::PhysicalState state);

    picoos::stm32::ControllerClient client_;
    std::uint32_t build_{}, nonce_{}, sequence_{1}, overflow_{}, recoveries_{}, capabilities_{};
    std::uint64_t retry_at_{}, status_at_{};
    std::array<std::uint8_t, 16> held_{}, suppressed_{};
    std::array<std::uint8_t, 68> pressed_codes_{};
    std::array<input::RawEvent, 4> pending_{};
    std::uint8_t pending_index_{}, pending_count_{}, modifiers_{};
    std::uint32_t power_sequence_{};
    bool power_pending_{};
    bool ready_{}, reset_pending_{true}, discarding_{}, caps_{};
};

} // namespace calc::hal
#endif
