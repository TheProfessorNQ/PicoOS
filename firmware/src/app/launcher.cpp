#ifdef PICOOS_OTA
#include "ota/staged.hpp"
#include <hardware/watchdog.h>
#endif
#include "app/launcher.hpp"
#include "app/loader.hpp"
#include "app/smb_client.hpp"
#include "app/wifi_printer_discovery.hpp"

#include <calc/wall_clock.hpp>
#include <hardware/watchdog.h>
#include <pico/stdlib.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <new>

namespace calc::app {
namespace {

constexpr std::uint8_t raw_enter = 0x0aU;
constexpr std::uint8_t raw_tab = 0x09U;
constexpr std::uint8_t raw_backspace = 0x08U;
constexpr std::uint8_t raw_escape = 0xb1U;
constexpr std::uint8_t raw_left = 0xb4U;
constexpr std::uint8_t raw_up = 0xb5U;
constexpr std::uint8_t raw_down = 0xb6U;
constexpr std::uint8_t raw_right = 0xb7U;
constexpr std::uint8_t raw_f2 = 0x82U;
constexpr std::uint8_t raw_f3 = 0x83U;
constexpr std::uint8_t raw_f4 = 0x84U;
constexpr std::uint8_t raw_f5 = 0x85U;
constexpr std::uint8_t raw_f6 = 0x86U;
constexpr std::array<std::size_t, 12> datetime_positions{0U, 1U, 2U, 3U, 5U, 6U,
                                                         8U, 9U, 11U, 12U, 14U, 15U};
constexpr std::size_t settings_item_count = SettingsViewState::row_count;
using Setting = settings_menu::Item;
constexpr std::size_t pin_page_size = 4U;

class MaintenanceProgress {
public:
    MaintenanceProgress(hal::Display& display, const char* title)
        : display_(display), updated_(time_us_64()) {
        display_.fill_rectangle(12, 222, 296, 78, hal::colors::black);
        display_.draw_text(18, 230, title, hal::colors::amber, hal::colors::black, 1);
        display_.draw_text(18, 250, "KEEP POWER CONNECTED", hal::colors::muted,
                           hal::colors::black, 1);
    }
    WorkProgress callback() { return {this, completed}; }
private:
    static void completed(void* context) {
        // Completed SD/flash work only, outside flash lockout. A blocked I/O
        // still expires the unchanged eight-second watchdog.
        watchdog_update();
        auto& self = *static_cast<MaintenanceProgress*>(context);
        const auto now = time_us_64();
        if (now - self.updated_ < 250'000U) return;
        self.updated_ = now;
        self.step_ = (self.step_ + 1U) % 4U;
        self.display_.fill_rectangle(18, 270, 100, 12, hal::colors::black);
        self.display_.draw_text(18, 270, self.step_ == 0U ? "." :
            self.step_ == 1U ? ".." : self.step_ == 2U ? "..." : "....",
            hal::colors::amber, hal::colors::black, 1);
        sleep_ms(1);
    }
    hal::Display& display_;
    std::uint64_t updated_;
    unsigned step_{};
};

std::uint32_t settings_key(const std::uint8_t raw) {
    if (raw == raw_enter) return CALC_KEY_CONFIRM;
    if (raw == raw_escape) return CALC_KEY_BACK;
    if (raw == raw_backspace) return CALC_KEY_BACKSPACE;
    if (raw == raw_left) return CALC_KEY_LEFT;
    if (raw == raw_up) return CALC_KEY_UP;
    if (raw == raw_down) return CALC_KEY_DOWN;
    if (raw == raw_right) return CALC_KEY_RIGHT;
    return CALC_KEY_NONE;
}

const char* basename(const char* path) {
    const char* last = std::strrchr(path, '/');
    return last == nullptr ? path : last + 1;
}

}  // namespace

Launcher::Launcher(hal::Display& display, const Catalog& catalog,
                   const std::span<AppSummary> apps,
                   const std::span<FolderSummary> folders,
                   WallClock& wall_clock, settings::Values& settings,
                   SettingsStore* settings_store, const update::Report& update_report,
                   print::Manager& printer_manager,
                   WifiPrinterDiscovery* printer_discovery,
                   shares::Manager& share_manager,
                   SmbClient* smb_client,
                   NetworkWorker& network_worker,
                   bluetooth::Manager& bluetooth_manager,
                   const CacheStorage application_flash,
                   const std::size_t persistent_slot_count,
                   const bool persistent_mutation_enabled,
                   wifi::Backend wifi, const CalcDisplayApi* system_display)
    : display_(display), catalog_(catalog), apps_(apps), folders_(folders),
      wall_clock_(wall_clock), time_(wall_clock.api()),
      settings_(settings), settings_store_(settings_store),
      printer_manager_(printer_manager), printer_discovery_(printer_discovery),
      printer_controller_(printer_manager),
      share_manager_(share_manager), share_controller_(share_manager),
      smb_client_(smb_client), network_worker_(network_worker),
      bluetooth_manager_(bluetooth_manager),
      bluetooth_controller_(bluetooth_manager.model()),
      application_flash_(application_flash),
      persistent_slot_count_(std::min(persistent_slot_count,
                                      static_cast<std::size_t>(pinned_slot_count))),
      persistent_mutation_enabled_(persistent_mutation_enabled),
      update_report_(update_report), wifi_backend_(wifi), system_display_(system_display) {
    model_.set_view(settings.launcher_view == settings::LauncherView::list
                        ? launcher::View::list : launcher::View::grid);
}

bool Launcher::sync_system_prompt() {
    if (network_job_ != NetworkJob::none) return false;
    const bluetooth::Manager::Lock lock(bluetooth_manager_);
    if(showing_bluetooth_ && bluetooth_forget_deadline_){
        finish_bluetooth_forget();
        if(!bluetooth_forget_deadline_)return true;
    }
    const auto revision = bluetooth_manager_.revision();
    const bool changed = revision != bluetooth_revision_;
    bluetooth_revision_ = revision;
    if (changed && bluetooth_controller_.page() == calc::bluetooth::ui::Page::targets)
        bluetooth_controller_.refresh_saved();
    if (!bluetooth_controller_.sync_pending_alias()) return showing_bluetooth_ && changed;
    showing_settings_ = true;
    showing_bluetooth_ = true;
    showing_bluetooth_scan_ = false;
    bluetooth_status_ = {};
    return true;
}

bool Launcher::poll_network_settings() {
    if(ethernet_settings_)return ethernet_settings_->poll();
    if(wifi_settings_)return wifi_settings_->poll();
    if(showing_settings_ && !ethernet_settings_ && ethernet_backend_.status){
        std::array<char,32> text{};ethernet_backend_.status(ethernet_backend_.context,text.data(),text.size());
        if(text!=ethernet_status_){ethernet_status_=text;return true;}
    }
    CalcResult result{};
    if (!network_worker_.take_result(result)) return false;
    const auto job = network_job_;
    network_job_ = NetworkJob::none;
    if (job == NetworkJob::share_test) {
        // Clear the worker's copy after its last use, including the password.
        auto* bytes = reinterpret_cast<volatile unsigned char*>(&test_profile_);
        for (std::size_t i = 0; i < sizeof(test_profile_); ++i) bytes[i] = 0;
        if (result == CALC_OK)
            std::snprintf(share_status_.data(), share_status_.size(), "SMB SHARE IS READY");
        else if (result == CALC_ERROR_PERMISSION_DENIED)
            std::snprintf(share_status_.data(), share_status_.size(), "SMB LOGIN WAS REJECTED");
        else if (result == CALC_ERROR_TIMEOUT)
            std::snprintf(share_status_.data(), share_status_.size(), "SMB CONNECTION TIMED OUT");
        else if (result == CALC_ERROR_CANCELLED)
            std::snprintf(share_status_.data(), share_status_.size(), "SMB TEST CANCELLED");
        else
            std::snprintf(share_status_.data(), share_status_.size(), "SMB TEST FAILED (%d)",
                          static_cast<int>(result));
        return showing_shares_;
    }
    if (job == NetworkJob::printer_scan) {
        WifiPrinterDiscoveryStats stats{};
        if (result == CALC_OK) result = printer_discovery_->save_results(printer_manager_, stats);
        std::printf("printer scan result=%d packets=%u candidates=%u saved=%u raw_fail=%u ipp_fail=%u\n",
                    static_cast<int>(result), static_cast<unsigned>(stats.packets_received),
                    static_cast<unsigned>(stats.candidates), static_cast<unsigned>(stats.saved_profiles),
                    static_cast<unsigned>(stats.raw_probe_failures),
                    static_cast<unsigned>(stats.ipp_query_failures));
        printer_controller_.begin();
        if (result == CALC_OK && stats.saved_profiles != 0U)
            std::snprintf(printer_status_.data(), printer_status_.size(), "%u PRINTER(S) SAVED",
                          static_cast<unsigned>(stats.saved_profiles));
        else if (result == CALC_OK)
            std::snprintf(printer_status_.data(), printer_status_.size(), "NO NEW PRINTERS FOUND");
        else if (result == CALC_ERROR_CANCELLED)
            std::snprintf(printer_status_.data(), printer_status_.size(), "PRINTER SCAN CANCELLED");
        else
            std::snprintf(printer_status_.data(), printer_status_.size(), "PRINTER SCAN FAILED (%d)",
                          static_cast<int>(result));
        return showing_printers_;
    }
    return false;
}

bool Launcher::open_root() {
    constexpr char root[] = "0:/apps";
    std::copy(std::begin(root), std::end(root), path_.begin());
    depth_ = 0U;
    showing_details_ = false;
    return scan();
}

bool Launcher::recover_storage(SettingsStore& store, const update::Report& report) {
    settings_store_ = &store;
    update_report_ = report;
    storage_available_ = true;
    section_ = LauncherSection::all;
    search_ = {};
    search_length_ = 0U;
    settings_save_ = {};
    model_.set_view(settings_.launcher_view == settings::LauncherView::list
                       ? launcher::View::list : launcher::View::grid);
    invalidate_display();
    return open_root();
}

#if defined(PICOOS_STAGE2_VALIDATION)
const AppSummary* Launcher::resolve_test_fixture(const char* path) {
    catalog_.audit_identities("0:/apps", identity_audit_);
    if (!identity_audit_.complete() || apps_.empty()) return nullptr;
    if (!catalog_.inspect(path,apps_[0])) {
        // Diagnostic apps may live directly under /apps/Diagnostics after the
        // user's launcher reorganization. Keep identity and fixture-seal checks.
        constexpr std::string_view old_root="0:/apps/PicoOS/Diagnostics/";
        const std::string_view requested=path;
        if (!requested.starts_with(old_root)) return nullptr;
        std::array<char,256> relocated{};
        const int length=std::snprintf(relocated.data(),relocated.size(),"0:/apps/Diagnostics/%s",path+old_root.size());
        if (length<0 || static_cast<std::size_t>(length)>=relocated.size() ||
            !catalog_.inspect(relocated.data(),apps_[0])) return nullptr;
    }
    if (!identity_audit_.duplicate(apps_[0].application_id)) return &apps_[0];
    return nullptr;
}
#endif

bool Launcher::scan() {
    if (section_ == LauncherSection::all) {
        catalog_.audit_identities("0:/apps", identity_audit_);
        return load_page(0U,true);
    } else {
        const auto ids = section_ == LauncherSection::favorites
            ? std::span<const settings::ApplicationId>(settings_.favorites).first(
                std::min<std::size_t>(settings_.favorite_count, settings_.favorites.size()))
            : std::span<const settings::ApplicationId>(settings_.recents).first(
                std::min<std::size_t>(settings_.recent_count, settings_.recents.size()));
        listing_ = catalog_.scan_saved("0:/apps", ids, apps_, identity_audit_);
    }
    apply_identity_status();
    sort_entries();
    rebuild_entries();
    return true;
}

void Launcher::apply_identity_status() {
    for (std::size_t index = 0U; index < listing_.app_count; ++index) {
        auto& app = apps_[index];
        if (app.status != PackageSummaryStatus::launchable) continue;
        if (!identity_audit_.complete() || (section_==LauncherSection::all && !page_.complete))
            app.status = PackageSummaryStatus::identity_audit_incomplete;
        else if (identity_audit_.duplicate(app.application_id))
            app.status = PackageSummaryStatus::identity_conflict;
    }
}

bool Launcher::load_page(std::size_t selection, const bool reset) {
    const auto size=model_.page_size();
    const auto fetch=[&](const CatalogKey* anchor,bool reverse) {
        page_=catalog_.scan_page(path_.data(),search_.data(),anchor,reverse,
            std::span(page_keys_).first(size),apps_,folders_,std::span(visible_entries_).first(size));
        loaded_page_size_=size;
    };
    if (reset || loaded_page_size_!=size || page_.count==0U) fetch(nullptr,false);
    selection=page_.total==0U ? 0U : std::min(selection,page_.total-1U);
    // Ordinary adjacent movement needs one bounded scan. Restoring a distant
    // parent selection replays cursors; each scan services the watchdog.
    while (page_.count!=0U && selection<page_.first) {
        const auto first=page_.first;
        fetch(&page_keys_[0],true);
        if (page_.first>=first) break;
    }
    while (page_.count!=0U && selection>=page_.first+page_.count && selection<page_.total) {
        const auto first=page_.first;
        fetch(&page_keys_[page_.count-1U],false);
        if (page_.first<=first) break;
    }
    if (page_.first%size!=0U || (page_.count==0U && page_.total!=0U)) {
        // A changed/unreadable directory must not leave stale row mappings.
        fetch(nullptr,false); selection=0U; page_.complete=false;
    }
    listing_=page_.listing;
    visible_entry_count_=page_.count;
    apply_identity_status();
    model_.set_window(page_.total,page_.first,
        std::span<const launcher::Selection>(visible_entries_).first(page_.count));
    model_.select(selection);
    return page_.complete;
}

void Launcher::sort_entries() {
    std::sort(folders_.begin(), folders_.begin() + static_cast<std::ptrdiff_t>(listing_.folder_count),
              [](const FolderSummary& left, const FolderSummary& right) {
                  return std::strcmp(left.display_name.data(), right.display_name.data()) < 0;
              });
    std::sort(apps_.begin(), apps_.begin() + static_cast<std::ptrdiff_t>(listing_.app_count),
              [](const AppSummary& left, const AppSummary& right) {
                  return std::strcmp(left.display_name.data(), right.display_name.data()) < 0;
              });
}

bool Launcher::matches_search(const char* name) const {
    if (search_length_ == 0U) return true;
    const std::size_t length = std::strlen(name);
    if (length < search_length_) return false;
    for (std::size_t start = 0U; start + search_length_ <= length; ++start) {
        bool match = true;
        for (std::size_t index = 0U; index < search_length_; ++index) {
            const auto left = static_cast<unsigned char>(name[start + index]);
            const auto right = static_cast<unsigned char>(search_[index]);
            const unsigned char folded_left = left >= 'A' && left <= 'Z' ? left + ('a' - 'A') : left;
            const unsigned char folded_right = right >= 'A' && right <= 'Z' ? right + ('a' - 'A') : right;
            if (folded_left != folded_right) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

bool Launcher::app_in_section(const AppSummary& app) const {
    if (section_ == LauncherSection::all) return true;
    const settings::ApplicationId id = app.application_id;
    if (section_ == LauncherSection::favorites) return settings::is_favorite(settings_, id);
    const std::size_t count = std::min<std::size_t>(settings_.recent_count,
                                                    settings::maximum_recents);
    return std::find(settings_.recents.begin(), settings_.recents.begin() + count, id) !=
           settings_.recents.begin() + count;
}

void Launcher::rebuild_entries() {
    if (section_==LauncherSection::all) { static_cast<void>(load_page(0U,true)); return; }
    visible_entry_count_ = 0U;
    if (section_ == LauncherSection::all && std::strcmp(path_.data(), "0:/apps") == 0 &&
        matches_search("Settings")) {
        visible_entries_[visible_entry_count_++] = {launcher::EntryKind::settings, 0U};
    }
    if (section_ == LauncherSection::all) {
        for (std::size_t index = 0U; index < listing_.folder_count &&
             visible_entry_count_ < visible_entries_.size(); ++index) {
            if (matches_search(folders_[index].display_name.data()))
                visible_entries_[visible_entry_count_++] = {launcher::EntryKind::folder, index};
        }
    }
    if (section_ == LauncherSection::recent) {
        const std::size_t recent_count = std::min<std::size_t>(settings_.recent_count,
                                                               settings::maximum_recents);
        for (std::size_t recent = 0U; recent < recent_count &&
             visible_entry_count_ < visible_entries_.size(); ++recent) {
            for (std::size_t app = 0U; app < listing_.app_count; ++app) {
                if (apps_[app].application_id == settings_.recents[recent] &&
                    matches_search(apps_[app].display_name.data())) {
                    visible_entries_[visible_entry_count_++] = {
                        launcher::EntryKind::application, app};
                    break;
                }
            }
        }
    } else {
        for (std::size_t index = 0U; index < listing_.app_count &&
             visible_entry_count_ < visible_entries_.size(); ++index) {
            if (app_in_section(apps_[index]) && matches_search(apps_[index].display_name.data()))
                visible_entries_[visible_entry_count_++] = {
                    launcher::EntryKind::application, index};
        }
    }
    model_.set_entries(std::span<const launcher::Selection>(visible_entries_.data(),
                                                            visible_entry_count_));
    model_.select(0U);
}

void Launcher::set_shortcut_brightness(std::uint8_t value, bool defer_save) {
    if (settings_.lcd_brightness == value) return;
    settings_.lcd_brightness = value;
    if (defer_save) brightness_save_deferred_ = true;
    else persist_settings();
}

void Launcher::finish_deferred_brightness_save() {
    if (brightness_save_deferred_) {
        brightness_save_deferred_ = false;
        persist_settings();
    }
}

void Launcher::persist_settings() {
    settings_save_.changed();
    if (!showing_settings_) flush_settings();
}

void Launcher::flush_settings() {
    static_cast<void>(settings_save_.flush([this] {
        const bool saved = settings_store_ != nullptr && settings_store_->save(settings_);
        std::printf("settings_save=%s sequence=%lu\n", saved ? "ok" : "failed",
                    static_cast<unsigned long>(settings_.sequence));
        return saved;
    }));
}

void Launcher::update_last_selected() {
    const AppSummary* app = selected_app();
    if (app != nullptr) settings_.last_selected = app->application_id;
}

bool Launcher::enter_selected_folder() {
    if (model_.count() == 0U) return false;
    const auto selection = model_.selection(model_.selected());
    if (selection.kind != launcher::EntryKind::folder || depth_ >= parent_selections_.size() ||
        selection.source_index >= listing_.folder_count) return false;
    parent_selections_[depth_] = model_.selected();
    const auto& next = folders_[selection.source_index].path;
    std::copy(next.begin(), next.end(), path_.begin());
    ++depth_;
    static_cast<void>(scan());
    model_.select(0U);
    return true;
}

bool Launcher::leave_folder() {
    if (std::strcmp(path_.data(), "0:/apps") == 0 || depth_ == 0U) return false;
    char* slash = std::strrchr(path_.data(), '/');
    if (slash == nullptr || slash <= path_.data() + 2) return false;
    *slash = '\0';
    --depth_;
    static_cast<void>(scan());
    if (section_==LauncherSection::all) static_cast<void>(load_page(parent_selections_[depth_],false));
    else model_.select(parent_selections_[depth_]);
    return true;
}

LauncherAction Launcher::handle(const hal::KeyEvent& event) {
    if (event.state != hal::KeyState::pressed) return LauncherAction::none;
    if (showing_settings_) return handle_settings(event);
    if (showing_pins_) return handle_pin_manager(event);
    if (showing_details_) {
        if (event.code == raw_tab || event.code == raw_escape) {
            showing_details_ = false;
            return LauncherAction::redraw;
        }
        if (event.code == raw_enter) {
            const AppSummary* app = selected_app();
            return app != nullptr && app->status == PackageSummaryStatus::launchable
                       ? LauncherAction::launch_requested : LauncherAction::none;
        }
        return LauncherAction::none;
    }
    if (event.code == raw_f6) {
        showing_pins_ = true;
        pin_selection_ = 0U;
        pin_source_ = selected_app();
        pin_confirmation_ = false;
        pin_remove_confirmation_ = false;
        pin_message_ = {};
        refresh_pin_slots();
    } else if (event.code == raw_f5) {
        showing_settings_ = true;
        settings_selection_ = 0U;
        settings_error_ = false;
    } else if (event.code == raw_f2) {
        const auto selected=model_.selected();
        const bool list = model_.view() != launcher::View::list;
        model_.set_view(list ? launcher::View::list : launcher::View::grid);
        settings_.launcher_view = list ? settings::LauncherView::list
                                       : settings::LauncherView::grid;
        persist_settings();
        if (section_==LauncherSection::all) static_cast<void>(load_page(selected,true));
        draw_catalog_page();
        return LauncherAction::none;
    } else if (event.code == raw_f3) {
        section_ = section_ == LauncherSection::all ? LauncherSection::favorites
                 : section_ == LauncherSection::favorites ? LauncherSection::recent
                                                          : LauncherSection::all;
        static_cast<void>(scan());
    } else if (event.code == raw_f4) {
        const AppSummary* app = selected_app();
        if (app == nullptr) return LauncherAction::none;
        const bool favorite = !settings::is_favorite(settings_, app->application_id);
        if (settings::set_favorite(settings_, app->application_id, favorite)) {
            persist_settings();
            if (section_ == LauncherSection::favorites) {
                // Removing a favorite changes the list; retain the header and
                // repaint its rows, including the now-empty trailing slot.
                rebuild_entries();
                draw_catalog_page();
            } else {
                // The item stays in place: only its star changed, not its
                // icon, label, selection background or the rest of the page.
                draw_favorite_marker(model_.selected());
                if (settings_save_.failed())
                    draw_launch_status("SETTINGS NOT SAVED - F5 TO RETRY");
            }
            update_last_selected();
        }
        return LauncherAction::none;
    } else if (event.code == raw_left) return move_selection(-1, 0);
    else if (event.code == raw_right) return move_selection(1, 0);
    else if (event.code == raw_up) return move_selection(0, -1);
    else if (event.code == raw_down) return move_selection(0, 1);
    else if (event.code == raw_backspace && search_length_ > 0U) {
        search_[--search_length_] = '\0';
        rebuild_entries();
        draw_catalog_page();
        return LauncherAction::none;
    } else if (event.code == raw_escape && search_length_ > 0U) {
        search_ = {};
        search_length_ = 0U;
        rebuild_entries();
        draw_catalog_page();
        return LauncherAction::none;
    } else if (event.code == raw_escape) {
        if (section_ != LauncherSection::all) {
            section_ = LauncherSection::all;
            static_cast<void>(scan());
            return LauncherAction::redraw;
        }
        return leave_folder() ? LauncherAction::redraw : LauncherAction::none;
    } else if (event.code == raw_tab) {
        if (selected_app() == nullptr) return LauncherAction::none;
        showing_details_ = true;
        return LauncherAction::redraw;
    } else if (event.code == raw_enter) {
        const auto selection = model_.selection(model_.selected());
        if (selection.kind == launcher::EntryKind::settings) {
            showing_settings_ = true;
            settings_selection_ = 0U;
            settings_error_ = false;
            return LauncherAction::redraw;
        }
        if (selection.kind == launcher::EntryKind::folder)
            return enter_selected_folder() ? LauncherAction::redraw : LauncherAction::none;
        const AppSummary* app = selected_app();
        if (app == nullptr) return LauncherAction::none;
        if (app->status != PackageSummaryStatus::launchable) {
            showing_details_ = true;
            return LauncherAction::redraw;
        }
        return LauncherAction::launch_requested;
    } else if (event.code >= 0x20U && event.code <= 0x7eU &&
               search_length_ + 1U < search_.size()) {
        search_[search_length_++] = static_cast<char>(event.code);
        search_[search_length_] = '\0';
        rebuild_entries();
        draw_catalog_page();
        return LauncherAction::none;
    } else {
        return LauncherAction::none;
    }
    update_last_selected();
    return LauncherAction::redraw;
}

LauncherAction Launcher::move_selection(const int horizontal, const int vertical) {
    const auto previous = model_.selected();
    const auto first = model_.first_visible();
    model_.move(horizontal, vertical);
    if (previous == model_.selected()) return LauncherAction::none;
    if (first!=model_.first_visible() && section_==LauncherSection::all)
        static_cast<void>(load_page(model_.selected(),false));
    update_last_selected();
    if (first != model_.first_visible()) { draw_catalog_page(); return LauncherAction::none; }
    draw_entry(previous);
    draw_entry(model_.selected());
    refresh_clock();
    return LauncherAction::none;
}

void Launcher::draw_folder_icon(const int x, const int y, const bool selected) {
    const hal::Color body = selected ? hal::colors::brand_orange : hal::colors::amber;
    display_.fill_rectangle(x + 3, y + 7, 18, 7, body);
    display_.fill_rectangle(x, y + 12, 34, 24, body);
    display_.fill_rectangle(x + 3, y + 15, 28, 18, hal::colors::slate);
}

void Launcher::draw_settings_icon(const int x, const int y, const bool selected) {
    const hal::Color color = selected ? hal::colors::brand_orange : hal::colors::muted;
    display_.fill_rectangle(x + 13, y, 8, 36, color);
    display_.fill_rectangle(x, y + 13, 34, 10, color);
    display_.fill_rectangle(x + 4, y + 4, 26, 28, color);
    display_.fill_rectangle(x + 9, y + 9, 16, 18, hal::colors::slate);
    display_.fill_rectangle(x + 14, y + 14, 6, 8, color);
}

void Launcher::draw_name(const int x, const int y, const char* name,
                         const hal::Color background) {
    std::array<char, 13> shortened{};
    const std::size_t length = std::min<std::size_t>(std::strlen(name), shortened.size() - 1U);
    std::copy_n(name, length, shortened.begin());
    display_.draw_text(x, y, shortened.data(), hal::colors::white, background, 1);
}

void Launcher::draw_entry(const std::size_t index) {
    const std::size_t first = model_.first_visible();
    if (index < first || index >= model_.count() || index - first >= model_.page_size()) return;
    if (model_.selection(index).kind==launcher::EntryKind::none) return;
    const std::size_t local = index - first;
    if (model_.view() == launcher::View::grid) {
        const int x = 12 + static_cast<int>(local % launcher::Model::columns) * 102;
        const int y = 48 + static_cast<int>(local / launcher::Model::columns) * 112;
        const bool selected = index == model_.selected();
        const hal::Color background = selected ? hal::colors::slate : hal::colors::black;
        display_.fill_rectangle(x, y, 92, 98, background);
        const auto entry = model_.selection(index);
        if (entry.kind == launcher::EntryKind::settings) {
            draw_settings_icon(x + 29, y + 15, selected);
            draw_name(x + 8, y + 72, "Settings", background);
            display_.draw_text(x + 8, y + 84, "SYSTEM", hal::colors::muted,
                               background, 1);
        } else if (entry.kind == launcher::EntryKind::folder) {
            draw_folder_icon(x + 29, y + 15, selected);
            draw_name(x + 8, y + 72, folders_[entry.source_index].display_name.data(), background);
        } else {
            const auto& app = apps_[entry.source_index];
            if (app.status != PackageSummaryStatus::invalid) {
                display_.draw_indexed_icon(x + 30, y + 12, app.palette, app.pixels,
                                           app.transparent_index_zero, background);
                if (app.status != PackageSummaryStatus::launchable)
                    display_.draw_text(x + 65, y + 12, "!", hal::colors::red,
                                       background, 2);
            } else {
                draw_invalid_icon(x + 30, y + 12, background);
            }
            draw_name(x + 8, y + 72, app.display_name.data(), background);
            display_.draw_text(x + 8, y + 84, app.version.data(), hal::colors::muted,
                               background, 1);
            draw_favorite_marker(index);
        }
    } else {
        const int y = 45 + static_cast<int>(local) * 30;
        const bool selected = index == model_.selected();
        const hal::Color background = selected ? hal::colors::slate : hal::colors::black;
        display_.fill_rectangle(12, y, 296, 27, background);
        const auto entry = model_.selection(index);
        if (entry.kind == launcher::EntryKind::settings) {
            display_.draw_text(20, y + 8, "*", hal::colors::brand_orange, background, 1);
            display_.draw_text(36, y + 8, "Settings", hal::colors::white, background, 1);
            display_.draw_text(246, y + 8, "SYSTEM", hal::colors::muted, background, 1);
        } else if (entry.kind == launcher::EntryKind::folder) {
            display_.draw_text(20, y + 8, ">", hal::colors::amber, background, 1);
            display_.draw_text(36, y + 8, folders_[entry.source_index].display_name.data(),
                               hal::colors::white, background, 1);
        } else {
            const auto& app = apps_[entry.source_index];
            draw_favorite_marker(index);
            display_.draw_text(36, y + 8, app.display_name.data(),
                               app.status == PackageSummaryStatus::launchable
                                   ? hal::colors::white : hal::colors::red,
                               background, 1);
            display_.draw_text(246, y + 8, app.version.data(), hal::colors::muted,
                               background, 1);
        }
    }

}

void Launcher::draw_favorite_marker(const std::size_t index) {
    const auto first = model_.first_visible();
    if (index < first || index >= model_.count() || index - first >= model_.page_size()) return;
    const auto entry = model_.selection(index);
    if (entry.kind != launcher::EntryKind::application || entry.source_index >= listing_.app_count)
        return;
    const auto local = index - first;
    const bool grid = model_.view() == launcher::View::grid;
    const int x = grid ? 90 + static_cast<int>(local % launcher::Model::columns) * 102 : 20;
    const int y = grid ? 52 + static_cast<int>(local / launcher::Model::columns) * 112
                       : 53 + static_cast<int>(local) * 30;
    display_.draw_text(x, y,
        settings::is_favorite(settings_, apps_[entry.source_index].application_id) ? "*" : " ",
        hal::colors::brand_orange,
        index == model_.selected() ? hal::colors::slate : hal::colors::black, 1);
}

bool Launcher::set_caps_lock(const bool known, const bool enabled) {
    const bool changed = known != caps_lock_known_ || (known && enabled != caps_lock_enabled_);
    caps_lock_known_ = known;
    caps_lock_enabled_ = known && enabled;
    return changed;
}

void Launcher::draw_caps_lock() {
    display_.fill_rectangle(286, 0, 34, 12, hal::colors::black);
    display_.draw_text(290, 2, !caps_lock_known_ ? "CAP?" : caps_lock_enabled_ ? "CAPS" : "abc",
                       caps_lock_known_ && caps_lock_enabled_ ? hal::colors::brand_orange
                                                              : hal::colors::muted,
                       hal::colors::black, 1);
}

void Launcher::draw(const char* status) {
    if (!showing_pins_) pin_view_valid_ = false;
    if (!showing_settings_ || !showing_printers_) printer_view_.invalidate();
    if (!showing_settings_ || !showing_shares_) share_view_.invalidate();
    if (showing_settings_) {
        draw_settings();
        draw_caps_lock();
        return;
    }
    settings_view_.invalidate();
    if (status == nullptr && settings_save_.failed()) status = "SETTINGS NOT SAVED - F5 TO RETRY";
    if (showing_details_) {
        draw_details();
        draw_caps_lock();
        return;
    }
    if (showing_pins_) {
        draw_pin_manager();
        draw_caps_lock();
        return;
    }
    display_.clear(hal::colors::black);
    display_.draw_text(12, 8, "Pic", hal::colors::brand_blue, hal::colors::black, 3);
    display_.draw_text(65, 10, "O", hal::colors::brand_blue_shadow, hal::colors::black, 3);
    display_.draw_text(63, 8, "OS", hal::colors::brand_orange, hal::colors::black, 3);
    display_.draw_text(112, 14, section_ == LauncherSection::favorites ? "FAVORITES"
        : section_ == LauncherSection::recent ? "RECENT" : basename(path_.data()), hal::colors::muted,
                       hal::colors::black, 1);
    display_.draw_text(246, 14, "F6 STORAGE", hal::colors::muted,
                       hal::colors::black, 1);
    draw_catalog_page(status);
    draw_caps_lock();
}

void Launcher::draw_catalog_page(const char* status) {
    if (status==nullptr && settings_save_.failed()) status="SETTINGS NOT SAVED - F5 TO RETRY";
    if (storage_available_ && section_==LauncherSection::all && !page_.complete &&
        (status==nullptr || std::strcmp(status,"VALIDATION TEST FIRMWARE")==0))
        status="CATALOG INCOMPLETE - CHECK SD/LIMIT";
    if (status==nullptr && !identity_audit_.complete()) status="APP ID AUDIT INCOMPLETE";
    if (!catalog_view_valid_ || catalog_drawn_view_!=model_.view())
        display_.fill_rectangle(0,40,320,256,hal::colors::black);
    catalog_view_valid_=true;
    catalog_drawn_view_=model_.view();
    const auto first = model_.first_visible();
    const auto last = std::min(first + model_.page_size(), model_.count());
    for (auto index = first; index < last; ++index) draw_entry(index);
    // Existing rows/tiles repaint their own footprint. Only erase now-empty
    // trailing slots; avoid blanking the whole listing before every page.
    for (auto local=last-first; local<model_.page_size(); ++local) {
        if (model_.view()==launcher::View::grid)
            display_.fill_rectangle(12+static_cast<int>(local%launcher::Model::columns)*102,
                48+static_cast<int>(local/launcher::Model::columns)*112,92,98,hal::colors::black);
        else display_.fill_rectangle(12,45+static_cast<int>(local)*30,296,27,hal::colors::black);
    }

    draw_catalog_status(status);
}

void Launcher::draw_catalog_status(const char* status) {
    if (!storage_available_) status = "SD UNAVAILABLE - AUTO RETRY";
    if (status==nullptr && settings_save_.failed()) status="SETTINGS NOT SAVED - F5 TO RETRY";
    if (status==nullptr && section_==LauncherSection::all && !page_.complete)
        status="CATALOG INCOMPLETE - CHECK SD/LIMIT";
    if (status==nullptr && !identity_audit_.complete()) status="APP ID AUDIT INCOMPLETE";
    std::array<char, 24> page_text{};
    std::snprintf(page_text.data(), page_text.size(), "%u/%u",
                  static_cast<unsigned>(model_.page() + 1U),
                  static_cast<unsigned>(model_.page_count()));
    std::array<char, 64> footer{};
    const char* section = section_ == LauncherSection::all ? "ALL"
                        : section_ == LauncherSection::favorites ? "FAV" : "RECENT";
    if (search_length_ > 0U)
        std::snprintf(footer.data(), footer.size(), "%s '%s' %s", section, search_.data(),
                      page_text.data());
    else
        std::snprintf(footer.data(), footer.size(), "%s %s", section, page_text.data());
    display_.fill_rectangle(12,306,264,8,hal::colors::black);
    display_.draw_text(12, 306, status == nullptr ? footer.data() : status,
                       status == nullptr ? hal::colors::muted : hal::colors::amber,
                       hal::colors::black, 1);
    refresh_clock();
}

void Launcher::draw_launch_status(const char* status) {
    // The clock begins at x=282. Keep this ASCII notice within the footer,
    // including when launching from the details page, without clearing icons.
    std::array<char, 45U> text{};
    if (status != nullptr)
        std::copy_n(status, std::min(std::strlen(status), text.size() - 1U), text.begin());
    display_.fill_rectangle(12, 306, 264, 8, hal::colors::black);
    display_.draw_text(12, 306, text.data(), hal::colors::amber, hal::colors::black, 1);
}

void Launcher::refresh_clock() {
    if (showing_settings_ || showing_details_ || showing_pins_) return;
    CalcWallClock clock{sizeof(CalcWallClock), 0U, 0, 0U, 0};
    if (time_ != nullptr) static_cast<void>(time_->wall_clock(time_->context, &clock));
    const auto clock_text = time::local_hhmm(clock);
    display_.draw_text(282, 306, clock_text.data(), hal::colors::white,
                       hal::colors::black, 1);
}

void Launcher::refresh_pin_slots() {
    pin_view_valid_ = false;
    bool have_pins = false;
    for (std::size_t slot = 0U; slot < pin_slots_.size(); ++slot) {
        pin_slots_[slot] = slot < persistent_slot_count_
            ? inspect_pinned_slot(application_flash_, static_cast<std::uint32_t>(slot), false)
            : PinnedSlotInspection{};
        pin_names_[slot] = {};
        if (pin_slots_[slot].state == PinnedSlotState::valid ||
            pin_slots_[slot].state == PinnedSlotState::rebuild_pending) {
            pin_names_[slot].application_id = pin_slots_[slot].record.application_id;
            have_pins = true;
        }
    }
    if (have_pins) catalog_.resolve_names("0:/apps", pin_names_, identity_audit_);
}

const char* Launcher::pinned_app_name(const PinnedRecord& record) const {
    for (const auto& name : pin_names_) {
        if (name.application_id != record.application_id) continue;
        if (name.status == PackageSummaryStatus::launchable) return name.display_name.data();
        if (name.status == PackageSummaryStatus::identity_conflict) return "DUPLICATE APP ID";
        if (name.status == PackageSummaryStatus::identity_audit_incomplete) return "SCAN INCOMPLETE";
    }
    return "APP NOT FOUND";
}

LauncherAction Launcher::handle_pin_manager(const hal::KeyEvent& event) {
    if (event.code == raw_escape || event.code == raw_f6) {
        if (pin_confirmation_ || pin_remove_confirmation_ ||
            pin_compact_confirmation_) {
            pin_confirmation_ = false;
            pin_remove_confirmation_ = false;
            pin_compact_confirmation_ = false;
            static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(),
                                            "CANCELLED"));
        } else {
            showing_pins_ = false;
            pin_source_ = nullptr;
        }
        return LauncherAction::redraw;
    }
    if (persistent_slot_count_ == 0U) return LauncherAction::none;
    if (event.code == raw_up) {
        if (pin_selection_ > 0U) --pin_selection_;
        pin_message_ = {};
        return LauncherAction::redraw;
    }
    if (event.code == raw_down) {
        if (pin_selection_ + 1U < persistent_slot_count_) ++pin_selection_;
        pin_message_ = {};
        return LauncherAction::redraw;
    }

    if (pin_confirmation_ && event.code == raw_enter) {
        pin_confirmation_ = false;
        if (pin_source_ == nullptr) return LauncherAction::redraw;
        MaintenanceProgress progress(display_, "PIN WORKING");
        const auto started = time_us_64();
        std::printf("pin begin slot=%u path=%s\n",
            static_cast<unsigned>(pin_selection_), pin_source_->path.data());
        Loader loader;
        const PinResult result = loader.pin(pin_source_->path.data(),
                                            static_cast<std::uint32_t>(pin_selection_),
                                            application_flash_, CALC_ABI_VERSION,
                                            progress.callback());
        std::printf("pin result=%u store=%u elapsed_ms=%lu\n",
            static_cast<unsigned>(result.status), static_cast<unsigned>(result.store_result),
            static_cast<unsigned long>((time_us_64() - started) / 1000U));
        const char* message = result.status == PinStatus::ready
            ? (result.store_result == PinnedStoreResult::reused ? "ALREADY CURRENT"
                                                                : "PIN INSTALLED")
            : result.store_result == PinnedStoreResult::no_space ? "NEEDS CONTIGUOUS FLASH SPACE"
            : result.status == PinStatus::unsupported_package ? "PACKAGE CANNOT BE PINNED"
            : result.status == PinStatus::package_error ? "PACKAGE VALIDATION FAILED"
                                                        : "FLASH INSTALL FAILED";
        static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(), "%s",
                                        message));
        refresh_pin_slots();
        return LauncherAction::redraw;
    }
    if (pin_remove_confirmation_ && event.code == raw_enter) {
        pin_remove_confirmation_ = false;
        Loader loader;
        const PinnedStoreResult result = loader.unpin(
            static_cast<std::uint32_t>(pin_selection_), application_flash_);
        const char* message = result == PinnedStoreResult::removed ? "PIN REMOVED"
                            : result == PinnedStoreResult::empty ? "SLOT ALREADY EMPTY"
                                                                : "FLASH UPDATE FAILED";
        static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(), "%s",
                                        message));
        refresh_pin_slots();
        return LauncherAction::redraw;
    }
    if (pin_compact_confirmation_ && event.code == raw_enter) {
        pin_compact_confirmation_ = false;
        MaintenanceProgress progress(display_, "DEFRAG WORKING");
        std::printf("defrag begin\n");
        Loader loader;
        const CompactResult result = loader.compact_pins(
            "0:/apps", application_flash_, CALC_ABI_VERSION, progress.callback());
        std::printf("defrag result=%u completed=%u total=%u failed_slot=%u\n",
            static_cast<unsigned>(result.status), static_cast<unsigned>(result.completed),
            static_cast<unsigned>(result.total), static_cast<unsigned>(result.failed_slot));
        const char* message = result.status == CompactStatus::compacted
            ? "DEFRAGMENT COMPLETE"
            : result.status == CompactStatus::already_compact ? "ALREADY COMPACT"
            : result.status == CompactStatus::no_pins ? "NO PINNED APPS"
            : result.status == CompactStatus::preflight_failed
                ? "SOURCE PACKAGE MISSING/AMBIGUOUS"
            : result.status == CompactStatus::no_space ? "PIN SET DOES NOT FIT"
            : result.completed != 0U ? "PARTIAL REBUILD - RUN AGAIN"
                                     : "DEFRAGMENT FAILED SAFELY";
        static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(),
                                        "%s", message));
        refresh_pin_slots();
        return LauncherAction::redraw;
    }
    if (pin_confirmation_ || pin_remove_confirmation_ ||
        pin_compact_confirmation_) {
        return LauncherAction::none;
    }

    if (event.code == raw_enter) {
        if (!persistent_mutation_enabled_) {
            static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(),
                                            "LOCKED UNTIL HARDWARE TEST"));
        } else if (pin_source_ == nullptr ||
                   pin_source_->status != PackageSummaryStatus::launchable) {
            static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(),
                                            "SELECT A VALID APP FIRST"));
        } else {
            pin_confirmation_ = true;
            pin_message_ = {};
        }
        return LauncherAction::redraw;
    }
    if (event.code == raw_f2) {
        if (!persistent_mutation_enabled_) {
            static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(),
                                            "LOCKED UNTIL HARDWARE TEST"));
        } else if (pin_slots_[pin_selection_].state != PinnedSlotState::valid &&
                   pin_slots_[pin_selection_].state !=
                       PinnedSlotState::rebuild_pending) {
            static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(),
                                            "SLOT IS EMPTY"));
        } else {
            pin_remove_confirmation_ = true;
            pin_message_ = {};
        }
        return LauncherAction::redraw;
    }
    if (event.code == raw_f3) {
        if (!persistent_mutation_enabled_) {
            static_cast<void>(std::snprintf(pin_message_.data(), pin_message_.size(),
                                            "LOCKED UNTIL HARDWARE TEST"));
        } else {
            pin_compact_confirmation_ = true;
            pin_message_ = {};
        }
        return LauncherAction::redraw;
    }
    return LauncherAction::none;
}

