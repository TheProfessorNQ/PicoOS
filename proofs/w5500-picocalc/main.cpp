#include "hal/aligned_w5500_spi.hpp"
#include "hal/expansion_bus.hpp"
#include <hardware/watchdog.h>
#include <pico/stdlib.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <algorithm>

namespace {
calc::hal::AlignedW5500Spi spi;

template<class F> CalcResult bus_call(F call) {
    auto result=spi.begin_operation();
    if(result!=CALC_OK) return result;
    result=call();
    const auto ended=spi.end_operation();
    return result==CALC_OK ? ended : result;
}

void tcp_probe() {
    namespace net=calc::network::w5500;
    auto result=calc::hal::expansion_bus().configure(calc::expansion::Profile::aligned_memory_w5500);
    if(result==CALC_OK) result=spi.initialize(1'000'000);
    if(result==CALC_OK) result=spi.hard_reset();
    // Match the resident owner's lifetime: retain the source-port sequence
    // between requests rather than reusing the same TCP four-tuple immediately.
    static net::Device device(spi.interface());
    static net::TcpStream tcp(device,{nullptr,[](void*) -> std::uint64_t {return time_us_64()/1000;}});
    if(result==CALC_OK) result=bus_call([&]{return device.probe();});
    const net::NetworkConfiguration config{{2,0x50,0x49,0x43,0x4f,0x53},
        {192,168,50,2},{255,255,255,0},{0,0,0,0}};
    if(result==CALC_OK) result=bus_call([&]{return tcp.initialize(config);});
    const auto deadline=time_us_64()+60'000'000;
    bool link=false;
    std::uint64_t linked_since{};
    bool settled=false;
    while(result==CALC_OK && !settled && time_us_64()<deadline) {
        result=bus_call([&]{return device.link_up(link);});
        if(!link) linked_since=0;
        else if(!linked_since) linked_since=time_us_64();
        settled=link && time_us_64()-linked_since>=2'000'000;
        watchdog_update(); sleep_ms(10);
    }
    if(result==CALC_OK && !settled) result=CALC_ERROR_TIMEOUT;
    std::printf("W5500P TCP_LINK result=%d link=%u hz=%lu\n",static_cast<int>(result),link,
        static_cast<unsigned long>(spi.actual_clock_hz())); stdio_flush();
    CalcTcpStreamOpenRequest request{};
    request.struct_size=sizeof(request); request.port=19000; request.timeout_milliseconds=5000;
    request.ipv4_address[0]=192; request.ipv4_address[1]=168; request.ipv4_address[2]=50; request.ipv4_address[3]=1;
    CalcTcpStreamHandle handle{};
    if(result==CALC_OK) result=bus_call([&]{return tcp.open(request,handle);});
    bool connected=false;
    while(result==CALC_OK && !connected && time_us_64()<deadline) {
        CalcTcpStreamStatus status{}; status.struct_size=sizeof(status);
        result=bus_call([&]{return tcp.status(handle,status);});
        connected=status.state==CALC_TCP_STREAM_CONNECTED;
        if(result==CALC_OK && (status.state==CALC_TCP_STREAM_FAILED || status.state==CALC_TCP_STREAM_PEER_CLOSED))
            result=status.result==CALC_OK ? static_cast<CalcResult>(CALC_ERROR_IO) : status.result;
        watchdog_update(); sleep_ms(2);
    }
    if(result==CALC_OK && !connected) result=CALC_ERROR_TIMEOUT;
    std::printf("W5500P TCP_CONNECT result=%d\n",static_cast<int>(result)); stdio_flush();
    constexpr std::size_t total=65537;
    std::array<std::uint8_t,512> tx{};
    std::array<std::uint8_t,73> rx{};
    std::size_t completed{};
    while(result==CALC_OK && completed<total && time_us_64()<deadline) {
        const auto count=std::min(tx.size(),total-completed);
        for(std::size_t i=0;i<count;++i) tx[i]=static_cast<std::uint8_t>((completed+i)*73+19);
        std::size_t written{};
        do {
            result=bus_call([&]{return tcp.write(handle,tx.data(),count,written);});
            watchdog_update(); sleep_ms(2);
        } while(result==CALC_ERROR_WOULD_BLOCK && time_us_64()<deadline);
        if(result!=CALC_OK) break;
        if(written!=count) {result=CALC_ERROR_IO;break;}
        std::size_t got{};
        while(got<count && time_us_64()<deadline) {
            std::size_t received{};
            result=bus_call([&]{return tcp.read(handle,rx.data(),std::min(rx.size(),count-got),received);});
            watchdog_update();
            if(result==CALC_ERROR_WOULD_BLOCK) {result=CALC_OK;sleep_ms(2);continue;}
            if(result!=CALC_OK) break;
            for(std::size_t i=0;i<received;++i)
                if(rx[i]!=static_cast<std::uint8_t>(tx[got+i]^0xa5)) result=CALC_ERROR_IO;
            got+=received;
            if(result!=CALC_OK) break;
        }
        if(result==CALC_OK && got!=count) result=CALC_ERROR_TIMEOUT;
        if(result==CALC_OK) completed+=count;
        if(completed && completed%16384==0) {std::printf("W5500P TCP_PROGRESS bytes=%u\n",static_cast<unsigned>(completed));stdio_flush();}
    }
    if(result==CALC_OK && completed!=total) result=CALC_ERROR_TIMEOUT;
    const auto cleaned=spi.healthy() ? bus_call([&]{return tcp.shutdown();}) : static_cast<CalcResult>(CALC_ERROR_IO);
    if(result==CALC_OK) result=cleaned;
    std::printf("W5500P TCP_BYTES verified=%u expected=65537 cleanup=%d\n",static_cast<unsigned>(completed),static_cast<int>(cleaned));
    const auto closed=spi.close();
    if(result==CALC_OK) result=closed;
    const auto revoked=calc::hal::expansion_bus().configure(calc::expansion::Profile::unknown);
    if(result==CALC_OK) result=revoked;
    std::printf("W5500P DONE result=%d close=%d revoke=%d\n",static_cast<int>(result),static_cast<int>(closed),static_cast<int>(revoked));
    stdio_flush();
}

// Common-register access only. No socket OPEN/SEND commands, IP configuration,
// SD writes, PSRAM commands or automatic probing. Each request owns its bus turn.
CalcResult reg(std::uint16_t address, std::uint8_t* data, std::size_t size, bool write) {
    if (!data || size == 0 || size > 4) return CALC_ERROR_INVALID_ARGUMENT;
    auto result = spi.begin_operation();
    if (result != CALC_OK) return result;
    const std::array<std::uint8_t,3> header{
        static_cast<std::uint8_t>(address >> 8), static_cast<std::uint8_t>(address),
        static_cast<std::uint8_t>(write ? 4 : 0)};
    result = spi.begin();
    if (result == CALC_OK) result = spi.transfer(header.data(), nullptr, header.size());
    if (result == CALC_OK)
        result = spi.transfer(write ? data : nullptr, write ? nullptr : data, size);
    if (result == CALC_OK) result = spi.end();
    else static_cast<void>(spi.abort());
    const auto ended = spi.end_operation();
    return result == CALC_OK ? ended : result;
}

void probe(std::uint32_t hz) {
    auto result = calc::hal::expansion_bus().configure(calc::expansion::Profile::aligned_memory_w5500);
    if (result == CALC_OK) result = spi.initialize(hz);
    std::printf("W5500P INIT result=%d hz=%lu\n", static_cast<int>(result),
                static_cast<unsigned long>(spi.actual_clock_hz()));
    bool identified = false;
    if (result == CALC_OK) result = spi.hard_reset();
    std::uint8_t version{};
    if (result == CALC_OK) result = reg(0x0039, &version, 1, false);
    std::printf("W5500P VERSION result=%d value=%02x expected=04\n", static_cast<int>(result), version);
    if (result == CALC_OK && version != 4) result = CALC_ERROR_NOT_FOUND;
    identified = result == CALC_OK;
    // Repeated reads exercise chip-select framing and bus release/reacquisition.
    for (unsigned i=0; i<256 && result==CALC_OK; ++i) {
        version=0;
        result=reg(0x0039,&version,1,false);
        if (result==CALC_OK && version!=4) result=CALC_ERROR_IO;
        watchdog_update();
    }
    if (result==CALC_OK) std::printf("W5500P REPEATED_ID count=256 PASS\n");
    // Gateway register is volatile, safe with the cable absent; hard reset below
    // must clear it. Never write any register until the exact chip ID passed.
    std::array<std::uint8_t,4> pattern{0x12,0x34,0x56,0x78}, readback{};
    if (result==CALC_OK) result=reg(0x0001,pattern.data(),pattern.size(),true);
    if (result==CALC_OK) result=reg(0x0001,readback.data(),readback.size(),false);
    if (result==CALC_OK && pattern!=readback) result=CALC_ERROR_IO;
    if (result==CALC_OK) std::printf("W5500P REGISTER_ROUNDTRIP PASS\n");
    if (identified) {
        const auto reset=spi.hard_reset();
        if (result==CALC_OK) result=reset;
    }
    readback.fill(0xff);
    if (result==CALC_OK) result=reg(0x0001,readback.data(),readback.size(),false);
    if (result==CALC_OK && readback!=std::array<std::uint8_t,4>{}) result=CALC_ERROR_IO;
    if (result==CALC_OK) std::printf("W5500P HARD_RESET GP28 PASS\n");
    std::uint8_t phy{};
    if (result==CALC_OK) result=reg(0x002e,&phy,1,false);
    std::printf("W5500P PHY value=%02x link=%u\n",phy,phy&1U);
    const auto closed=spi.close();
    if (result==CALC_OK) result=closed;
    const auto revoked=calc::hal::expansion_bus().configure(calc::expansion::Profile::unknown);
    if (result==CALC_OK) result=revoked;
    std::printf("W5500P DONE result=%d close=%d revoke=%d\n",static_cast<int>(result),
                static_cast<int>(closed),static_cast<int>(revoked));
    stdio_flush();
}
}

int main() {
    stdio_init_all();
    calc::hal::initialize_expansion_safety();
    watchdog_enable(8000,true);
    std::array<char,32> command{};
    std::size_t length{};
    bool overflow{};
    for (;;) {
        watchdog_update();
        const int c=getchar_timeout_us(10'000);
        if (c==PICO_ERROR_TIMEOUT) continue;
        if (c=='\r') continue;
        if (c=='\n') {
            command[length]='\0';
            if (!overflow && std::strcmp(command.data(),"INFO")==0)
                std::printf("W5500P READY sck=21 mo=2 mi=3 cs=5 reset=28 psram_cs=20 explicit_tcp no_auto_probe\n");
            else if (!overflow && std::strcmp(command.data(),"TCP")==0) tcp_probe();
            else if (!overflow && std::strcmp(command.data(),"PROBE100K")==0) probe(100'000);
            else if (!overflow && std::strcmp(command.data(),"PROBE1M")==0) probe(1'000'000);
            else if (length || overflow) std::printf("W5500P REJECT\n");
            length=0; overflow=false;
        } else if (length+1<command.size()) command[length++]=static_cast<char>(c);
        else overflow=true;
    }
}
