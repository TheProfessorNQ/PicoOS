#pragma once
#include "app/network_maintenance.hpp"
#include "app/usb_keyboard.hpp"
#include "app/usb_transfer.hpp"
#include "app/standby_services.hpp"
#include "hal/display.hpp"
#include "hal/status_led.hpp"
#include <calc/power_model.hpp>
#include <calc/settings.hpp>
#include <hardware/watchdog.h>
#include <cstdio>

namespace calc::app {
// Foreground service-boundary pause, not RTOS task suspension or power-off.
// The app's stack, heap, handles and LCD contents stay in place. Background
// transports can finish/timeout normally; no filesystem or launch cleanup runs.
struct ForegroundSuspend {
    hal::Keyboard& keyboard;
    settings::Values& settings;
    power::IdleBacklight& idle;
    NetworkMaintenance& maintenance;
    bool& background;
    usb_transfer::Session& transfer;
    void* extra_context{};
    void (*quiet_outputs)(void*){};
    void (*extra_poll)(void*){};
    hal::Display* display{};
    StandbyServices* standby{};
    hal::StatusLed* status_led{};
    unsigned completed_cycles{}, last_sleep_slices{}, last_fallback_slices{}, service_waits{};
    hal::StandbySleepStats sleep_stats{};

    bool ready() const { return !transfer.active() && !transfer.cleanup_pending(); }

    void run() {
        if (!keyboard.suspend_ui_available()) return;
        usb_keyboard_suspend();
        if (quiet_outputs) quiet_outputs(extra_context);
        keyboard.suspend_input(true);
        if (!keyboard.set_suspend_lighting(true,settings.lcd_brightness,settings.brightness)) {
            keyboard.suspend_input(false);
            std::printf("foreground_suspend=lighting-failed\n");
            return;
        }
        if(status_led)status_led->suspend(true);
        if(display)display->standby(true);
        if(standby)standby->begin();
        std::printf("foreground_suspend=paused\n");
        unsigned sleep_slices=0, fallback_slices=0;
        bool parked=false;
        bool usb_detached=false;
        hal::DormantClock clock{};
        for (;;) {
            watchdog_update();
            if (!background) maintenance.poll();
            if (extra_poll && !(standby && standby->quiesced)) extra_poll(extra_context);
            keyboard.poll_suspended_input();
            if (keyboard.take_power_request() || !keyboard.suspend_ui_available()) break;
            const bool ready=standby && standby->poll();
            if(!ready)++service_waits;
            if(ready && !parked) { keyboard.park_polling(true);parked=true; }
            const bool battery_sleep=ready && standby->pico_usb_absent && keyboard.standby_on_battery();
            if(battery_sleep && !usb_detached)usb_detached=hal::detach_idle_usb();
            if(ready && hal::standby_sleep_slice(100,sleep_stats,battery_sleep && usb_detached ? &clock : nullptr))++sleep_slices;
            else { ++fallback_slices;sleep_ms(20); }
        }
        hal::end_dormant_clock(clock);
        if(usb_detached)hal::reconnect_standby_usb(); // Enumerate a cable inserted while clocks stopped.
        if(parked)keyboard.park_polling(false);
        if(standby)standby->end();
        if(display)display->standby(false);
        bool restored=false;
        const auto restore_deadline=time_us_64()+3'000'000U;
        do {
            restored=keyboard.set_suspend_lighting(false,settings.lcd_brightness,settings.brightness);
            if (restored) break;
            watchdog_update();keyboard.poll_suspended_input();sleep_ms(20);
        } while(time_us_64()<restore_deadline);
        idle.configure(settings.dim_timeout_seconds,time_us_64()/1000U);
        keyboard.suspend_input(false);
        if(status_led)status_led->suspend(false);
        ++completed_cycles;
        last_sleep_slices=sleep_slices;
        last_fallback_slices=fallback_slices;
        std::printf("foreground_suspend=resumed lights=%s\n",restored ? "ready" : "failed");
        std::printf("standby slices=%u fallback=%u\n",sleep_slices,fallback_slices);
    }
};
}