void Launcher::draw_pin_manager() {
    const bool full = !pin_view_valid_;
    if (full) {
        display_.clear(hal::colors::black);
        display_.draw_text(14, 10, "APP STORAGE", hal::colors::brand_blue,
                           hal::colors::black, 2);
    }
    if (persistent_slot_count_ == 0U) {
        display_.draw_text(18, 72, "NO PERSISTENT APP SLOTS", hal::colors::amber,
                           hal::colors::black, 1);
        display_.draw_text(18, 102, "STANDARD PICO 2 W", hal::colors::white,
                           hal::colors::black, 1);
        display_.draw_text(18, 142, "APPS STILL RUN FROM SRAM", hal::colors::muted,
                           hal::colors::black, 1);
        display_.draw_text(18, 164, "OR THE TRANSIENT XIP CACHE", hal::colors::muted,
                           hal::colors::black, 1);
        display_.draw_text(18, 286, "F6/ESC: CLOSE", hal::colors::muted,
                           hal::colors::black, 1);
        return;
    }

    std::array<char, 48> source{};
    std::snprintf(source.data(), source.size(), "SOURCE  %.24s",
                  pin_source_ == nullptr ? "NO APP SELECTED"
                                         : pin_source_->display_name.data());
    if (full) display_.draw_text(18, 42, source.data(), hal::colors::white,
                                hal::colors::black, 1);
    const std::size_t first_slot = (pin_selection_ / pin_page_size) * pin_page_size;
    const bool page_changed = full || pin_drawn_selection_ / pin_page_size !=
                                       pin_selection_ / pin_page_size;
    if (!full && page_changed) display_.fill_rectangle(12, 66, 296, 156, hal::colors::black);
    const std::size_t final_slot = std::min(first_slot + pin_page_size,
                                            persistent_slot_count_);
    for (std::size_t slot = first_slot; slot < final_slot; ++slot) {
        if (!page_changed && slot != pin_drawn_selection_ && slot != pin_selection_) continue;
        if (!page_changed && pin_drawn_selection_ == pin_selection_) continue;
        const int y = 66 + static_cast<int>(slot - first_slot) * 39;
        const bool selected = slot == pin_selection_;
        const hal::Color background = selected ? hal::colors::slate : hal::colors::black;
        display_.fill_rectangle(12, y, 296, 32, background);
        const auto& inspection = pin_slots_[slot];
        const char* state = inspection.state == PinnedSlotState::valid
            ? pinned_app_name(inspection.record)
            : inspection.state == PinnedSlotState::rebuild_pending
                ? "DEFRAG PENDING"
            : inspection.state == PinnedSlotState::empty ? "EMPTY"
            : inspection.state == PinnedSlotState::invalid ? "INVALID - REFRESH"
                                                           : "UNAVAILABLE";
        std::array<char, 64> line{};
        if (inspection.state == PinnedSlotState::valid) {
            std::snprintf(line.data(), line.size(), "SLOT %u  %.24s  %uK",
                          static_cast<unsigned>(slot + 1U), state,
                          static_cast<unsigned>(inspection.record.block_count * 64U));
        } else {
            std::snprintf(line.data(), line.size(), "SLOT %u  %.32s",
                          static_cast<unsigned>(slot + 1U), state);
        }
        display_.draw_text(20, y + 9, line.data(),
                           inspection.state == PinnedSlotState::invalid
                               ? hal::colors::red : hal::colors::white,
                           background, 1);
    }

    std::array<char, 48> page{};
    const std::size_t page_count =
        (persistent_slot_count_ + pin_page_size - 1U) / pin_page_size;
    std::snprintf(page.data(), page.size(), "%u/%u %u APP SLOTS",
                  static_cast<unsigned>(pin_selection_ / pin_page_size + 1U),
                  static_cast<unsigned>(page_count),
                  static_cast<unsigned>(persistent_slot_count_));
    if (page_changed) {
        display_.fill_rectangle(224, 42, 96, 8, hal::colors::black);
        display_.draw_text(224, 42, page.data(), hal::colors::muted,
                           hal::colors::black, 1);
    }

    const auto confirmation = static_cast<std::uint8_t>(pin_confirmation_ ? 1 :
        pin_remove_confirmation_ ? 2 : pin_compact_confirmation_ ? 3 : 0);
    const bool footer_changed = full || confirmation != pin_drawn_confirmation_ ||
                               pin_message_ != pin_drawn_message_;
    pin_view_valid_ = true;
    pin_drawn_selection_ = pin_selection_;
    pin_drawn_confirmation_ = confirmation;
    pin_drawn_message_ = pin_message_;
    if (!footer_changed) return;
    if (!full) display_.fill_rectangle(12, 224, 308, 80, hal::colors::black);

    if (pin_confirmation_) {
        display_.draw_text(18, 230, "REPLACE SLOT WITH SOURCE APP?",
                           hal::colors::brand_orange, hal::colors::black, 1);
        display_.draw_text(18, 250, "ENTER: CONFIRM  ESC: CANCEL",
                           hal::colors::muted, hal::colors::black, 1);
    } else if (pin_remove_confirmation_) {
        display_.draw_text(18, 230, "REMOVE THIS PERSISTENT PIN?",
                           hal::colors::brand_orange, hal::colors::black, 1);
        display_.draw_text(18, 250, "ENTER: CONFIRM  ESC: CANCEL",
                           hal::colors::muted, hal::colors::black, 1);
    } else if (pin_compact_confirmation_) {
        display_.draw_text(18, 230, "DEFRAGMENT ALL PINNED APPS?",
                           hal::colors::brand_orange, hal::colors::black, 1);
        display_.draw_text(18, 250, "USES EXACT SD SOURCES; ENTER/ESC",
                           hal::colors::muted, hal::colors::black, 1);
    } else {
        display_.draw_text(18, 230, "ENTER: PIN  F2: UNPIN  F3: DEFRAG",
                           hal::colors::muted, hal::colors::black, 1);
        display_.draw_text(18, 250, "ARROWS: SLOT  F6/ESC: CLOSE",
                           hal::colors::muted, hal::colors::black, 1);
    }
    if (!persistent_mutation_enabled_ && pin_message_[0] == '\0') {
        display_.draw_text(18, 282, "WRITES LOCKED UNTIL HARDWARE TEST",
                           hal::colors::amber, hal::colors::black, 1);
    } else if (pin_message_[0] != '\0') {
        display_.draw_text(18, 282, pin_message_.data(),
                           hal::colors::amber, hal::colors::black, 1);
    }
}

