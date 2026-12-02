#ifdef PICOOS_OTA
#include "ota/resident_download.hpp"
#include "ota/staged.hpp"
#endif
#include "app/usb_keyboard.hpp"
#include "app/launch_connectivity.hpp"
#include "app/battery_popup.hpp"
#include "app/foreground_suspend.hpp"
#include "app/launcher_shutdown.hpp"
#include "app/catalog.hpp"
#include "app/startup_logo.hpp"
#if defined(PICOOS_SCREEN_CAPTURE)
#include "app/remote_ui.hpp"
#endif
#include "app/audio.hpp"
#include "app/application_session.hpp"
#include "app/bluetooth.hpp"
#if defined(PICOOS_BLUETOOTH_DATA_VALIDATION)
#include "app/bluetooth_data_transport.hpp"
#include "app/bluetooth_hid_transport.hpp"
#include "app/bluetooth_client.hpp"
#include "app/bluetooth_serial.hpp"
#include "app/bluetooth_input.hpp"
#endif
#include "app/cache.hpp"
#include "app/faults.hpp"
#include "app/files.hpp"
#include "app/device_exchange.hpp"
#include "app/launcher.hpp"
#include "app/runner.hpp"
#include "app/network_time.hpp"
#include "app/package_resources.hpp"
#include "app/printer_store.hpp"
#include "app/share_store.hpp"
#include "app/smb_client.hpp"
#include "app/services.hpp"
#include "app/mainboard_memory.hpp"
#include "app/settings_store.hpp"
#include "app/smb_transport_probe.hpp"
#include "app/trampoline.h"
#include "app/wall_clock.hpp"
#include "app/update_status.hpp"
#include "app/usb_file_store.hpp"
#include "app/clock_validation.hpp"
#include "app/network_maintenance.hpp"
#include "app/network_validation.hpp"
#include "app/transport_validation.hpp"
#include "app/shared_validation.hpp"
#include "app/smb_validation.hpp"
#include "app/printing_validation.hpp"
#include "app/validation_features.hpp"
#include "app/w5500_backend.hpp"
#include "app/ethernet_settings.hpp"
#include "app/wifi_print_backend.hpp"
#include "app/wifi_printer_discovery.hpp"
#include "app/wifi_tcp_stream.hpp"
#include "app/tcp_router.hpp"
#include "app/wired_diagnostics.hpp"
#include "hal/display.hpp"
#include "hal/expansion_bus.hpp"
#include "hal/accessory_gpio.hpp"
#include "hal/application_flash.hpp"
#include "hal/application_ram.hpp"
#include "hal/keyboard.hpp"
#include "hal/libc_memory.hpp"
#include "hal/keyboard_startup.hpp"
#include "hal/secure_random.hpp"
#include "hal/storage.hpp"
#include "hal/storage_startup.hpp"

#include <hardware/watchdog.h>
#include <hardware/psram.h>
#include <calc/external_memory.hpp>
#include <calc/power_model.hpp>
#include <pico/cyw43_arch.h>
#include <pico/bootrom.h>
#include <pico/stdlib.h>
#include <pico/stdio_usb.h>

#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <FreeRTOS.h>
#include <task.h>

#if defined(PICOOS_STAGE2_VALIDATION)
#include "stage2_fixtures.hpp"
#endif
#if defined(PICOOS_VALIDATE_SHARED_PSRAM) && defined(PICOOS_EVERYDAY_FIRMWARE)
#error "Shared PSRAM requires an exact-package restricted fixture profile"
#endif

extern "C" {
extern std::uint8_t __psram_start__;
extern std::uint8_t __psram_end__;
}

