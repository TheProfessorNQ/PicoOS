#include "aligned_w5500_test_wire.hpp"
#include "app/w5500_backend.hpp"
#include <pico/stdlib.h>
using calc::test::Wire;
using calc::test::require;
namespace calc::app {
WiredSettingsLoadResult load_wired_configuration(network::w5500::NetworkConfiguration&, const char*, network::IpSettings*) {
    return {WiredSettingsLoadStatus::missing,{}};
}
}
int main() {
    using namespace calc;
    Wire wire;Wire::instance=&wire;
    expansion_stub::gpio_written=Wire::select;expansion_stub::spi_byte=Wire::byte;
    expansion_stub::allow_pio=true;expansion_stub::complete_burst=true;expansion_stub::stream_loopback=true;
    auto& bus=hal::expansion_bus();
    hal::AlignedW5500Spi spi;
    app::W5500Backend backend(spi);
    const network::w5500::NetworkConfiguration config{{2,0x50,0xc2,0,0,1},
        {192,168,50,2},{255,255,255,0},{192,168,50,1}};
    require(backend.initialize(config)==CALC_ERROR_PROFILE_RESTRICTION && expansion_stub::count==0 &&
        backend.api()==nullptr && backend.restore_after_application()==CALC_OK,
        "unknown profile keeps real resident backend inert");
    require(bus.configure(expansion::Profile::aligned_memory_w5500)==CALC_OK &&
        bus.acquire(expansion::Client::memory,wire.memory)==CALC_OK,"host-only aligned profile");
    wire.check_operation=true;
    const auto initial_resets=expansion_stub::reset_low_waits;
    require(backend.initialize(config,1'000'000U,true)==CALC_OK && backend.available() &&
        expansion_stub::reset_low_waits==initial_resets+1,"resident explicitly resets GP28 and initializes under operation ownership");
    const auto* api=backend.api();
    CalcTcpStreamOpenRequest request{sizeof(request),0,{192,168,50,1},22,0,1000};
    CalcTcpStreamHandle handle{};
    expansion::Ticket turn{};
    require(bus.begin(wire.memory,turn)==CALC_OK,"memory occupies bus");
    const auto frames=wire.frames;
    require(api->open(api->context,&request,&handle)==CALC_ERROR_WOULD_BLOCK && handle==0 && wire.frames==frames,
        "pre-operation busy is retryable with no socket mutation");
    require(backend.shutdown()==CALC_ERROR_WOULD_BLOCK && spi.initialized() && wire.frames==frames,
        "busy shutdown retains owner without I/O");
    require(bus.end(turn)==CALC_OK && api->open(api->context,&request,&handle)==CALC_OK,"retry opens normally");
    wire.chip.establish();
    CalcTcpStreamStatus status{sizeof(status)};
    require(api->status(api->context,handle,&status)==CALC_OK && status.state==CALC_TCP_STREAM_CONNECTED,
        "resident API reaches connected state");
    std::array<std::uint8_t,8> tx{1,7,3,9,5,11,13,15},rx{};
    std::size_t sent{},received{};
    require(api->write(api->context,handle,tx.data(),tx.size(),&sent)==CALC_OK && sent==tx.size(),"resident write");
    wire.chip.supply_rx(tx);
    require(api->read(api->context,handle,rx.data(),rx.size(),&received)==CALC_OK && received==rx.size() && rx==tx,"resident read");
    // A physical FIFO failure is fatal, not a replayable busy result.
    expansion_stub::stream_fail_after=2;
    sent=99;
    require(api->write(api->context,handle,tx.data(),tx.size(),&sent)==CALC_ERROR_TIMEOUT && sent==0 &&
        !backend.available() && backend.api()==nullptr && spi.initialized(),"transport failure quarantines endpoint but retains resources");
    const auto failed_frames=wire.frames;
    require(api->status(api->context,handle,&status)==CALC_OK && status.state==CALC_TCP_STREAM_FAILED &&
        status.result==CALC_ERROR_TIMEOUT && wire.frames==failed_frames,"cached failure status needs no SPI traffic");
    require(backend.restore_after_application()==CALC_ERROR_IO && backend.shutdown()==CALC_ERROR_IO && spi.initialized(),
        "normal cleanup does not silently reset or release quarantined module");
    require(api->status(api->context,handle,&status)==CALC_OK && status.result==CALC_ERROR_TIMEOUT && wire.frames==failed_frames,
        "cleanup retries preserve original cached transport failure");
    require(bus.begin(wire.memory,turn)==CALC_OK,"memory remains usable while Ethernet awaits explicit recovery");
    const auto resets=expansion_stub::reset_low_waits;
    require(backend.recover()==CALC_ERROR_RESOURCE_BUSY && expansion_stub::reset_low_waits==resets,
        "explicit recovery cannot steal memory transaction");
    require(bus.end(turn)==CALC_OK,"memory releases recovery turn");
    expansion_stub::stream_fail_after=~0U;
    require(backend.recover()==CALC_OK && !spi.initialized() && !backend.available(),
        "explicit GP28 recovery cleans module and resources without auto-reconnecting");
    require(backend.initialize(config)==CALC_OK && backend.available(),"explicit reinitialize after recovery");
    const auto stale=handle;
    require(api->open(api->context,&request,&handle)==CALC_OK && handle!=stale,"fresh handle after recovery");
    require(api->status(api->context,stale,&status)==CALC_ERROR_INVALID_ARGUMENT,"stale failed handle rejected");
    require(backend.restore_after_application()==CALC_OK && backend.available() &&
        api->status(api->context,handle,&status)==CALC_ERROR_INVALID_ARGUMENT,"foreground cleanup reclaims stream while retaining configured module");
    const auto* udp=backend.udp_api();CalcUdpHandle datagram{};
    CalcUdpInterface info{};info.struct_size=sizeof(info);
    require(udp->query(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,&info)==CALC_OK && info.linked && info.configured,"UDP explicit interface query");
    require(bus.begin(wire.memory,turn)==CALC_OK,"contend UDP open");
    require(udp->open(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,67,&datagram)==CALC_ERROR_WOULD_BLOCK && !datagram,"busy UDP open leaves no allocation");
    require(bus.end(turn)==CALC_OK && udp->open(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,67,&datagram)==CALC_OK,"UDP retry opens");
    const CalcUdpEndpoint peer{{255,255,255,255},68,0};
    require(bus.begin(wire.memory,turn)==CALC_OK && udp->send(udp->context,datagram,&peer,tx.data(),8)==CALC_ERROR_WOULD_BLOCK,"busy UDP send preserves session");
    require(bus.end(turn)==CALC_OK && udp->send(udp->context,datagram,&peer,tx.data(),8)==CALC_OK,"UDP send retries without reopening");
    wire.chip.supply_udp(tx);CalcUdpEndpoint source{};std::uint32_t bytes{};
    require(udp->receive(udp->context,datagram,&source,rx.data(),8,&bytes)==CALC_OK && bytes==8 && rx==tx,"resident UDP receive");
    const auto old_udp=datagram;
    require(backend.abandon_open()==CALC_OK,
        "failed TCP-open cleanup is separate from foreground app cleanup");
    wire.chip.supply_udp(tx);
    require(udp->receive(udp->context,datagram,&source,rx.data(),8,&bytes)==CALC_OK && bytes==8 && rx==tx,
        "TCP fallback cleanup preserves an app-owned Ethernet UDP socket");
    require(backend.restore_after_application()==CALC_OK && udp->send(udp->context,old_udp,&peer,tx.data(),8)==CALC_ERROR_INVALID_ARGUMENT,"exit revokes UDP handle");
    require(udp->open(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,67,&datagram)==CALC_OK && datagram!=old_udp,"new UDP generation");
    wire.chip.set_link(false);
    require(udp->send(udp->context,datagram,&peer,tx.data(),8)==CALC_ERROR_INVALID_STATE,"link loss revokes UDP");
    wire.chip.set_link(true);
    require(udp->send(udp->context,datagram,&peer,tx.data(),8)==CALC_ERROR_INVALID_ARGUMENT,"link recovery does not replay old session");
    require(backend.initialize(config,1'000'000U,false,network::EthernetLinkMode::fixed10_half,{192,168,50,9})==CALC_OK,"static DNS supplied");
    require(backend.resolve_begin("host.example",5000,0x1a2b1234)==CALC_OK,"Ethernet DNS begin");
    std::array<std::uint8_t,4> resolved{};
    require(backend.resolve_poll(resolved.data())==CALC_ERROR_WOULD_BLOCK,"Ethernet DNS sent through owned UDP");
    std::array<std::uint8_t,512> reply{};
    auto size=network::dns::query("host.example",0x1234,reply);
    reply[2]=0x81;reply[3]=0x80;reply[7]=1;
    const std::uint8_t answer[]{0xc0,12,0,1,0,1,0,0,0,60,0,4,192,168,50,10};
    std::copy(std::begin(answer),std::end(answer),reply.begin()+size);size+=sizeof(answer);
    wire.chip.supply_udp(std::span(reply).first(size),2044,{192,168,50,9},53);
    require(backend.resolve_poll(resolved.data())==CALC_OK&&resolved[3]==10,"actual W5500 DNS reply crosses RX ring boundary");
    require(backend.resolve_cancel()==CALC_OK,"DNS releases socket");
    require(udp->open(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,67,&datagram)==CALC_OK,"app UDP reacquires socket after DNS");
    require(backend.resolve_begin("host.example",5000,1234)==CALC_OK && backend.resolve_poll(resolved.data())==CALC_ERROR_RESOURCE_BUSY,"DNS cannot steal BOOTP socket");
    require(backend.resolve_cancel()==CALC_OK && udp->send(udp->context,datagram,&peer,tx.data(),8)==CALC_OK,"failed DNS cleanup preserves app UDP owner");
    require(backend.standby(true)==CALC_OK && (wire.chip.block(0)[0x2e]&0xf8)==0xf0 && spi.initialized(),
        "standby powers down PHY while retaining SPI ownership");
    require(udp->send(udp->context,datagram,&peer,tx.data(),8)==CALC_ERROR_INVALID_ARGUMENT,
        "sleep retires prior UDP handle");
    require(backend.standby(false)==CALC_OK && (wire.chip.block(0)[0x2e]&0xf8)==0xc0 && backend.available(),
        "wake restores static configured backend at 10-half");
    require(backend.shutdown()==CALC_OK && !spi.initialized() && bus.release(wire.memory)==CALC_OK &&
        expansion_stub::allocated_sms==0U && !expansion_stub::overlapping_sms,"complete resident cleanup releases resources");
    std::cout<<"Actual aligned resident W5500 backend lifecycle/contended API/failure/recovery tests passed\n";
}
