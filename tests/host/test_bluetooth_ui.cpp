#include <calc/api.h>
#include <calc/bluetooth_ui.hpp>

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

calc::bluetooth::Observation observation(
    const std::uint8_t suffix, const calc::bluetooth::Profile profiles,
    const std::string_view name = "Google TV") {
    calc::bluetooth::Observation value{};
    value.address.bytes = {0x02U, 0x00U, 0x00U, 0x00U, 0x00U, suffix};
    value.address.kind = calc::bluetooth::AddressKind::classic;
    value.identity_token = suffix;
    value.transports = calc::bluetooth::Transport::classic;
    value.profiles = profiles;
    value.name = name;
    value.rssi = -42;
    return value;
}

calc::bluetooth::PeerHandle save(calc::bluetooth::Model& model,
                                 const calc::bluetooth::Observation& value) {
    calc::bluetooth::ScanHandle scan{};
    require(model.observe(value, scan) == calc::bluetooth::Result::ok,
            "device observed");
    calc::bluetooth::PeerHandle peer{};
    require(model.save_peer(scan, peer) == calc::bluetooth::Result::ok,
            "device saved");
    return peer;
}

}  // namespace

int main() {
    using namespace calc::bluetooth;
    Model model;
    model.set_radio_enabled(true);
    require(model.begin_scan() == Result::ok, "scan begins");

    const PeerHandle home = save(model, observation(1U, Profile::hid_device));
    ui::Controller controller(model);
    controller.begin(Profile::hid_device);
    require(controller.page() == ui::Page::alias_question &&
                controller.prompt_peer() == home && controller.selected_row() == 0U,
            "new bond opens Assign Alias with Yes selected");
    require(controller.handle_key(CALC_KEY_BACKSPACE).action == ui::Action::ignored &&
                controller.page() == ui::Page::alias_question,
            "Backspace never dismisses the alias question");
    require(controller.handle_key(CALC_KEY_CONFIRM).action == ui::Action::redraw &&
                controller.page() == ui::Page::alias_edit && controller.cursor() == 0U,
            "Yes opens the focused alias editor");
    require(controller.handle_key(CALC_KEY_CONFIRM).result == Result::invalid_name &&
                controller.page() == ui::Page::alias_edit,
            "empty alias stays in the editor");
    for (const char character : std::string_view("Home TX"))
        require(controller.handle_text(static_cast<std::uint8_t>(character)).result == Result::ok,
                "focused alias editor accepts typing immediately");
    require(controller.handle_key(CALC_KEY_BACKSPACE).action == ui::Action::redraw,
            "Backspace edits alias text");
    require(controller.handle_text('V').action == ui::Action::redraw &&
                controller.alias_text() == "Home TV",
            "alias text can be corrected in place");
    const auto saved = controller.handle_key(CALC_KEY_CONFIRM);
    require(saved.action == ui::Action::alias_saved && saved.peer == home &&
                controller.page() == ui::Page::targets,
            "Enter saves alias and returns to target picker");
    require(model.saved_peer(home)->display_name() == "Home TV",
            "saved alias becomes the PicoOS display name");

    const PeerHandle work = save(model, observation(2U, Profile::hid_device));
    require(controller.sync_pending_alias() &&
                controller.page() == ui::Page::alias_question &&
                controller.prompt_peer() == work,
            "second identically named host gets its own alias prompt");
    require(controller.handle_key(CALC_KEY_RIGHT).action == ui::Action::redraw &&
                controller.selected_row() == 1U,
            "No can be selected");
    require(controller.handle_key(CALC_KEY_CONFIRM).action == ui::Action::redraw &&
                controller.page() == ui::Page::targets &&
                model.saved_peer(work)->display_name() == "Google TV",
            "declining keeps the remote name without breaking the bond");

    const PeerHandle sensor = save(model, observation(3U, Profile::gatt_client,
                                                       "Shop Sensor"));
    require(model.dismiss_alias_prompt(sensor) == Result::ok,
            "unrelated device prompt dismissed");
    controller.begin(Profile::hid_device);
    require(controller.row_count() == 2U,
            "target picker filters hosts by the requested profile");
    require(controller.selected_target() != nullptr &&
                controller.selected_target()->handle == home,
            "first matching target selected");
    require(controller.handle_key(CALC_KEY_DOWN).action == ui::Action::redraw,
            "target picker navigates saved hosts");
    const auto selected = controller.handle_key(CALC_KEY_CONFIRM);
    require(selected.action == ui::Action::target_selected && selected.peer == work,
            "target picker returns one explicit opaque peer handle");
    require(controller.handle_key(CALC_KEY_BACKSPACE).action == ui::Action::ignored,
            "Backspace never leaves target picker");
    require(controller.handle_key(CALC_KEY_BACK).action == ui::Action::leave,
            "Escape leaves target picker");

    std::cout << "bluetooth UI tests passed\n";
    return 0;
}
