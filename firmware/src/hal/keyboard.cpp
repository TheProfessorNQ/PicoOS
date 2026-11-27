#include "hal/keyboard.hpp"
#include "hal/controller_i2c.hpp"
#include <picoos/stm32/battery_gauge.hpp>
#include <calc/settings.hpp>
#if defined(PICOOS_REMOTE_UI_TEST)
#include "app/remote_ui.hpp"
#endif

#include "hal/picocalc_board.hpp"

#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <pico/error.h>
#include <pico/stdlib.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <new>
#include <picoos/stm32/update_entry.hpp>

namespace calc::hal {
namespace {

constexpr std::uint8_t key_event_register = 0x09;
constexpr std::uint8_t backlight_register = 0x0a;
constexpr std::uint8_t battery_register = 0x0b;
constexpr std::uint32_t transaction_timeout_us = 50'000;
constexpr std::uint32_t response_delay_ms = 16;

bool transfer_succeeded(int result, int expected) {
    return result == expected && result != PICO_ERROR_GENERIC && result != PICO_ERROR_TIMEOUT;
}

class BusLock {
public:
    explicit BusLock(SemaphoreHandle_t mutex) : mutex_(mutex) {
        if (mutex_ != nullptr) xSemaphoreTake(mutex_, portMAX_DELAY);
    }
    ~BusLock() { if (mutex_ != nullptr) xSemaphoreGive(mutex_); }
private:
    SemaphoreHandle_t mutex_;
};

}  // namespace

void Keyboard::initialize() {
    i2c_init(i2c1, board::keyboard_i2c_hz);
    gpio_set_function(board::keyboard_sda_pin, GPIO_FUNC_I2C);
    gpio_set_function(board::keyboard_scl_pin, GPIO_FUNC_I2C);
    gpio_pull_up(board::keyboard_sda_pin);
    gpio_pull_up(board::keyboard_scl_pin);
    initialized_ = true;
}

bool Keyboard::probe() {
#if defined(PICOOS_KEYBOARD_PROBE_FAILURES) && PICOOS_KEYBOARD_PROBE_FAILURES > 0
    static unsigned remaining = PICOOS_KEYBOARD_PROBE_FAILURES;
    if (remaining != 0U) {
        --remaining;
        std::printf("keyboard_probe=injected_failure remaining=%u\n", remaining);
        return false;
    }
#endif
    const BusLock lock(bus_mutex_);
    i2c_set_baudrate(i2c1, board::keyboard_i2c_hz);
    std::uint16_t ignored{};
    // REG_ID_KEY is non-consuming; probing the FIFO loses a queued key event.
    if (!read_register(0x04U, ignored) || ignored == 0xFFFFU) {
        std::printf("keyboard_probe=key-register-failed value=%04x\n", static_cast<unsigned>(ignored));
        return false;
    }
    controller_build_id_ = 0U;
    controller_updatable_ = false;
    extended_input_ = false;
    // Additive stock-derived identity probe. Stock returns two zero bytes for
    // unused register0x0f; never send a framed command to an unidentified peer.
    // First read only two bytes, so the factory slave is never over-read.
    std::uint16_t signature{};
    if (read_register(0x0fU, signature) && signature == 0x5350U) {
        constexpr std::uint8_t identity_register = 0x0fU;
        std::array<std::uint8_t, 12U> identity{};
        const int written = i2c_write_timeout_us(i2c1, board::keyboard_i2c_address,
            &identity_register, 1U, false, transaction_timeout_us);
        if (transfer_succeeded(written, 1)) {
            sleep_ms(response_delay_ms);
            const int read = controller_read_stopped(i2c1, board::keyboard_i2c_address,
                identity.data(), identity.size(), transaction_timeout_us);
            std::printf("keyboard_probe=identity read=%d signature=%02x%02x version=%u.%u expected=%u.%u\n",
                read, identity[0], identity[1], identity[2], identity[3],
                PICOOS_STM32_PROTOCOL_MAJOR, PICOOS_STM32_PROTOCOL_MINOR);
            if (transfer_succeeded(read, static_cast<int>(identity.size())) &&
                identity[0] == 'P' && identity[1] == 'S' &&
                identity[2] == PICOOS_STM32_PROTOCOL_MAJOR && identity[3] == PICOOS_STM32_PROTOCOL_MINOR) {
                controller_build_id_ = static_cast<std::uint32_t>(identity[4]) |
                    (static_cast<std::uint32_t>(identity[5]) << 8U) |
                    (static_cast<std::uint32_t>(identity[6]) << 16U) |
                    (static_cast<std::uint32_t>(identity[7]) << 24U);
                stm32_controller_set_build(controller_build_id_);
                const auto capabilities = picoos_stm32_read_u32_le(identity.data() + 8);
                controller_updatable_ = (capabilities & picoos::stm32::update::updater_capability) != 0;
                extended_input_ = (capabilities & ControllerKeys::required_capabilities) ==
                    ControllerKeys::required_capabilities;
                if (extended_input_) {
                    // Optional state comes from the bounded RTOS heap, not the
                    // resident libc arena. Allocate once and reuse on retry.
                    static_assert(sizeof(ControllerKeys) <= 256U);
                    if (controller_keys_ == nullptr) {
                        void* storage = pvPortMalloc(sizeof(ControllerKeys));
                        if (storage == nullptr) return false;
                        controller_keys_ = new (storage) ControllerKeys({nullptr, stm32_controller_exchange});
                    }
                    // Retain the stock rate accepted during CKS bring-up;
                    // framed reads also explicitly finish STOP before reuse.
                    i2c_set_baudrate(i2c1, board::keyboard_i2c_hz);
                    controller_keys_->configure(controller_build_id_);
                }
                return true;
            }
        }
        // A recognized but incompatible/incomplete extension is not stock.
        return false;
    }
    return true;
}

bool Keyboard::start_polling() {
    if (!initialized_) return false;
    if (task_ != nullptr) return true;
    bus_mutex_ = xSemaphoreCreateMutex();
    samples_ = xQueueCreate(input::Policy::queue_capacity, sizeof(Sample));
    if (bus_mutex_ != nullptr && samples_ != nullptr &&
        xTaskCreate(sample_keys, "keyboard", 768U, this, tskIDLE_PRIORITY + 2U,
                    &task_) == pdPASS)
        return true;
    if (samples_ != nullptr) vQueueDelete(samples_);
    if (bus_mutex_ != nullptr) vSemaphoreDelete(bus_mutex_);
    samples_ = nullptr;
    bus_mutex_ = nullptr;
    return false;
}

std::size_t Keyboard::worker_stack_free_bytes() const {
    return task_ == nullptr ? 0U : uxTaskGetStackHighWaterMark(task_) * sizeof(StackType_t);
}

bool Keyboard::read_rtc(picoos::stm32::HardwareRtcSnapshot& value) {
    const BusLock lock(bus_mutex_);
    value = {};
    return extended_input_ && controller_keys_ && controller_keys_->read_rtc(value);
}
bool Keyboard::set_rtc(std::uint32_t seconds) {
    const BusLock lock(bus_mutex_);
    return extended_input_ && controller_keys_ && controller_keys_->set_rtc(seconds);
}

#if defined(PICOOS_CONTROLLER_UPDATE)
bool Keyboard::admit_controller_rtc() {
    return admit_controller_feature(picoos::stm32::update::rtc_admit_command,
        picoos::stm32::update::rtc_admission_capability, 1);
}
bool Keyboard::admit_controller_power(bool stop) {
    return admit_controller_feature(picoos::stm32::update::power_admit_command,
        picoos::stm32::update::power_admission_capability, stop ? 3U : 1U);
}
void Keyboard::trace_controller_power() {
    const BusLock lock(bus_mutex_);
    if (controller_build_id_ != 0x5354010FU) return;
    const std::uint8_t reg=0x11; std::uint8_t bytes[32]{};
    if (i2c_write_timeout_us(i2c1,board::keyboard_i2c_address,&reg,1,false,transaction_timeout_us)!=1) return;
    sleep_ms(response_delay_ms);
    if (controller_read_stopped(i2c1,board::keyboard_i2c_address,bytes,32,transaction_timeout_us)!=32 ||
        bytes[0]!='P' || bytes[1]!='D' || bytes[2]!=1 ||
        picoos_stm32_read_u16_le(bytes+30)!=picoos_stm32_crc16_ccitt(bytes,30)) return;
    std::printf("controller_power phase=%u checkpoint=%u pmu=%u admitted=%u stop=%u state=%u en_out=%u en_in=%u millis=%lu gpio_crh=%lx\n",
        bytes[3],bytes[4],bytes[5],bytes[6],bytes[7],bytes[8],bytes[9],bytes[10],
        static_cast<unsigned long>(picoos_stm32_read_u32_le(bytes+12)),
        static_cast<unsigned long>(picoos_stm32_read_u32_le(bytes+16)));
}
bool Keyboard::admit_controller_feature(std::uint8_t command, std::uint32_t capability, std::uint32_t argument) {
    const BusLock lock(bus_mutex_);
    if (!extended_input_ || !controller_keys_) return false;
    using namespace picoos::stm32::update;
    // Re-read capabilities/build under the same lock; never send PU to stock
    // or a controller replaced since the normal input probe.
    const std::uint8_t reg = 0x0F;
    std::uint8_t identity[12]{};
    if (!transfer_succeeded(i2c_write_timeout_us(i2c1, board::keyboard_i2c_address,
            &reg, 1, false, transaction_timeout_us), 1)) return false;
    sleep_ms(response_delay_ms);
    if (!transfer_succeeded(controller_read_stopped(i2c1, board::keyboard_i2c_address,
            identity, sizeof(identity), transaction_timeout_us), sizeof(identity)) ||
        identity[0] != 'P' || identity[1] != 'S' || identity[2] != PICOOS_STM32_PROTOCOL_MAJOR || identity[3] != PICOOS_STM32_PROTOCOL_MINOR ||
        read32(identity + 4) != controller_build_id_ ||
        (read32(identity + 8) & capability) == 0) return false;
    std::uint8_t request[packet_bytes]{}, reply[packet_bytes]{};
    request[0]='P'; request[1]='U'; request[2]=1; request[3]=command;
    const auto session = static_cast<std::uint32_t>(time_us_64()) | 1U;
    write32(request+4,session); write32(request+8,argument); write32(request+12,app_base);
    write32(request+16,layout_id); write32(request+20,device_id); write32(request+24,controller_build_id_);
    write32(request+28,crc32(request,28)^0xFFFFFFFFU);
    const bool sent = stm32_controller_exchange(nullptr,request,sizeof(request),reply,sizeof(reply));
    // Even a lost reply may have enabled RTC. Refresh the ordinary framed
    // session/capability snapshot, without dropping queued physical releases.
    controller_keys_->restart();
    return sent && reply[0]=='P' && reply[1]=='U' && reply[2]==1 && reply[3]==(command|0x80U) &&
        read32(reply+4)==session && reply[12]==0 && read32(reply+24)==controller_build_id_ &&
        read32(reply+28)==(crc32(reply,28)^0xFFFFFFFFU);
}
#endif

bool Keyboard::take_power_request() {
    return power_request_pending_.exchange(false, std::memory_order_acq_rel);
}
void Keyboard::set_power_handler(void* context, void (*handler)(void*), bool (*ready)(void*),
                                 const std::uint32_t* standby_seconds) {
    power_context_ = context;
    power_handler_ = handler;
    power_handler_ready_ = ready;
    standby_seconds_ = standby_seconds;
    last_input_us_ = time_us_64();
}
void Keyboard::handle_power_button() {
    if (!power_handler_ || power_handler_active_) return;
    const bool ready = !power_handler_ready_ || power_handler_ready_(power_context_);
    bool expired = false;
    if (standby_seconds_ && *standby_seconds_) {
        const auto now = time_us_64();
        if (input_activity_.exchange(false) || input_policy_.key_down() || !ready) last_input_us_ = now;
        expired = now - last_input_us_ >= *standby_seconds_ * 1'000'000ULL;
    }
    if (!ready || (!take_power_request() && !expired)) return;
    power_handler_active_ = true;
    power_handler_(power_context_);
    last_input_us_ = time_us_64();
    power_handler_active_ = false;
}
bool Keyboard::suspend_ui_available() {
    const BusLock lock(bus_mutex_);
    return extended_input_ && controller_keys_ && controller_keys_->suspend_ui_available();
}
void Keyboard::suspend_input(bool suspended) {
    const BusLock lock(bus_mutex_);
    suspended_input_ = suspended;
    if (samples_) xQueueReset(samples_);
    // Keep synthetic releases for the parked app, but drop sleeping-time
    // input before it reaches the policy. Never replay presses on resume.
    if (suspended) {
        lcd_keys_down_ = 0;
        popup_deferred_count_ = 0;
        input_policy_.recover(time_us_64());
    }
}
void Keyboard::poll_suspended_input() {
    const BusLock lock(bus_mutex_);
    if (task_ && !polling_parked_) return;
    Sample ignored{};
    static_cast<void>(read_sample(ignored));
}
void Keyboard::park_polling(bool parked) {
    const BusLock lock(bus_mutex_); // Joins any in-flight worker bus transaction.
    polling_parked_=parked;
}
bool Keyboard::set_suspend_lighting(bool suspended, std::uint8_t lcd, std::uint8_t keyboard) {
    // Each stock-register exchange owns the bus itself. Do not recursively
    // acquire its non-recursive mutex while restoring the two backlights.
    if (!suspend_ui_available()) return false;
    std::uint16_t reply{};
    const auto apply = [&](std::uint8_t reg, std::uint8_t value) {
        // The stock keyboard PWM register rounds down to steps of32 (LCD
        // uses16). Settings deliberately keeps the requested keyboard value;
        // compare against the applied PWM, not that unquantized request.
        const auto applied = reg == 0x0aU ? static_cast<std::uint8_t>(value & 0xe0U) : value;
        return write_register(static_cast<std::uint8_t>(reg | 0x80U),value,reply) &&
            static_cast<std::uint8_t>(reply)==reg && static_cast<std::uint8_t>(reply>>8U)==applied;
    };
    const bool kb = apply(0x0aU,suspended ? 0 : keyboard);
    const bool screen = apply(0x05U,suspended ? 0 : lcd);
    if (suspended && (!kb || !screen)) {
        static_cast<void>(apply(0x05U,lcd)); static_cast<void>(apply(0x0aU,keyboard));
    }
    return kb && screen;
}
bool Keyboard::soft_off_available() {
    const BusLock lock(bus_mutex_);
    // Foreground power admission can become ready after the input handshake
    // (RTC oscillator and board checks are asynchronous). Query without
    // restarting input or discarding held-key state.
    return extended_input_ && controller_keys_ && controller_keys_->ready() &&
        controller_keys_->refresh_capabilities() && controller_keys_->soft_off_available();
}
bool Keyboard::prepare_soft_off(std::uint32_t& token, std::uint16_t& expires_ms) {
    const BusLock lock(bus_mutex_);
    token = 0; expires_ms = 0;
    return extended_input_ && controller_keys_ && controller_keys_->prepare_soft_off(token, expires_ms);
}
bool Keyboard::commit_soft_off(std::uint32_t token) {
    const BusLock lock(bus_mutex_);
    return extended_input_ && controller_keys_ && controller_keys_->commit_soft_off(token);
}
bool Keyboard::cancel_soft_off() {
    const BusLock lock(bus_mutex_);
    return extended_input_ && controller_keys_ && controller_keys_->cancel_soft_off();
}
bool Keyboard::power_running() {
    const BusLock lock(bus_mutex_);
    return extended_input_ && controller_keys_ && controller_keys_->power_running();
}

void Keyboard::sample_keys(void* context) {
    auto& keyboard = *static_cast<Keyboard*>(context);
    for (;;) {
        {
            const BusLock lock(keyboard.bus_mutex_);
            Sample sample{};
            // Leave newer events with the controller if the queue fills.
            if (!keyboard.polling_parked_ &&
                (keyboard.suspended_input_ || uxQueueSpacesAvailable(keyboard.samples_) != 0U) &&
                keyboard.read_sample(sample) &&
                !keyboard.suspended_input_ &&
                (sample.reset || sample.raw.state != input::PhysicalState::none))
            {
                keyboard.input_activity_.store(true);
                xQueueSend(keyboard.samples_, &sample, 0U);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(2U));
    }
}

bool Keyboard::read_sample(Sample& sample) {
    if (extended_input_) {
        ControllerKeySample key{};
        if (controller_keys_ == nullptr) return false;
        const bool available = controller_keys_->poll(time_us_64(), key);
        if (controller_keys_->take_power_request())
            power_request_pending_.store(true, std::memory_order_release);
        sample = {key.raw, key.reset, time_us_64()};
        return available;
    }
    std::uint16_t value{};
    if (!read_register(key_event_register, value)) return false;
    sample = {{static_cast<std::uint8_t>(value >> 8U),
               static_cast<input::PhysicalState>(value & 0xffU)}, false, time_us_64()};
    return true;
}

bool Keyboard::poll(KeyEvent& event, KeyEvent* sampled) {
    handle_power_button();
    if (popup_deferred_count_) {
        event=popup_deferred_[0];
        if (--popup_deferred_count_) popup_deferred_[0]=popup_deferred_[1];
        if (sampled) *sampled={};
    } else {
        read_input_event(event,sampled);
    }
    if (consume_battery_key(event,true)) event={};
    return true;
}

bool Keyboard::consume_battery_key(const KeyEvent& event,bool allow_open) {
    if (popup_escape_down_ && event.code==input::raw_escape) {
        if (event.state==KeyState::released) popup_escape_down_=false;
        return true;
    }
    if (!battery_popup_ || (event.code!='b' && event.code!='B') ||
        event.modifiers!=CALC_INPUT_MODIFIER_ALT) return false;
    if (event.state==KeyState::released) battery_key_down_=false;
    if (event.state==KeyState::pressed && !battery_key_down_) {
        battery_key_down_=true;
        if (allow_open) battery_popup_();
    }
    return true;
}

void Keyboard::wait_for_battery_popup() {
    const auto until=time_us_64()+2'000'000U;
    while (time_us_64()<until && !power_request_pending_.load(std::memory_order_acquire)) {
        KeyEvent event{};
        read_input_event(event,nullptr);
        if (event.state!=KeyState::none && !consume_battery_key(event,false)) {
            if (event.code==input::raw_escape && event.state==KeyState::pressed) {
                popup_escape_down_=true;
                break;
            }
            popup_deferred_[popup_deferred_count_++]=event;
            // Releasing a held Alt leaves the notice visible. Any subsequent
            // input resumes the app and is delivered in its original order.
            if (event.code!=input::raw_alt || event.state!=KeyState::released || popup_deferred_count_==2) break;
        }
        sleep_ms(5);
    }
}

void Keyboard::read_input_event(KeyEvent& event, KeyEvent* sampled) {
    event = {};
    if (sampled != nullptr) *sampled = {};
    Sample sample{};
    if (samples_ == nullptr) {
        const BusLock lock(bus_mutex_);
        static_cast<void>(read_sample(sample));
        if (sample.reset) input_policy_.recover(sample.timestamp);
        else input_policy_.feed(sample.raw, sample.timestamp);
    } else if (xQueueReceive(samples_, &sample, 0U) == pdPASS) {
        if (sample.reset) input_policy_.recover(sample.timestamp);
        else input_policy_.feed(sample.raw, sample.timestamp);
    }
    if (sample.reset) lcd_keys_down_ = 0;
    if (sampled != nullptr && sample.raw.state != input::PhysicalState::none) {
        sampled->code = sample.raw.code;
        sampled->state = static_cast<KeyState>(sample.raw.state);
        sampled->timestamp_microseconds = sample.timestamp;
    }
    const std::uint64_t now = time_us_64();
    if (sample.raw.state != input::PhysicalState::none) last_input_us_ = now;
    input::Event processed{};
    if (input_policy_.poll(now, processed)) {
        event.code = processed.code;
        event.state = static_cast<KeyState>(processed.state);
        event.modifiers = processed.modifiers;
        event.timestamp_microseconds = processed.timestamp_microseconds;
    }
#if defined(PICOOS_REMOTE_UI_TEST)
    if(event.state==KeyState::none && remote_ui::take(processed)) {
        last_input_us_ = now;
        event.code=processed.code;
        event.state=static_cast<KeyState>(processed.state);
        event.modifiers=processed.modifiers;
        event.timestamp_microseconds=processed.timestamp_microseconds;
    }
#endif
    if (lcd_shortcut_ && event.modifiers == CALC_INPUT_MODIFIER_ALT &&
        (event.code == ',' || event.code == '.')) {
        const unsigned bit = event.code == ',' ? 1U : 2U;
        if (event.state == KeyState::pressed) lcd_keys_down_ |= bit;
        if (event.state == KeyState::released && (lcd_keys_down_ & bit)) {
            lcd_keys_down_ &= ~bit;
            // Stock can also step PWM on physical release. Write the absolute
            // Settings level after that edge so a held chord moves one step.
            lcd_shortcut_(event.code == ',' ? -1 : 1);
        }
        event = {};
    }
}

bool Keyboard::set_backlight(std::uint8_t brightness) {
    std::uint16_t ignored{};
    return write_register(static_cast<std::uint8_t>(backlight_register | 0x80U), brightness, ignored);
}

bool Keyboard::set_lcd_backlight(std::uint8_t brightness) {
    if (!settings::valid_lcd_brightness(brightness)) return false;
    std::uint16_t response{};
    // Stock REG_ID_BKL, write bit7. Response is register then applied PWM.
    return write_register(0x85U, brightness, response) &&
        static_cast<std::uint8_t>(response) == 0x05U &&
        static_cast<std::uint8_t>(response >> 8U) == brightness;
}

bool Keyboard::read_caps_lock(bool& enabled) {
    const BusLock lock(bus_mutex_);
    if (extended_input_) {
        if (controller_keys_ == nullptr || !controller_keys_->ready()) return false;
        enabled = controller_keys_->caps_lock();
        return true;
    }
    return read_controller_caps(this, enabled);
}

bool Keyboard::read_controller_caps(void* context, bool& enabled) {
    auto& keyboard = *static_cast<Keyboard*>(context);
    std::uint16_t value{};
    // Stock REG_ID_KEY returns Caps Lock in bit 5 of the LOW response byte.
    // Unlike FIFO reads, this query does not consume a key event.
    if (!keyboard.read_register(0x04U, value)) return false;
    enabled = (value & 0x20U) != 0U;
    return true;
}

bool Keyboard::read_battery(BatteryState& state) {
    namespace gauge = picoos::stm32::battery;
    const BusLock lock(bus_mutex_);
    std::uint16_t value{};
    state = {};
    const bool qualified = gauge::supports_report(controller_build_id_);
    const auto reg = qualified ? gauge::report_register : battery_register;
    if (!read_register(reg, value) || static_cast<std::uint8_t>(value) != reg) {
        return false;
    }
    const auto encoded = static_cast<std::uint8_t>(value >> 8U);
    state.percent = static_cast<std::uint8_t>(encoded & 0x7fU);
    if (state.percent <= 100 && (qualified || encoded != 0)) {
        state.status = BatteryState::Status::valid;
        state.charging = (encoded & 0x80U) != 0U;
    } else if (qualified && encoded == gauge::absent) {
        state.status = BatteryState::Status::absent;
    } else if (qualified && encoded == gauge::settling) {
        state.status = BatteryState::Status::settling;
    }
    return true;
}

bool Keyboard::standby_on_battery() {
    const BusLock lock(bus_mutex_);
    std::uint16_t response{};
    return (controller_build_id_ == 0x53540112U || picoos::stm32::battery::supports_report(controller_build_id_)) &&
           read_register(0x12, response) && response == 0x0112;
}

void Keyboard::reset_input_behavior() {
    const BusLock lock(bus_mutex_);
    if (samples_ != nullptr) xQueueReset(samples_);
    input_policy_.reset();
    lcd_keys_down_ = 0;
    popup_deferred_count_=0;
    popup_escape_down_=battery_key_down_=false;
    if (extended_input_ && controller_keys_ != nullptr) controller_keys_->restart();
}

bool Keyboard::read_register(std::uint8_t register_address, std::uint16_t& value) {
    if (!initialized_) {
        return false;
    }
    const int write_result = i2c_write_timeout_us(
        i2c1, board::keyboard_i2c_address, &register_address, 1, false,
        transaction_timeout_us);
    if (!transfer_succeeded(write_result, 1)) {
        if (register_address == 0x04U || register_address == 0x0fU)
            std::printf("keyboard_probe=write-failed reg=%02x result=%d sda=%d scl=%d\n",
                register_address, write_result, gpio_get(board::keyboard_sda_pin), gpio_get(board::keyboard_scl_pin));
        return false;
    }

    sleep_ms(response_delay_ms);
    std::array<std::uint8_t, 2> bytes{};
    const int read_result = controller_read_stopped(
        i2c1, board::keyboard_i2c_address, bytes.data(), bytes.size(),
        transaction_timeout_us);
    if (!transfer_succeeded(read_result, static_cast<int>(bytes.size()))) {
        if (register_address == 0x04U || register_address == 0x0fU)
            std::printf("keyboard_probe=read-failed reg=%02x result=%d\n", register_address, read_result);
        return false;
    }

    value = static_cast<std::uint16_t>(bytes[0]) |
            static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[1]) << 8U);
    return true;
}

bool Keyboard::write_register(std::uint8_t register_address, std::uint8_t value,
                              std::uint16_t& response) {
    if (!initialized_) {
        return false;
    }
    const BusLock lock(bus_mutex_);

    const std::array<std::uint8_t, 2> command{register_address, value};
    const int write_result = i2c_write_timeout_us(
        i2c1, board::keyboard_i2c_address, command.data(), command.size(), false,
        transaction_timeout_us);
    if (!transfer_succeeded(write_result, static_cast<int>(command.size()))) {
        return false;
    }

    sleep_ms(response_delay_ms);
    std::array<std::uint8_t, 2> bytes{};
    const int read_result = controller_read_stopped(
        i2c1, board::keyboard_i2c_address, bytes.data(), bytes.size(),
        transaction_timeout_us);
    if (!transfer_succeeded(read_result, static_cast<int>(bytes.size()))) {
        return false;
    }

    response = static_cast<std::uint16_t>(bytes[0]) |
               static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[1]) << 8U);
    return true;
}

}  // namespace calc::hal