namespace {

constexpr std::uint32_t battery_refresh_ms = 5'000;
constexpr std::uint32_t resource_report_ms = 30'000;
constexpr std::uint8_t diagnostics_key = 0x81U;
constexpr std::uint8_t diagnostics_page_key = 0x82U;
constexpr std::size_t maximum_discovered_apps = 8;
constexpr std::size_t maximum_discovered_folders = 8;
constexpr bool persistent_flash_mutation_enabled = calc::app::validation::storage;
#if defined(PICOOS_EVERYDAY_FIRMWARE)
constexpr bool everyday_firmware = true;
#else
constexpr bool everyday_firmware = false;
#endif
constexpr bool wired_only_test = calc::app::validation::wired;
// Everyday activation follows the accepted physical W5500 SSH test. Shared
// PSRAM remains disabled; a missing/invalid config never initializes the module.
constexpr bool wired_network_activation_enabled = everyday_firmware || wired_only_test;
constexpr const char* wired_configuration_path = everyday_firmware ? "0:/shared/wired.cfg" : nullptr;
// Everyday admission follows the integrated PicoCalc print/SMB acceptance.
// Both services remain Wi-Fi-only, independent of an app's TCP route selection.
constexpr bool device_printing_activation_enabled = everyday_firmware || calc::app::validation::printing;
constexpr bool device_file_exchange_activation_enabled = everyday_firmware || calc::app::validation::file_exchange;
// BTstack and its fixed-memory manager are integrated and measured, while the
// controller remains powered off and no capability is advertised until the
// pairing/Settings/profile and physical acceptance gates pass.
constexpr bool bluetooth_activation_enabled =
#if defined(PICOOS_BLUETOOTH_DATA_VALIDATION)
    true;
#else
    false;
#endif
constexpr std::size_t persistent_slot_count =
    calc::app::flash_store_persistent_slot_count_for(PICO_FLASH_SIZE_BYTES);
std::array<calc::app::AppSummary, maximum_discovered_apps> discovered_apps{};
std::array<calc::app::FolderSummary, maximum_discovered_folders> discovered_folders{};

#if defined(PICOOS_STAGE2_VALIDATION)
struct ValidationRunResult {
    const char* message;
    bool returned{};
    CalcResult app_result{CALC_ERROR_INVALID_STATE};
};

ValidationRunResult run_validation_fixture(const calc::app::AppSummary& summary,
                                   calc::app::CacheStorage flash,
                                   calc::app::Services& services, calc::app::FaultManager& faults,
                                   calc::hal::Keyboard& keyboard, calc::app::Files& files,
                                   calc::app::PackageResources& resources,
                                   calc::app::W5500Backend& wired, calc::app::NetworkTime& wifi,
                                   calc::app::bluetooth::Manager& bluetooth, calc::settings::TcpRoute route,
                                   std::uint32_t launch_flags = CALC_LAUNCH_FLAG_NONE) {
    using namespace calc;
    if (summary.status != app::PackageSummaryStatus::launchable)
        return {"LAUNCHABLE PACKAGE REQUIRED"};
    hal::ApplicationRamLease arena(hal::ApplicationRamLease::Use::application);
    if (!arena) return {"APP MEMORY IN USE"};
    const auto launch_started = get_absolute_time();
    app::ApplicationSession session(files, services);
    if(!session.prepare_for_loading()) {
        arena.cleanup_pending(true);
        return {"PREVIOUS APP CLEANUP PENDING"};
    }
    arena.cleanup_pending(false);
    app::LaunchConnectivity connectivity(wired,wifi,bluetooth,route);
    hal::ApplicationRam ram;
    const auto memory = ram.memory();
    app::Loader loader;
    // Large transient XIP installs need the same completed-work watchdog
    // servicing as pin/defrag. Never feed from a timer masking stalled I/O.
    const app::WorkProgress launch_progress{nullptr, [](void*) { watchdog_update(); }};
#if defined(PICOOS_TEMPORARY_DEMO_APPS) || defined(PICOOS_EVERYDAY_FIRMWARE)
    // Keep normal package/ABI/integrity,
    // allocation, recovery and service gates; omit the test-fixture identity gate.
    connectivity.apply(summary.startup_flags);
    auto prepared = loader.prepare(resources.file(), summary.path.data(), flash, memory, CALC_ABI_VERSION,
                                   nullptr, nullptr, launch_progress);
#else
    const auto first = std::find_if(stage2_fixtures.begin(), stage2_fixtures.end(),
        [&](const Stage2Fixture& candidate) {
            return std::strcmp(candidate.path, summary.path.data()) == 0;
        });
    if (first == stage2_fixtures.end())
        return {"ALLOWLISTED TEST PACKAGE REQUIRED"};
    auto prepared = loader.prepare(resources.file(), summary.path.data(), flash, memory, CALC_ABI_VERSION,
                                   &first->digest, &first->placement, launch_progress);
    for (auto fixture = first + 1; prepared.status == app::PrepareStatus::fixture_mismatch &&
                                  fixture != stage2_fixtures.end(); ++fixture) {
        if (std::strcmp(fixture->path, first->path) == 0) {
            prepared = loader.prepare(resources.file(), summary.path.data(), flash, memory, CALC_ABI_VERSION,
                                      &fixture->digest, &fixture->placement, launch_progress);
        }
    }
    if (prepared.status == app::PrepareStatus::fixture_mismatch) {
        resources.end();
        return {"USE THE EXACT TEST PACKAGE"};
    }
#endif
    if (prepared.status != app::PrepareStatus::ready && prepared.status != app::PrepareStatus::reused) {
        std::printf("stage2 prepare=%u package=%u validation=%u cache=%u memory=%u\n",
                    static_cast<unsigned>(prepared.status),
                    static_cast<unsigned>(prepared.package_open.status),
                    static_cast<unsigned>(prepared.package_open.validation_error),
                    static_cast<unsigned>(prepared.cache_install),
                    static_cast<unsigned>(prepared.memory_error));
        resources.end();
        return {"TEST PACKAGE REJECTED"};
    }
    // The SD package can change since the catalog scan. The verified package
    // owns the launch lease. Restricted fixtures acquire it only after admission.
    connectivity.apply(prepared.package.startup_flags);
    const CalcResult service_result = session.begin(prepared.package);
    std::printf("stage2 services=%d resources=%u\n", static_cast<int>(service_result),
                static_cast<unsigned>(prepared.package.resource_count));
    if (service_result != CALC_OK) {
        arena.cleanup_pending(!session.restore());
        return {"APP SERVICES NOT READY"};
    }
    // Refresh after SD validation and service binding before handing the stack off.
    watchdog_update();
    const auto placement = prepared.placement;
    std::printf("stage2 launch=%s placement=%s cache=%u prepare_ms=%lu\n", summary.display_name.data(),
                placement == capp::ApplicationPlacement::sram ? "SRAM" :
                placement == capp::ApplicationPlacement::pinned_xip ? "PINNED-XIP" : "XIP",
                static_cast<unsigned>(prepared.cache_install),
                static_cast<unsigned long>(absolute_time_diff_us(launch_started, get_absolute_time()) / 1000));
    if (placement != capp::ApplicationPlacement::sram) {
        std::printf("stage2 xip_address=0x%08lx entry_address=0x%08lx\n",
                    static_cast<unsigned long>(prepared.xip_address),
                    static_cast<unsigned long>(prepared.xip_address + prepared.package.entry_offset + 1U));
    }
    keyboard.reset_input_behavior();
    faults.begin_application(prepared.package.application_id);
    app::Runner runner;
    const auto result = runner.run(prepared, services.api(), memory, launch_flags,
        {&session, [](void* context) {
             return static_cast<decltype(session)*>(context)->restore();
         }});
    faults.end_application();
    arena.cleanup_pending(!session.restore() || result.status == app::RunStatus::cleanup_failed);
    watchdog_update();
    std::printf("stage2 returned status=%u app=%d\n", static_cast<unsigned>(result.status),
                static_cast<int>(result.application_result));
    if (result.status != app::RunStatus::returned) return {"STAGE 2 RUNTIME ERROR"};
    // Recents records use, not the app's business result. A normal return after
    // cancellation or an unavailable feature still means the app was opened.
    return {result.application_result == CALC_OK ? "STAGE 2 RETURNED" : "STAGE 2 APP ERROR", true, result.application_result};
}
#endif

template <std::size_t DestinationSize, std::size_t SourceSize>
bool copy_profile_text(std::array<char, DestinationSize>& destination,
                       const std::array<char, SourceSize>& source) {
    const auto end = std::find(source.begin(), source.end(), '\0');
    const std::size_t length = static_cast<std::size_t>(end - source.begin());
    if (end == source.end() || length >= destination.size()) return false;
    std::copy_n(source.begin(), length, destination.begin());
    destination[length] = '\0';
    return true;
}

struct ExternalMemoryStorage {
    void* data{};
    std::size_t size{};
};

enum class DiagnosticsPage : std::uint8_t {
    system,
    wired,
};

ExternalMemoryStorage available_external_memory() {
    if (!psram_is_available()) return {};
    const auto physical_start = reinterpret_cast<std::uintptr_t>(&__psram_start__);
    const auto allocated_end = reinterpret_cast<std::uintptr_t>(&__psram_end__);
    const std::size_t physical_size = psram_get_size();
    if (physical_start > UINTPTR_MAX - physical_size) return {};
    const auto physical_end = physical_start + physical_size;
    if (allocated_end < physical_start || allocated_end >= physical_end) return {};
    return {reinterpret_cast<void*>(allocated_end), physical_end - allocated_end};
}

#if defined(PIMORONI_PICO_PLUS2_W_RP2350)
constexpr const char* board_id = "pico-plus2w";
constexpr const char* board_name = "Pimoroni Pico Plus 2 W";
#else
constexpr const char* board_id = "pico2w";
constexpr const char* board_name = "Raspberry Pi Pico 2 W";
#endif

void draw_status(calc::hal::Display& display, int y, const char* label, bool success) {
    const auto color = success ? calc::hal::colors::green : calc::hal::colors::red;
    display.fill_rectangle(16, y, 288, 30, calc::hal::colors::slate);
    display.fill_rectangle(16, y, 6, 30, color);
    display.draw_text(32, y + 9, label, calc::hal::colors::white,
                      calc::hal::colors::slate, 2);
}

void draw_key(calc::hal::Display& display, const calc::hal::KeyEvent& event) {
    char message[32]{};
    std::snprintf(message, sizeof(message), "KEY %02X STATE %u", event.code,
                  static_cast<unsigned int>(event.state));
    display.fill_rectangle(16, 244, 288, 28, calc::hal::colors::slate);
    display.draw_text(28, 253, message, calc::hal::colors::amber,
                      calc::hal::colors::slate, 2);
}

void draw_battery(calc::hal::Display& display, const calc::hal::BatteryState& battery) {
    char message[32]{};
    using Status = calc::hal::BatteryState::Status;
    const char* label = "BATTERY ESTIMATE UNAVAILABLE";
    if (battery.status == Status::valid) {
        std::snprintf(message, sizeof(message), "BATTERY %u PCT %s", battery.percent,
                      battery.charging ? "CHG" : "BAT");
        label = message;
    } else if (battery.status == Status::absent) {
        label = "NO BATTERY";
    } else if (battery.status == Status::settling) {
        label = "BATTERY ESTIMATING";
    }
    display.fill_rectangle(16, 282, 288, 22, calc::hal::colors::black);
    display.draw_text(28, 287, label, calc::hal::colors::muted,
                      calc::hal::colors::black, 1);
}

void draw_diagnostics(calc::hal::Display& display, bool display_ready,
                      bool keyboard_ready, bool wireless_ready, bool storage_ready,
                      const char* storage_message,
                      const calc::app::BootFaultRecord& fault,
                      const std::uint32_t controller_build) {
    display.clear(calc::hal::colors::black);
    display.draw_text(100, 4, "Pic", calc::hal::colors::brand_blue,
                      calc::hal::colors::black, 6);
    display.draw_text(175, 7, "O", calc::hal::colors::brand_blue_shadow,
                      calc::hal::colors::black, 6);
    display.draw_text(172, 4, "OS", calc::hal::colors::brand_orange,
                      calc::hal::colors::black, 6);
    display.draw_text(120, 42, "PICOOS DIAGNOSTICS", calc::hal::colors::white,
                      calc::hal::colors::black, 1);
    // Keep the consumed boot record visible for faults away from USB logging.
    // Read-only: opening diagnostics must not clear or acknowledge safe mode.
    if (fault.reason != calc::app::FaultReason::none) {
        std::array<char, 48U> detail{};
        std::snprintf(detail.data(), detail.size(), "FAULT %u %s P%u PC %08lX",
                      static_cast<unsigned>(fault.reason),
                      fault.application_related ? "APP" : "OS",
                      static_cast<unsigned>(fault.activity),
                      static_cast<unsigned long>(fault.program_counter));
        display.draw_text(16, 53, detail.data(), calc::hal::colors::amber,
                          calc::hal::colors::black, 1);
        std::snprintf(detail.data(), detail.size(), "STATUS %08lX APP ID %08lX",
                      static_cast<unsigned long>(fault.status),
                      static_cast<unsigned long>(fault.application_fingerprint));
        display.draw_text(16, 62, detail.data(), calc::hal::colors::muted,
                          calc::hal::colors::black, 1);
    } else if (controller_build != 0U) {
        std::array<char, 40U> detail{};
        std::snprintf(detail.data(), detail.size(), "STOCK+ CONTROLLER %08lX",
                      static_cast<unsigned long>(controller_build));
        display.draw_text(16, 57, detail.data(), calc::hal::colors::amber,
                          calc::hal::colors::black, 1);
    }
    draw_status(display, 72, display_ready ? "DISPLAY READY" : "DISPLAY FAILED", display_ready);
    draw_status(display, 112, keyboard_ready ? "KEYBOARD READY" : "KEYBOARD FAILED",
                keyboard_ready);
    draw_status(display, 152, wired_only_test ? "WI-FI OFF: WIRED TEST" :
                wireless_ready ? "PICO W RADIO READY" : "PICO W RADIO FAILED",
                wired_only_test || wireless_ready);
    draw_status(display, 192, storage_message, storage_ready);
    display.draw_text(28, 229, "F1 HOME   F2 WIRED", calc::hal::colors::muted,
                      calc::hal::colors::black, 1);
}

void draw_wired_line(calc::hal::Display& display, const int y,
                     const char* text, const calc::hal::Color color) {
    display.fill_rectangle(16, y, 288, 27, calc::hal::colors::slate);
    display.fill_rectangle(16, y, 5, 27, color);
    display.draw_text(29, y + 9, text, calc::hal::colors::white,
                      calc::hal::colors::slate, 1);
}

calc::hal::Color wired_state_color(const calc::app::WiredDiagnosticState state) {
    if (state == calc::app::WiredDiagnosticState::ready)
        return calc::hal::colors::green;
    if (state == calc::app::WiredDiagnosticState::activation_locked)
        return calc::hal::colors::amber;
    return calc::hal::colors::red;
}

void draw_wired_diagnostics(
    calc::hal::Display& display, const bool enabled, const bool storage_ready,
    const calc::app::WiredSettingsLoadResult& settings,
    const calc::network::w5500::NetworkConfiguration& configuration,
    const CalcResult backend_result, const bool backend_available,
    const bool link_known, const bool link_up, const bool status_only = false) {
    const calc::app::WiredDiagnosticInput input{
        enabled, storage_ready, settings,
        backend_result, backend_available, link_known, link_up,
        backend_result==CALC_OK && configuration.ipv4_address==calc::network::Ipv4{}};
    const auto state = calc::app::evaluate_wired_diagnostics(input);
    static calc::network::Ipv4 last_address{};
    static calc::app::WiredDiagnosticState last_state{};
    static CalcResult last_result{};
    static bool last_link_known{}, last_link_up{};
    const bool address_changed = configuration.ipv4_address != last_address;
    if (status_only && !address_changed && state == last_state &&
        backend_result == last_result && link_known == last_link_known &&
        link_up == last_link_up) return;
    last_address = configuration.ipv4_address;
    last_state = state;
    last_result = backend_result;
    last_link_known = link_known;
    last_link_up = link_up;
    const auto color = wired_state_color(state);
    char line[48]{};

    if (!status_only) {
    display.clear(calc::hal::colors::black);
    display.draw_text(100, 4, "Pic", calc::hal::colors::brand_blue,
                      calc::hal::colors::black, 6);
    display.draw_text(175, 7, "O", calc::hal::colors::brand_blue_shadow,
                      calc::hal::colors::black, 6);
    display.draw_text(172, 4, "OS", calc::hal::colors::brand_orange,
                      calc::hal::colors::black, 6);
    display.draw_text(111, 42, "WIRED NETWORK", calc::hal::colors::white,
                      calc::hal::colors::black, 1);
    }

    display.fill_rectangle(16, 62, 288, 36, calc::hal::colors::slate);
    display.fill_rectangle(16, 62, 7, 36, color);
    display.draw_text(31, 75, calc::app::wired_diagnostic_state_text(state), color,
                      calc::hal::colors::slate, 2);

    if (!status_only) {
    draw_wired_line(display, 106,
                    enabled ? "ACTIVATION ENABLED"
                                                     : "ACTIVATION LOCKED",
                    enabled ? calc::hal::colors::green
                                                     : calc::hal::colors::amber);
    if (!storage_ready) {
        std::snprintf(line, sizeof(line), "SETTINGS NOT CHECKED - SD OFFLINE");
    } else {
        std::snprintf(line, sizeof(line), "SETTINGS %s",
                      calc::app::wired_settings_load_status_text(settings.status));
    }
    draw_wired_line(display, 137, line,
                    settings.status == calc::app::WiredSettingsLoadStatus::ready
                        ? calc::hal::colors::green : calc::hal::colors::red);
    }

    if (!status_only || address_changed) {
    if (settings.status == calc::app::WiredSettingsLoadStatus::ready) {
        std::snprintf(line, sizeof(line), "IP %u.%u.%u.%u",
                      configuration.ipv4_address[0], configuration.ipv4_address[1],
                      configuration.ipv4_address[2], configuration.ipv4_address[3]);
    } else {
        std::snprintf(line, sizeof(line), "IP --");
    }
    draw_wired_line(display, 168, line, calc::hal::colors::muted);
    }

    if (!status_only) {
    if (settings.status == calc::app::WiredSettingsLoadStatus::ready) {
        std::snprintf(line, sizeof(line), "MAC %02X:%02X:%02X:%02X:%02X:%02X",
                      configuration.mac_address[0], configuration.mac_address[1],
                      configuration.mac_address[2], configuration.mac_address[3],
                      configuration.mac_address[4], configuration.mac_address[5]);
    } else {
        std::snprintf(line, sizeof(line), "MAC --");
    }
    draw_wired_line(display, 199, line, calc::hal::colors::muted);
    }

    if (!enabled) {
        std::snprintf(line, sizeof(line), "MODULE NOT PROBED");
    } else if (backend_result != CALC_OK || (!backend_available && !input.acquiring_address)) {
        std::snprintf(line, sizeof(line), "MODULE FAILED (%d)",
                      static_cast<int>(backend_result));
    } else {
        std::snprintf(line, sizeof(line), "MODULE READY");
    }
    draw_wired_line(display, 230, line,
                    backend_available ? calc::hal::colors::green
                                      : enabled
                                          ? calc::hal::colors::red
                                          : calc::hal::colors::amber);

    std::snprintf(line, sizeof(line), "LINK %s",
                  !link_known ? "NOT TESTED" : link_up ? "UP" : "DOWN");
    draw_wired_line(display, 261, line,
                    !link_known ? calc::hal::colors::muted
                                : link_up ? calc::hal::colors::green
                                          : calc::hal::colors::red);
    if (!status_only) display.draw_text(28, 299, "F1 HOME   F2 SYSTEM", calc::hal::colors::muted,
                      calc::hal::colors::black, 1);
}

}  // namespace

