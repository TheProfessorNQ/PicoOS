#pragma once
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
using TickType_t=std::uint32_t;
constexpr unsigned configTICK_RATE_HZ=1000,NUM_IRQS=64,NUM_DMA_CHANNELS=12;
constexpr unsigned configUSE_TICK_HOOK=0;
constexpr std::uint32_t M33_SCR_SLEEPDEEP_BITS=4,M33_ICSR_PENDSTSET_BITS=1U<<26,M33_ICSR_PENDSVSET_BITS=1U<<28;
constexpr int PICO_OK=0;
constexpr unsigned USBCTRL_IRQ=14;
enum { CLK_DEST_SYS_TIMER0,CLK_DEST_SYS_TIMER1,CLK_DEST_REF_TICKS,CLK_DEST_SYS_WATCHDOG,
    CLK_DEST_SYS_USBCTRL,CLK_DEST_USB,
    CLK_DEST_SYS_PIO0,CLK_DEST_SYS_PIO1,CLK_DEST_SYS_PIO2,CLK_DEST_SYS_PWM,
    CLK_DEST_SYS_I2C0,CLK_DEST_SYS_I2C1,CLK_DEST_SYS_SPI0,CLK_DEST_SYS_SPI1,CLK_DEST_PERI_SPI0,CLK_DEST_PERI_SPI1 };
struct clock_dest_bitset_t { std::uint64_t bits{}; };
struct W1C {std::uint32_t value{};void operator=(std::uint32_t mask){value&=~mask;}operator std::uint32_t() const{return value;}};
struct Timer {std::uint32_t timerawl{},inte{},armed{};std::uint32_t alarm[4]{};W1C intr;};
struct Scb {std::uint32_t scr{8},icsr{};};
struct SysTick {std::uint32_t csr{7};};
struct Nvic {std::uint32_t ispr[2]{};};
inline Nvic nvic;inline auto* nvic_hw=&nvic;
inline Timer timer;inline auto* timer1_hw=&timer;
inline Scb scb;inline auto* scb_hw=&scb;
inline SysTick tick_registers;inline auto* systick_hw=&tick_registers;
inline std::array<std::uint32_t,2> masks{0xaaaa,0x5555};
inline clock_dest_bitset_t gates{0x12345678};
inline bool usb{},suspended{},usb_pending{},usb_wake{},dma{},parked{},refuse{};
inline unsigned waits{},caught{},rendezvous{};
inline std::uint64_t time_us{};
inline void require(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
inline bool tud_connected(){return usb;}
inline bool tud_suspended(){return suspended;}
inline bool dma_channel_is_busy(unsigned c){return dma && c==0;}
inline unsigned timer_hardware_alarm_get_irq_num(Timer*,unsigned n){return 32+n;}
inline int timer_hardware_alarm_claim_unused(Timer*,bool){return 1;}
inline unsigned irq_get_mask_n(unsigned n){return masks[n];}
inline void irq_set_mask_n_enabled(unsigned n,unsigned bits,bool on){if(on)masks[n]|=bits;else masks[n]&=~bits;}
inline void irq_set_enabled(unsigned n,bool on){irq_set_mask_n_enabled(n/32,1U<<(n%32),on);}
inline void irq_clear(unsigned){}
inline clock_dest_bitset_t clock_dest_bitset_none(){return {};}
inline void clock_dest_bitset_add(clock_dest_bitset_t* b,unsigned n){b->bits|=1ULL<<n;}
inline void clock_get_sleep_en_gate(clock_dest_bitset_t* b){*b=gates;}
inline void clock_gate_sleep_en(const clock_dest_bitset_t* b){gates=*b;}
inline std::uint64_t time_us_64(){return time_us;}
inline void __dsb(){}
inline void __wfi(){
    require(parked,"other core must be parked before hardware sleep");
    require(systick_hw->csr==0 && masks[0]==(1U<<USBCTRL_IRQ) && masks[1]==2,"only timer/USB wake IRQs enabled; SysTick stopped");
    require((scb.scr&M33_SCR_SLEEPDEEP_BITS)!=0,"processor deep sleep selected");
    require((gates.bits&(1ULL<<CLK_DEST_SYS_WATCHDOG))!=0,"watchdog still clocked");
    require((gates.bits&(1ULL<<CLK_DEST_SYS_USBCTRL)) && (gates.bits&(1ULL<<CLK_DEST_USB)),
        "USB attach/reset detection remains clocked even without a host");
    require((timer.inte&2)!=0,"wake timer armed before WFI");
    const auto elapsed=static_cast<std::uint32_t>(timer.alarm[1]-timer.timerawl);
    require(elapsed>0 && elapsed<=100000,"bounded sleep across timer wrap");
    const auto actual=usb_wake?1000U:elapsed;
    time_us+=actual;timer.timerawl+=actual;
    if(usb_wake){usb_pending=true;nvic.ispr[USBCTRL_IRQ/32]|=1U<<(USBCTRL_IRQ%32);}else timer.intr.value|=2;
    ++waits;
}
inline int flash_safe_execute(void(*fn)(void*),void* ctx,unsigned){
    ++rendezvous;if(refuse)return -1;parked=true;fn(ctx);parked=false;return 0;
}
// Model the other core resuming kernel work immediately after rendezvous.
// The public catch-up API asserts BEFORE taking the SMP scheduler lock.
inline bool other_core_suspended{},scheduler_owned{},critical{};
inline unsigned pending_ticks{},scheduler_contentions{};
inline int xTaskCatchUpTicks(TickType_t n){
    require(!other_core_suspended,"catch-up assertion: other core suspended scheduler");
    require(!parked,"scheduler only after core release");caught+=n;return 0;
}
inline void vTaskSuspendAll(){
    require(!parked && !critical && !scheduler_owned,"suspend outside critical/parked interval");
    if(other_core_suspended){++scheduler_contentions;other_core_suspended=false;}
    scheduler_owned=true; // SMP API waits for the other owner's lock first.
}
inline void taskENTER_CRITICAL(){require(scheduler_owned && !critical,"scheduler lock precedes ISR lock");critical=true;}
inline int xTaskIncrementTick(){require(scheduler_owned && critical,"deferred ticks protected from SysTick");++pending_ticks;return 0;}
inline void taskEXIT_CRITICAL(){require(critical,"balanced ISR lock");critical=false;}
inline int xTaskResumeAll(){
    require(scheduler_owned && !critical && !parked,"resume with interrupts restored");
    caught+=pending_ticks;pending_ticks=0;scheduler_owned=false;return 0;
}
