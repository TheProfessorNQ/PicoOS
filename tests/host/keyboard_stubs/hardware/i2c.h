#pragma once
#include <cstddef>
#include <cstdint>
struct i2c_inst_t {};
inline constexpr unsigned I2C_IC_RAW_INTR_STAT_STOP_DET_BITS = 1U << 9;
struct i2c_hw_t { unsigned raw_intr_stat{I2C_IC_RAW_INTR_STAT_STOP_DET_BITS}; volatile unsigned clr_stop_det{}; };
inline i2c_hw_t keyboard_i2c_hw;
inline i2c_hw_t* i2c_get_hw(i2c_inst_t*) { return &keyboard_i2c_hw; }
inline i2c_inst_t keyboard_i2c{};
inline i2c_inst_t* const i2c1 = &keyboard_i2c;
unsigned i2c_init(i2c_inst_t*, unsigned);
unsigned i2c_set_baudrate(i2c_inst_t*, unsigned);
int i2c_write_timeout_us(i2c_inst_t*, std::uint8_t, const std::uint8_t*, std::size_t, bool, unsigned);
int i2c_read_timeout_us(i2c_inst_t*, std::uint8_t, std::uint8_t*, std::size_t, bool, unsigned);
