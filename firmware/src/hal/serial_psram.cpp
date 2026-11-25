#include "hal/serial_psram.hpp"
#include "hal/expansion_bus.hpp"
#include "hal/aligned_spi_pins.hpp"
#include "hal/picocalc_board.hpp"
#include "serial_psram.pio.h"
#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <pico/stdlib.h>
#include <cstdio>

namespace calc::hal {
namespace {
constexpr auto cs = board::mainboard_psram_cs_pin;
constexpr auto sck = board::mainboard_psram_sck_pin;
constexpr auto mosi = board::mainboard_psram_mosi_pin;
constexpr auto miso = board::mainboard_psram_miso_pin;
constexpr std::uint64_t outputs = (1ULL << cs) | (1ULL << sck) | (1ULL << mosi);
constexpr std::uint64_t pins = outputs | (1ULL << miso);
}
bool SerialPsram::admitted() const {
    return expansion_bus().selected(expansion::Client::memory, mode_==Mode::isolated ?
        expansion::Profile::isolated_memory : expansion::Profile::aligned_memory_w5500);
}
void SerialPsram::bind_pins() {
    if(mode_==Mode::shared_candidate) {
        serial_select_inactive(board::aligned_w5500_cs_pin);
        serial_select_inactive(cs);
    }
    pio_sm_set_pins_with_mask64(pio_,sm_,1ULL<<cs,outputs);
    pio_sm_set_pindirs_with_mask64(pio_,sm_,outputs,pins);
    restore_aligned_spi_lines(pio_,sm_);
    pio_gpio_init(pio_,cs);
}
CalcResult SerialPsram::open() {
    if (!admitted()) return CALC_ERROR_PROFILE_RESTRICTION;
    if (pio_ != nullptr) return CALC_ERROR_INVALID_STATE;
    const CalcResult valid = memory::serial::timing(clock_get_hz(clk_sys), timing_);
    if (valid != CALC_OK) return valid;
    // Claim before touching GPIO. GP2..GP21 fit one PIO GPIO window.
    if (!pio_claim_free_sm_and_add_program_for_gpio_range(
            &picoos_serial_psram_program, &pio_, &sm_, &offset_, mosi, sck - mosi + 1U, true))
        return CALC_ERROR_WOULD_BLOCK;
    config_ = picoos_serial_psram_program_get_default_config(offset_);
    sm_config_set_set_pins(&config_, cs, 1U);
    sm_config_set_sideset_pins(&config_, sck);
    sm_config_set_out_pins(&config_, mosi, 1U);
    sm_config_set_in_pins(&config_, miso);
    sm_config_set_out_shift(&config_, false, true, 32U);
    sm_config_set_in_shift(&config_, false, true, 32U);
    sm_config_set_fifo_join(&config_, PIO_FIFO_JOIN_NONE);
    sm_config_set_clkdiv_int_frac8(&config_, timing_.divider, 0U);
    pio_sm_init(pio_, sm_, offset_, &config_);
    bind_pins();
    return CALC_OK;
}
void SerialPsram::quiesce() {
    pio_sm_set_enabled(pio_, sm_, false);
    pio_sm_set_pins_with_mask64(pio_, sm_, 1ULL << cs, outputs);
    pio_sm_clear_fifos(pio_, sm_);
}
CalcResult SerialPsram::close() {
    if (pio_ == nullptr) return CALC_OK;
    if (!admitted()) return CALC_ERROR_RESOURCE_BUSY;
    quiesce();
    // Switch to preloaded SIO before relinquishing the PIO resource.
    gpio_put(cs, true);
    gpio_set_dir(cs, GPIO_OUT);
    gpio_set_function(cs, GPIO_FUNC_SIO);
    for (const auto pin : {sck, mosi, miso}) {
        gpio_set_dir(pin, GPIO_IN);
        gpio_set_function(pin, GPIO_FUNC_SIO);
        gpio_disable_pulls(pin);
    }
    pio_remove_program_and_unclaim_sm(&picoos_serial_psram_program, pio_, sm_, offset_);
    pio_ = nullptr;
    return CALC_OK;
}
CalcResult SerialPsram::exchange(const memory::serial::Frame& frame,
                               std::array<std::uint32_t, 3>& rx) {
    rx = {};
    if (!admitted()) return CALC_ERROR_PROFILE_RESTRICTION;
    if (pio_ == nullptr) return CALC_ERROR_INVALID_STATE;
    if (clock_get_hz(clk_sys) != timing_.system_hz) return CALC_ERROR_INVALID_STATE;
    if (!memory::serial::valid_frame(frame)) return CALC_ERROR_INVALID_ARGUMENT;
    quiesce();
    // Init clears shift counters and restarts the PC/divider; SM stays off.
    pio_sm_init(pio_, sm_, offset_, &config_);
    if(mode_==Mode::shared_candidate) bind_pins();
    for (const auto word : frame.tx) pio_sm_put(pio_, sm_, word);
    pio_sm_set_enabled(pio_, sm_, true);
    const auto deadline = make_timeout_time_us(1'000U);
    // CPU may be preempted here: the fully queued PIO program still raises CE
    // within its calculated bound, pushes the terminal word, and parks forever.
    while (pio_sm_get_rx_fifo_level(pio_, sm_) < frame.rx_words) {
        if (time_reached(deadline)) {
            // The task may have been descheduled after observing an incomplete
            // FIFO. PIO completes independently: check fresh hardware state
            // before treating elapsed wall time as a stalled transaction.
            const auto received = pio_sm_get_rx_fifo_level(pio_, sm_);
            if (received >= frame.rx_words) break;
            quiesce();
            std::printf("psram_timeout cmd_addr=%08x bits=%u rx=%u need=%u\n",
                static_cast<unsigned>(frame.tx[1]), frame.bits, received, frame.rx_words);
            return CALC_ERROR_IO;
        }
        tight_loop_contents();
    }
    pio_sm_set_enabled(pio_, sm_, false);
    for (unsigned i = 0; i < frame.rx_words; ++i) rx[i] = pio_sm_get(pio_, sm_);
    return CALC_OK;
}
memory::serial::Transport SerialPsram::transport() {
    return {this,
        [](void* self, const memory::serial::Frame& frame, std::array<std::uint32_t, 3>& rx) {
            return static_cast<SerialPsram*>(self)->exchange(frame, rx);
        },
        [](void*, std::uint32_t microseconds) { busy_wait_us_32(microseconds); }};
}
}
