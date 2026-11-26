#include "hal/display.hpp"

#include "hal/picocalc_board.hpp"

#include <calc/font5x7.hpp>

#include <hardware/gpio.h>
#include <hardware/dma.h>
#include <hardware/spi.h>
#include <pico/stdlib.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace calc::hal {
namespace {

constexpr std::uint8_t command_column_address = 0x2a;
constexpr std::uint8_t command_page_address = 0x2b;
constexpr std::uint8_t command_memory_write = 0x2c;

// Use the otherwise-free lower scratch bank; the SDK reserves its upper half
// for the core-1 stack. firmware.ps1 verifies the two regions never overlap.
std::array<std::uint8_t, Display::width * 3> __scratch_x("display_row") row_buffer{};
alignas(4) std::array<std::uint8_t, Display::width * 3 * 4> fill_buffer{};

}  // namespace

bool Display::initialize() {
#if defined(PICOOS_LCD_LAB_FIRMWARE)
    // The isolated physical diagnostic starts without DMA at a conservative
    // clock. Both paths use the same controller initialization and CS timing.
    spi_init(spi1, 6'000'000);
#else
    spi_init(spi1, board::display_spi_hz);
#endif
    spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
#if !defined(PICOOS_LCD_LAB_FIRMWARE)
    fill_dma_ = dma_claim_unused_channel(false);
#endif

    gpio_set_function(board::display_sck_pin, GPIO_FUNC_SPI);
    gpio_set_function(board::display_mosi_pin, GPIO_FUNC_SPI);
    gpio_set_function(board::display_miso_pin, GPIO_FUNC_SPI);
    gpio_set_input_hysteresis_enabled(board::display_miso_pin, true);

    for (const std::uint32_t pin : {board::display_cs_pin, board::display_dc_pin,
                                    board::display_reset_pin}) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_OUT);
        gpio_set_drive_strength(pin, GPIO_DRIVE_STRENGTH_12MA);
    }
    gpio_put(board::display_cs_pin, true);
    gpio_put(board::display_dc_pin, true);
    gpio_put(board::display_reset_pin, true);

    reset_controller();

    constexpr std::uint8_t positive_gamma[] = {
        0x00, 0x03, 0x09, 0x08, 0x16, 0x0a, 0x3f, 0x78,
        0x4c, 0x09, 0x0a, 0x08, 0x16, 0x1a, 0x0f};
    constexpr std::uint8_t negative_gamma[] = {
        0x00, 0x16, 0x19, 0x03, 0x0f, 0x05, 0x32, 0x45,
        0x46, 0x04, 0x0e, 0x0d, 0x35, 0x37, 0x0f};
    constexpr std::uint8_t power_control_1[] = {0x17, 0x15};
    constexpr std::uint8_t power_control_2[] = {0x41};
    constexpr std::uint8_t vcom_control[] = {0x00, 0x12, 0x80};
    constexpr std::uint8_t memory_access[] = {0x48};
    constexpr std::uint8_t pixel_format[] = {0x66};
    constexpr std::uint8_t interface_mode[] = {0x00};
    constexpr std::uint8_t frame_rate[] = {0xa0};
    constexpr std::uint8_t inversion_control[] = {0x02};
    constexpr std::uint8_t display_function[] = {0x02, 0x02, 0x3b};
    constexpr std::uint8_t entry_mode[] = {0xc6};
    constexpr std::uint8_t adjust_control[] = {0xa9, 0x51, 0x2c, 0x82};

    write_command(0xe0, positive_gamma, sizeof(positive_gamma));
    write_command(0xe1, negative_gamma, sizeof(negative_gamma));
    write_command(0xc0, power_control_1, sizeof(power_control_1));
    write_command(0xc1, power_control_2, sizeof(power_control_2));
    write_command(0xc5, vcom_control, sizeof(vcom_control));
    write_command(0x36, memory_access, sizeof(memory_access));
    write_command(0x3a, pixel_format, sizeof(pixel_format));
    write_command(0xb0, interface_mode, sizeof(interface_mode));
    write_command(0xb1, frame_rate, sizeof(frame_rate));
    write_command(0x21, nullptr, 0);
    write_command(0xb4, inversion_control, sizeof(inversion_control));
    write_command(0xb6, display_function, sizeof(display_function));
    write_command(0xb7, entry_mode, sizeof(entry_mode));
    write_command(0xe9, interface_mode, sizeof(interface_mode));
    write_command(0xf7, adjust_control, sizeof(adjust_control));
    write_command(0x11, nullptr, 0);
    sleep_ms(120);
    write_command(0x29, nullptr, 0);
    sleep_ms(120);

    clear(colors::black);
    return true;
}

