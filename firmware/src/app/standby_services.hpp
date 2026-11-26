#pragma once
#include "app/audio.hpp"
#include "app/bluetooth.hpp"
#include "app/network_time.hpp"
#include "app/local_datagrams.hpp"
#include "app/network_maintenance.hpp"
#include "app/network_worker.hpp"
#include "app/tcp_router.hpp"
#include "app/smb_client.hpp"
#include "app/w5500_backend.hpp"
#include "hal/standby.hpp"
#include <pico/cyw43_arch.h>
#include <hardware/pio.h>
#include <cstdio>

namespace calc::app {
// Foreground-only. Never closes app files, exits the app, or resets its RAM.
struct StandbyServices {
    NetworkTime& wifi;
    NetworkWorker& worker;
    TcpRouter& tcp;
    W5500Backend& ethernet;
    bluetooth::Manager& bluetooth;
    SmbClient& smb;
    Audio& audio;
    NetworkMaintenance& maintenance;
    LocalDatagrams& datagrams;
    bool radio_available{};
    bool started{}, ethernet_ok{}, tcp_ok{}, quiesced{}, pico_usb_absent{};
    void begin() {
        started=false;
        quiesced=false;
        pico_usb_absent=false;
        audio.stop_now();
    }
    bool poll() {
        if(quiesced)return true;
        // A paused foreground may own a worker's result. 'ready' is finished,
        // although busy() stays true until that app collects the result.
        if(worker.running())return false;
        if(!started) {
            tcp_ok=tcp.suspend()==CALC_OK;
            if(!tcp_ok)return false; // Keep ownership and retry checked close.
            if(datagrams.reset_udp()!=CALC_OK)return false;
            smb.disconnect();
            ethernet_ok=ethernet.standby(true)==CALC_OK;
            bluetooth.standby(true);
            wifi.request_standby(true);
            started=true;
        }
        bluetooth.poll();
        if(!ethernet_ok || !wifi.standby_ready() || !bluetooth.standby_ready())return false;
        maintenance.request_pause();
        if(!maintenance.paused())return false;
        if(radio_available) {
            // The SDK's chip-level teardown resets WL_REG_ON and bt_loaded,
            // retaining the async context and BTstack/lwIP service owners.
            bool vbus=true;
            cyw43_arch_lwip_begin();
            pico_usb_absent=cyw43_gpio_get(&cyw43_state,CYW43_WL_GPIO_VBUS_PIN,&vbus)==0 && !vbus;
            // In SDK 2.3.1 the SPI driver's last read may leave its state
            // machine enabled. Its deinit releases the claim and program.
            // Disable only machines released by this particular teardown.
            uint32_t enabled[NUM_PIOS]{};
            for (uint i=0; i<NUM_PIOS; ++i) {
                PIO pio=pio_get_instance(i);
                for(uint sm=0; sm<NUM_PIO_STATE_MACHINES; ++sm) {
                    if(pio_sm_is_claimed(pio,sm)) enabled[i] |= pio->ctrl & (1U<<sm);
                }
            }
            cyw43_deinit(&cyw43_state);
            for(uint i=0; i<NUM_PIOS; ++i) {
                PIO pio=pio_get_instance(i);
                for(uint sm=0; sm<NUM_PIO_STATE_MACHINES; ++sm) {
                    if((enabled[i] & (1U<<sm)) && !pio_sm_is_claimed(pio,sm))
                        pio_sm_set_enabled(pio,sm,false);
                }
            }
            cyw43_arch_lwip_end();
        }
        quiesced=true;
        return true;
    }
    void end() {
        if(!started)return;
        const auto wired=ethernet.standby(false);
        bluetooth.standby(false);
        wifi.request_standby(false);
        maintenance.cancel_pause();
        ethernet_ok=false;
        std::printf("standby_services resume wired=%d\n",static_cast<int>(wired));
        started=false;
    }
};
}
