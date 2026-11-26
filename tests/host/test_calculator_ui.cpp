// Exercise the shipped entry point and controls through the same C ABI as the simulator.
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "../../apps/calculator/src/main.cpp"

namespace {
void require(bool value, const char* text) {
    if (!value) {
        std::cerr << "FAIL: " << text << '\n';
        std::exit(1);
    }
}
struct Workflow {
    struct Step {
        CalcInputEvent event{};
        std::string contains{}, capture{};
        int failure{-1};
        bool save_pixels{}, compare_pixels{};
        int watch_trace{-1};
    };
    std::vector<Step> steps;
    std::map<std::string, std::vector<std::uint8_t>> files;
    std::array<CalcColor, 320U * 320U> pixels{};
    std::array<CalcColor, 320U * 320U> saved_pixels{};
    std::string frame, opened;
    std::size_t position{}, read_offset{};
    bool fail_save{};
    bool painting{};
    bool cooperative_poll{};
    unsigned interrupt_after{};
    unsigned clear_count{};
    unsigned random_calls{};
    bool watch_trace{};
    unsigned trace_static_writes{};
    std::filesystem::path capture_root{};
    void key(CalcKey value, std::uint32_t modifiers = 0U) {
        steps.push_back({{sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
                          static_cast<std::uint32_t>(value), modifiers, 0, 0}});
    }
    void text(std::string_view text) {
        for (unsigned char c : text)
            steps.push_back({{sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT, 0, 0, c, 0}});
    }
    void check(std::string contains, std::string capture = {}) {
        Step step;
        step.contains = std::move(contains);
        step.capture = std::move(capture);
        steps.push_back(std::move(step));
    }
    void failing(bool value) {
        Step step;
        step.failure = value ? 1 : 0;
        steps.push_back(step);
    }
    void pixel_checkpoint(bool compare) {
        Step step;
        step.save_pixels = !compare;
        step.compare_pixels = compare;
        steps.push_back(step);
    }
    void trace_damage_checkpoint(bool begin) {
        Step step;
        step.watch_trace = begin ? 1 : 0;
        steps.push_back(step);
    }
    void erase(unsigned n = 96) {
        for (unsigned i = 0; i < n; ++i) key(CALC_KEY_BACKSPACE);
    }
    void expression(std::string_view text) {
        this->text(text);
        key(CALC_KEY_CONFIRM);
    }
    void fill(int x, int y, unsigned width, unsigned height, CalcColor color) {
        if (watch_trace) {
            // Stable X/Y labels and all four edges of the X input must not be
            // touched by stepping the trace. Count writes, even same-color ones.
            constexpr calc::ui::Rect stable[]{{9,239,6,8}, {148,239,12,8},
                {30,231,110,1}, {30,254,110,1}, {30,231,1,24}, {139,231,1,24}};
            for (const auto& r : stable)
                if (x < r.x + static_cast<int>(r.width) &&
                    x + static_cast<int>(width) > r.x &&
                    y < r.y + static_cast<int>(r.height) &&
                    y + static_cast<int>(height) > r.y) ++trace_static_writes;
        }
        for (int row = std::max(0, y); row < std::min(320, y + static_cast<int>(height)); ++row)
            for (int column = std::max(0, x); column < std::min(320, x + static_cast<int>(width));
                 ++column)
                pixels[static_cast<std::size_t>(row) * 320U + static_cast<std::size_t>(column)] =
                    color;
    }
    void capture(std::string_view name) {
        if (capture_root.empty()) return;
        std::filesystem::create_directories(capture_root);
        std::ofstream output(capture_root / (std::string(name) + ".ppm"), std::ios::binary);
        output << "P6\n320 320\n255\n";
        for (auto color : pixels) {
            const char bytes[]{static_cast<char>(color >> 16U), static_cast<char>(color >> 8U),
                               static_cast<char>(color)};
            output.write(bytes, 3);
        }
    }
    // Partial repaint may issue individual glyphs rather than the complete
    // string. Check the final pixels instead of requiring a draw-call grouping.
    bool visible_text(std::string_view value) const {
        std::vector<std::array<std::uint8_t,7>> glyphs;
        for (std::size_t at = 0; at < value.size();) {
            const auto decoded = calc::font5x7::decode_utf8(value.data()+at,value.size()-at);
            at += decoded.bytes; glyphs.push_back(calc::font5x7::glyph(decoded.codepoint));
        }
        for (unsigned scale : {1U,2U}) {
            const auto width = glyphs.size()*6U*scale;
            if (width > 320U) continue;
            for (unsigned y = 0; y+7U*scale <= 320U; ++y)
                for (unsigned x = 0; x+width <= 320U; ++x) {
                    bool valid = true, have_ink = false;
                    CalcColor ink{};
                    for (std::size_t g = 0; valid && g < glyphs.size(); ++g)
                        for (unsigned r = 0; valid && r < 7U; ++r)
                            for (unsigned c = 0; valid && c < 5U; ++c)
                                if ((glyphs[g][r] & (1U << (4U-c))) != 0U) {
                                    const auto color = pixels[(y+r*scale)*320U+x+(g*6U+c)*scale];
                                    if (!have_ink) { ink = color; have_ink = true; }
                                    else valid = color == ink;
                                }
                    if (!valid || !have_ink) continue;
                    for (std::size_t g = 0; valid && g < glyphs.size(); ++g)
                        for (unsigned r = 0; valid && r < 7U; ++r)
                            for (unsigned c = 0; valid && c < 6U; ++c)
                                if (c == 5U || (glyphs[g][r] & (1U << (4U-c))) == 0U)
                                    valid = pixels[(y+r*scale)*320U+x+(g*6U+c)*scale] != ink;
                    if (valid) return true;
                }
        }
        return false;
    }
    void run() {
        position = 0;
        CalcCoreApi core{sizeof(CalcCoreApi), this, nullptr, nullptr,
                         [](void* c, std::uint32_t ms) {
                             static_cast<Workflow*>(c)->cooperative_poll = ms == 0U;
                         }};
        CalcInputApi input{sizeof(CalcInputApi), this,
                           [](void* context, CalcInputEvent* event) -> CalcResult {
                               auto& self = *static_cast<Workflow*>(context);
                               if (self.cooperative_poll) {
                                   self.cooperative_poll = false;
                                   if (self.interrupt_after != 0U && --self.interrupt_after == 0U)
                                       return CALC_ERROR_EXIT_REQUESTED;
                                   return CALC_ERROR_WOULD_BLOCK;
                               }
                               if (self.painting) return CALC_ERROR_WOULD_BLOCK;
                               while (self.position < self.steps.size()) {
                                   const auto& step = self.steps[self.position++];
                                   if (step.failure != -1) self.fail_save = step.failure != 0;
                                   if (!step.contains.empty() &&
                                       self.frame.find(step.contains) == std::string::npos && !self.visible_text(step.contains)) {
                                       std::cerr << "Step " << self.position
                                                 << " expected: " << step.contains << "\nFrame:\n"
                                                 << self.frame;
                                       require(false, "workflow checkpoint");
                                   }
                                   if (!step.capture.empty()) self.capture(step.capture);
                                   if (step.save_pixels) self.saved_pixels = self.pixels;
                                   if (step.compare_pixels)
                                       require(self.saved_pixels == self.pixels,
                                               "round trip restores the exact underlying pixels");
                                   if (step.watch_trace != -1) {
                                       if (step.watch_trace == 0)
                                           require(self.trace_static_writes == 0U,
                                               "trace steps preserve coordinate labels and input frame");
                                       self.watch_trace = step.watch_trace == 1;
                                       self.trace_static_writes = 0U;
                                   }
                                   if (step.event.type != CALC_INPUT_EVENT_NONE) {
                                       *event = step.event;
                                       return CALC_OK;
                                   }
                               }
                               return CALC_ERROR_EXIT_REQUESTED;
                           }};
        CalcDisplayApi display{
            sizeof(CalcDisplayApi),
            this,
            320,
            320,
            [](void* c, CalcColor color) -> CalcResult {
                auto& self = *static_cast<Workflow*>(c);
                self.painting = true;
                ++self.clear_count;
                self.frame.clear();
                self.fill(0, 0, 320, 320, color);
                return CALC_OK;
            },
            [](void* c, int x, int y, unsigned w, unsigned h, CalcColor color) -> CalcResult {
                static_cast<Workflow*>(c)->fill(x, y, w, h, color);
                return CALC_OK;
            },
            [](void* c, int x, int y, const char* data, std::size_t size, CalcColor color,
               unsigned scale) -> CalcResult {
                auto& self = *static_cast<Workflow*>(c);
                self.frame.append(data, size);
                self.frame += '\n';
                for (std::size_t i = 0; i < size;) {
                    const auto decoded = calc::font5x7::decode_utf8(data + i, size - i);
                    i += decoded.bytes;
                    const auto glyph = calc::font5x7::glyph(decoded.codepoint);
                    for (unsigned row = 0; row < glyph.size(); ++row)
                        for (unsigned column = 0; column < 5; ++column)
                            if ((glyph[row] & (1U << (4U - column))) != 0U)
                                self.fill(x + static_cast<int>(column * scale),
                                          y + static_cast<int>(row * scale), scale, scale, color);
                    x += static_cast<int>(6U * scale);
                }
                return CALC_OK;
            },
            [](void* c) -> CalcResult {
                static_cast<Workflow*>(c)->painting = false;
                return CALC_OK;
            },
            [](void* c, int x, int y, unsigned w, unsigned h, const CalcColor* palette,
               std::size_t count, const std::uint8_t* data, std::size_t size,
               int transparent) -> CalcResult {
                auto& self = *static_cast<Workflow*>(c);
                require(size >= (w * h + 1U) / 2U, "raster data size");
                for (unsigned row = 0; row < h; ++row)
                    for (unsigned column = 0; column < w; ++column) {
                        const unsigned p = row * w + column;
                        const unsigned index = (p & 1U) ? data[p / 2U] & 15U : data[p / 2U] >> 4U;
                        require(index < count, "raster palette bounds");
                        if (static_cast<int>(index) != transparent)
                            self.fill(x + static_cast<int>(column), y + static_cast<int>(row), 1, 1,
                                      palette[index]);
                    }
                return CALC_OK;
            }};
        CalcFilesApi local{};
        local.struct_size = sizeof(local);
        local.context = this;
        local.stat = [](void* c, const char* path, std::size_t size,
                        CalcFileInfo* info) -> CalcResult {
            auto& self = *static_cast<Workflow*>(c);
            const auto found = self.files.find(std::string(path, size));
            if (found == self.files.end()) return CALC_ERROR_NOT_FOUND;
            info->size = found->second.size();
            return CALC_OK;
        };
        local.open = [](void* c, const char* path, std::size_t size, std::uint32_t,
                        CalcFileHandle* handle) -> CalcResult {
            auto& self = *static_cast<Workflow*>(c);
            self.opened.assign(path, size);
            self.read_offset = 0;
            if (self.files.find(self.opened) == self.files.end()) return CALC_ERROR_NOT_FOUND;
            *handle = 1;
            return CALC_OK;
        };
        local.close = [](void*, CalcFileHandle) -> CalcResult { return CALC_OK; };
        local.read = [](void* c, CalcFileHandle, void* target, std::size_t size,
                        std::size_t* received) -> CalcResult {
            auto& self = *static_cast<Workflow*>(c);
            const auto& bytes = self.files.at(self.opened);
            *received = std::min(size, bytes.size() - self.read_offset);
            std::copy_n(bytes.data() + self.read_offset, *received,
                        static_cast<std::uint8_t*>(target));
            self.read_offset += *received;
            return CALC_OK;
        };
        local.replace = [](void* c, const char* path, std::size_t size, const void* bytes,
                           std::size_t count) -> CalcResult {
            auto& self = *static_cast<Workflow*>(c);
            if (self.fail_save) return CALC_ERROR_IO;
            const auto* source = static_cast<const std::uint8_t*>(bytes);
            self.files[std::string(path, size)] = {source, source + count};
            return CALC_OK;
        };
        CalcSharedFilesApi shared{};
        shared.struct_size = sizeof(shared);
        shared.context = this;
        shared.read = [](void* c, const std::uint8_t*, const char* path, std::size_t size,
                         void* target, std::size_t capacity, std::size_t* received) -> CalcResult {
            auto& self = *static_cast<Workflow*>(c);
            const auto found = self.files.find(std::string(path, size));
            if (found == self.files.end()) return CALC_ERROR_NOT_FOUND;
            if (found->second.size() > capacity) return CALC_ERROR_NO_SPACE;
            *received = found->second.size();
            std::copy(found->second.begin(), found->second.end(),
                      static_cast<std::uint8_t*>(target));
            return CALC_OK;
        };
        shared.replace = [](void* c, const std::uint8_t*, const char* path, std::size_t size,
                            const void* bytes, std::size_t count) -> CalcResult {
            auto& self = *static_cast<Workflow*>(c);
            if (self.fail_save) return CALC_ERROR_IO;
            const auto* source = static_cast<const std::uint8_t*>(bytes);
            self.files[std::string(path, size)] = {source, source + count};
            return CALC_OK;
        };
        const CalcSecureRandomApi random{sizeof(CalcSecureRandomApi),this,
            [](void* context, void* destination, std::size_t size) -> CalcResult {
                ++static_cast<Workflow*>(context)->random_calls;
                std::fill_n(static_cast<std::uint8_t*>(destination),size,std::uint8_t{0});
                return CALC_OK;
            }};
        CalcApi api{};
        api.struct_size = sizeof(api);
        api.abi_version = CALC_ABI_VERSION;
        api.core = &core;
        api.input = &input;
        api.display = &display;
        api.files = &local;
        api.shared_files = &shared;
        api.secure_random = &random;
        api.capabilities = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_INPUT |
                           CALC_CAPABILITY_FILES | CALC_CAPABILITY_SHARED_FILES | CALC_CAPABILITY_SECURE_RANDOM;
        CalcLaunchInfo launch{};
        launch.struct_size = sizeof(launch);
        require(calc_main(&api, &launch) == CALC_OK, "calculator exits cleanly");
    }
};
}  // namespace
int main(int argc, char** argv) {
    static Workflow flow;
    if (argc > 1) flow.capture_root = argv[1];
    flow.expression("lengths=[1,2,3,4,5]");
    flow.expression("loads=[3.1,4.8,7.2,8.9,11.1]");
    flow.expression("CROSS({1,0,0},{0,1,0})");
    flow.expression("UNIT({3,4})");
    flow.check("0.6,0.8", "home");
    flow.key(CALC_KEY_CONFIRM);
    flow.check("Answer Details", "answer");
    flow.key(CALC_KEY_BACK);
    flow.expression("radius=5");
    flow.failing(true);
    flow.expression("radius=9");
    flow.check("previous values retained");
    flow.failing(false);
    flow.key(CALC_KEY_FUNCTION_9);
    flow.expression("radius");
    flow.check("5");
    flow.key(CALC_KEY_FUNCTION_5);
    flow.check("Y= Functions");
    flow.erase(5);
    flow.text("X^2-4");
    flow.key(CALC_KEY_CONFIRM);
    flow.text("2X+1");
    flow.check("2X+1", "functions");
    flow.key(CALC_KEY_MENU);
    flow.check("Graph", "graph");
    flow.key(CALC_KEY_FUNCTION_5);
    flow.check("Trace", "trace");
    flow.key(CALC_KEY_RIGHT);
    flow.key(CALC_KEY_UP);
    flow.key(CALC_KEY_DOWN);
    flow.key(CALC_KEY_FUNCTION_6);
    flow.check("Table", "table");
    flow.key(CALC_KEY_RIGHT);
    flow.key(CALC_KEY_DOWN);
    flow.key(CALC_KEY_FUNCTION_2);
    flow.check("Window & Table", "window");
    flow.erase(96);
    flow.text("10");
    flow.key(CALC_KEY_MENU);
    flow.check("Min < max");
    flow.key(CALC_KEY_FUNCTION_2);
    flow.key(CALC_KEY_MENU);
    flow.key(CALC_KEY_FUNCTION_7);
    flow.check("Graph Calculations");
    flow.key(CALC_KEY_TAB);
    flow.key(CALC_KEY_RIGHT);
    flow.key(CALC_KEY_TAB);
    flow.erase();
    flow.text("0");
    flow.key(CALC_KEY_CONFIRM);
    flow.erase();
    flow.text("4");
    flow.key(CALC_KEY_MENU);
    flow.check("X =", "analysis");
    flow.check("2");
    flow.key(CALC_KEY_FUNCTION_2);
    flow.key(CALC_KEY_FUNCTION_6);
    flow.key(CALC_KEY_FUNCTION_7);
    flow.key(CALC_KEY_FUNCTION_8);
    flow.check("List Columns");
    flow.erase();
    flow.text("lengths");
    flow.key(CALC_KEY_CONFIRM);
    flow.erase();
    flow.text("loads");
    flow.key(CALC_KEY_MENU);
    flow.key(CALC_KEY_FUNCTION_7);
    flow.check("lengths", "lists");
    flow.failing(true);
    flow.text("99");
    flow.key(CALC_KEY_CONFIRM);
    flow.check("SD save failed; cell unchanged");
    flow.failing(false);
    flow.key(CALC_KEY_BACK);  // cancel rejected draft, stay in grid
    flow.key(CALC_KEY_BACK);
    flow.key(CALC_KEY_FUNCTION_3);
    flow.key(CALC_KEY_CONFIRM);
    flow.check("Statistics");
    flow.key(CALC_KEY_FUNCTION_2);
    flow.check("r²", "regression");
    flow.key(CALC_KEY_FUNCTION_4);
    flow.check("Graph", "scatter");
    flow.key(CALC_KEY_BACK);
    flow.key(CALC_KEY_BACK);
    flow.key(CALC_KEY_MENU);
    flow.key(CALC_KEY_DOWN);
    flow.key(CALC_KEY_DOWN);
    flow.key(CALC_KEY_DOWN);
    flow.key(CALC_KEY_CONFIRM);
    flow.check("Matrix Editor");
    flow.key(CALC_KEY_FUNCTION_3);
    flow.check("Matrix Editor");
    flow.text("7");
    flow.key(CALC_KEY_CONFIRM);
    flow.check("Matrix cell saved", "matrix");
    flow.key(CALC_KEY_BACK);
    flow.key(CALC_KEY_FUNCTION_6);
    flow.check("Mode & Display", "mode");
    flow.key(CALC_KEY_FUNCTION_2);
    flow.check("Number Display", "display");
    flow.key(CALC_KEY_RIGHT);
    flow.key(CALC_KEY_TAB);
    flow.key(CALC_KEY_FUNCTION_9);
    flow.text("6");
    flow.key(CALC_KEY_MENU);
    flow.expression("1/3");
    flow.check("3.33333E-1");
    flow.run();
    engine::State restored;
    const auto& bytes = flow.files.at("variables.cvar");
    require(engine::deserialize(bytes, restored) == Error::none, "UI saves valid CVAR");
    require(engine::find_variable(restored, "radius")->items[0] == 5,
            "failed overwrite retains prior variable");
    require(engine::find_variable(restored, "lengths")->items[0] == 1,
            "failed DataGrid save leaves value unchanged");
    const auto* matrix = engine::find_variable(restored, "M");
    require(matrix && matrix->rows == 3 && matrix->items[0] == 7, "matrix DataGrid committed cell");
    // Reload from persisted state through a fresh launch, and verify settings survive.
    flow.steps.clear();
    flow.expression("radius");
    flow.check("5");
    flow.key(CALC_KEY_FUNCTION_5);
    flow.check("2X+1");
    flow.run();
    static Workflow interrupted;
    interrupted.interrupt_after = 3;
    interrupted.key(CALC_KEY_FUNCTION_5);
    interrupted.key(CALC_KEY_MENU);
    interrupted.run();
    require(interrupted.interrupt_after == 0U, "resident exit interrupts plot sampling");
    static Workflow corrupt;
    const std::vector<std::uint8_t> original{1, 2, 3, 4, 5};
    corrupt.files["variables.cvar"] = original;
    corrupt.check("Store incompatible");
    corrupt.key(CALC_KEY_FUNCTION_9);
    corrupt.check("back up old store");
    corrupt.key(CALC_KEY_FUNCTION_9);
    corrupt.check("new store ready");
    corrupt.expression("recovered=42");
    corrupt.run();
    require(corrupt.files.at("variables-recovery.cvar") == original,
            "recovery preserves original bytes");
    static Workflow incremental;
    incremental.expression("2+3*4");
    incremental.check("14");
    incremental.expression("1/8");
    incremental.check("0.125");
    incremental.text("123");
    incremental.key(CALC_KEY_LEFT);
    incremental.key(CALC_KEY_RIGHT);
    incremental.erase();
    incremental.run();
    require(incremental.clear_count == 1U,
            "typing, arithmetic, caret movement and empty Backspace never clear the page");
    static Workflow menu_updates;
    menu_updates.key(CALC_KEY_MENU);
    for (unsigned i = 0; i < 12; ++i) menu_updates.key(CALC_KEY_DOWN);
    menu_updates.key(CALC_KEY_RIGHT);
    menu_updates.key(CALC_KEY_UP);
    menu_updates.run();
    require(menu_updates.clear_count == 2U,
            "menu selection, scrolling and category changes preserve the page");
    static Workflow grid_updates;
    grid_updates.key(CALC_KEY_FUNCTION_7);
    grid_updates.text("42");
    grid_updates.key(CALC_KEY_CONFIRM);
    grid_updates.key(CALC_KEY_UP);
    grid_updates.text("99");
    grid_updates.key(CALC_KEY_BACK);
    grid_updates.key(CALC_KEY_FUNCTION_9);
    grid_updates.run();
    require(grid_updates.clear_count == 2U,
            "list cell edit, commit, cancellation and deletion preserve the page");
    static Workflow shortcuts;
    shortcuts.key(CALC_KEY_MENU);
    for (unsigned i = 0; i < 14; ++i) shortcuts.key(CALC_KEY_DOWN);
    shortcuts.text("0"); // Absolute tenth entry, even after scrolling.
    shortcuts.text("1)");
    shortcuts.key(CALC_KEY_CONFIRM);
    shortcuts.key(CALC_KEY_MENU);
    shortcuts.text("a"); // Offscreen EXP, lowercase accepted.
    shortcuts.text("0)");
    shortcuts.key(CALC_KEY_CONFIRM);
    shortcuts.key(CALC_KEY_MENU);
    for (unsigned i = 0; i < 15; ++i) shortcuts.key(CALC_KEY_DOWN);
    shortcuts.text("5"); // SQRT remains 5, never remapped to a visible row.
    shortcuts.text("4)");
    shortcuts.key(CALC_KEY_CONFIRM);
    shortcuts.key(CALC_KEY_MENU);
    shortcuts.text("Z"); // Unassigned shortcut must do nothing.
    shortcuts.key(CALC_KEY_BACK);
    shortcuts.run();
    engine::State shortcut_state;
    require(engine::deserialize(shortcuts.files.at("variables.cvar"), shortcut_state) == Error::none,
            "shortcut workflow saves valid results");
    require(shortcut_state.ans_set && shortcut_state.ans.items[0] == 2.0,
            "scrolled menu shortcuts select absolute functions");
    require(shortcuts.frame.find("LN(1)") != std::string::npos &&
            shortcuts.frame.find("EXP(0)") != std::string::npos &&
            shortcuts.frame.find("SQRT(4)") != std::string::npos,
            "zero, letter and scrolled digit shortcuts insert their fixed commands");
    require(menu_shortcut_index('A') == 10U && menu_shortcut_index('a') == 10U &&
            menu_shortcut_index('0') == 9U && menu_shortcut_index(0x10031U) == std::string_view::npos,
            "shortcut decoding is case-insensitive and rejects non-ASCII lookalikes");
    static Workflow completion;
    completion.expression("MEAN({6,2,5");
    completion.check("4.33333333333");
    completion.expression("(2+");
    completion.check("Correct the expression");
    completion.text("3"); // The failed draft remains editable, still missing ')'.
    completion.key(CALC_KEY_CONFIRM);
    completion.check("Answer saved");
    completion.run();
    engine::State completed_state;
    require(engine::deserialize(completion.files.at("variables.cvar"), completed_state) == Error::none &&
                completed_state.ans_set && completed_state.ans.items[0] == 5.0,
            "Enter completes nested brackets and incomplete operands stay correctable");
    require(completion.clear_count == 1U, "bracket completion preserves incremental painting");
    static Workflow line_jumps;
    line_jumps.text("23");
    line_jumps.key(CALC_KEY_HOME);
    line_jumps.text("1+");
    line_jumps.key(CALC_KEY_END);
    line_jumps.text("+4");
    line_jumps.key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_CONTROL);
    line_jumps.key(CALC_KEY_DELETE);
    line_jumps.text("5");
    line_jumps.key(CALC_KEY_RIGHT, CALC_INPUT_MODIFIER_CONTROL);
    line_jumps.text("+8");
    line_jumps.key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_SHIFT);
    line_jumps.text("6");
    line_jumps.key(CALC_KEY_CONFIRM);
    line_jumps.run();
    engine::State jump_state;
    require(engine::deserialize(line_jumps.files.at("variables.cvar"), jump_state) == Error::none &&
                jump_state.ans_set && jump_state.ans.items[0] == 38.0,
                "Home/End, Ctrl jumps, Shift selection replacement and forward Delete");
    require(line_jumps.clear_count == 1U, "line jumps preserve incremental drawing");
    static Workflow mode_updates;
    mode_updates.key(CALC_KEY_FUNCTION_6);
    mode_updates.text(" ");
    mode_updates.text(" ");
    mode_updates.key(CALC_KEY_TAB);
    mode_updates.key(CALC_KEY_TAB, CALC_INPUT_MODIFIER_ALT);
    mode_updates.run();
    require(mode_updates.clear_count == 2U,
            "mode checkbox changes and bidirectional focus do not clear the page");
    static Workflow popup_updates;
    popup_updates.key(CALC_KEY_FUNCTION_6);
    popup_updates.key(CALC_KEY_FUNCTION_2);
    popup_updates.pixel_checkpoint(false);
    popup_updates.key(CALC_KEY_CONFIRM);
    popup_updates.key(CALC_KEY_DOWN);
    popup_updates.key(CALC_KEY_BACK);
    popup_updates.pixel_checkpoint(true);
    popup_updates.run();
    require(popup_updates.clear_count == 3U, "display dropdown restoration preserves its page");
    static Workflow graph_updates;
    graph_updates.key(CALC_KEY_FUNCTION_5);
    graph_updates.erase();
    graph_updates.text("X^2");
    graph_updates.key(CALC_KEY_TAB);
    graph_updates.key(CALC_KEY_TAB, CALC_INPUT_MODIFIER_ALT);
    graph_updates.key(CALC_KEY_MENU); // Graph button (F1)
    graph_updates.key(CALC_KEY_RIGHT);
    graph_updates.key(CALC_KEY_LEFT);
    graph_updates.key(CALC_KEY_FUNCTION_5); // Trace
    graph_updates.pixel_checkpoint(false);
    graph_updates.trace_damage_checkpoint(true);
    for (unsigned i = 0; i < 7; ++i) graph_updates.key(CALC_KEY_RIGHT);
    for (unsigned i = 0; i < 7; ++i) graph_updates.key(CALC_KEY_LEFT);
    graph_updates.trace_damage_checkpoint(false);
    graph_updates.pixel_checkpoint(true); // Long decimal back to zero leaves no tail.
    graph_updates.erase();
    graph_updates.text("1E-20");
    graph_updates.key(CALC_KEY_CONFIRM);
    graph_updates.pixel_checkpoint(false);
    for (unsigned i = 0; i < 7; ++i) graph_updates.key(CALC_KEY_LEFT);
    for (unsigned i = 0; i < 7; ++i) graph_updates.key(CALC_KEY_RIGHT);
    graph_updates.pixel_checkpoint(true); // A legitimate tiny coordinate is not snapped to zero.
    graph_updates.key(CALC_KEY_RIGHT);
    graph_updates.key(CALC_KEY_RIGHT);
    graph_updates.key(CALC_KEY_TAB);
    graph_updates.key(CALC_KEY_FUNCTION_6); // Table
    graph_updates.key(CALC_KEY_DOWN);
    graph_updates.key(CALC_KEY_DOWN);
    graph_updates.run();
    require(graph_updates.clear_count == 5U,
            "function edits, graph pan, trace and table selection repaint only affected content");
    static Workflow random_functions;
    random_functions.key(CALC_KEY_MENU);
    random_functions.text("k"); // Appended Math shortcuts preserve all existing positions.
    random_functions.check("RAND()");
    random_functions.key(CALC_KEY_CONFIRM);
    random_functions.key(CALC_KEY_MENU);
    random_functions.text("l");
    random_functions.check("RANDINT(");
    random_functions.text("1,8)");
    random_functions.key(CALC_KEY_CONFIRM);
    random_functions.run();
    engine::State random_state;
    require(engine::deserialize(random_functions.files.at("variables.cvar"),random_state)==Error::none &&
            random_state.ans.items[0]==1 && random_functions.random_calls==2,
            "random menus call resident entropy and save evaluated values");
    require(random_state.random_bits==nullptr,"runtime random callback is not serialized");
    std::cout << "calculator UI workflows passed\n";
}