void Display::reset_controller() {
    gpio_put(board::display_reset_pin, true);
    sleep_ms(10);
    gpio_put(board::display_reset_pin, false);
    sleep_ms(10);
    gpio_put(board::display_reset_pin, true);
    sleep_ms(200);
}

void Display::standby(bool asleep) {
    if(asleep) {
        write_command(0x28,nullptr,0); // Display off, then stop panel scanning/DC-DC.
        write_command(0x10,nullptr,0);
        sleep_ms(120);
    } else {
        write_command(0x11,nullptr,0);
        sleep_ms(120);
        write_command(0x29,nullptr,0);
    }
}

void Display::write_command(std::uint8_t command, const std::uint8_t* data,
                            std::uint32_t data_size) {
    gpio_put(board::display_cs_pin, false);
    gpio_put(board::display_dc_pin, false);
    spi_write_blocking(spi1, &command, 1);
    if (data_size > 0U && data != nullptr) {
        gpio_put(board::display_dc_pin, true);
        spi_write_blocking(spi1, data, data_size);
    }
    gpio_put(board::display_cs_pin, true);
    // ST7365P 4-SPI timing requires CS high for at least 40 ns between
    // transactions. Adjacent SIO writes on RP2350 can be much shorter,
    // particularly between the address commands and RAMWR. A bounded 1 us
    // pause is independent of CPU clock/compiler inlining and negligible
    // compared with the pixel transfer. Lowering the SPI clock cannot fix
    // an out-of-spec software-controlled CS pulse.
    busy_wait_us_32(1);
}

void Display::set_window(int x, int y, int write_width, int write_height) {
    const auto x_end = static_cast<std::uint16_t>(x + write_width - 1);
    const auto y_end = static_cast<std::uint16_t>(y + write_height - 1);
    const std::array<std::uint8_t, 4> columns = {
        static_cast<std::uint8_t>(x >> 8), static_cast<std::uint8_t>(x),
        static_cast<std::uint8_t>(x_end >> 8), static_cast<std::uint8_t>(x_end)};
    const std::array<std::uint8_t, 4> pages = {
        static_cast<std::uint8_t>(y >> 8), static_cast<std::uint8_t>(y),
        static_cast<std::uint8_t>(y_end >> 8), static_cast<std::uint8_t>(y_end)};

    write_command(command_column_address, columns.data(), columns.size());
    write_command(command_page_address, pages.data(), pages.size());
}

void Display::begin_pixel_write(int x, int y, int write_width, int write_height) {
    set_window(x,y,write_width,write_height);
    gpio_put(board::display_cs_pin, false);
    gpio_put(board::display_dc_pin, false);
    spi_write_blocking(spi1, &command_memory_write, 1);
    gpio_put(board::display_dc_pin, true);
}

void Display::end_pixel_write() {
    while (spi_is_busy(spi1)) {
        tight_loop_contents();
    }
    gpio_put(board::display_cs_pin, true);
    busy_wait_us_32(1);
}

void Display::clear(Color color) {
    fill_rectangle(0, 0, width, height, color);
}

#if defined(PICOOS_SCREEN_CAPTURE)
bool Display::read_row(unsigned y,std::span<std::uint8_t> rgb) {
    return y<height && read_region(0,static_cast<int>(y),width,1,rgb);
}
#endif

static bool valid_region(int x,int y,int w,int h,std::size_t bytes) {
    return x>=0 && y>=0 && w>0 && h>0 && w<=Display::width && h<=Display::height &&
        x<=Display::width-w && y<=Display::height-h && bytes==static_cast<std::size_t>(w*h*3);
}

bool Display::read_region(int x,int y,int w,int h,std::span<std::uint8_t> rgb) {
    if(!valid_region(x,y,w,h,rgb.size())) return false;
    // Same RAMRD framing proven by lcd_lab: one dummy byte, RGB666 data.
    // Foreground-only hook: all synchronous pixel/DMA writes have completed.
    const auto previous=spi_get_baudrate(spi1);
    spi_set_baudrate(spi1,1'000'000);
    set_window(x,y,w,h);
    gpio_put(board::display_cs_pin,false);
    gpio_put(board::display_dc_pin,false);
    const std::uint8_t command=0x2e;
    spi_write_blocking(spi1,&command,1);
    gpio_put(board::display_dc_pin,true);
    std::uint8_t dummy{};
    spi_read_blocking(spi1,0xff,&dummy,1);
    const int received=spi_read_blocking(spi1,0xff,rgb.data(),rgb.size());
    end_pixel_write();
    spi_set_baudrate(spi1,previous);
    return received==static_cast<int>(rgb.size());
}

