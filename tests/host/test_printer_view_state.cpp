#include "app/printer_view_state.hpp"
#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}
}
int main() {
    using View = calc::app::PrinterViewState;
    using Paint = View::Paint;
    using Page = calc::print::ui::Page;
    View view;
    View::Frame frame{};
    require(view.full(frame), "initial printer list requires a full frame");
    view.commit(frame);
    frame.selected = 2;
    require(!view.full(frame) && view.row(frame, 0) == Paint::row &&
            view.row(frame, 2) == Paint::row && view.row(frame, 1) == Paint::none,
            "list navigation only repaints old and new selection");
    view.commit(frame);
    ++frame.sequence;
    require(view.full(frame), "discovery/catalog changes rebuild list labels and stars");
    view.commit(frame);
    frame.page = Page::details;
    frame.profile = 1;
    frame.selected = 1;
    require(view.full(frame), "opening details clears previous page");
    view.commit(frame);
    ++frame.sequence; // Persisted preferences increment the catalog sequence.
    frame.values[1] = 0x101;
    require(!view.full(frame) && view.row(frame, 1) == Paint::value &&
            view.row(frame, 0) == Paint::none && view.row(frame, 2) == Paint::none,
            "language change repaints only its value despite catalog save");
    view.commit(frame);
    frame.values[1] = 0x100;
    require(view.row(frame, 1) == Paint::value, "shorter language label clears full value area");
    view.commit(frame);
    frame.values[0] = 1;
    frame.values[2] = calc::print::paper_a4;
    require(view.row(frame, 0) == Paint::value && view.row(frame, 2) == Paint::value &&
            view.row(frame, 1) == Paint::none, "default and paper changes leave other rows untouched");
    view.commit(frame);
    frame.status[0] = 'X';
    require(view.status(frame) && !view.full(frame), "error/status needs only its strip");
    view.commit(frame);
    frame.status = {};
    require(view.status(frame), "cleared status erases old text");
    view.commit(frame);
    require(!view.status(frame) && view.row(frame, 1) == Paint::none,
            "unchanged frame leaves display alone");
    ++frame.profile;
    require(view.full(frame), "different printer restores identity and all values");
    view.commit(frame);
    frame.page = Page::confirm_remove;
    require(view.full(frame), "remove confirmation is a new page");
    view.commit(frame);
    frame.selected = 0;
    require(!view.full(frame) && view.row(frame, 0) == Paint::row &&
            view.row(frame, 1) == Paint::row, "confirmation selection changes only two rows");
    view.commit(frame);
    view.invalidate();
    require(view.full(frame), "overwritten screen must restore even unchanged content");
    view.commit(frame);
    frame.state = calc::print::ManagerState::corrupt;
    require(view.full(frame), "storage error transition replaces old contents");
    std::cout << "Printer incremental repaint checks passed\n";
}
