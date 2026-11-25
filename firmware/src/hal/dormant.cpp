#include "hal/dormant.hpp"
#include <hardware/clocks.h>
#include <hardware/pio.h>
#include <hardware/pll.h>
#include <hardware/powman.h>
#include <hardware/rosc.h>
#include <hardware/structs/pwm.h>
#include <hardware/structs/scb.h>
#include <hardware/sync.h>
#include <hardware/timer.h>
#include <hardware/xosc.h>

namespace calc::hal {
namespace {
bool clocks_idle() {
    // An app-owned waveform must keep running. The CYW43 driver releases
    // its PIO state machine before this point. Unknown PIO programs veto.
    return !((pio0->ctrl | pio1->ctrl | pio2->ctrl) & PIO_CTRL_SM_ENABLE_BITS) &&
        !pwm_hw->en && !timer0_hw->locked && !timer1_hw->locked &&
        !timer0_hw->source && !timer1_hw->source && !timer0_hw->pause && !timer1_hw->pause &&
        clocks_hw->clk[clk_ref].selected == (1U << CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC) &&
        clocks_hw->clk[clk_sys].selected == 2 && (rosc_hw->status & ROSC_STATUS_STABLE_BITS) &&
        !(clocks_hw->resus.ctrl & CLOCKS_CLK_SYS_RESUS_CTRL_ENABLE_BITS);
}

void restore_pll(pll_hw_t* pll, std::uint32_t power) {
    // Dividers and feedback registers are retained. Enable the output only
    // after its VCO has locked again.
    pll->pwr = power | PLL_PWR_POSTDIVPD_BITS;
    if (!(power & (PLL_PWR_PD_BITS | PLL_PWR_VCOPD_BITS))) {
        while (!(pll->cs & PLL_CS_LOCK_BITS)) tight_loop_contents();
    }
    pll->pwr = power;
}

}

bool dormant_slice(DormantClock& clock, std::uint32_t milliseconds) {
    const auto timer_flags = powman_hw->timer;
    if (!clocks_idle() || !powman_timer_is_running() ||
        (timer_flags & (POWMAN_TIMER_ALARM_ENAB_BITS | POWMAN_TIMER_PWRUP_ON_ALARM_BITS)) ||
        !(timer_flags & (POWMAN_TIMER_USING_XOSC_BITS | POWMAN_TIMER_USING_LPOSC_BITS))) return false;

    // Keep the controller-backed wall clock counting; never set its epoch.
    const bool switch_aon = timer_flags & POWMAN_TIMER_USING_XOSC_BITS;
    if (switch_aon) powman_timer_set_1khz_tick_source_lposc();
    const auto start = powman_timer_get_ms();
    if (!clock.anchored) {
        clock = {start, time_us_64(), true, switch_aon};
    }
    const auto sys_power = pll_sys->pwr;
    const auto usb_power = pll_usb->pwr;
    const auto crystal_control = xosc_hw->ctrl;
    auto& system = clocks_hw->clk[clk_sys];
    auto& reference = clocks_hw->clk[clk_ref];
    const auto system_control = system.ctrl;
    const auto reference_control = reference.ctrl;
    // RP2350's timed wake needs clk_ref alive on LPOSC while clk_sys stops
    // on ROSC. Changing only the AON counter's own tick source is insufficient.
    // Move off AUX before modifying its non-glitchless source selector.
    hw_clear_bits(&system.ctrl, CLOCKS_CLK_SYS_CTRL_SRC_BITS);
    while (system.selected != 1) tight_loop_contents();
    hw_write_masked(&system.ctrl, CLOCKS_CLK_SYS_CTRL_AUXSRC_VALUE_ROSC_CLKSRC << CLOCKS_CLK_SYS_CTRL_AUXSRC_LSB,
                    CLOCKS_CLK_SYS_CTRL_AUXSRC_BITS);
    hw_set_bits(&system.ctrl, CLOCKS_CLK_SYS_CTRL_SRC_BITS);
    while (system.selected != 2) tight_loop_contents();
    hw_write_masked(&reference.ctrl, CLOCKS_CLK_REF_CTRL_SRC_VALUE_LPOSC_CLKSRC << CLOCKS_CLK_REF_CTRL_SRC_LSB,
                    CLOCKS_CLK_REF_CTRL_SRC_BITS);
    while (reference.selected != (1U << CLOCKS_CLK_REF_CTRL_SRC_VALUE_LPOSC_CLKSRC)) tight_loop_contents();
    pll_deinit(pll_sys);
    pll_deinit(pll_usb);
    xosc_disable();
    clock_dest_bitset_t original_gates{};
    clock_get_sleep_en_gate(&original_gates);
    auto gates = original_gates;
    clock_dest_bitset_add(&gates, CLK_DEST_REF_POWMAN);
    clock_gate_sleep_en(&gates);
    const auto scr = scb_hw->scr;
    scb_hw->scr = scr | M33_SCR_SLEEPDEEP_BITS;
    powman_enable_alarm_wakeup_at_ms(powman_timer_get_ms() + milliseconds);
    __dsb();
    rosc_set_dormant();
    scb_hw->scr = scr;
    clock_gate_sleep_en(&original_gates);
    powman_disable_alarm_wakeup();
    powman_clear_alarm();
    xosc_hw->ctrl = crystal_control;
    while (!(xosc_hw->status & XOSC_STATUS_STABLE_BITS)) tight_loop_contents();
    reference.ctrl = reference_control;
    while (reference.selected != (1U << CLOCKS_CLK_REF_CTRL_SRC_VALUE_XOSC_CLKSRC)) tight_loop_contents();
    restore_pll(pll_usb, usb_power);
    restore_pll(pll_sys, sys_power);
    hw_clear_bits(&system.ctrl, CLOCKS_CLK_SYS_CTRL_SRC_BITS);
    while (system.selected != 1) tight_loop_contents();
    hw_write_masked(&system.ctrl, system_control, CLOCKS_CLK_SYS_CTRL_AUXSRC_BITS);
    hw_set_bits(&system.ctrl, CLOCKS_CLK_SYS_CTRL_SRC_BITS);
    while (system.selected != 2) tight_loop_contents();
    // Anchor across slices so millisecond rounding does not accrue on every
    // poll. Sample both running timers together after PLL restart.
    const auto target = clock.timer_us + (powman_timer_get_ms() - clock.aon_ms) * 1000;
    const auto now = time_us_64();
    if (target > now && target - now < (milliseconds + 1000ULL) * 1000) {
        const auto skipped = static_cast<std::uint32_t>(target - now);
        advance_dormant_timer(*timer0_hw, timer_time_us_64(timer0_hw), skipped);
        advance_dormant_timer(*timer1_hw, timer_time_us_64(timer1_hw), skipped);
    }
    return true;
}

void end_dormant_clock(DormantClock& clock) {
    if (clock.restore_xosc) powman_timer_set_1khz_tick_source_xosc();
    clock = {};
}
}
