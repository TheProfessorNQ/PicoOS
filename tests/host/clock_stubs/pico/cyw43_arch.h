#pragma once
#include <cstdint>
struct Cyw43State;
extern Cyw43State cyw43_state;
constexpr int CYW43_ITF_STA=0, CYW43_LINK_UP=3;
constexpr std::uint32_t CYW43_AUTH_OPEN=0, CYW43_AUTH_WPA2_MIXED_PSK=1;
void cyw43_arch_lwip_begin();
void cyw43_arch_lwip_end();
void cyw43_arch_enable_sta_mode();
void cyw43_arch_disable_sta_mode();
int cyw43_arch_wifi_connect_async(const char*,const char*,std::uint32_t);
int cyw43_tcpip_link_status(Cyw43State*,int);
int cyw43_wifi_leave(Cyw43State*,int);
struct cyw43_wifi_scan_options_t {};
struct cyw43_ev_scan_result_t {
    std::uint8_t ssid_len{};
    std::uint8_t ssid[32]{};
    std::int16_t rssi{};
    std::uint8_t auth_mode{};
};
int cyw43_wifi_scan(Cyw43State*,cyw43_wifi_scan_options_t*,void*,int(*)(void*,const cyw43_ev_scan_result_t*));
bool cyw43_wifi_scan_active(Cyw43State*);
