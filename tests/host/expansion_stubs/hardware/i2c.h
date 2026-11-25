#pragma once
#include <cstddef>
#include <cstdint>
struct i2c_inst_t {};
inline i2c_inst_t expansion_i2c{};
inline i2c_inst_t* const i2c0 = &expansion_i2c;
namespace expansion_stub {
inline unsigned i2c_inits{};
inline unsigned i2c_stops{};
inline unsigned i2c_calls{};
inline bool fail_i2c{};
}
inline unsigned i2c_init(i2c_inst_t*, unsigned hz) { ++expansion_stub::i2c_inits; return hz; }
inline void i2c_deinit(i2c_inst_t*) { ++expansion_stub::i2c_stops; }
inline int i2c_write_timeout_us(i2c_inst_t*, std::uint8_t, const std::uint8_t*,
                                 std::size_t n, bool, unsigned) {
    ++expansion_stub::i2c_calls;
    return expansion_stub::fail_i2c ? -1 : static_cast<int>(n);
}
inline int i2c_read_timeout_us(i2c_inst_t*, std::uint8_t, std::uint8_t*,
                                std::size_t n, bool, unsigned) {
    ++expansion_stub::i2c_calls;
    return expansion_stub::fail_i2c ? -1 : static_cast<int>(n);
}
