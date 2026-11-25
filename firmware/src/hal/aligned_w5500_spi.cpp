#include "hal/aligned_w5500_spi.hpp"
#include "hal/expansion_bus.hpp"
#include "hal/aligned_spi_pins.hpp"
#include "hal/picocalc_board.hpp"
#include "accessory_spi.pio.h"
#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <pico/stdlib.h>

namespace calc::hal {
namespace {
constexpr unsigned sck=board::mainboard_psram_sck_pin;
constexpr unsigned mosi=board::mainboard_psram_mosi_pin;
constexpr unsigned miso=board::mainboard_psram_miso_pin;
constexpr unsigned ram_cs=board::mainboard_psram_cs_pin;
constexpr unsigned cs=board::aligned_w5500_cs_pin;
constexpr unsigned reset=board::aligned_w5500_reset_pin;
constexpr auto outputs=(UINT64_C(1)<<sck)|(UINT64_C(1)<<mosi);
void deselect(unsigned pin) {
    // Preload SIO before switching mux, including PSRAM's formerly PIO-owned CS.
    serial_select_inactive(pin);
}
}
bool AlignedW5500Spi::selected() const {
    return ticket_!=0U && expansion_bus().selected(expansion::Client::w5500,
        expansion::Profile::aligned_memory_w5500);
}
void AlignedW5500Spi::bind_pins() {
    deselect(cs); deselect(ram_cs);
    pio_sm_init(pio_,sm_,offset_,&config_);
    restore_aligned_spi_lines(pio_,sm_);
}
void AlignedW5500Spi::quiesce() {
    pio_sm_set_enabled(pio_,sm_,false);
    pio_sm_set_pins_with_mask64(pio_,sm_,0U,outputs);
    pio_sm_clear_fifos(pio_,sm_);
    deselect(cs);
    busy_wait_us_32(1U);
}
CalcResult AlignedW5500Spi::release_turn() {
    const auto result=expansion_bus().end(ticket_);
    if(result==CALC_OK) ticket_=0U;
    else healthy_=false;
    return result;
}
CalcResult AlignedW5500Spi::initialize(std::uint32_t requested_hz) {
    if(requested_hz<100'000U || requested_hz>12'500'000U) return CALC_ERROR_INVALID_ARGUMENT;
    if(session_.state()==accessory::SpiState::selected) return CALC_ERROR_INVALID_STATE;
    auto result=close(); if(result!=CALC_OK) return result;
    const auto hz=clock_get_hz(clk_sys);
    if(hz<60'000'000U || hz>300'000'000U) return CALC_ERROR_UNSUPPORTED;
    result=expansion_bus().acquire(expansion::Client::w5500,lease_);
    if(result!=CALC_OK) return result;
    result=expansion_bus().begin(lease_,ticket_);
    if(result!=CALC_OK) {
        static_cast<void>(expansion_bus().release(lease_)); lease_=0U; return result;
    }
    if(!pio_claim_free_sm_and_add_program_for_gpio_range(&picoos_accessory_spi_program,
            &pio_,&sm_,&offset_,mosi,sck-mosi+1U,true)) {
        const auto ended=release_turn();
        if(ended!=CALC_OK) return ended;
        static_cast<void>(expansion_bus().release(lease_)); lease_=0U;
        return CALC_ERROR_WOULD_BLOCK;
    }
    system_hz_=hz;
    const auto divider=(hz+requested_hz*4U-1U)/(requested_hz*4U);
    actual_hz_=hz/(divider*4U);
    config_=picoos_accessory_spi_program_get_default_config(offset_);
    sm_config_set_out_pins(&config_,mosi,1); sm_config_set_in_pins(&config_,miso);
    sm_config_set_sideset_pins(&config_,sck);
    sm_config_set_out_shift(&config_,false,true,8);
    sm_config_set_in_shift(&config_,false,true,8);
    sm_config_set_fifo_join(&config_,PIO_FIFO_JOIN_NONE);
    sm_config_set_clkdiv_int_frac8(&config_,static_cast<std::uint16_t>(divider),0);
    bind_pins(); quiesce();
    result=session_.configure({requested_hz});
    healthy_=result==CALC_OK;
    const auto ended=release_turn();
    return result==CALC_OK ? ended : result;
}
CalcResult AlignedW5500Spi::begin() {
    if(pio_==nullptr || lease_==0U) return CALC_ERROR_UNSUPPORTED;
    if(!healthy_) return CALC_ERROR_IO;
    if(clock_get_hz(clk_sys)!=system_hz_) { healthy_=false; return CALC_ERROR_INVALID_STATE; }
    if(ticket_!=0U && !operation_) return CALC_ERROR_RESOURCE_BUSY;
    if(session_.state()==accessory::SpiState::selected) return CALC_ERROR_RESOURCE_BUSY;
    CalcResult result=CALC_OK;
    if(!operation_) {
        result=expansion_bus().begin(lease_,ticket_);
        if(result!=CALC_OK) return result;
    }
    result=session_.begin();
    if(result!=CALC_OK) {
        if(!operation_) static_cast<void>(release_turn());
        return result;
    }
    // Restore on EVERY turn; another device may have changed mux and sampler.
    bind_pins(); gpio_put(cs,false); busy_wait_us_32(1U);
    pio_sm_set_enabled(pio_,sm_,true);
    return CALC_OK;
}
CalcResult AlignedW5500Spi::transfer(const std::uint8_t* tx,std::uint8_t* rx,std::size_t size) {
    if(!selected()) return CALC_ERROR_INVALID_STATE;
    auto result=session_.account_transfer(size);
    if(tx==nullptr && rx==nullptr) result=CALC_ERROR_INVALID_ARGUMENT;
    if(result!=CALC_OK) { static_cast<void>(abort()); return result; }
    if(clock_get_hz(clk_sys)!=system_hz_) {
        healthy_=false; static_cast<void>(abort()); return CALC_ERROR_INVALID_STATE;
    }
    std::size_t sent{},received{};
    const auto deadline=make_timeout_time_ms(1'000U);
    while(received<size) {
        bool progressed=false;
        if(sent<size && !pio_sm_is_tx_fifo_full(pio_,sm_)) {
            // Full-word write: MSB-first autopull consumes the upper eight bits.
            pio_sm_put(pio_,sm_,static_cast<std::uint32_t>(tx ? tx[sent] : 0xffU)<<24U);
            ++sent; progressed=true;
        }
        if(!pio_sm_is_rx_fifo_empty(pio_,sm_)) {
            const auto byte=static_cast<std::uint8_t>(pio_sm_get(pio_,sm_));
            if(rx) rx[received]=byte;
            ++received; progressed=true;
        }
        if(!progressed) {
            if(time_reached(deadline)) {
                healthy_=false; static_cast<void>(abort()); return CALC_ERROR_TIMEOUT;
            }
            tight_loop_contents();
        }
    }
    return CALC_OK;
}
CalcResult AlignedW5500Spi::end() {
    if(!selected() || session_.state()!=accessory::SpiState::selected) return CALC_ERROR_INVALID_STATE;
    if(clock_get_hz(clk_sys)!=system_hz_) {
        healthy_=false; static_cast<void>(abort()); return CALC_ERROR_INVALID_STATE;
    }
    // RX completion precedes the final high phase ending. Wait a whole bit
    // period before disabling; the empty-TX OUT instruction parks SCK low.
    busy_wait_us_32((1'000'000U+actual_hz_-1U)/actual_hz_+1U);
    quiesce();
    const auto result=session_.finish();
    CalcResult ended=CALC_OK;
    if(!operation_) ended=release_turn();
    return result==CALC_OK ? ended : result;
}
CalcResult AlignedW5500Spi::abort() {
    if(ticket_==0U) return CALC_OK;
    if(!selected()) return CALC_ERROR_RESOURCE_BUSY;
    if(pio_) quiesce();
    session_.abort();
    if(operation_) return CALC_OK;
    return release_turn();
}
CalcResult AlignedW5500Spi::close() {
    if(operation_) return CALC_ERROR_RESOURCE_BUSY;
    if(lease_==0U) return CALC_OK;
    if(ticket_==0U) {
        const auto begun=expansion_bus().begin(lease_,ticket_);
        if(begun!=CALC_OK) return begun; // retain all ownership, no GPIO side effects
    }
    if(!selected()) return CALC_ERROR_RESOURCE_BUSY;
    if(pio_) {
        quiesce();
        for(const auto pin:{sck,mosi,miso}) {
            gpio_set_dir(pin,GPIO_IN); gpio_set_function(pin,GPIO_FUNC_SIO); gpio_disable_pulls(pin);
        }
        pio_remove_program_and_unclaim_sm(&picoos_accessory_spi_program,pio_,sm_,offset_);
        pio_=nullptr;
    }
    const auto ended=release_turn(); if(ended!=CALC_OK) return ended;
    const auto released=expansion_bus().release(lease_);
    if(released==CALC_OK) { lease_=0U; healthy_=false; actual_hz_=0U; session_.shutdown(); }
    return released;
}
CalcResult AlignedW5500Spi::begin_operation() {
    if(pio_==nullptr || lease_==0U) return CALC_ERROR_UNSUPPORTED;
    if(ticket_!=0U || operation_) return CALC_ERROR_RESOURCE_BUSY;
    if(!healthy_) return CALC_ERROR_IO;
    if(clock_get_hz(clk_sys)!=system_hz_) { healthy_=false; return CALC_ERROR_INVALID_STATE; }
    const auto result=expansion_bus().begin(lease_,ticket_);
    if(result==CALC_OK) operation_=true;
    return result;
}
CalcResult AlignedW5500Spi::end_operation() {
    if(!operation_ || !selected()) return CALC_ERROR_INVALID_STATE;
    const bool unfinished=session_.state()==accessory::SpiState::selected;
    if(unfinished) { quiesce(); session_.abort(); healthy_=false; }
    const auto result=release_turn();
    if(result==CALC_OK) operation_=false;
    // A missing frame end is an owner bug, not a successful network operation.
    if(result!=CALC_OK) return result;
    return unfinished ? CALC_ERROR_INVALID_STATE : CALC_OK;
}
CalcResult AlignedW5500Spi::hard_reset() {
    if(pio_==nullptr || lease_==0U) return CALC_ERROR_UNSUPPORTED;
    if(ticket_!=0U) return CALC_ERROR_RESOURCE_BUSY;
    if(clock_get_hz(clk_sys)!=system_hz_) return CALC_ERROR_INVALID_STATE;
    const auto begun=expansion_bus().begin(lease_,ticket_);
    if(begun!=CALC_OK) return begun;
    quiesce(); deselect(ram_cs); deselect(reset);
    // Same conservative 5 ms low / 250 ms settling used in the proven loose
    // RP2040 lab, but on GP28. GP21 is NEVER used as reset on this candidate.
    if(reset_requests_!=UINT32_MAX)++reset_requests_;
    gpio_put(reset,false); busy_wait_us_32(5'000U);
    gpio_put(reset,true); busy_wait_us_32(250'000U);
    session_.abort(); healthy_=true;
    return release_turn();
}
network::w5500::SpiTransport AlignedW5500Spi::interface() {
    return {this,[](void* p){return static_cast<AlignedW5500Spi*>(p)->begin();},
        [](void* p,const std::uint8_t* tx,std::uint8_t* rx,std::size_t n){return static_cast<AlignedW5500Spi*>(p)->transfer(tx,rx,n);},
        [](void* p){return static_cast<AlignedW5500Spi*>(p)->end();},
        [](void* p){static_cast<void>(static_cast<AlignedW5500Spi*>(p)->abort());}};
}
}
