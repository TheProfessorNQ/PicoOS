#ifndef CALC_FIRMWARE_APP_LAUNCHER_HPP
#define CALC_FIRMWARE_APP_LAUNCHER_HPP

#include "app/catalog.hpp"
#include "app/cache.hpp"
#include "app/network_worker.hpp"
#include "app/pinned_store.hpp"
#include "app/settings_store.hpp"
#include "app/settings_view_state.hpp"
#include "app/printer_view_state.hpp"
#include "app/share_view_state.hpp"
#include "app/wall_clock.hpp"
#include "app/update_status.hpp"
#include "hal/display.hpp"
#include "hal/keyboard.hpp"

#include <calc/api.h>
#include "app/bluetooth.hpp"
#include "app/bluetooth_view.hpp"
#include <calc/bluetooth_ui.hpp>
#include <calc/identity_audit.hpp>
#include <calc/launcher_model.hpp>
#include <calc/printer_ui.hpp>
#include <calc/share_ui.hpp>
#include <calc/wifi_ui.hpp>
#include <memory>

#include <array>
#include <span>

namespace calc::app {

class WifiPrinterDiscovery;
class SmbClient;

enum class LauncherAction { none, redraw, check_update, launch_requested, settings_changed, shutdown_requested };
enum class LauncherSection { all, favorites, recent };

class Launcher final {
public:
    Launcher(hal::Display& display, const Catalog& catalog,
             std::span<AppSummary> apps, std::span<FolderSummary> folders,
             WallClock& wall_clock, settings::Values& settings,
             SettingsStore* settings_store, const update::Report& update_report,
             print::Manager& printer_manager,
             WifiPrinterDiscovery* printer_discovery,
             shares::Manager& share_manager,
             SmbClient* smb_client,
             NetworkWorker& network_worker,
             bluetooth::Manager& bluetooth_manager,
             CacheStorage application_flash, std::size_t persistent_slot_count,
             bool persistent_mutation_enabled,
             wifi::Backend wifi, const CalcDisplayApi* system_display);

    [[nodiscard]] bool open_root();
    void set_storage_available(bool available) { storage_available_ = available; }
    void set_shortcut_brightness(std::uint8_t value, bool defer_save);
    void finish_deferred_brightness_save();
    void refresh_lcd_setting() {
        if (showing_settings_ && settings_view_.list_visible()) draw_settings();
    }
    void set_ethernet_settings(network::IpBackend backend){ethernet_backend_=backend;}
    bool recover_storage(SettingsStore& store, const update::Report& report);
#if defined(PICOOS_STAGE2_VALIDATION)
    [[nodiscard]] const AppSummary* resolve_test_fixture(const char* path);
#endif
    [[nodiscard]] LauncherAction handle(const hal::KeyEvent& event);
    [[nodiscard]] bool sync_system_prompt();
    [[nodiscard]] bool poll_network_settings();
    // Suppress the bring-up key trace throughout credential setup. Masking only
    // the display would otherwise leave recoverable password keycodes on USB.
    [[nodiscard]] bool sensitive_input() const { return wifi_settings_ != nullptr; }
    [[nodiscard]] std::size_t worker_stack_free_bytes() const {
        return network_worker_.stack_free_bytes();
    }
    void draw(const char* status = nullptr);
#ifdef PICOOS_OTA
    void finish_update(bool downloaded, const char* error);
    bool controller_target() const { return controller_target_; }
    bool preview_channel() const { return preview_channel_; }
    void set_updatable_controller(uint32_t build) { controller_build_ = build; }
#endif
    void set_bluetooth_host(void* context,bool (*pair)(void*),void (*cancel)(void*)){
        bluetooth_host_context_=context;bluetooth_pair_host_=pair;bluetooth_cancel_host_=cancel;
    }
    // Launch preparation/blocked notices do not replace the current page.
    void draw_launch_status(const char* status);
    [[nodiscard]] bool catalog_visible() const {
        return !showing_settings_ && !showing_details_ && !showing_pins_;
    }
    void draw_catalog_status(const char* status = nullptr);
    void invalidate_display() {
        if(bluetooth_view_)bluetooth_view_->invalidate();
        settings_view_.invalidate(); printer_view_.invalidate();
        share_view_.invalidate(); pin_view_valid_ = false;
        if(wifi_settings_)wifi_settings_->invalidate();
        if(ethernet_settings_)ethernet_settings_->invalidate();
    }
    [[nodiscard]] bool set_caps_lock(bool known, bool enabled);
    void draw_caps_lock();
    void refresh_clock();
    void draw_install_progress(const AppSummary& app, std::uint32_t completed,
                               std::uint32_t total);
    [[nodiscard]] const AppSummary* selected_app() const;
    void record_returned_launch();

private:
    [[nodiscard]] bool scan();
    [[nodiscard]] bool load_page(std::size_t selection, bool reset);
    void apply_identity_status();
    void draw_catalog_page(const char* status = nullptr);
    [[nodiscard]] bool enter_selected_folder();
    [[nodiscard]] bool leave_folder();
    void sort_entries();
    void rebuild_entries();
    void persist_settings();
    void flush_settings();
    void update_last_selected();
    [[nodiscard]] bool matches_search(const char* name) const;
    [[nodiscard]] bool app_in_section(const AppSummary& app) const;
    void draw_folder_icon(int x, int y, bool selected);
    void draw_entry(std::size_t index);
    void draw_favorite_marker(std::size_t index);
    [[nodiscard]] LauncherAction move_selection(int horizontal, int vertical);
    void draw_settings_icon(int x, int y, bool selected);
    void draw_name(int x, int y, const char* name, hal::Color background);
    void draw_invalid_icon(int x, int y, hal::Color background);
    void draw_details();
    void draw_settings();
    void draw_printer_settings();
    void draw_share_settings();
    void draw_bluetooth_settings();
    void draw_update_status();
    void draw_pin_manager();
    [[nodiscard]] LauncherAction handle_settings(const hal::KeyEvent& event);
    [[nodiscard]] LauncherAction handle_printer_settings(const hal::KeyEvent& event);
    [[nodiscard]] LauncherAction handle_share_settings(const hal::KeyEvent& event);
    [[nodiscard]] LauncherAction handle_bluetooth_settings(const hal::KeyEvent& event);
    void finish_bluetooth_forget();
    [[nodiscard]] LauncherAction handle_pin_manager(const hal::KeyEvent& event);
    void begin_datetime_edit();
    void refresh_pin_slots();
    [[nodiscard]] const char* pinned_app_name(const PinnedRecord& record) const;

