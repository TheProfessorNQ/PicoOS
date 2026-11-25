#include "hal/standby.hpp"
#include <FreeRTOS.h>
#include <task.h>
#include <hardware/clocks.h>
#include <hardware/dma.h>
#include <hardware/irq.h>
#include <hardware/structs/scb.h>
#include <hardware/structs/systick.h>
#include <hardware/structs/nvic.h>
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include <tusb.h>
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#include <hardware/sync.h>
#include <hardware/timer.h>
#include <pico/flash.h>
#include <pico/time.h>

// Both FreeRTOS idle tasks must actually sleep, including outside standby.
// SysTick and peripheral interrupts remain enabled; no timing contract changes.
extern "C" void vApplicationIdleHook() { __dsb(); __wfi(); }
extern "C" void vApplicationPassiveIdleHook() { __dsb(); __wfi(); }

namespace calc::hal {
namespace {
// With forced VBUS sensing, TinyUSB's connected flag survives cable removal.
// Bus suspend (no SOFs) distinguishes that idle bus from an actively serviced host.
bool usb_active() { return tud_connected() && !tud_suspended(); }
struct Slice { unsigned alarm; std::uint32_t ms; StandbySleepStats& stats; DormantClock* clock; bool slept{}; std::uint64_t elapsed{}; };
void sleep_locked(void* context) {
    auto& s=*static_cast<Slice*>(context);
    auto& stats=s.stats;
    // The existing flash-safe rendezvous parks core1 and masks core0 IRQs.
    // It is also suitable for an interval with XIP retained and no flash writes.
    // Check AFTER rendezvous: a peripheral operation may have begun meanwhile.
    if (usb_active()) { ++stats.usb; return; }
    for(unsigned c=0;c<NUM_DMA_CHANNELS;++c) if(dma_channel_is_busy(c)) { ++stats.dma; return; }
    const auto irq=timer_hardware_alarm_get_irq_num(timer1_hw,s.alarm);
    constexpr unsigned words=(NUM_IRQS+31U)/32U;
    std::uint32_t enabled[words]{};
    for(unsigned n=0;n<words;++n) { enabled[n]=irq_get_mask_n(n); irq_set_mask_n_enabled(n,enabled[n],false); }
    const auto tick=systick_hw->csr;
    systick_hw->csr=0; // Do not lose 100 SysTicks and silently stop RTOS time.
    // A pending system exception would wake WFI immediately forever. Preserve
    // that scheduler work instead of clearing its interrupt to force sleep.
    if(scb_hw->icsr & (M33_ICSR_PENDSTSET_BITS|M33_ICSR_PENDSVSET_BITS)) {
        ++stats.scheduler;
        systick_hw->csr=tick;
        for(unsigned n=0;n<words;++n) irq_set_mask_n_enabled(n,enabled[n],true);
        return;
    }
    const auto scr=scb_hw->scr;
    if (s.clock) {
        const auto start=time_us_64();
        if (dormant_slice(*s.clock,s.ms)) {
            s.elapsed=time_us_64()-start;
            s.slept=true;
            ++stats.slept;
            ++stats.dormant_slices;
            stats.microseconds+=s.elapsed;
            stats.dormant_microseconds+=s.elapsed;
            systick_hw->csr=tick;
            for(unsigned n=0;n<words;++n) irq_set_mask_n_enabled(n,enabled[n],true);
            return;
        }
    }
    clock_dest_bitset_t previous{}; clock_get_sleep_en_gate(&previous);
    auto keep=clock_dest_bitset_none();
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_TIMER0);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_TIMER1);
    clock_dest_bitset_add(&keep,CLK_DEST_REF_TICKS);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_WATCHDOG);
    // Preserve attach/reset detection while the host is absent. Gating these
    // can miss a cable insertion during a sleep slice and strand enumeration.
    // This matches the pinned SDK's TinyUSB sleep-clock policy.
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_USBCTRL);
    clock_dest_bitset_add(&keep,CLK_DEST_USB);
    // A retained app may own a hardware waveform or GPIO accessory. Preserve
    // its timing/output; never power off or change arbitrary header pins.
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_PIO0);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_PIO1);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_PIO2);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_PWM);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_I2C0);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_I2C1);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_SPI0);
    clock_dest_bitset_add(&keep,CLK_DEST_SYS_SPI1);
    clock_dest_bitset_add(&keep,CLK_DEST_PERI_SPI0);
    clock_dest_bitset_add(&keep,CLK_DEST_PERI_SPI1);
    const auto began=time_us_64();
    timer1_hw->intr=1U<<s.alarm;
    irq_clear(irq);
    timer1_hw->inte |= 1U<<s.alarm;
    timer1_hw->alarm[s.alarm]=timer1_hw->timerawl+s.ms*1000U;
    irq_set_enabled(irq,true);
    irq_set_enabled(USBCTRL_IRQ,true);
    clock_gate_sleep_en(&keep);
    scb_hw->scr=scr|M33_SCR_SLEEPDEEP_BITS;
    // PRIMASK remains set: the enabled timer IRQ wakes WFI but its handler
    // cannot execute. No SDK callback, scheduler or allocation runs here.
    while(!(timer1_hw->intr & (1U<<s.alarm)) &&
          !(nvic_hw->ispr[USBCTRL_IRQ/32U] & (1U<<(USBCTRL_IRQ%32U)))) { __dsb(); __wfi(); }
    scb_hw->scr=scr;
    clock_gate_sleep_en(&previous);
    timer1_hw->armed=1U<<s.alarm;
    timer1_hw->inte &= ~(1U<<s.alarm);
    timer1_hw->intr=1U<<s.alarm;
    irq_set_enabled(irq,false); irq_clear(irq);
    irq_set_enabled(USBCTRL_IRQ,false); // Pending USB work runs after mask restore.
    s.elapsed=time_us_64()-began;
    systick_hw->csr=tick;
    for(unsigned n=0;n<words;++n) irq_set_mask_n_enabled(n,enabled[n],true);
    s.slept=true;
    ++stats.slept;
    stats.microseconds+=s.elapsed;
}
}
bool detach_idle_usb() { return !usb_active() && tud_disconnect(); }
void reconnect_standby_usb() { tud_connect(); }

