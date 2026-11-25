#pragma once
#include "app/shutdown_transaction.hpp"
#include "app/network_maintenance.hpp"
#include "app/network_worker.hpp"
#include "app/services.hpp"
#include "app/files.hpp"
#include "app/settings_store.hpp"
#include "app/smb_client.hpp"
#include "app/usb_transfer.hpp"
#include "app/bluetooth.hpp"
#include "hal/storage.hpp"
#include "hal/status_led.hpp"
#include <hardware/watchdog.h>
#include <pico/time.h>
#include <cstdio>

namespace calc::app {
// Foreground handoff after an app has cooperatively returned. Settings worker
// contexts stay alive while cancellation joins them. This loop is the barrier: no
// launch, USB file dispatch, settings write or Ethernet maintenance can run
// until rollback completes. It never suspends/kills a worker holding a lock.
struct LauncherShutdown {
    hal::Keyboard& keyboard;
    hal::Storage& storage;
    SettingsStore& store;
    settings::Values& values;
    Services& services;
    Files& files;
    NetworkMaintenance& maintenance;
    NetworkWorker& worker;
    usb_transfer::Session& usb;
    bluetooth::Manager& bluetooth;
    SmbClient& smb;
    bool storage_ready, background;
    bool bluetooth_was_enabled{};
    hal::Display* display{};
    hal::StatusLed* status_led{};
    void* ui_context{};
    void (*drain_ui)(void*){};
    std::uint64_t clock_sync_deadline{};

    bool confirm(hal::Display& lcd) {
        display=&lcd;
        bool available=keyboard.soft_off_available();
        lcd.clear(hal::colors::black);
        lcd.draw_text(16,30,"SHUT DOWN",hal::colors::brand_orange,hal::colors::black,2);
        const auto draw_availability=[&] {
        lcd.fill_rectangle(12,80,296,52,hal::colors::black);
        lcd.draw_text(16,85,available ? "CLOSE WORK AND POWER OFF?" : "CONTROLLER POWER NOT READY",
                      hal::colors::white,hal::colors::black,1);
        lcd.draw_text(16,115,available ? "ENTER: SHUT DOWN   ESC: CANCEL" : "ESC: RETURN",
                      hal::colors::muted,hal::colors::black,1);
        };
        draw_availability();
        auto next_check=time_us_64()+500'000U;
        for (;;) {
            watchdog_update();
            if(!background)maintenance.poll();
            if(time_us_64()>=next_check) {
                const bool ready=keyboard.soft_off_available();
                if(ready!=available){available=ready;draw_availability();}
                next_check=time_us_64()+500'000U;
            }
            hal::KeyEvent key{};
            if(keyboard.poll(key) && key.state==hal::KeyState::pressed){
                if(key.code==input::raw_escape)return false;
                if(available && key.code==input::raw_enter)return true;
            }
            sleep_ms(10);
        }
    }

