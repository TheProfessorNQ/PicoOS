#include "grinding_model.hpp"

#include <calc/cpp.hpp>
#include <calc/data_grid.hpp>
#include <calc/files.hpp>
#include <calc/ui.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

using picoos::grinding::Block;
using picoos::grinding::Document;
using picoos::grinding::GrindPoint;
using picoos::grinding::LengthUnit;
using picoos::grinding::Point;
using picoos::grinding::PointKind;

constexpr CalcColor background = CALC_COLOR_RGB(8, 13, 24);
constexpr CalcColor panel = CALC_COLOR_RGB(20, 30, 48);
constexpr CalcColor panel_alt = CALC_COLOR_RGB(27, 42, 65);
constexpr CalcColor border = CALC_COLOR_RGB(71, 96, 126);
constexpr CalcColor text = CALC_COLOR_RGB(232, 241, 248);
constexpr CalcColor muted = CALC_COLOR_RGB(145, 166, 185);
constexpr CalcColor cyan = CALC_COLOR_RGB(64, 211, 232);
constexpr CalcColor green = CALC_COLOR_RGB(88, 219, 151);
constexpr CalcColor amber = CALC_COLOR_RGB(250, 184, 77);

constexpr calc::ui::Style form_style{
    text, panel_alt, border, cyan, muted, panel, amber, 1U, 4U};

constexpr auto note_style = [] {
    auto style = form_style;
    style.background = background; style.foreground = amber; style.padding = 0U;
    return style;
}();

bool editing_key(std::uint32_t key) {
    return key == CALC_KEY_BACKSPACE || key == CALC_KEY_DELETE ||
           key == CALC_KEY_HOME || key == CALC_KEY_END ||
           key == CALC_KEY_LEFT || key == CALC_KEY_RIGHT;
}

constexpr std::int32_t map_x = 8;
constexpr std::int32_t map_y = 65;
constexpr std::uint32_t map_width = 304U;
constexpr std::uint32_t map_height = 158U;
constexpr std::size_t map_bytes = (map_width * map_height + 1U) / 2U;

std::array<std::uint8_t, picoos::grinding::maximum_database_size> database_bytes{};
std::array<std::uint8_t, map_bytes> map_pixels{};
volatile std::uint8_t initialized_data_anchor{1U};

constexpr std::array<CalcColor, 8U> map_palette{
    CALC_COLOR_RGB(11, 18, 31), CALC_COLOR_RGB(28, 43, 62),
    CALC_COLOR_RGB(113, 142, 171), CALC_COLOR_RGB(250, 184, 77),
    CALC_COLOR_RGB(188, 203, 218), CALC_COLOR_RGB(64, 211, 232),
    CALC_COLOR_RGB(241, 100, 104), CALC_COLOR_RGB(232, 241, 248)};

constexpr std::uint8_t point_marker_color(const PointKind kind) {
    return kind == PointKind::theoretical ? 5U : 3U;
}

bool append_char(char* output, const std::size_t capacity, std::size_t& size,
                 const char value) {
    if (output == nullptr || size + 1U >= capacity) return false;
    output[size++] = value;
    output[size] = '\0';
    return true;
}

bool append_text(char* output, const std::size_t capacity, std::size_t& size,
                 const std::string_view value) {
    for (const char character : value)
        if (!append_char(output, capacity, size, character)) return false;
    return true;
}

bool append_uint(char* output, const std::size_t capacity, std::size_t& size,
                 std::uint32_t value) {
    char reverse[12]{};
    std::size_t count{};
    do {
        reverse[count++] = static_cast<char>('0' + value % 10U);
        value /= 10U;
    } while (value != 0U && count < sizeof(reverse));
    while (count > 0U)
        if (!append_char(output, capacity, size, reverse[--count])) return false;
    return true;
}

std::string_view unit_text(const LengthUnit unit) {
    return unit == LengthUnit::inch ? "IN" : "MM";
}

std::size_t glyph_count(const std::string_view value) {
    std::size_t count{};
    std::size_t offset{};
    while (offset < value.size()) {
        const auto decoded = calc::font5x7::decode_utf8(
            value.data() + offset, value.size() - offset);
        offset += decoded.bytes == 0U ? 1U : decoded.bytes;
        ++count;
    }
    return count;
}

class Raster final {
public:
    void configure(const Block& block) {
        origin_x_ = 8;
        origin_y_ = 8;
        span_x_ = static_cast<int>(map_width) - 17;
        span_y_ = static_cast<int>(map_height) - 17;
        if (block.shape != picoos::grinding::ShapeKind::rectangle ||
            block.nominal_width_nm <= 0 || block.nominal_height_nm <= 0) return;
        const std::int64_t wide_test = block.nominal_width_nm * span_y_;
        const std::int64_t tall_test = block.nominal_height_nm * span_x_;
        if (wide_test > tall_test) {
            span_y_ = static_cast<int>(static_cast<std::int64_t>(span_x_) *
                                       block.nominal_height_nm / block.nominal_width_nm);
            if (span_y_ < 4) span_y_ = 4;
            origin_y_ = (static_cast<int>(map_height) - span_y_) / 2;
        } else {
            span_x_ = static_cast<int>(static_cast<std::int64_t>(span_y_) *
                                       block.nominal_width_nm / block.nominal_height_nm);
            if (span_x_ < 4) span_x_ = 4;
            origin_x_ = (static_cast<int>(map_width) - span_x_) / 2;
        }
    }

    void clear(const std::uint8_t color) {
        const std::uint8_t value = static_cast<std::uint8_t>((color << 4U) | color);
        std::fill(map_pixels.begin(), map_pixels.end(), value);
    }

    void pixel(const int x, const int y, const std::uint8_t color, const bool interior_only = false) {
        if (x < 0 || y < 0 || x >= static_cast<int>(map_width) ||
            y >= static_cast<int>(map_height)) return;
        const std::size_t pixel_index = static_cast<std::size_t>(y) * map_width +
                                        static_cast<std::size_t>(x);
        std::uint8_t& byte = map_pixels[pixel_index / 2U];
        const bool high_nibble = (pixel_index & 1U) == 0U;
        if (interior_only && (high_nibble ? byte >> 4U : byte & 0x0fU) != 1U) return;
        if (high_nibble)
            byte = static_cast<std::uint8_t>((byte & 0x0fU) | (color << 4U));
        else
            byte = static_cast<std::uint8_t>((byte & 0xf0U) | color);
    }

    void rectangle(const int x, const int y, const int width, const int height,
                   const std::uint8_t color) {
        for (int row = 0; row < height; ++row)
            for (int column = 0; column < width; ++column)
                pixel(x + column, y + row, color);
    }

    void line(int x0, int y0, const int x1, const int y1, const std::uint8_t color,
              const bool interior_only = false) {
        const int dx = x1 > x0 ? x1 - x0 : x0 - x1;
        const int sx = x0 < x1 ? 1 : -1;
        const int dy_abs = y1 > y0 ? y1 - y0 : y0 - y1;
        const int dy = -dy_abs;
        const int sy = y0 < y1 ? 1 : -1;
        int error = dx + dy;
        for (;;) {
            pixel(x0, y0, color, interior_only);
            pixel(x0 + 1, y0, color, interior_only);
            if (x0 == x1 && y0 == y1) break;
            const int twice = error * 2;
            if (twice >= dy) { error += dy; x0 += sx; }
            if (twice <= dx) { error += dx; y0 += sy; }
        }
    }

    void marker(const int x, const int y, const std::uint8_t color, const bool selected) {
        const int radius = selected ? 5 : 4;
        for (int offset = -radius; offset <= radius; ++offset) {
            pixel(x + offset, y, color);
            pixel(x, y + offset, color);
        }
        rectangle(x - 2, y - 2, 5, 5, color);
        if (selected) {
            pixel(x - radius, y - radius, 7U);
            pixel(x + radius, y - radius, 7U);
            pixel(x - radius, y + radius, 7U);
            pixel(x + radius, y + radius, 7U);
        }
    }