void Launcher::begin_datetime_edit() {
    CalcWallClock clock{sizeof(CalcWallClock), 0U, 0, 0U, 0};
    if (time_->wall_clock(time_->context, &clock) == CALC_OK) {
        datetime_edit_ = time::local_datetime(clock);
    } else {
        constexpr char initial[] = "2025-01-01 12:00";
        std::copy(std::begin(initial), std::end(initial), datetime_edit_.begin());
    }
    editing_datetime_ = true;
    datetime_digit_ = 0U;
    settings_error_ = false;
}

LauncherAction Launcher::handle_settings(const hal::KeyEvent& event) {
    if(ethernet_settings_){
        const bool printable=input::is_printable(event.code);
        const CalcInputEvent translated{sizeof(CalcInputEvent),
            printable?CALC_INPUT_EVENT_TEXT:CALC_INPUT_EVENT_KEY_DOWN,
            input::mapped_key(event.code),event.modifiers,printable?event.code:0U,event.timestamp_microseconds};
        const auto action=ethernet_settings_->handle(translated);
        if(action==network::IpEditor::Action::cancel){ethernet_settings_.reset();settings_view_.invalidate();}
        else if(action==network::IpEditor::Action::accept){
            const auto result=ethernet_backend_.save(ethernet_backend_.context,ethernet_settings_->value());
            if(result==CALC_OK){ethernet_settings_.reset();settings_view_.invalidate();}
            else ethernet_settings_->message("SAVE/APPLY FAILED; CHECK SD OR MODULE");
        }
        return LauncherAction::redraw;
    }
    if(wifi_settings_){
        const bool printable=input::is_printable(event.code);
        const CalcInputEvent translated{sizeof(CalcInputEvent),
            printable ? CALC_INPUT_EVENT_TEXT : CALC_INPUT_EVENT_KEY_DOWN,
            input::mapped_key(event.code),event.modifiers,printable?event.code:0U,event.timestamp_microseconds};
        if(wifi_settings_->handle(translated)){wifi_settings_.reset();settings_view_.invalidate();}
        return LauncherAction::redraw;
    }
    if (showing_printers_) return handle_printer_settings(event);
    if (showing_shares_) return handle_share_settings(event);
    if (showing_bluetooth_) return handle_bluetooth_settings(event);
    if (showing_update_) {
#ifdef PICOOS_OTA
        if (event.code == raw_f3 && !staged_confirm_) {
            controller_target_ = !controller_target_;
            refresh_update();
            return LauncherAction::redraw;
        }
        if (event.code == raw_f2 && !staged_confirm_) {
            preview_channel_ = !preview_channel_;
            return LauncherAction::redraw;
        }
        if ((event.code == 0x81U || (event.code == raw_enter && !staged_ready_)) && !staged_confirm_) {
            return LauncherAction::check_update;
        }
        if (event.code == raw_escape && staged_confirm_) {
            staged_confirm_=false;
            return LauncherAction::redraw;
        }
        if (event.code == raw_enter && staged_ready_) {
            if (!staged_confirm_) staged_confirm_=true;
            else if (controller_target_ ? picoos::ota::arm_controller(controller_build_,staged_sequence_) : picoos::ota::arm(staged_sequence_)) {
                watchdog_reboot(0,0,10);
                for (;;) tight_loop_contents();
            } else {
                staged_confirm_=staged_ready_=false;
                staged_status_="FAILED TO STAGE UPDATE";
            }
            return LauncherAction::redraw;
        }
#endif
        if (event.code == raw_escape || event.code == raw_enter ||
            event.code == raw_f5) {
            showing_update_ = false;
            return LauncherAction::redraw;
        }
        return LauncherAction::none;
    }
    if (editing_datetime_) {
        if (event.code == raw_escape) {
            editing_datetime_ = false;
            settings_error_ = false;
        } else if (event.code == raw_backspace) {
            if (datetime_digit_ > 0U) --datetime_digit_;
        } else if (event.code >= '0' && event.code <= '9' &&
                   datetime_digit_ < datetime_positions.size()) {
            datetime_edit_[datetime_positions[datetime_digit_++]] = static_cast<char>(event.code);
        } else if (event.code == raw_enter) {
            std::int64_t seconds{};
            if (time::parse_local_datetime(datetime_edit_.data(), settings_.utc_offset_minutes,
                                           seconds) &&
                wall_clock_.set_manual(seconds, 0U, settings_.utc_offset_minutes) == CALC_OK) {
                settings_.manual_unix_seconds = seconds;
                settings_.manual_time_configured = true;
                editing_datetime_ = false;
                settings_error_ = false;
                persist_settings();
            } else {
                settings_error_ = true;
            }
        }
        return LauncherAction::redraw;
    }
    if (appending_seconds_ && (event.code == raw_enter || event.code == raw_escape ||
        event.code == raw_f5 || event.code == raw_up || event.code == raw_down)) {
        settings_.standby_seconds = draft_seconds_;
        appending_seconds_ = false;
        persist_settings();
    }
    if (event.code == raw_escape || event.code == raw_f5) {
        flush_settings();
        showing_settings_ = false;
        settings_error_ = false;
        return LauncherAction::redraw;
    }
    if (event.code == raw_up) {
        settings_selection_ = settings_selection_ == 0U ? settings_item_count - 1U : settings_selection_ - 1U;
        return LauncherAction::redraw;
    }
    if (event.code == raw_down) {
        settings_selection_ = (settings_selection_ + 1U) % settings_item_count;
        return LauncherAction::redraw;
    }
    const int direction = event.code == raw_left ? -1 : event.code == raw_right ? 1 : 0;
    const auto selected_setting = settings_menu::rows[settings_selection_].item;
    if (selected_setting == Setting::standby_after) {
        if (!appending_seconds_) draft_seconds_ = settings_.standby_seconds;
        if (!settings_menu::edit_seconds(draft_seconds_, appending_seconds_,
                event.code == raw_backspace ? 8U : event.code)) return LauncherAction::none;
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::launcher_view && (direction != 0 || event.code == raw_enter)) {
        const auto selected=model_.selected();
        const bool list = settings_.launcher_view != settings::LauncherView::list;
        settings_.launcher_view = list ? settings::LauncherView::list : settings::LauncherView::grid;
        model_.set_view(list ? launcher::View::list : launcher::View::grid);
        if (section_==LauncherSection::all) static_cast<void>(load_page(selected,true));
        persist_settings();
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::kb_brightness && direction != 0) {
        const int value = std::clamp(static_cast<int>(settings_.brightness) + direction * 16,
                                     16, 255);
        if (value == settings_.brightness) return LauncherAction::none;
        settings_.brightness = static_cast<std::uint8_t>(value);
        persist_settings();
        return LauncherAction::settings_changed;
    }
    if (selected_setting == Setting::dim_kb_after && direction != 0) {
        const int candidate = static_cast<int>(settings_.dim_timeout_seconds) + direction * 15;
        const auto value = static_cast<std::uint16_t>(std::clamp(
            candidate, static_cast<int>(settings::minimum_dim_timeout_seconds),
            static_cast<int>(settings::maximum_dim_timeout_seconds)));
        if (value == settings_.dim_timeout_seconds) return LauncherAction::none;
        settings_.dim_timeout_seconds = value;
        persist_settings();
        return LauncherAction::settings_changed;
    }
    if (selected_setting == Setting::utc_offset && direction != 0) {
        const std::int32_t candidate = settings_.utc_offset_minutes +
                                       static_cast<std::int32_t>(direction * 30);
        const auto offset=std::clamp<std::int32_t>(candidate, -14 * 60, 14 * 60);
        if (offset==settings_.utc_offset_minutes) return LauncherAction::none;
        settings_.utc_offset_minutes=offset;
        static_cast<void>(wall_clock_.set_utc_offset(settings_.utc_offset_minutes));
        persist_settings();
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::date_time && event.code == raw_enter) {
        begin_datetime_edit();
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::shutdown && event.code == raw_enter) return LauncherAction::shutdown_requested;
    if (selected_setting == Setting::clear_recents && event.code == raw_enter) {
        settings::clear_recents(settings_);
        persist_settings();
        if (section_ == LauncherSection::recent) rebuild_entries();
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::printers && event.code == raw_enter) {
        showing_printers_ = true;
        printer_controller_.begin();
        printer_status_ = {};
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::file_shares && event.code == raw_enter) {
        showing_shares_ = true;
        share_controller_.begin();
        share_status_ = {};
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::bluetooth && event.code == raw_enter) {
        const bluetooth::Manager::Lock lock(bluetooth_manager_);
        if(bluetooth_manager_.enabled())static_cast<void>(bluetooth_manager_.request_radio());
        showing_bluetooth_ = true;
        if(bluetooth_view_)bluetooth_view_->invalidate();
        showing_bluetooth_scan_ = false;
        bluetooth_forget_target_={};
        bluetooth_forget_deadline_=0;
        bluetooth_controller_.begin(calc::bluetooth::Profile::none);
        bluetooth_status_ = {};
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::update_status && event.code == raw_enter) {
#ifdef PICOOS_OTA
        refresh_update();
#endif
        showing_update_ = true;
        return LauncherAction::redraw;
    }
    if(selected_setting == Setting::wifi && event.code==raw_enter && !network_worker_.busy()){
        wifi_settings_.reset(new(std::nothrow) wifi::Settings(wifi_backend_));
        return LauncherAction::redraw;
    }
    if(selected_setting == Setting::ethernet && event.code==raw_enter && !network_worker_.busy() && ethernet_backend_.settings){
        ethernet_settings_.reset(new(std::nothrow) network::IpEditor(*ethernet_backend_.settings,"ETHERNET IP SETTINGS",ethernet_backend_));
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::accessory_mode && (direction != 0 || event.code == raw_enter)) {
        settings_.gpio_header = !settings_.gpio_header;
        persist_settings();
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::tcp_route && (direction != 0 || event.code == raw_enter)) {
        settings_.tcp_route = settings::next_tcp_route(settings_.tcp_route, direction);
        persist_settings();
        return LauncherAction::redraw;
    }
    if (selected_setting == Setting::lcd_brightness && direction != 0) {
        const auto value = settings::adjust_lcd_brightness(settings_.lcd_brightness, direction);
        if (value == settings_.lcd_brightness) return LauncherAction::none;
        settings_.lcd_brightness = value;
        persist_settings();
        return LauncherAction::settings_changed;
    }
    return LauncherAction::none;
}

