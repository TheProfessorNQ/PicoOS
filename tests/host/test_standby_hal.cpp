#include "standby_fake.hpp"
#include "hal/standby.hpp"
static bool permit_dormant{};
bool calc::hal::dormant_slice(DormantClock&, std::uint32_t ms) {
    if(permit_dormant)time_us+=ms*1000;
    return permit_dormant;
}
int main(){
    struct { std::uint32_t armed=7,timelw{},timehw{},timerawl=0x30;
             std::uint32_t alarm[4]={0xfffffff8,0x10,0x90,0x12}; } hw;
    calc::hal::advance_dormant_timer(hw,0xfffffff0,64);
    require(hw.timelw==0x30 && hw.timehw==1 && hw.alarm[0]==0x44 && hw.alarm[1]==0x44 &&
        hw.alarm[2]==0x90 && hw.alarm[3]==0x12,"crossed armed alarms survive low-word wrap");
    calc::hal::StandbySleepStats stats;
    const auto standby_sleep_slice=[&](std::uint32_t ms){return calc::hal::standby_sleep_slice(ms,stats);};
    usb=true;require(!standby_sleep_slice(100) && rendezvous==0,"USB session prevents exclusive sleep");usb=false;
    require(!standby_sleep_slice(101) && !standby_sleep_slice(0),"invalid durations rejected");
    dma=true;require(!standby_sleep_slice(100) && waits==0,"active DMA prevents clock gating");dma=false;
    refuse=true;require(!standby_sleep_slice(100) && caught==0,"failed rendezvous does not advance time");refuse=false;
    scb.icsr=M33_ICSR_PENDSVSET_BITS;
    require(!standby_sleep_slice(100) && waits==0 && tick_registers.csr==7 && masks[0]==0xaaaa && masks[1]==0x5555,
        "pending scheduler work causes clean fallback");scb.icsr=0;
    timer.timerawl=0xfffffff0;
    for(unsigned i=0;i<100;++i) {
        other_core_suspended=true;
        require(standby_sleep_slice(100),"repeated bounded sleep with competing scheduler owner");
    }
    require(scheduler_contentions==100 && !scheduler_owned && !critical && pending_ticks==0,
        "wait for competing core, drain elapsed ticks and release scheduler locks");
    require(waits==100 && caught==10000 && time_us==10000000,"RTOS time catches up with hardware elapsed time");
    require(scb.scr==8 && tick_registers.csr==7 && gates.bits==0x12345678 && masks[0]==0xaaaa && masks[1]==0x5555,
        "exact clock, interrupt, processor and tick configuration restored");
    require(timer.inte==0 && timer.intr.value==0,"sleep alarm retired before interrupts restore");
    usb=true;suspended=true;
    require(standby_sleep_slice(100),"idle disconnected/suspended bus permits sleep despite sticky connected flag");
    usb_wake=true;
    const auto before=caught;
    require(standby_sleep_slice(100) && caught-before==1 && usb_pending,
        "USB attach/resume interrupts sleep early and remains pending for its real handler");
    require(masks[0]==0xaaaa && masks[1]==0x5555 && tick_registers.csr==7,
        "early USB wake restores interrupt and timer configuration");
    require(stats.slept==102 && stats.usb==1 && stats.dma==1 && stats.scheduler==1 && stats.rendezvous==1 && stats.microseconds==10101000,
        "sleep and blocker counts persist independently of USB logging");
    calc::hal::DormantClock clock{};
    usb=false;usb_wake=false;nvic.ispr[USBCTRL_IRQ/32]=0; // Real USB ISR serviced the prior attach.
    const auto ticks_before=caught;
    require(calc::hal::standby_sleep_slice(100,stats,&clock) && stats.dormant_slices==0,
        "occupied clocks fall back to normal sleep");
    permit_dormant=true;
    require(calc::hal::standby_sleep_slice(100,stats,&clock) && stats.dormant_slices==1 &&
        stats.dormant_microseconds==100000 && caught==ticks_before+200,
        "dormant and fallback restore elapsed RTOS ticks exactly once");
    std::cout<<"Actual standby HAL sequencing, guards, timer wrap and tick restoration passed\n";
}
