#include <calc/data_grid.hpp>

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
void require(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
CalcInputEvent key(CalcKey value) {
    return {sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
            static_cast<std::uint32_t>(value), 0U, 0U, 0U};
}
CalcInputEvent text(char value) {
    return {sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT, 0U, 0U,
            static_cast<std::uint32_t>(value), 0U};
}
struct Screen {
    std::vector<CalcColor> pixels = std::vector<CalcColor>(320U * 320U);
    std::vector<calc::ui::Rect> rectangles;
    std::vector<calc::ui::Rect> texts;
    bool fail{};
    void fill(int x, int y, unsigned w, unsigned h, CalcColor color) {
        for (int row = std::max(0, y); row < std::min(320, y + static_cast<int>(h)); ++row)
            for (int col = std::max(0, x); col < std::min(320, x + static_cast<int>(w)); ++col)
                pixels[static_cast<std::size_t>(row) * 320U + static_cast<std::size_t>(col)] = color;
    }
    CalcDisplayApi api{sizeof(CalcDisplayApi), this, 320U, 320U,
        [](void* context, CalcColor color) -> CalcResult {
            static_cast<Screen*>(context)->fill(0, 0, 320, 320, color); return CALC_OK;
        },
        [](void* context, std::int32_t x, std::int32_t y, std::uint32_t w,
           std::uint32_t h, CalcColor color) -> CalcResult {
            auto& s = *static_cast<Screen*>(context);
            if (s.fail) { s.fail = false; return CALC_ERROR_IO; }
            s.rectangles.push_back({x, y, w, h});
            s.fill(x, y, w, h, color);
            return CALC_OK;
        },
        [](void* context, std::int32_t x, std::int32_t y, const char* value,
           std::size_t length, CalcColor color, std::uint32_t scale) -> CalcResult {
            auto& s = *static_cast<Screen*>(context);
            s.texts.push_back({x,y,static_cast<unsigned>(length*6U*scale),7U*scale});
            for (std::size_t offset = 0U; offset < length;) {
                const auto decoded = calc::font5x7::decode_utf8(value + offset, length - offset);
                offset += decoded.bytes;
                const auto glyph = calc::font5x7::glyph(decoded.codepoint);
                for (unsigned row = 0; row < 7U; ++row)
                    for (unsigned col = 0; col < 5U; ++col)
                        if ((glyph[row] & (1U << (4U - col))) != 0U)
                            s.fill(x + static_cast<int>(col * scale), y + static_cast<int>(row * scale),
                                   scale, scale, color);
                x += static_cast<int>(6U * scale);
            }
            return CALC_OK;
        }, [](void*) -> CalcResult { return CALC_OK; },
        [](void* context, std::int32_t x, std::int32_t y, std::uint32_t w, std::uint32_t h,
           const CalcColor* palette, std::size_t count, const std::uint8_t* pixels,
           std::size_t length, std::int32_t transparent) -> CalcResult {
            auto& s = *static_cast<Screen*>(context);
            const auto stride = (w+1U)/2U;
            if (stride*h > length) return CALC_ERROR_INVALID_ARGUMENT;
            for (std::uint32_t row = 0; row < h; ++row)
                for (std::uint32_t col = 0; col < w; ++col) {
                    const auto packed = pixels[row*stride+col/2U];
                    const auto index = (col&1U) == 0U ? packed>>4U : packed&15U;
                    if (static_cast<std::int32_t>(index) == transparent) continue;
                    if (index >= count) return CALC_ERROR_INVALID_ARGUMENT;
                    s.fill(x+static_cast<int>(col), y+static_cast<int>(row), 1, 1, palette[index]);
                }
            return CALC_OK;
        }};
};
}