void Launcher::finish_bluetooth_forget() {
    using Result=bluetooth::Manager::ForgetResult;
    const char* message="BLUETOOTH WAKE TIMED OUT";
    if(time_us_64()<bluetooth_forget_deadline_){
        switch(bluetooth_manager_.forget(bluetooth_forget_target_)){
        case Result::waking:
            std::snprintf(bluetooth_status_.data(),bluetooth_status_.size(),"WAKING BLUETOOTH - ESC TO CANCEL");
            return;
        case Result::removed: message="DEVICE FORGOTTEN";break;
        case Result::busy: message="BLUETOOTH BUSY - CLOSE CONNECTION";break;
        case Result::unavailable: message="BLUETOOTH UNAVAILABLE";break;
        case Result::stale: message="DEVICE NO LONGER LISTED";break;
        case Result::storage_error: message="COULD NOT CLEAR SAVED BOND";break;
        }
    }
    bluetooth_forget_deadline_=0;
    bluetooth_forget_target_={};
    bluetooth_controller_.refresh_saved();
    std::snprintf(bluetooth_status_.data(),bluetooth_status_.size(),"%s",message);
}

LauncherAction Launcher::handle_bluetooth_settings(const hal::KeyEvent& event) {
    using Activity = bluetooth::Manager::Activity;
    const bluetooth::Manager::Lock lock(bluetooth_manager_);
    const auto activity = bluetooth_manager_.activity();
    const auto page = bluetooth_controller_.page();
    auto& model = bluetooth_manager_.model();
    const auto key = event.code == raw_f5 ? static_cast<std::uint32_t>(CALC_KEY_BACK)
                                          : settings_key(event.code);
    if(bluetooth_forget_target_){
        if(key==CALC_KEY_BACK){
            bluetooth_forget_target_={};
            bluetooth_forget_deadline_=0;
            bluetooth_status_={};
        }else if(key==CALC_KEY_CONFIRM && !bluetooth_forget_deadline_){
            bluetooth_forget_deadline_=time_us_64()+5'000'000U;
            finish_bluetooth_forget();
        }else return LauncherAction::none;
        return LauncherAction::redraw;
    }
    if(!showing_bluetooth_scan_ && page==calc::bluetooth::ui::Page::targets && event.code==raw_f6){
        if(bluetooth_manager_.set_enabled(!settings_.bluetooth_enabled)){
            settings_.bluetooth_enabled=bluetooth_manager_.enabled();settings_save_.changed();
            bluetooth_status_={};return LauncherAction::settings_changed;
        }
        std::snprintf(bluetooth_status_.data(),bluetooth_status_.size(),"BLUETOOTH BUSY OR UNAVAILABLE");
        return LauncherAction::redraw;
    }
    if(!showing_bluetooth_scan_ && page==calc::bluetooth::ui::Page::targets && event.code==0x81U){
        if(bluetooth_pair_host_ && bluetooth_pair_host_(bluetooth_host_context_)){
            showing_bluetooth_scan_=true;bluetooth_status_={};
        }else std::snprintf(bluetooth_status_.data(),bluetooth_status_.size(),"ENABLE BLUETOOTH FIRST / RADIO BUSY");
        return LauncherAction::redraw;
    }
    if (showing_bluetooth_scan_) {
        if (key == CALC_KEY_BACK) {
            if(bluetooth_cancel_host_)bluetooth_cancel_host_(bluetooth_host_context_);
            bluetooth_manager_.cancel();
            showing_bluetooth_scan_ = false;
            bluetooth_status_ = {};
            return LauncherAction::redraw;
        }
        if (activity == Activity::confirm_code && key == CALC_KEY_CONFIRM) {
            static_cast<void>(bluetooth_manager_.confirm());
            return LauncherAction::redraw;
        }
        if (activity == Activity::connecting || activity == Activity::pairing ||
            activity == Activity::confirm_code || activity == Activity::closing)
            return LauncherAction::none;
        std::size_t selected{};
        for (std::size_t row = 0U; row < model.scan_count(); ++row) {
            if (model.scan_row_at(row)->handle == bluetooth_scan_selection_) {
                selected = row;
                break;
            }
        }
        if (key == CALC_KEY_UP || key == CALC_KEY_DOWN) {
            if (key == CALC_KEY_UP && selected > 0U) --selected;
            if (key == CALC_KEY_DOWN && selected + 1U < model.scan_count()) ++selected;
            if (const auto* row = model.scan_row_at(selected))
                bluetooth_scan_selection_ = row->handle;
            bluetooth_status_ = {};
            return LauncherAction::redraw;
        }
        if (key == CALC_KEY_CONFIRM) {
            const auto* row = model.scan_row(bluetooth_scan_selection_);
            const char* message = row == nullptr ? "SELECT A DEVICE FIRST" :
                row->transports == calc::bluetooth::Transport::classic
                    ? "CLASSIC PAIRING IS PENDING" :
                bluetooth_manager_.pair(row->handle) ? "" : "COULD NOT START PAIRING";
            std::snprintf(bluetooth_status_.data(), bluetooth_status_.size(), "%s", message);
            return LauncherAction::redraw;
        }
        if (event.code != raw_f2) return LauncherAction::none;
    }
    if (page == calc::bluetooth::ui::Page::targets && event.code == raw_f2 &&
        bluetooth_manager_.enabled()) {
        if (bluetooth_manager_.start_scan()) {
            showing_bluetooth_scan_ = true;
            bluetooth_scan_selection_ = {};
            bluetooth_status_ = {};
        } else {
            std::snprintf(bluetooth_status_.data(), bluetooth_status_.size(), "RADIO BUSY OR OFF");
        }
        return LauncherAction::redraw;
    }
    if (page == calc::bluetooth::ui::Page::targets && bluetooth_manager_.enabled()) {
        if (event.code == raw_f3 && bluetooth_controller_.begin_rename()) {
            bluetooth_status_ = {};
            return LauncherAction::redraw;
        }
        if (event.code == raw_f4 && bluetooth_controller_.selected_target() != nullptr) {
            const auto* peer=bluetooth_controller_.selected_target();
            bluetooth_forget_target_=peer->handle;
            std::snprintf(bluetooth_status_.data(), bluetooth_status_.size(),
                          "FORGET %.26s?  ENTER: YES  ESC: CANCEL",peer->display_name().data());
            return LauncherAction::redraw;
        }
    }
    calc::bluetooth::ui::EventResult result{};
    std::array<char, calc::bluetooth::maximum_name_bytes + 1U> previous_alias{};
    if (const auto* peer = bluetooth_controller_.prompted_peer())
        previous_alias = peer->alias;
    if (event.code >= 0x20U && event.code <= 0x7eU &&
        bluetooth_controller_.page() == calc::bluetooth::ui::Page::alias_edit) {
        result = bluetooth_controller_.handle_text(event.code);
    } else {
        if (key == CALC_KEY_NONE) return LauncherAction::none;
        result = bluetooth_controller_.handle_key(key);
    }
    if (result.action == calc::bluetooth::ui::Action::leave) {
        showing_bluetooth_ = false;
        bluetooth_view_.reset();
        bluetooth_status_ = {};
        return LauncherAction::redraw;
    }
    if (result.action == calc::bluetooth::ui::Action::target_selected) {
        const auto* peer = bluetooth_controller_.selected_target();
        if (peer != nullptr)
            std::snprintf(bluetooth_status_.data(), bluetooth_status_.size(),
                          "SELECTED %.48s", peer->display_name().data());
    } else if (result.action == calc::bluetooth::ui::Action::alias_saved) {
        const bool stored = bluetooth_manager_.persist_alias(result.peer);
        if (!stored)
            static_cast<void>(model.set_peer_alias(result.peer, previous_alias.data()));
        std::snprintf(bluetooth_status_.data(), bluetooth_status_.size(), "%s",
                      stored ? "ALIAS SAVED" : "ALIAS COULD NOT BE STORED");
    } else if (result.result == calc::bluetooth::Result::invalid_name) {
        std::snprintf(bluetooth_status_.data(), bluetooth_status_.size(),
                      "ENTER AN ALIAS");
    } else if (result.result == calc::bluetooth::Result::capacity) {
        std::snprintf(bluetooth_status_.data(), bluetooth_status_.size(),
                      "ALIAS IS TOO LONG");
    } else if (result.result != calc::bluetooth::Result::ok) {
        std::snprintf(bluetooth_status_.data(), bluetooth_status_.size(),
                      "BLUETOOTH ACTION FAILED");
    } else if (result.action == calc::bluetooth::ui::Action::redraw) {
        bluetooth_status_ = {};
    }
    return result.action == calc::bluetooth::ui::Action::ignored
               ? LauncherAction::none : LauncherAction::redraw;
}

