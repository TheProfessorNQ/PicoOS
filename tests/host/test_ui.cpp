#include <calc/data_grid.hpp>
#include <calc/ui.hpp>

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct DisplayState {
    unsigned rectangles{};
    unsigned texts{};
    std::string last_text;
    std::vector<std::string> lines;
    std::vector<std::int32_t> text_x;
};

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

CalcResult clear(void*, CalcColor) { return CALC_OK; }

CalcResult rectangle(void* context, std::int32_t, std::int32_t, std::uint32_t,
                     std::uint32_t, CalcColor) {
    ++static_cast<DisplayState*>(context)->rectangles;
    return CALC_OK;
}

CalcResult text(void* context, std::int32_t x, std::int32_t, const char* value,
                std::size_t length, CalcColor, std::uint32_t) {
    if (value == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& state = *static_cast<DisplayState*>(context);
    ++state.texts;
    state.last_text.assign(value, length);
    state.lines.push_back(state.last_text);
    state.text_x.push_back(x);
    return CALC_OK;
}

CalcResult present(void*) { return CALC_OK; }

CalcResult indexed4(void*, std::int32_t, std::int32_t, std::uint32_t, std::uint32_t,
                    const CalcColor*, std::size_t, const std::uint8_t*, std::size_t,
                    std::int32_t) {
    return CALC_OK;
}

CalcInputEvent key(const CalcKey value, const std::uint32_t modifiers = 0U) {
    return {sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
            static_cast<std::uint32_t>(value), modifiers, 0U, 0U};
}

CalcInputEvent character(const char value) {
    return {sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT, CALC_KEY_NONE, 0U,
            static_cast<std::uint32_t>(value), 0U};
}

void verify_data_grid(const calc::sdk::Canvas& canvas, DisplayState& display) {
    using calc::ui::Action;
    using calc::ui::DataGridCell;
    struct Table {
        std::string cells[4][3]{
            {"A", "99", "north"}, {"B", "", "east"},
            {"C", "", "south"}, {"D", "", "west"},
        };
        unsigned writes{};
    } table;
    calc::ui::DataGridColumn columns[]{
        {"ID", 44U}, {"Value", 52U, true, true}, {"Notes", 80U, true},
    };
    calc::ui::DataGrid<8U> grid(12U, {0, 0, 100U, 44U});
    grid.set_data(4U, columns, {&table,
        [](void* context, std::size_t row, std::size_t column) -> std::string_view {
            return static_cast<Table*>(context)->cells[row][column];
        },
        [](void* context, std::size_t row, std::size_t column, std::string_view value) {
            if (value == "!") return false;
            auto& model = *static_cast<Table*>(context);
            model.cells[row][column].assign(value);
            ++model.writes;
            return true;
        },
    });
    grid.set_row_height(14U);
    calc::ui::Button done(13U, {0, 50, 36U, 16U}, "Done");
    calc::ui::Form<2U> form;
    require(form.add(grid) && form.add(done), "the grid and button share one form");
    require(form.handle(character('q')).action == Action::ignored &&
                form.handle(key(CALC_KEY_BACKSPACE)).action == Action::ignored &&
                grid.selected_cell() == DataGridCell{0U, 0U}, "read-only cells reject editing");
    require(form.handle(key(CALC_KEY_RIGHT)).action == Action::handled, "arrow selects an editable cell");
    require(form.handle(character('1')).action == Action::handled && grid.editing() &&
                table.cells[0][1] == "99", "typing immediately replaces the draft only");
    require(form.handle(key(CALC_KEY_CONFIRM)).action == Action::changed &&
                table.cells[0][1] == "1" && grid.selected_cell() == DataGridCell{1U, 1U},
            "Enter publishes to the model, then advances down a row");
    require(form.handle(key(CALC_KEY_BACKSPACE)).action == Action::ignored && !grid.editing(),
            "Backspace on an empty cell never navigates");
    static_cast<void>(form.handle(character('!')));
    require(form.handle(key(CALC_KEY_TAB)).action == Action::handled &&
                form.focused_id() == grid.id() && grid.commit_rejected() && table.cells[1][1].empty(),
            "failed validation preserves the draft and keeps focus in the grid");
    require(form.handle(key(CALC_KEY_BACKSPACE)).action == Action::handled &&
                grid.draw(canvas) == CALC_OK,
            "deleting the last draft character keeps the empty editor drawable");
    static_cast<void>(form.handle(character('2')));
    const auto tab = form.handle(key(CALC_KEY_TAB));
    require(tab.action == Action::changed && tab.control_id == grid.id() &&
                form.focused_id() == done.id() && table.cells[1][1] == "2",
            "Tab emits a committed edit from the grid and advances form focus");
    require(form.focus(grid.id()), "form returns focus to the grid");
    static_cast<void>(form.handle(key(CALC_KEY_FUNCTION_2)));
    CalcInputEvent plus_minus = character(' ');
    plus_minus.codepoint = 0x00b1U;
    static_cast<void>(form.handle(plus_minus));
    static_cast<void>(form.handle(key(CALC_KEY_BACKSPACE)));
    require(form.handle(key(CALC_KEY_CONFIRM)).action == Action::handled && table.writes == 2U,
            "editing and removing a full glyph leaves the committed model unchanged");
    static_cast<void>(form.handle(character('3')));
    require(form.handle(key(CALC_KEY_BACK)).action == Action::handled && !grid.editing() &&
                table.cells[2][1].empty() && form.handle(key(CALC_KEY_BACK)).action == Action::cancelled,
            "Escape discards the draft, then a second Escape can leave the form");

    require(grid.select_cell({2U, 1U}), "select an empty cell for endpoint editing");
    const auto writes_before_jumps = table.writes;
    const auto draft_only = [&](const CalcInputEvent& event) {
        static_cast<void>(form.handle(event));
        require(grid.editing() && form.focused_id() == grid.id() &&
                    grid.selected_cell() == DataGridCell{2U, 1U} &&
                    table.cells[2][1].empty() && table.writes == writes_before_jumps,
                "endpoint movement and Delete neither commit nor leave the cell editor");
    };
    for (const char ch : std::string_view("123")) draft_only(character(ch));
    draft_only(key(CALC_KEY_HOME));
    draft_only(key(CALC_KEY_DELETE));
    draft_only(character('4'));
    draft_only(key(CALC_KEY_END));
    draft_only(character('5'));
    draft_only(key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_CONTROL));
    draft_only(key(CALC_KEY_RIGHT, CALC_INPUT_MODIFIER_CONTROL));
    draft_only(key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_SHIFT));
    draft_only(key(CALC_KEY_BACK)); // Dismiss the selection while keeping the draft open.
    draft_only(key(CALC_KEY_RIGHT, CALC_INPUT_MODIFIER_SHIFT));
    draft_only(character('6'));
    require(form.handle(key(CALC_KEY_CONFIRM)).action == Action::changed &&
                !grid.editing() && table.cells[2][1] == "4236" &&
                table.writes == writes_before_jumps + 1U &&
                grid.selected_cell() == DataGridCell{3U, 1U},
            "only Enter commits the endpoint-edited value exactly once");
    static_cast<void>(form.handle(character('7')));
    require(form.handle(key(CALC_KEY_TAB, CALC_INPUT_MODIFIER_ALT)).action == Action::changed &&
                form.focused_id() == done.id() && table.cells[3][1] == "7",
            "Alt+Tab commits a valid grid edit then moves backward through the form");
    require(form.focus(grid.id()), "focus grid for reverse validation test");
    static_cast<void>(form.handle(character('!')));
    require(form.handle(key(CALC_KEY_TAB, CALC_INPUT_MODIFIER_ALT)).action == Action::handled &&
                form.focused_id() == grid.id() && grid.commit_rejected() && table.cells[3][1] == "7",
            "Alt+Tab cannot bypass rejected grid edits");
    static_cast<void>(form.handle(key(CALC_KEY_BACK)));

    require(grid.set_column_width(0U, 30U) && !grid.set_column_width(0U, 0U) &&
                grid.select_cell({0U, 0U}), "apps can resize individual columns and select a cell");
    display.lines.clear();
    display.text_x.clear();
    require(grid.draw(canvas) == CALC_OK && display.lines.size() > 4U && display.lines[4] == "1" &&
                display.text_x[4] == 73, "column width changes apply to drawing and right alignment");

    require(grid.select_cell({3U, 2U}), "select a cell beyond both visible edges");
    display.lines.clear();
    require(grid.draw(canvas) == CALC_OK &&
                display.lines == std::vector<std::string>{"west", "south", "Notes"},
            "the viewport scrolls both ways and keeps the header visible");
    grid.set_row_count(0U);
    require(form.focused_id() == done.id() && grid.draw(canvas) == CALC_OK,
            "an empty grid still draws its headings and gives up focus");
}

}  // namespace