    void theoretical_marker(const int x, const int y, const std::uint8_t color,
                            const bool selected) {
        for (int offset = -5; offset <= 5; ++offset) {
            const int vertical = offset < 0 ? 5 + offset : 5 - offset;
            pixel(x + offset, y - vertical, color);
            pixel(x + offset, y + vertical, color);
        }
        rectangle(x - 1, y - 1, 3, 3, color);
        if (selected) {
            pixel(x - 6, y, 7U); pixel(x + 6, y, 7U);
            pixel(x, y - 6, 7U); pixel(x, y + 6, 7U);
        }
    }

    int point_x(const Point point) const {
        return origin_x_ + static_cast<int>(point.x) * span_x_ / 1000;
    }
    int point_y(const Point point) const {
        return origin_y_ + static_cast<int>(point.y) * span_y_ / 1000;
    }

    void polygon(const Block& block) {
        if (block.vertex_count < 3U) return;
        configure(block);
        std::array<int, picoos::grinding::max_vertices> intersections{};
        for (int scan_y = 8; scan_y < static_cast<int>(map_height) - 8; ++scan_y) {
            std::size_t count{};
            for (std::size_t index = 0U; index < block.vertex_count; ++index) {
                const Point a = block.vertices[index];
                const Point b = block.vertices[(index + 1U) % block.vertex_count];
                const int ay = point_y(a);
                const int by = point_y(b);
                if ((ay <= scan_y && by > scan_y) || (by <= scan_y && ay > scan_y)) {
                    const int ax = point_x(a);
                    const int bx = point_x(b);
                    if (count < intersections.size())
                        intersections[count++] = ax + (scan_y - ay) * (bx - ax) / (by - ay);
                }
            }
            for (std::size_t index = 1U; index < count; ++index) {
                const int value = intersections[index];
                std::size_t destination = index;
                while (destination > 0U && intersections[destination - 1U] > value) {
                    intersections[destination] = intersections[destination - 1U];
                    --destination;
                }
                intersections[destination] = value;
            }
            for (std::size_t pair = 0U; pair + 1U < count; pair += 2U)
                rectangle(intersections[pair], scan_y,
                          intersections[pair + 1U] - intersections[pair] + 1, 1, 1U);
        }
        for (std::size_t index = 0U; index < block.vertex_count; ++index) {
            const Point a = block.vertices[index];
            const Point b = block.vertices[(index + 1U) % block.vertex_count];
            line(point_x(a), point_y(a), point_x(b), point_y(b), 2U);
        }
    }

private:
    int origin_x_{8};
    int origin_y_{8};
    int span_x_{static_cast<int>(map_width) - 17};
    int span_y_{static_cast<int>(map_height) - 17};
};

class GrindingTracker final {
public:
    GrindingTracker(const CalcApi* api, const CalcLaunchInfo* launch)
        : api_(api), launch_(launch), canvas_(api->display), files_(api->files) {}

    CalcResult run() {
        if (!calc::sdk::compatible(api_, CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                         CALC_CAPABILITY_INPUT | CALC_CAPABILITY_FILES, 16U) ||
            launch_ == nullptr || launch_->struct_size < sizeof(CalcLaunchInfo) ||
            api_->input == nullptr || api_->input->poll_event == nullptr || !files_.valid())
            return CALC_ERROR_INCOMPATIBLE_ABI;

        load();
        if ((launch_->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST) != 0U) {
            make_preview();
            selected_block_ = 0U;
            return dial_grid(document_.blocks[0], true);
        }
        const CalcResult result = block_list();
        return result == CALC_ERROR_EXIT_REQUESTED ? static_cast<CalcResult>(CALC_OK) : result;
    }

private:
    enum class BlockSetupShape : std::uint8_t { rectangle, square, polygon };

    void load() {
        std::size_t size{};
        const CalcResult result = files_.read_all("blocks.grnd", database_bytes, size);
        if (result == CALC_OK &&
            picoos::grinding::decode_document(
                std::span<const std::uint8_t>(database_bytes.data(), size), document_)) {
            status_ = "BLOCKS LOADED";
        } else if (result == CALC_ERROR_NOT_FOUND) {
            status_ = "NO SAVED BLOCKS";
        } else {
            storage_usable_ = false;
            status_ = "CANNOT READ BLOCKS - SAVING DISABLED";
        }
    }

    bool save() {
        if (!storage_usable_) {
            status_ = "CANNOT READ BLOCKS - SAVING DISABLED";
            return false;
        }
        std::size_t size{};
        if (!picoos::grinding::encode_document(document_, database_bytes, size)) {
            status_ = "SAVE ENCODE FAILED";
            return false;
        }
        const CalcResult result = files_.replace(
            "blocks.grnd", std::span<const std::uint8_t>(database_bytes.data(), size));
        status_ = result == CALC_OK ? "SAVED" : "SAVE FAILED";
        return result == CALC_OK;
    }

    CalcResult poll(CalcInputEvent& event) const {
        event = {sizeof(CalcInputEvent), CALC_INPUT_EVENT_NONE, CALC_KEY_NONE,
                 CALC_INPUT_MODIFIER_NONE, 0U, 0U};
        const CalcResult result = api_->input->poll_event(api_->input->context, &event);
        if (result == CALC_ERROR_WOULD_BLOCK) api_->core->sleep_milliseconds(api_->core->context, 10U);
        return result;
    }

    CalcResult title(const std::string_view value, const std::string_view right = {}) const {
        ++scene_generation_;
        CalcResult result = canvas_.clear(background);
        if (result != CALC_OK) return result;
        result = canvas_.rectangle(0, 0, 320U, 28U, panel_alt);
        if (result != CALC_OK) return result;
        result = canvas_.text(10, 9, value, text);
        if (result != CALC_OK || right.empty()) return result;
        const std::int32_t x = 310 - static_cast<std::int32_t>(
            glyph_count(right) * calc::font5x7::character_advance);
        return canvas_.text(x, 9, right, cyan);
    }

    template<class Draw>
    CalcResult repaint(calc::ui::Rect area, Draw draw) const {
        const auto saved = canvas_;
        calc::sdk::ClippedCanvas clip(saved,area.x,area.y,area.width,area.height);
        canvas_ = clip.canvas();
        const auto result = draw();
        canvas_ = saved;
        return result == CALC_OK ? canvas_.present() : result;
    }

    CalcResult draw_list(const std::size_t action) const {
        CalcResult result = title("GRIND TRACKER", unit_text(document_.unit));
        if (result != CALC_OK) return result;
        result = canvas_.text(10, 38, "SAVED BLOCKS", muted);
        if (result != CALC_OK) return result;
        if (document_.block_count == 0U) {
            result = canvas_.rectangle(10, 62, 300U, 128U, panel);
            if (result != CALC_OK) return result;
            result = canvas_.text(54, 104, "NO BLOCKS YET", text, 2U);
            if (result != CALC_OK) return result;
            result = canvas_.text(58, 139, "SELECT NEW TO START", muted);
            if (result != CALC_OK) return result;
        } else {
            for (std::size_t index = 0U; index < document_.block_count; ++index) {
                const std::int32_t y = 58 + static_cast<std::int32_t>(index * 25U);
                const bool selected = index == selected_block_;
                result = canvas_.rectangle(10, y, 300U, 22U, selected ? panel_alt : panel);
                if (result != CALC_OK) return result;
                result = canvas_.text(17, y + 7, document_.blocks[index].name_text(),
                                      selected ? cyan : text);
                if (result != CALC_OK) return result;
                char count[12]{};
                std::size_t size{};
                append_uint(count, sizeof(count), size, document_.blocks[index].point_count);
                append_text(count, sizeof(count), size, " PTS");
                result = canvas_.text(310 - static_cast<std::int32_t>(size * 6U), y + 7,
                                      {count, size}, muted);
                if (result != CALC_OK) return result;
            }
        }
        constexpr std::array<std::string_view, 4U> actions{
            "F1 OPEN", "F2 NEW", "F3 DELETE", "F4 UNITS"};
        for (std::size_t index = 0U; index < actions.size(); ++index) {
            const std::int32_t x = 8 + static_cast<std::int32_t>(index * 78U);
            result = canvas_.rectangle(x, 276, 72U, 28U, index == action ? cyan : panel_alt);
            if (result != CALC_OK) return result;
            result = canvas_.text(x + 8, 286, actions[index], index == action ? background : text);
            if (result != CALC_OK) return result;
        }
        result = canvas_.text(10, 309, status_, muted);
        return result == CALC_OK ? canvas_.present() : result;
    }

