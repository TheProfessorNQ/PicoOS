#include <calc/api.h>
#include <calc/font5x7.hpp>
#include <calc/ui.hpp>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

extern "C" CalcResult calc_main(const CalcApi*, const CalcLaunchInfo*);

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
CalcInputEvent key(CalcKey value) {
    return {sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
            static_cast<std::uint32_t>(value), 0U, 0U, 0U};
}
CalcInputEvent text_key(char value) {
    return {sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT, 0U, 0U,
            static_cast<std::uint32_t>(value), 0U};
}
struct Frame {
    unsigned clears{};
    std::vector<calc::ui::Rect> rectangles;
    std::vector<std::string> text;
    std::vector<CalcColor> popup_pixels;
};
struct Harness {
    std::vector<CalcColor> pixels = std::vector<CalcColor>(320U * 320U);
    std::vector<Frame> frames;
    Frame painting;
    std::vector<CalcInputEvent> events;
    std::size_t next{};
    void fill(int x, int y, unsigned w, unsigned h, CalcColor color) {
        for (int row = std::max(0, y); row < std::min(320, y + static_cast<int>(h)); ++row)
            for (int col = std::max(0, x); col < std::min(320, x + static_cast<int>(w)); ++col)
                pixels[static_cast<std::size_t>(row) * 320U + static_cast<std::size_t>(col)] = color;
    }
    void checkpoint() {
        for (unsigned y = 130; y < 174; ++y)
            for (unsigned x = 190; x < 294; ++x)
                painting.popup_pixels.push_back(pixels[y * 320U + x]);
        frames.push_back(std::move(painting));
        painting = {};
    }
    void run() {
        CalcCoreApi core{sizeof(core), this, nullptr, nullptr, [](void*, std::uint32_t) {}};
        CalcInputApi input{sizeof(input), this, [](void* context, CalcInputEvent* event) -> CalcResult {
            auto& self = *static_cast<Harness*>(context);
            self.checkpoint();
            if (self.next == self.events.size()) return CALC_ERROR_EXIT_REQUESTED;
            *event = self.events[self.next++];
            return CALC_OK;
        }};
        CalcDisplayApi display{sizeof(display), this, 320U, 320U,
            [](void* context, CalcColor color) -> CalcResult {
                auto& self = *static_cast<Harness*>(context);
                ++self.painting.clears;
                self.fill(0, 0, 320, 320, color);
                return CALC_OK;
            },
            [](void* context, std::int32_t x, std::int32_t y, std::uint32_t w,
               std::uint32_t h, CalcColor color) -> CalcResult {
                auto& self = *static_cast<Harness*>(context);
                self.painting.rectangles.push_back({x, y, w, h});
                self.fill(x, y, w, h, color);
                return CALC_OK;
            },
            [](void* context, std::int32_t x, std::int32_t y, const char* text,
               std::size_t length, CalcColor color, std::uint32_t scale) -> CalcResult {
                auto& self = *static_cast<Harness*>(context);
                self.painting.text.emplace_back(text, length);
                for (std::size_t offset = 0; offset < length;) {
                    const auto decoded = calc::font5x7::decode_utf8(text + offset, length - offset);
                    offset += decoded.bytes;
                    const auto glyph = calc::font5x7::glyph(decoded.codepoint);
                    for (unsigned row = 0; row < 7U; ++row)
                        for (unsigned col = 0; col < 5U; ++col)
                            if ((glyph[row] & (1U << (4U - col))) != 0U)
                                self.fill(x + static_cast<int>(col * scale),
                                          y + static_cast<int>(row * scale), scale, scale, color);
                    x += static_cast<int>(6U * scale);
                }
                return CALC_OK;
            }, [](void*) -> CalcResult { return CALC_OK; }, nullptr};
        CalcApi api{};
        api.struct_size = sizeof(api);
        api.abi_version = CALC_ABI_VERSION;
        api.capabilities = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_INPUT;
        api.core = &core;
        api.display = &display;
        api.input = &input;
        CalcLaunchInfo launch{};
        launch.struct_size = sizeof(launch);
        require(calc_main(&api, &launch) == CALC_OK, "actual controls app exits normally");
    }
};
bool has_text(const Frame& frame, const char* text) {
    return std::find(frame.text.begin(), frame.text.end(), text) != frame.text.end();
}
}