int main() {
    using namespace calc::ui;
    struct Model { std::string values[12][4]; unsigned reads{}; } model;
    for (auto& row : model.values) for (auto& value : row) value = "long value";
    DataGridColumn columns[]{{"ID", 70U}, {"Actual", 80U, true, true},
                             {"Notes", 80U, true}, {"Extra", 90U, true}};
    DataGrid<32U> grid(1U, {10, 10, 250U, 122U});
    grid.set_data(12U, columns, {&model,
        [](void* context, std::size_t r, std::size_t c) -> std::string_view {
            auto& m = *static_cast<Model*>(context); ++m.reads; return m.values[r][c];
        },
        [](void* context, std::size_t r, std::size_t c, std::string_view value) {
            if (value == "!") return false;
            static_cast<Model*>(context)->values[r][c] = value; return true;
        }});
    grid.set_row_height(20U);
    grid.set_focused(true);
    require(grid.select_cell({0U, 1U}), "initial selection");
    Screen screen;
    calc::sdk::Canvas canvas(&screen.api);
    const auto matches_full = [&] {
        Screen reference;
        calc::sdk::Canvas reference_canvas(&reference.api);
        require(grid.draw(reference_canvas) == CALC_OK, "reference full draw");
        require(screen.pixels == reference.pixels, "incremental pixels equal clean full repaint");
    };
    const auto paint = [&] {
        screen.rectangles.clear();
        model.reads = 0U;
        require(grid.draw_updates(canvas) == CALC_OK, "incremental paint succeeds");
    };
    const auto only_cell = [&](Rect cell) {
        require(!screen.rectangles.empty(), "changed cell painted");
        for (const auto& rect : screen.rectangles)
            require(rect.x >= cell.x && rect.y >= cell.y &&
                    rect.x + static_cast<int>(rect.width) <= cell.x + static_cast<int>(cell.width) &&
                    rect.y + static_cast<int>(rect.height) <= cell.y + static_cast<int>(cell.height),
                    "editing never paints outside the selected cell");
    };
    paint(); matches_full();
    const auto horizontal_frame_steady = [&] {
        require(!screen.rectangles.empty(), "horizontal scroll paints new cells");
        for (const auto& r : screen.rectangles)
            require(r.x > grid.x() && r.y > grid.y() &&
                    r.x + static_cast<int>(r.width) < grid.x() + static_cast<int>(grid.width()) &&
                    r.y + static_cast<int>(r.height) < grid.y() + static_cast<int>(grid.height()) &&
                    r.height <= 20U,
                    "horizontal scrolling replaces cells without blanking grid or touching frame");
    };
    require(grid.select_cell({0U,3U}), "horizontal scroll right"); paint();
    horizontal_frame_steady(); matches_full();
    require(grid.select_cell({0U,0U}), "horizontal scroll left"); paint();
    horizontal_frame_steady(); matches_full();
    // Cross an oversized column into a narrow final column: the uncovered
    // right-hand tail must be erased without clearing the whole viewport.
    require(grid.set_column_width(3U, 300U), "oversized column fixture"); paint();
    require(grid.select_cell({0U,3U}), "scroll into oversized column"); paint();
    horizontal_frame_steady(); matches_full();
    require(grid.set_column_width(3U, 90U), "restore last column width"); paint();
    require(grid.set_column_width(2U, 300U), "oversized penultimate column"); paint();
    require(grid.select_cell({0U,2U}), "scroll into wide penultimate column"); paint();
    horizontal_frame_steady(); matches_full();
    require(grid.select_cell({0U,3U}), "scroll from wide to narrow final column"); paint();
    horizontal_frame_steady(); matches_full();
    require(grid.set_column_width(2U, 80U), "restore penultimate column width"); paint();
    require(grid.select_cell({0U,0U}), "scroll away from narrow final group"); paint();
    horizontal_frame_steady(); matches_full();
    require(grid.select_cell({0U,1U}), "restore initial selection"); paint(); matches_full();
    require(grid.select_cell({5U,1U}), "grid scroll down fixture"); paint();
    require(!screen.rectangles.empty() && screen.rectangles.front().y == 111,
            "downward grid scroll starts at bottom body row");
    const auto grid_down_writes = screen.rectangles.size();
    const auto grid_down_reads = model.reads;
    std::uint64_t grid_down_pixels{};
    for (const auto r : screen.rectangles) grid_down_pixels += static_cast<std::uint64_t>(r.width)*r.height;
    matches_full();
    require(grid.select_cell({0U,1U}), "grid scroll up fixture"); paint();
    require(!screen.rectangles.empty() && screen.rectangles.front().y == 31,
            "upward grid scroll starts at top body row");
    std::uint64_t grid_up_pixels{};
    for (const auto r : screen.rectangles) grid_up_pixels += static_cast<std::uint64_t>(r.width)*r.height;
    require(grid_down_writes == screen.rectangles.size() && grid_down_reads == model.reads && grid_down_pixels == grid_up_pixels,
            "grid direction changes neither display traffic nor model reads");
    matches_full();
    for (const auto event : {text('2'), text('3'), key(CALC_KEY_LEFT), key(CALC_KEY_BACKSPACE),
                             key(CALC_KEY_BACK)}) {
        static_cast<void>(grid.handle(event)); paint();
        only_cell({81, 31, 80U, 20U}); matches_full();
    }
    static_cast<void>(grid.handle(text('7'))); paint(); matches_full();
    static_cast<void>(grid.handle(key(CALC_KEY_CONFIRM))); paint();
    require(model.reads == 2U, "row movement reads only old and new cells");
    for (const auto& rect : screen.rectangles)
        require(rect.x >= 81 && rect.x + static_cast<int>(rect.width) <= 161 &&
                rect.y >= 31 && rect.y + static_cast<int>(rect.height) <= 71,
                "row movement repaints only two cells");
    matches_full();
    for (const auto event : {text('!'), key(CALC_KEY_CONFIRM), key(CALC_KEY_BACKSPACE),
                             key(CALC_KEY_CONFIRM), key(CALC_KEY_RIGHT), key(CALC_KEY_LEFT)}) {
        static_cast<void>(grid.handle(event)); paint(); matches_full();
    }
    // Repeated movement crosses vertical and horizontal viewport boundaries.
    for (const auto direction : {CALC_KEY_DOWN, CALC_KEY_UP, CALC_KEY_RIGHT, CALC_KEY_LEFT})
        for (unsigned i = 0; i < 14U; ++i) {
            static_cast<void>(grid.handle(key(direction))); paint(); matches_full();
        }
    grid.set_focused(false); paint(); matches_full();
    grid.set_focused(true); paint(); matches_full();
    model.values[1][1] = "x";
    grid.invalidate_cell({1U, 1U}); paint(); matches_full();
    for (std::size_t row = 0; row < 10U; ++row) {
        model.values[row][0] = ""; grid.invalidate_cell({row, 0U});
    }
    paint(); matches_full(); // bounded damage overflow must fall back to full.
    require(grid.set_column_width(0U, 30U), "column resizing"); paint(); matches_full();
    grid.set_row_height(16U); paint(); matches_full();
    grid.set_foreground(CALC_COLOR_RGB(255, 0, 0)); paint(); matches_full();
    grid.set_enabled(false); paint(); matches_full();
    grid.set_enabled(true); grid.set_focused(true); paint(); matches_full();
    paint();
    require(screen.rectangles.empty() && model.reads == 0U, "unchanged grid emits no drawing or model reads");
    grid.invalidate_cell(grid.selected_cell());
    screen.fail = true;
    require(grid.draw_updates(canvas) == CALC_ERROR_IO, "display error propagated");
    paint(); matches_full();
    grid.set_row_count(1U); paint(); matches_full();
    grid.set_row_count(0U); paint(); matches_full();
    // Shared Form painting must restore layers with bounded damage, including
    // transparent text cut by a popup and a full-page panel behind a small edit.
    Panel panel(1, {0, 0, 320, 320});
    TextBox<40> field(2, {10, 10, 120, 24});
    ComboBox combo(3, {30, 40, 100, 22});
    const std::string_view choices[]{"one", "two", "three", "four"};
    combo.set_items(choices);
    Label underlay(4, {20, 70, 210, 20}, "Underneath: ± ⌖ text");
    underlay.set_style({CALC_COLOR_RGB(200, 180, 160), CALC_COLOR_RGB(0, 0, 0),
                       {}, {}, {}, {}, {}, 2U, 0U});
    CheckBox check(5, {150, 10, 120, 24}, "Enabled");
    Form<5> form;
    require(form.add(panel) && form.add(field) && form.add(combo) && form.add(underlay) && form.add(check),
            "automatic form controls registered");
    Screen automatic;
    calc::sdk::Canvas automatic_canvas(&automatic.api);
    require(form.draw(automatic_canvas) == CALC_OK, "initial automatic form paint");
    const auto automatic_matches = [&] {
        Screen reference;
        calc::sdk::Canvas reference_canvas(&reference.api);
        require(form.draw(reference_canvas) == CALC_OK, "full reference form paint");
        require(automatic.pixels == reference.pixels, "automatic damage equals full form pixels");
    };
    const auto automatic_paint = [&] {
        automatic.rectangles.clear();
        require(form.draw_updates(automatic_canvas) == CALC_OK, "automatic form update");
        for (const auto& area : automatic.rectangles)
            require(area.width < 320U || area.height < 320U,
                    "small form updates never repaint the whole background panel");
        automatic_matches();
    };
    static_cast<void>(form.handle(text('a'))); automatic_paint();
    static_cast<void>(form.handle(text('b'))); automatic_paint();
    static_cast<void>(form.handle(key(CALC_KEY_HOME))); automatic_paint();
    static_cast<void>(form.handle(key(CALC_KEY_DELETE))); automatic_paint();
    require(field.assign("programmatic"), "programmatic field assignment"); automatic_paint();
    field.clear(); automatic_paint();
    field.set_position(-3, 12); automatic_paint();
    field.set_visible(false); automatic_paint();
    field.set_visible(true); field.set_position(10, 10); automatic_paint();
    field.set_background(CALC_COLOR_RGB(130, 20, 20)); automatic_paint();
    require(form.focus(combo.id()), "focus dropdown"); automatic_paint();
    static_cast<void>(form.handle(key(CALC_KEY_CONFIRM))); automatic_paint();
    static_cast<void>(form.handle(key(CALC_KEY_DOWN))); automatic_paint();
    static_cast<void>(form.handle(key(CALC_KEY_BACK))); automatic_paint();
    static_cast<void>(form.handle(key(CALC_KEY_CONFIRM))); automatic_paint();
    static_cast<void>(form.handle(key(CALC_KEY_DOWN))); automatic_paint();
    static_cast<void>(form.handle(key(CALC_KEY_CONFIRM))); automatic_paint();
    auto reverse = key(CALC_KEY_TAB); reverse.modifiers = CALC_INPUT_MODIFIER_ALT;
    static_cast<void>(form.handle(reverse)); automatic_paint();
    check.set_checked(true); automatic_paint();
    for (const auto& r : automatic.rectangles)
        require(r.x >= 150 && r.x+static_cast<int>(r.width) <= 162 && r.y >= 16 && r.y+static_cast<int>(r.height) <= 28,
                "checkbox toggle touches only the box, never its label");
    underlay.set_text("Short"); automatic_paint();
    underlay.set_text("New longer label"); automatic_paint();
    automatic.rectangles.clear();
    require(form.draw_updates(automatic_canvas) == CALC_OK && automatic.rectangles.empty(),
            "unchanged form emits no rectangles");
    field.set_position(15, 15);
    automatic.fail = true;
    require(form.draw_updates(automatic_canvas) == CALC_ERROR_IO, "form propagates paint failure");
    automatic_paint();
    // Exercise sub-control damage against independent full renders, including
    // UTF-8, wrapping, scrolling, no-op input, programmatic changes and retries.
    TextArea<1024> area(10,{8,8,124,48});
    ListBox list(11,{160,8,140,58});
    ProgressBar progress(12,{8,90,202,12});
    const std::string_view rows[]{"zero","one","two","three","four","five","six","seven"};
    list.set_items(rows);
    Form<3> fine;
    require(fine.add(area) && fine.add(list) && fine.add(progress),"fine form added");
    Screen fine_screen;
    calc::sdk::Canvas fine_canvas(&fine_screen.api);
    require(fine.draw(fine_canvas) == CALC_OK,"fine initial paint");
    unsigned fine_step{};
    const auto fine_paint = [&] {
        ++fine_step;
        fine_screen.rectangles.clear(); fine_screen.texts.clear();
        require(fine.draw_updates(fine_canvas) == CALC_OK,"fine update");
        Screen reference;
        require(fine.draw(calc::sdk::Canvas(&reference.api)) == CALC_OK,"fine reference");
        if (fine_screen.pixels != reference.pixels) {
            for (std::size_t p=0;p<reference.pixels.size();++p) if (fine_screen.pixels[p] != reference.pixels[p]) {
                std::cerr << "Fine step " << fine_step << " pixel " << p%320 << ',' << p/320 << '\n'; break;
            }
            require(false,"fine damage pixel equivalence");
        }
    };
    require(area.assign("first row\nsecond row\nthird row\nfourth row\nfifth row\nsixth row"),"multiline assignment"); fine_paint();
    for (auto k : {CALC_KEY_UP,CALC_KEY_UP,CALC_KEY_UP,CALC_KEY_UP,CALC_KEY_UP,CALC_KEY_HOME,CALC_KEY_DELETE,CALC_KEY_END}) {
        static_cast<void>(fine.handle(key(k))); fine_paint();
    }
    for (char c : std::string(" wraps across the right edge with words")) { static_cast<void>(fine.handle(text(c))); fine_paint(); }
    for (unsigned n=0;n<14;++n) { static_cast<void>(fine.handle(key(CALC_KEY_BACKSPACE))); fine_paint(); }
    require(area.assign("± ⌖ UTF-8\nsecond\nthird\nfourth\nfifth\nsixth"),"UTF-8 area assignment"); fine_paint();
    for (auto direction : {CALC_KEY_UP,CALC_KEY_DOWN})
        for (unsigned n=0;n<8;++n) { static_cast<void>(fine.handle(key(direction))); fine_paint(); }
    // Scroll one row each way: first body write follows the newly exposed edge;
    // number and area of fills match, independent of direction.
    require(fine.focus(area.id()),"restore textarea focus"); fine_paint();
    require(area.assign("one two three four five six\n\nnext"),"selection render fixture"); fine_paint();
    auto extend = key(CALC_KEY_LEFT);
    extend.modifiers = CALC_INPUT_MODIFIER_SHIFT;
    for (unsigned n=0; n<19; ++n) {
        static_cast<void>(fine.handle(extend)); fine_paint();
    }
    extend.key = CALC_KEY_RIGHT;
    static_cast<void>(fine.handle(extend)); fine_paint();
    static_cast<void>(fine.handle(text('x'))); fine_paint();
    require(area.assign("aaa\nbbb\nccc\nddd\neee\nfff\nggg\nhhh"),"scroll fixture"); fine_paint();
    for (unsigned n=0;n<5;++n) { static_cast<void>(fine.handle(key(CALC_KEY_UP))); fine_paint(); }
    require(!fine_screen.rectangles.empty() && fine_screen.rectangles.front().y == 12,"upward area scroll starts at top row");
    const auto up_writes = fine_screen.rectangles.size();
    for (unsigned n=0;n<4;++n) { static_cast<void>(fine.handle(key(CALC_KEY_DOWN))); fine_paint(); }
    require(!fine_screen.rectangles.empty() && fine_screen.rectangles.front().y == 42,"downward area scroll starts at bottom row");
    require(fine_screen.rectangles.size() == up_writes,"area scroll directions use equal fill counts");
    require(fine.focus(list.id()),"focus list"); fine_paint();
    list.set_selected(0); fine_paint();
    list.set_selected(1); fine_paint();
    for (const auto& r : fine_screen.rectangles)
        require(r.x >=161 && r.x+static_cast<int>(r.width)<=297 && r.y>=9 && r.y+static_cast<int>(r.height)<=37,"list selection paints two rows without frame or scrollbar");
    list.set_selected(6); fine_paint();
    require(fine_screen.rectangles.front().y == 51,"list down scroll paints bottom row first");
    list.set_selected(0); fine_paint();
    require(fine_screen.rectangles.front().y == 9,"list up scroll paints top row first");
    static_cast<void>(fine.handle(key(CALC_KEY_UP))); fine_paint();
    require(fine_screen.rectangles.empty(),"list boundary no-op emits no writes");
    progress.set_progress(1,2); fine_paint();
    progress.set_progress(3,4); fine_paint();
    for (const auto& r : fine_screen.rectangles)
        require(r.x>=109 && r.x+static_cast<int>(r.width)<=159 && r.y>=91 && r.y+static_cast<int>(r.height)<=101,"progress paints only newly filled strip");
    progress.set_progress(6,8); fine_paint();
    require(fine_screen.rectangles.empty(),"equivalent progress emits no writes");
    progress.set_progress(0,0); fine_paint();
    static_cast<void>(area.handle(text('z')));
    fine_screen.fail = true;
    require(fine.draw_updates(fine_canvas) == CALC_ERROR_IO,"fine failure propagated");
    fine_paint();
    Screen full_image, clipped_image;
    const calc::sdk::Canvas full_image_canvas(&full_image.api), clipped_image_canvas(&clipped_image.api);
    const CalcColor palette[]{CALC_COLOR_RGB(10, 20, 30), CALC_COLOR_RGB(220, 180, 40)};
    const std::uint8_t image_bytes[]{0x01,0x01,0x00, 0x10,0x10,0x10, 0x11,0x00,0x10};
    require(full_image_canvas.indexed4(10, 10, 5, 3, palette, image_bytes, 0) == CALC_OK,
            "reference odd-width indexed image");
    calc::sdk::ClippedCanvas image_clip(clipped_image_canvas, 11, 11, 3, 1);
    require(image_clip.canvas().indexed4(10, 10, 5, 3, palette, image_bytes, 0) == CALC_OK,
            "clipped odd-width transparent indexed image");
    for (std::size_t y = 0; y < 320U; ++y)
        for (std::size_t x = 0; x < 320U; ++x)
            require(clipped_image.pixels[y*320U+x] ==
                    (x >= 11U && x < 14U && y == 11U ? full_image.pixels[y*320U+x] : 0U),
                    "indexed clipping respects row padding, transparent pixels and damage edges");
    std::cout << "DataGrid cell damage and pixel-equivalence checks passed\n";
}
