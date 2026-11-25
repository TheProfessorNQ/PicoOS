#include "app/transport_validation.hpp"
#include "app/trampoline.h"
#include <calc/capp_format.h>
#include <hardware/watchdog.h>
#include <pico/time.h>
#include <pico/stdlib.h>
#include <pico/cyw43_arch.h>
#include <array>
#include <cstdio>

namespace calc::app {
namespace {
print::ServiceBackend transport;
std::array<std::uint8_t,4> endpoint;
CalcResult capture_open(void* context, const print::Profile& profile) {
    auto target = profile;
    std::snprintf(target.host.data(),target.host.size(),"%u.%u.%u.%u",
        endpoint[0],endpoint[1],endpoint[2],endpoint[3]);
    target.port=19104;
    return transport.transport_open(context,target);
}
void wait_tick() { watchdog_update(); sleep_ms(5); }
std::uint64_t now() { return time_us_64()/1'000U; }

bool load_endpoint() {
    // Explicitly staged test configuration, never a printer-profile mutation.
    FIL file{};
    if (f_open(&file,"0:/shared/usb-transfer-test/network-endpoint.txt",FA_READ)!=FR_OK) return false;
    // Longest IPv4 text (15) plus CRLF (2), with one extra byte to detect overflow.
    std::array<char,18> text{};UINT count{};
    const auto read=f_read(&file,text.data(),static_cast<UINT>(text.size()),&count);
    const auto close=f_close(&file);
    if(read!=FR_OK || close!=FR_OK || count==0 || count==text.size()) return false;
    while(count && (text[count-1]=='\n' || text[count-1]=='\r')) --count;
    unsigned part{},digits{},value{};
    for(UINT i=0;i<=count;++i) {
        const char c=i==count?'.':text[i];
        if(c=='.') {
            if(!digits || part>=4 || value>255)return false;
            endpoint[part++]=static_cast<std::uint8_t>(value);digits=0;value=0;
        } else {
            if(c<'0'||c>'9'||++digits>3)return false;
            value=value*10U+static_cast<unsigned>(c-'0');
        }
    }
    return part==4 && (endpoint[0]==10 || (endpoint[0]==192 && endpoint[1]==168) ||
        (endpoint[0]==172 && endpoint[1]>=16 && endpoint[1]<=31));
}

CalcResult print_connection(const unsigned port, const bool reset, const bool stall) {
    print::Profile profile{};
    std::snprintf(profile.host.data(),profile.host.size(),"%u.%u.%u.%u",
        endpoint[0],endpoint[1],endpoint[2],endpoint[3]);
    profile.port=static_cast<std::uint16_t>(port);
    auto result=transport.transport_open(transport.context,profile);
    if(result!=CALC_OK)return result;
    const auto start=now();
    do {
        result=transport.transport_status(transport.context);
        if(result!=CALC_ERROR_WOULD_BLOCK)break;
        wait_tick();
    } while(now()-start<12'000);
    std::array<std::uint8_t,512> bytes{};
    for(std::size_t i=0;i<bytes.size();++i)bytes[i]=static_cast<std::uint8_t>(i);
    std::size_t total{};
    while(result==CALC_OK || result==CALC_ERROR_WOULD_BLOCK) {
        if(now()-start>=28'000) {result=CALC_ERROR_INVALID_STATE;break;}
        if(!reset && !stall && total==4096) {
            result=transport.transport_finish(transport.context);
            if(result!=CALC_ERROR_WOULD_BLOCK)break;
        } else {
            std::size_t sent{};
            result=transport.transport_write(transport.context,bytes.data(),bytes.size(),sent);
            total+=sent;
            if(total>2U*1024U*1024U){result=CALC_ERROR_NO_SPACE;break;}
        }
        wait_tick();
    }
    const auto closed=transport.transport_close(transport.context);
    const bool pass=reset ? result==CALC_ERROR_IO : stall ?
        result==CALC_ERROR_TIMEOUT && total>0 && now()-start>=15'000U :
        result==CALC_OK && total==4096 && closed==CALC_OK;
    std::printf("transport_test port=%u kind=%s result=%d bytes=%u elapsed_ms=%llu pass=%u\n",
        port,reset?"reset":stall?"stall":"exact",static_cast<int>(result),static_cast<unsigned>(total),
        static_cast<unsigned long long>(now()-start),static_cast<unsigned>(pass));
    return pass?CALC_OK:CALC_ERROR_IO;
}

CalcResult tcp_echo(const CalcApi* api) {
    if(!api->tcp_stream)return CALC_ERROR_UNSUPPORTED;
    const auto& tcp=*api->tcp_stream;
    CalcTcpStreamOpenRequest request{sizeof(request),0U,{endpoint[0],endpoint[1],endpoint[2],endpoint[3]},19103,0U,5'000U};
    CalcTcpStreamHandle handle{};
    auto result=tcp.open(tcp.context,&request,&handle);
    if(result!=CALC_OK)return result;
    const auto start=now();
    std::array<std::uint8_t,512> bytes{};
    std::size_t sent{},received{};
    while(now()-start<15'000) {
        CalcTcpStreamStatus status{sizeof(status),0U,CALC_OK,0U,0U,0U};
        result=tcp.status(tcp.context,handle,&status);
        if(result!=CALC_OK)break;
        if(status.state==CALC_TCP_STREAM_FAILED){result=status.result;break;}
        if(status.state==CALC_TCP_STREAM_CONNECTED && sent<4096) {
            for(std::size_t i=0;i<bytes.size();++i)bytes[i]=static_cast<std::uint8_t>(sent+i);
            std::size_t count{};
            result=tcp.write(tcp.context,handle,bytes.data(),
                sent+bytes.size()>4096 ? 4096-sent : bytes.size(),&count);
            if(result!=CALC_OK && result!=CALC_ERROR_WOULD_BLOCK)break;
            sent+=count;
        }
        std::size_t count{};
        result=tcp.read(tcp.context,handle,bytes.data(),bytes.size(),&count);
        if(result!=CALC_OK && result!=CALC_ERROR_WOULD_BLOCK)break;
        for(std::size_t i=0;i<count;++i)
            if(bytes[i]!=static_cast<std::uint8_t>(received+i)){result=CALC_ERROR_IO;break;}
        if(result==CALC_ERROR_IO)break;
        received+=count;
        if(sent==4096 && received==4096){result=CALC_OK;break;}
        wait_tick();
    }
    const auto closed=tcp.close(tcp.context,handle);
    const bool pass=result==CALC_OK && sent==4096 && received==4096 && closed==CALC_OK;
    std::printf("transport_test tcp_echo sent=%u received=%u result=%d pass=%u\n",
        static_cast<unsigned>(sent),static_cast<unsigned>(received),static_cast<int>(result),static_cast<unsigned>(pass));
    return pass?CALC_OK:CALC_ERROR_IO;
}
CalcResult transport_entry(const CalcApi* api,const CalcLaunchInfo*) {
    if(print_connection(19100,false,false)!=CALC_OK)return CALC_ERROR_IO;
    if(print_connection(19101,true,false)!=CALC_OK)return CALC_ERROR_IO;
    if(print_connection(19102,false,true)!=CALC_OK)return CALC_ERROR_IO;
    if(print_connection(19100,false,false)!=CALC_OK)return CALC_ERROR_IO;
    return tcp_echo(api);
}
}
CalcResult prepare_print_capture(WifiPrintBackend& backend,print::ServiceBackend& callbacks) {
    if(!load_endpoint())return CALC_ERROR_INVALID_ARGUMENT;
    transport=backend.callbacks();
    callbacks=transport;
    callbacks.transport_open=capture_open;
    return CALC_OK;
}
CalcResult run_transport_validation(WifiPrintBackend& backend,const CalcApi* api,
                                   const bool disable_power_save) {
    if(!load_endpoint())return CALC_ERROR_INVALID_ARGUMENT;
    std::uint32_t previous_pm{};
    std::int32_t rssi{};
    cyw43_arch_lwip_begin();
    const auto pm_result=cyw43_wifi_get_pm(&cyw43_state,&previous_pm);
    const auto rssi_result=cyw43_wifi_get_rssi(&cyw43_state,&rssi);
    const auto changed=pm_result==0 && disable_power_save ?
        cyw43_wifi_pm(&cyw43_state,CYW43_NONE_PM) : 0;
    cyw43_arch_lwip_end();
    std::printf("transport_radio previous_pm=%lu fast=%u rssi=%ld rssi_result=%d\n",
        static_cast<unsigned long>(previous_pm),static_cast<unsigned>(disable_power_save),
        static_cast<long>(rssi),rssi_result);
    if(pm_result!=0)return CALC_ERROR_IO;
    if(changed!=0){
        cyw43_arch_lwip_begin();
        static_cast<void>(cyw43_wifi_pm(&cyw43_state,previous_pm));
        cyw43_arch_lwip_end();
        return CALC_ERROR_IO;
    }
    transport=backend.callbacks();
    const PicoOsAppCall call{
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&transport_entry)),
        CALC_CAPP_APP_RAM_LIMIT_V0-16'384U,CALC_CAPP_APP_RAM_LIMIT_V0,api,nullptr};
    const auto result=picoos_call_with_stack(&call);
    static_cast<void>(transport.transport_close(transport.context));
    transport={};
    if(disable_power_save){
        cyw43_arch_lwip_begin();
        const auto restored=cyw43_wifi_pm(&cyw43_state,previous_pm);
        cyw43_arch_lwip_end();
        std::printf("transport_radio restore_result=%d\n",restored);
        if(restored!=0)return CALC_ERROR_IO;
    }
    return result;
}
}
