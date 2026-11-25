#ifndef CALC_FIRMWARE_HAL_PICOCALC_BOARD_HPP
#define CALC_FIRMWARE_HAL_PICOCALC_BOARD_HPP

#include <cstdint>

namespace calc::hal::board {

inline constexpr std::uint32_t display_sck_pin = 10;
inline constexpr std::uint32_t display_mosi_pin = 11;
inline constexpr std::uint32_t display_miso_pin = 12;
inline constexpr std::uint32_t display_cs_pin = 13;
inline constexpr std::uint32_t display_dc_pin = 14;
inline constexpr std::uint32_t display_reset_pin = 15;
// ST7365P 4-SPI write-cycle minimum is 66 ns (about 15.15 MHz).
// Use 12.5 MHz at the standard 150 MHz peripheral clock; upstream's 25 MHz
// works on the test unit after the CS fix but exceeds that published limit.
inline constexpr std::uint32_t display_spi_hz = 12'500'000;

inline constexpr std::uint32_t keyboard_sda_pin = 6;
inline constexpr std::uint32_t keyboard_scl_pin = 7;
inline constexpr std::uint8_t keyboard_i2c_address = 0x1f;
inline constexpr std::uint32_t keyboard_i2c_hz = 10'000;

inline constexpr std::uint32_t sd_miso_pin = 16;
inline constexpr std::uint32_t sd_cs_pin = 17;
inline constexpr std::uint32_t sd_sck_pin = 18;
inline constexpr std::uint32_t sd_mosi_pin = 19;

// Mainboard U301, distinct from any compute-module QMI memory. Shared pins
// require profile admission. Existing accessory SPI mapping is not migrated yet.
inline constexpr std::uint32_t mainboard_psram_cs_pin = 20;
inline constexpr std::uint32_t mainboard_psram_sck_pin = 21;
inline constexpr std::uint32_t mainboard_psram_mosi_pin = 2;
inline constexpr std::uint32_t mainboard_psram_miso_pin = 3;
// Private aligned Ethernet candidate; production activation remains disabled.
inline constexpr std::uint32_t aligned_w5500_cs_pin = 5;
inline constexpr std::uint32_t aligned_w5500_reset_pin = 28;

// J703 accessory bus. PicoOS drives this through PIO so the SD card retains
// exclusive ownership of the fixed-function SPI0 controller on GP16-GP19.
inline constexpr std::uint32_t accessory_spi_sck_pin = 2;
inline constexpr std::uint32_t accessory_spi_mosi_pin = 3;
inline constexpr std::uint32_t accessory_spi_miso_pin = 4;
inline constexpr std::uint32_t accessory_spi_cs_pin = 5;
inline constexpr std::uint32_t accessory_i2c_sda_pin = 28;
inline constexpr std::uint32_t accessory_i2c_scl_pin = 21;

inline constexpr std::uint32_t audio_left_pin = 26;
inline constexpr std::uint32_t audio_right_pin = 27;

static_assert(accessory_spi_mosi_pin == accessory_spi_sck_pin + 1U);
static_assert(accessory_spi_miso_pin == accessory_spi_sck_pin + 2U);

}  // namespace calc::hal::board

#endif
