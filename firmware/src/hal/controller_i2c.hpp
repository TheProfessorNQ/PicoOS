#pragma once
#include "hal/i2c_read_completion.hpp"
#include <hardware/i2c.h>
#include <pico/error.h>
#include <pico/stdlib.h>

namespace calc::hal {
inline int controller_read_stopped(i2c_inst_t* instance, std::uint8_t address,
                                   std::uint8_t* bytes, std::size_t size,
                                   std::uint32_t timeout_us) {
    struct Bus {
        i2c_inst_t* instance;
        std::uint8_t address;
        std::uint8_t* bytes;
        std::size_t size;
        std::uint64_t now_us() { return time_us_64(); }
        void clear_stop() { (void)i2c_get_hw(instance)->clr_stop_det; }
        bool stopped() { return (i2c_get_hw(instance)->raw_intr_stat & I2C_IC_RAW_INTR_STAT_STOP_DET_BITS) != 0; }
        int read(std::uint32_t timeout) {
            return i2c_read_timeout_us(instance, address, bytes, size, false, timeout);
        }
        void poll() { tight_loop_contents(); }
    } bus{instance, address, bytes, size};
    return read_with_stop(bus, timeout_us, PICO_ERROR_TIMEOUT);
}
}
