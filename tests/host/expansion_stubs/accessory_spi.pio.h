#pragma once
#include <hardware/pio.h>
inline const pio_program picoos_accessory_spi_program{};
inline pio_sm_config picoos_accessory_spi_program_get_default_config(unsigned) { return {}; }