int main() {
    static_assert(calc::font5x7::glyph_width == 5U);
    static_assert(calc::font5x7::glyph_height == 7U);
    static_assert(calc::font5x7::character_advance == 6U);
    static_assert(calc::font5x7::line_advance == 8U);
    static_assert(calc::font5x7::glyph('a') != calc::font5x7::glyph('A'));
    static_assert(calc::font5x7::glyph('#')[2] == 0x1fU);
    constexpr calc::ui::Rect area{10, 20, 100U, 30U};
    static_assert(area.contains(10, 20));
    static_assert(area.contains(109, 49));
    static_assert(!area.contains(110, 50));

    DisplayState display_state{};
    CalcDisplayApi display{sizeof(CalcDisplayApi), &display_state, 320U, 320U,
                           clear, rectangle, text, present, indexed4};
    const calc::sdk::Canvas canvas(&display);

    calc::ui::Label title(1U, {8, 8, 200U, 18U}, "CONTROL TEST");
    {
        calc::ui::Label message(90U,{8,280,240,18},{});
        calc::ui::Form<1U> messages;
        messages.add(message);
        require(messages.draw(canvas)==CALC_OK,"default empty label does not send a null text buffer");
        message.set_text("Validation error");
        require(messages.draw_updates(canvas)==CALC_OK,"error label draws through a clip");
        const auto before=display_state.texts;
        message.set_text({});
        require(messages.draw_updates(canvas)==CALC_OK && display_state.texts==before,
                "clearing an error label restores its footprint without a null text call");
        const auto paints=display_state.rectangles;
        require(messages.draw_updates(canvas)==CALC_OK && display_state.rectangles==paints,
                "unchanged empty label does not repaint");
    }
    display_state = {};
    calc::ui::TextBox<12U> editor(2U, {8, 34, 180U, 24U}, "NAME");
    calc::ui::CheckBox option(3U, {8, 66, 180U, 24U}, "ENABLED");
    calc::ui::Button apply(4U, {8, 98, 90U, 24U}, "APPLY");
    apply.set_position(12, 100);
    apply.set_size(96U, 26U);
    apply.set_foreground(CALC_COLOR_RGB(1, 2, 3));
    apply.set_background(CALC_COLOR_RGB(4, 5, 6));
    require(apply.x() == 12 && apply.y() == 100 && apply.width() == 96U &&
                apply.height() == 26U && apply.style().foreground == CALC_COLOR_RGB(1, 2, 3) &&
                apply.style().background == CALC_COLOR_RGB(4, 5, 6),
            "standard properties can be changed");

    calc::ui::Form<4U> form;
    require(form.add(title) && form.add(editor) && form.add(option) && form.add(apply),
            "controls added to bounded form");
    require(form.size() == 4U && form.focused_id() == 2U && editor.focused(),
            "first enabled focusable control receives focus");
    require(form.handle(key(CALC_KEY_TAB, CALC_INPUT_MODIFIER_ALT)).action == calc::ui::Action::handled &&
                apply.focused(), "Alt+Tab wraps backward from the first editable control");
    static_cast<void>(form.handle(key(CALC_KEY_TAB, CALC_INPUT_MODIFIER_ALT)));
    require(option.focused() && form.handle(character(' ')).action == calc::ui::Action::changed &&
                option.checked(), "Space toggles the focused checkbox");
    require(form.handle(character(' ')).action == calc::ui::Action::changed && !option.checked(),
            "a second Space restores the checkbox");
    option.set_enabled(false);
    require(form.focus(apply.id()), "focus button before skip-disabled test");
    static_cast<void>(form.handle(key(CALC_KEY_TAB, CALC_INPUT_MODIFIER_ALT)));
    require(editor.focused(), "reverse Tab skips disabled controls");
    option.set_enabled(true);
    require(form.draw(canvas) == CALC_OK && display_state.rectangles > 0U &&
                display_state.texts == 4U,
            "form draws every visible control");

    auto result = form.handle(character('A'));
    require(result.action == calc::ui::Action::changed && result.control_id == 2U &&
                editor.text() == "A",
            "focused text box accepts typing without an edit-mode confirmation");
    result = form.handle(key(CALC_KEY_CONFIRM));
    require(result.action == calc::ui::Action::activated && result.control_id == 2U &&
                option.focused() && !editor.focused(),
            "confirm commits a text box and advances focus");
    result = form.handle(key(CALC_KEY_UP));
    require(result.action == calc::ui::Action::handled && editor.focused(),
            "directional navigation can return to the text box");
    result = form.handle(key(CALC_KEY_BACKSPACE));
    require(result.action == calc::ui::Action::changed && editor.empty(),
            "text box consumes backspace while it has text");
    result = form.handle(key(CALC_KEY_BACKSPACE));
    require(result.action == calc::ui::Action::ignored,
            "empty text box keeps backspace editing-only");
    result = form.handle(key(CALC_KEY_BACK));
    require(result.action == calc::ui::Action::cancelled,
            "escape navigation cancels the form");

    result = form.handle(key(CALC_KEY_TAB));
    require(result.action == calc::ui::Action::handled && result.control_id == 3U &&
                option.focused() && !editor.focused(),
            "tab advances focus past labels");
    result = form.handle(key(CALC_KEY_CONFIRM));
    require(result.action == calc::ui::Action::changed && option.checked(),
            "checkbox toggles on confirm");
    result = form.handle(key(CALC_KEY_DOWN));
    require(result.action == calc::ui::Action::handled && result.control_id == 4U,
            "directional navigation advances focus");
    result = form.handle(key(CALC_KEY_CONFIRM));
    require(result.action == calc::ui::Action::activated && result.control_id == 4U,
            "button activation identifies its control");

    calc::ui::TextArea<64U> document(5U, {8, 140, 44U, 24U}, "EMPTY");
    document.set_focused(true);
    require(document.assign("ONE\nTWO") && document.cursor() == 7U,
            "text area accepts an initial multiline document");
    require(document.handle(key(CALC_KEY_UP)) == calc::ui::Action::handled &&
                document.cursor() == 3U,
            "text area moves vertically between lines");
    require(document.handle(character('!')) == calc::ui::Action::changed &&
                document.text() == "ONE!\nTWO",
            "text area inserts at the cursor");
    require(document.handle(key(CALC_KEY_CONFIRM)) == calc::ui::Action::changed &&
                document.text() == "ONE!\n\nTWO",
            "confirm inserts a newline in a text area");
    require(document.handle(key(CALC_KEY_BACKSPACE)) == calc::ui::Action::changed &&
                document.text() == "ONE!\nTWO",
            "backspace removes the character before the text-area cursor");
    require(document.draw(canvas) == CALC_OK,
            "text area draws wrapped multiline content and its cursor");

    apply.set_enabled(false);
    result = form.handle(key(CALC_KEY_DOWN));
    require(result.action == calc::ui::Action::handled && result.control_id == 2U,
            "focus skips disabled controls and wraps");
    title.set_visible(false);
    const unsigned prior_texts = display_state.texts;
    require(form.draw(canvas) == CALC_OK && display_state.texts == prior_texts + 4U,
            "hidden controls do not draw");

    editor.set_visible(false);
    require(form.focused_id() == option.id() && option.focused(),
            "hiding the focused control restores focus to the next available control");
    editor.set_visible(true);
    require(form.focused_id() == option.id() && !editor.focused(),
            "showing a field does not steal focus");

    const std::string_view choices[]{"mm", "in", "cm", "m"};
    calc::ui::ComboBox units(6U, {8, 8, 80U, 20U});
    units.set_items(choices);
    calc::ui::Form<1U> choices_form;
    require(choices_form.add(units), "combo added to form");
    auto choose_key = [&](CalcKey value) { return choices_form.handle(key(value)); };
    require(choose_key(CALC_KEY_CONFIRM).action == calc::ui::Action::handled &&
                choose_key(CALC_KEY_DOWN).action == calc::ui::Action::handled &&
                choose_key(CALC_KEY_BACKSPACE).action != calc::ui::Action::cancelled &&
                units.expanded() && units.selected_index() == 0U,
            "browsing a combo preserves the committed value and Backspace does not close it");
    require(choose_key(CALC_KEY_BACK).action == calc::ui::Action::handled &&
                !units.expanded() && units.selected_index() == 0U,
            "Escape dismisses an open combo without cancelling the form");
    static_cast<void>(choose_key(CALC_KEY_CONFIRM));
    static_cast<void>(choose_key(CALC_KEY_DOWN));
    require(choose_key(CALC_KEY_CONFIRM).action == calc::ui::Action::changed &&
                units.selected_index() == 1U,
            "Enter commits the highlighted combo option");

    calc::ui::TextArea<64U> wrapped(7U, {0, 0, 38U, 38U});
    require(wrapped.assign("one t") &&
                wrapped.handle(character('w')) == calc::ui::Action::changed &&
                wrapped.handle(character('o')) == calc::ui::Action::changed &&
                wrapped.text() == "one two", "word wrapping leaves saved bytes intact");
    display_state.lines.clear();
    require(wrapped.draw(canvas) == CALC_OK &&
                display_state.lines == std::vector<std::string>{"one ", "two"},
            "visual wrapping keeps a whole word together");
    calc::ui::TextArea<64U> trailing_space(8U, {0, 0, 38U, 18U});
    require(trailing_space.assign("12345") &&
                trailing_space.handle(character(' ')) == calc::ui::Action::changed &&
                trailing_space.text() == "12345 " && trailing_space.scroll_row() == 0U,
            "space at a full line stays a space without a premature scroll");
    require(trailing_space.handle(character('x')) == calc::ui::Action::changed &&
                trailing_space.text() == "12345 x" && trailing_space.scroll_row() == 1U,
            "a following word activates wrapping without changing the saved space");

    constexpr std::string_view position = "\xe2\x8c\x96";
    constexpr std::string_view tolerance = "\xc2\xb1";
    calc::ui::TextBox<8U> unicode(8U, {0, 0, 56U, 20U});
    require(unicode.assign("a\xe2\x8c\x96" "b") &&
                unicode.handle(key(CALC_KEY_LEFT)) == calc::ui::Action::handled &&
                unicode.handle(key(CALC_KEY_BACKSPACE)) == calc::ui::Action::changed &&
                unicode.text() == "ab", "single-line backspace removes a full symbol");
    require(!unicode.assign("\xe2\x8c") && unicode.text() == "ab",
            "invalid UTF-8 assignment preserves the old value");
    CalcInputEvent tolerance_event = character(' ');
    tolerance_event.codepoint = 0x00b1U;
    require(unicode.handle(tolerance_event) == calc::ui::Action::changed &&
                unicode.text() == "a\xc2\xb1" "b", "single-line editor inserts UTF-8 at the caret");
    require(wrapped.assign("\xe2\x8c\x96\n\xc2\xb1") &&
                wrapped.handle(key(CALC_KEY_UP)) == calc::ui::Action::handled &&
                wrapped.cursor() == position.size() &&
                wrapped.handle(key(CALC_KEY_BACKSPACE)) == calc::ui::Action::changed &&
                wrapped.text().substr(1U) == tolerance,
            "multiline movement and deletion use complete code points");

    require(unicode.assign("a\xe2\x8c\x96" "b"), "editing fixture");
    require(unicode.handle(key(CALC_KEY_HOME)) == calc::ui::Action::handled &&
                unicode.handle(key(CALC_KEY_RIGHT)) == calc::ui::Action::handled &&
                unicode.handle(key(CALC_KEY_DELETE)) == calc::ui::Action::changed &&
                unicode.text() == "ab", "Home and Delete remove one whole symbol at the caret");
    require(unicode.handle(key(CALC_KEY_RIGHT, CALC_INPUT_MODIFIER_CONTROL)) == calc::ui::Action::handled &&
                unicode.handle(character('c')) == calc::ui::Action::changed && unicode.text() == "abc",
                "Ctrl Right moves to the end without selecting");
    require(unicode.handle(key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_CONTROL)) == calc::ui::Action::handled &&
                unicode.handle(character('x')) == calc::ui::Action::changed && unicode.text() == "xabc",
                "Ctrl Left moves to the beginning");
    require(unicode.handle(key(CALC_KEY_END)) == calc::ui::Action::handled &&
                unicode.handle(key(CALC_KEY_DELETE)) == calc::ui::Action::ignored,
                "End then Delete at end is harmless");
    require(wrapped.assign("ab\n\xe2\x8c\x96" "cd"), "multiline editing fixture");
    require(wrapped.handle(key(CALC_KEY_HOME)) == calc::ui::Action::handled && wrapped.cursor() == 3U &&
                wrapped.handle(key(CALC_KEY_DELETE)) == calc::ui::Action::changed && wrapped.text() == "ab\ncd",
                "multiline Home targets the logical line and Delete preserves UTF-8");
    require(wrapped.handle(key(CALC_KEY_RIGHT, CALC_INPUT_MODIFIER_CONTROL)) == calc::ui::Action::handled &&
                wrapped.cursor() == 5U &&
                wrapped.handle(key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_CONTROL)) == calc::ui::Action::handled &&
                wrapped.cursor() == 3U, "multiline Ctrl arrows jump within the current line");
    require(wrapped.handle(key(CALC_KEY_LEFT)) == calc::ui::Action::handled &&
                wrapped.handle(key(CALC_KEY_END)) == calc::ui::Action::handled && wrapped.cursor() == 2U &&
                wrapped.handle(key(CALC_KEY_DELETE)) == calc::ui::Action::changed && wrapped.text() == "abcd",
                "forward Delete can join logical lines");
    using calc::ui::Action;
    calc::ui::TextBox<5> range{80, {0,0,100,18}};
    require(range.assign("a\xe2\x8c\x96" "b"), "start with a full UTF-8 text box");
    static_cast<void>(range.handle(key(CALC_KEY_LEFT)));
    static_cast<void>(range.handle(key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_SHIFT)));
    require(range.selection().begin == 1 && range.selection().end == 4, "select one complete symbol backward");
    auto control_c = character('c');
    control_c.modifiers = CALC_INPUT_MODIFIER_CONTROL;
    require(range.handle(control_c) == Action::ignored && range.selection().end == 4 &&
            range.text() == "a\xe2\x8c\x96" "b", "an unhandled Ctrl shortcut cannot replace selected text");
    static_cast<void>(range.handle(key(CALC_KEY_RIGHT, CALC_INPUT_MODIFIER_SHIFT)));
    require(range.selection().empty(), "reversing Shift selection returns to the anchor");
    static_cast<void>(range.handle(key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_SHIFT)));
    require(range.handle(character('X')) == Action::changed && range.text() == "aXb",
            "typing replaces selected bytes at capacity");
    auto mark = character(' ');
    mark.modifiers = CALC_INPUT_MODIFIER_CONTROL;
    static_cast<void>(range.handle(mark));
    static_cast<void>(range.handle(key(CALC_KEY_LEFT)));
    require(range.handle(key(CALC_KEY_DELETE)) == Action::changed && range.text() == "ab",
            "Ctrl+Space then Left selects without inserting a space");
    require(wrapped.assign("ab\ncd"), "two-line selection fixture");
    static_cast<void>(wrapped.handle(key(CALC_KEY_HOME)));
    static_cast<void>(wrapped.handle(key(CALC_KEY_LEFT, CALC_INPUT_MODIFIER_SHIFT)));
    require(wrapped.handle(key(CALC_KEY_BACKSPACE)) == Action::changed && wrapped.text() == "abcd",
            "Shift+Left selects a newline and Backspace joins the lines");
    verify_data_grid(canvas, display_state);
    std::cout << "UI control tests passed\n";
    return 0;
}
