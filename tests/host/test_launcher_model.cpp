#include <calc/launcher_model.hpp>

#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
}

int main() {
    calc::launcher::Model model;
    require(model.count() == 0U && model.page_count() == 1U, "empty launcher stable");
    model.set_entries(2U, 7U);
    require(model.count() == 9U && model.page_count() == 2U && model.page_size() == 6U,
            "entry and page counts");
    model.move(1, 0);
    require(model.selected() == 1U &&
                model.selection(model.selected()).kind == calc::launcher::EntryKind::folder,
            "folder selection maps first");
    model.move(1, 0);
    require(model.selection(model.selected()).kind == calc::launcher::EntryKind::application &&
                model.selection(model.selected()).source_index == 0U,
            "application index follows folders");
    model.move(0, 1);
    model.move(0, 1);
    require(model.selected() == 8U && model.page() == 1U && model.first_visible() == 6U,
            "navigation clamps and advances page");
    model.move(-20, 0);
    require(model.selected() == 0U, "negative navigation clamps");
    model.select(7U);
    require(model.selected() == 7U, "saved selection can be restored");
    model.select(99U);
    require(model.selected() == 8U, "restored selection clamps to listing");
    model.set_view(calc::launcher::View::list);
    model.select(0U);
    model.move(0, 1);
    require(model.selected() == 1U && model.page_size() == 8U,
            "list mode moves one item vertically");
    model.move(1, 0);
    require(model.selected() == 8U && model.page() == 1U,
            "list mode left and right move by a page");
    const calc::launcher::Selection filtered[] = {
        {calc::launcher::EntryKind::settings, 0U},
        {calc::launcher::EntryKind::application, 6U},
        {calc::launcher::EntryKind::folder, 3U},
    };
    model.set_entries(filtered);
    require(model.count() == 3U &&
                model.selection(0U).kind == calc::launcher::EntryKind::settings &&
                model.selection(1U).kind == calc::launcher::EntryKind::application &&
                model.selection(1U).source_index == 6U &&
                model.selection(2U).source_index == 3U,
            "explicit filtered ordering is retained");
    model.set_entries(0U, 0U);
    require(model.selected() == 0U, "selection resets when empty");
    model.set_window(100U, 40U, filtered);
    model.select(41U);
    require(model.count()==100U && model.page_count()==13U && model.selected()==41U &&
        model.selection(41U).source_index==6U &&
        model.selection(39U).kind==calc::launcher::EntryKind::none &&
        model.selection(43U).kind==calc::launcher::EntryKind::none,
        "virtual catalog retains total counts while unloaded entries fail closed");
    model.move(1,0);
    require(model.selected()==49U && model.selection(49U).kind==calc::launcher::EntryKind::none,
        "navigation crosses loaded windows without pretending a stale row is selected");
    model.set_window(100U,48U,filtered);
    require(model.selected()==49U && model.selection(49U).source_index==6U,
        "loading the next window preserves global selection");
    model.set_entries(filtered);
    require(model.selected()==2U && model.selection(1U).source_index==6U,
        "saved view resets virtual offset and clamps selection");
    std::cout << "launcher model tests passed\n";
    return 0;
}
