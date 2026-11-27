#ifndef CALC_FIRMWARE_HAL_KEYBOARD_HPP
#define CALC_FIRMWARE_HAL_KEYBOARD_HPP

#include <calc/input_policy.hpp>
#include "hal/controller_keys.hpp"
#include "hal/stm32_transport.hpp"

#include <cstdint>
#include <atomic>

#include <FreeRTOS.h>
#include <queue.h>
#include <semphr.h>
#include <task.h>

namespace calc::hal {

enum class KeyState : std::uint8_t {
    none = 0,
    pressed = 1,
    held = 2,
    released = 3,
};

struct KeyEvent {
    std::uint8_t code{};
    KeyState state{KeyState::none};
    std::uint32_t modifiers{};
    std::uint64_t timestamp_microseconds{};
};

struct BatteryState {
    enum class Status : std::uint8_t { unavailable, absent, settling, valid };
    Status status = Status::unavailable;
    std::uint8_t percent{};
    bool charging{};
};

class Keyboard final {
public:
    void initialize();
    [[nodiscard]] bool probe();
    [[nodiscard]] bool start_polling();
    [[nodiscard]] bool poll(KeyEvent& event, KeyEvent* sampled = nullptr);
    [[nodiscard]] bool set_backlight(std::uint8_t brightness);
    [[nodiscard]] bool set_lcd_backlight(std::uint8_t brightness);
    void set_lcd_shortcut_handler(void (*handler)(int)) { lcd_shortcut_ = handler; }
    void set_battery_popup_handler(void (*handler)()) { battery_popup_ = handler; }
    void wait_for_battery_popup();
    [[nodiscard]] bool read_battery(BatteryState& state);
    bool standby_on_battery();
    [[nodiscard]] bool read_caps_lock(bool& enabled);
    void reset_input_behavior();
    [[nodiscard]] std::size_t worker_stack_free_bytes() const;
    [[nodiscard]] std::uint32_t controller_build_id() const { return controller_build_id_; }
    [[nodiscard]] bool controller_updatable() const { return controller_updatable_; }
    [[nodiscard]] bool extended_input() const { return extended_input_; }
    bool read_rtc(picoos::stm32::HardwareRtcSnapshot& value);
    bool set_rtc(std::uint32_t seconds);
#if defined(PICOOS_CONTROLLER_UPDATE)
    // Explicit candidate-only admission; serialized with input/RTC traffic.
    bool admit_controller_rtc();
    bool admit_controller_power(bool stop);
    void trace_controller_power();
#endif
    bool soft_off_available();
    bool take_power_request();
    void set_power_handler(void* context, void (*handler)(void*), bool (*ready)(void*) = nullptr,
                           const std::uint32_t* standby_seconds = nullptr);
    // Foreground only; the callback runs outside the keyboard bus lock.
    void handle_power_button();
    bool suspend_ui_available();
    void suspend_input(bool suspended);
    void poll_suspended_input();
    void park_polling(bool parked);
    bool set_suspend_lighting(bool suspended, std::uint8_t lcd, std::uint8_t keyboard);
    bool prepare_soft_off(std::uint32_t& token, std::uint16_t& expires_ms);
    bool commit_soft_off(std::uint32_t token);
    bool cancel_soft_off();
    bool power_running();

private:
#if defined(PICOOS_CONTROLLER_UPDATE)
    bool admit_controller_feature(std::uint8_t command, std::uint32_t capability, std::uint32_t argument);
#endif
    struct Sample {
        input::RawEvent raw;
        bool reset{};
        std::uint64_t timestamp{};
    };
    static void sample_keys(void* context);
    void read_input_event(KeyEvent& event, KeyEvent* sampled);
    bool consume_battery_key(const KeyEvent& event, bool allow_open);
    [[nodiscard]] bool read_sample(Sample& sample);
    static bool read_controller_caps(void* context, bool& enabled);
    [[nodiscard]] bool read_register(std::uint8_t register_address, std::uint16_t& value);
    [[nodiscard]] bool write_register(std::uint8_t register_address, std::uint8_t value,
                                      std::uint16_t& response);

    bool initialized_{};
    std::uint32_t controller_build_id_{};
    bool extended_input_{};
    bool controller_updatable_{};
    ControllerKeys* controller_keys_{};
    SemaphoreHandle_t bus_mutex_{};
    QueueHandle_t samples_{};
    TaskHandle_t task_{};
    input::Policy input_policy_{};
    void (*lcd_shortcut_)(int){};
    unsigned lcd_keys_down_{};
    void (*battery_popup_)(){};
    bool battery_key_down_{}, popup_escape_down_{};
    KeyEvent popup_deferred_[2]{};
    unsigned popup_deferred_count_{};
    void* power_context_{};
    void (*power_handler_)(void*){};
    bool (*power_handler_ready_)(void*){};
    bool power_handler_active_{};
    const std::uint32_t* standby_seconds_{};
    std::uint64_t last_input_us_{};
    std::atomic<bool> input_activity_{};
    // Worker publishes short-Power events; foreground input must not wait on
    // an unrelated controller transaction just to test an empty event latch.
    std::atomic<bool> power_request_pending_{};
    bool suspended_input_{}; // Protected by bus_mutex_, including worker access.
    bool polling_parked_{};
};

}  // namespace calc::hal

#endif