LauncherAction Launcher::handle_printer_settings(const hal::KeyEvent& event) {
    if (network_job_ == NetworkJob::printer_scan) {
        if (event.code != raw_escape && event.code != raw_f5) return LauncherAction::none;
        network_worker_.cancel();
        std::snprintf(printer_status_.data(), printer_status_.size(), "CANCELLING SCAN...");
        return LauncherAction::redraw;
    }
    if (event.code == raw_f5) {
        showing_printers_ = false;
        printer_status_ = {};
        return LauncherAction::redraw;
    }
    const std::uint32_t key = settings_key(event.code);
    if (key == CALC_KEY_NONE) return LauncherAction::none;
    const print::ui::EventResult result = printer_controller_.handle(key);
    if (result.action == print::ui::Action::leave) {
        showing_printers_ = false;
        printer_status_ = {};
        return LauncherAction::redraw;
    }
    if (result.action == print::ui::Action::request_scan) {
        if (printer_discovery_ == nullptr) {
            std::snprintf(printer_status_.data(), printer_status_.size(),
                          "DEVICE DISCOVERY NOT ENABLED");
        } else {
            const auto started = network_worker_.start(
                [](void* context, const std::atomic_bool& cancelled) {
                    return static_cast<WifiPrinterDiscovery*>(context)->scan(cancelled);
                }, printer_discovery_);
            if (started == CALC_OK) network_job_ = NetworkJob::printer_scan;
            std::snprintf(printer_status_.data(), printer_status_.size(), "%s",
                          started == CALC_OK ? "SCANNING WI-FI... ESC CANCEL"
                                             : "COULD NOT START SCAN");
        }
    } else if (result.result == CALC_ERROR_IO) {
        std::snprintf(printer_status_.data(), printer_status_.size(),
                      "COULD NOT SAVE CHANGE");
    } else if (result.result != CALC_OK) {
        std::snprintf(printer_status_.data(), printer_status_.size(),
                      "PRINTER SETTING FAILED");
    } else if (result.action == print::ui::Action::redraw) {
        printer_status_ = {};
    }
    return result.action == print::ui::Action::ignored
               ? LauncherAction::none : LauncherAction::redraw;
}

LauncherAction Launcher::handle_share_settings(const hal::KeyEvent& event) {
    if (network_job_ == NetworkJob::share_test) {
        if (event.code != raw_escape && event.code != raw_f5) return LauncherAction::none;
        network_worker_.cancel();
        std::snprintf(share_status_.data(), share_status_.size(), "CANCELLING SMB TEST...");
        return LauncherAction::redraw;
    }
    if (event.code == raw_f5) {
        showing_shares_ = false;
        share_status_ = {};
        return LauncherAction::redraw;
    }
    shares::ui::EventResult result{};
    if (event.code >= 0x20U && event.code <= 0x7eU &&
        share_controller_.page() == shares::ui::Page::edit &&
        share_controller_.selected_row() < shares::ui::editable_field_count) {
        result = share_controller_.handle_text(event.code);
    } else {
        const std::uint32_t key = settings_key(event.code);
        if (key == CALC_KEY_NONE) return LauncherAction::none;
        result = share_controller_.handle_key(key);
    }
    if (result.action == shares::ui::Action::leave) {
        showing_shares_ = false;
        share_status_ = {};
        return LauncherAction::redraw;
    }
    if (result.action == shares::ui::Action::request_test) {
        const shares::Profile* profile = share_controller_.selected_profile();
        if (profile == nullptr) {
            std::snprintf(share_status_.data(), share_status_.size(),
                          "SHARE PROFILE IS NOT AVAILABLE");
        } else if (smb_client_ == nullptr) {
            std::snprintf(share_status_.data(), share_status_.size(),
                          "SMB CONNECTION TEST NOT ENABLED");
        } else if (!smb_client_->available()) {
            std::snprintf(share_status_.data(), share_status_.size(),
                          "WI-FI IS NOT CONNECTED");
        } else {
            test_profile_ = *profile;
            const auto started = network_worker_.start(
                [](void* context, const std::atomic_bool& cancelled) {
                    auto& launcher = *static_cast<Launcher*>(context);
                    return launcher.smb_client_->test(launcher.test_profile_, cancelled);
                }, this);
            if (started == CALC_OK) network_job_ = NetworkJob::share_test;
            else test_profile_ = {};
            std::snprintf(share_status_.data(), share_status_.size(), "%s",
                          started == CALC_OK ? "TESTING SMB... ESC CANCEL"
                                             : "COULD NOT START SMB TEST");
        }
    } else if (result.result == CALC_ERROR_INVALID_ARGUMENT) {
        const auto message=shares::validation_message(shares::validate(share_controller_.draft()));
        std::snprintf(share_status_.data(), share_status_.size(),
                      "%.*s", static_cast<int>(message.size()), message.data());
    } else if (result.result == CALC_ERROR_ALREADY_EXISTS) {
        std::snprintf(share_status_.data(), share_status_.size(),
                      "SERVER/SHARE ALREADY SAVED");
    } else if (result.result == CALC_ERROR_NO_SPACE) {
        std::snprintf(share_status_.data(), share_status_.size(),
                      "FIELD OR CATALOG IS FULL");
    } else if (result.result == CALC_ERROR_IO) {
        std::snprintf(share_status_.data(), share_status_.size(),
                      "COULD NOT SAVE CHANGE");
    } else if (result.result != CALC_OK) {
        std::snprintf(share_status_.data(), share_status_.size(),
                      "SHARE SETTING FAILED");
    } else if (result.action == shares::ui::Action::redraw) {
        share_status_ = {};
    }
    return result.action == shares::ui::Action::ignored
               ? LauncherAction::none : LauncherAction::redraw;
}

