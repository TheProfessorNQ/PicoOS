#pragma once
#include <hardware/pio.h>
inline constexpr pio_program picoos_serial_psram_program{};
inline pio_sm_config picoos_serial_psram_program_get_default_config(unsigned) { return {}; }
