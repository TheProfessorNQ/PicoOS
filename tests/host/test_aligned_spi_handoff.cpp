#include "hal/serial_psram.hpp"
#include "hal/aligned_w5500_spi.hpp"
#include "hal/expansion_bus.hpp"
#include <hardware/gpio.h>
#include <cstdlib>
#include <iostream>

namespace {
void require(bool ok,const char* message) {
    if(!ok) { std::cerr<<message<<'\n'; std::exit(1); }
}
}
void run(bool separate_blocks) {
    using namespace calc;
    auto& bus=hal::expansion_bus();
    expansion_stub::split_pio_blocks=separate_blocks;
    expansion_stub::count=0;
    hal::SerialPsram ram(hal::SerialPsram::Mode::shared_candidate);
    hal::AlignedW5500Spi ethernet;
    expansion::Lease lease{};
    expansion::Ticket turn{};
    require(bus.configure(expansion::Profile::aligned_memory_w5500)==CALC_OK &&
        bus.acquire(expansion::Client::memory,lease)==CALC_OK && bus.begin(lease,turn)==CALC_OK,
        "host-only shared profile, memory ownership");
    expansion_stub::allow_pio=true;
    expansion_stub::complete_burst=true;
    expansion_stub::stream_loopback=true;
    require(ram.open()==CALC_OK && bus.end(turn)==CALC_OK && ethernet.initialize()==CALC_OK &&
        expansion_stub::allocated_sms==(separate_blocks?17U:3U),"two actual engines hold separate state machines");
    const PIO ethernet_pio=separate_blocks?&expansion_stub::second_pio:&expansion_stub::pio;
    auto transport=ram.transport();
    const auto frame=memory::serial::identity_frame();
    std::array<std::uint32_t,3> words{};
    std::array<std::uint8_t,4> tx{0x00,0xff,0xa5,0x5a},rx{};
    // One socket operation contains several SPI frames. The peer may keep its
    // lease, but cannot insert a transfer between pointer update and command.
    const auto operation_io=expansion_stub::count;
    require(ethernet.begin_operation()==CALC_OK && expansion_stub::count==operation_io,
        "operation admission has no GPIO side effects");
    for(unsigned frame_index=0;frame_index<3U;++frame_index) {
        require(ethernet.begin()==CALC_OK && ethernet.transfer(tx.data(),rx.data(),tx.size())==CALC_OK &&
            ethernet.end()==CALC_OK && expansion_stub::active_sms==0U &&
            bus.begin(lease,turn)==CALC_ERROR_RESOURCE_BUSY,"memory cannot interleave frames within a network operation");
    }
    require(ethernet.close()==CALC_ERROR_RESOURCE_BUSY && ethernet.hard_reset()==CALC_ERROR_RESOURCE_BUSY &&
        ethernet.begin_operation()==CALC_ERROR_RESOURCE_BUSY,"owner operation cannot be closed/reset/nested");
    require(ethernet.end_operation()==CALC_OK && bus.begin(lease,turn)==CALC_OK,
        "operation completion permits memory transaction");
    const auto busy_io=expansion_stub::count;
    require(ethernet.begin_operation()==CALC_ERROR_RESOURCE_BUSY && expansion_stub::count==busy_io,
        "busy operation rejects before any network I/O");
    require(bus.end(turn)==CALC_OK,"return memory turn");
    for(unsigned cycle=0;cycle<4;++cycle) {
        expansion_stub::count=0; // event buffer records this bounded handoff
        require(ethernet.begin()==CALC_OK && expansion_stub::last_config.out_threshold==8U &&
            expansion_stub::mux_owners[2]==ethernet_pio && expansion_stub::mux_owners[3]==ethernet_pio &&
            expansion_stub::mux_owners[21]==ethernet_pio,
            "Ethernet restores byte FIFO mode after PSRAM");
        const auto io=expansion_stub::count;
        require(ram.close()==CALC_ERROR_RESOURCE_BUSY &&
            transport.exchange(transport.context,frame,words)==CALC_ERROR_PROFILE_RESTRICTION &&
            bus.begin(lease,turn)==CALC_ERROR_RESOURCE_BUSY && expansion_stub::count==io,
            "memory cannot alter pins or close during Ethernet ownership");
        require(ethernet.transfer(tx.data(),rx.data(),tx.size())==CALC_OK && rx==tx &&
            ethernet.end()==CALC_OK && expansion_stub::active_sms==0U,
            "Ethernet drains and stops before releasing bus");
        require(bus.begin(lease,turn)==CALC_OK,"memory takes next turn");
        const auto before=expansion_stub::count;
        require(ethernet.begin()==CALC_ERROR_RESOURCE_BUSY && ethernet.close()==CALC_ERROR_RESOURCE_BUSY &&
            expansion_stub::count==before,"Ethernet cannot close or reconfigure during memory turn");
        expansion_stub::sync_bypass=UINT64_C(1)<<3;
        const auto mux=expansion_stub::mux_calls;
        require(transport.exchange(transport.context,frame,words)==CALC_OK && words[1]==0x0d5d0000U &&
            expansion_stub::last_config.out_threshold==32U && expansion_stub::last_config.set_pin==20U &&
            expansion_stub::mux_calls==mux+4U && expansion_stub::sync_bypass==0U &&
            expansion_stub::mux_owners[2]==&expansion_stub::pio &&
            expansion_stub::mux_owners[3]==&expansion_stub::pio &&
            expansion_stub::mux_owners[20]==&expansion_stub::pio &&
            expansion_stub::mux_owners[21]==&expansion_stub::pio &&
            expansion_stub::active_sms==0U,"memory restores word FIFO, CS mux and normal sampler on each turn");
        require(bus.end(turn)==CALC_OK,"memory relinquishes bus after stopped burst");
    }
    expansion_stub::count=0;
    expansion_stub::stream_fail_after=2;
    require(ethernet.begin()==CALC_OK && ethernet.transfer(tx.data(),rx.data(),tx.size())==CALC_ERROR_TIMEOUT &&
        expansion_stub::active_sms==0U && bus.begin(lease,turn)==CALC_OK,
        "Ethernet partial timeout releases shared bus quiescent");
    require(transport.exchange(transport.context,frame,words)==CALC_OK && bus.end(turn)==CALC_OK,
        "PSRAM remains usable after Ethernet timeout");
    expansion_stub::stream_fail_after=~0U;
    require(ethernet.hard_reset()==CALC_OK && ethernet.begin()==CALC_OK &&
        ethernet.transfer(tx.data(),rx.data(),tx.size())==CALC_OK && ethernet.end()==CALC_OK,
        "explicit reset recovers private SPI transport");
    expansion_stub::count=0;
    require(ethernet.begin_operation()==CALC_OK && ethernet.begin()==CALC_OK,"owned failing operation");
    expansion_stub::stream_fail_after=2;
    require(ethernet.transfer(tx.data(),rx.data(),tx.size())==CALC_ERROR_TIMEOUT &&
        bus.begin(lease,turn)==CALC_ERROR_RESOURCE_BUSY && expansion_stub::active_sms==0U,
        "timeout stops SPI but holds operation ownership until caller processes failure");
    require(ethernet.end_operation()==CALC_OK && bus.begin(lease,turn)==CALC_OK &&
        transport.exchange(transport.context,frame,words)==CALC_OK && bus.end(turn)==CALC_OK,
        "explicit failed-operation cleanup makes memory usable");
    expansion_stub::stream_fail_after=~0U;
    require(ethernet.hard_reset()==CALC_OK && ethernet.begin_operation()==CALC_OK && ethernet.begin()==CALC_OK &&
        ethernet.end_operation()==CALC_ERROR_INVALID_STATE && expansion_stub::active_sms==0U &&
        ethernet.begin()==CALC_ERROR_IO,"unfinished frame aborts, releases operation and quarantines transport");
    require(ethernet.close()==CALC_OK && expansion_stub::allocated_sms==1U && bus.begin(lease,turn)==CALC_OK &&
        transport.exchange(transport.context,frame,words)==CALC_OK,"memory rebinds after peer closes and unmaps pins");
    require(ram.close()==CALC_OK && bus.end(turn)==CALC_OK && bus.release(lease)==CALC_OK &&
        expansion_stub::allocated_sms==0U && expansion_stub::active_sms==0U &&
        !expansion_stub::overlapping_sms && !expansion_stub::removed_active_sm && !expansion_stub::bad_preload,
        "all engines and leases closed without overlapping clocks or premature resource removal");
    // Reverse initialization order assigns PSRAM the second state machine.
    require(ethernet.initialize()==CALC_OK && bus.acquire(expansion::Client::memory,lease)==CALC_OK &&
        bus.begin(lease,turn)==CALC_OK && ram.open()==CALC_OK &&
        transport.exchange(transport.context,frame,words)==CALC_OK && ram.close()==CALC_OK &&
        bus.end(turn)==CALC_OK && bus.release(lease)==CALC_OK && ethernet.begin()==CALC_OK &&
        ethernet.transfer(tx.data(),rx.data(),tx.size())==CALC_OK && ethernet.end()==CALC_OK &&
        ethernet.close()==CALC_OK && expansion_stub::allocated_sms==0U,
        "reverse initialization and close order restores surviving Ethernet engine");
}
int main() {
    run(false);
    run(true);
    std::cout<<"Actual PSRAM/W5500 driver handoff checks passed on same and separate fake PIO blocks (no electrical proof)\n";
}