    ShutdownStage run(std::uint32_t test_token, std::uint32_t test_sequence) {
        ShutdownHooks hooks{this,
            [](void* p) { auto& s=*static_cast<LauncherShutdown*>(p);
                if(!s.usb.cancel()) return false;
                s.worker.cancel();
                s.bluetooth_was_enabled=s.bluetooth.activation_enabled();
                return true; },
            [](void* p) { auto& s=*static_cast<LauncherShutdown*>(p);
                if(s.worker.busy()) {
                    if(s.drain_ui)s.drain_ui(s.ui_context);
                    if(!s.background)s.maintenance.poll();
                    return ShutdownDrain::pending;
                }
                // Let the normal maintenance owner finish a just-entered time
                // before pausing it. Never write the RTC from two tasks.
                if(s.clock_sync_deadline==0)s.clock_sync_deadline=time_us_64()+3'000'000U;
                if(s.maintenance.clock_sync_pending() && time_us_64()<s.clock_sync_deadline) {
                    if(!s.background)s.maintenance.poll();
                    return ShutdownDrain::pending;
                }
                s.maintenance.request_pause();
                if(!s.background) s.maintenance.poll();
                return s.maintenance.paused() && !s.worker.busy() ? ShutdownDrain::complete : ShutdownDrain::pending; },
            [](void* p) { auto& s=*static_cast<LauncherShutdown*>(p);
                // If readback failed or a final network update raced the join,
                // return safely before file closure/unmount or power commit.
                if(s.maintenance.clock_sync_pending()) {
                    std::printf("shutdown=clock-sync-not-confirmed\n");
                    return false;
                }
                return !s.storage_ready || s.store.save(s.values); },
            [](void* p) { auto& s=*static_cast<LauncherShutdown*>(p);
                if(!s.services.restore_after_application() || s.files.end()!=CALC_OK) return false;
                s.smb.disconnect(); s.bluetooth.shutdown(); return true; },
            [](void* p) { auto& s=*static_cast<LauncherShutdown*>(p);
                return !s.storage_ready || s.storage.synchronize_and_unmount(true); },
            [](void* p) { auto& s=*static_cast<LauncherShutdown*>(p);
                return !s.storage_ready || s.storage.initialize()==hal::StorageStatus::ready; },
            [](void* p) { auto& s=*static_cast<LauncherShutdown*>(p);
                if(s.bluetooth_was_enabled && !s.bluetooth.activation_enabled())
                    static_cast<void>(s.bluetooth.initialize(true,true));
                s.maintenance.resume(); }};
        ShutdownTransaction transaction(keyboard,hooks);
        if(!transaction.start(true,time_us_64()/1000U)) return ShutdownStage::failed;
        auto previous=ShutdownStage::idle;
#if defined(PICOOS_CONTROLLER_UPDATE)
        std::uint64_t next_power_trace{};
#endif
        for (;;) {
            watchdog_update();
            transaction.poll(time_us_64()/1000U);
            const auto stage=transaction.stage();
            if(stage!=previous) {
                if(stage==ShutdownStage::committed && status_led)status_led->suspend(true);
                std::printf("shutdown_stage=%u\n",static_cast<unsigned>(stage)); previous=stage;
                if(display){
                    const char* text=stage==ShutdownStage::draining ? "FINISHING CURRENT WORK..."
                        : stage==ShutdownStage::saving ? "SAVING SETTINGS..."
                        : stage==ShutdownStage::closing ? "CLOSING FILES AND CONNECTIONS..."
                        : stage==ShutdownStage::unmounting ? "SYNCHRONIZING SD CARD..."
                        : stage==ShutdownStage::committed ? "POWERING OFF - PRESS POWER TO WAKE"
                        : stage==ShutdownStage::recovery_required ? "RECOVERY REQUIRED - RESTART DEVICE"
                        : "PREPARING POWER CONTROL...";
                    display->fill_rectangle(12,155,296,40,hal::colors::black);
                    display->draw_text(16,165,text,hal::colors::white,hal::colors::black,1);
                }
                if(stage==ShutdownStage::committed || stage==ShutdownStage::recovery_required)
                    std::printf("\n@PTEST1 %08lx %lu DONE %s\n",
                        static_cast<unsigned long>(test_token),static_cast<unsigned long>(test_sequence),
                        stage==ShutdownStage::committed ? "POWER COMMIT ACKNOWLEDGED" : "SHUTDOWN RECOVERY REQUIRED");
            }
            if(stage==ShutdownStage::failed || stage==ShutdownStage::cancelled) return stage;
            // USB can continue to power the Pico after EN falls. Stay quiescent
            // until the controller positively reports a button wake, then boot
            // normally rather than resuming stale app/radio/storage state.
#if defined(PICOOS_CONTROLLER_UPDATE)
            if ((stage==ShutdownStage::committed || stage==ShutdownStage::recovery_required) && time_us_64()>=next_power_trace) {
                keyboard.trace_controller_power(); next_power_trace=time_us_64()+2'000'000U;
            }
#endif
            if(stage==ShutdownStage::committed && keyboard.power_running()) {
                watchdog_reboot(0,0,10); for(;;) tight_loop_contents();
            }
            // An uncertain COMMIT or failed close/sync deliberately remains
            // blocked. No new file work is allowed on an uncertain power rail.
            sleep_ms(20);
        }
    }
};
}