int main() {
    Harness h;
    h.events = {text_key('a'), key(CALC_KEY_BACKSPACE), key(CALC_KEY_BACKSPACE),
        key(CALC_KEY_TAB), key(CALC_KEY_CONFIRM), key(CALC_KEY_TAB), key(CALC_KEY_DOWN),
        key(CALC_KEY_TAB), key(CALC_KEY_CONFIRM), key(CALC_KEY_DOWN), key(CALC_KEY_BACK),
        key(CALC_KEY_CONFIRM), key(CALC_KEY_DOWN), key(CALC_KEY_CONFIRM),
        key(CALC_KEY_TAB), key(CALC_KEY_TAB), // Skip the new Slider button to Apply.
        key(CALC_KEY_CONFIRM), key(CALC_KEY_TAB), key(CALC_KEY_CONFIRM),
        key(CALC_KEY_TAB), key(CALC_KEY_CONFIRM), text_key('2'), key(CALC_KEY_BACK),
        key(CALC_KEY_BACK)};
    h.run();
    require(h.frames.size() == h.events.size() + 1U, "every input survives until resident exit");
    for (std::size_t i = 0; i < h.frames.size(); ++i) {
        require(h.frames[i].clears == ((i == 0U || i == 21U || i == 24U) ? 1U : 0U),
                "full-screen clear only on initial paint or page change");
    }
    require(has_text(h.frames[1], "a"), "typing edits the focused box immediately");
    for (const auto& rectangle : h.frames[1].rectangles)
        require(rectangle.x >= 22 && rectangle.y >= 67 &&
                    rectangle.x + static_cast<int>(rectangle.width) <= 190 &&
                    rectangle.y + static_cast<int>(rectangle.height) <= 91,
                "typing repaints only the profile box, not the panel or image");
    require(has_text(h.frames[2], "Type here"), "backspace clears text and restores placeholder");
    require(has_text(h.frames[5], "SOUND DISABLED"), "checkbox dependent status repaints");
    require(has_text(h.frames[7], "Standard"), "list selection and dependent status repaint");
    require(h.frames[9].popup_pixels != h.frames[8].popup_pixels &&
            h.frames[11].popup_pixels == h.frames[8].popup_pixels,
            "Escape closes dropdown and restores all underlying pixels");
    require(h.frames[12].popup_pixels != h.frames[8].popup_pixels &&
            h.frames[14].popup_pixels == h.frames[8].popup_pixels && has_text(h.frames[14], "in"),
            "dropdown commit restores footprint and updates field");
    require(has_text(h.frames[17], "ENTER A NAME"), "Apply status updates without a full clear");
    require(has_text(h.frames[19], "RESET COMPLETE") && has_text(h.frames[19], "mm"),
            "Reset repaints all dependent controls");
    require(has_text(h.frames[21], "INSPECTION GRID") && has_text(h.frames[22], "2"),
            "grid opens and edits without redrawing the whole page");
    for (const auto& rectangle : h.frames[22].rectangles)
        require(rectangle.x >= 169 && rectangle.y >= 73 &&
                    rectangle.x + static_cast<int>(rectangle.width) <= 259 &&
                    rectangle.y + static_cast<int>(rectangle.height) <= 93,
                "actual app redraws only the edited grid cell");
    require(has_text(h.frames[24], "CONTROLS DEMO"), "Escape returns from grid with a complete page paint");
    Harness slider;
    slider.events={key(CALC_KEY_TAB),key(CALC_KEY_TAB),key(CALC_KEY_TAB),key(CALC_KEY_TAB),
        key(CALC_KEY_CONFIRM),key(CALC_KEY_RIGHT),key(CALC_KEY_HOME),key(CALC_KEY_END),
        key(CALC_KEY_BACK)};
    slider.run();
    require(has_text(slider.frames[5],"SLIDER"),"Slider opens from its new tab position");
    for(std::size_t i=0;i<slider.frames.size();++i)
        require(slider.frames[i].clears==((i==0 || i==5 || i==9)?1U:0U),
                "Slider values repaint without page clear; Escape restores main page");
    std::cout << "controls incremental rendering workflow passed\n";
}
