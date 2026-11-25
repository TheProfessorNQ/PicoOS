#ifndef CALC_FIRMWARE_NETWORK_MAINTENANCE_HPP
#define CALC_FIRMWARE_NETWORK_MAINTENANCE_HPP

#include "app/network_time.hpp"
#include "app/wall_clock.hpp"
#include "hal/keyboard.hpp"
#include "app/quiescence.hpp"
#include <FreeRTOS.h>
#include <task.h>
#include <cstddef>

namespace calc::app {
// Resident lifetime. Owns NetworkTime::poll exclusively after start succeeds.
// Never feeds the watchdog: foreground stalls must still trigger recovery.
class NetworkMaintenance final {
public:
    NetworkMaintenance(NetworkTime& network, WallClock& clock, hal::Keyboard& keyboard)
        : network_(network), clock_(clock), keyboard_(keyboard) {}
    [[nodiscard]] bool start() {
        if (task_ != nullptr) return true;
        return xTaskCreate(run, "net-maint", 768U, this, tskIDLE_PRIORITY + 1U,
                           &task_) == pdPASS;
    }
    [[nodiscard]] std::size_t stack_free_bytes() const {
        return task_ == nullptr ? 0U : uxTaskGetStackHighWaterMark(task_) * sizeof(StackType_t);
    }
    void poll() {
        if (!quiescence_.enter()) return;
        network_.poll();
        clock_.sync_controller({&keyboard_,
            [](void* c, picoos::stm32::HardwareRtcSnapshot& value) {
                return static_cast<hal::Keyboard*>(c)->read_rtc(value);
            }, [](void* c, std::uint32_t seconds) { return static_cast<hal::Keyboard*>(c)->set_rtc(seconds); }});
        quiescence_.leave();
    }
    // Cooperative join: acknowledgement is published only after the previous
    // poll has returned. Never suspend a task while it owns CYW43/I2C locks.
    void request_pause() { quiescence_.request(); }
    bool paused() const { return quiescence_.paused(); }
    bool clock_sync_pending() { return clock_.controller_sync_pending(); }
    void resume() { quiescence_.resume(); }
    void cancel_pause() { quiescence_.cancel_pause(); }
private:
    static void run(void* context) {
        auto& self = *static_cast<NetworkMaintenance*>(context);
        for (;;) {
            self.poll();
            vTaskDelay(pdMS_TO_TICKS(250U));
        }
    }
    NetworkTime& network_;
    WallClock& clock_;
    hal::Keyboard& keyboard_;
    TaskHandle_t task_{};
    Quiescence quiescence_;
};
}
#endif
