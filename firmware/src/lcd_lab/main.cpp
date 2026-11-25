#include "hal/display.hpp"
#include "hal/picocalc_board.hpp"

#include <hardware/spi.h>
#include <pico/bootrom.h>
#include <pico/stdlib.h>

#include <array>
#include <cstdio>
#include <cstring>

namespace {
namespace board = calc::hal::board;
calc::hal::Display display;
std::uint32_t write_hz = 6'000'000;

void command_data(const std::uint8_t command, const std::uint8_t* data = nullptr,
                  const std::size_t count = 0) {
    gpio_put(board::display_dc_pin, false);
    spi_write_blocking(spi1, &command, 1);
    gpio_put(board::display_dc_pin, true);
    if (count != 0) spi_write_blocking(spi1, data, count);
}

void window(const int x, const int y, const int end_x, const int end_y) {
    const std::uint8_t columns[]{static_cast<std::uint8_t>(x >> 8),
        static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(end_x >> 8),
        static_cast<std::uint8_t>(end_x)};
    const std::uint8_t rows[]{static_cast<std::uint8_t>(y >> 8),
        static_cast<std::uint8_t>(y), static_cast<std::uint8_t>(end_y >> 8),
        static_cast<std::uint8_t>(end_y)};
    command_data(0x2a, columns, sizeof(columns));
    command_data(0x2b, rows, sizeof(rows));
}

void read_pixel(const int x, const int y) {
    spi_set_baudrate(spi1, 1'000'000);
    gpio_put(board::display_cs_pin, false);
    window(x, y, x, y);
    command_data(0x2e);
    // RAMRD has one dummy byte, followed by RGB bytes (upstream read_buffer_spi).
    std::array<std::uint8_t, 4> raw{};
    spi_read_blocking(spi1, 0xff, raw.data(), raw.size());
    gpio_put(board::display_cs_pin, true);
    spi_set_baudrate(spi1, write_hz);
    std::printf("RAM pixel (%d,%d) dummy=%02X data=%02X %02X %02X\n", x, y,
        static_cast<unsigned>(raw[0]), static_cast<unsigned>(raw[1]),
        static_cast<unsigned>(raw[2]), static_cast<unsigned>(raw[3]));
}

void raw_white() {
    // Independent of Display drawing: upstream-style single-CS address+pixel
    // transaction, conservative 1 MHz, no DMA, full white 320x320 image.
    spi_set_baudrate(spi1, 1'000'000);
    gpio_put(board::display_cs_pin, false);
    window(0, 0, 319, 319);
    command_data(0x2c);
    std::array<std::uint8_t, 960> row;
    row.fill(0xff);
    for (int y = 0; y < 320; ++y) spi_write_blocking(spi1, row.data(), row.size());
    gpio_put(board::display_cs_pin, true);
    spi_set_baudrate(spi1, write_hz);
}

void report_register(const char* name, const std::uint8_t command) {
    // ST7365P datasheet section 8.4.2.2: these single-byte serial
    // register reads have no dummy byte (the parallel interface does).
    // Retain a second raw byte to diagnose other controller/read protocols;
    // a constant 00/FF is not by itself proof of a damaged display.
    std::array<std::uint8_t, 2> raw{};
    spi_set_baudrate(spi1, 1'000'000);
    gpio_put(board::display_cs_pin, false);
    gpio_put(board::display_dc_pin, false);
    spi_write_blocking(spi1, &command, 1);
    gpio_put(board::display_dc_pin, true);
    spi_read_blocking(spi1, 0, raw.data(), raw.size());
    gpio_put(board::display_cs_pin, true);
    spi_set_baudrate(spi1, write_hz);
    std::printf("LCD %s cmd=%02X raw=%02X %02X\n", name,
                static_cast<unsigned>(command), static_cast<unsigned>(raw[0]),
                static_cast<unsigned>(raw[1]));
}

void report() {
    std::printf("PicoOS LCD diagnostic v3 (CS pause) uptime_ms=%llu SPI1=%luHz DMA=off\n",
                static_cast<unsigned long long>(time_us_64() / 1000U),
                static_cast<unsigned long>(spi_get_baudrate(spi1)));
    std::printf("Pins SCK=GP10 MOSI=GP11 MISO=GP12 CS=GP13 DC=GP14 RESET=GP15\n");
    report_register("MADCTL (ST expected 48)", 0x0b);
    report_register("COLMOD (ST expected 66)", 0x0c);
    report_register("POWER", 0x0a);
    report_register("ID1", 0xda);
    report_register("ID2", 0xdb);
    report_register("ID3", 0xdc);
    read_pixel(32, 100);
    read_pixel(144, 100);
    read_pixel(240, 100);
    std::printf("USB: STATUS REDRAW RAW WHITE RED GREEN BLUE CLOCK1 CLOCK6 CLOCK25 BOOTSEL\n");
    std::fflush(stdout);
}

void pattern() {
    using namespace calc::hal;
    display.clear(colors::black);
    display.fill_rectangle(0, 0, 320, 3, colors::white);
    display.fill_rectangle(0, 317, 320, 3, colors::white);
    display.fill_rectangle(0, 0, 3, 320, colors::white);
    display.fill_rectangle(317, 0, 3, 320, colors::white);
    display.draw_text(16, 20, "PicoOS LCD TEST", colors::white, colors::black);
    display.draw_text(16, 48, "USB test / DMA OFF", colors::white, colors::black);
    display.fill_rectangle(16, 84, 96, 100, rgb(255, 0, 0));
    display.fill_rectangle(112, 84, 96, 100, rgb(0, 255, 0));
    display.fill_rectangle(208, 84, 96, 100, rgb(0, 0, 255));
    display.draw_text(48, 194, "R", colors::white, colors::black);
    display.draw_text(152, 194, "G", colors::white, colors::black);
    display.draw_text(248, 194, "B", colors::white, colors::black);
    for (int step = 0; step < 16; ++step) {
        const auto level = static_cast<std::uint8_t>(step * 17);
        display.fill_rectangle(16 + step * 18, 226, 18, 32, rgb(level, level, level));
    }
    display.draw_text(16, 278, "USB diagnostics ready", colors::white, colors::black);
}
} // namespace