    CalcResult block_list() {
        std::size_t action = document_.block_count == 0U ? 1U : 0U;
        CalcResult result = draw_list(action);
        if (result != CALC_OK) return result;
        for (;;) {
            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            if (event.key == CALC_KEY_BACK) return CALC_OK;
            const auto old_selection = selected_block_;
            const auto old_action = action;
            const auto old_scene = scene_generation_;
            const auto old_status = status_;
            const auto old_unit = document_.unit;
            if (event.key == CALC_KEY_UP && document_.block_count != 0U) {
                selected_block_ = selected_block_ == 0U ? document_.block_count - 1U : selected_block_ - 1U;
            } else if (event.key == CALC_KEY_DOWN && document_.block_count != 0U) {
                selected_block_ = (selected_block_ + 1U) % document_.block_count;
            } else if (event.key == CALC_KEY_LEFT) {
                action = action == 0U ? 3U : action - 1U;
            } else if (event.key == CALC_KEY_RIGHT || event.key == CALC_KEY_TAB) {
                action = (action + ((event.key == CALC_KEY_TAB &&
                    (event.modifiers & CALC_INPUT_MODIFIER_ALT) != 0U) ? 3U : 1U)) % 4U;
            } else if (event.key == CALC_KEY_MENU) {
                action = 0U;
                if (document_.block_count != 0U) {
                    result = block_screen(document_.blocks[selected_block_]);
                    if (result != CALC_OK) return result;
                }
            } else if (event.key == CALC_KEY_FUNCTION_2) {
                action = 1U;
                if (!new_block()) status_ = "NEW BLOCK CANCELLED";
            } else if (event.key == CALC_KEY_FUNCTION_3) {
                action = 2U;
                delete_selected_block();
            } else if (event.key == CALC_KEY_FUNCTION_4) {
                action = 3U;
                toggle_units();
            } else if (event.key == CALC_KEY_CONFIRM) {
                if (action == 0U && document_.block_count != 0U) {
                    result = block_screen(document_.blocks[selected_block_]);
                    if (result != CALC_OK) return result;
                } else if (action == 1U) {
                    if (!new_block()) status_ = "NEW BLOCK CANCELLED";
                } else if (action == 2U) {
                    delete_selected_block();
                } else if (action == 3U) {
                    toggle_units();
                }
            } else {
                continue;
            }
            if (selected_block_ >= document_.block_count && selected_block_ != 0U)
                selected_block_ = document_.block_count - 1U;
            const auto draw = [&] { return draw_list(action); };
            if (old_scene != scene_generation_) result = draw();
            else {
                if (old_selection != selected_block_) {
                    result = repaint({10,58+static_cast<int>(old_selection*25U),300,22},draw);
                    if (result == CALC_OK) result = repaint({10,58+static_cast<int>(selected_block_*25U),300,22},draw);
                }
                if (result == CALC_OK && old_action != action) {
                    result = repaint({8+static_cast<int>(old_action*78U),276,72,28},draw);
                    if (result == CALC_OK) result = repaint({8+static_cast<int>(action*78U),276,72,28},draw);
                }
                if (result == CALC_OK && old_unit != document_.unit) result = repaint({280,0,40,28},draw);
                if (result == CALC_OK && old_status != status_) result = repaint({0,309,320,7},draw);
            }
            if (result != CALC_OK) return result;
        }
    }

    void toggle_units() {
        document_.unit = document_.unit == LengthUnit::inch
                             ? LengthUnit::millimeter : LengthUnit::inch;
        save();
        status_ = document_.unit == LengthUnit::inch ? "DISPLAY UNIT: IN" : "DISPLAY UNIT: MM";
    }

    void delete_selected_block() {
        if (document_.block_count == 0U) { status_ = "NO BLOCK TO DELETE"; return; }
        if (confirm("DELETE BLOCK?", document_.blocks[selected_block_].name_text())) {
            picoos::grinding::remove_block(document_, selected_block_);
            save();
            status_ = "BLOCK DELETED";
        } else {
            status_ = "DELETE CANCELLED";
        }
    }

    bool confirm(const std::string_view prompt, const std::string_view detail) const {
        calc::ui::Button remove(1U, {16, 118, 96U, 28U}, "DELETE", form_style);
        calc::ui::Button cancel(2U, {120, 118, 96U, 28U}, "CANCEL", form_style);
        calc::ui::Form<2U> form;
        form.add(remove);
        form.add(cancel);
        bool first = true;
        for (;;) {
            CalcResult result = first ? title(prompt) : static_cast<CalcResult>(CALC_OK);
            if (result == CALC_OK && first) result = canvas_.text(16, 72, detail, text, 2U);
            if (result == CALC_OK) result = first ? form.draw(canvas_) : form.draw_updates(canvas_, background);
            if (result == CALC_OK) result = canvas_.present();
            if (result != CALC_OK) return false;
            first = false;

            CalcInputEvent event{};
            do { result = poll(event); } while (result == CALC_ERROR_WOULD_BLOCK);
            if (result != CALC_OK) return false;
            const auto handled = form.handle(event);
            if (handled.action == calc::ui::Action::cancelled) return false;
            if (handled.action == calc::ui::Action::activated) return handled.control_id == 1U;
        }
    }

