#include "hal/aligned_w5500_spi.hpp"
#include "hal/expansion_bus.hpp"
#include <hardware/gpio.h>
#include <hardware/clocks.h>
#include <pico/stdlib.h>
#include <array>
#include <cstdlib>
#include <iostream>
namespace {
void require(bool ok,const char* message) { if(!ok) {std::cerr<<message<<'\n';std::exit(1);} }
bool last_level(unsigned pin) {
    for(unsigned i=expansion_stub::count;i>0;--i) {
        const auto e=expansion_stub::events[i-1];
        if(e.operation==1 && e.pin==pin) return e.value;
    }
    return false;
}
}
int main() {
    using namespace calc;
    auto& bus=hal::expansion_bus();
    hal::AlignedW5500Spi spi;
    require(spi.initialize()==CALC_ERROR_PROFILE_RESTRICTION && expansion_stub::count==0 && expansion_stub::claims==0,"unknown profile has no I/O");
    require(bus.configure(expansion::Profile::isolated_memory)==CALC_OK &&
        spi.initialize()==CALC_ERROR_PROFILE_RESTRICTION && expansion_stub::count==0,"PSRAM-only candidate cannot activate Ethernet");
    require(bus.configure(expansion::Profile::aligned_memory_w5500)==CALC_OK,"reviewed host-only profile");
    require(spi.initialize()==CALC_ERROR_WOULD_BLOCK && expansion_stub::count==0,"failed PIO claim does not touch pins");
    require(bus.configure(expansion::Profile::aligned_memory_w5500)==CALC_OK,"failed open releases ownership");
    expansion_stub::allow_pio=true; expansion_stub::complete_burst=true; expansion_stub::stream_loopback=true;
    require(spi.initialize(12'500'000)==CALC_OK && spi.actual_clock_hz()==12'500'000 &&
        expansion_stub::claim_first==2 && expansion_stub::claim_count==20 && !expansion_stub::enabled,"aligned pins and clock, initially disabled");
    require(expansion_stub::last_config.side_pin==21 && expansion_stub::last_config.out_pin==2 &&
        expansion_stub::last_config.in_pin==3 && last_level(5) && last_level(20),"both chips deselected and mapped correctly");
    expansion::Lease ram{}; expansion::Ticket turn{};
    require(bus.acquire(expansion::Client::memory,ram)==CALC_OK && bus.begin(ram,turn)==CALC_OK,"logical memory lease coexists");
    const auto before=expansion_stub::count, removals=expansion_stub::removals;
    require(spi.begin()==CALC_ERROR_RESOURCE_BUSY && spi.close()==CALC_ERROR_RESOURCE_BUSY && spi.hard_reset()==CALC_ERROR_RESOURCE_BUSY &&
        expansion_stub::count==before && expansion_stub::removals==removals,"active memory turn blocks begin AND close without GPIO/resource mutation");
    require(bus.end(turn)==CALC_OK,"memory turn finished");
    const auto reset_start=expansion_stub::count;
    require(spi.hard_reset()==CALC_OK && last_level(28) && expansion_stub::reset_low_waits==1 &&
        expansion_stub::reset_settle_waits==1 && last_level(5) && last_level(20),"bounded GP28 reset leaves both chips deselected");
    unsigned reset_lows{};
    for(unsigned i=reset_start;i<expansion_stub::count;++i) {
        const auto e=expansion_stub::events[i];
        if(e.operation==1 && !e.value) { require(e.pin==28,"reset never pulses shared GP21 clock"); ++reset_lows; }
    }
    require(reset_lows==1,"one explicit module reset pulse");
    expansion_stub::sync_bypass=UINT64_C(1)<<3;
    const auto mux=expansion_stub::mux_calls;
    require(spi.begin()==CALC_OK && expansion_stub::mux_calls==mux+3 && expansion_stub::sync_bypass==0 &&
        last_level(20) && !last_level(5),"turn rebinds pins and normal sampler before selecting only W5500");
    std::array<std::uint8_t,4096> tx{},rx{};
    for(std::size_t i=0;i<tx.size();++i) tx[i]=static_cast<std::uint8_t>((i*73U)^0xa5U);
    require(spi.transfer(tx.data(),rx.data(),tx.size())==CALC_OK && tx==rx && !expansion_stub::bad_preload,"full 4 KiB MSB-byte path loopback");
    require(spi.hard_reset()==CALC_ERROR_RESOURCE_BUSY,"reset cannot interrupt an active SPI frame");
    require(spi.end()==CALC_OK && !expansion_stub::enabled && last_level(5) &&
        (expansion_stub::output_latches&(UINT64_C(1)<<21))==0 && bus.begin(ram,turn)==CALC_OK,"quiescent low clock before another owner receives bus");
    require(bus.end(turn)==CALC_OK && spi.begin()==CALC_OK,"second turn");
    require(spi.transfer(nullptr,rx.data(),17)==CALC_OK,"read clocks dummy FF");
    for(unsigned i=0;i<17;++i) require(rx[i]==0xff,"dummy data returned");
    require(spi.transfer(tx.data(),nullptr,31)==CALC_OK && spi.end()==CALC_OK,"write-only drains receive FIFO");
    require(spi.begin()==CALC_OK && spi.transfer(tx.data(),rx.data(),4097)==CALC_ERROR_INVALID_ARGUMENT &&
        !expansion_stub::enabled && last_level(5),"invalid size deselects and relinquishes turn");
    expansion_stub::stream_fail_after=3;
    require(spi.begin()==CALC_OK && spi.transfer(tx.data(),rx.data(),17)==CALC_ERROR_TIMEOUT &&
        !expansion_stub::enabled && last_level(5) && spi.begin()==CALC_ERROR_IO,"partial transfer timeout quarantines, deselects and disables");
    require(bus.begin(ram,turn)==CALC_OK && spi.close()==CALC_ERROR_RESOURCE_BUSY,"cleanup still cannot steal a later memory turn");
    require(bus.end(turn)==CALC_OK && spi.close()==CALC_OK,"retry cleanup succeeds");
    expansion_stub::stream_fail_after=~0U; expansion_stub::count=0;
    require(spi.initialize()==CALC_OK && spi.begin()==CALC_OK,"fresh initialization clears quarantine");
    expansion_stub::system_hz=125'000'000;
    require(spi.end()==CALC_ERROR_INVALID_STATE && !expansion_stub::enabled && last_level(5),"clock change fails closed even at end");
    require(spi.close()==CALC_OK && bus.release(ram)==CALC_OK && bus.configure(expansion::Profile::unknown)==CALC_OK,"all ownership released");
    std::cout<<"Aligned W5500 private HAL admission, FIFO, handoff and cleanup checks passed\n";
}
