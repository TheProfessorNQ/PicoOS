#ifndef CALC_FIRMWARE_HAL_DISPLAY_HPP
#define CALC_FIRMWARE_HAL_DISPLAY_HPP

#include <cstdint>
#include <span>

namespace calc::hal {

using Color = std::uint32_t;

[[nodiscard]] constexpr Color rgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    return (static_cast<Color>(red) << 16U) |
           (static_cast<Color>(green) << 8U) |
           static_cast<Color>(blue);
}

namespace colors {
inline constexpr Color black = rgb(0, 0, 0);
inline constexpr Color white = rgb(255, 255, 255);
inline constexpr Color slate = rgb(28, 35, 48);
inline constexpr Color blue = rgb(38, 110, 210);
inline constexpr Color brand_blue = rgb(16, 108, 255);
inline constexpr Color brand_blue_shadow = rgb(0, 42, 170);
inline constexpr Color brand_orange = rgb(255, 112, 8);
inline constexpr Color green = rgb(42, 184, 96);
inline constexpr Color amber = rgb(238, 170, 35);
inline constexpr Color red = rgb(220, 64, 64);
inline constexpr Color muted = rgb(145, 155, 170);
}  // namespace colors

class Display final {
public:
    static constexpr int width = 320;
    static constexpr int height = 320;

    [[nodiscard]] bool initialize();
    void clear(Color color);
    // Controller sleep retains display RAM; wake never clears/reinitializes it.
    void standby(bool asleep);
    [[nodiscard]] bool read_region(int x,int y,int w,int h,std::span<std::uint8_t> rgb);
    void restore_region(int x,int y,int w,int h,std::span<const std::uint8_t> rgb);
#if defined(PICOOS_SCREEN_CAPTURE)
    [[nodiscard]] bool read_row(unsigned y,std::span<std::uint8_t> rgb);
#endif
    void fill_rectangle(int x, int y, int rectangle_width, int rectangle_height, Color color);
    void draw_character(int x, int y, std::uint32_t character, Color foreground,
                        Color background, int scale = 2);
    void draw_character_transparent(int x, int y, std::uint32_t character, Color foreground,
                                    int scale = 2);
    void draw_text(int x, int y, const char* text, Color foreground, Color background, int scale = 2);
    void draw_indexed_icon(int x, int y, std::span<const std::uint16_t, 16> palette,
                           std::span<const std::uint8_t, 512> pixels,
                           bool transparent_index_zero, Color background);

private:
    void reset_controller();
    void write_command(std::uint8_t command, const std::uint8_t* data, std::uint32_t data_size);
    void begin_pixel_write(int x, int y, int write_width, int write_height);
    void set_window(int x,int y,int w,int h);
    void end_pixel_write();
    [[nodiscard]] bool write_pixels(const std::uint8_t* data, std::uint32_t size);
    int fill_dma_{-1};
};

}  // namespace calc::hal

#endif