bool standby_sleep_slice(std::uint32_t milliseconds, StandbySleepStats& stats, DormantClock* clock) {
    if(milliseconds==0 || milliseconds>100) return false;
    if(usb_active()) { ++stats.usb; return false; }
    static int alarm=timer_hardware_alarm_claim_unused(timer1_hw,false);
    if(alarm<0) return false;
    Slice slice{static_cast<unsigned>(alarm),milliseconds,stats,clock};
    // One pinned foreground owner, same persistent rendezvous as flash writes.
    const auto result=flash_safe_execute(sleep_locked,&slice,20);
    if(result!=PICO_OK)++stats.rendezvous;
    if(slice.slept) {
        static std::uint64_t remainder{};
        const auto elapsed=slice.elapsed+remainder;
        const auto ticks=elapsed/(1'000'000U/configTICK_RATE_HZ);
        remainder=elapsed%(1'000'000U/configTICK_RATE_HZ);
        if(ticks) {
            // xTaskCatchUpTicks asserts scheduler-not-suspended BEFORE taking
            // the SMP task lock. Core1 is running again and may own that lock.
            // Acquire it through the kernel first, then pend the missing ticks
            // just as the port's SysTick handler does while scheduling is held.
            // Resume drains them normally (including expired delays/timeouts).
            // Never take this lock inside the parked/IRQ-masked sleep callback.
            static_assert(configUSE_TICK_HOOK==0, "Sleep replay must not run ISR-only tick hooks");
            vTaskSuspendAll();
            taskENTER_CRITICAL();
            for(TickType_t n=0;n<static_cast<TickType_t>(ticks);++n)
                static_cast<void>(xTaskIncrementTick());
            taskEXIT_CRITICAL();
            static_cast<void>(xTaskResumeAll());
        }
    }
    return result==PICO_OK && slice.slept;
}
}