void Launcher::draw_settings() {
    if(ethernet_settings_){settings_view_.invalidate();static_cast<void>(ethernet_settings_->draw(sdk::Canvas(system_display_)));return;}
    if(wifi_settings_){settings_view_.invalidate();static_cast<void>(wifi_settings_->draw(sdk::Canvas(system_display_)));return;}
    if (showing_printers_ || showing_shares_ || showing_bluetooth_ ||
        showing_update_ || editing_datetime_) settings_view_.invalidate();
    if (showing_printers_) {
        draw_printer_settings();
        return;
    }
    if (showing_shares_) {
        draw_share_settings();
        return;
    }
    if (showing_bluetooth_) {
        draw_bluetooth_settings();
        return;
    }
    if (showing_update_) {
        draw_update_status();
        return;
    }
    const auto first = settings_menu::page_begin(settings_selection_);
    const bool full = editing_datetime_ || settings_view_.begin_frame(first);
    if (full) {
        display_.clear(hal::colors::black);
        display_.draw_text(14, 10, "PICOOS SETTINGS", hal::colors::brand_blue,
                           hal::colors::black, 2);
        if (!editing_datetime_) display_.draw_text(275, 15, first ? "2/2" : "1/2",
            hal::colors::muted, hal::colors::black, 1);
    }
    if (editing_datetime_) {
        display_.draw_text(18, 65, "SET LOCAL DATE AND TIME", hal::colors::white,
                           hal::colors::black, 1);
        display_.draw_text(18, 103, datetime_edit_.data(), hal::colors::brand_orange,
                           hal::colors::black, 2);
        display_.draw_text(18, 145, "TYPE 12 DIGITS", hal::colors::muted,
                           hal::colors::black, 1);
        display_.draw_text(18, 163, "YYYY MM DD HH MM", hal::colors::muted,
                           hal::colors::black, 1);
        display_.draw_text(18, 205, "ENTER: SAVE  ESC: CANCEL",
                           hal::colors::muted, hal::colors::black, 1);
        if (settings_error_)
            display_.draw_text(18, 240, "INVALID DATE OR TIME", hal::colors::red,
                               hal::colors::black, 1);
        return;
    }
    std::array<char, 32> value{};
    for (std::size_t row = first; row < settings_item_count && settings_menu::page_begin(row) == first; ++row) {
        const auto item = settings_menu::rows[row].item;
        const int y = settings_menu::y(row);
        if (full && settings_menu::separator(row))
            display_.fill_rectangle(12, y - 2, 296, 1, hal::colors::slate);
        const bool selected = row == settings_selection_;
        const hal::Color background = selected ? hal::colors::slate : hal::colors::black;
        const char* label = settings_menu::rows[row].label.data();
        value = {};
        if (item == Setting::launcher_view)
            std::snprintf(value.data(), value.size(), "%s",
                          settings_.launcher_view == settings::LauncherView::list ? "LIST" : "GRID");
        else if (item == Setting::kb_brightness)
            std::snprintf(value.data(), value.size(), "%u",
                          static_cast<unsigned>(settings_.brightness));
        else if (item == Setting::dim_kb_after)
            std::snprintf(value.data(), value.size(), "%u SEC",
                          static_cast<unsigned>(settings_.dim_timeout_seconds));
        else if (item == Setting::standby_after) {
            const auto seconds = appending_seconds_ ? draft_seconds_ : settings_.standby_seconds;
            if (seconds) std::snprintf(value.data(), value.size(), "%lu SEC",
                static_cast<unsigned long>(seconds));
            else std::snprintf(value.data(), value.size(), "0 (NEVER)");
        } else if (item == Setting::utc_offset)
            std::snprintf(value.data(), value.size(), "UTC%s",
                          time::utc_offset_text(settings_.utc_offset_minutes).data());
        else if (item == Setting::date_time) {
            CalcWallClock clock{sizeof(CalcWallClock), 0U, 0, 0U, 0};
            if (time_->wall_clock(time_->context, &clock) == CALC_OK) {
                const auto text = time::local_datetime(clock);
                std::copy(text.begin(), text.end(), value.begin());
            } else std::snprintf(value.data(), value.size(), "NOT SET");
        } else if (item == Setting::clear_recents)
            std::snprintf(value.data(), value.size(), "%u ITEMS",
                          static_cast<unsigned>(settings_.recent_count));
        else if (item == Setting::printers) {
            const auto state = printer_manager_.state();
            if (state == print::ManagerState::loaded)
                std::snprintf(value.data(), value.size(), "%u SAVED",
                              static_cast<unsigned>(printer_manager_.catalog().count));
            else if (state == print::ManagerState::empty)
                std::snprintf(value.data(), value.size(), "NONE");
            else if (state == print::ManagerState::corrupt)
                std::snprintf(value.data(), value.size(), "REPAIR");
            else
                std::snprintf(value.data(), value.size(), "UNAVAILABLE");
        } else if (item == Setting::file_shares) {
            const auto state = share_manager_.state();
            const auto& catalog = share_manager_.catalog();
            if ((state == shares::ManagerState::loaded ||
                 state == shares::ManagerState::empty) && catalog.has_default &&
                catalog.default_index < catalog.count)
                std::snprintf(value.data(), value.size(), "%.17s",
                              catalog.profiles[catalog.default_index].name_text().data());
            else if (state == shares::ManagerState::loaded)
                std::snprintf(value.data(), value.size(), "%u SAVED",
                              static_cast<unsigned>(catalog.count));
            else if (state == shares::ManagerState::empty)
                std::snprintf(value.data(), value.size(), "NONE");
            else if (state == shares::ManagerState::corrupt)
                std::snprintf(value.data(), value.size(), "REPAIR");
            else
                std::snprintf(value.data(), value.size(), "UNAVAILABLE");
        } else if (item == Setting::bluetooth) {
            if (!bluetooth_manager_.enabled())
                std::snprintf(value.data(), value.size(), "LOCKED");
            else
                std::snprintf(value.data(), value.size(), "%u SAVED",
                              static_cast<unsigned>(bluetooth_controller_.saved_count()));
        } else if(item == Setting::update_status) {
#ifdef PICOOS_OTA
            std::snprintf(value.data(), value.size(), "OPEN");
#else
            std::snprintf(value.data(), value.size(), "%s", update::short_text(update_report_));
#endif
        }
        else if(item == Setting::wifi)std::snprintf(value.data(),value.size(),"%u SAVED",static_cast<unsigned>(wifi_backend_.catalog->count));
        else if(item == Setting::tcp_route)std::snprintf(value.data(),value.size(),"%s",settings::tcp_route_text(settings_.tcp_route));
        else if(item == Setting::accessory_mode)std::snprintf(value.data(),value.size(),"%s",settings_.gpio_header?"GPIO":"ETHERNET");
        else if(item == Setting::shutdown)std::snprintf(value.data(),value.size(),"ENTER");
        else if(item == Setting::lcd_brightness)std::snprintf(value.data(),value.size(),"%u",static_cast<unsigned>(settings_.lcd_brightness));
        else if(ethernet_backend_.status)ethernet_backend_.status(ethernet_backend_.context,value.data(),value.size());
        else std::snprintf(value.data(),value.size(),"UNAVAILABLE");
        const auto paint = settings_view_.update(row, value, selected);
        if (paint == SettingsViewState::Paint::none) continue;
        if (paint == SettingsViewState::Paint::row) {
            display_.fill_rectangle(12, y, 296, settings_menu::row_height, background);
            display_.draw_text(20, y + 5, label, hal::colors::white, background, 1);
        } else {
            // Clear the old value including trailing digits when it shrinks.
            display_.fill_rectangle(181, y, 127, settings_menu::row_height, background);
        }
        display_.draw_text(181, y + 5, value.data(), hal::colors::brand_orange,
                           background, 1);
    }
    const auto focused = settings_menu::rows[settings_selection_].item;
    const std::string_view hint = focused == Setting::accessory_mode ? settings_menu::restart_hint :
        focused == Setting::standby_after ? settings_menu::standby_hint : "ARROWS: CHANGE  ENTER: SELECT";
    if (settings_view_.update_hint(hint)) {
        display_.fill_rectangle(12, 286, 296, 8, hal::colors::black);
        display_.draw_text(14, 286, hint.data(), hal::colors::muted, hal::colors::black, 1);
    }
    if (!full) return;
    display_.draw_text(14, 304, "F5/ESC: SAVE AND CLOSE", hal::colors::muted,
                       hal::colors::black, 1);
}

void Launcher::draw_bluetooth_settings() {
    if(!bluetooth_view_)bluetooth_view_.reset(new(std::nothrow) BluetoothView);
    if(!bluetooth_view_){display_.draw_text(12,40,"NOT ENOUGH MEMORY",hal::colors::red,hal::colors::black,1);return;}
    auto& view=*bluetooth_view_;
    const auto page=bluetooth_controller_.page();
    bluetooth::Manager::Activity activity;bluetooth::Status radio_status;std::uint32_t passkey;bool enabled,enter_on_peer,host_window_expired;
    bluetooth::Manager::KeyboardLinkStatus last_link{};
    {const bluetooth::Manager::Lock lock(bluetooth_manager_);activity=bluetooth_manager_.activity();
     last_link=bluetooth_manager_.keyboard_link_status();
     radio_status=bluetooth_manager_.status();passkey=bluetooth_manager_.passkey();enabled=bluetooth_manager_.enabled();enter_on_peer=bluetooth_manager_.enter_passkey_on_peer();host_window_expired=bluetooth_manager_.host_window_expired();}
    using Activity=bluetooth::Manager::Activity;
    const int scene=showing_bluetooth_scan_ ? (activity==Activity::confirm_code?4:3) : static_cast<int>(page);
    view.begin(display_,scene);
    auto line=[&](unsigned slot,int y,const char* text,hal::Color fg=hal::colors::white,
                  hal::Color bg=hal::colors::black,int scale=1){
        view.line(display_,slot,14,y,292,scale==1?18:28,text,fg,bg,scale);
    };
    if(showing_bluetooth_scan_){
        line(0,10,"BLUETOOTH PAIRING",hal::colors::brand_blue,hal::colors::black,2);
        if(activity==Activity::confirm_code){
            line(1,75,enter_on_peer?"TYPE THIS ON THE OTHER KEYBOARD":"DOES THIS CODE MATCH?");
            char code[12]{};std::snprintf(code,sizeof(code),"%06u",static_cast<unsigned>(passkey));
            line(2,120,code,hal::colors::amber,hal::colors::black,2);
            line(3,275,enter_on_peer?"THEN ENTER ON THAT KEYBOARD; ESC CANCELS":"ENTER: CONFIRM   ESC: REJECT");return;
        }
        const char* status=bluetooth_status_.data();
        if(host_window_expired)status="NO HOST CONNECTED BEFORE TIMEOUT";
        if(radio_status==bluetooth::Status::initializing)status="WAKING RADIO...";
        if(activity==Activity::advertising)status="PAIR WITH PicoOS KEYBOARD ON YOUR HOST";
        if(activity==Activity::scanning)status="SCANNING...";
        if(activity==Activity::connecting)status="CONNECTING...";
        if(activity==Activity::pairing)status="PAIRING...";
        if(activity==Activity::closing)status="DISCONNECTING...";
        if(activity==Activity::paired)status="DEVICE SAVED";
        if(activity==Activity::failed)status="PAIRING FAILED - ESC TO RETURN";
        line(1,42,status,hal::colors::amber);
        for(unsigned i=0;i<8;++i){
            std::array<char,49> name{};bool selected{};
            {const bluetooth::Manager::Lock lock(bluetooth_manager_);const auto& model=bluetooth_manager_.model();
             if(model.scan_count() && !model.scan_row(bluetooth_scan_selection_))bluetooth_scan_selection_=model.scan_row_at(0)->handle;
             if(const auto* row=model.scan_row_at(i)){name=row->name;selected=row->handle==bluetooth_scan_selection_;}}
            line(2+i,68+static_cast<int>(i)*24,name.data(),hal::colors::white,selected?hal::colors::slate:hal::colors::black);
        }
        const char* hint=host_window_expired?"ESC: RETURN, THEN F1 TO TRY AGAIN":
            activity==Activity::scanning?"ENTER: PAIR DEVICE":"WAIT FOR HOST / CONFIRM MATCHING CODE";
        line(10,284,hint,hal::colors::muted);
        line(11,303,"ESC: CANCEL",hal::colors::muted);return;
    }
    if(page==calc::bluetooth::ui::Page::alias_question){
        line(0,10,"ASSIGN ALIAS?",hal::colors::brand_blue,hal::colors::black,2);
        std::array<char,49> name{};{const bluetooth::Manager::Lock lock(bluetooth_manager_);if(const auto* peer=bluetooth_controller_.prompted_peer())name=peer->name;}line(1,70,name.data());
        line(2,145,"YES",hal::colors::white,bluetooth_controller_.selected_row()==0?hal::colors::slate:hal::colors::black);
        line(3,175,"NO",hal::colors::white,bluetooth_controller_.selected_row()==1?hal::colors::slate:hal::colors::black);
        line(4,280,"ARROWS: CHOOSE  ENTER: SELECT");return;
    }
    if(page==calc::bluetooth::ui::Page::alias_edit){
        line(0,10,"ASSIGN ALIAS",hal::colors::brand_blue,hal::colors::black,2);
        std::array<char,49> name{};{const bluetooth::Manager::Lock lock(bluetooth_manager_);if(const auto* peer=bluetooth_controller_.prompted_peer())name=peer->name;}line(1,58,name.data());
        std::array<char,49> alias{};const auto text=bluetooth_controller_.alias_text();std::copy(text.begin(),text.end(),alias.begin());
        line(2,100,alias.data(),hal::colors::white,hal::colors::slate);
        std::array<char,49> caret{};caret.fill(' ');caret.back()=0;caret[std::min<std::size_t>(bluetooth_controller_.cursor(),47)]='^';
        line(3,119,caret.data(),hal::colors::brand_orange);
        line(4,230,bluetooth_status_.data(),hal::colors::amber);
        line(5,280,"TYPE ALIAS   ENTER: SAVE   ESC: CANCEL");return;
    }
    line(0,10,"BLUETOOTH",hal::colors::brand_blue,hal::colors::black,2);
    line(1,39,enabled?"ENABLED - SLEEPS WHEN UNUSED":"DISABLED - F6 TO ENABLE",hal::colors::muted);
    for(unsigned i=0;i<8;++i){
        std::array<char,49> name{};bool present{};
        {const bluetooth::Manager::Lock lock(bluetooth_manager_);
         if(const auto* peer=bluetooth_controller_.target_peer_at(i)){present=true;const auto text=peer->display_name();std::copy(text.begin(),text.end(),name.begin());}}
        if(!present && i==0)std::strcpy(name.data(),"NO SAVED HOSTS - F1 TO PAIR");
        line(2+i,62+static_cast<int>(i)*23,name.data(),hal::colors::white,
            present && i==bluetooth_controller_.selected_row()?hal::colors::slate:hal::colors::black);
    }

    char last_link_text[49]{};
    if(last_link.stage){
        if(last_link.disconnect_reason)
            std::snprintf(last_link_text,sizeof(last_link_text),"HID: %s / DROP %02X",last_link.stage,static_cast<unsigned>(last_link.disconnect_reason));
        else std::snprintf(last_link_text,sizeof(last_link_text),"HID: %s",last_link.stage);
    }
    line(10,253,bluetooth_status_[0]?bluetooth_status_.data():last_link_text,hal::colors::amber);
    line(11,276,"F1 PAIR HOST  F2 SCAN  F3 RENAME",hal::colors::muted);
    line(12,300,"F4 FORGET  F6 ON/OFF  ESC BACK",hal::colors::muted);
}

