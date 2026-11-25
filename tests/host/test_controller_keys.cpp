#include "hal/controller_keys.hpp"
#include <picoos/stm32/stock_extension.hpp>
#include <picoos/stm32/transport.hpp>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

namespace {
using namespace calc;
using namespace picoos::stm32;
void require(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
struct Fixture {
    TransportEndpoint endpoint{ControllerProfile::diagnostic, StockExtension::build_identity};
    bool offline{}, lose_reply{}, corrupt{}, malformed{}, caps{}, race{}, rtc_enabled{}, malformed_rtc{};
    unsigned exchanges{};
    std::uint64_t now{1000};
    hal::ControllerKeys keys{{this, exchange}};
    input::Policy policy;
    std::vector<input::Event> events;
    Fixture() { keys.configure(StockExtension::build_identity); }
    static bool exchange(void* p, const std::uint8_t* request, std::size_t size,
                         std::uint8_t* response, std::size_t capacity) {
        auto& f = *static_cast<Fixture*>(p); ++f.exchanges;
        if (f.offline) return false;
        require(request[3] == PICOOS_STM32_COMMAND_SESSION_SYNC ||
                request[3] == PICOOS_STM32_COMMAND_IDENTIFY ||
                request[3] == PICOOS_STM32_COMMAND_STATUS ||
                request[3] == PICOOS_STM32_COMMAND_POWER_REQUEST ||
                request[3] == PICOOS_STM32_COMMAND_KEY_NEXT ||
                request[3] == PICOOS_STM32_COMMAND_KEY_SNAPSHOT ||
                (f.rtc_enabled && (request[3] == PICOOS_STM32_COMMAND_RTC_READ || request[3] == PICOOS_STM32_COMMAND_RTC_SET)),
                "input never sends physical output commands");
        static_cast<void>(f.endpoint.receive(request, size, f.now / 1000));
        if (f.lose_reply && request[3] == PICOOS_STM32_COMMAND_KEY_NEXT) {
            f.lose_reply = false; return false;
        }
        std::memset(response, 0, capacity);
        std::memcpy(response, f.endpoint.response_data(), f.endpoint.response_size());
        if(f.malformed_rtc && request[3]==PICOOS_STM32_COMMAND_RTC_READ) {
            PicoOsStm32Frame r{};std::size_t n{};
            require(picoos_stm32_frame_decode(response,capacity,&r)==PICOOS_STM32_CODEC_OK,"decode RTC fixture");
            r.payload[1]=1;r.payload[3]=1; // A pending hardware write cannot be a valid clock.
            require(picoos_stm32_frame_encode(&r,response,capacity,&n)==PICOOS_STM32_CODEC_OK,"encode RTC fixture");
        }
        if (f.corrupt && request[3] == PICOOS_STM32_COMMAND_KEY_NEXT) {
            f.corrupt = false; response[8] ^= 0x80;
        }
        if (f.malformed && request[3] == PICOOS_STM32_COMMAND_KEY_NEXT) {
            f.malformed = false;
            PicoOsStm32Frame r{};
            require(picoos_stm32_frame_decode(response, capacity, &r) == PICOOS_STM32_CODEC_OK, "decode fake response");
            r.payload[10] = 255;
            std::size_t n{};
            require(picoos_stm32_frame_encode(&r, response, capacity, &n) == PICOOS_STM32_CODEC_OK, "encode fake response");
        }
        if (f.race && request[3] == PICOOS_STM32_COMMAND_KEY_SNAPSHOT && request[8] == 0) {
            f.race = false; f.key(40, true);
        }
        return true;
    }
    void key(std::uint8_t id, bool down, std::uint8_t mods = 0) {
        if (id == 10 && down) caps = !caps;
        endpoint.server().model().keyboard().set_caps_lock(caps);
        if (caps) mods |= 16U;
        require(endpoint.server().model().keyboard().transition(id, down, mods,
            static_cast<std::uint32_t>(now / 1000)), "test transition changes state");
    }
    void pump(unsigned count = 12) {
        for (unsigned i = 0; i < count; ++i) {
            hal::ControllerKeySample sample{};
            if (keys.poll(now, sample)) {
                if (sample.reset) policy.recover(now);
                else policy.feed(sample.raw, now);
            }
            input::Event e{};
            while (policy.poll(now, e)) events.push_back(e);
            now += 2000;
        }
    }
    void ready() { pump(); require(keys.ready(), "negotiation and snapshots succeed"); events.clear(); }
    std::size_t count(std::uint8_t code, input::PhysicalState state) const {
        std::size_t n{};
        for (const auto& e : events) if (e.code == code && e.state == state) ++n;
        return n;
    }
};
constexpr auto down = input::PhysicalState::pressed;
constexpr auto up = input::PhysicalState::released;

void normal() {
    Fixture f; f.ready();
    f.key(39, true); f.key(39, false); f.pump();
    require(f.count('a', down) == 1 && f.count('a', up) == 1, "letter press/release");
    f.events.clear();
    f.key(58, true, 4); f.key(58, false); f.pump();
    f.key(39, true); f.key(39, false); f.key(52, true); f.key(52, false); f.pump();
    require(f.count('A', down) == 1 && f.count('b', down) == 1, "one-shot Shift consumed once");
    f.events.clear();
    f.key(56, true, 1); f.key(56, false); f.key(11, true); f.key(11, false); f.pump();
    bool alt_tab{};
    for (const auto& e : f.events) if (e.code == input::raw_tab && e.state == down)
        alt_tab = (e.modifiers & CALC_INPUT_MODIFIER_ALT) != 0;
    require(alt_tab, "sticky Alt Tab remains reverse focus");
    f.events.clear();
    // Matrix F5 is queued before the Shift direct-button event in one scan.
    f.key(0, true, 4); f.key(58, true, 4); f.pump();
    f.key(58, false); f.key(0, false); f.pump();
    require(f.count(input::raw_f10, down) == 1 && f.count(input::raw_f10, up) == 1,
            "simultaneous Shift F5 produces reserved F10 with matching release");
    f.key(11, true, 4); f.key(58, true, 4); f.pump();
    require(f.count(input::raw_home, down) == 1, "Home mapping");
}
void dual_shift_caps_repeat() {
    Fixture f; f.ready();
    f.key(58, true, 4); f.key(59, true, 12); f.key(58, false, 8);
    f.key(39, true, 8); f.pump(); f.key(39, false, 8); f.key(59, false); f.pump();
    require(f.count('A', down) == 1 && f.count(input::raw_shift_left, up) == 1,
            "both Shift keys share a held modifier without early release");
    f.events.clear();
    f.key(10, true); f.key(10, false); f.key(39, true); f.pump();
    f.key(10, true); f.key(10, false); f.key(39, false); f.pump();
    require(!f.keys.caps_lock() && f.count('A', down) == 1 && f.count('A', up) == 1,
            "Caps toggle does not change identity of a held letter");
    f.events.clear(); f.key(64, true); f.pump();
    f.now += 400000; f.pump(1);
    require(f.count(input::raw_right, down) == 2, "OS typematic still drives repeat");
    f.key(64, false); f.pump(); f.now += 1000000; f.pump();
    require(f.count(input::raw_right, down) == 2 && f.count(input::raw_right, up) == 1,
            "release stops repeat");
}
void recovery() {
    Fixture f; f.ready();
    f.lose_reply = true;
    f.key(39, true); f.key(39, false); f.pump();
    require(f.count('a', down) == 1, "lost response retry pops exactly once");
    f.events.clear(); f.key(64, true); f.pump();
    f.offline = true; f.pump(2);
    require(f.count(input::raw_right, up) == 1, "I2C failure releases old app-held key");
    const auto reads = f.exchanges; f.pump(4);
    require(reads == f.exchanges, "failure retries are paced");
    f.offline = false; f.now += 200000; f.pump();
    require(f.keys.ready(), "connection recovery");
    f.now += 500000; f.pump();
    require(f.count(input::raw_right, down) == 1, "held key is not retyped after recovery");
    f.key(64, false); f.pump(); f.key(64, true); f.pump();
    require(f.count(input::raw_right, down) == 2, "release re-arms quarantined key");
    f.events.clear(); f.corrupt = true; f.key(64, false); f.pump();
    require(!f.keys.ready() && f.count(input::raw_right, up) == 1, "bad CRC clears held state");
    f.now += 200000; f.pump();
    f.malformed = true; f.key(39, true); f.pump();
    require(!f.keys.ready() && f.count('a', down) == 0, "malformed physical ID not emitted");

    Fixture latch; latch.ready();
    latch.key(58, true, 4); latch.key(58, false); latch.pump();
    latch.offline = true; latch.pump(2);
    latch.offline = false; latch.now += 200000; latch.pump();
    latch.events.clear(); latch.key(39, true); latch.pump();
    require(latch.count('a', down) == 1 && latch.count('A', down) == 0,
            "recovery clears a stale one-shot modifier");
}
void snapshots_overflow_reset() {
    Fixture f;
    f.key(0, true, 4); f.key(58, true, 4); f.ready();
    f.pump(20);
    require(f.count(input::raw_f10, down) == 0, "startup held F10 never exits app");
    f.key(0, false, 4); f.key(58, false); f.pump();
    f.events.clear(); f.key(39, true); f.pump();
    // Queue loss with a still-held ordinary key releases it, no stale text replay.
    for (unsigned i = 0; i < 10; ++i) { f.key(52, true); f.key(52, false); }
    f.pump(2); require(!f.keys.ready(), "sequence gap noticed before arbitrary key replay");
    f.now += 200000; f.pump(24);
    require(f.keys.ready() && f.count('a', up) == 1 && f.count('b', down) == 0,
            "snapshot cutoff discards pre-recovery events");
    f.endpoint.server().model().keyboard().reset();
    f.now += 300000; f.pump(2);
    require(!f.keys.ready(), "controller sequence restart detected even with empty queue");
    f.now += 200000; f.pump(); require(f.keys.ready(), "controller restart recovered");
    f.events.clear(); f.key(39, true); f.key(39, false); f.pump();
    require(f.count('a', down) == 1, "fresh key after restart works");

    Fixture racing; racing.race = true; racing.pump(2);
    require(!racing.keys.ready(), "incoherent multi-page snapshot rejected");
    racing.now += 200000; racing.pump();
    require(racing.keys.ready() && racing.count('l', down) == 0, "stable retry quarantines new held key");
}

void actual_stock_caps() {
    struct StockWire {
        StockExtension stock;
        std::uint32_t time{};
        static bool exchange(void* p, const std::uint8_t* request, std::size_t n,
                             std::uint8_t* response, std::size_t size) {
            auto& wire = *static_cast<StockWire*>(p);
            wire.stock.receive(request, n, wire.time);
            std::memset(response, 0, size);
            std::memcpy(response, wire.stock.response_data(), wire.stock.response_size());
            return true;
        }
        void key(std::uint8_t id, bool pressed) {
            stock.sample_key(id, pressed); stock.finish_scan(time += 25);
            stock.finish_scan(time += 25);
        }
    } wire;
    hal::ControllerKeys keys{{&wire, StockWire::exchange}};
    keys.configure(StockExtension::build_identity);
    hal::ControllerKeySample sample{};
    std::uint64_t now = 1000;
    for (int i = 0; i < 8; ++i) static_cast<void>(keys.poll(now += 2000, sample));
    require(keys.ready() && !keys.caps_lock(), "actual stock extension negotiates");
    wire.key(10, true); wire.key(10, false); wire.key(39, true);
    bool uppercase{};
    for (int i = 0; i < 12; ++i) {
        if (keys.poll(now += 2000, sample) && sample.raw.code == 'A' && sample.raw.state == down)
            uppercase = true;
    }
    require(uppercase && keys.caps_lock(), "actual debounced Caps is carried in event snapshot");
    keys.restart();
    for (int i = 0; i < 12; ++i) {
        static_cast<void>(keys.poll(now += 2000, sample));
        require(sample.raw.state != down, "held key cannot type during Caps resync");
    }
    require(keys.ready() && keys.caps_lock(), "Caps survives RP input session restart");
    wire.key(39, false); wire.key(10, true); wire.key(10, false);
    for (int i = 0; i < 12; ++i) static_cast<void>(keys.poll(now += 2000, sample));
    require(!keys.caps_lock(), "Caps toggles exactly once after resynchronization");
}
}
void actual_rtc_transport() {
    using namespace picoos::stm32;
    Fixture unavailable;unavailable.ready();
    const auto exchanges=unavailable.exchanges;
    HardwareRtcSnapshot snapshot{};
    require(!unavailable.keys.read_rtc(snapshot) && !unavailable.keys.set_rtc(1795300000U) &&
        unavailable.exchanges==exchanges,"no RTC traffic without advertised hardware capability");
    std::array<std::uint32_t,11> registers{};
    F103Rtc rtc({&registers,
        [](void* p,RtcRegister r){return (*static_cast<decltype(registers)*>(p))[static_cast<unsigned>(r)];},
        [](void* p,RtcRegister r,std::uint32_t v){(*static_cast<decltype(registers)*>(p))[static_cast<unsigned>(r)]=v;}});
    rtc.poll(0);registers[static_cast<unsigned>(RtcRegister::bdcr)]|=2U;
    for(std::uint32_t n=1;n<8;++n){registers[static_cast<unsigned>(RtcRegister::crl)]|=40U;rtc.poll(n);}
    Fixture f;f.rtc_enabled=true;f.endpoint.server().attach_rtc(&rtc);f.ready();
    require(f.keys.read_rtc(snapshot) && !snapshot.valid && snapshot.oscillator==1,"RP sees actual unseeded RTC through framed server");
    require(f.keys.set_rtc(1795300000U) && f.keys.read_rtc(snapshot) && snapshot.pending && !snapshot.valid,
        "set acknowledgement does not claim durable time");
    for(std::uint32_t n=10;n<18;++n){registers[static_cast<unsigned>(RtcRegister::crl)]|=40U;rtc.poll(n);}
    require(f.keys.read_rtc(snapshot) && snapshot.valid && snapshot.seconds==1795300000U && !snapshot.pending,
        "RP reads hardware counter after completed write");
    f.malformed_rtc=true;
    require(!f.keys.read_rtc(snapshot),"inconsistent RTC flags rejected");f.malformed_rtc=false;
    f.key(39,true);f.key(39,false);f.pump();
    require(f.count('a',down)==1 && f.count('a',up)==1,"RTC transactions share sequence safely with key events");
    f.keys.restart();f.ready();
    require(f.keys.read_rtc(snapshot) && snapshot.seconds==1795300000U,"RP input restart retains controller hardware clock");
}
int main() {
    {
        Fixture f;
        require(!f.endpoint.server().request_power_off(), "unadmitted power button remains stock");
        f.endpoint.server().enable_power(true);
        require(f.endpoint.server().request_power_off(), "admitted button latched");
        f.ready();
        require(!f.keys.take_power_request(), "startup does not replay earlier button press");
        require(f.endpoint.server().request_power_off(), "new button request");
        f.pump(180);
        require(f.keys.take_power_request(), "power request crosses real framed transport");
        require(!f.keys.take_power_request(), "foreground consumes request once");
        f.pump(180);
        require(!f.keys.take_power_request() && f.events.empty(), "repeated status polls neither replay nor type power");
    }
    normal(); dual_shift_caps_repeat(); recovery(); snapshots_overflow_reset(); actual_stock_caps();
    actual_rtc_transport();
    std::cout << "controller physical input integration passed\n";
}