#if defined(PICOOS_CONTROLLER_UPDATE)
#include "app/controller_update.hpp"
#include "app/controller_rtc_validation.hpp"
#endif

int picoos_shell_main() {
    calc::app::usb_keyboard_initialize();
    stdio_init_all();
    sleep_ms(50);

    // These services live for the entire shell lifetime. Keep their storage in
    // resident RAM, not the 16 KiB task stack shared by nested OS operations.
    // Function-local statics preserve initialization order after RTOS startup.
    static calc::app::FaultManager fault_manager;
    const calc::app::BootFaultRecord boot_fault = fault_manager.consume_boot_record();
    fault_manager.install_handlers();
    bool safe_mode = boot_fault.reason != calc::app::FaultReason::none;

    static calc::hal::Display display;
    static calc::hal::Storage storage;
    const bool display_ready = display.initialize();
#if defined(PICOOS_CONTROLLER_UPDATE)
    calc::app::controller_update_boot(display, storage);
#endif
    display.clear(calc::hal::colors::black);
    // The compact boot wordmark follows the master PicOS brand: cobalt "Pic",
    // orange "OS", and a blue offset echo behind the transition O.
    display.draw_text(100, 4, "Pic", calc::hal::colors::brand_blue,
                      calc::hal::colors::black, 6);
    display.draw_text(175, 7, "O", calc::hal::colors::brand_blue_shadow,
                      calc::hal::colors::black, 6);
    display.draw_text(172, 4, "OS", calc::hal::colors::brand_orange,
                      calc::hal::colors::black, 6);
    display.draw_text(120, 42, "PICOOS HARDWARE CHECK", calc::hal::colors::white,
                      calc::hal::colors::black, 1);

    draw_status(display, 72, display_ready ? "DISPLAY READY" : "DISPLAY FAILED", display_ready);

    static calc::hal::Keyboard keyboard;
    keyboard.initialize();
    bool keyboard_ready = keyboard.probe();
    if (keyboard_ready) {
        static_cast<void>(keyboard.set_backlight(96));
    }
    draw_status(display, 112, keyboard_ready ? "KEYBOARD READY" : "KEYBOARD FAILED", keyboard_ready);

    static calc::hal::SecureRandom secure_random;
    const bool secure_random_ready = secure_random.initialize();

    // Wired acceptance must never silently succeed over Wi-Fi.
    if (wired_only_test) {
        gpio_init(CYW43_DEFAULT_PIN_WL_REG_ON);
        gpio_put(CYW43_DEFAULT_PIN_WL_REG_ON, false);
        gpio_set_dir(CYW43_DEFAULT_PIN_WL_REG_ON, GPIO_OUT);
    }
    const int wireless_result = wired_only_test ? -1 : cyw43_arch_init();
    const bool wireless_ready = wireless_result == 0;
    static calc::app::bluetooth::Manager bluetooth_manager;
    const bool bluetooth_manager_ready =
        bluetooth_manager.initialize(wireless_ready, bluetooth_activation_enabled);
    // Retain the dormant wired backend for compile/link and budget proof. This
    // false probe performs no SPI or network operation and advertises nothing.
    static_cast<void>(calc::app::w5500_backend_link_probe(false));
    // Keeps the complete client operation set in the resident image. The
    // probe is never allowed to contact its documentation-only test address.
    static_cast<void>(calc::app::smb_transport_link_probe(false));
    draw_status(display, 152, wired_only_test ? "WI-FI OFF: WIRED TEST" :
                wireless_ready ? "PICO W RADIO READY" : "PICO W RADIO FAILED",
                wired_only_test || wireless_ready);

    calc::hal::StorageStatus storage_status{};
    bool storage_ready = false;
    for (unsigned attempt = 1; attempt <= 3; ++attempt) {
        storage_status = storage.initialize();
        storage_ready = storage_status == calc::hal::StorageStatus::ready;
        std::printf("sd_startup attempt=%u phase=%s fat=%d ready=%s\n", attempt,
                    storage.last_phase(), storage.last_result(), storage_ready ? "yes" : "no");
        if (storage_ready) break;
        draw_status(display, 192, "SD WAITING - RETRYING", false);
        if (attempt < 3) sleep_ms(500);
    }
    static calc::app::UsbFileStore usb_file_store;
    bool usb_files_ready = storage_ready && usb_file_store.recover();
    static calc::usb_transfer::Session usb_files(usb_file_store,
        [](void*,const char* line) { std::printf("\n%s\n",line); },nullptr,
#if defined(PICOOS_CONTROLLER_UPDATE)
        calc::usb_transfer::test_bit(calc::usb_transfer::Test::controller_rtc) |
        calc::usb_transfer::test_bit(calc::usb_transfer::Test::controller_power) |
        calc::usb_transfer::test_bit(calc::usb_transfer::Test::controller_sleep) |
        calc::usb_transfer::test_bit(calc::usb_transfer::Test::shutdown) |
#endif
        (
        calc::app::validation::shared_psram ?
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::psram_shared) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::psram_off) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::psram) :
        calc::app::validation::psram ?
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::psram_isolated) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::psram_off) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::psram) :
        device_printing_activation_enabled ?
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::pdf) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::files) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::resources) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::loader) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::print_default) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::print_cancel) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::clock) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::wifi_recover) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::transport) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::shared) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::transport_fast) |
            calc::usb_transfer::test_bit(calc::usb_transfer::Test::print_capture) |
            (device_file_exchange_activation_enabled ? calc::usb_transfer::test_bit(calc::usb_transfer::Test::smb) : 0U) :
        device_file_exchange_activation_enabled ? calc::usb_transfer::file_exchange_test_mask :
        calc::app::validation::storage ? calc::usb_transfer::storage_test_mask : 0U));
    static calc::hal::ApplicationFlash application_flash;
    const calc::app::CacheRecoveryResult cache_recovery =
        calc::app::recover_cache(application_flash.storage());
    if (cache_recovery == calc::app::CacheRecoveryResult::storage_error) safe_mode = true;
    static calc::settings::Values os_settings{};
    static calc::app::SettingsStore settings_store;
    static calc::app::PrinterStore printer_store;
    static calc::print::Manager printer_manager;
    static calc::app::ShareStore share_store;
    static calc::shares::Manager share_manager;
    calc::app::SettingsLoadStatus settings_status = calc::app::SettingsLoadStatus::defaulted;
    if (storage_ready) {
        settings_status = settings_store.load(os_settings);
        if (settings_status == calc::app::SettingsLoadStatus::defaulted) {
            static_cast<void>(settings_store.save(os_settings));
        }
        if (keyboard_ready) {
            static_cast<void>(keyboard.set_backlight(os_settings.brightness));
            static_cast<void>(keyboard.set_lcd_backlight(os_settings.lcd_brightness));
        }
        static_cast<void>(printer_manager.begin(printer_store.catalog_store()));
        static_cast<void>(share_manager.begin(share_store.catalog_store()));
    }
    char storage_message[36]{};
    std::size_t app_count = 0;
    if (storage_ready) {
        const calc::app::Catalog catalog;
        const auto listing = catalog.scan_directory("0:/apps", discovered_apps,
                                                    discovered_folders);
        app_count = listing.app_count;
        std::snprintf(storage_message, sizeof(storage_message), "SD READY %u ITEMS",
                      static_cast<unsigned int>(listing.app_count + listing.folder_count));
    } else if (storage_status == calc::hal::StorageStatus::no_filesystem) {
        std::snprintf(storage_message, sizeof(storage_message), "SD NEEDS FAT32");
    } else if (storage_status == calc::hal::StorageStatus::no_card) {
        std::snprintf(storage_message, sizeof(storage_message), "SD NOT READY");
    } else {
        std::snprintf(storage_message, sizeof(storage_message), "SD IO ERROR");
    }
    draw_status(display, 192, storage_message, storage_ready);
    if (app_count > 0U) {
        const auto& first_app = discovered_apps[0];
        display.draw_indexed_icon(20, 236, first_app.palette, first_app.pixels,
                                  first_app.transparent_index_zero, calc::hal::colors::black);
        display.draw_text(64, 240, first_app.display_name.data(), calc::hal::colors::white,
                          calc::hal::colors::black, 2);
        display.draw_text(64, 260, first_app.version.data(), calc::hal::colors::muted,
                          calc::hal::colors::black, 1);
    } else {
        display.draw_text(28, 229, "PRESS KEYS", calc::hal::colors::muted,
                          calc::hal::colors::black, 2);
    }

    calc::network::w5500::NetworkConfiguration wired_configuration{};
    calc::network::IpSettings wired_addressing{};
    calc::app::WiredSettingsLoadResult wired_settings{};
    if (storage_ready) {
        wired_settings = calc::app::load_wired_configuration(wired_configuration, wired_configuration_path,&wired_addressing);
    } else {
        wired_settings.status = calc::app::WiredSettingsLoadStatus::read_error;
    }
    static calc::hal::AlignedW5500Spi wired_spi;
    static calc::app::W5500Backend wired_backend(wired_spi);
    // No late automatic pin takeover if SD/preferences were unreadable at boot.
    const bool header_known=storage_ready && (settings_status==calc::app::SettingsLoadStatus::loaded ||
        settings_status==calc::app::SettingsLoadStatus::defaulted);
    const bool gpio_header=everyday_firmware && header_known && os_settings.gpio_header;
    const bool wired_active=wired_network_activation_enabled && header_known && !gpio_header;
    const auto wired_profile_result = gpio_header ?
        calc::hal::expansion_bus().configure(calc::expansion::Profile::external_only) : wired_active ?
        calc::hal::expansion_bus().configure(calc::expansion::Profile::aligned_memory_w5500) :
        static_cast<CalcResult>(CALC_OK);
    CalcResult wired_backend_result = CALC_ERROR_UNSUPPORTED;
    bool wired_link_known = false;
    bool wired_link_up = false;
    if (wired_active && wired_profile_result == CALC_OK &&
        wired_settings.status == calc::app::WiredSettingsLoadStatus::ready) {
        wired_backend_result = wired_addressing.dhcp? wired_backend.initialize_dhcp(wired_configuration.mac_address)
            : wired_backend.initialize(wired_configuration, 1'000'000U, true,calc::network::EthernetLinkMode::fixed10_half,wired_addressing.dns);
        if (wired_backend_result == CALC_OK) {
            const CalcResult link_result = wired_backend.link_up(wired_link_up);
            wired_link_known = link_result == CALC_OK;
            if (link_result != CALC_OK) wired_backend_result = link_result;
        }
    }

    std::printf("PicoOS %s PicoCalc hardware bring-up started.\n", PICOOS_VERSION);