void Launcher::draw_share_settings() {
    const shares::Catalog& catalog = share_manager_.catalog();
    ShareViewState::Frame frame{};
    frame.page = share_controller_.page();
    frame.state = share_manager_.state();
    frame.profile = share_controller_.selected_profile_index();
    frame.selected = share_controller_.selected_row();
    frame.sequence = catalog.sequence;
    frame.status = share_status_;
    frame.is_default = catalog.has_default && catalog.default_index == frame.profile;
    if (frame.page == shares::ui::Page::edit) {
        frame.first = std::min<std::size_t>(
            frame.selected > 3U ? frame.selected - 3U : 0U, shares::ui::edit_row_count - 7U);
        if (frame.selected < shares::ui::editable_field_count)
            frame.edited_value = ShareViewState::visible_text(
                share_controller_.field_text(frame.selected), frame.selected == 4U);
    }
    const bool full = share_view_.full(frame);
    if (full) {
        display_.clear(hal::colors::black);
        display_.draw_text(14, 10, "FILE SHARES", hal::colors::brand_blue,
                           hal::colors::black, 2);
    }
    if (share_controller_.page() == shares::ui::Page::profiles) {
        if (share_manager_.state() == shares::ManagerState::corrupt) {
            if (full) {
                display_.draw_text(16, 42, "SAVED CATALOG IS DAMAGED", hal::colors::red,
                                   hal::colors::black, 1);
                display_.fill_rectangle(12, 72, 296, 28, hal::colors::slate);
                display_.draw_text(20, 80, "RESET SAVED SHARES", hal::colors::white,
                                   hal::colors::slate, 1);
            }
        } else if (share_manager_.state() == shares::ManagerState::io_error ||
                   share_manager_.state() == shares::ManagerState::uninitialized) {
            if (full) display_.draw_text(16, 48, "PROFILE STORAGE UNAVAILABLE", hal::colors::red,
                               hal::colors::black, 1);
        } else {
            for (std::size_t row = 0U; row < share_controller_.row_count(); ++row) {
                if (share_view_.row(frame, row) == ShareViewState::Paint::none) continue;
                const int y = 42 + static_cast<int>(row) * 27;
                const hal::Color background = row == share_controller_.selected_row()
                                                  ? hal::colors::slate
                                                  : hal::colors::black;
                display_.fill_rectangle(12, y, 296, 23, background);
                if (row == 0U) {
                    display_.draw_text(20, y + 5, "+ ADD FILE SHARE",
                                       hal::colors::brand_orange, background, 1);
                } else {
                    const std::size_t index = row - 1U;
                    std::array<char, 43U> name{};
                    const std::string_view source = catalog.profiles[index].name_text();
                    std::copy_n(source.begin(), std::min(source.size(), name.size() - 1U),
                                name.begin());
                    display_.draw_text(20, y + 5, name.data(), hal::colors::white,
                                       background, 1);
                    if (catalog.has_default && catalog.default_index == index)
                        display_.draw_text(291, y + 5, "*", hal::colors::brand_orange,
                                           background, 1);
                }
            }
            if (full && catalog.count == 0U)
                display_.draw_text(20, 78, "NO SAVED FILE SHARES", hal::colors::muted,
                                   hal::colors::black, 1);
        }
    } else if (share_controller_.page() == shares::ui::Page::details) {
        const shares::Profile* profile = share_controller_.selected_profile();
        if (profile != nullptr) {
            if (full) {
                std::array<char, 49U> line{};
                std::copy_n(profile->name_text().begin(),
                            std::min(profile->name_text().size(), line.size() - 1U), line.begin());
                display_.draw_text(16, 42, line.data(), hal::colors::white,
                                   hal::colors::black, 1);
                std::snprintf(line.data(), line.size(), "%.22s/%.22s",
                              profile->server_text().data(), profile->share_text().data());
                display_.draw_text(16, 59, line.data(), hal::colors::muted,
                                   hal::colors::black, 1);
            }
            constexpr std::array<const char*, 4U> labels{
                "EDIT PROFILE", "MAKE DEFAULT", "TEST CONNECTION", "REMOVE SHARE"};
            for (std::size_t row = 0U; row < labels.size(); ++row) {
                const auto paint = share_view_.row(frame, row);
                if (paint == ShareViewState::Paint::none) continue;
                const int y = 92 + static_cast<int>(row) * 42;
                const hal::Color background = row == share_controller_.selected_row()
                                                  ? hal::colors::slate
                                                  : hal::colors::black;
                if (paint == ShareViewState::Paint::row) {
                    display_.fill_rectangle(12, y, 296, 34, background);
                    display_.draw_text(20, y + 11, labels[row],
                                   row == 3U ? hal::colors::red : hal::colors::white,
                                   background, 1);
                } else {
                    display_.fill_rectangle(270, y, 38, 34, background);
                }
                if (row == 1U) {
                    const char* value = catalog.has_default &&
                                                catalog.default_index ==
                                                    share_controller_.selected_profile_index()
                                            ? "YES" : "NO";
                    display_.draw_text(270, y + 11, value, hal::colors::brand_orange,
                                       background, 1);
                }
            }
        }
    } else if (share_controller_.page() == shares::ui::Page::edit) {
        constexpr std::array<const char*, shares::ui::edit_row_count> labels{
            "NAME", "SERVER", "SHARE", "USER (BLANK = ANONYMOUS)", "PASSWORD", "DOMAIN", "ROOT",
            "SAVE PROFILE", "CANCEL"};
        const std::size_t selected = share_controller_.selected_row();
        const std::size_t first = frame.first;
        for (std::size_t visible = 0U; visible < 7U; ++visible) {
            const std::size_t row = first + visible;
            const auto paint = share_view_.row(frame, row);
            if (paint == ShareViewState::Paint::none) continue;
            const int y = 40 + static_cast<int>(visible) * 35;
            const hal::Color background = row == selected ? hal::colors::slate
                                                           : hal::colors::black;
            if (paint == ShareViewState::Paint::row) {
                display_.fill_rectangle(10, y, 300, 31, background);
                display_.draw_text(16, y + 4, labels[row],
                               row == 8U ? hal::colors::muted
                                         : (row == 7U ? hal::colors::brand_orange
                                                      : hal::colors::white),
                               background, 1);
            } else {
                display_.fill_rectangle(16, y + 17, 288, 10, background);
            }
            if (row < shares::ui::editable_field_count) {
                const auto shown = ShareViewState::visible_text(share_controller_.field_text(row), row == 4U);
                display_.draw_text(16, y + 17, shown.data(),
                                   row == selected ? hal::colors::brand_orange
                                                   : hal::colors::muted,
                                   background, 1);
            }
        }
    } else {
        if (full) display_.draw_text(20, 72, "REMOVE THIS SAVED SHARE?", hal::colors::red,
                           hal::colors::black, 1);
        const shares::Profile* profile = share_controller_.selected_profile();
        if (full && profile != nullptr) {
            std::array<char, 43U> name{};
            std::copy_n(profile->name_text().begin(),
                        std::min(profile->name_text().size(), name.size() - 1U), name.begin());
            display_.draw_text(20, 102, name.data(), hal::colors::white,
                               hal::colors::black, 1);
        }
        constexpr std::array<const char*, 2U> choices{"YES, REMOVE", "NO, KEEP IT"};
        for (std::size_t row = 0U; row < choices.size(); ++row) {
            if (share_view_.row(frame, row) == ShareViewState::Paint::none) continue;
            const int y = 150 + static_cast<int>(row) * 42;
            const hal::Color background = row == share_controller_.selected_row()
                                              ? hal::colors::slate
                                              : hal::colors::black;
            display_.fill_rectangle(34, y, 252, 32, background);
            display_.draw_text(50, y + 10, choices[row],
                               row == 0U ? hal::colors::red : hal::colors::white,
                               background, 1);
        }
    }
    if (share_view_.status(frame)) {
        if (!full) display_.fill_rectangle(0, 282, 320, 14, hal::colors::black);
        if (share_status_[0] != '\0')
            display_.draw_text(10, 284, share_status_.data(), hal::colors::brand_orange,
                           hal::colors::black, 1);
    }
    if (full) {
        display_.fill_rectangle(0, 300, 320, 20, hal::colors::slate);
        display_.draw_text(8, 307,
                       share_controller_.page() == shares::ui::Page::edit
                           ? "TYPE DIRECTLY  ENTER NEXT  ESC CANCEL"
                           : "ENTER SELECTS  ESC BACK",
                       hal::colors::muted, hal::colors::slate, 1);
    }
    share_view_.commit(frame);
}