int main() {
    stdio_init_all();
    // Isolate LCD from RTOS, SD, Wi-Fi, keyboard and app loading.
    if (!display.initialize()) return 1;
    pattern();
    std::array<char, 32> command{};
    std::size_t length = 0;
    bool overflow = false;
    auto next_report = make_timeout_time_ms(1000);
    for (;;) {
        const int input = getchar_timeout_us(1000);
        if (input == '\n' || input == '\r') {
            command[length] = '\0';
            if (!overflow && length != 0) {
                if (std::strcmp(command.data(), "BOOTSEL") == 0) {
                    std::printf("Entering Pico BOOTSEL\n");
                    std::fflush(stdout);
                    sleep_ms(100);
                    reset_usb_boot(0, 0);
                } else if (std::strcmp(command.data(), "REDRAW") == 0) {
                    pattern();
                } else if (std::strcmp(command.data(), "RAW") == 0) {
                    raw_white();
                } else if (std::strcmp(command.data(), "WHITE") == 0) {
                    display.clear(calc::hal::colors::white);
                } else if (std::strcmp(command.data(), "RED") == 0) {
                    display.clear(calc::hal::rgb(255, 0, 0));
                } else if (std::strcmp(command.data(), "GREEN") == 0) {
                    display.clear(calc::hal::rgb(0, 255, 0));
                } else if (std::strcmp(command.data(), "BLUE") == 0) {
                    display.clear(calc::hal::rgb(0, 0, 255));
                } else if (std::strcmp(command.data(), "CLOCK1") == 0 ||
                           std::strcmp(command.data(), "CLOCK6") == 0 ||
                           std::strcmp(command.data(), "CLOCK25") == 0) {
                    write_hz = command[5] == '1' ? 1'000'000 :
                               command[5] == '6' ? 6'000'000 : 25'000'000;
                    spi_set_baudrate(spi1, write_hz);
                    pattern();
                } else if (std::strcmp(command.data(), "STATUS") != 0) {
                    std::printf("Unknown command\n");
                }
                report();
            }
            length = 0;
            overflow = false;
        } else if (input >= 0) {
            if (length + 1 < command.size()) command[length++] = static_cast<char>(input);
            else overflow = true;
        }
        if (time_reached(next_report)) {
            report();
            next_report = make_timeout_time_ms(5000);
        }
    }
}
