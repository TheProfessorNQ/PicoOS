#include <calc/printer_ui.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

template <std::size_t Size>
void assign(std::array<char, Size>& destination, const std::string_view source) {
    std::copy(source.begin(), source.end(), destination.begin());
    destination[source.size()] = '\0';
}

calc::print::Profile profile() {
    calc::print::Profile value{};
    assign(value.id, "printer.lab");
    assign(value.display_name, "Inspection Lab");
    assign(value.host, "lab-printer.local");
    assign(value.model, "Lab Color 500");
    value.evidence = calc::print::evidence_mdns | calc::print::evidence_raw_port;
    value.languages = calc::print::language_bit(calc::print::Language::pdf) |
                      calc::print::language_bit(calc::print::Language::pcl5e);
    value.paper_sizes = calc::print::paper_letter | calc::print::paper_a4;
    value.resolution_dpi = 600U;
    value.last_seen_unix_seconds = 1'794'000'000;
    return value;
}

struct Store {
    std::array<std::uint8_t, calc::print::encoded_catalog_size> bytes{};
    bool present{};
    bool fail_replace{};

    static CalcResult load(void* context, void* destination, const std::size_t capacity,
                           std::size_t& bytes_read) {
        auto& self = *static_cast<Store*>(context);
        bytes_read = 0U;
        if (!self.present) return CALC_ERROR_NOT_FOUND;
        if (capacity < self.bytes.size()) return CALC_ERROR_NO_SPACE;
        std::copy(self.bytes.begin(), self.bytes.end(),
                  static_cast<std::uint8_t*>(destination));
        bytes_read = self.bytes.size();
        return CALC_OK;
    }

    static CalcResult replace(void* context, const void* data, const std::size_t size) {
        auto& self = *static_cast<Store*>(context);
        if (self.fail_replace) return CALC_ERROR_IO;
        if (size != self.bytes.size()) return CALC_ERROR_INVALID_ARGUMENT;
        std::copy_n(static_cast<const std::uint8_t*>(data), size, self.bytes.begin());
        self.present = true;
        return CALC_OK;
    }

    calc::print::CatalogStore backend() { return {this, load, replace}; }
};

}  // namespace

int main() {
    using calc::print::Language;
    using calc::print::ui::Action;
    using calc::print::ui::Page;

    Store store;
    calc::print::Manager manager;
    require(manager.begin(store.backend()) == CALC_OK, "manager starts empty");
    calc::print::ui::Controller ui(manager);
    ui.begin();
    require(ui.page() == Page::profiles && ui.row_count() == 1U,
            "empty list contains the scan action");
    require(ui.handle(CALC_KEY_CONFIRM).action == Action::request_scan,
            "scan row delegates discovery to the platform");
    require(ui.handle(CALC_KEY_BACKSPACE).action == Action::ignored,
            "Backspace never navigates the printer screen");

    std::size_t index{};
    require(manager.merge(profile(), index) == CALC_OK, "test printer is persisted");
    require(ui.row_count() == 2U, "saved printer appears after scan row");
    require(ui.handle(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle(CALC_KEY_CONFIRM).action == Action::redraw &&
                ui.page() == Page::details && ui.selected_profile_index() == 0U,
            "saved printer opens a detail screen");
    require(ui.handle(CALC_KEY_CONFIRM).result == CALC_OK &&
                manager.catalog().has_default,
            "detail screen selects the default printer");

    require(ui.handle(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle(CALC_KEY_CONFIRM).result == CALC_OK &&
                manager.catalog().profiles[0].preferred_language == Language::pdf,
            "language cycles through supported values only");
    require(ui.handle(CALC_KEY_RIGHT).result == CALC_OK &&
                manager.catalog().profiles[0].preferred_language == Language::pcl5e,
            "next supported language can be selected");
    require(ui.handle(CALC_KEY_RIGHT).result == CALC_OK &&
                manager.catalog().profiles[0].preferred_language == Language::automatic,
            "language selection wraps to automatic");

    require(ui.handle(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle(CALC_KEY_CONFIRM).result == CALC_OK &&
                manager.catalog().profiles[0].default_paper == calc::print::paper_letter,
            "paper cycles through supported values only");
    require(ui.handle(CALC_KEY_LEFT).result == CALC_OK &&
                manager.catalog().profiles[0].default_paper == calc::print::paper_none,
            "paper selection wraps to automatic");

    store.fail_replace = true;
    require(ui.handle(CALC_KEY_RIGHT).result == CALC_ERROR_IO &&
                manager.catalog().profiles[0].default_paper == calc::print::paper_none,
            "failed preference writes remain rolled back");
    store.fail_replace = false;

    require(ui.handle(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle(CALC_KEY_CONFIRM).action == Action::redraw &&
                ui.page() == Page::confirm_remove && ui.selected_row() == 1U,
            "remove requires confirmation and defaults to No");
    require(ui.handle(CALC_KEY_CONFIRM).action == Action::redraw &&
                ui.page() == Page::details && manager.catalog().count == 1U,
            "safe No choice preserves the profile");
    require(ui.handle(CALC_KEY_CONFIRM).action == Action::redraw &&
                ui.handle(CALC_KEY_LEFT).action == Action::redraw &&
                ui.handle(CALC_KEY_CONFIRM).result == CALC_OK &&
                ui.page() == Page::profiles && manager.catalog().count == 0U,
            "confirmed removal deletes the saved profile");
    require(ui.handle(CALC_KEY_BACK).action == Action::leave,
            "Escape leaves the top-level printer screen");

    Store corrupt;
    corrupt.present = true;
    corrupt.bytes.fill(0x5aU);
    calc::print::Manager recovery;
    require(recovery.begin(corrupt.backend()) == CALC_ERROR_IO,
            "corrupt fixture is detected");
    calc::print::ui::Controller recovery_ui(recovery);
    recovery_ui.begin();
    require(recovery_ui.row_count() == 1U &&
                recovery_ui.handle(CALC_KEY_CONFIRM).result == CALC_OK &&
                recovery.state() == calc::print::ManagerState::empty,
            "corrupt catalog requires and accepts an explicit reset");

    std::cout << "printer UI tests passed\n";
    return 0;
}