void Launcher::draw_printer_settings() {
    const print::Catalog& catalog = printer_manager_.catalog();
    PrinterViewState::Frame frame{};
    frame.page = printer_controller_.page();
    frame.state = printer_manager_.state();
    frame.profile = printer_controller_.selected_profile_index();
    frame.selected = printer_controller_.selected_row();
    frame.sequence = catalog.sequence;
    frame.status = printer_status_;
    if (const auto* profile = printer_controller_.selected_profile(); profile != nullptr) {
        frame.values[0] = catalog.has_default && catalog.default_index == frame.profile;
        frame.values[1] = static_cast<std::uint32_t>(profile->preferred_language) |
            (static_cast<std::uint32_t>(print::effective_language(*profile)) << 8U);
        frame.values[2] = profile->default_paper;
    }
    const bool full = printer_view_.full(frame);
    if (full) {
        display_.clear(hal::colors::black);
        display_.draw_text(14, 10, "PRINTERS", hal::colors::brand_blue,
                           hal::colors::black, 2);
    }
    if (printer_controller_.page() == print::ui::Page::profiles) {
        if (printer_manager_.state() == print::ManagerState::corrupt) {
            if (full) {
                display_.draw_text(16, 42, "SAVED CATALOG IS DAMAGED", hal::colors::red,
                                   hal::colors::black, 1);
                display_.fill_rectangle(12, 72, 296, 28, hal::colors::slate);
                display_.draw_text(20, 80, "RESET SAVED PRINTERS", hal::colors::white,
                                   hal::colors::slate, 1);
            }
        } else if (printer_manager_.state() == print::ManagerState::io_error ||
                   printer_manager_.state() == print::ManagerState::uninitialized) {
            if (full) display_.draw_text(16, 48, "PROFILE STORAGE UNAVAILABLE", hal::colors::red,
                               hal::colors::black, 1);
        } else {
            const std::size_t rows = printer_controller_.row_count();
            for (std::size_t row = 0U; row < rows; ++row) {
                if (printer_view_.row(frame, row) == PrinterViewState::Paint::none) continue;
                const int y = 42 + static_cast<int>(row) * 27;
                const hal::Color background = row == printer_controller_.selected_row()
                                                  ? hal::colors::slate
                                                  : hal::colors::black;
                display_.fill_rectangle(12, y, 296, 23, background);
                if (row == 0U) {
                    display_.draw_text(20, y + 5, "SCAN WI-FI FOR PRINTERS",
                                       hal::colors::brand_orange, background, 1);
                } else {
                    const std::size_t index = row - 1U;
                    std::array<char, 35U> name{};
                    const std::string_view source = catalog.profiles[index].label_text();
                    std::copy_n(source.begin(), std::min(source.size(), name.size() - 1U),
                                name.begin());
                    display_.draw_text(20, y + 5, name.data(), hal::colors::white,
                                       background, 1);
                    if (!catalog.profiles[index].languages)
                        display_.draw_text(230, y + 5, "UNSUPPORTED", hal::colors::muted, background, 1);
                    if (catalog.has_default && catalog.default_index == index)
                        display_.draw_text(291, y + 5, "*", hal::colors::brand_orange,
                                           background, 1);
                }
            }
            if (full && catalog.count == 0U)
                display_.draw_text(20, 78, "NO SAVED PRINTERS", hal::colors::muted,
                                   hal::colors::black, 1);
        }
    } else if (printer_controller_.page() == print::ui::Page::details) {
        const print::Profile* profile = printer_controller_.selected_profile();
        if (profile != nullptr) {
            std::array<char, 46U> text{};
            const auto draw_bounded = [&](const int y, const std::string_view source,
                                          const hal::Color color) {
                text = {};
                std::copy_n(source.begin(), std::min(source.size(), text.size() - 1U),
                            text.begin());
                display_.draw_text(16, y, text.data(), color, hal::colors::black, 1);
            };
            if (full) {
                draw_bounded(42, profile->label_text(), hal::colors::white);
                draw_bounded(58, profile->label_text() == profile->model_text()
                                ? profile->name_text() : profile->model_text(),
                         hal::colors::muted);
                draw_bounded(74, profile->host_text(), hal::colors::muted);
            }
            constexpr std::array<const char*, 4U> labels{
                "MAKE DEFAULT", "OUTPUT LANGUAGE", "PAPER SIZE", "REMOVE PRINTER"};
            for (std::size_t row = 0U; row < labels.size(); ++row) {
                const auto paint = printer_view_.row(frame, row);
                if (paint == PrinterViewState::Paint::none) continue;
                const int y = 100 + static_cast<int>(row) * 38;
                const hal::Color background = row == printer_controller_.selected_row()
                                                  ? hal::colors::slate
                                                  : hal::colors::black;
                if (paint == PrinterViewState::Paint::row) {
                    display_.fill_rectangle(12, y, 296, 32, background);
                    display_.draw_text(20, y + 10, labels[row],
                                   row == 3U ? hal::colors::red : hal::colors::white,
                                   background, 1);
                } else {
                    display_.fill_rectangle(225, y, 83, 32, background);
                }
                const char* value = "";
                if (row == 0U) {
                    value = catalog.has_default &&
                                    catalog.default_index ==
                                        printer_controller_.selected_profile_index()
                                ? "YES" : "NO";
                } else if (row == 1U) {
                    switch (profile->preferred_language) {
                        case print::Language::automatic:
                            switch (print::effective_language(*profile)) {
                                case print::Language::pdf: value = "AUTO:PDF"; break;
                                case print::Language::postscript: value = "AUTO:PS"; break;
                                case print::Language::pcl5e: value = "AUTO:PCL"; break;
                                case print::Language::pwg_raster: value = "AUTO:PWG"; break;
                                case print::Language::plain_text: value = "AUTO:TXT"; break;
                                case print::Language::automatic: value = "UNSUPPORTED"; break;
                            }
                            break;
                        case print::Language::pdf: value = "PDF"; break;
                        case print::Language::postscript: value = "POSTSCRIPT"; break;
                        case print::Language::pcl5e: value = "PCL 5E"; break;
                        case print::Language::pwg_raster: value = "PWG RASTER"; break;
                        case print::Language::plain_text: value = "TEXT"; break;
                    }
                } else if (row == 2U) {
                    if (profile->default_paper == print::paper_letter) value = "LETTER";
                    else if (profile->default_paper == print::paper_legal) value = "LEGAL";
                    else if (profile->default_paper == print::paper_a4) value = "A4";
                    else value = "AUTO";
                }
                display_.draw_text(225, y + 10, value, hal::colors::brand_orange,
                                   background, 1);
            }
        }
    } else {
        if (full) display_.draw_text(20, 72, "REMOVE THIS SAVED PRINTER?", hal::colors::red,
                           hal::colors::black, 1);
        const print::Profile* profile = printer_controller_.selected_profile();
        if (full && profile != nullptr) {
            std::array<char, 35U> name{};
            const std::string_view source = profile->label_text();
            std::copy_n(source.begin(), std::min(source.size(), name.size() - 1U),
                        name.begin());
            display_.draw_text(20, 102, name.data(), hal::colors::white,
                               hal::colors::black, 1);
        }
        constexpr std::array<const char*, 2U> choices{"YES, REMOVE", "NO, KEEP IT"};
        for (std::size_t row = 0U; row < choices.size(); ++row) {
            if (printer_view_.row(frame, row) == PrinterViewState::Paint::none) continue;
            const int y = 150 + static_cast<int>(row) * 42;
            const hal::Color background = row == printer_controller_.selected_row()
                                              ? hal::colors::slate
                                              : hal::colors::black;
            display_.fill_rectangle(34, y, 252, 32, background);
            display_.draw_text(50, y + 10, choices[row],
                               row == 0U ? hal::colors::red : hal::colors::white,
                               background, 1);
        }
    }
    if (printer_view_.status(frame)) {
        if (!full) display_.fill_rectangle(0, 282, 320, 14, hal::colors::black);
        if (printer_status_[0] != '\0')
            display_.draw_text(10, 284, printer_status_.data(), hal::colors::brand_orange,
                           hal::colors::black, 1);
    }
    if (full) {
        display_.fill_rectangle(0, 300, 320, 20, hal::colors::slate);
        display_.draw_text(8, 307, "ENTER SELECTS  ESC BACK", hal::colors::muted,
                       hal::colors::slate, 1);
    }
    printer_view_.commit(frame);
}

#ifdef PICOOS_OTA
void Launcher::refresh_update() {
        staged_sequence_=0;
        const auto staged=controller_target_ ? picoos::ota::inspect_controller(controller_build_, staged_sequence_) : picoos::ota::inspect(staged_sequence_);
        staged_ready_=staged==picoos::ota::Stage::ready;
        staged_confirm_=false;
        staged_status_=controller_target_ && !controller_build_ ? "INITIAL CONTROLLER ROM INSTALL REQUIRED" : staged_ready_ ? "ENTER: INSTALL DOWNLOADED UPDATE" :
            staged==picoos::ota::Stage::missing ? "NO DOWNLOADED UPDATE" :
            staged==picoos::ota::Stage::current ? "ALREADY CURRENT" :
            staged==picoos::ota::Stage::io ? "UPDATE SD READ ERROR" : "INVALID UPDATE";
}

void Launcher::finish_update(bool downloaded, const char* error) {
    refresh_update();
    staged_confirm_=downloaded && staged_ready_;
    if (error) staged_status_=error;
    draw_update_status();
}
#endif
void Launcher::draw_update_status() {
    display_.clear(hal::colors::black);
    std::array<char,40> line{};
#ifdef PICOOS_OTA
    if(controller_target_){
        display_.draw_text(14,10,"CONTROLLER UPDATE",hal::colors::brand_blue,hal::colors::black,2);
        std::snprintf(line.data(),line.size(),"INSTALLED  %08lX",static_cast<unsigned long>(controller_build_));
        display_.draw_text(18,62,controller_build_?line.data():"RESIDENT UPDATER UNAVAILABLE",hal::colors::white,hal::colors::black,1);
        if(staged_sequence_ && staged_ready_){
            std::snprintf(line.data(),line.size(),"DOWNLOADED  %08lX",static_cast<unsigned long>(staged_sequence_));
            display_.draw_text(18,92,line.data(),hal::colors::white,hal::colors::black,1);
        }
    } else {
        display_.draw_text(14, 10, "PICOOS UPDATE", hal::colors::brand_blue, hal::colors::black, 2);
        const auto installed = picoos::ota::installed_sequence();
        std::snprintf(line.data(), line.size(), "INSTALLED RELEASE  %lu", static_cast<unsigned long>(installed));
        display_.draw_text(18, 62, installed ? line.data() : "INSTALLED RELEASE UNKNOWN",
                           hal::colors::white, hal::colors::black, 1);
        if (staged_sequence_) {
            std::snprintf(line.data(), line.size(), "DOWNLOADED RELEASE  %lu",
                          static_cast<unsigned long>(staged_sequence_));
            display_.draw_text(18, 92, line.data(), hal::colors::white, hal::colors::black, 1);
        }
    }
    if (!staged_confirm_) {
        display_.draw_text(18,138,preview_channel_?"CHANNEL: PREVIEW":"CHANNEL: STABLE",hal::colors::white,hal::colors::black,1);
        display_.draw_text(18,222,"F2: CHANGE CHANNEL   F3: CHANGE TARGET",hal::colors::muted,hal::colors::black,1);
        if (staged_ready_) display_.draw_text(18,246,"F1: CHECK FOR ANOTHER UPDATE",hal::colors::muted,hal::colors::black,1);
    }
    display_.draw_text(18,185, staged_confirm_ ? "INSTALL AND RESTART?" : staged_status_,
                       hal::colors::brand_orange,hal::colors::black,1);
    display_.draw_text(18,270,staged_confirm_ ? "ENTER: INSTALL   ESC: LATER" :
                       staged_ready_ ? "ENTER: CONTINUE   ESC: BACK" : "ENTER: CHECK FOR UPDATES   ESC: BACK",
                       hal::colors::muted,hal::colors::black,1);
#else
    display_.draw_text(14, 10, "PICOOS UPDATE", hal::colors::brand_blue,hal::colors::black, 2);
    std::snprintf(line.data(), line.size(), "INSTALLED  %u.%u.%u",
                  update_report_.installed.major, update_report_.installed.minor,
                  update_report_.installed.patch);
    display_.draw_text(18, 62, line.data(), hal::colors::white, hal::colors::black, 1);
    if (update_report_.source == update::SourceState::ready) {
        std::snprintf(line.data(), line.size(), "SD BUNDLE  %u.%u.%u",
                      update_report_.bundle.firmware.major,
                      update_report_.bundle.firmware.minor,
                      update_report_.bundle.firmware.patch);
    } else {
        std::snprintf(line.data(), line.size(), "SD BUNDLE  %s",
                      update::short_text(update_report_));
    }
    display_.draw_text(18, 92, line.data(), hal::colors::white, hal::colors::black, 1);
    std::snprintf(line.data(), line.size(), "STATUS     %s", update::short_text(update_report_));
    const bool available = update_report_.source == update::SourceState::ready &&
        update_report_.compatibility == release::Compatibility::update_available;
    display_.draw_text(18, 132, line.data(), available ? hal::colors::brand_orange
                                                       : hal::colors::amber,
                       hal::colors::black, 1);
    display_.draw_text(18, 185, "UPDATES ARE MANUAL UF2 ONLY", hal::colors::muted,
                       hal::colors::black, 1);
    display_.draw_text(18, 207, "NO AUTOMATIC FLASHING", hal::colors::muted,
                       hal::colors::black, 1);
    display_.draw_text(18, 270, "ENTER/ESC: RETURN", hal::colors::muted,
                       hal::colors::black, 1);
#endif
}

void Launcher::record_returned_launch() {
    const AppSummary* app = selected_app();
    if (app == nullptr) return;
    settings::add_recent(settings_, app->application_id);
    settings_.last_selected = app->application_id;
    persist_settings();
    // A launch from Recents moves that ID to the front. Refresh the visible
    // mapping before restoring the launcher, not just the persisted ID order.
    if (section_ == LauncherSection::recent) rebuild_entries();
}

void Launcher::draw_invalid_icon(const int x, const int y, const hal::Color background) {
    display_.fill_rectangle(x, y, 32, 32, hal::colors::red);
    display_.fill_rectangle(x + 5, y + 5, 22, 22, background);
    display_.fill_rectangle(x + 14, y + 8, 4, 11, hal::colors::red);
    display_.fill_rectangle(x + 14, y + 23, 4, 4, hal::colors::red);
}

void Launcher::draw_details() {
    const AppSummary* app = selected_app();
    if (app == nullptr) {
        showing_details_ = false;
        draw();
        return;
    }
    display_.clear(hal::colors::black);
    display_.draw_text(14, 10, "APPLICATION", hal::colors::brand_blue,
                       hal::colors::black, 2);
    display_.draw_indexed_icon(18, 48, app->palette, app->pixels,
                               app->transparent_index_zero, hal::colors::black);
    display_.draw_text(66, 52, app->display_name.data(), hal::colors::white,
                       hal::colors::black, 2);
    display_.draw_text(66, 75, app->version.data(), hal::colors::muted,
                       hal::colors::black, 1);
    if (app->status != PackageSummaryStatus::launchable) {
        display_.draw_text(18, 96, "CANNOT LAUNCH", hal::colors::red,
                           hal::colors::black, 2);
        const char* reason = app->status == PackageSummaryStatus::identity_conflict
            ? "DUPLICATE APPLICATION ID"
            : app->status == PackageSummaryStatus::identity_audit_incomplete
                ? "IDENTITY CHECK INCOMPLETE"
                : "INVALID PACKAGE";
        display_.draw_text(18, 218, reason, hal::colors::red,
                           hal::colors::black, 1);
    }

    const char* description = app->description[0] == '\0'
                                  ? "No description provided."
                                  : app->description.data();
    std::size_t offset{};
    for (int line = 0; line < 5 && description[offset] != '\0'; ++line) {
        std::array<char, 43> text{};
        std::size_t length{};
        while (length < text.size() - 1U && description[offset + length] != '\0') {
            text[length] = description[offset + length];
            ++length;
        }
        offset += length;
        while (description[offset] == ' ') ++offset;
        display_.draw_text(18, 118 + line * 18, text.data(), hal::colors::white,
                           hal::colors::black, 1);
    }
    display_.draw_text(18, 230,
                       app->status == PackageSummaryStatus::launchable
                           ? "ENTER: LAUNCH" : "PACKAGE REJECTED",
                       app->status == PackageSummaryStatus::launchable
                           ? hal::colors::brand_orange : hal::colors::red,
                       hal::colors::black, 1);
    display_.draw_text(18, 252, "TAB/ESC: RETURN", hal::colors::muted,
                       hal::colors::black, 1);
    display_.draw_text(18, 286, app->path.data(), hal::colors::muted,
                       hal::colors::black, 1);
}

void Launcher::draw_install_progress(const AppSummary& app, const std::uint32_t completed,
                                     const std::uint32_t total) {
    display_.clear(hal::colors::black);
    display_.draw_text(18, 42, "INSTALLING", hal::colors::brand_blue,
                       hal::colors::black, 2);
    display_.draw_text(18, 78, app.display_name.data(), hal::colors::white,
                       hal::colors::black, 2);
    display_.fill_rectangle(18, 140, 284, 24, hal::colors::slate);
    const std::uint32_t width = total == 0U ? 0U
        : static_cast<std::uint32_t>((static_cast<std::uint64_t>(completed) * 280U) / total);
    display_.fill_rectangle(20, 142, static_cast<int>(std::min<std::uint32_t>(width, 280U)),
                            20, hal::colors::brand_orange);
    display_.draw_text(18, 184, "VERIFYING BEFORE COMMIT", hal::colors::muted,
                       hal::colors::black, 1);
}

const AppSummary* Launcher::selected_app() const {
    if (model_.count() == 0U) return nullptr;
    const auto selection = model_.selection(model_.selected());
    if (selection.kind != launcher::EntryKind::application ||
        selection.source_index >= listing_.app_count) return nullptr;
    return &apps_[selection.source_index];
}

}  // namespace calc::app
