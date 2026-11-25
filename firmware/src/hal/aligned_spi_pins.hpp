#pragma once
#include "hal/picocalc_board.hpp"
#include <hardware/gpio.h>
#include <hardware/pio.h>

namespace calc::hal {
// Caller holds the selected memory/W5500 transaction and has disabled its SM.
// Both chips must be deselected before changing these shared-line settings.
inline void serial_select_inactive(unsigned pin) {
    gpio_put(pin,true); gpio_set_dir(pin,GPIO_OUT); gpio_set_function(pin,GPIO_FUNC_SIO);
}
inline void restore_aligned_spi_lines(PIO pio,unsigned sm) {
    constexpr auto out=(UINT64_C(1)<<board::mainboard_psram_sck_pin)|
                       (UINT64_C(1)<<board::mainboard_psram_mosi_pin);
    constexpr auto in=UINT64_C(1)<<board::mainboard_psram_miso_pin;
    pio_sm_set_pins_with_mask64(pio,sm,0U,out);
    pio_sm_set_pindirs_with_mask64(pio,sm,out,out|in);
    pio_set_input_sync_bypass_with_mask64(pio,in,0U);
    pio_gpio_init(pio,board::mainboard_psram_mosi_pin);
    pio_gpio_init(pio,board::mainboard_psram_miso_pin);
    pio_gpio_init(pio,board::mainboard_psram_sck_pin);
}
}