void Display::restore_region(int x,int y,int w,int h,std::span<const std::uint8_t> rgb) {
    if(!valid_region(x,y,w,h,rgb.size())) return;
    begin_pixel_write(x,y,w,h);
    spi_write_blocking(spi1,rgb.data(),rgb.size());
    end_pixel_write();
}

void Display::fill_rectangle(int x, int y, int rectangle_width, int rectangle_height, Color color) {
    if (rectangle_width <= 0 || rectangle_height <= 0) {
        return;
    }

    const int x_start = std::clamp(x, 0, width);
    const int y_start = std::clamp(y, 0, height);
    const int x_end = static_cast<int>(std::clamp<std::int64_t>(
        static_cast<std::int64_t>(x) + rectangle_width, 0, width));
    const int y_end = static_cast<int>(std::clamp<std::int64_t>(
        static_cast<std::int64_t>(y) + rectangle_height, 0, height));
    if (x_start >= x_end || y_start >= y_end) {
        return;
    }

    const int clipped_width = x_end - x_start;
    const int clipped_height = y_end - y_start;
    const std::uint8_t red = static_cast<std::uint8_t>(color >> 16U);
    const std::uint8_t green = static_cast<std::uint8_t>(color >> 8U);
    const std::uint8_t blue = static_cast<std::uint8_t>(color);
    const int pixels = clipped_width * clipped_height;
    const int buffer_pixels = std::min(pixels, static_cast<int>(fill_buffer.size() / 3U));
    for (int pixel = 0; pixel < buffer_pixels; ++pixel) {
        const auto offset = static_cast<std::size_t>(pixel * 3);
        fill_buffer[offset] = red;
        fill_buffer[offset + 1U] = green;
        fill_buffer[offset + 2U] = blue;
    }

    begin_pixel_write(x_start, y_start, clipped_width, clipped_height);
    for (int remaining = pixels; remaining > 0;) {
        const int count = std::min(remaining, buffer_pixels);
        if (!write_pixels(fill_buffer.data(), static_cast<std::uint32_t>(count * 3))) {
            // A partial DMA write may end mid-pixel. Restart the window
            // before retransmitting the entire rectangle over blocking SPI.
            end_pixel_write();
            fill_rectangle(x_start, y_start, clipped_width, clipped_height, color);
            return;
        }
        remaining -= count;
    }
    end_pixel_write();
}

bool Display::write_pixels(const std::uint8_t* data, const std::uint32_t size) {
    if (fill_dma_ < 0 || size < 1'024U) {
        spi_write_blocking(spi1, data, size);
        return true;
    }
    const auto channel = static_cast<unsigned>(fill_dma_);
    auto config = dma_channel_get_default_config(channel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_8);
    channel_config_set_read_increment(&config, true);
    channel_config_set_write_increment(&config, false);
    channel_config_set_dreq(&config, spi_get_dreq(spi1, true));
    auto* spi = spi_get_hw(spi1);
    dma_channel_configure(channel, &config, &spi->dr, data, size, true);
    // At 12.5 MHz an entire fill buffer takes about 2.5 ms. Sleep while
    // DMA feeds SPI1 so input and network work can continue.
    const auto deadline = make_timeout_time_ms(20U);
    bool completed = true;
    while (dma_channel_is_busy(channel)) {
        if (time_reached(deadline)) {
            dma_channel_abort(channel);
            dma_channel_unclaim(channel);
            fill_dma_ = -1;
            completed = false;
            break;
        }
        sleep_us(200U);
    }
    // Match spi_write_blocking's transmit-only FIFO cleanup.
    while (spi_is_busy(spi1)) tight_loop_contents();
    while (spi_is_readable(spi1)) static_cast<void>(spi->dr);
    spi->icr = SPI_SSPICR_RORIC_BITS;
    return completed;
}

