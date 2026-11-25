#include <calc/share_ui.hpp>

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

struct Store {
    std::array<std::uint8_t, calc::shares::encoded_catalog_size> bytes{};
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

    calc::shares::CatalogStore backend() { return {this, load, replace}; }
};

void type(calc::shares::ui::Controller& ui, const std::string_view text) {
    for (const char character : text) {
        require(ui.handle_text(static_cast<unsigned char>(character)).result == CALC_OK,
                "text character accepted");
    }
}

void next(calc::shares::ui::Controller& ui) {
    require(ui.handle_key(CALC_KEY_CONFIRM).action ==
                calc::shares::ui::Action::redraw,
            "Enter advances the editor");
}

void enter_profile(calc::shares::ui::Controller& ui, const std::string_view name,
                   const std::string_view server, const std::string_view share) {
    type(ui, name);
    next(ui);
    type(ui, server);
    next(ui);
    type(ui, share);
    next(ui);
    type(ui, "user");
    next(ui);
    type(ui, "secret");
    next(ui);
    type(ui, "WORKGROUP");
    next(ui);
    type(ui, "Shared");
    next(ui);
}

}  // namespace

int main() {
    using calc::shares::ui::Action;
    using calc::shares::ui::Page;

    Store guest_store;
    calc::shares::Manager guest_manager;
    require(guest_manager.begin(guest_store.backend())==CALC_OK,"guest test manager starts");
    calc::shares::ui::Controller guest_ui(guest_manager); guest_ui.begin();
    static_cast<void>(guest_ui.handle_key(CALC_KEY_CONFIRM));
    type(guest_ui,"U-Drive"); next(guest_ui);
    type(guest_ui,"192.168.2.250"); next(guest_ui);
    type(guest_ui,"Projects"); next(guest_ui);
    // Leave USER/PASSWORD/DOMAIN/ROOT blank, exactly as the reported open share.
    for(unsigned i=0;i<4;++i) next(guest_ui);
    require(guest_ui.handle_key(CALC_KEY_CONFIRM).result==CALC_OK &&
            guest_ui.page()==Page::details && guest_manager.catalog().profiles[0].anonymous(),
            "reported open-access form saves without credentials");
    calc::shares::Manager guest_reload;
    require(guest_reload.begin(guest_store.backend())==CALC_OK && guest_reload.catalog().count==1 &&
            guest_reload.catalog().profiles[0].anonymous(),"blank credentials persist normally");

    Store store;
    calc::shares::Manager manager;
    require(manager.begin(store.backend()) == CALC_OK, "share manager starts empty");
    calc::shares::ui::Controller ui(manager);
    ui.begin();
    require(ui.page() == Page::profiles && ui.row_count() == 1U,
            "empty profile list offers Add");
    require(ui.handle_key(CALC_KEY_BACKSPACE).action == Action::ignored,
            "Backspace never leaves the share list");
    require(ui.handle_key(CALC_KEY_CONFIRM).action == Action::redraw &&
                ui.page() == Page::edit && ui.adding(),
            "Add opens the focus-first editor");

    type(ui, "Shp");
    require(ui.handle_key(CALC_KEY_LEFT).action == Action::redraw &&
                ui.handle_text('o').result == CALC_OK &&
                ui.field_text(0U) == "Shop",
            "cursor insertion works in a focused field");
    require(ui.handle_key(CALC_KEY_BACKSPACE).action == Action::redraw &&
                ui.page() == Page::edit && ui.field_text(0U) == "Shp",
            "Backspace edits text instead of closing the app");
    require(ui.handle_text('o').result == CALC_OK && ui.field_text(0U) == "Shop",
            "deleted text can be restored");
    next(ui);
    type(ui, "nas.local");
    next(ui);
    type(ui, "Files");
    next(ui);
    type(ui, "user");
    next(ui);
    type(ui, "secret");
    next(ui);
    type(ui, "WORKGROUP");
    next(ui);
    type(ui, "Shared");
    next(ui);
    require(ui.selected_row() == calc::shares::ui::editable_field_count &&
                ui.handle_key(CALC_KEY_CONFIRM).result == CALC_OK &&
                ui.page() == Page::details && manager.catalog().count == 1U,
            "Save persists a complete profile and opens its details");

    require(ui.handle_key(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle_key(CALC_KEY_CONFIRM).result == CALC_OK &&
                manager.catalog().has_default,
            "profile can be selected as the default");
    require(ui.handle_key(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle_key(CALC_KEY_CONFIRM).action == Action::request_test,
            "connection test remains a platform-owned request");

    require(ui.handle_key(CALC_KEY_UP).action == Action::redraw &&
                ui.handle_key(CALC_KEY_UP).action == Action::redraw &&
                ui.handle_key(CALC_KEY_CONFIRM).action == Action::redraw &&
                ui.page() == Page::edit,
            "existing profile opens for editing");
    require(ui.handle_key(CALC_KEY_LEFT).action == Action::redraw &&
                ui.handle_key(CALC_KEY_LEFT).action == Action::redraw &&
                ui.handle_key(CALC_KEY_LEFT).action == Action::redraw &&
                ui.handle_text('!').result == CALC_OK,
            "existing profile text is directly editable");
    for (std::size_t row = 0U; row < calc::shares::ui::editable_field_count; ++row) {
        next(ui);
    }
    require(ui.handle_key(CALC_KEY_CONFIRM).result == CALC_OK &&
                manager.catalog().count == 1U &&
                manager.catalog().profiles[0].name_text() == "S!hop",
            "editing replaces the selected profile without duplication");
    require(manager.catalog().profiles[0].password_text() == "secret",
            "renaming a profile preserves the actual password, not display masking");
    calc::shares::Manager reloaded;
    require(reloaded.begin(store.backend()) == CALC_OK &&
            reloaded.catalog().profiles[0].name_text() == "S!hop" &&
            reloaded.catalog().profiles[0].password_text() == "secret",
            "renamed profile persists its original credential across reload");

    require(ui.handle_key(CALC_KEY_BACK).action == Action::redraw &&
                ui.page() == Page::profiles &&
                ui.handle_key(CALC_KEY_UP).action == Action::redraw &&
                ui.handle_key(CALC_KEY_CONFIRM).action == Action::redraw,
            "profile list can start another Add operation");
    enter_profile(ui, "Duplicate", "nas.local", "Files");
    require(ui.handle_key(CALC_KEY_CONFIRM).result == CALC_OK &&
                manager.catalog().count == 1U,
            "adding an existing server/share identity updates instead of duplicating it");

    require(ui.handle_key(CALC_KEY_BACK).action == Action::redraw &&
                ui.handle_key(CALC_KEY_CONFIRM).action == Action::redraw,
            "updated profile can be reopened");
    require(ui.handle_key(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle_key(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle_key(CALC_KEY_DOWN).action == Action::redraw &&
                ui.handle_key(CALC_KEY_CONFIRM).action == Action::redraw &&
                ui.page() == Page::confirm_remove && ui.selected_row() == 1U,
            "removal confirmation defaults to No");
    require(ui.handle_key(CALC_KEY_BACKSPACE).action == Action::ignored &&
                ui.page() == Page::confirm_remove,
            "Backspace cannot accidentally confirm or leave removal");
    require(ui.handle_key(CALC_KEY_LEFT).action == Action::redraw &&
                ui.handle_key(CALC_KEY_CONFIRM).result == CALC_OK &&
                manager.catalog().count == 0U && ui.page() == Page::profiles,
            "explicit Yes removes the saved profile");
    require(ui.handle_key(CALC_KEY_BACK).action == Action::leave,
            "Escape leaves only from the top-level share screen");

    Store corrupt;
    corrupt.present = true;
    corrupt.bytes.fill(0x5aU);
    calc::shares::Manager recovery;
    require(recovery.begin(corrupt.backend()) == CALC_ERROR_IO,
            "corrupt share fixture is detected");
    calc::shares::ui::Controller recovery_ui(recovery);
    recovery_ui.begin();
    require(recovery_ui.row_count() == 1U &&
                recovery_ui.handle_key(CALC_KEY_CONFIRM).result == CALC_OK &&
                recovery.state() == calc::shares::ManagerState::empty,
            "corrupt catalog accepts an explicit reset");

    std::cout << "share UI tests passed\n";
    return 0;
}
