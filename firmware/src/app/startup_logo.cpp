#include "app/startup_logo.hpp"
#include "hal/display.hpp"

#include <array>

namespace calc::app {
namespace {
constexpr int width = 288;
constexpr int height = 70;
constexpr std::uint8_t image[] = {
#include "startup_pixels.inc"
};
// Top-down palette indices followed by the 256-entry BGRA palette.
constexpr auto palette = image + width * height;
static_assert(sizeof(image) == width * height + 256 * 4);
static_assert(width <= hal::Display::width && height <= hal::Display::height);
}

void draw_startup_logo(hal::Display& display) {
    constexpr int left = (hal::Display::width - width) / 2;
    constexpr int top = (hal::Display::height - height) / 2;
    std::array<std::uint8_t, width * 3> row;
    display.clear(hal::colors::black);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const auto* color = palette + 4 * image[y * width + x];
            row[3 * x] = color[2];
            row[3 * x + 1] = color[1];
            row[3 * x + 2] = color[0];
        }
        display.restore_region(left, top + y, width, 1, row);
    }
}
}