void Display::draw_character(int x, int y, std::uint32_t character, Color foreground,
                             Color background, int scale) {
    if (scale <= 0) {
        return;
    }
    const int left = std::max(x, 0);
    const int top = std::max(y, 0);
    const int right = static_cast<int>(std::min<std::int64_t>(width,
        static_cast<std::int64_t>(x) + font5x7::character_advance * static_cast<std::int64_t>(scale)));
    const int bottom = static_cast<int>(std::min<std::int64_t>(height,
        static_cast<std::int64_t>(y) + font5x7::line_advance * static_cast<std::int64_t>(scale)));
    if (left >= right || top >= bottom) return;
    const auto glyph = font5x7::glyph(character);
    begin_pixel_write(left, top, right - left, bottom - top);
    for (int row = top; row < bottom; ++row) {
        const auto gy = (static_cast<std::int64_t>(row) - y) / scale;
        for (int column = left; column < right; ++column) {
            const auto gx = (static_cast<std::int64_t>(column) - x) / scale;
            const bool lit = gy < font5x7::glyph_height && gx < font5x7::glyph_width &&
                (glyph[static_cast<std::size_t>(gy)] &
                 (1U << (font5x7::glyph_width - 1U - gx))) != 0U;
            const Color color = lit ? foreground : background;
            const auto offset = static_cast<std::size_t>((column - left) * 3);
            row_buffer[offset] = static_cast<std::uint8_t>(color >> 16U);
            row_buffer[offset + 1U] = static_cast<std::uint8_t>(color >> 8U);
            row_buffer[offset + 2U] = static_cast<std::uint8_t>(color);
        }
        spi_write_blocking(spi1, row_buffer.data(), static_cast<std::size_t>((right - left) * 3));
    }
    end_pixel_write();
}

void Display::draw_character_transparent(int x, int y, std::uint32_t character, Color foreground,
                                         int scale) {
    if (scale <= 0) {
        return;
    }
    const auto glyph = font5x7::glyph(character);
    for (std::uint32_t row = 0U; row < font5x7::glyph_height; ++row) {
        const auto lit = [&](const int column) {
            return (glyph[row] & (1U << (font5x7::glyph_width - 1U - column))) != 0U;
        };
        for (int column = 0; column < static_cast<int>(font5x7::glyph_width);) {
            if (!lit(column)) { ++column; continue; }
            const int first = column++;
            while (column < static_cast<int>(font5x7::glyph_width) && lit(column)) ++column;
            fill_rectangle(x + first * scale, y + static_cast<int>(row) * scale,
                           (column - first) * scale, scale, foreground);
        }
    }
}

void Display::draw_text(int x, int y, const char* text, Color foreground,
                        Color background, int scale) {
    if (text == nullptr || scale <= 0) {
        return;
    }
    int cursor_x = x;
    int cursor_y = y;
    const std::size_t length = std::strlen(text);
    std::size_t offset = 0U;
    while (offset < length) {
        const auto decoded = font5x7::decode_utf8(text + offset, length - offset);
        offset += decoded.bytes;
        if (decoded.codepoint == '\n') {
            cursor_x = x;
            cursor_y += static_cast<int>(font5x7::line_advance) * scale;
        } else {
            draw_character(cursor_x, cursor_y, decoded.codepoint, foreground, background, scale);
            cursor_x += static_cast<int>(font5x7::character_advance) * scale;
        }
    }
}

void Display::draw_indexed_icon(const int x, const int y,
                                const std::span<const std::uint16_t, 16> palette,
                                const std::span<const std::uint8_t, 512> pixels,
                                const bool transparent_index_zero, const Color background) {
    if (x < 0 || y < 0 || x + 32 > width || y + 32 > height) {
        return;
    }
    begin_pixel_write(x, y, 32, 32);
    for (std::size_t row = 0; row < 32U; ++row) {
        for (std::size_t column = 0; column < 32U; ++column) {
            const std::uint8_t packed = pixels[row * 16U + column / 2U];
            const std::uint8_t index = column % 2U == 0U
                                           ? static_cast<std::uint8_t>(packed >> 4U)
                                           : static_cast<std::uint8_t>(packed & 0x0fU);
            Color color = background;
            if (!transparent_index_zero || index != 0U) {
                const std::uint16_t rgb565 = palette[index];
                const std::uint8_t red5 = static_cast<std::uint8_t>((rgb565 >> 11U) & 0x1fU);
                const std::uint8_t green6 = static_cast<std::uint8_t>((rgb565 >> 5U) & 0x3fU);
                const std::uint8_t blue5 = static_cast<std::uint8_t>(rgb565 & 0x1fU);
                color = rgb(static_cast<std::uint8_t>((red5 << 3U) | (red5 >> 2U)),
                            static_cast<std::uint8_t>((green6 << 2U) | (green6 >> 4U)),
                            static_cast<std::uint8_t>((blue5 << 3U) | (blue5 >> 2U)));
            }
            const std::size_t output = column * 3U;
            row_buffer[output] = static_cast<std::uint8_t>(color >> 16U);
            row_buffer[output + 1U] = static_cast<std::uint8_t>(color >> 8U);
            row_buffer[output + 2U] = static_cast<std::uint8_t>(color);
        }
        spi_write_blocking(spi1, row_buffer.data(), 32U * 3U);
    }
    end_pixel_write();
}

}  // namespace calc::hal
