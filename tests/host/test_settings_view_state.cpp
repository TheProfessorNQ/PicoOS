#include "app/settings_view_state.hpp"
#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
}
int main() {
    using View = calc::app::SettingsViewState;
    using Paint = View::Paint;
    View view;
    const View::Text old_value{'1','1','2'};
    const View::Text new_value{'9','6'};
    require(view.begin_frame(), "first screen needs background");
    for (std::size_t row = 0; row < calc::settings_menu::first_page_rows; ++row)
        require(view.update(row, old_value, row == 1) == Paint::row, "first draw needs each row");
    require(!view.begin_frame(), "adjustment must not clear screen");
    require(view.update(1, new_value, true) == Paint::value, "shrinking number only repaints value");
    require(view.update(2, old_value, false) == Paint::none, "unrelated row stays untouched");
    require(view.update(1, new_value, false) == Paint::row, "old selection highlight cleared");
    require(view.update(2, old_value, true) == Paint::row, "new selection highlighted");
    using namespace calc::settings_menu;
    require(page_begin(8)==0 && page_begin(9)==9 && y(8)+row_height<286 &&
        y(rows.size()-1)+row_height<286, "both settings pages fit above the footer");
    require(view.begin_frame(9) && !view.begin_frame(9) && view.begin_frame(0),
        "only crossing a page boundary invalidates the settings screen");
    std::uint32_t seconds=90; bool appending=false;
    require(edit_seconds(seconds,appending,'3') && edit_seconds(seconds,appending,'7') && seconds==37,
        "typing directly replaces the prior duration");
    require(edit_seconds(seconds,appending,8) && seconds==3,"backspace edits seconds");
    seconds=UINT32_MAX; require(!edit_seconds(seconds,appending,'0') && seconds==UINT32_MAX,"reject overflow");
    view.invalidate(); // Diagnostics or a Settings subpage overwrote the display.
    require(view.begin_frame(), "returning from other screen needs background");
    require(view.update(2, old_value, true) == Paint::row, "return must restore unchanged values too");

    calc::app::SettingsSaveState save;
    int writes = 0;
    auto writer = [&] { ++writes; return true; };
    require(save.flush(writer) && writes == 0, "clean close performs no SD write");
    for (int edit = 0; edit < 100; ++edit) save.changed();
    require(writes == 0 && save.pending(), "held-key changes do not synchronously write");
    require(save.flush(writer) && writes == 1 && !save.pending(), "close saves once");
    require(save.flush(writer) && writes == 1, "unchanged close does not resave");
    save.changed();
    require(!save.flush([] { return false; }) && save.pending() && save.failed(), "failure retains unsaved changes");
    require(save.flush(writer) && !save.pending() && !save.failed(), "later close retries failed save");
    std::cout << "Settings redraw and deferred-save checks passed\n";
}