    hal::Display& display_;
    const Catalog& catalog_;
    std::span<AppSummary> apps_;
    std::span<FolderSummary> folders_;
    WallClock& wall_clock_;
    const CalcTimeApi* time_{};
    settings::Values& settings_;
    SettingsStore* settings_store_{};
    SettingsViewState settings_view_;
    SettingsSaveState settings_save_;
    bool brightness_save_deferred_{};
    bool caps_lock_known_{};
    bool caps_lock_enabled_{};
    launcher::Model model_;
    std::array<launcher::Selection, launcher::Model::maximum_entries> visible_entries_{};
    std::size_t visible_entry_count_{};
    std::array<CatalogKey, launcher::Model::list_page_size> page_keys_{};
    CatalogPage page_{};
    std::size_t loaded_page_size_{};
    launcher::View catalog_drawn_view_{launcher::View::grid};
    bool catalog_view_valid_{};
    std::array<char, 273> path_{};
    std::array<std::size_t, 8> parent_selections_{};
    std::size_t depth_{};
    bool showing_details_{};
    bool showing_settings_{};
    bool editing_datetime_{};
    std::size_t settings_selection_{};
    bool appending_seconds_{};
    std::uint32_t draft_seconds_{};
    std::array<char, 17> datetime_edit_{};
    std::size_t datetime_digit_{};
    bool settings_error_{};
    bool showing_update_{};
    bool showing_printers_{};
    print::Manager& printer_manager_;
    WifiPrinterDiscovery* printer_discovery_{};
    print::ui::Controller printer_controller_;
    PrinterViewState printer_view_;
    std::array<char, 49U> printer_status_{};
    bool showing_shares_{};
    shares::Manager& share_manager_;
    shares::ui::Controller share_controller_;
    ShareViewState share_view_;
    std::array<char, 49U> share_status_{};
    SmbClient* smb_client_{};
    enum class NetworkJob { none, share_test, printer_scan };
    NetworkWorker& network_worker_;
    NetworkJob network_job_{NetworkJob::none};
    shares::Profile test_profile_{};
    bool showing_bluetooth_{};
    std::unique_ptr<BluetoothView> bluetooth_view_;
    void* bluetooth_host_context_{};
    bool (*bluetooth_pair_host_)(void*){};
    void (*bluetooth_cancel_host_)(void*){};
    bluetooth::Manager& bluetooth_manager_;
    calc::bluetooth::ui::Controller bluetooth_controller_;
    calc::bluetooth::ScanHandle bluetooth_scan_selection_{};
    std::uint32_t bluetooth_revision_{};
    bool showing_bluetooth_scan_{};
    calc::bluetooth::PeerHandle bluetooth_forget_target_{};
    std::uint64_t bluetooth_forget_deadline_{};
    std::array<char, 65U> bluetooth_status_{};
    CacheStorage application_flash_{};
    std::size_t persistent_slot_count_{};
    bool persistent_mutation_enabled_{};
    bool showing_pins_{};
    bool pin_confirmation_{};
    bool pin_remove_confirmation_{};
    bool pin_compact_confirmation_{};
    std::size_t pin_selection_{};
    const AppSummary* pin_source_{};
    std::array<PinnedSlotInspection, pinned_slot_count> pin_slots_{};
    std::array<SavedAppName, pinned_slot_count> pin_names_{};
    std::array<char, 65> pin_message_{};
    bool pin_view_valid_{};
    std::size_t pin_drawn_selection_{};
    std::uint8_t pin_drawn_confirmation_{};
    std::array<char, 65> pin_drawn_message_{};
    LauncherSection section_{LauncherSection::all};
    std::array<char, 17> search_{};
    std::size_t search_length_{};
    DirectorySummary listing_{};
    identity::Audit identity_audit_{};
#ifdef PICOOS_OTA
    void refresh_update();
    bool controller_target_{}, preview_channel_{};
    uint32_t controller_build_{};
    uint32_t staged_sequence_{};
    bool staged_ready_{}, staged_confirm_{};
    const char* staged_status_{};
#endif
    update::Report update_report_{};
    bool storage_available_{true};
    wifi::Backend wifi_backend_{};
    const CalcDisplayApi* system_display_{};
    std::unique_ptr<wifi::Settings> wifi_settings_;
    network::IpBackend ethernet_backend_{};
    std::unique_ptr<network::IpEditor> ethernet_settings_;
    std::array<char,32> ethernet_status_{};
};

}  // namespace calc::app

#endif
