#include "app/share_view_state.hpp"
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
}
int main() {
    using View = calc::app::ShareViewState;
    using Paint = View::Paint;
    using Page = calc::shares::ui::Page;
    View view;
    View::Frame frame{};
    require(view.full(frame), "initial share list must restore the page");
    view.commit(frame);
    frame.selected = 1;
    require(!view.full(frame) && view.row(frame, 0) == Paint::row &&
            view.row(frame, 1) == Paint::row && view.row(frame, 2) == Paint::none,
            "list navigation only paints old/new rows");
    view.commit(frame);
    ++frame.sequence;
    require(view.full(frame), "catalog edits restore list labels and default stars");
    view.commit(frame);
    frame.page = Page::details;
    frame.selected = 2;
    require(view.full(frame), "details are a page transition");
    view.commit(frame);
    frame.status[0] = 'T';
    require(!view.full(frame) && view.status(frame) && view.row(frame, 2) == Paint::none,
            "connection testing only paints status, not selected row or full screen");
    view.commit(frame);
    frame.status[0] = 'R';
    require(view.status(frame) && !view.full(frame), "connection completion changes only status");
    view.commit(frame);
    frame.status = {};
    require(view.status(frame), "clearing a status must erase its previous text");
    view.commit(frame);
    frame.is_default = true;
    ++frame.sequence;
    require(!view.full(frame) && view.row(frame, 1) == Paint::value &&
            view.row(frame, 2) == Paint::none, "default change repaints only YES/NO");
    view.commit(frame);
    frame.page = Page::edit;
    frame.selected = 0;
    frame.edited_value = View::visible_text("PC Test", false);
    require(view.full(frame), "editor entry paints its labels and fields");
    view.commit(frame);
    frame.edited_value = View::visible_text("PC Tes", false);
    require(!view.full(frame) && view.row(frame, 0) == Paint::value &&
            view.row(frame, 1) == Paint::none, "backspace clears old field text only");
    view.commit(frame);
    frame.edited_value = {};
    require(view.row(frame, 0) == Paint::value, "empty field still clears previous contents");
    view.commit(frame);
    require(view.row(frame, 0) == Paint::none && !view.status(frame),
            "empty backspace/unchanged polls leave the screen untouched");
    frame.selected = 4;
    frame.first = 1;
    frame.edited_value = View::visible_text("example-password", true);
    require(!view.full(frame), "editor scrolling preserves title and footer");
    for (std::size_t row = 1; row < 8; ++row)
        require(view.row(frame, row) == Paint::row, "scrolling repaints all visible row contents");
    require(std::string_view(frame.edited_value.data()) == "****************",
            "password snapshot contains masks only");
    view.commit(frame);
    frame.edited_value = View::visible_text("different-secret", true);
    require(view.row(frame, 4) == Paint::none, "same-length masked password needs no repaint");
    frame.edited_value = View::visible_text("short", true);
    require(view.row(frame, 4) == Paint::value, "password length change repaints mask only");
    require(View::visible_text({}, false)[0] == '\0', "empty text is safely terminated");
    const auto tail = View::visible_text("012345678901234567890123456789012345", false);
    require(std::string_view(tail.data()) == "8901234567890123456789012345",
            "long fields retain their visible tail");
    frame.page = Page::confirm_remove;
    frame.selected = 1;
    require(view.full(frame), "confirmation replaces editor");
    view.commit(frame);
    frame.selected = 0;
    require(!view.full(frame) && view.row(frame, 0) == Paint::row &&
            view.row(frame, 1) == Paint::row, "confirmation navigation only paints choices");
    view.commit(frame);
    view.invalidate();
    require(view.full(frame), "overwritten screen must be restored on return");
    view.commit(frame);
    frame.state = calc::shares::ManagerState::corrupt;
    require(view.full(frame), "storage errors replace stale form contents");
    view.commit(frame);
    ++frame.profile;
    require(view.full(frame), "different profile restores identity");
    std::cout << "Share incremental repaint checks passed\n";
}