#if defined(PICOOS_STAGE2_VALIDATION)
    std::printf("native_launch=%s\n", fixture_launch_mode);
    std::printf("validation_features storage=%u printing=%u file_exchange=%u\n",
                static_cast<unsigned>(persistent_flash_mutation_enabled),
                static_cast<unsigned>(device_printing_activation_enabled),
                static_cast<unsigned>(device_file_exchange_activation_enabled));
#else
    std::printf("native_launch=locked\n");
#endif
    std::printf("board=%s name=\"%s\" flash_bytes=%u psram_bytes=%u psram=%s\n",
                board_id, board_name, static_cast<unsigned>(PICO_FLASH_SIZE_BYTES),
                static_cast<unsigned>(psram_get_size()),
                psram_is_available() ? "ready" : "absent");
    std::printf("display=%s keyboard=%s radio=%s storage=%s watchdog_reboot=%s\n",
                display_ready ? "ready" : "failed", keyboard_ready ? "ready" : "failed",
                wired_only_test ? "disabled-for-wired-test" : wireless_ready ? "ready" : "failed", storage_ready ? "ready" : "failed",
                watchdog_caused_reboot() ? "yes" : "no");
    std::printf("bluetooth_activation=%s manager=%s initialized=%s\n",
                bluetooth_activation_enabled ? "enabled" : "locked",
                calc::app::bluetooth::status_text(bluetooth_manager.status()),
                bluetooth_manager_ready ? "yes" : "no");
    std::printf("settings=%u sequence=%u\n", static_cast<unsigned>(settings_status),
                static_cast<unsigned>(os_settings.sequence));
    std::printf("keyboard_controller_build=0x%08lx input=%s\n",
                static_cast<unsigned long>(keyboard.controller_build_id()),
                keyboard.extended_input() ? "physical-events" : "stock-fifo");
    std::printf("usb_files=%s protocol=PFT1\n",usb_files_ready ? "ready" : "unavailable");
    const auto print_recovery_status = [&] {
        std::printf("boot_fault=%u app=%s pc=0x%08x status=0x%08x fingerprint=0x%08x cache=%u safe_mode=%s phase=%u\n",
                static_cast<unsigned>(boot_fault.reason),
                boot_fault.application_related ? "yes" : "no",
                static_cast<unsigned>(boot_fault.program_counter),
                static_cast<unsigned>(boot_fault.status),
                static_cast<unsigned>(boot_fault.application_fingerprint),
                static_cast<unsigned>(cache_recovery), safe_mode ? "yes" : "no",
                static_cast<unsigned>(boot_fault.activity));
    };
    print_recovery_status();
    std::printf("wired_activation=%s settings=\"%s\" backend=%d link=%s\n",
                wired_active ? "enabled" : "locked",
                storage_ready
                    ? calc::app::wired_settings_load_status_text(wired_settings.status)
                    : "not checked - storage unavailable",
                static_cast<int>(wired_backend_result),
                !wired_link_known ? "not tested" : wired_link_up ? "up" : "down");

    static calc::app::Catalog launcher_catalog([] { watchdog_update(); });
    launcher_catalog.set_available(storage_ready);
    static calc::app::WallClock wall_clock;
    static_cast<void>(wall_clock.set_utc_offset(os_settings.utc_offset_minutes));
    if (os_settings.manual_time_configured) {
        static_cast<void>(wall_clock.set_saved(os_settings.manual_unix_seconds,
                                                os_settings.utc_offset_minutes));
    }
    static calc::app::NetworkTime network_time(wall_clock);
    bool network_time_started = network_time.start_from_sd(wireless_ready, storage_ready);
    static calc::app::NetworkMaintenance network_maintenance(network_time, wall_clock, keyboard);
    bool network_background = network_maintenance.start();
    std::printf("network_maintenance=%s\n", network_background ? "background" : "foreground/disabled");
    static calc::app::WifiTcpStreamBackend wifi_tcp_stream(network_time,
                                                           network_time_started);
    std::printf("network_time=%s config=%s\n", network_time_started ? "connecting" : "disabled",
                calc::network::config_error_text(network_time.config_error()));
    static calc::app::SmbClient smb_client(network_time);
    const auto import_configured_share = [&] {
    if (network_time.config().smb_enabled() &&
        share_manager.catalog().count == 0U) {
        const calc::network::Config& config = network_time.config();
        calc::shares::Profile profile{};
        const bool copied = copy_profile_text(profile.display_name, config.smb_share) &&
                            copy_profile_text(profile.server, config.smb_server) &&
                            copy_profile_text(profile.share, config.smb_share) &&
                            copy_profile_text(profile.user, config.smb_user) &&
                            copy_profile_text(profile.password, config.smb_password) &&
                            copy_profile_text(profile.domain, config.smb_domain) &&
                            copy_profile_text(profile.root, config.smb_root);
        if (copied) {
            std::size_t profile_index{};
            if (share_manager.upsert(profile, profile_index) == CALC_OK)
                static_cast<void>(share_manager.make_default(profile_index));
        }
    }
    };
    if (storage_ready) import_configured_share();
    static calc::app::Audio audio;
    static calc::app::PackageResources package_resources;
    static calc::app::WifiPrintBackend wifi_print_backend(network_time, storage_ready);
    static calc::app::WifiPrinterDiscovery wifi_printer_discovery(network_time);
    static calc::print::Service print_service;
    CalcResult print_service_result = CALC_ERROR_UNSUPPORTED;
    if (device_printing_activation_enabled && wifi_print_backend.available()) {
        print_service_result = print_service.begin(printer_manager,
                                                   wifi_print_backend.callbacks());
    }
    std::printf("print_activation=%s service=%d\n",
                device_printing_activation_enabled ? "enabled" : "locked",
                static_cast<int>(print_service_result));
    static calc::app::Files application_files;
    application_files.set_store_backend(usb_file_store);
    static calc::app::NetworkWorker network_worker;
    static calc::app::DevicePrint device_print(print_service, network_worker);
    static calc::app::SdExchangeProvider shared_exchange_provider;
    // Reserve transfer buffers only for admitted services or restricted proofs.
    static calc::app::DeviceExchange* device_exchange = []() -> calc::app::DeviceExchange* {
        if constexpr(device_file_exchange_activation_enabled || !everyday_firmware){
            static calc::app::DeviceExchange exchange(application_files,shared_exchange_provider,share_manager,&smb_client);
            return &exchange;
        }else return nullptr;
    }();
    std::printf("file_exchange_activation=%s smb_transport=%s\n",
                device_file_exchange_activation_enabled ? "enabled" : "locked",
                smb_client.available() ? "ready" : "waiting-for-wifi");
    const ExternalMemoryStorage external_storage = available_external_memory();
    static calc::memory::ExternalArena external_memory(external_storage.data, external_storage.size);
    static calc::app::MainboardMemory* mainboard_memory = []() -> calc::app::MainboardMemory* {
        if constexpr(calc::app::validation::shared_psram) {
            static calc::app::MainboardMemory memory(calc::hal::SerialPsram::Mode::shared_candidate);
            return &memory;
        } else if constexpr(wired_network_activation_enabled)return nullptr;
        else {static calc::app::MainboardMemory memory;return &memory;}
    }();
    static calc::app::TcpRouter tcp_router(wired_backend, wifi_tcp_stream, os_settings.tcp_route,
        [](void*) -> std::uint64_t { return time_us_64() / 1'000U; }, nullptr,
        [](void* context) {
            auto& wired = *static_cast<calc::app::W5500Backend*>(context);
            wired.poll();
            bool linked = false;
            return wired.available() && wired.link_up(linked) == CALC_OK && linked;
        }, &wired_backend,secure_random_ready?secure_random.api():nullptr);
    static calc::app::Services application_services(
        display, keyboard, storage_ready ? application_files.api() : nullptr,
        wall_clock.api(), &audio,
        storage_ready ? application_files.shared_api() : nullptr,
        external_memory.available() ? &external_memory : nullptr,
        everyday_firmware ? static_cast<calc::app::TcpStreamProvider*>(&tcp_router) :
        wired_active && wired_backend.available()
            ? static_cast<calc::app::TcpStreamProvider*>(&wired_backend)
            : !wired_only_test && wifi_tcp_stream.available()
                  ? static_cast<calc::app::TcpStreamProvider*>(&wifi_tcp_stream)
                  : nullptr,
        device_printing_activation_enabled && print_service.available()
            ? &device_print : nullptr,
        storage_ready ? &package_resources : nullptr,
        device_file_exchange_activation_enabled && storage_ready
            ? device_exchange : nullptr,
        secure_random_ready ? secure_random.api() : nullptr, &network_worker,
        mainboard_memory
    );
    // Allocate the broker only for this explicit header mode, not every boot.
    static calc::hal::AccessoryGpio* gpio_accessory = gpio_header && wired_profile_result==CALC_OK
        ? new(std::nothrow) calc::hal::AccessoryGpio : nullptr;
    if(gpio_accessory)application_services.set_accessory(gpio_accessory->api(),gpio_accessory,
        [](void* p){return static_cast<calc::hal::AccessoryGpio*>(p)->reclaim();});
    static calc::app::LocalDatagrams local_datagrams(wired_active ? &wired_backend : nullptr,
        wireless_ready && !wired_only_test ? &network_time : nullptr);
    application_services.set_datagram_provider(wired_active || (wireless_ready && !wired_only_test) ? &local_datagrams : nullptr);
#if defined(PICOOS_BLUETOOTH_DATA_VALIDATION)
    static calc::app::bluetooth::DataTransport bluetooth_data(bluetooth_manager);
    static calc::app::bluetooth::HidTransport bluetooth_hid(bluetooth_manager,[]()->std::uint8_t{
        calc::hal::BatteryState value{};
        if(!keyboard.read_battery(value))return 255;
        if(value.status==calc::hal::BatteryState::Status::absent)return 0;
        return value.status==calc::hal::BatteryState::Status::valid?value.percent:255;
    });
    static calc::app::bluetooth::ClientTransport bluetooth_client(bluetooth_manager);
    static calc::app::bluetooth::SerialTransport bluetooth_serial(bluetooth_manager);
    static calc::app::bluetooth::InputTransport bluetooth_input(bluetooth_manager);
    if(wireless_ready)application_services.set_bluetooth_input(bluetooth_input.api(),&bluetooth_input,
        [](void* p){static_cast<calc::app::bluetooth::InputTransport*>(p)->app_exit();});
    if(wireless_ready)application_services.set_bluetooth_serial(bluetooth_serial.api(),&bluetooth_serial,
        [](void* p){static_cast<calc::app::bluetooth::SerialTransport*>(p)->app_exit();});
    if(wireless_ready)application_services.set_ble_client(bluetooth_client.api(),&bluetooth_client,
        [](void* p){static_cast<calc::app::bluetooth::ClientTransport*>(p)->app_exit();});
    static_cast<void>(bluetooth_manager.set_enabled(os_settings.bluetooth_enabled));
    if(wireless_ready)application_services.set_bluetooth_hid(bluetooth_hid.api(),&bluetooth_hid,
        [](void* p){static_cast<calc::app::bluetooth::HidTransport*>(p)->app_exit();},
        [](void* p){static_cast<calc::app::bluetooth::HidTransport*>(p)->poll();});
    if (wireless_ready) application_services.set_ble_data(bluetooth_data.api(), &bluetooth_data,
        [](void* context){static_cast<calc::app::bluetooth::DataTransport*>(context)->app_exit();});
#endif
    static_cast<void>(application_services.api());
    calc::app::EthernetSettings ethernet_settings(wired_backend,wired_addressing,wired_configuration,
        wired_settings,wired_backend_result,storage_ready,wired_active && wired_profile_result==CALC_OK,
        wired_configuration_path);
    application_services.set_network_poll(&ethernet_settings,[](void* context){static_cast<calc::app::EthernetSettings*>(context)->poll();});
    // The resident router chooses per open and pins each established socket.
    const auto select_application_network = [&]() -> CalcResult {
        if (!everyday_firmware) return CALC_OK;
        const auto result = application_services.select_tcp_stream(&tcp_router);
        std::printf("app_tcp_route=%s result=%d\n",
            calc::settings::tcp_route_text(os_settings.tcp_route), static_cast<int>(result));
        return result;
    };
    const calc::app::update::Report update_report = calc::app::update::load(storage_ready);
    static calc::app::Launcher launcher(display, launcher_catalog, discovered_apps,
                                 discovered_folders, wall_clock, os_settings,
                                 storage_ready ? &settings_store : nullptr, update_report,
                                 printer_manager,
                                 device_printing_activation_enabled
                                     ? &wifi_printer_discovery : nullptr,
                                 share_manager,
                                 device_file_exchange_activation_enabled
                                     ? &smb_client : nullptr,
                                 network_worker,
                                 bluetooth_manager,
                                 application_flash.storage(), persistent_slot_count,
                                 persistent_flash_mutation_enabled,
                                 network_time.wifi_settings(), application_services.api()->display);
    launcher.set_storage_available(storage_ready);
#if defined(PICOOS_OTA) && defined(PICOOS_CONTROLLER_UPDATE)
    launcher.set_updatable_controller(keyboard.controller_updatable() ? keyboard.controller_build_id() : 0);
#endif
    if (display_ready) keyboard.set_battery_popup_handler([] {
        calc::hal::BatteryState battery{};
        static_cast<void>(keyboard.read_battery(battery));
        calc::app::show_battery_popup(display,battery,[]{ keyboard.wait_for_battery_popup(); });
    });
    keyboard.set_lcd_shortcut_handler([](int direction) {
        const auto value = calc::settings::adjust_lcd_brightness(os_settings.lcd_brightness, direction);
        if (keyboard.set_lcd_backlight(value)) launcher.set_shortcut_brightness(value, usb_files.active());
    });
    if(everyday_firmware)launcher.set_ethernet_settings(ethernet_settings.interface());
    bool catalog_startup_ready = launcher.open_root();
    sleep_ms(800);
    if (display_ready && !safe_mode) {
        calc::app::draw_startup_logo(display);
        sleep_ms(2'000);
    }
#if defined(PICOOS_STAGE2_VALIDATION)
    launcher.draw(safe_mode ? "SAFE MODE" : everyday_firmware ? nullptr : "VALIDATION TEST FIRMWARE");
#else
    launcher.draw(safe_mode ? "SAFE MODE" : nullptr);
#endif
    const bool keyboard_worker_started = keyboard_ready && keyboard.start_polling();
    if (keyboard_ready && !keyboard_worker_started)
        std::printf("keyboard_worker=unavailable\n");
    calc::hal::KeyboardStartup keyboard_startup(keyboard_ready, keyboard_worker_started,
                                               time_us_64() / 1000U);

    watchdog_enable(8'000, true);
    absolute_time_t next_battery_refresh = make_timeout_time_ms(0);
    calc::hal::BatteryState displayed_battery{};
    bool battery_row_drawn = false;
    absolute_time_t next_resource_report = make_timeout_time_ms(resource_report_ms);
    calc::power::IdleBacklight backlight_power;
    backlight_power.configure(os_settings.dim_timeout_seconds, time_us_64() / 1'000U);
    calc::hal::StatusLed status_led{wireless_ready, [] { return gpio_get_out_level(CYW43_DEFAULT_PIN_WL_REG_ON); }};
    calc::app::ForegroundSuspend foreground_suspend{keyboard,os_settings,backlight_power,
        network_maintenance,network_background,usb_files};
    calc::app::StandbyServices standby_services{network_time,network_worker,tcp_router,
        wired_backend,bluetooth_manager,smb_client,audio,network_maintenance,local_datagrams,wireless_ready};
    foreground_suspend.display=&display;
    foreground_suspend.standby=&standby_services;
    foreground_suspend.status_led=&status_led;
#if defined(PICOOS_BLUETOOTH_DATA_VALIDATION)
    foreground_suspend.extra_context=&bluetooth_hid;
    foreground_suspend.quiet_outputs=[](void* p){static_cast<calc::app::bluetooth::HidTransport*>(p)->suspend_outputs();};
    foreground_suspend.extra_poll=[](void* p){static_cast<calc::app::bluetooth::HidTransport*>(p)->poll();};
#endif
    keyboard.set_power_handler(&foreground_suspend,[](void* p){static_cast<calc::app::ForegroundSuspend*>(p)->run();},
        [](void* p){return static_cast<calc::app::ForegroundSuspend*>(p)->ready();}, &os_settings.standby_seconds);

    bool showing_diagnostics = false;
    std::uint64_t longest_key_dispatch_us{};
    DiagnosticsPage diagnostics_page = DiagnosticsPage::system;
    bool usb_catalog_preserved = false;
    const auto close_usb_view = [&]() {
        launcher.finish_deferred_brightness_save();
        if (usb_catalog_preserved && !usb_file_store.catalog_refresh_needed()) {
            launcher.draw_catalog_status(safe_mode ? "SAFE MODE" : nullptr);
        } else {
            static_cast<void>(launcher.open_root());
            usb_file_store.acknowledge_catalog_refresh();
            launcher.invalidate_display();
            launcher.draw(safe_mode ? "SAFE MODE" : nullptr);
        }
        usb_catalog_preserved = false;
    };
    calc::hal::StorageStartup storage_startup(storage_ready, time_us_64() / 1000U);
    unsigned catalog_retries{};
#if defined(PICOOS_BLUETOOTH_DATA_VALIDATION)
    launcher.set_bluetooth_host(&bluetooth_hid,
        [](void* p){return static_cast<calc::app::bluetooth::HidTransport*>(p)->begin_pairing();},
        [](void* p){static_cast<calc::app::bluetooth::HidTransport*>(p)->cancel_pairing();});
#endif
    bool shutdown_requested{};
    std::uint64_t next_catalog_retry = time_us_64() / 1000U + 5000U;
    while (true) {
        watchdog_update();
        keyboard.handle_power_button();
        if(shutdown_requested){
            shutdown_requested=false;
            calc::app::LauncherShutdown shutdown{keyboard,storage,settings_store,os_settings,
                application_services,application_files,network_maintenance,network_worker,
                usb_files,bluetooth_manager,smb_client,storage_ready,network_background};
            shutdown.ui_context=&launcher;
            shutdown.status_led=&status_led;
            shutdown.drain_ui=[](void* context){static_cast<void>(static_cast<calc::app::Launcher*>(context)->poll_network_settings());};
            if(shutdown.confirm(display))static_cast<void>(shutdown.run(0,0));
            showing_diagnostics=false;
            launcher.invalidate_display();launcher.draw("SHUTDOWN CANCELLED OR UNAVAILABLE");
            continue;
        }
        // Never remount a volume which was already admitted. This path only
        // runs before any SD app/file service could have opened a handle, and
        // waits until Settings, diagnostics, USB and worker activity are idle.
        bool storage_idle = !showing_diagnostics && launcher.catalog_visible() &&
                            !network_worker.busy() && !usb_files.active();
#if defined(PICOOS_SCREEN_CAPTURE)
        storage_idle = storage_idle && !calc::remote_ui::active();
#endif
        if (storage_startup.due(time_us_64() / 1000U, storage_idle)) {
            storage_status = storage.initialize();
            storage_ready = storage_status == calc::hal::StorageStatus::ready;
            storage_startup.attempted(storage_ready, time_us_64() / 1000U);
            std::printf("sd_recovery phase=%s fat=%d ready=%s\n", storage.last_phase(),
                        storage.last_result(), storage_ready ? "yes" : "no");
            if (storage_ready) {
                usb_files_ready = usb_file_store.recover();
                settings_status = settings_store.load(os_settings);
                if (settings_status == calc::app::SettingsLoadStatus::defaulted)
                    static_cast<void>(settings_store.save(os_settings));
                static_cast<void>(printer_manager.begin(printer_store.catalog_store()));
                static_cast<void>(share_manager.begin(share_store.catalog_store()));
                static_cast<void>(wall_clock.set_utc_offset(os_settings.utc_offset_minutes));
                if (os_settings.manual_time_configured)
                    static_cast<void>(wall_clock.set_saved(os_settings.manual_unix_seconds,
                        os_settings.utc_offset_minutes));
                network_time_started = network_time.start_from_sd(wireless_ready, true);
                import_configured_share();
                network_background = network_maintenance.start();
                wifi_tcp_stream.enable_after_storage_recovery(network_time_started);
                wifi_print_backend.enable_after_storage_recovery();
                if (device_printing_activation_enabled)
                    print_service_result = print_service.begin(printer_manager, wifi_print_backend.callbacks());
                wired_settings = calc::app::load_wired_configuration(wired_configuration, wired_configuration_path,&wired_addressing);
                if (wired_active && wired_profile_result == CALC_OK &&
                    wired_settings.status == calc::app::WiredSettingsLoadStatus::ready)
                    wired_backend_result = wired_addressing.dhcp? wired_backend.initialize_dhcp(wired_configuration.mac_address) : wired_backend.initialize(wired_configuration, 1'000'000U, true,calc::network::EthernetLinkMode::fixed10_half,wired_addressing.dns);
                application_services.enable_after_storage_recovery(application_files.api(),
                    application_files.shared_api(),
                    everyday_firmware ? static_cast<calc::app::TcpStreamProvider*>(&tcp_router) :
                    wired_active && wired_backend.available()
                        ? static_cast<calc::app::TcpStreamProvider*>(&wired_backend)
                        : !wired_only_test && wifi_tcp_stream.available() ? static_cast<calc::app::TcpStreamProvider*>(&wifi_tcp_stream) : nullptr,
                    device_printing_activation_enabled && print_service.available() ? &device_print : nullptr,
                    &package_resources, device_file_exchange_activation_enabled ? device_exchange : nullptr);
                launcher_catalog.set_available(true);
                catalog_startup_ready = launcher.recover_storage(settings_store, calc::app::update::load(true));
                std::snprintf(storage_message, sizeof(storage_message), "SD READY - RECOVERED");
                if (keyboard_ready) {
                    static_cast<void>(keyboard.set_backlight(os_settings.brightness));
                    static_cast<void>(keyboard.set_lcd_backlight(os_settings.lcd_brightness));
                }
                backlight_power.configure(os_settings.dim_timeout_seconds, time_us_64() / 1000U);
                launcher.draw(safe_mode ? "SAFE MODE" : "SD RECOVERED");
                std::printf("sd_services files=yes usb=%s network=%s settings=%u sequence=%u\n",
                    usb_files_ready ? "ready" : "failed", network_time_started ? "started" : "disabled",
                    static_cast<unsigned>(settings_status), static_cast<unsigned>(os_settings.sequence));
            }
        }
        if (storage_ready && !catalog_startup_ready && storage_idle && catalog_retries < 3U &&
            time_us_64() / 1000U >= next_catalog_retry) {
            ++catalog_retries;
            catalog_startup_ready = launcher.open_root();
            next_catalog_retry = time_us_64() / 1000U + 5000U;
            std::printf("sd_catalog retry=%u complete=%s\n", catalog_retries,
                        catalog_startup_ready ? "yes" : "no");
            launcher.invalidate_display();
            launcher.draw(safe_mode ? "SAFE MODE" : nullptr);
        }
        if (keyboard_startup.poll(time_us_64() / 1000U, keyboard)) {
            const bool recovered = !keyboard_ready && keyboard_startup.ready();
            keyboard_ready = keyboard_startup.ready();
            if (recovered) {
                backlight_power.configure(os_settings.dim_timeout_seconds, time_us_64() / 1000U);
                static_cast<void>(keyboard.set_backlight(os_settings.brightness));
                static_cast<void>(keyboard.set_lcd_backlight(os_settings.lcd_brightness));
                next_battery_refresh = make_timeout_time_ms(0);
                if (showing_diagnostics && diagnostics_page == DiagnosticsPage::system)
                    draw_status(display, 112, "KEYBOARD READY", true);
            }
            std::printf("keyboard_startup ready=%s worker=%s\n", keyboard_ready ? "yes" : "no",
                        keyboard_startup.worker_started() ? "yes" : "no");
        }
        const bool usb_was_active=usb_files.active();
        const bool usb_cleanup_was_pending=usb_files.cleanup_pending();
        usb_files.tick(time_us_64()/1'000U,stdio_usb_connected());
        // Bound input parsing per shell tick; application execution blocks this
        // shell loop, so USB never mutates files underneath a foreground app.
        const unsigned usb_input_budget = usb_files.active() ? 1280U : 256U;
        for (unsigned i=0;i<usb_input_budget;++i) {
            const int c=getchar_timeout_us(0);
            if(c==PICO_ERROR_TIMEOUT) break;
#if defined(PICOOS_SCREEN_CAPTURE)
            calc::remote_ui::feed(static_cast<char>(c),display,!usb_files.active());
#endif
            usb_files.feed(static_cast<char>(c),time_us_64()/1'000U,
                           usb_files_ready && !network_worker.busy()
#if defined(PICOOS_SCREEN_CAPTURE)
                           && !calc::remote_ui::active()
#endif
                           );
            if (usb_files.test_pending()) break;
        }
        usb_files.finish_poll(time_us_64()/1'000U);
        if(usb_was_active != usb_files.active()) {
            if (usb_files.active()) {
                usb_catalog_preserved = !showing_diagnostics && launcher.catalog_visible();
                if (usb_catalog_preserved)
                    launcher.draw_catalog_status("USB FILE TRANSFER - ESC CANCEL");
                else {
                    launcher.invalidate_display();
                    launcher.draw("USB FILE TRANSFER - ESC CANCEL");
                }
            } else close_usb_view();
            showing_diagnostics=false;
        } else if (!usb_files.active() && usb_file_store.catalog_refresh_needed()) {
            // OPEN/write/CLOSE can all fit in one bounded input poll.
            close_usb_view();
        }
        if (usb_files.active() && usb_cleanup_was_pending != usb_files.cleanup_pending())
            launcher.draw_launch_status(usb_files.cleanup_pending()
                ? "USB CLEANUP FAILED - ESC RETRY" : "USB FILE TRANSFER - ESC CANCEL");
#if defined(PICOOS_STAGE2_VALIDATION)
        if (usb_files.test_pending()) {
            const auto request = usb_files.take_test();
            using Test = calc::usb_transfer::Test;
            const char* path = request.test == Test::pdf ? "0:/apps/PicoOS/Diagnostics/pdf-maker.capp" :
                request.test == Test::files ? "0:/apps/PicoOS/Diagnostics/files.capp" :
                request.test == Test::resources ? "0:/apps/PicoOS/Diagnostics/resource-check.capp" :
                request.test == Test::loader ? "0:/apps/loader-check.capp" :
                request.test == Test::psram ? "0:/apps/PicoOS/Diagnostics/buffered-memory.capp" : nullptr;
            const char* status = "TEST BLOCKED";
            if (!safe_mode && !network_worker.busy() && calc::app::validation::shared_psram &&
                (request.test == Test::psram_shared || request.test == Test::psram_off)) {
                // Operator confirmed aligned wiring and cold power-on. Do not
                // reconfigure the coordinator beneath the live Ethernet lease.
                const auto admitted = mainboard_memory->set_shared_admission(request.test == Test::psram_shared);
                std::printf("psram_shared_admission=%u result=%d\n",static_cast<unsigned>(request.test == Test::psram_shared),
                    static_cast<int>(admitted));
                status = admitted == CALC_OK ? "TEST PASSED" : "PSRAM PROFILE BUSY";
            } else if (!safe_mode && !network_worker.busy() && calc::app::validation::psram &&
                (request.test == Test::psram_isolated || request.test == Test::psram_off)) {
                // Restricted operator admission, never persisted or inferred.
                // PSRAM_ISOLATED asserts J703 disconnected + prior cold power-on.
                const auto profile = request.test == Test::psram_isolated ?
                    calc::expansion::Profile::isolated_memory : calc::expansion::Profile::unknown;
                const auto admitted = calc::hal::expansion_bus().configure(profile);
                std::printf("psram_profile=%s result=%d\n",request.test == Test::psram_isolated ? "isolated" : "unknown",static_cast<int>(admitted));
                status = admitted == CALC_OK ? "TEST PASSED" : "PSRAM PROFILE BUSY";
            } else if (!safe_mode && !network_worker.busy() && request.test == Test::print_capture) {
                calc::print::ServiceBackend captured{};
                auto result=calc::app::prepare_print_capture(wifi_print_backend,captured);
                if(result==CALC_OK)result=print_service.begin(printer_manager,captured);
                if(result==CALC_OK)result=calc::app::run_print_validation(application_services.api(),false);
                static_cast<void>(application_services.restore_after_application());
                const auto restored=print_service.begin(printer_manager,wifi_print_backend.callbacks());
                std::printf("print_capture returned=%d restored=%d port=19104\n",
                    static_cast<int>(result),static_cast<int>(restored));
                status=result==CALC_OK && restored==CALC_OK ? "TEST PASSED" : "PRINT CAPTURE FAILED";
            } else if (!safe_mode && !network_worker.busy() && device_exchange && device_file_exchange_activation_enabled && request.test == Test::smb) {
                status=calc::app::run_smb_validation(application_files,shared_exchange_provider,smb_client,
                    share_manager,*device_exchange,network_worker,network_time,application_services.api())==CALC_OK ?
                    "TEST PASSED" : "SMB TEST FAILED";
            } else if (!safe_mode && !network_worker.busy() && device_exchange && request.test == Test::shared) {
                status=calc::app::run_shared_validation(application_files,shared_exchange_provider,*device_exchange,
                    network_worker,application_services.api())==CALC_OK ? "TEST PASSED" : "SHARED TEST FAILED";
            } else if (!safe_mode && !network_worker.busy() &&
                       (request.test == Test::transport || request.test == Test::transport_fast)) {
                status=calc::app::run_transport_validation(wifi_print_backend,application_services.api(),
                    request.test == Test::transport_fast)==CALC_OK ?
                    "TEST PASSED" : "TRANSPORT TEST FAILED";
            } else if (!safe_mode && !network_worker.busy() && network_background && request.test == Test::wifi_recover) {
                status=calc::app::run_network_validation(network_time, application_services.api())==CALC_OK ?
                    "TEST PASSED" : "WIFI RECOVERY TEST FAILED";
            } else if (!safe_mode && !network_worker.busy() && request.test == Test::clock) {
                status=calc::app::run_clock_validation(wall_clock)==CALC_OK ? "TEST PASSED" : "CLOCK TEST FAILED";
#if defined(PICOOS_CONTROLLER_UPDATE)
            } else if (!safe_mode && !network_worker.busy() && request.test == Test::controller_rtc) {
                status=calc::app::validate_controller_rtc(keyboard,wall_clock,network_maintenance,
                    network_background,request.utc_seconds,os_settings.utc_offset_minutes);
            } else if (!safe_mode && !network_worker.busy() &&
                       (request.test == Test::controller_power || request.test == Test::controller_sleep)) {
                status=keyboard.admit_controller_power(request.test == Test::controller_sleep)
                    ? "TEST PASSED" : "POWER ADMISSION NOT CONFIRMED";
            } else if (!safe_mode && !network_worker.busy() && launcher.catalog_visible() &&
                       !showing_diagnostics && request.test == Test::shutdown) {
                launcher.draw_launch_status("SAVING AND POWERING OFF");
                calc::app::LauncherShutdown shutdown{keyboard,storage,settings_store,os_settings,
                    application_services,application_files,network_maintenance,network_worker,
                    usb_files,bluetooth_manager,smb_client,storage_ready,network_background};
                shutdown.status_led=&status_led;
                static_cast<void>(shutdown.run(request.token,request.sequence));
                status="SHUTDOWN CANCELLED OR FAILED";
#endif
            } else if (!safe_mode && !network_worker.busy() &&
                (request.test == Test::print_default || request.test == Test::print_cancel)) {
                std::printf("print_test wifi=%s time_state=%u\n",network_time.wifi_ready() ? "up" : "down",
                    static_cast<unsigned>(network_time.status()));
                // An empty TCP connection can itself produce paper on some
                // printers. Automated cancellation must target the PC sink,
                // never the user's saved physical default.
                const bool cancel=request.test == Test::print_cancel;
                CalcResult result=CALC_OK;
                if(cancel) {
                    calc::print::ServiceBackend captured{};
                    result=calc::app::prepare_print_capture(wifi_print_backend,captured);
                    if(result==CALC_OK)result=print_service.begin(printer_manager,captured);
                }
                if(result==CALC_OK)result=calc::app::run_print_validation(application_services.api(),cancel);
                static_cast<void>(application_services.restore_after_application());
                if(cancel) {
                    const auto restored=print_service.begin(printer_manager,wifi_print_backend.callbacks());
                    if(result==CALC_OK)result=restored;
                }
                std::printf("print_test returned=%d\n",static_cast<int>(result));
                status=result == CALC_OK ? "TEST PASSED" : "PRINT TEST FAILED";
            } else if (!safe_mode && !network_worker.busy() && path != nullptr) {
                const auto* fixture = launcher.resolve_test_fixture(path);
                if (fixture != nullptr && select_application_network() == CALC_OK) {
                    status = run_validation_fixture(*fixture, application_flash.storage(),
                        application_services, fault_manager, keyboard, application_files, package_resources,
                        wired_backend,network_time,bluetooth_manager,os_settings.tcp_route,
                        CALC_LAUNCH_FLAG_AUTOMATED_TEST).message;
                } else status = "TEST PACKAGE NOT FOUND OR IDENTITY CONFLICT";
            }
            std::printf("\n@PTEST1 %08lx %lu DONE %s\n",
                static_cast<unsigned long>(request.token),
                static_cast<unsigned long>(request.sequence), status);
            static_cast<void>(launcher.open_root());
            launcher.invalidate_display();
            launcher.draw(status);
        }
#endif
        ethernet_settings.poll();
        if (!network_background) network_maintenance.poll();
        bluetooth_manager.poll();
#if defined(PICOOS_BLUETOOTH_DATA_VALIDATION)
        bluetooth_data.poll();
        bluetooth_hid.poll();
#endif
        const bool network_redraw = !usb_files.active() && launcher.poll_network_settings();
        if (!usb_files.active() && !showing_diagnostics && (launcher.sync_system_prompt() || network_redraw))
            launcher.draw(safe_mode ? "SAFE MODE" : nullptr);
        if (keyboard_ready && backlight_power.poll(time_us_64() / 1'000U) ==
                                  calc::power::Transition::dim)
            static_cast<void>(keyboard.set_backlight(0U));

        calc::hal::KeyEvent event{};
        calc::hal::KeyEvent sampled{};
        const bool raw_diagnostics = showing_diagnostics &&
            diagnostics_page == DiagnosticsPage::system;
        const auto previous_lcd = os_settings.lcd_brightness;
        const bool polled = keyboard_ready && keyboard.poll(event, raw_diagnostics ? &sampled : nullptr);
        if (previous_lcd != os_settings.lcd_brightness && !usb_files.active() && !showing_diagnostics)
            launcher.refresh_lcd_setting();
        if (sampled.state != calc::hal::KeyState::none) {
            draw_key(display, sampled);
            std::printf("keyboard_raw code=%02X state=%u timestamp_ms=%lu\n",
                        static_cast<unsigned>(sampled.code), static_cast<unsigned>(sampled.state),
                        static_cast<unsigned long>(sampled.timestamp_microseconds / 1'000U));
        }
        if (polled && event.state != calc::hal::KeyState::none) {
            const auto dispatched_at = time_us_64();
            const auto lighting = backlight_power.input(time_us_64() / 1'000U);
            if (lighting == calc::power::Transition::wake)
                static_cast<void>(keyboard.set_backlight(os_settings.brightness));
            if (usb_files.active()) {
                if(event.state==calc::hal::KeyState::pressed && event.code==0xb1U) {
                    if (usb_files.cancel()) close_usb_view();
                    else launcher.draw_launch_status("USB CLEANUP FAILED - RESTART");
                }
            } else if (event.state == calc::hal::KeyState::pressed &&
                event.code == diagnostics_key && (showing_diagnostics || launcher.catalog_visible())) {
                showing_diagnostics = !showing_diagnostics;
                launcher.invalidate_display();
                if (showing_diagnostics) {
                    diagnostics_page = DiagnosticsPage::system;
                    std::printf("diagnostics board=%s flash_bytes=%lu psram_bytes=%lu "
                                "display=%s keyboard=%s radio=%s storage=\"%s\" safe_mode=%s\n",
                                board_id, static_cast<unsigned long>(PICO_FLASH_SIZE_BYTES),
                                static_cast<unsigned long>(psram_get_size()),
                                display_ready ? "ready" : "failed",
                                keyboard_ready ? "ready" : "failed",
                                wired_only_test ? "disabled-for-wired-test" : wireless_ready ? "ready" : "failed", storage_message,
                                safe_mode ? "yes" : "no");
                    print_recovery_status();
                    battery_row_drawn = false;
                    next_battery_refresh = make_timeout_time_ms(0);
                    draw_diagnostics(display, display_ready, keyboard_ready, wireless_ready,
                                     storage_ready, storage_message, boot_fault, keyboard.controller_build_id());
                } else {
                    launcher.draw(safe_mode ? "SAFE MODE" : nullptr);
                }
            } else if (showing_diagnostics &&
                       event.state == calc::hal::KeyState::pressed &&
                       event.code == diagnostics_page_key) {
                diagnostics_page = diagnostics_page == DiagnosticsPage::system
                    ? DiagnosticsPage::wired : DiagnosticsPage::system;
                if (diagnostics_page == DiagnosticsPage::wired) {
                    if (wired_active && wired_backend.module_ready()) {
                        const CalcResult link_result = wired_backend.link_up(wired_link_up);
                        wired_link_known = link_result == CALC_OK;
                        wired_backend_result = link_result;
                    }
                    draw_wired_diagnostics(display, wired_active, storage_ready, wired_settings,
                                           wired_configuration, wired_backend_result,
                                           wired_backend.available(), wired_link_known,
                                           wired_link_up);
                } else {
                    battery_row_drawn = false;
                    next_battery_refresh = make_timeout_time_ms(0);
                    draw_diagnostics(display, display_ready, keyboard_ready, wireless_ready,
                                     storage_ready, storage_message, boot_fault, keyboard.controller_build_id());
                }
            } else if (!showing_diagnostics) {
                const auto action = launcher.handle(event);
                if (action == calc::app::LauncherAction::redraw) {
                    launcher.draw(safe_mode ? "SAFE MODE" : nullptr);
                } else if (action == calc::app::LauncherAction::shutdown_requested) {
                    shutdown_requested=true;
                } else if (action == calc::app::LauncherAction::settings_changed) {
                    if (keyboard_ready) {
                        static_cast<void>(keyboard.set_backlight(os_settings.brightness));
                        static_cast<void>(keyboard.set_lcd_backlight(os_settings.lcd_brightness));
                    }
                    backlight_power.configure(os_settings.dim_timeout_seconds,
                                              time_us_64() / 1'000U);
                    launcher.draw(safe_mode ? "SAFE MODE" : nullptr);
#ifdef PICOOS_OTA
                } else if (action == calc::app::LauncherAction::check_update) {
                    CalcResult result = CALC_ERROR_IO;
                    calc::hal::ApplicationRamLease arena(calc::hal::ApplicationRamLease::Use::launcher);
                    if (arena && storage_ready && select_application_network() == CALC_OK &&
                        application_services.restore_after_application() && application_files.begin_system_update() == CALC_OK) {
                        calc::app::LaunchConnectivity connectivity(wired_backend,network_time,bluetooth_manager,os_settings.tcp_route);
                        connectivity.apply(CALC_CAPP_STARTUP_ROUTED);
                        result = picoos::ota::run_resident_download(*application_services.api(),
                            launcher.controller_target(), launcher.preview_channel(), launcher.controller_target()
                                ? keyboard.controller_build_id() : picoos::ota::installed_sequence());
                        const bool clean = application_services.restore_after_application() && application_files.end() == CALC_OK;
                        arena.cleanup_pending(!clean);
                        if (!clean) result = CALC_ERROR_IO;
                    }
                    launcher.finish_update(result == CALC_OK, result == CALC_OK || result == CALC_ERROR_CANCELLED
                        ? nullptr : result == CALC_ERROR_ALREADY_EXISTS ? "ALREADY UP TO DATE" : "UPDATE SERVICES UNAVAILABLE");
#endif
                } else if (action == calc::app::LauncherAction::launch_requested) {
                    const auto* selected = launcher.selected_app();
                    if (selected != nullptr) {
                        if (safe_mode) {
                            launcher.draw_launch_status("SAFE MODE BLOCKED CACHED CODE");
                        } else {
#if defined(PICOOS_STAGE2_VALIDATION)
                            launcher.draw_launch_status(everyday_firmware ? "STARTING APP..." : "STAGE 2 PREPARING...");
                            std::printf("stage2 network before wifi=%s time_state=%u\n",
                                network_time.wifi_ready() ? "up" : "down",
                                static_cast<unsigned>(network_time.status()));
                            const auto result = select_application_network() != CALC_OK
                                ? ValidationRunResult{"NETWORK CLEANUP FAILED"}
                                : run_validation_fixture(*selected,
                                application_flash.storage(), application_services, fault_manager,
                                keyboard, application_files, package_resources,
                                wired_backend,network_time,bluetooth_manager,os_settings.tcp_route);
                            std::printf("stage2 network after wifi=%s time_state=%u\n",
                                network_time.wifi_ready() ? "up" : "down",
                                static_cast<unsigned>(network_time.status()));

                            if (result.returned) launcher.record_returned_launch();
                            launcher.draw(result.message);
#else
                            launcher.draw_launch_status("LAUNCH LOCKED UNTIL TESTED");
                            std::printf("launch gated for %s (%s)\n",
                                        selected->display_name.data(), selected->path.data());
#endif
                        }
                    }
                }
            }
            if (event.state == calc::hal::KeyState::pressed &&
                event.timestamp_microseconds <= dispatched_at) {
                longest_key_dispatch_us = std::max(longest_key_dispatch_us,
                    time_us_64() - event.timestamp_microseconds);
            }
            if (!launcher.sensitive_input())
                std::printf("key code=0x%02x state=%u\n", event.code,
                            static_cast<unsigned int>(event.state));
        }

        const bool refresh_status = time_reached(next_battery_refresh);
        if (keyboard_ready && (refresh_status ||
            (polled && event.code == 0xc1U && event.state == calc::hal::KeyState::pressed))) {
            bool caps_enabled{};
            const bool caps_known = keyboard.read_caps_lock(caps_enabled);
            if (launcher.set_caps_lock(caps_known, caps_enabled)) {
                std::printf("caps_lock=%s\n", !caps_known ? "unknown" : caps_enabled ? "on" : "off");
                if (!showing_diagnostics) launcher.draw_caps_lock();
            }
        }
        if (refresh_status) {
            if (!showing_diagnostics) launcher.refresh_clock();
            calc::hal::BatteryState battery{};
            if (showing_diagnostics && diagnostics_page == DiagnosticsPage::system) {
                if (keyboard_ready) (void)keyboard.read_battery(battery);
                if (!battery_row_drawn || displayed_battery.status != battery.status ||
                    (battery.status == calc::hal::BatteryState::Status::valid &&
                     (displayed_battery.percent != battery.percent || displayed_battery.charging != battery.charging))) {
                    draw_battery(display, battery);
                    displayed_battery = battery;
                    battery_row_drawn = true;
                }
            }
            if (showing_diagnostics && diagnostics_page == DiagnosticsPage::wired &&
                wired_active) {
                const CalcResult link_result = wired_backend.link_up(wired_link_up);
                wired_link_known = link_result == CALC_OK;
                wired_backend_result = wired_backend.addressing_result() != CALC_OK
                    ? wired_backend.addressing_result() : link_result;
                    draw_wired_diagnostics(display, wired_active, storage_ready, wired_settings,
                                       wired_configuration, wired_backend_result,
                                       wired_backend.available(), wired_link_known,
                                       wired_link_up, true);
            }
            next_battery_refresh = make_timeout_time_ms(battery_refresh_ms);
            status_led.toggle();
        }

        if (time_reached(next_resource_report)) {
            const auto libc=calc::hal::libc_memory::snapshot();
            const std::size_t stack_free =
                static_cast<std::size_t>(uxTaskGetStackHighWaterMark(nullptr)) *
                sizeof(StackType_t);
            std::printf("resources stack_low_water_free=%u heap_free=%u heap_min_free=%u"
                        " network_stack_low_water_free=%u keyboard_stack_low_water_free=%u"
                        " maintenance_stack_low_water_free=%u max_key_dispatch_us=%u\n",
                        static_cast<unsigned>(stack_free),
                        static_cast<unsigned>(xPortGetFreeHeapSize()),
                        static_cast<unsigned>(xPortGetMinimumEverFreeHeapSize()),
                        static_cast<unsigned>(launcher.worker_stack_free_bytes()),
                        static_cast<unsigned>(keyboard.worker_stack_free_bytes()),
                        static_cast<unsigned>(network_maintenance.stack_free_bytes()),
                        static_cast<unsigned>(longest_key_dispatch_us));
            longest_key_dispatch_us = 0U;
            std::printf("standby retained cycles=%u last_sleep_slices=%u last_fallback_slices=%u\n",
                        foreground_suspend.completed_cycles,foreground_suspend.last_sleep_slices,
                        foreground_suspend.last_fallback_slices);
            const auto& sleep_stats=foreground_suspend.sleep_stats;
            std::printf("standby gates services=%u usb=%u dma=%u scheduler=%u rendezvous=%u slept=%u slept_ms=%llu\n",
                        foreground_suspend.service_waits,sleep_stats.usb,sleep_stats.dma,
                        sleep_stats.scheduler,sleep_stats.rendezvous,sleep_stats.slept,
                        static_cast<unsigned long long>(sleep_stats.microseconds/1000U));
            std::printf("standby dormant_slices=%u dormant_ms=%llu\n",sleep_stats.dormant_slices,
                        static_cast<unsigned long long>(sleep_stats.dormant_microseconds/1000U));
            std::printf("libc_memory arena=%u used=%u free=%u unclaimed=%u observed_min_available=%u\n",
                        static_cast<unsigned>(libc.arena),static_cast<unsigned>(libc.used),
                        static_cast<unsigned>(libc.free),static_cast<unsigned>(libc.unclaimed),
                        static_cast<unsigned>(libc.observed_min_available));
            next_resource_report = make_timeout_time_ms(resource_report_ms);
        }

        // Transfers own foreground I/O. Yield every bounded parse slice while
        // avoiding five 10 ms UI ticks for each 512-byte upload chunk.
        vTaskDelay(pdMS_TO_TICKS(usb_files.active() ? 1U : 10U));
    }
}

extern "C" void vApplicationMallocFailedHook() {
    panic("PicoOS FreeRTOS heap exhausted");
}

extern "C" void vApplicationStackOverflowHook(TaskHandle_t, char* task_name) {
    panic("PicoOS FreeRTOS stack overflow: %s", task_name == nullptr ? "unknown" : task_name);
}

namespace {

#if defined(PICOOS_BARE_PICO_RUNTIME_LAB)
constexpr std::uint32_t bare_lab_report_ms = 2'000U;
constexpr std::uint32_t bare_lab_recovery_ms = 90'000U;

CalcResult alternate_stack_probe(const CalcApi*, const CalcLaunchInfo*) {
    std::uint32_t before{};
    std::uint32_t limit{};
    __asm volatile("mrs %0, psp" : "=r"(before));
    __asm volatile("mrs %0, psplim" : "=r"(limit));
    if (limit != CALC_CAPP_APP_RAM_ADDRESS_V0 || before <= limit ||
        before >= limit + 4'096U) return CALC_ERROR_INVALID_STATE;
    for (unsigned i = 0; i < 20U; ++i) vTaskDelay(pdMS_TO_TICKS(2U));
    std::uint32_t after{};
    std::uint32_t restored_limit{};
    __asm volatile("mrs %0, psp" : "=r"(after));
    __asm volatile("mrs %0, psplim" : "=r"(restored_limit));
    return before == after && limit == restored_limit ? CALC_OK : CALC_ERROR_INVALID_STATE;
}

void bare_pico_runtime_lab_task(void*) {
    const int radio_result = cyw43_arch_init();
    const absolute_time_t started = get_absolute_time();
    std::printf("PICOOS-SMB-LAB|1|READY|%s|recovery_ms=%lu\r\n",
                radio_result == 0 ? "PASS" : "FAIL",
                static_cast<unsigned long>(bare_lab_recovery_ms));
    std::uint32_t stack_limit{};
    __asm volatile("mrs %0, psplim" : "=r"(stack_limit));
    const PicoOsAppCall probe{
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&alternate_stack_probe)),
        CALC_CAPP_APP_RAM_ADDRESS_V0, CALC_CAPP_APP_RAM_ADDRESS_V0 + 4'096U, nullptr, nullptr};
    const CalcResult stack_result = picoos_call_with_stack(&probe);
    std::uint32_t restored_limit{};
    __asm volatile("mrs %0, psplim" : "=r"(restored_limit));
    std::printf("PICOOS-SMB-LAB|1|APP_STACK|%s\r\n",
                stack_result == CALC_OK && stack_limit == restored_limit ? "PASS" : "FAIL");
    for (;;) {
        const std::size_t stack_free =
            static_cast<std::size_t>(uxTaskGetStackHighWaterMark(nullptr)) *
            sizeof(StackType_t);
        std::printf("PICOOS-SMB-LAB|1|RESOURCES|PASS|stack_free=%u heap_free=%u heap_min=%u\r\n",
                    static_cast<unsigned>(stack_free),
                    static_cast<unsigned>(xPortGetFreeHeapSize()),
                    static_cast<unsigned>(xPortGetMinimumEverFreeHeapSize()));
        std::fflush(stdout);
        if (absolute_time_diff_us(started, get_absolute_time()) >=
            static_cast<std::int64_t>(bare_lab_recovery_ms) * 1'000) {
            std::printf("PICOOS-SMB-LAB|1|RECOVERY|BEGIN|bootsel\r\n");
            std::fflush(stdout);
            vTaskDelay(pdMS_TO_TICKS(100U));
            reset_usb_boot(0U, 0U);
        }
        vTaskDelay(pdMS_TO_TICKS(bare_lab_report_ms));
    }
}
#else
void picoos_shell_task(void*) {
    static_cast<void>(picoos_shell_main());
    vTaskDelete(nullptr);
}
#endif

}  // namespace

int main() {
    TaskHandle_t shell_task{};
#if !defined(PICOOS_BARE_PICO_RUNTIME_LAB)
    calc::hal::initialize_expansion_safety();
#if defined(PICOOS_CONTROLLER_UPDATE)
    calc::app::controller_update_early_hold();
#endif
#endif
#if defined(PICOOS_BARE_PICO_RUNTIME_LAB)
    calc::app::usb_keyboard_initialize();
    stdio_init_all();
    sleep_ms(100U);
    if (xTaskCreateAffinitySet(bare_pico_runtime_lab_task, "picoos-lab", 2'048U, nullptr,
                               2U, 1U, &shell_task) != pdPASS) {
        reset_usb_boot(0U, 0U);
    }
#else
    if (xTaskCreateAffinitySet(picoos_shell_task, "picoos", 4'096U, nullptr,
                               2U, 1U, &shell_task) != pdPASS) {
        while (true) tight_loop_contents();
    }
#endif
    vTaskStartScheduler();
    while (true) tight_loop_contents();
}
