#pragma once
#include <cstdint>
#include <array>
using io_rw_8 = volatile std::uint8_t;
using io_ro_8 = const volatile std::uint8_t;
struct pio_hw_t { volatile std::uint32_t txf[4]{}; volatile std::uint32_t rxf[4]{}; };
using PIO = pio_hw_t*;
struct pio_sm_config {
    unsigned set_pin{}, side_pin{}, out_pin{}, in_pin{}, out_threshold{}, in_threshold{}, divider{};
    unsigned fifo_join{99U};
    bool out_right{}, in_right{}, autopull{}, autopush{};
};
inline constexpr unsigned PIO_FIFO_JOIN_NONE = 0;
struct pio_program {};
namespace expansion_stub {
inline pio_hw_t pio{};
inline pio_hw_t second_pio{};
inline bool split_pio_blocks{};
inline std::array<PIO,32> mux_owners{};
inline unsigned sm_bit(PIO owner,unsigned sm) { return 1U<<(sm+(owner==&second_pio?4U:0U)); }
inline bool allow_pio{};
inline unsigned claims{};
inline unsigned removals{};
inline unsigned allocated_sms{}, active_sms{};
inline bool overlapping_sms{}, removed_active_sm{};
inline bool enabled{}, bad_preload{}, complete_burst{};
inline unsigned queued{}, read_index{}, set_enables{};
inline unsigned psram_incomplete_observations{};
inline std::array<std::uint32_t, 4> words{};
inline pio_sm_config last_config{};
inline std::uint64_t output_latches{};
inline unsigned claim_first{},claim_count{},mux_calls{};
inline std::uint64_t sync_bypass{};
inline bool stream_loopback{};
inline std::uint8_t (*spi_byte)(std::uint8_t){};
inline unsigned stream_fail_after=~0U;
inline bool streaming() { return stream_loopback && last_config.out_threshold==8U; }
}
inline bool pio_claim_free_sm_and_add_program_for_gpio_range(
    const pio_program*, PIO* pio, unsigned* sm, unsigned* offset, unsigned first, unsigned count, bool) {
    ++expansion_stub::claims;
    expansion_stub::claim_first=first; expansion_stub::claim_count=count;
    if (!expansion_stub::allow_pio) return false;
    const unsigned first_sm=expansion_stub::split_pio_blocks && expansion_stub::allocated_sms!=0U ? 4U : 0U;
    for(unsigned i=first_sm;i<first_sm+4U;++i) {
        if((expansion_stub::allocated_sms&(1U<<i))==0U) {
            expansion_stub::allocated_sms|=1U<<i;
            *pio=i<4U?&expansion_stub::pio:&expansion_stub::second_pio;
            *sm=i%4U; *offset=(i%4U)*8U; return true;
        }
    }
    return false;
}
inline void sm_config_set_set_pins(pio_sm_config* c, unsigned pin, unsigned) { c->set_pin = pin; }
inline void sm_config_set_out_pins(pio_sm_config* c, unsigned pin, unsigned) { c->out_pin = pin; }
inline void sm_config_set_in_pins(pio_sm_config* c, unsigned pin) { c->in_pin = pin; }
inline void sm_config_set_sideset_pins(pio_sm_config* c, unsigned pin) { c->side_pin = pin; }
inline void sm_config_set_out_shift(pio_sm_config* c, bool right, bool automatic, unsigned threshold) {
    c->out_right = right; c->autopull = automatic; c->out_threshold = threshold;
}
inline void sm_config_set_in_shift(pio_sm_config* c, bool right, bool automatic, unsigned threshold) {
    c->in_right = right; c->autopush = automatic; c->in_threshold = threshold;
}
inline void sm_config_set_fifo_join(pio_sm_config* c, unsigned join) { c->fifo_join = join; }
inline void sm_config_set_clkdiv_int_frac8(pio_sm_config* c, unsigned divider, unsigned) { c->divider = divider; }
inline void sm_config_set_clkdiv(pio_sm_config*, float) {}
inline void pio_sm_set_pins_with_mask64(PIO, unsigned, std::uint64_t values, std::uint64_t mask) {
    expansion_stub::output_latches = (expansion_stub::output_latches & ~mask) | (values & mask);
}
inline void pio_sm_set_pindirs_with_mask64(PIO, unsigned, std::uint64_t, std::uint64_t) {}
inline void pio_gpio_init(PIO owner, unsigned pin) {
    ++expansion_stub::mux_calls; expansion_stub::mux_owners[pin]=owner;
}
inline void pio_set_input_sync_bypass_with_mask64(PIO, std::uint64_t mask, std::uint64_t value) {
    expansion_stub::sync_bypass=(expansion_stub::sync_bypass&~mask)|(value&mask);
}
inline void pio_sm_init(PIO owner, unsigned sm, unsigned, const pio_sm_config* c) {
    expansion_stub::active_sms&=~expansion_stub::sm_bit(owner,sm);
    expansion_stub::last_config = *c; expansion_stub::enabled = false;
    expansion_stub::queued = 0; expansion_stub::read_index = 0;
}
inline void pio_sm_set_enabled(PIO owner, unsigned sm, bool enabled) {
    if(enabled) expansion_stub::active_sms|=expansion_stub::sm_bit(owner,sm);
    else expansion_stub::active_sms&=~expansion_stub::sm_bit(owner,sm);
    const auto active=expansion_stub::active_sms;
    if((active&(active-1U))!=0U) expansion_stub::overlapping_sms=true;
    expansion_stub::enabled = enabled;
    if (enabled) ++expansion_stub::set_enables;
}
inline void pio_sm_clear_fifos(PIO, unsigned) { expansion_stub::queued = 0; expansion_stub::read_index = 0; }
inline void pio_sm_put(PIO, unsigned, std::uint32_t value) {
    if(expansion_stub::streaming()) {
        if(!expansion_stub::enabled || expansion_stub::queued-expansion_stub::read_index>=4U)
            expansion_stub::bad_preload=true;
        else {
            const auto byte=static_cast<std::uint8_t>(value>>24U);
            expansion_stub::words[expansion_stub::queued++%4U]=expansion_stub::spi_byte ?
                expansion_stub::spi_byte(byte) : byte;
        }
        return;
    }
    if (expansion_stub::enabled || expansion_stub::queued >= 4U) expansion_stub::bad_preload = true;
    else expansion_stub::words[expansion_stub::queued++] = value;
}
inline unsigned pio_sm_get_rx_fifo_level(PIO, unsigned) {
    if (expansion_stub::psram_incomplete_observations != 0U) {
        --expansion_stub::psram_incomplete_observations;
        return 0U;
    }
    if (!expansion_stub::complete_burst || expansion_stub::queued != 4U) return 0U;
    return (expansion_stub::words[0] + 1U) / 32U + 1U;
}
inline std::uint32_t pio_sm_get(PIO, unsigned) {
    if(expansion_stub::streaming()) return expansion_stub::words[expansion_stub::read_index++%4U];
    return expansion_stub::read_index++ == 1U ? 0x0d5d0000U : 0U;
}
// Deliberately stalled FIFO; validates timeout/abort, not successful wire I/O.
inline bool pio_sm_is_tx_fifo_full(PIO, unsigned) {
    return !expansion_stub::streaming() || !expansion_stub::complete_burst ||
        expansion_stub::queued>=expansion_stub::stream_fail_after ||
        expansion_stub::queued-expansion_stub::read_index>=4U;
}
inline bool pio_sm_is_rx_fifo_empty(PIO, unsigned) {
    return !expansion_stub::streaming() || !expansion_stub::complete_burst ||
        expansion_stub::read_index==expansion_stub::queued;
}
inline void pio_remove_program_and_unclaim_sm(const pio_program*, PIO owner, unsigned sm, unsigned) {
    if((expansion_stub::active_sms&expansion_stub::sm_bit(owner,sm))!=0U) expansion_stub::removed_active_sm=true;
    expansion_stub::allocated_sms&=~expansion_stub::sm_bit(owner,sm);
    ++expansion_stub::removals;
}