    bool new_block() {
        if (document_.block_count >= picoos::grinding::max_blocks) {
            status_ = "BLOCK LIMIT REACHED";
            return false;
        }
        calc::ui::TextBox<20U> name(1U, {76, 42, 236U, 26U}, "BLOCK NAME", form_style);
        calc::ui::Button shape(2U, {76, 76, 236U, 26U}, "RECTANGLE", form_style);
        calc::ui::TextBox<24U> width(3U, {76, 110, 236U, 26U}, "REQUIRED", form_style);
        calc::ui::TextBox<24U> height(4U, {76, 144, 236U, 26U}, "REQUIRED", form_style);
        calc::ui::Button create(5U, {76, 184, 112U, 28U}, "CREATE", form_style);
        calc::ui::Button cancel(6U, {200, 184, 112U, 28U}, "CANCEL", form_style);
        calc::ui::Label name_label(101U, {8, 42, 64U, 26U}, "NAME", form_style);
        calc::ui::Label shape_label(102U, {8, 76, 64U, 26U}, "SHAPE", form_style);
        calc::ui::Label width_label(103U, {8, 110, 64U, 26U}, "WIDTH", form_style);
        calc::ui::Label height_label(104U, {8, 144, 64U, 26U}, "HEIGHT", form_style);
        calc::ui::Label message(105U, {8,226,304U,7U}, {}, note_style);
        calc::ui::Form<11U> form;
        form.add(name_label); form.add(name);
        form.add(shape_label); form.add(shape);
        form.add(width_label); form.add(width);
        form.add(height_label); form.add(height);
        form.add(create); form.add(cancel);
        form.add(message);

        char default_name[20]{};
        std::size_t size{};
        append_text(default_name, sizeof(default_name), size, "BLOCK ");
        append_uint(default_name, sizeof(default_name), size,
                    static_cast<std::uint32_t>(document_.block_count + 1U));
        static_cast<void>(name.assign({default_name, size}));
        BlockSetupShape block_shape = BlockSetupShape::rectangle;
        bool name_pristine = true;
        std::string_view note{};
        auto select_shape = [&](const BlockSetupShape value) {
            block_shape = value;
            shape.set_text(value == BlockSetupShape::rectangle ? "RECTANGLE" :
                           value == BlockSetupShape::square ? "SQUARE" : "DRAW POLYGON");
            width_label.set_text(value == BlockSetupShape::square ? "SIZE" : "WIDTH");
            const bool dimensions = value != BlockSetupShape::polygon;
            width_label.set_visible(dimensions);
            width.set_visible(dimensions); width.set_enabled(dimensions);
            const bool show_height = value == BlockSetupShape::rectangle;
            height_label.set_visible(show_height);
            height.set_visible(show_height); height.set_enabled(show_height);
            if ((!dimensions && (form.focused_id() == 3U || form.focused_id() == 4U)) ||
                (!show_height && form.focused_id() == 4U))
                static_cast<void>(form.focus_next());
        };

        bool first = true;
        for (;;) {
            if (message.text() != note) message.set_text(note);
            CalcResult result = first ? title("NEW BLOCK", unit_text(document_.unit)) : static_cast<CalcResult>(CALC_OK);
            if (result != CALC_OK) return false;
            result = first ? form.draw(canvas_) : form.draw_updates(canvas_, background);
            if (result == CALC_OK && first)
                result = canvas_.text(8, 252, "F1 RECT  F2 SQUARE  F3 POLYGON", cyan);
            if (result == CALC_OK) result = canvas_.present();
            if (result != CALC_OK) return false;
            first = false;

            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return false;
            if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
                if (event.key == CALC_KEY_MENU) {
                    select_shape(BlockSetupShape::rectangle);
                    continue;
                }
                if (event.key == CALC_KEY_FUNCTION_2) {
                    select_shape(BlockSetupShape::square);
                    continue;
                }
                if (event.key == CALC_KEY_FUNCTION_3) {
                    select_shape(BlockSetupShape::polygon);
                    continue;
                }
            }
            if (event.type == CALC_INPUT_EVENT_TEXT && form.focused_id() == 1U &&
                name_pristine) {
                name.clear();
                name_pristine = false;
            } else if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                       editing_key(event.key) && form.focused_id() == 1U) {
                name_pristine = false;
            }
            const calc::ui::EventResult handled = form.handle(event);
            if (handled.action == calc::ui::Action::cancelled) return false;
            if (handled.action != calc::ui::Action::activated) continue;
            if (handled.control_id == 2U) {
                const auto next = static_cast<BlockSetupShape>(
                    (static_cast<std::uint8_t>(block_shape) + 1U) % 3U);
                select_shape(next);
                continue;
            }
            if (handled.control_id == 6U) return false;
            if (handled.control_id != 5U) continue;
            if (name.empty()) {
                note = "BLOCK NAME IS REQUIRED";
                continue;
            }
            if (block_shape == BlockSetupShape::polygon) {
                std::array<Point, picoos::grinding::max_vertices> vertices{};
                std::size_t count{};
                if (!draw_polygon(vertices, count)) {
                    first = true; // Restore the setup page after the polygon screen.
                    note = "POLYGON NOT CREATED";
                    continue;
                }
                if (picoos::grinding::add_polygon(document_, name.text(),
                        std::span<const Point>(vertices.data(), count)) == nullptr) {
                    first = true;
                    note = "COULD NOT CREATE BLOCK";
                    continue;
                }
                break;
            }
            const auto parsed_width = picoos::grinding::parse_length(
                width.text(), document_.unit, false);
            const auto parsed_height = block_shape == BlockSetupShape::square
                ? parsed_width
                : picoos::grinding::parse_length(height.text(), document_.unit, false);
            if (parsed_width.error != picoos::grinding::ParseError::none ||
                parsed_width.nanometers <= 0 ||
                parsed_height.error != picoos::grinding::ParseError::none ||
                parsed_height.nanometers <= 0) {
                note = block_shape == BlockSetupShape::square
                    ? "ENTER A POSITIVE SIZE" : "ENTER POSITIVE WIDTH AND HEIGHT";
                continue;
            }
            if (picoos::grinding::add_rectangle(document_, name.text(),
                    parsed_width.nanometers, parsed_height.nanometers) == nullptr) {
                note = "COULD NOT CREATE BLOCK";
                continue;
            }
            break;
        }
        selected_block_ = document_.block_count - 1U;
        selected_point_ = 0U;
        save();
        status_ = "BLOCK CREATED";
        return true;
    }

    bool draw_polygon(std::array<Point, picoos::grinding::max_vertices>& vertices,
                      std::size_t& count) const {
        Point cursor{500U, 500U};
        const auto draw_map = [&]() {
            Block preview{};
            preview.shape = picoos::grinding::ShapeKind::polygon;
            preview.vertex_count = static_cast<std::uint8_t>(count);
            for (std::size_t index = 0U; index < count; ++index) preview.vertices[index] = vertices[index];
            Raster raster;
            raster.clear(0U);
            raster.configure(preview);
            if (count >= 2U) {
                for (std::size_t index = 1U; index < count; ++index)
                    raster.line(raster.point_x(vertices[index - 1U]), raster.point_y(vertices[index - 1U]),
                                raster.point_x(vertices[index]), raster.point_y(vertices[index]), 2U);
            }
            for (std::size_t index = 0U; index < count; ++index)
                raster.marker(raster.point_x(vertices[index]), raster.point_y(vertices[index]), 3U, false);
            raster.marker(raster.point_x(cursor), raster.point_y(cursor), 5U, true);
            return canvas_.indexed4(map_x, map_y, map_width, map_height, map_palette, map_pixels);
        };
        const auto draw_count = [&]() {
            char note[48]{};
            std::size_t note_size{};
            append_uint(note, sizeof(note), note_size, static_cast<std::uint32_t>(count));
            append_text(note, sizeof(note), note_size, " VERTICES / BKSP REMOVES");
            auto result = canvas_.rectangle(10,236,300,7,background);
            return result == CALC_OK ? canvas_.text(10,236,{note,note_size},text) : result;
        };
        if (title("DRAW POLYGON") != CALC_OK ||
            canvas_.text(9,36,"ENTER ADD VERTEX  F2 / TAB CLOSE",muted) != CALC_OK ||
            canvas_.text(10,260,"MINIMUM 3, MAXIMUM 12",muted) != CALC_OK ||
            draw_map() != CALC_OK || draw_count() != CALC_OK || canvas_.present() != CALC_OK) return false;
        for (;;) {
            CalcInputEvent event{};
            const CalcResult result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return false;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            const auto old_cursor = cursor;
            const auto old_count = count;
            if (event.key == CALC_KEY_LEFT) cursor.x = cursor.x < 25U ? 0U : cursor.x - 25U;
            else if (event.key == CALC_KEY_RIGHT) cursor.x = cursor.x > 975U ? 1000U : cursor.x + 25U;
            else if (event.key == CALC_KEY_UP) cursor.y = cursor.y < 25U ? 0U : cursor.y - 25U;
            else if (event.key == CALC_KEY_DOWN) cursor.y = cursor.y > 975U ? 1000U : cursor.y + 25U;
            else if (event.key == CALC_KEY_CONFIRM && count < vertices.size()) vertices[count++] = cursor;
            else if ((event.key == CALC_KEY_TAB || event.key == CALC_KEY_FUNCTION_2) && count >= 3U)
                return true;
            else if (event.key == CALC_KEY_BACKSPACE) {
                if (count != 0U) --count;
            } else if (event.key == CALC_KEY_BACK) return false;
            if (old_count != count) {
                if (draw_map() != CALC_OK || draw_count() != CALC_OK) return false;
            } else if (old_cursor.x != cursor.x || old_cursor.y != cursor.y) {
                Raster raster;
                Block preview{}; preview.shape = picoos::grinding::ShapeKind::polygon;
                raster.configure(preview);
                for (const auto point : {old_cursor,cursor})
                    if (repaint({map_x+raster.point_x(point)-5,map_y+raster.point_y(point)-5,11,11},draw_map) != CALC_OK)
                        return false;
            } else continue;
            if (canvas_.present() != CALC_OK) return false;
        }
    }

    CalcResult draw_target(const Block& block) const {
        const auto summary = picoos::grinding::target_summary(block);
        const CalcResult result = canvas_.rectangle(7, 30, 306U, 30U, panel_alt);
        if (result != CALC_OK) return result;
        char target_line[48]{};
        std::size_t target_size{};
        append_text(target_line, sizeof(target_line), target_size, "TARGET ");
        if (summary.valid()) {
            char value[32]{};
            picoos::grinding::format_length(summary.average_nm(), document_.unit,
                                             value, sizeof(value));
            append_text(target_line, sizeof(target_line), target_size, value);
            append_char(target_line, sizeof(target_line), target_size, ' ');
            append_text(target_line, sizeof(target_line), target_size, unit_text(document_.unit));
        } else {
            append_text(target_line, sizeof(target_line), target_size, "--");
        }
        return canvas_.text(13, 38, {target_line, target_size}, summary.valid() ? green : amber, 2U);
    }

    CalcResult draw_block(const Block& block, const std::size_t action,
                          const Point* cursor = nullptr, const std::string_view action_note = {}) const {
        char dimensions[48]{};
        std::size_t dimensions_size{};
        if (block.shape == picoos::grinding::ShapeKind::rectangle) {
            char width[24]{};
            char height[24]{};
            picoos::grinding::format_length(block.nominal_width_nm, document_.unit,
                                             width, sizeof(width));
            picoos::grinding::format_length(block.nominal_height_nm, document_.unit,
                                             height, sizeof(height));
            append_text(dimensions, sizeof(dimensions), dimensions_size, width);
            append_text(dimensions, sizeof(dimensions), dimensions_size, "×");
            append_text(dimensions, sizeof(dimensions), dimensions_size, height);
        } else {
            append_text(dimensions, sizeof(dimensions), dimensions_size, "DRAWN POLYGON");
        }
        CalcResult result = title(block.name_text(), {dimensions, dimensions_size});
        if (result != CALC_OK) return result;
        result = draw_target(block);
        if (result != CALC_OK) return result;

        Raster raster;
        raster.clear(0U);
        raster.polygon(block);
        const auto plane = picoos::grinding::best_fit_plane(block);
        const auto level_line = picoos::grinding::center_level_line(block, plane);
        if (level_line.visible) {
            raster.line(raster.point_x(level_line.start), raster.point_y(level_line.start),
                        raster.point_x(level_line.end), raster.point_y(level_line.end), 4U, true);
        }
        for (std::size_t index = 0U; index < block.point_count; ++index) {
            const GrindPoint& point = block.points[index];
            const std::uint8_t point_color = point_marker_color(point.kind);
            if (point.kind == PointKind::theoretical)
                raster.theoretical_marker(raster.point_x(point.location),
                                           raster.point_y(point.location), point_color,
                                           index == selected_point_);
            else
                raster.marker(raster.point_x(point.location), raster.point_y(point.location),
                              point_color, index == selected_point_);
        }
        if (cursor != nullptr)
            raster.marker(raster.point_x(*cursor), raster.point_y(*cursor),
                          picoos::grinding::point_inside_block(block, *cursor) ? 7U : 6U, true);
        result = canvas_.indexed4(map_x, map_y, map_width, map_height, map_palette, map_pixels);
        if (result != CALC_OK) return result;

        if (block.point_count == 0U) {
            result = canvas_.text(11, 229, "NO POINTS - ADD MEASURED OR THEORETICAL", amber);
        } else {
            const GrindPoint& point = block.points[selected_point_];
            char line[56]{};
            std::size_t size{};
            result = canvas_.text(10, 227, point.name_text(),
                                  map_palette[point_marker_color(point.kind)]);
            if (result != CALC_OK) return result;
            append_text(line, sizeof(line), size,
                        point.kind == PointKind::measured ? "ACTUAL " : "EXPECTED ");
            std::int64_t point_profile{};
            if (picoos::grinding::point_profile(point, plane, point_profile)) {
                char value[32]{};
                picoos::grinding::format_length(point_profile, document_.unit,
                                                 value, sizeof(value), true);
                append_text(line, sizeof(line), size, value);
            } else append_text(line, sizeof(line), size, "--");
            append_text(line, sizeof(line), size, "  DIAL ");
            if ((point.flags & picoos::grinding::point_has_dial) != 0U) {
                char value[32]{};
                picoos::grinding::format_length(point.dial_nm, document_.unit,
                                                 value, sizeof(value));
                append_text(line, sizeof(line), size, value);
            } else append_text(line, sizeof(line), size, "--");
            result = canvas_.text(10, 240, {line, size}, text);
            if (result == CALC_OK) {
                std::int64_t point_value{};
                if (picoos::grinding::point_target(point, plane, point_value)) {
                    char detail[48]{};
                    std::size_t detail_size{};
                    append_text(detail, sizeof(detail), detail_size, "POINT TARGET ");
                    char value[32]{};
                    picoos::grinding::format_length(point_value, document_.unit,
                                                     value, sizeof(value));
                    append_text(detail, sizeof(detail), detail_size, value);
                    result = canvas_.text(10, 253, {detail, detail_size}, green);
                } else {
                    const std::string_view note = !picoos::grinding::point_profile(
                        point, plane, point_profile)
                        ? (point.kind == PointKind::theoretical ? "NEEDS A BEST-FIT PLANE"
                                                               : "F3 ENTER PROFILE")
                        : "F4 ENTER GRINDER DIAL";
                    result = canvas_.text(10, 253, note, muted);
                }
            }
        }
        if (result != CALC_OK) return result;
        if (level_line.visible) {
            result = canvas_.text(244, 253, "LEVEL LINE", map_palette[4]);
            if (result != CALC_OK) return result;
        }
        constexpr std::array<std::string_view, 7U> keys{"F1", "F2", "F3", "F4", "F5", "F6", "F7"};
        constexpr std::array<std::string_view, 7U> actions{
            "ACTUAL", "THEORY", "POINT", "DIAL", "DELETE", "CORNER", "QUICK"};
        const std::size_t action_count = block.shape == picoos::grinding::ShapeKind::rectangle ? 7U : 5U;
        const auto stride = 312 / static_cast<std::int32_t>(action_count);
        const auto width = static_cast<std::uint32_t>(stride - 4);
        for (std::size_t index = 0U; index < action_count; ++index) {
            const auto x = 6 + static_cast<std::int32_t>(index) * stride;
            const auto foreground = index == action ? background : text;
            const auto label_width = static_cast<std::int32_t>(actions[index].size() * 6U);
            result = canvas_.rectangle(x, 274, width, 29U, index == action ? cyan : panel_alt);
            if (result != CALC_OK) return result;
            result = canvas_.text(x + (static_cast<std::int32_t>(width) - 12) / 2, 279, keys[index], foreground);
            if (result != CALC_OK) return result;
            result = canvas_.text(x + (static_cast<std::int32_t>(width) - label_width) / 2,
                                  291, actions[index], foreground);
            if (result != CALC_OK) return result;
        }
        if (!action_note.empty())
            result = canvas_.text(9, 308, action_note, muted);
        else if (cursor != nullptr)
            result = canvas_.text(9, 308, "ENTER PLACE POINT", muted);
        else if (block.point_count > 1U)
            result = canvas_.text(9, 308, "LEFT/RIGHT SELECT POINT", muted);
        return result == CALC_OK ? canvas_.present() : result;
    }

    CalcResult block_screen(Block& block) {
        std::size_t action{};
        const bool can_generate_corners = block.shape == picoos::grinding::ShapeKind::rectangle;
        const std::size_t action_count = can_generate_corners ? 7U : 5U;
        selected_point_ = 0U;
        std::string_view action_note{};
        CalcResult result = draw_block(block, action);
        if (result != CALC_OK) return result;
        for (;;) {
            CalcInputEvent event{};
            result = poll(event);
            if (result == CALC_ERROR_WOULD_BLOCK) continue;
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            if (event.key == CALC_KEY_BACK) return CALC_OK;
            const auto old_selection = selected_point_;
            const auto old_action = action;
            const auto old_note = action_note;
            const auto old_scene = scene_generation_;
            const auto old_count = block.point_count;
            action_note = {};
            if (event.key == CALC_KEY_LEFT && block.point_count != 0U) {
                selected_point_ = selected_point_ == 0U ? block.point_count - 1U : selected_point_ - 1U;
            } else if (event.key == CALC_KEY_RIGHT && block.point_count != 0U) {
                selected_point_ = (selected_point_ + 1U) % block.point_count;
            } else if (event.key == CALC_KEY_UP) {
                action = action == 0U ? action_count - 1U : action - 1U;
            } else if (event.key == CALC_KEY_DOWN || event.key == CALC_KEY_TAB) {
                action = (action + ((event.key == CALC_KEY_TAB &&
                    (event.modifiers & CALC_INPUT_MODIFIER_ALT) != 0U) ? action_count-1U : 1U)) % action_count;
            } else {
                switch (event.key) {
                    case CALC_KEY_MENU: action = 0U; break;
                    case CALC_KEY_FUNCTION_2: action = 1U; break;
                    case CALC_KEY_FUNCTION_3: action = 2U; break;
                    case CALC_KEY_FUNCTION_4: action = 3U; break;
                    case CALC_KEY_FUNCTION_5: action = 4U; break;
                    case CALC_KEY_FUNCTION_6:
                        if (!can_generate_corners) continue;
                        action = 5U;
                        break;
                    case CALC_KEY_FUNCTION_7:
                        if (!can_generate_corners) continue;
                        action = 6U;
                        break;
                    case CALC_KEY_CONFIRM: break;
                    default: continue;
                }
                if (action == 0U) result = add_point(block, PointKind::measured);
                else if (action == 1U) result = add_point(block, PointKind::theoretical);
                else if (action == 2U && block.point_count != 0U)
                    result = edit_point(block, selected_point_, false);
                else if (action == 3U) result = dial_grid(block);
                else if (action == 4U) delete_point(block);
                else if (action == 5U) action_note = generate_corners(block);
                else if (action == 6U) result = quick_points(block);
                if (result == CALC_ERROR_CANCELLED) result = CALC_OK;
                if (result != CALC_OK) return result;
            }
            if (selected_point_ >= block.point_count && selected_point_ != 0U)
                selected_point_ = block.point_count - 1U;
            const auto draw = [&] { return draw_block(block,action,nullptr,action_note); };
            if (old_scene != scene_generation_) result = draw();
            else {
                if (old_count != block.point_count) result = repaint({7,30,306,235},draw);
                else if (old_selection != selected_point_) {
                    Raster raster;
                    raster.configure(block);
                    for (const auto index : {old_selection,selected_point_}) {
                        const auto point = block.points[index].location;
                        result = repaint({map_x+raster.point_x(point)-6,map_y+raster.point_y(point)-6,13,13},draw);
                        if (result != CALC_OK) return result;
                    }
                    result = repaint({8,227,304,33},draw);
                }
                if (result == CALC_OK && old_action != action) {
                    const auto stride = 312/static_cast<int>(action_count);
                    result = repaint({6+static_cast<int>(old_action)*stride,274,static_cast<unsigned>(stride-4),29},draw);
                    if (result == CALC_OK) result = repaint({6+static_cast<int>(action)*stride,274,static_cast<unsigned>(stride-4),29},draw);
                }
                if (result == CALC_OK && (old_note != action_note || old_count != block.point_count))
                    result = repaint({0,308,320,7},draw);
            }
            if (result != CALC_OK) return result;
        }
    }

    std::string_view generate_corners(Block& block) {
        using picoos::grinding::AddPointsResult;
        const std::size_t previous_count = block.point_count;
        switch (picoos::grinding::add_corner_points(block)) {
            case AddPointsResult::already_present: return "THEORY CORNERS ALREADY PRESENT";
            case AddPointsResult::no_room: return "NOT ENOUGH ROOM FOR CORNER POINTS";
            case AddPointsResult::unsupported:
            case AddPointsResult::invalid_inset: return "CORNERS REQUIRE A RECTANGLE OR SQUARE";
            case AddPointsResult::added: break;
        }
        if (save()) {
            selected_point_ = previous_count;
            return "CORNER POINTS ADDED";
        }
        while (block.point_count > previous_count)
            picoos::grinding::remove_point(block, block.point_count - 1U);
        return status_;
    }

    CalcResult quick_points(Block& block) {
        using namespace picoos::grinding;
        constexpr std::array<std::string_view,2U> layouts{"CORNER INSET", "EDGE INSET"};
        calc::ui::Label layout_label(101U,{8,48,88U,26U},"LAYOUT",form_style);
        calc::ui::ComboBox layout(1U,{96,48,216U,26U},form_style);
        layout.set_items(layouts);
        calc::ui::Label inset_label(102U,{8,88,88U,26U},"INSET",form_style);
        calc::ui::TextBox<24U> inset(2U,{96,88,216U,26U},"DISTANCE",form_style);
        calc::ui::Label hint(103U,{8,134,304U,7U},{},note_style);
        calc::ui::Button create(3U,{96,196,104U,28U},"CREATE",form_style);
        calc::ui::Button cancel(4U,{208,196,104U,28U},"CANCEL",form_style);
        calc::ui::Label message(104U,{8,240,304U,7U},{},note_style);
        calc::ui::Form<8U> form;
        form.add(layout_label); form.add(layout);
        form.add(inset_label); form.add(inset);
        form.add(hint); form.add(create); form.add(cancel); form.add(message);
        static_cast<void>(form.focus(2U));
        std::string_view note{};
        bool first=true;
        for (;;) {
            const std::string_view description = layout.selected_index()==0U
                ? "4 ACTUAL POINTS NEAR THE CORNERS" : "4 ACTUAL POINTS AT EDGE MIDPOINTS";
            if (hint.text()!=description) hint.set_text(description);
            if (message.text()!=note) message.set_text(note);
            CalcResult result = first ? title("QUICK POINTS",unit_text(document_.unit)) : static_cast<CalcResult>(CALC_OK);
            if (result==CALC_OK && first) result=canvas_.text(8,154,"F3 POINT EDITS NAMES AND ACTUAL VALUES",muted);
            if (result==CALC_OK && first) result=canvas_.text(8,174,"EXISTING POINTS ARE KEPT",muted);
            if (result==CALC_OK && first) result=canvas_.text(8,280,"INSET < HALF WIDTH AND HEIGHT",muted);
            if (result==CALC_OK && first) result=canvas_.text(8,294,"IN OR MM SUFFIX ALSO ACCEPTED",muted);
            if (result==CALC_OK) result=first ? form.draw(canvas_) : form.draw_updates(canvas_,background);
            if (result==CALC_OK) result=canvas_.present();
            if (result!=CALC_OK) return result;
            first=false;
            CalcInputEvent event{};
            do { result=poll(event); } while(result==CALC_ERROR_WOULD_BLOCK);
            if(result!=CALC_OK) return result;
            const auto handled=form.handle(event);
            if(handled.action==calc::ui::Action::cancelled ||
               (handled.action==calc::ui::Action::activated && handled.control_id==4U))
                return CALC_ERROR_CANCELLED;
            if(handled.action==calc::ui::Action::changed) note={};
            if(handled.action!=calc::ui::Action::activated || handled.control_id!=3U) continue;
            const auto parsed=parse_length(inset.text(),document_.unit,false);
            if(parsed.error!=ParseError::none) { note="ENTER A NONNEGATIVE INSET DISTANCE"; continue; }
            const auto old_count=block.point_count;
            const auto added=add_inset_points(block,layout.selected_index()==0U ? InsetLayout::corners : InsetLayout::edges,
                                              parsed.nanometers,PointKind::measured);
            switch(added) {
                case AddPointsResult::invalid_inset: note="INSET TOO SMALL OR AT/PAST BLOCK CENTER"; continue;
                case AddPointsResult::unsupported: note="REQUIRES A RECTANGLE OR SQUARE"; continue;
                case AddPointsResult::already_present: note="ACTUAL POINTS ALREADY PRESENT"; continue;
                case AddPointsResult::no_room: note="NOT ENOUGH ROOM; NO POINTS ADDED"; continue;
                case AddPointsResult::added: break;
            }
            if(save()) { selected_point_=old_count; return CALC_OK; }
            while(block.point_count>old_count) remove_point(block,block.point_count-1U);
            note=status_;
        }
    }

    CalcResult edit_point(Block& block, const std::size_t point_index, const bool adding) {
        using namespace picoos::grinding;
        auto& point = block.points[point_index];
        const bool measured = point.kind == PointKind::measured;
        calc::ui::TextBox<max_point_name_length> name(1U, {112, 42, 200U, 26U}, "REQUIRED", form_style);
        calc::ui::TextBox<24U> profile(2U, {112, 76, 200U, 26U}, "OPTIONAL", form_style);
        calc::ui::TextBox<12U> projection(3U, {112, 110, 200U, 26U}, "1", form_style);
        calc::ui::Button save_button(4U, {112, 152, 96U, 28U}, "SAVE", form_style);
        calc::ui::Button cancel_button(5U, {216, 152, 96U, 28U}, "CANCEL", form_style);
        calc::ui::Label name_label(101U, {8, 42, 100U, 26U}, "POINT NAME", form_style);
        calc::ui::Label profile_label(102U, {8, 76, 100U, 26U},
                                      measured ? "ACTUAL ±" : "PLANE ±", form_style);
        calc::ui::Label projection_label(104U, {8, 110, 100U, 26U}, "PROJECTION", form_style);
        char profile_display[32]{};
        std::int64_t profile_nm{};
        if (point_profile(point, best_fit_plane(block), profile_nm)) {
            format_length(profile_nm, document_.unit, profile_display, sizeof(profile_display), true);
        }
        calc::ui::Label expected_value(103U, {112, 76, 200U, 26U},
                                       profile_display[0] == '\0' ? "UNAVAILABLE" : profile_display,
                                       form_style);
        static_cast<void>(name.assign(point.name_text()));
        if (measured) static_cast<void>(profile.assign(profile_display));
        char factor_display[9]{};
        format_projection_factor(point.projection_factor, factor_display);
        static_cast<void>(projection.assign(factor_display));
        profile.set_visible(measured);
        expected_value.set_visible(!measured);

        calc::ui::Label message(105U, {8,196,304U,7U}, {}, note_style);
        calc::ui::Form<10U> form;
        form.add(name_label); form.add(name);
        form.add(profile_label); form.add(profile); form.add(expected_value);
        form.add(projection_label); form.add(projection);
        form.add(save_button); form.add(cancel_button);
        form.add(message);

        bool replace_name = true;
        bool replace_profile = true;
        bool replace_projection = true;
        std::string_view note{};
        bool first = true;
        for (;;) {
            if (message.text() != note) message.set_text(note);
            CalcResult result = first ? title(adding ? "NEW POINT" : "EDIT POINT", unit_text(document_.unit)) : static_cast<CalcResult>(CALC_OK);
            if (result == CALC_OK && first && adding && !measured)
                result = canvas_.text(8,220,"PROJECTION = AVERAGE OF ACTUAL POINTS",muted);
            if (result == CALC_OK && first && adding && !measured)
                result = canvas_.text(8,234,"NO ACTUAL POINTS: DEFAULT 1; EDITABLE",muted);
            if (result == CALC_OK) result = first ? form.draw(canvas_) : form.draw_updates(canvas_, background);
            if (result == CALC_OK) result = canvas_.present();
            if (result != CALC_OK) return result;
            first = false;

            CalcInputEvent event{};
            do { result = poll(event); } while (result == CALC_ERROR_WOULD_BLOCK);
            if (result != CALC_OK) return result;

            const auto focused = form.focused_id();
            if (event.type == CALC_INPUT_EVENT_TEXT && event.codepoint >= 0x20U &&
                calc::font5x7::supported(event.codepoint)) {
                if (focused == 1U && replace_name) name.clear();
                if (focused == 2U && replace_profile) profile.clear();
                if (focused == 3U && replace_projection) projection.clear();
                if (focused == 1U) replace_name = false;
                if (focused == 2U) replace_profile = false;
                if (focused == 3U) replace_projection = false;
                note = {};
            } else if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                       editing_key(event.key)) {
                if (focused == 1U) replace_name = false;
                if (focused == 2U) replace_profile = false;
                if (focused == 3U) replace_projection = false;
            }

            const auto handled = form.handle(event);
            if (handled.action == calc::ui::Action::cancelled ||
                (handled.action == calc::ui::Action::activated && handled.control_id == 5U))
                return CALC_ERROR_CANCELLED;
            if (handled.action != calc::ui::Action::activated || handled.control_id != 4U)
                continue;

            if (!valid_point_name(name.text()) || point_name_in_use(block, point_index, name.text())) {
                note = "ENTER A UNIQUE POINT NAME";
                static_cast<void>(form.focus(1U));
                continue;
            }
            GrindPoint updated = point;
            assign_point_name(updated, name.text());
            updated.projection_factor = projection.empty() ? projection_scale :
                                        parse_projection_factor(projection.text());
            if (updated.projection_factor == 0U) {
                note = "FACTOR: ABOVE 0 TO 1, UP TO 6 DECIMALS";
                static_cast<void>(form.focus(3U));
                continue;
            }
            if (measured && profile.text() != profile_display) {
                const auto parsed = parse_length(profile.text(), document_.unit);
                if (parsed.error == ParseError::none) {
                    updated.profile_nm = parsed.nanometers;
                    updated.flags |= point_has_profile;
                } else if (profile.empty()) {
                    updated.profile_nm = 0;
                    updated.flags = static_cast<std::uint8_t>(updated.flags & ~point_has_profile);
                } else {
                    note = "ENTER A VALID PROFILE";
                    static_cast<void>(form.focus(2U));
                    continue;
                }
            }
            const GrindPoint previous = point;
            point = updated;
            if (save()) return CALC_OK;
            point = previous;
            note = status_;
        }
    }

    CalcResult add_point(Block& block, const PointKind kind) {
        if (block.point_count >= picoos::grinding::max_stations) return CALC_OK;
        Point cursor = block.point_count == 0U ? Point{500U, 500U}
                                              : block.points[selected_point_].location;
        CalcResult result = draw_block(block,0U,&cursor);
        if (result != CALC_OK) return result;
        for (;;) {
            CalcInputEvent event{};
            do { result = poll(event); } while (result == CALC_ERROR_WOULD_BLOCK);
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            const auto old_cursor = cursor;
            if (event.key == CALC_KEY_LEFT) cursor.x = cursor.x < 25U ? 0U : cursor.x - 25U;
            else if (event.key == CALC_KEY_RIGHT) cursor.x = cursor.x > 975U ? 1000U : cursor.x + 25U;
            else if (event.key == CALC_KEY_UP) cursor.y = cursor.y < 25U ? 0U : cursor.y - 25U;
            else if (event.key == CALC_KEY_DOWN) cursor.y = cursor.y > 975U ? 1000U : cursor.y + 25U;
            else if (event.key == CALC_KEY_BACK) return CALC_OK;
            else if (event.key == CALC_KEY_CONFIRM) {
                if (picoos::grinding::add_point(block, cursor, kind) == nullptr) continue;
                const std::size_t index = block.point_count - 1U;
                result = edit_point(block, index, true);
                if (result == CALC_OK) selected_point_ = index;
                else picoos::grinding::remove_point(block, index);
                return result;
            }
            if (old_cursor.x == cursor.x && old_cursor.y == cursor.y) continue;
            Raster raster;
            raster.configure(block);
            for (const auto point : {old_cursor,cursor}) {
                result = repaint({map_x+raster.point_x(point)-5,map_y+raster.point_y(point)-5,11,11},
                    [&] { return draw_block(block,0U,&cursor); });
                if (result != CALC_OK) return result;
            }
            result = canvas_.present();
            if (result != CALC_OK) return result;
        }
    }

    struct DialGridSource {
        enum Column : std::size_t { point_column, profile_column, dial_column };

        GrindingTracker& app;
        Block& block;
        std::array<picoos::grinding::ProfileRow, picoos::grinding::max_stations> rows;
        std::array<char, 32U> value{};
        std::string_view message{};

        static std::string_view read(void* context, std::size_t row, std::size_t column) {
            auto& source = *static_cast<DialGridSource*>(context);
            const auto& entry = source.rows[row];
            const auto& point = source.block.points[entry.point_index];
            if (column == point_column) {
                std::size_t size{};
                append_text(source.value.data(), source.value.size(), size,
                            point.kind == PointKind::measured ? "A " : "T ");
                append_text(source.value.data(), source.value.size(), size, point.name_text());
                return {source.value.data(), size};
            }
            const bool profile = column == profile_column;
            if (profile && !entry.available) return "—";
            if (!profile && (point.flags & picoos::grinding::point_has_dial) == 0U) return {};
            const auto length = profile ? entry.profile_nm : point.dial_nm;
            picoos::grinding::format_length(length, source.app.document_.unit, source.value.data(),
                                             source.value.size(), profile);
            return source.value.data();
        }

        static CalcColor cell_foreground(void* context, std::size_t row, std::size_t column,
                                         CalcColor default_color) {
            if (column != point_column) return default_color;
            const auto& source = *static_cast<const DialGridSource*>(context);
            const auto& point = source.block.points[source.rows[row].point_index];
            return map_palette[point_marker_color(point.kind)];
        }

        static bool write(void* context, std::size_t row, std::size_t, std::string_view value) {
            using namespace picoos::grinding;
            auto& source = *static_cast<DialGridSource*>(context);
            auto& point = source.block.points[source.rows[row].point_index];
            const auto parsed = parse_length(value, source.app.document_.unit);
            if (!value.empty() && parsed.error != ParseError::none) {
                source.message = "ENTER A VALID DIAL VALUE";
                return false;
            }

            const auto previous_dial = point.dial_nm;
            const auto previous_flags = point.flags;
            point.dial_nm = parsed.nanometers;
            if (value.empty())
                point.flags = static_cast<std::uint8_t>(point.flags & ~point_has_dial);
            else
                point.flags |= point_has_dial;

            if (source.app.save()) return true;
            point.dial_nm = previous_dial;
            point.flags = previous_flags;
            source.message = source.app.status_;
            return false;
        }
    };

    CalcResult dial_grid(Block& block, const bool preview = false) {
        using namespace picoos::grinding;
        DialGridSource source{*this, block, points_by_profile(block)};
        calc::ui::DataGridColumn columns[]{
            {"Point", 122U},
            {"Profile", 86U, false, true},
            {"Grinder Dial", 94U, true, true},
        };
        calc::ui::DataGrid<24U> grid(1U, {8, 69, 304U, 182U}, form_style);
        grid.set_row_height(20U);
        grid.set_data(block.point_count, columns, {&source, DialGridSource::read,
                                                 DialGridSource::write, DialGridSource::cell_foreground});
        for (std::size_t row = 0; row < block.point_count; ++row) {
            if ((block.points[source.rows[row].point_index].flags & point_has_dial) == 0U) {
                static_cast<void>(grid.select_cell({row, DialGridSource::dial_column}));
                break;
            }
        }
        if (block.point_count != 0U && grid.selected_cell().column != DialGridSource::dial_column)
            static_cast<void>(grid.select_cell({0U, DialGridSource::dial_column}));

        calc::ui::Button return_button(2U, {8, 287, 82U, 24U}, "Back to Map", form_style);
        calc::ui::Form<2U> form;
        form.add(grid);
        form.add(return_button);

        const auto unit = document_.unit;
        bool first = true;
        bool target_valid{};
        std::int64_t target_value{};
        bool rejected{};
        std::string_view rejection{};
        std::uint32_t shown_projection = projection_scale;
        for (;;) {
            const auto summary = target_summary(block);
            CalcResult result = first ? title(block.name_text(), unit_text(unit)) : static_cast<CalcResult>(CALC_OK);
            if (result == CALC_OK && (first || target_valid != summary.valid() ||
                                      target_value != summary.average_nm())) {
                result = first ? draw_target(block) : repaint({97,38,214,14},[&] { return draw_target(block); });
                target_valid = summary.valid(); target_value = summary.average_nm();
            }
            if (result == CALC_OK) result = first ? form.draw(canvas_) : form.draw_updates(canvas_,background);
            if (result == CALC_OK && (first || rejected != grid.commit_rejected() ||
                                      (grid.commit_rejected() && rejection != source.message))) {
                if (!first) result = canvas_.rectangle(8,262,304,7,background);
                if (result != CALC_OK) return result;
                if (grid.commit_rejected()) {
                    result = canvas_.text(8, 262, source.message, amber);
                } else if (block.point_count == 0U) {
                    result = canvas_.text(8, 262, "ADD POINTS ON THE BLOCK MAP", muted);
                } else {
                    result = canvas_.text(8, 262, "A ACTUAL",
                                          map_palette[point_marker_color(PointKind::measured)]);
                    if (result == CALC_OK)
                        result = canvas_.text(68, 262, "T THEORETICAL",
                                              map_palette[point_marker_color(PointKind::theoretical)]);
                    if (result == CALC_OK)
                        result = canvas_.text(186, 262, "HIGHEST PROFILE FIRST", muted);
                }
                rejected = grid.commit_rejected(); rejection = source.message;
            }
            if (result == CALC_OK && block.point_count != 0U) {
                const auto& selected = block.points[source.rows[grid.selected_cell().row].point_index];
                if (first || shown_projection != selected.projection_factor) {
                    if (!first) result = canvas_.rectangle(8,274,304,7,background);
                    shown_projection = selected.projection_factor;
                if (result == CALC_OK && selected.projection_factor != projection_scale) {
                    char value[9]{};
                    format_projection_factor(selected.projection_factor, value);
                    char line[32]{};
                    std::size_t size{};
                    append_text(line, sizeof(line), size, "PROJECTION FACTOR ");
                    append_text(line, sizeof(line), size, value);
                    result = canvas_.text(8, 274, {line, size}, cyan);
                }
                }
            }
            if (result == CALC_OK) result = canvas_.present();
            if (result != CALC_OK || preview) return result;
            first = false;

            CalcInputEvent event{};
            do { result = poll(event); } while (result == CALC_ERROR_WOULD_BLOCK);
            if (result != CALC_OK) return result;
            const auto handled = form.handle(event);
            if (handled.action == calc::ui::Action::cancelled ||
                (handled.action == calc::ui::Action::activated && handled.control_id == 2U)) {
                if (block.point_count != 0U)
                    selected_point_ = source.rows[grid.selected_cell().row].point_index;
                return CALC_OK;
            }
        }
    }

    void delete_point(Block& block) {
        if (block.point_count == 0U) { status_ = "NO POINT TO DELETE"; return; }
        if (confirm("DELETE POINT?", block.points[selected_point_].name_text())) {
            picoos::grinding::remove_point(block, selected_point_);
            save();
            status_ = "POINT DELETED";
        }
    }

    void make_preview() {
        document_ = {};
        document_.unit = LengthUnit::inch;
        Block* block = picoos::grinding::add_rectangle(
            document_, "FIXTURE BLOCK A", 6LL * 25'400'000LL, 4LL * 25'400'000LL);
        if (block == nullptr) return;
        GrindPoint* point = picoos::grinding::add_point(*block, {200U, 200U}, PointKind::measured);
        picoos::grinding::assign_point_name(*point, "Front Left");
        point->profile_nm = 50'800; point->dial_nm = 31'750'000;
        point->flags = picoos::grinding::point_has_profile | picoos::grinding::point_has_dial;
        point = picoos::grinding::add_point(*block, {800U, 200U}, PointKind::measured);
        picoos::grinding::assign_point_name(*point, "Front Right");
        point->profile_nm = -25'400; point->dial_nm = 31'775'400;
        point->flags = picoos::grinding::point_has_profile | picoos::grinding::point_has_dial;
        point = picoos::grinding::add_point(*block, {200U, 800U}, PointKind::measured);
        picoos::grinding::assign_point_name(*point, "Back Left");
        point->profile_nm = 12'700;
        point->flags = picoos::grinding::point_has_profile;
        point = picoos::grinding::add_point(*block, {700U, 700U}, PointKind::theoretical);
        picoos::grinding::assign_point_name(*point, "Back Right");
        point->dial_nm = 31'762'700;
        point->flags = picoos::grinding::point_has_dial;
    }

    const CalcApi* api_{};
    const CalcLaunchInfo* launch_{};
    mutable calc::sdk::Canvas canvas_;
    mutable std::uint32_t scene_generation_{};
    calc::sdk::Files files_;
    Document document_{};
    std::size_t selected_block_{};
    std::size_t selected_point_{};
    std::string_view status_{"READY"};
    bool storage_usable_{true};
};

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                  const CalcLaunchInfo* launch) {
    if (initialized_data_anchor == 0U) initialized_data_anchor = 1U;
    GrindingTracker app(api, launch);
    return app.run();
}
