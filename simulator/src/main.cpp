#include <calc/capp_discovery.hpp>
#include "host_keyboard_output.hpp"
#include <calc/api.h>
#include <calc/accessory_io.hpp>
#include <calc/virtual_gpio.hpp>
#include <calc/audio_model.hpp>
#include <calc/document_service.hpp>
#include <calc/external_memory.hpp>
#include <calc/font5x7.hpp>
#include <calc/foreground_exit.hpp>
#include <calc/input_policy.hpp>
#include <calc/infrared_model.hpp>
#include <calc/print_service.hpp>
#include <calc/printer_ui.hpp>
#include <calc/resource_service.hpp>
#include <calc/share_catalog.hpp>
#include <calc/share_ui.hpp>
#include <calc/settings.hpp>
#include <calc/settings_menu.hpp>
#include <calc/wall_clock.hpp>
#include <calc/wifi_ui.hpp>

#include "capp_reader.hpp"
#include "host_export.hpp"
#include "host_buffered_memory.hpp"
#include "host_ble_data.hpp"
#include "host_ble_fixture.hpp"
#include "host_import.hpp"
#include "host_files.hpp"
#include "host_print_backend.hpp"
#include "host_printer_discovery.hpp"
#include "host_printer_store.hpp"
#include "host_share_store.hpp"
#include "host_tcp_stream.hpp"
#include "host_wall_clock.hpp"
#include "host_wifi_store.hpp"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace {

constexpr std::uint32_t kDisplayWidth = 320u;
constexpr std::uint32_t kDisplayHeight = 320u;
constexpr std::size_t kPlusExternalMemoryBytes = 8U * 1024U * 1024U;
constexpr wchar_t kWindowClass[] = L"PicoOSSimulatorWindow";

enum class BoardProfile {
    pico2w,
    pico_plus2w,
};

struct Options {
    std::filesystem::path module;
    std::filesystem::path apps;
    std::filesystem::path modules;
    std::wstring launch_app;
    std::filesystem::path screenshot;
    std::filesystem::path data_root;
    std::filesystem::path export_root;
    std::filesystem::path ir_fixture;
    std::filesystem::path ir_trace;
    std::filesystem::path ble_fixture, ble_trace;
    bool headless{false};
    bool reset_data{false};
    bool printer_scan{false};
    bool buffered_memory{true};
    BoardProfile board{BoardProfile::pico2w};
};

template <std::size_t Size>
bool assign_text(std::array<char, Size>& destination, const std::string_view value) {
    if (value.size() >= Size) return false;
    std::copy(value.begin(), value.end(), destination.begin());
    destination[value.size()] = '\0';
    return true;
}

enum class ExchangeLocationKind {
    shared,
    smb,
};

struct ExchangeLocation {
    ExchangeLocationKind kind{ExchangeLocationKind::shared};
    std::size_t profile_index{};
};

CalcAccessoryEndpointDescriptor virtual_endpoint(
    const CalcAccessoryEndpointId id, const CalcAccessoryOperation operations,
    const std::uint64_t conflict_groups, const bool service_managed,
    const char* name) {
    CalcAccessoryEndpointDescriptor descriptor{};
    descriptor.struct_size = sizeof(descriptor);
    descriptor.endpoint_id = id;
    descriptor.profile_revision = 1U;
    descriptor.flags = CALC_ACCESSORY_ENDPOINT_SIMULATED |
        (service_managed ? CALC_ACCESSORY_ENDPOINT_SERVICE_MANAGED : 0U);
    descriptor.operations = operations;
    descriptor.conflict_groups = conflict_groups;
    descriptor.minimum_logic_millivolts = 0U;
    descriptor.maximum_logic_millivolts = 3'300U;
    descriptor.maximum_request_bytes = calc::accessory::maximum_job_bytes;
    descriptor.maximum_result_bytes = calc::accessory::maximum_job_bytes;
    descriptor.maximum_job_milliseconds = 5'000U;
    descriptor.queue_depth = 1U;
    const std::string_view endpoint_name(name);
    const std::size_t name_length =
        std::min(endpoint_name.size(), sizeof(descriptor.name) - 1U);
    std::copy_n(endpoint_name.data(), name_length, descriptor.name);
    return descriptor;
}

enum class LauncherEntryKind {
    settings,
    folder,
    application,
};

struct LauncherEntry {
    LauncherEntryKind kind{LauncherEntryKind::application};
    std::filesystem::path path;
    std::string display_name;
    std::string version;
    std::optional<calc::capp::IconV0> icon;
    std::array<std::uint8_t, CALC_APPLICATION_ID_SIZE> application_id{};
};

bool read_at(std::ifstream& input, const std::uint32_t offset,
             const std::span<std::uint8_t> bytes) {
    input.seekg(offset);
    return static_cast<bool>(input.read(reinterpret_cast<char*>(bytes.data()),
                                        static_cast<std::streamsize>(bytes.size())));
}

bool read_launcher_entry(const std::filesystem::path& path, LauncherEntry& entry) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = input.tellg();
    if (size < CALC_CAPP_HEADER_SIZE_V0 || size > CALC_CAPP_MAX_FILE_SIZE_V0) return false;
    std::array<std::uint8_t, CALC_CAPP_HEADER_SIZE_V0> wire{};
    calc::capp::DiscoveryHeader header{};
    if (!read_at(input, 0, wire) ||
        !calc::capp::decode_discovery_header(wire, static_cast<std::uint32_t>(size),
                                             CALC_ABI_VERSION, header)) return false;
    std::vector<std::uint8_t> text(header.metadata_size), image(header.icon_size);
    calc::capp::MetadataV0 metadata{};
    calc::capp::IconV0 icon{};
    if (!read_at(input, header.metadata_offset, text) || !read_at(input, header.icon_offset, image) ||
        !calc::capp::parse_launcher_sections(text, image, metadata, icon)) return false;
    entry = {LauncherEntryKind::application, path, metadata.display_name, metadata.version,
             icon, header.application_id};
    return true;
}

std::vector<LauncherEntry> discover_entries(const std::filesystem::path& directory) {
    std::vector<LauncherEntry> entries_found;
    std::error_code error;
    std::filesystem::directory_iterator entries(directory, error);
    if (error) {
        std::wcerr << L"Could not scan app directory " << directory << L": "
                   << error.value() << L"\n";
        return entries_found;
    }
    for (const auto& entry : entries) {
        const auto status = entry.symlink_status(error);
        if (error || std::filesystem::is_symlink(status)) {
            error.clear();
            continue;
        }
        if (std::filesystem::is_directory(status)) {
            entries_found.push_back(LauncherEntry{
                LauncherEntryKind::folder, entry.path(), entry.path().filename().string(),
                {}, {}, {}});
            continue;
        }
        if (!std::filesystem::is_regular_file(status) || entry.path().extension() != L".capp") {
            continue;
        }
        LauncherEntry launcher_entry{};
        if (!read_launcher_entry(entry.path(), launcher_entry)) {
            std::wcerr << L"Skipping invalid package " << entry.path() << L"\n";
            continue;
        }
        entries_found.push_back(std::move(launcher_entry));
    }
    std::sort(entries_found.begin(), entries_found.end(),
              [](const LauncherEntry& left, const LauncherEntry& right) {
        if (left.kind != right.kind) {
            return left.kind == LauncherEntryKind::folder;
        }
        return left.display_name < right.display_name;
    });
    return entries_found;
}

void add_settings_entry(std::vector<LauncherEntry>& entries) {
    entries.insert(entries.begin(), LauncherEntry{
        LauncherEntryKind::settings, {}, "Settings", "SYSTEM", {}, {}});
}

bool load_host_settings(const std::filesystem::path& path, calc::settings::Values& values) {
    values = {};
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::array<std::uint8_t, calc::settings::encoded_size> bytes{};
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (input.gcount() != static_cast<std::streamsize>(bytes.size()) || input.peek() != EOF)
        return false;
    return calc::settings::decode(bytes, values) == calc::settings::DecodeError::none;
}

bool save_host_settings(const std::filesystem::path& path, calc::settings::Values& values) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    calc::settings::Values candidate = values;
    ++candidate.sequence;
    const auto bytes = calc::settings::encode(candidate);
    const std::filesystem::path temporary = path.wstring() + L".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        output.flush();
        if (!output) return false;
    }
    if (MoveFileExW(temporary.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE) {
        std::filesystem::remove(temporary, error);
        return false;
    }
    values = candidate;
    return true;
}

bool same_ascii_case_insensitive(const std::string_view left,
                                 const std::string_view right) {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0U; index < left.size(); ++index) {
        const auto left_byte = static_cast<unsigned char>(left[index]);
        const auto right_byte = static_cast<unsigned char>(right[index]);
        if (std::tolower(left_byte) != std::tolower(right_byte)) return false;
    }
    return true;
}

std::filesystem::path find_host_module(const LauncherEntry& entry,
                                       const std::filesystem::path& module_root) {
    const std::string application_id =
        calc::capp::format_application_id(entry.application_id.data());
    std::ifstream registry(module_root / "picoos-modules.tsv");
    std::string line;
    while (std::getline(registry, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t separator = line.find('\t');
        if (separator == std::string::npos ||
            !same_ascii_case_insensitive({line.data(), separator}, application_id)) {
            continue;
        }
        std::filesystem::path candidate(line.substr(separator + 1U));
        if (candidate.is_relative()) candidate = module_root / candidate;
        std::error_code error;
        const auto status = std::filesystem::symlink_status(candidate, error);
        if (!error && std::filesystem::is_regular_file(status) &&
            !std::filesystem::is_symlink(status)) {
            return candidate;
        }
    }

    const std::wstring stem = entry.path.stem().wstring();
    const std::filesystem::path filename = L"picoos-" + stem + L".dll";
    const std::filesystem::path direct = module_root / stem / filename;
    std::error_code error;
    const auto direct_status = std::filesystem::symlink_status(direct, error);
    if (!error && std::filesystem::is_regular_file(direct_status) &&
        !std::filesystem::is_symlink(direct_status)) {
        return direct;
    }
    return {};
}

std::string application_data_key(
    const std::array<std::uint8_t, CALC_APPLICATION_ID_SIZE>& application_id) {
    constexpr char hex[] = "0123456789abcdef";
    std::string key;
    key.reserve(CALC_APPLICATION_ID_SIZE * 2U);
    for (const std::uint8_t byte : application_id) {
        key.push_back(hex[byte >> 4U]);
        key.push_back(hex[byte & 0x0fU]);
    }
    return key;
}

class Simulator {
public:
    explicit Simulator(const bool headless, const std::size_t external_memory_bytes, const bool buffered_memory)
        : headless_(headless), started_(Clock::now()),
          external_memory_storage_(external_memory_bytes),
          external_memory_(external_memory_storage_.data(), external_memory_storage_.size()),
          buffered_memory_(buffered_memory ? calc::memory::serial_bank_capacity : 0U) {
        core_ = {sizeof(CalcCoreApi), this, log, monotonic_microseconds, sleep_milliseconds};
        display_ = {sizeof(CalcDisplayApi), this, kDisplayWidth, kDisplayHeight, clear,
                    fill_rectangle, draw_text, present, draw_indexed4};
        input_ = {sizeof(CalcInputApi), this, poll_event};
        time_ = {sizeof(CalcTimeApi), this, wall_clock};
        audio_ = {sizeof(CalcAudioApi), this, play_tone, stop_audio, is_audio_playing};
        network_export_api_ = {sizeof(CalcNetworkExportApi), this, request_export,
                               export_status, cancel_export, release_export};
        network_import_api_ = {sizeof(CalcNetworkImportApi), this, request_import,
                               import_status, cancel_import, release_import};
        virtual_accessories_available_ = configure_virtual_accessories();
        accessory_api_ = {sizeof(CalcAccessoryIoApi), this, accessory_endpoint_count,
                          describe_accessory_endpoint, acquire_accessory,
                          release_accessory_lease, request_accessory_job,
                          accessory_job_status, read_accessory_result,
                          cancel_accessory_job, release_accessory_job,
                          accessory_i2c_limits, accessory_i2c_transfer,
                          accessory_spi_limits, accessory_spi_transfer,
                          [](void* p,CalcAccessoryLease l,const CalcGpioConfiguration* c)->CalcResult {
                              return c?self(p).accessory_broker_.gpio_configure(l,*c):CALC_ERROR_INVALID_ARGUMENT;},
                          [](void* p,CalcAccessoryLease l,uint32_t* v)->CalcResult {
                              return v?self(p).accessory_broker_.gpio_read(l,*v):CALC_ERROR_INVALID_ARGUMENT;},
                          [](void* p,CalcAccessoryLease l,uint32_t v){return self(p).accessory_broker_.gpio_write(l,v);}};
        infrared_api_ = {sizeof(CalcInfraredApi), this, infrared_limits,
                         request_infrared_transmit, request_infrared_capture,
                         infrared_status, read_infrared_capture,
                         cancel_infrared, release_infrared};
        tcp_stream_api_ = {sizeof(CalcTcpStreamApi), this, open_tcp_stream,
                           tcp_stream_status, write_tcp_stream, read_tcp_stream,
                           close_tcp_stream, open_named_tcp_stream};
        secure_random_api_ = {sizeof(CalcSecureRandomApi), this,
                              fill_secure_random};
        std::uint64_t capabilities =
            CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_INPUT |
            CALC_CAPABILITY_FILES | CALC_CAPABILITY_WALL_CLOCK |
            CALC_CAPABILITY_AUDIO | CALC_CAPABILITY_NETWORK |
            CALC_CAPABILITY_NETWORK_IMPORT |
            CALC_CAPABILITY_SHARED_FILES | CALC_CAPABILITY_DOCUMENT |
            CALC_CAPABILITY_SECURE_RANDOM | CALC_CAPABILITY_BUFFERED_MEMORY;
        if (external_memory_.available()) capabilities |= CALC_CAPABILITY_EXTERNAL_MEMORY;
        if (virtual_accessories_available_) {
            capabilities |= CALC_CAPABILITY_ACCESSORY_IO | CALC_CAPABILITY_INFRARED;
        }
        if (host_tcp_stream_.available()) capabilities |= CALC_CAPABILITY_TCP_STREAM;
        api_ = {sizeof(CalcApi), CALC_ABI_VERSION, &core_, &display_, &input_,
                files_.api(), &audio_, &network_export_api_, &time_,
                capabilities, files_.shared_api(), external_memory_.api(),
                virtual_accessories_available_ ? &accessory_api_ : nullptr,
                virtual_accessories_available_ ? &infrared_api_ : nullptr,
                host_tcp_stream_.available() ? &tcp_stream_api_ : nullptr,
                document_.api(), nullptr, nullptr, &network_import_api_,
                &secure_random_api_, buffered_memory_.api(), nullptr, keyboard_output_.api(), ble_data_.api()};
        api_.capabilities |= CALC_CAPABILITY_KEYBOARD_OUTPUT;
        api_.capabilities |= CALC_CAPABILITY_BLE_DATA;
    }

    ~Simulator() {
        if (window_ != nullptr) {
            DestroyWindow(window_);
        }
    }

    Simulator(const Simulator&) = delete;
    bool load_ble_fixture(const std::filesystem::path& path,const std::filesystem::path& trace){return ble_fixture_.load(path,trace);}
    Simulator& operator=(const Simulator&) = delete;

    bool create_window() {
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW window_class{};
        window_class.lpfnWndProc = window_proc;
        window_class.hInstance = instance;
        window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window_class.lpszClassName = kWindowClass;
        window_class.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        if (RegisterClassW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }
        RECT bounds{0, 0, 960, 960};
        if (AdjustWindowRect(&bounds, WS_OVERLAPPEDWINDOW, FALSE) == FALSE) {
            return false;
        }
        window_ = CreateWindowExW(
            0, kWindowClass, L"PicoOS App Simulator", WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top,
            nullptr, nullptr, instance, this);
        if (window_ == nullptr) {
            return false;
        }
        ShowWindow(window_, SW_SHOW);
        UpdateWindow(window_);
        return true;
    }

    const CalcApi* api() const { return &api_; }
    CalcResult configure_printing(const std::filesystem::path& system_data_root) {
        CalcResult result = printer_store_.begin(system_data_root);
        if (result == CALC_OK) result = printer_manager_.begin(printer_store_.backend());
        if (result == CALC_OK) result = print_backend_.begin(system_data_root);
        if (result == CALC_OK)
            result = print_service_.begin(printer_manager_, print_backend_.callbacks());
        if (result == CALC_OK) {
            api_.capabilities |= CALC_CAPABILITY_PRINT;
            api_.print = print_service_.api();
        }
        return result;
    }
    CalcResult configure_shares(const std::filesystem::path& system_data_root,
                                const std::filesystem::path& simulated_smb_root) {
        simulated_smb_root_ = simulated_smb_root;
        CalcResult result = share_store_.begin(system_data_root);
        if (result == CALC_OK) result = share_manager_.begin(share_store_.backend());
        if (result != CALC_OK) return result;
        if (share_manager_.catalog().count == 0U) {
            calc::shares::Profile profile{};
            if (!assign_text(profile.display_name, "Network Share") ||
                !assign_text(profile.server, "simulated") ||
                !assign_text(profile.share, "Shared") ||
                !assign_text(profile.user, "picoos"))
                return CALC_ERROR_NO_SPACE;
            std::size_t index{};
            result = share_manager_.upsert(profile, index);
            if (result == CALC_OK) result = share_manager_.make_default(index);
        }
        return result;
    }
    CalcResult set_data_root(const std::filesystem::path& root,
                              const std::filesystem::path&) {
        const CalcResult files_result = files_.begin(root);
        if (files_result != CALC_OK) return files_result;
        const auto memory_result = buffered_memory_.begin();
        if (memory_result != CALC_OK) { files_.end(); return memory_result; }
        app_data_root_ = root;
        public_shared_root_ = files_.public_shared_root();
        if (ir_trace_path_.empty()) {
            ir_trace_path_ = root.parent_path() / "picoos-ir-trace.txt";
        }
        return CALC_OK;
    }
    void set_ir_trace_path(const std::filesystem::path& path) {
        ir_trace_path_ = path;
    }
    bool load_infrared_fixture(const std::filesystem::path& path) {
        std::ifstream input(path);
        std::uint32_t carrier{};
        std::uint32_t quality{};
        std::uint32_t flags{};
        if (!(input >> carrier >> quality >> flags)) return false;
        std::array<std::uint32_t, calc::infrared_model::maximum_durations> durations{};
        std::size_t count{};
        while (count < durations.size() && input >> durations[count]) ++count;
        if (!input.eof()) return false;
        return infrared_.set_capture_fixture(
                   carrier, quality, flags,
                   std::span<const std::uint32_t>(durations.data(), count)) == CALC_OK;
    }
    void restore_after_application() {
        ble_data_.reclaim();
        foreground_exit_.reset();
        input_policy_.reset();
        pending_input_event_ = {};
        pending_input_event_valid_ = false;
        reset_export_job();
        reset_import_job();
        infrared_.reset();
        write_infrared_trace();
        accessory_broker_.reset();
        host_tcp_stream_.reset();
        document_.restore_after_application();
        print_service_.restore_after_application();
        resources_.reset();
        active_package_file_ = std::ifstream{};
        api_.capabilities &= ~CALC_CAPABILITY_RESOURCES;
        api_.resources = nullptr;
        external_memory_.reset();
        static_cast<void>(buffered_memory_.end());
        keyboard_output_.reclaim();
        audio_state_.stop();
        host_export_.end();
        host_import_.end();
        files_.end();
    }

    CalcResult run_application_module(
        const std::filesystem::path& module_path,
        const std::array<std::uint8_t, CALC_APPLICATION_ID_SIZE>& application_id,
        const std::filesystem::path& data_directory,
        const std::filesystem::path& export_directory,
        const std::uint32_t launch_flags,
        const std::filesystem::path& package_path = {}) {
        const HMODULE module = LoadLibraryW(module_path.c_str());
        if (module == nullptr) {
            std::wcerr << L"Could not load app module " << module_path << L". Win32 error "
                       << GetLastError() << L"\n";
            return CALC_ERROR_NOT_FOUND;
        }

#pragma warning(push)
#pragma warning(disable : 4191)
        const auto app_main =
            reinterpret_cast<CalcApplicationMain>(GetProcAddress(module, "calc_main"));
#pragma warning(pop)
        if (app_main == nullptr) {
            std::wcerr << L"App module " << module_path << L" does not export calc_main.\n";
            FreeLibrary(module);
            return CALC_ERROR_INCOMPATIBLE_ABI;
        }
        const CalcResult data_result = set_data_root(data_directory, export_directory);
        if (data_result != CALC_OK) {
            std::wcerr << L"Could not initialize app data for " << module_path << L".\n";
            FreeLibrary(module);
            return data_result;
        }
        api_.files = application_data_key(application_id) == "04723d1537514875a1a23a360641b425" && !store_packages_.empty()
            ? files_.store_api(store_packages_) : files_.api();
        const CalcResult resource_result = configure_resources(package_path);
        if (resource_result != CALC_OK) {
            std::wcerr << L"Could not initialize packaged resources for " << module_path << L".\n";
            restore_after_application();
            FreeLibrary(module);
            return resource_result;
        }
        const std::string data_path = data_directory.generic_string();
        const CalcLaunchInfo launch_info{
            static_cast<std::uint32_t>(sizeof(CalcLaunchInfo)), launch_flags,
            application_id.data(), data_path.data(), data_path.size()};
        foreground_exit_.reset();
        input_policy_.reset();
        pending_input_event_ = {};
        pending_input_event_valid_ = false;
        application_active_ = true;
        const CalcResult result = app_main(api(), &launch_info);
        application_active_ = false;
        const bool shortcut_exit = foreground_exit_.requested();
        restore_after_application();
        FreeLibrary(module);
        return shortcut_exit && result == CALC_ERROR_EXIT_REQUESTED ? CALC_OK : result;
    }

    CalcResult run_launcher(const std::filesystem::path& app_root,
                            const std::filesystem::path& module_root,
                            const std::filesystem::path& data_root,
                            const std::filesystem::path& export_root,
                            const std::wstring_view launch_app) {
        std::error_code path_error;
        const auto root = std::filesystem::weakly_canonical(app_root, path_error);
        store_packages_ = root;
        if (path_error) {
            std::wcerr << L"Could not resolve app directory " << app_root << L".\n";
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        auto current = root;
        auto entries = discover_entries(current);
        add_settings_entry(entries);
        std::size_t selected = 0;
        const std::filesystem::path settings_path =
            data_root / "_picoos-system" / "settings.bin";
        calc::settings::Values launcher_settings{};
        if (!load_host_settings(settings_path, launcher_settings)) {
            CalcWallClock initial{sizeof(CalcWallClock),0U,0,0U,0};
            if (wall_clock_.read(&initial) == CALC_OK)
                launcher_settings.utc_offset_minutes=initial.utc_offset_minutes;
            static_cast<void>(save_host_settings(settings_path, launcher_settings));
        }
        static_cast<void>(wall_clock_.set_utc_offset(launcher_settings.utc_offset_minutes));
        std::string shown_time = local_time_text();

        if (!launch_app.empty()) {
            const auto selected_app = std::find_if(
                entries.begin(), entries.end(), [launch_app](const LauncherEntry& entry) {
                    return entry.kind == LauncherEntryKind::application &&
                           entry.path.stem().wstring() == launch_app;
                });
            if (selected_app == entries.end()) {
                std::wcerr << L"Could not find launcher package " << launch_app << L".\n";
                return CALC_ERROR_NOT_FOUND;
            }
            return launch_application(*selected_app, module_root, data_root, export_root,
                                      CALC_LAUNCH_FLAG_AUTOMATED_TEST);
        }

        CalcResult result = render_launcher(entries, selected, current, root, shown_time,
                                            launcher_settings.launcher_view);
        if (result != CALC_OK || headless_) {
            return result;
        }
        for (;;) {
            CalcInputEvent event{};
            event.struct_size = static_cast<std::uint32_t>(sizeof(event));
            result = poll_event(this, &event);
            if (result == CALC_ERROR_EXIT_REQUESTED) {
                return CALC_OK;
            }
            if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                event.key == CALC_KEY_FUNCTION_5) {
                result = run_settings(launcher_settings, settings_path);
                if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
                if (result != CALC_OK) return result;
                result = render_launcher(entries, selected, current, root, shown_time,
                                         launcher_settings.launcher_view);
                if (result != CALC_OK) return result;
            } else if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                event.key == CALC_KEY_BACK) {
                if (current == root) {
                    return CALC_OK;
                }
                current = current.parent_path();
                entries = discover_entries(current);
                if (current == root) add_settings_entry(entries);
                selected = 0;
                result = render_launcher(entries, selected, current, root, shown_time,
                                         launcher_settings.launcher_view);
                if (result != CALC_OK) return result;
            } else if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                       !entries.empty()) {
                const std::size_t previous = selected;
                const bool list = launcher_settings.launcher_view ==
                                  calc::settings::LauncherView::list;
                const std::size_t page_size = list ? 8U : 6U;
                const std::size_t row_width = list ? 1U : 3U;
                if (event.key == CALC_KEY_LEFT && selected > 0u) {
                    selected = list && selected >= page_size ? selected - page_size
                                                             : selected - 1U;
                } else if (event.key == CALC_KEY_RIGHT && selected + 1u < entries.size()) {
                    selected = list ? std::min(selected + page_size, entries.size() - 1U)
                                    : selected + 1U;
                } else if (event.key == CALC_KEY_UP && selected >= row_width) {
                    selected -= row_width;
                } else if (event.key == CALC_KEY_DOWN && selected + row_width < entries.size()) {
                    selected += row_width;
                } else if (event.key == CALC_KEY_FUNCTION_2) {
                    launcher_settings.launcher_view = list
                        ? calc::settings::LauncherView::grid
                        : calc::settings::LauncherView::list;
                    static_cast<void>(save_host_settings(settings_path, launcher_settings));
                } else if (event.key == CALC_KEY_CONFIRM &&
                           entries[selected].kind == LauncherEntryKind::settings) {
                    result = run_settings(launcher_settings, settings_path);
                    if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
                    if (result != CALC_OK) return result;
                } else if (event.key == CALC_KEY_CONFIRM &&
                           entries[selected].kind == LauncherEntryKind::folder) {
                    current = entries[selected].path;
                    entries = discover_entries(current);
                    selected = 0;
                    result = render_launcher(entries, selected, current, root, shown_time,
                                             launcher_settings.launcher_view);
                    if (result != CALC_OK) return result;
                } else if (event.key == CALC_KEY_CONFIRM &&
                           entries[selected].kind == LauncherEntryKind::application) {
                    const LauncherEntry app = entries[selected];
                    result = launch_application(app, module_root, data_root, export_root,
                                                CALC_LAUNCH_FLAG_NONE);
                    if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
                    if (result != CALC_OK) {
                        result = show_launch_error(app, result);
                        if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
                        if (result != CALC_OK) return result;
                    }
                    calc::settings::add_recent(launcher_settings, app.application_id);
                    static_cast<void>(save_host_settings(settings_path, launcher_settings));
                    shown_time = local_time_text();
                    result = render_launcher(entries, selected, current, root, shown_time,
                                             launcher_settings.launcher_view);
                    if (result != CALC_OK) return result;
                }
                if (selected != previous) {
                    result = render_launcher(entries, selected, current, root, shown_time,
                                             launcher_settings.launcher_view);
                    if (result != CALC_OK) return result;
                } else if (event.key == CALC_KEY_FUNCTION_2 ||
                           (event.key == CALC_KEY_CONFIRM &&
                            entries[selected].kind == LauncherEntryKind::settings)) {
                    result = render_launcher(entries, selected, current, root, shown_time,
                                             launcher_settings.launcher_view);
                    if (result != CALC_OK) return result;
                }
            } else if (result != CALC_OK && result != CALC_ERROR_WOULD_BLOCK) {
                return result;
            }
            const std::string latest_time = local_time_text();
            if (latest_time != shown_time) {
                shown_time = latest_time;
                result = render_launcher(entries, selected, current, root, shown_time,
                                         launcher_settings.launcher_view);
                if (result != CALC_OK) return result;
            }
            sleep_milliseconds(this, 10u);
        }
    }

    bool write_screenshot(const std::filesystem::path& path) const {
        std::ofstream output(path, std::ios::binary);
        if (!output) {
            return false;
        }
        output << "P6\n" << kDisplayWidth << ' ' << kDisplayHeight << "\n255\n";
        for (const CalcColor pixel : pixels_) {
            const std::array<char, 3> rgb{
                static_cast<char>((pixel >> 16u) & 0xffu),
                static_cast<char>((pixel >> 8u) & 0xffu),
                static_cast<char>(pixel & 0xffu)};
            output.write(rgb.data(), static_cast<std::streamsize>(rgb.size()));
        }
        return output.good();
    }

private:
    using Clock = std::chrono::steady_clock;

    static Simulator& self(void* context) { return *static_cast<Simulator*>(context); }

    static bool read_active_package(void* context, const std::uint32_t offset,
                                    const std::span<std::uint8_t> destination) {
        return read_at(static_cast<Simulator*>(context)->active_package_file_, offset, destination);
    }

    CalcResult configure_resources(const std::filesystem::path& package_path) {
        resources_.reset();
        active_package_file_ = std::ifstream{};
        api_.capabilities &= ~CALC_CAPABILITY_RESOURCES;
        api_.resources = nullptr;
        if (package_path.empty()) return CALC_OK;
        active_package_file_.open(package_path, std::ios::binary | std::ios::ate);
        const std::streamoff size = active_package_file_.tellg();
        if (size < CALC_CAPP_HEADER_SIZE_V0 || size > CALC_CAPP_MAX_FILE_SIZE_V0) return CALC_ERROR_IO;
        const calc::capp::PackageSource source{this, static_cast<std::uint32_t>(size), read_active_package};
        const auto validation = calc::capp::validate_package_stream(source, CALC_ABI_VERSION);
        if (!validation.valid() || validation.package.resource_count == 0) {
            active_package_file_ = std::ifstream{};
            return validation.valid() ? CALC_OK : CALC_ERROR_IO;
        }
        const CalcResult result = resources_.begin(source, validation.package);
        if (result == CALC_OK) {
            api_.capabilities |= CALC_CAPABILITY_RESOURCES;
            api_.resources = resources_.api();
        }
        return result;
    }

    static CalcColor rgb565(const std::uint16_t value) {
        const std::uint32_t red = ((value >> 11u) & 0x1fu) * 255u / 31u;
        const std::uint32_t green = ((value >> 5u) & 0x3fu) * 255u / 63u;
        const std::uint32_t blue = (value & 0x1fu) * 255u / 31u;
        return CALC_COLOR_RGB(red, green, blue);
    }

    CalcResult launch_application(const LauncherEntry& entry,
                                  const std::filesystem::path& module_root,
                                  const std::filesystem::path& data_root,
                                  const std::filesystem::path& export_root,
                                  const std::uint32_t launch_flags) {
        const std::filesystem::path module = find_host_module(entry, module_root);
        if (module.empty()) {
            std::wcerr << L"No Windows app module is registered for " << entry.path << L".\n";
            return CALC_ERROR_NOT_FOUND;
        }
        const std::filesystem::path app_data =
            data_root / application_data_key(entry.application_id);
        return run_application_module(module, entry.application_id, app_data, export_root,
                                      launch_flags, entry.path);
    }

    CalcResult show_launch_error(const LauncherEntry& entry, const CalcResult error) {
        constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
        constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
        constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
        constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
        constexpr CalcColor accent = CALC_COLOR_RGB(255, 112, 8);
        pixels_.fill(background);
        fill_clipped(0, 0, kDisplayWidth, 44u, panel);
        draw_text(this, 12, 12, "APP COULD NOT START", 19u, accent, 2u);
        std::string name = entry.display_name;
        if (name.size() > 32u) name.resize(32u);
        draw_text(this, 16, 86, name.data(), name.size(), text, 1u);
        std::array<char, 24> error_text{};
        static_cast<void>(std::snprintf(error_text.data(), error_text.size(), "ERROR %d",
                                       static_cast<int>(error)));
        draw_text(this, 16, 112, error_text.data(), std::strlen(error_text.data()), muted, 1u);
        draw_text(this, 16, 286, "ENTER OR ESC TO RETURN", 22u, muted, 1u);
        CalcResult result = present(this);
        if (result != CALC_OK || headless_) return result;
        for (;;) {
            CalcInputEvent event{};
            event.struct_size = static_cast<std::uint32_t>(sizeof(event));
            result = poll_event(this, &event);
            if (result == CALC_ERROR_EXIT_REQUESTED) return result;
            if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                (event.key == CALC_KEY_CONFIRM || event.key == CALC_KEY_BACK)) {
                return CALC_OK;
            }
            if (result != CALC_OK && result != CALC_ERROR_WOULD_BLOCK) return result;
            sleep_milliseconds(this, 10u);
        }
    }

    void draw_icon(const calc::capp::IconV0& icon, const std::int32_t x, const std::int32_t y,
                   const std::uint32_t scale) {
        for (std::uint32_t row = 0; row < 32u; ++row) {
            for (std::uint32_t column = 0; column < 32u; ++column) {
                const std::uint8_t packed = icon.pixels[row * 16u + column / 2u];
                const std::uint8_t index = (column & 1u) == 0u
                    ? static_cast<std::uint8_t>(packed >> 4u)
                    : static_cast<std::uint8_t>(packed & 0x0fu);
                if (index == 0u && icon.transparent_index_zero) continue;
                fill_clipped(
                    x + static_cast<std::int32_t>(column * scale),
                    y + static_cast<std::int32_t>(row * scale),
                    scale, scale, rgb565(icon.palette[index]));
            }
        }
    }

    void draw_folder_icon(const std::int32_t x, const std::int32_t y, const CalcColor body,
                          const CalcColor edge) {
        fill_clipped(x + 4, y, 28u, 10u, edge);
        fill_clipped(x, y + 8, 64u, 43u, edge);
        fill_clipped(x + 4, y + 12, 56u, 35u, body);
    }

    void draw_settings_icon(const std::int32_t x, const std::int32_t y,
                            const CalcColor color, const CalcColor center) {
        fill_clipped(x + 26, y, 14U, 64U, color);
        fill_clipped(x, y + 24, 64U, 16U, color);
        fill_clipped(x + 8, y + 8, 48U, 48U, color);
        fill_clipped(x + 18, y + 18, 28U, 28U, center);
        fill_clipped(x + 27, y + 27, 10U, 10U, color);
    }

    CalcResult render_settings(const calc::settings::Values& settings,
                               const std::size_t selected) {
        constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
        constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
        constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
        constexpr CalcColor brand_blue = CALC_COLOR_RGB(16, 108, 255);
        constexpr CalcColor brand_orange = CALC_COLOR_RGB(255, 112, 8);
        constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
        constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
        using Setting = calc::settings_menu::Item;
        constexpr auto& rows = calc::settings_menu::rows;
        pixels_.fill(background);
        draw_text(this, 14, 10, "PICOOS SETTINGS", 15U, brand_blue, 2U);
        const auto first = calc::settings_menu::page_begin(selected);
        draw_text(this, 275, 15, first ? "2/2" : "1/2", 3U, muted, 1U);
        for (std::size_t index = first; index < rows.size() && calc::settings_menu::page_begin(index) == first; ++index) {
            const auto item = rows[index].item;
            const std::int32_t y = calc::settings_menu::y(index);
            if (calc::settings_menu::separator(index)) fill_clipped(12,y-2,296,1,panel);
            const CalcColor row = index == selected ? selection : background;
            fill_clipped(12, y, 296U, calc::settings_menu::row_height, row);
            draw_text(this, 20, y + 5, rows[index].label.data(), rows[index].label.size(), text, 1U);
            std::array<char, 32> value{};
            if (item == Setting::launcher_view) {
                std::snprintf(value.data(), value.size(), "%s",
                              settings.launcher_view == calc::settings::LauncherView::list
                                  ? "LIST" : "GRID");
            } else if (item == Setting::kb_brightness) {
                std::snprintf(value.data(), value.size(), "%u",
                              static_cast<unsigned>(settings.brightness));
            } else if (item == Setting::dim_kb_after) {
                std::snprintf(value.data(), value.size(), "%u SEC",
                              static_cast<unsigned>(settings.dim_timeout_seconds));
            } else if (item == Setting::standby_after) {
                if (settings.standby_seconds) std::snprintf(value.data(), value.size(), "%lu SEC",
                    static_cast<unsigned long>(settings.standby_seconds));
                else std::snprintf(value.data(), value.size(), "0 (NEVER)");
            } else if (item == Setting::utc_offset) {
                std::snprintf(value.data(), value.size(), "UTC%s",
                              calc::time::utc_offset_text(settings.utc_offset_minutes).data());
            } else if (item == Setting::date_time) {
                std::snprintf(value.data(), value.size(), "HOST CLOCK");
            } else if (item == Setting::clear_recents) {
                std::snprintf(value.data(), value.size(), "%u ITEMS",
                              static_cast<unsigned>(settings.recent_count));
            } else if (item == Setting::printers) {
                const calc::print::Catalog& catalog = printer_manager_.catalog();
                if (printer_manager_.state() == calc::print::ManagerState::corrupt) {
                    std::snprintf(value.data(), value.size(), "NEEDS RESET");
                } else if (printer_manager_.state() == calc::print::ManagerState::io_error ||
                           printer_manager_.state() == calc::print::ManagerState::uninitialized) {
                    std::snprintf(value.data(), value.size(), "UNAVAILABLE");
                } else if (catalog.has_default && catalog.default_index < catalog.count) {
                    const std::string_view name = catalog.profiles[catalog.default_index].label_text();
                    std::snprintf(value.data(), value.size(), "%.17s", name.data());
                } else {
                    std::snprintf(value.data(), value.size(), "%u SAVED",
                                  static_cast<unsigned>(catalog.count));
                }
            } else if (item == Setting::file_shares) {
                const calc::shares::Catalog& catalog = share_manager_.catalog();
                if (share_manager_.state() == calc::shares::ManagerState::corrupt) {
                    std::snprintf(value.data(), value.size(), "NEEDS RESET");
                } else if (share_manager_.state() == calc::shares::ManagerState::io_error ||
                           share_manager_.state() == calc::shares::ManagerState::uninitialized) {
                    std::snprintf(value.data(), value.size(), "UNAVAILABLE");
                } else if (catalog.has_default && catalog.default_index < catalog.count) {
                    const std::string_view name = catalog.profiles[catalog.default_index].name_text();
                    std::snprintf(value.data(), value.size(), "%.17s", name.data());
                } else {
                    std::snprintf(value.data(), value.size(), "%u SAVED",
                                  static_cast<unsigned>(catalog.count));
                }
            } else {
                if (item == Setting::ethernet || item == Setting::bluetooth || item == Setting::shutdown)
                    std::snprintf(value.data(),value.size(),"DEVICE ONLY");
                else if (item == Setting::accessory_mode) std::snprintf(value.data(),value.size(),"%s",settings.gpio_header?"GPIO":"ETHERNET");
                else if (item == Setting::lcd_brightness) std::snprintf(value.data(), value.size(), "%u", static_cast<unsigned>(settings.lcd_brightness));
                else std::snprintf(value.data(), value.size(), "%s", item == Setting::tcp_route
                    ? calc::settings::tcp_route_text(settings.tcp_route) : "HOST BUILD");
            }
            draw_text(this, 181, y + 5, value.data(), std::strlen(value.data()),
                      brand_orange, 1U);
        }
        fill_clipped(0, 300, kDisplayWidth, 20U, panel);
        const auto selection_item = rows[selected].item;
        const std::string_view footer = selection_item == Setting::tcp_route ? "HOST USES WINDOWS ROUTING" :
            selection_item == Setting::standby_after ? calc::settings_menu::standby_hint :
            selection_item == Setting::accessory_mode ? calc::settings_menu::restart_hint : "ARROWS CHANGE  ENTER SELECT";
        draw_text(this, 8, 307, footer.data(), footer.size(), muted, 1U);
        return present(this);
    }

    CalcResult run_settings(calc::settings::Values& settings,
                            const std::filesystem::path& settings_path) {
        using Setting = calc::settings_menu::Item;
        constexpr std::size_t item_count = calc::settings_menu::rows.size();
        std::size_t selected{};
        bool appending_seconds{};
        CalcResult result = render_settings(settings, selected);
        if (result != CALC_OK) return result;
        for (;;) {
            CalcInputEvent event{};
            event.struct_size = static_cast<std::uint32_t>(sizeof(event));
            result = poll_event(this, &event);
            if (result == CALC_ERROR_EXIT_REQUESTED) return result;
            if (result == CALC_ERROR_WOULD_BLOCK) {
                sleep_milliseconds(this, 10U);
                continue;
            }
            if (result != CALC_OK) return result;
            bool changed = false;
            const bool seconds_row = calc::settings_menu::rows[selected].item == Setting::standby_after;
            if (seconds_row && event.type == CALC_INPUT_EVENT_TEXT) {
                changed = calc::settings_menu::edit_seconds(settings.standby_seconds, appending_seconds, event.codepoint);
                if (!changed) continue;
            } else if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            else if (event.key == CALC_KEY_BACK || event.key == CALC_KEY_FUNCTION_5) return CALC_OK;
            else if (seconds_row && event.key == CALC_KEY_BACKSPACE) {
                changed = calc::settings_menu::edit_seconds(settings.standby_seconds, appending_seconds, 8);
            } else if (event.key == CALC_KEY_UP) {
                appending_seconds = false;
                selected = selected == 0U ? item_count - 1U : selected - 1U;
            } else if (event.key == CALC_KEY_DOWN) {
                appending_seconds = false;
                selected = (selected + 1U) % item_count;
            } else {
                if (event.key == CALC_KEY_CONFIRM) appending_seconds = false;
                const int direction = event.key == CALC_KEY_LEFT ? -1
                                    : event.key == CALC_KEY_RIGHT ? 1 : 0;
                const auto selected_setting = calc::settings_menu::rows[selected].item;
                if (selected_setting == Setting::launcher_view && (direction != 0 || event.key == CALC_KEY_CONFIRM)) {
                    settings.launcher_view =
                        settings.launcher_view == calc::settings::LauncherView::grid
                            ? calc::settings::LauncherView::list
                            : calc::settings::LauncherView::grid;
                    changed = true;
                } else if (selected_setting == Setting::kb_brightness && direction != 0) {
                    settings.brightness = static_cast<std::uint8_t>(std::clamp(
                        static_cast<int>(settings.brightness) + direction * 16, 16, 255));
                    changed = true;
                } else if (selected_setting == Setting::dim_kb_after && direction != 0) {
                    settings.dim_timeout_seconds = static_cast<std::uint16_t>(std::clamp(
                        static_cast<int>(settings.dim_timeout_seconds) + direction * 15,
                        static_cast<int>(calc::settings::minimum_dim_timeout_seconds),
                        static_cast<int>(calc::settings::maximum_dim_timeout_seconds)));
                    changed = true;
                } else if (selected_setting == Setting::utc_offset && direction != 0) {
                    const auto offset=std::clamp<std::int32_t>(
                        settings.utc_offset_minutes + direction * 30, -14 * 60, 14 * 60);
                    changed=offset!=settings.utc_offset_minutes;
                    settings.utc_offset_minutes=offset;
                    if(changed) static_cast<void>(wall_clock_.set_utc_offset(offset));
                } else if (selected_setting == Setting::clear_recents && event.key == CALC_KEY_CONFIRM) {
                    calc::settings::clear_recents(settings);
                    changed = true;
                } else if (selected_setting == Setting::printers && event.key == CALC_KEY_CONFIRM) {
                    result = run_printer_settings();
                    if (result == CALC_ERROR_EXIT_REQUESTED) return result;
                    if (result != CALC_OK) return result;
                } else if (selected_setting == Setting::file_shares && event.key == CALC_KEY_CONFIRM) {
                    result = run_share_settings();
                    if (result == CALC_ERROR_EXIT_REQUESTED) return result;
                    if (result != CALC_OK) return result;
                } else if (selected_setting == Setting::wifi && event.key == CALC_KEY_CONFIRM) {
                    result = run_wifi_settings(settings_path.parent_path());
                    if (result != CALC_OK) return result;
                } else if (selected_setting == Setting::tcp_route && (direction != 0 || event.key == CALC_KEY_CONFIRM)) {
                    settings.tcp_route = calc::settings::next_tcp_route(settings.tcp_route, direction);
                    changed = true;
                } else if (selected_setting == Setting::accessory_mode && (direction != 0 || event.key == CALC_KEY_CONFIRM)) {
                    settings.gpio_header=!settings.gpio_header;changed=true;
                } else if (selected_setting == Setting::lcd_brightness && direction != 0) {
                    const auto next = calc::settings::adjust_lcd_brightness(settings.lcd_brightness, direction);
                    changed = next != settings.lcd_brightness;
                    settings.lcd_brightness = next;
                }
            }
            if (changed && !save_host_settings(settings_path, settings)) return CALC_ERROR_IO;
            result = render_settings(settings, selected);
            if (result != CALC_OK) return result;
        }
    }

    CalcResult run_wifi_settings(const std::filesystem::path& root) {
        picoos::sim::HostWifiStore store;
        if (store.begin(root) != CALC_OK) return CALC_ERROR_IO;
        struct State { calc::wifi::Catalog catalog; calc::wifi::Store store; bool writable; };
        State state{{}, store.backend(), true};
        std::array<std::uint8_t, calc::wifi::encoded_size> bytes{};
        std::size_t read{};
        const auto loaded = state.store.load(state.store.context, bytes.data(), bytes.size(), read);
        if (loaded != CALC_ERROR_NOT_FOUND)
            state.writable = loaded == CALC_OK && calc::wifi::decode(std::span(bytes).first(read), state.catalog);
        calc::wifi::Settings page({&state, &state.catalog,
            [](void* context, const calc::wifi::Catalog& next) -> CalcResult {
                auto& s = *static_cast<State*>(context);
                if (!s.writable) return CALC_ERROR_IO;
                std::array<std::uint8_t, calc::wifi::encoded_size> encoded{};
                if (!calc::wifi::encode(next, encoded)) return CALC_ERROR_INVALID_ARGUMENT;
                const auto result = s.store.replace(s.store.context, encoded.data(), encoded.size());
                if (result == CALC_OK) s.catalog = next;
                return result;
            },
            [](void*, std::size_t) -> CalcResult { return CALC_ERROR_UNSUPPORTED; },
            [](void* context, char* text, std::size_t capacity) {
                const auto& s = *static_cast<State*>(context);
                std::snprintf(text, capacity, "%s", s.writable ? "EMULATOR USES WINDOWS NETWORK" : "PROFILE FILE ERROR - NOT OVERWRITTEN");
            }});
        const calc::sdk::Canvas canvas(&display_);
        auto result = page.draw(canvas);
        while (result == CALC_OK) {
            CalcInputEvent event{}; event.struct_size = sizeof(event);
            result = poll_event(this, &event);
            if (result == CALC_ERROR_WOULD_BLOCK) { sleep_milliseconds(this, 10U); result = CALC_OK; continue; }
            if (result != CALC_OK) return result;
            if (page.handle(event)) return CALC_OK;
            result = page.draw(canvas);
        }
        return result;
    }

    CalcResult render_printer_settings(const calc::print::ui::Controller& controller,
                                       const std::string_view status) {
        constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
        constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
        constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
        constexpr CalcColor brand_blue = CALC_COLOR_RGB(16, 108, 255);
        constexpr CalcColor brand_orange = CALC_COLOR_RGB(255, 112, 8);
        constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
        constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
        constexpr CalcColor danger = CALC_COLOR_RGB(224, 76, 76);
        pixels_.fill(background);
        draw_text(this, 14, 10, "PRINTERS", 8U, brand_blue, 2U);

        const calc::print::Catalog& catalog = printer_manager_.catalog();
        if (controller.page() == calc::print::ui::Page::profiles) {
            if (printer_manager_.state() == calc::print::ManagerState::corrupt) {
                draw_text(this, 16, 42, "SAVED CATALOG IS DAMAGED", 24U, danger, 1U);
                fill_clipped(12, 72, 296U, 28U, selection);
                draw_text(this, 20, 80, "RESET SAVED PRINTERS", 20U, text, 1U);
            } else if (printer_manager_.state() == calc::print::ManagerState::io_error ||
                       printer_manager_.state() == calc::print::ManagerState::uninitialized) {
                draw_text(this, 16, 48, "PROFILE STORAGE UNAVAILABLE", 27U, danger, 1U);
            } else {
                const std::size_t rows = controller.row_count();
                for (std::size_t row = 0U; row < rows; ++row) {
                    const std::int32_t y = 42 + static_cast<std::int32_t>(row) * 27;
                    fill_clipped(12, y, 296U, 23U,
                                 row == controller.selected_row() ? selection : background);
                    if (row == 0U) {
                        draw_text(this, 20, y + 5, "SCAN WI-FI FOR PRINTERS", 22U,
                                  brand_orange, 1U);
                    } else {
                        const std::size_t index = row - 1U;
                        const std::string_view name = catalog.profiles[index].label_text();
                        draw_text(this, 20, y + 5, name.data(),
                                  std::min<std::size_t>(name.size(), 31U), text, 1U);
                        if (!catalog.profiles[index].languages)
                            draw_text(this,230,y+5,"UNSUPPORTED",11U,muted,1U);
                        if (catalog.has_default && catalog.default_index == index)
                            draw_text(this, 291, y + 5, "*", 1U, brand_orange, 1U);
                    }
                }
                if (catalog.count == 0U)
                    draw_text(this, 20, 78, "NO SAVED PRINTERS", 17U, muted, 1U);
            }
        } else if (controller.page() == calc::print::ui::Page::details) {
            const calc::print::Profile* profile = controller.selected_profile();
            if (profile != nullptr) {
                const std::string_view name = profile->label_text();
                const std::string_view host = profile->host_text();
                const std::string_view model = name == profile->model_text()
                    ? profile->name_text() : profile->model_text();
                draw_text(this, 16, 42, name.data(), std::min<std::size_t>(name.size(), 34U),
                          text, 1U);
                if (!model.empty())
                    draw_text(this, 16, 58, model.data(),
                              std::min<std::size_t>(model.size(), 45U), muted, 1U);
                draw_text(this, 16, 74, host.data(), std::min<std::size_t>(host.size(), 45U),
                          muted, 1U);
                constexpr std::array<std::string_view, 4U> labels{
                    "MAKE DEFAULT", "OUTPUT LANGUAGE", "PAPER SIZE", "REMOVE PRINTER"};
                for (std::size_t row = 0U; row < labels.size(); ++row) {
                    const std::int32_t y = 100 + static_cast<std::int32_t>(row) * 38;
                    fill_clipped(12, y, 296U, 32U,
                                 row == controller.selected_row() ? selection : background);
                    draw_text(this, 20, y + 10, labels[row].data(), labels[row].size(),
                              row == 3U ? danger : text, 1U);
                    const char* value = "";
                    if (row == 0U)
                        value = catalog.has_default &&
                                        catalog.default_index == controller.selected_profile_index()
                                    ? "YES" : "NO";
                    else if (row == 1U) {
                        switch (profile->preferred_language) {
                            case calc::print::Language::automatic:
                                switch (calc::print::effective_language(*profile)) {
                                    case calc::print::Language::pdf: value = "AUTO:PDF"; break;
                                    case calc::print::Language::postscript: value = "AUTO:PS"; break;
                                    case calc::print::Language::pcl5e: value = "AUTO:PCL"; break;
                                    case calc::print::Language::pwg_raster: value = "AUTO:PWG"; break;
                                    case calc::print::Language::plain_text: value = "AUTO:TXT"; break;
                                    case calc::print::Language::automatic: value = "UNSUPPORTED"; break;
                                }
                                break;
                            case calc::print::Language::pdf: value = "PDF"; break;
                            case calc::print::Language::postscript: value = "POSTSCRIPT"; break;
                            case calc::print::Language::pcl5e: value = "PCL 5E"; break;
                            case calc::print::Language::pwg_raster: value = "PWG RASTER"; break;
                            case calc::print::Language::plain_text: value = "TEXT"; break;
                        }
                    } else if (row == 2U) {
                        if (profile->default_paper == calc::print::paper_letter) value = "LETTER";
                        else if (profile->default_paper == calc::print::paper_legal) value = "LEGAL";
                        else if (profile->default_paper == calc::print::paper_a4) value = "A4";
                        else value = "AUTO";
                    }
                    draw_text(this, 225, y + 10, value, std::strlen(value), brand_orange, 1U);
                }
            }
        } else {
            const calc::print::Profile* profile = controller.selected_profile();
            draw_text(this, 20, 72, "REMOVE THIS SAVED PRINTER?", 26U, danger, 1U);
            if (profile != nullptr) {
                const std::string_view name = profile->label_text();
                draw_text(this, 20, 102, name.data(), std::min<std::size_t>(name.size(), 34U),
                          text, 1U);
            }
            constexpr std::array<std::string_view, 2U> choices{"YES, REMOVE", "NO, KEEP IT"};
            for (std::size_t row = 0U; row < choices.size(); ++row) {
                const std::int32_t y = 150 + static_cast<std::int32_t>(row) * 42;
                fill_clipped(34, y, 252U, 32U,
                             row == controller.selected_row() ? selection : background);
                draw_text(this, 50, y + 10, choices[row].data(), choices[row].size(),
                          row == 0U ? danger : text, 1U);
            }
        }
        if (!status.empty())
            draw_text(this, 10, 284, status.data(), std::min<std::size_t>(status.size(), 48U),
                      status.find("FAILED") != std::string_view::npos ||
                              status.find("CLOSED") != std::string_view::npos
                          ? danger : brand_orange, 1U);
        fill_clipped(0, 300, kDisplayWidth, 20U, panel);
        draw_text(this, 8, 307, "ENTER SELECTS  ESC BACK", 23U, muted, 1U);
        return present(this);
    }

    CalcResult run_printer_settings() {
        calc::print::ui::Controller controller(printer_manager_);
        controller.begin();
        std::array<char, 64U> status_buffer{};
        std::string_view status;
        CalcResult result = render_printer_settings(controller, status);
        if (result != CALC_OK) return result;
        for (;;) {
            CalcInputEvent event{};
            event.struct_size = static_cast<std::uint32_t>(sizeof(event));
            result = poll_event(this, &event);
            if (result == CALC_ERROR_EXIT_REQUESTED) return result;
            if (result == CALC_ERROR_WOULD_BLOCK) {
                sleep_milliseconds(this, 10U);
                continue;
            }
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
            if (event.key == CALC_KEY_FUNCTION_5) return CALC_OK;
            const calc::print::ui::EventResult action = controller.handle(event.key);
            if (action.action == calc::print::ui::Action::leave) return CALC_OK;
            if (action.action == calc::print::ui::Action::request_scan) {
                status = "SCANNING WI-FI...";
                result = render_printer_settings(controller, status);
                if (result != CALC_OK) return result;
                picoos::sim::PrinterDiscoveryStats stats{};
                const CalcResult scan_result = printer_discovery_.scan(printer_manager_, stats);
                status_buffer.fill('\0');
                if (scan_result == CALC_ERROR_NOT_FOUND) {
                    status = "NO ACTIVE WI-FI INTERFACE";
                } else if (scan_result != CALC_OK) {
                    status = "PRINTER DISCOVERY FAILED";
                } else if (stats.saved_profiles != 0U) {
                    static_cast<void>(std::snprintf(
                        status_buffer.data(), status_buffer.size(), "%u PRINTER%s SAVED",
                        static_cast<unsigned>(stats.saved_profiles),
                        stats.saved_profiles == 1U ? "" : "S"));
                    status = status_buffer.data();
                } else if (stats.raw_probe_failures != 0U) {
                    status = "PRINTER FOUND; PORT 9100 CLOSED";
                } else if (stats.missing_capabilities != 0U) {
                    status = "FOUND; OUTPUT PDL NOT ADVERTISED";
                } else if (stats.raw_instances != 0U &&
                           stats.descriptive_matches == 0U) {
                    status = "RAW PRINT FOUND; IPP REQUIRED";
                } else {
                    status = "NO QUALIFIED PRINTERS FOUND";
                }
            } else if (action.result == CALC_ERROR_IO) {
                status = "COULD NOT SAVE CHANGE";
            } else if (action.result != CALC_OK) {
                status = "PRINTER SETTING FAILED";
            } else if (action.action == calc::print::ui::Action::redraw) {
                status = {};
            }
            if (action.action != calc::print::ui::Action::ignored) {
                result = render_printer_settings(controller, status);
                if (result != CALC_OK) return result;
            }
        }
    }

    CalcResult render_share_settings(const calc::shares::ui::Controller& controller,
                                     const std::string_view status) {
        constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
        constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
        constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
        constexpr CalcColor brand_blue = CALC_COLOR_RGB(16, 108, 255);
        constexpr CalcColor brand_orange = CALC_COLOR_RGB(255, 112, 8);
        constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
        constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
        constexpr CalcColor danger = CALC_COLOR_RGB(224, 76, 76);
        pixels_.fill(background);
        draw_text(this, 14, 10, "FILE SHARES", 11U, brand_blue, 2U);

        const calc::shares::Catalog& catalog = share_manager_.catalog();
        if (controller.page() == calc::shares::ui::Page::profiles) {
            if (share_manager_.state() == calc::shares::ManagerState::corrupt) {
                draw_text(this, 16, 42, "SAVED CATALOG IS DAMAGED", 24U, danger, 1U);
                fill_clipped(12, 72, 296U, 28U, selection);
                draw_text(this, 20, 80, "RESET SAVED SHARES", 18U, text, 1U);
            } else if (share_manager_.state() == calc::shares::ManagerState::io_error ||
                       share_manager_.state() == calc::shares::ManagerState::uninitialized) {
                draw_text(this, 16, 48, "PROFILE STORAGE UNAVAILABLE", 27U, danger, 1U);
            } else {
                for (std::size_t row = 0U; row < controller.row_count(); ++row) {
                    const std::int32_t y = 42 + static_cast<std::int32_t>(row) * 27;
                    fill_clipped(12, y, 296U, 23U,
                                 row == controller.selected_row() ? selection : background);
                    if (row == 0U) {
                        draw_text(this, 20, y + 5, "+ ADD FILE SHARE", 16U,
                                  brand_orange, 1U);
                    } else {
                        const std::size_t index = row - 1U;
                        const std::string_view name = catalog.profiles[index].name_text();
                        draw_text(this, 20, y + 5, name.data(),
                                  std::min<std::size_t>(name.size(), 42U), text, 1U);
                        if (catalog.has_default && catalog.default_index == index)
                            draw_text(this, 291, y + 5, "*", 1U, brand_orange, 1U);
                    }
                }
                if (catalog.count == 0U)
                    draw_text(this, 20, 78, "NO SAVED FILE SHARES", 20U, muted, 1U);
            }
        } else if (controller.page() == calc::shares::ui::Page::details) {
            const calc::shares::Profile* profile = controller.selected_profile();
            if (profile != nullptr) {
                const std::string_view name = profile->name_text();
                std::string endpoint(profile->server_text());
                endpoint += '/';
                endpoint.append(profile->share_text());
                draw_text(this, 16, 42, name.data(), std::min<std::size_t>(name.size(), 44U),
                          text, 1U);
                draw_text(this, 16, 59, endpoint.data(), std::min<std::size_t>(endpoint.size(), 48U),
                          muted, 1U);
                constexpr std::array<std::string_view, 4U> labels{
                    "EDIT PROFILE", "MAKE DEFAULT", "TEST CONNECTION", "REMOVE SHARE"};
                for (std::size_t row = 0U; row < labels.size(); ++row) {
                    const std::int32_t y = 92 + static_cast<std::int32_t>(row) * 42;
                    fill_clipped(12, y, 296U, 34U,
                                 row == controller.selected_row() ? selection : background);
                    draw_text(this, 20, y + 11, labels[row].data(), labels[row].size(),
                              row == 3U ? danger : text, 1U);
                    if (row == 1U) {
                        const char* value = catalog.has_default &&
                                                    catalog.default_index ==
                                                        controller.selected_profile_index()
                                                ? "YES" : "NO";
                        draw_text(this, 270, y + 11, value, std::strlen(value),
                                  brand_orange, 1U);
                    }
                }
            }
        } else if (controller.page() == calc::shares::ui::Page::edit) {
            constexpr std::array<std::string_view, calc::shares::ui::edit_row_count> labels{
                "NAME", "SERVER", "SHARE", "USER (BLANK = ANONYMOUS)", "PASSWORD", "DOMAIN", "ROOT",
                "SAVE PROFILE", "CANCEL"};
            const std::size_t selected = controller.selected_row();
            const std::size_t first = std::min<std::size_t>(
                selected > 3U ? selected - 3U : 0U,
                calc::shares::ui::edit_row_count - 7U);
            for (std::size_t visible = 0U; visible < 7U; ++visible) {
                const std::size_t row = first + visible;
                const std::int32_t y = 40 + static_cast<std::int32_t>(visible) * 35;
                fill_clipped(10, y, 300U, 31U, row == selected ? selection : background);
                draw_text(this, 16, y + 4, labels[row].data(), labels[row].size(),
                          row == 8U ? muted : (row == 7U ? brand_orange : text), 1U);
                if (row < calc::shares::ui::editable_field_count) {
                    std::string value(controller.field_text(row));
                    if (row == 4U) value.assign(value.size(), '*');
                    if (value.size() > 28U) value = "..." + value.substr(value.size() - 25U);
                    draw_text(this, 16, y + 17, value.data(), value.size(),
                              row == selected ? brand_orange : muted, 1U);
                }
            }
        } else {
            const calc::shares::Profile* profile = controller.selected_profile();
            draw_text(this, 20, 72, "REMOVE THIS SAVED SHARE?", 24U, danger, 1U);
            if (profile != nullptr) {
                const std::string_view name = profile->name_text();
                draw_text(this, 20, 102, name.data(), std::min<std::size_t>(name.size(), 44U),
                          text, 1U);
            }
            constexpr std::array<std::string_view, 2U> choices{"YES, REMOVE", "NO, KEEP IT"};
            for (std::size_t row = 0U; row < choices.size(); ++row) {
                const std::int32_t y = 150 + static_cast<std::int32_t>(row) * 42;
                fill_clipped(34, y, 252U, 32U,
                             row == controller.selected_row() ? selection : background);
                draw_text(this, 50, y + 10, choices[row].data(), choices[row].size(),
                          row == 0U ? danger : text, 1U);
            }
        }
        if (!status.empty())
            draw_text(this, 10, 284, status.data(), std::min<std::size_t>(status.size(), 48U),
                      status.find("FAILED") != std::string_view::npos ? danger : brand_orange,
                      1U);
        fill_clipped(0, 300, kDisplayWidth, 20U, panel);
        draw_text(this, 8, 307,
                  controller.page() == calc::shares::ui::Page::edit
                      ? "TYPE DIRECTLY  ENTER NEXT  ESC CANCEL"
                      : "ENTER SELECTS  ESC BACK",
                  controller.page() == calc::shares::ui::Page::edit ? 36U : 23U,
                  muted, 1U);
        return present(this);
    }

    CalcResult run_share_settings() {
        calc::shares::ui::Controller controller(share_manager_);
        controller.begin();
        std::string_view status;
        CalcResult result = render_share_settings(controller, status);
        if (result != CALC_OK) return result;
        for (;;) {
            CalcInputEvent event{};
            event.struct_size = static_cast<std::uint32_t>(sizeof(event));
            result = poll_event(this, &event);
            if (result == CALC_ERROR_EXIT_REQUESTED) return result;
            if (result == CALC_ERROR_WOULD_BLOCK) {
                sleep_milliseconds(this, 10U);
                continue;
            }
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN &&
                event.type != CALC_INPUT_EVENT_TEXT)
                continue;
            if (event.type == CALC_INPUT_EVENT_KEY_DOWN &&
                event.key == CALC_KEY_FUNCTION_5)
                return CALC_OK;
            const calc::shares::ui::EventResult action =
                event.type == CALC_INPUT_EVENT_TEXT
                    ? controller.handle_text(event.codepoint)
                    : controller.handle_key(event.key);
            if (action.action == calc::shares::ui::Action::leave) return CALC_OK;
            if (action.action == calc::shares::ui::Action::request_test) {
                const std::size_t index = controller.selected_profile_index();
                const CalcResult test_result = activate_exchange_location(
                    {ExchangeLocationKind::smb, index});
                status = test_result == CALC_OK ? "SIMULATED SHARE READY"
                                                : "SHARE TEST FAILED";
            } else if (action.result == CALC_ERROR_INVALID_ARGUMENT) {
                status = calc::shares::validation_message(calc::shares::validate(controller.draft()));
            } else if (action.result == CALC_ERROR_ALREADY_EXISTS) {
                status = "SERVER/SHARE ALREADY SAVED";
            } else if (action.result == CALC_ERROR_NO_SPACE) {
                status = "FIELD OR CATALOG IS FULL";
            } else if (action.result == CALC_ERROR_IO) {
                status = "COULD NOT SAVE CHANGE";
            } else if (action.result != CALC_OK) {
                status = "SHARE SETTING FAILED";
            } else if (action.action == calc::shares::ui::Action::redraw) {
                status = {};
            }
            if (action.action != calc::shares::ui::Action::ignored) {
                result = render_share_settings(controller, status);
                if (result != CALC_OK) return result;
            }
        }
    }

    CalcResult render_launcher(const std::vector<LauncherEntry>& entries,
                               const std::size_t selected,
                               const std::filesystem::path& current,
                               const std::filesystem::path& root,
                               const std::string_view shown_time,
                               const calc::settings::LauncherView view) {
        constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
        constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
        constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
        constexpr CalcColor brand_blue = CALC_COLOR_RGB(16, 108, 255);
        constexpr CalcColor brand_blue_shadow = CALC_COLOR_RGB(0, 42, 170);
        constexpr CalcColor brand_orange = CALC_COLOR_RGB(255, 112, 8);
        constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
        constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
        constexpr CalcColor folder = CALC_COLOR_RGB(255, 185, 55);
        constexpr CalcColor folder_edge = CALC_COLOR_RGB(197, 112, 22);
        pixels_.fill(background);
        fill_clipped(0, 0, kDisplayWidth, 44u, panel);
        draw_text(this, 12, 11, "PIC", 3u, brand_blue, 3u);
        draw_text(this, 65, 13, "O", 1u, brand_blue_shadow, 3u);
        draw_text(this, 63, 11, "OS", 2u, brand_orange, 3u);
        const std::string heading = current == root ? "APPS" : current.filename().string();
        std::string short_heading = heading;
        if (short_heading.size() > 14u) short_heading.resize(14u);
        draw_text(this, 226, 17, short_heading.data(), short_heading.size(), muted, 1u);

        if (entries.empty()) {
            draw_text(this, 102, 136, "EMPTY FOLDER", 12u, text, 1u);
        } else if (view == calc::settings::LauncherView::grid) {
            const std::size_t page_start = (selected / 6u) * 6u;
            const std::size_t page_end = std::min(entries.size(), page_start + 6u);
            for (std::size_t index = page_start; index < page_end; ++index) {
                const auto visible_index = index - page_start;
                const auto column = static_cast<std::int32_t>(visible_index % 3u);
                const auto row = static_cast<std::int32_t>(visible_index / 3u);
                const std::int32_t tile_x = 10 + column * 103;
                const std::int32_t tile_y = 52 + row * 119;
                fill_clipped(tile_x, tile_y, 94u, 111u, index == selected ? selection : panel);
                if (entries[index].kind == LauncherEntryKind::settings) {
                    draw_settings_icon(tile_x + 15, tile_y + 6,
                                       index == selected ? brand_orange : muted, panel);
                } else if (entries[index].kind == LauncherEntryKind::folder) {
                    draw_folder_icon(tile_x + 15, tile_y + 12, folder, folder_edge);
                } else if (entries[index].icon.has_value()) {
                    draw_icon(*entries[index].icon, tile_x + 15, tile_y + 6, 2u);
                }
                std::string label = entries[index].display_name;
                if (label.size() > 14u) label.resize(14u);
                const std::int32_t label_x = tile_x + std::max<std::int32_t>(
                    5, (94 - static_cast<std::int32_t>(label.size() * 6u)) / 2);
                draw_text(this, label_x, tile_y + 78, label.data(), label.size(), text, 1u);
                const std::string_view detail = entries[index].kind == LauncherEntryKind::settings
                    ? std::string_view{"SYSTEM"}
                    : entries[index].kind == LauncherEntryKind::folder
                        ? std::string_view{"FOLDER"}
                        : std::string_view{entries[index].version};
                draw_text(this, tile_x + 7, tile_y + 96, detail.data(), detail.size(), muted, 1u);
            }
        } else {
            const std::size_t page_start = (selected / 8U) * 8U;
            const std::size_t page_end = std::min(entries.size(), page_start + 8U);
            for (std::size_t index = page_start; index < page_end; ++index) {
                const std::int32_t y = 48 + static_cast<std::int32_t>(index - page_start) * 30;
                const CalcColor row = index == selected ? selection : background;
                fill_clipped(12, y, 296U, 27U, row);
                const char* marker = entries[index].kind == LauncherEntryKind::settings ? "*"
                                   : entries[index].kind == LauncherEntryKind::folder ? ">" : " ";
                draw_text(this, 20, y + 8, marker, 1U,
                          entries[index].kind == LauncherEntryKind::folder ? folder
                                                                           : brand_orange, 1U);
                draw_text(this, 36, y + 8, entries[index].display_name.data(),
                          entries[index].display_name.size(), text, 1U);
                const std::string_view detail = entries[index].kind == LauncherEntryKind::settings
                    ? std::string_view{"SYSTEM"}
                    : entries[index].kind == LauncherEntryKind::folder
                        ? std::string_view{"FOLDER"}
                        : std::string_view{entries[index].version};
                draw_text(this, 246, y + 8, detail.data(), detail.size(), muted, 1U);
            }
        }
        fill_clipped(0, 300, kDisplayWidth, 20u, panel);
        const std::size_t page_size = view == calc::settings::LauncherView::list ? 8U : 6U;
        if (entries.size() > page_size) {
            std::array<char, 16> page_text{};
            static_cast<void>(std::snprintf(
                page_text.data(), page_text.size(), "PAGE %u/%u",
                static_cast<unsigned int>(selected / page_size + 1u),
                static_cast<unsigned int>((entries.size() + page_size - 1U) / page_size)));
            draw_text(this, 8, 307, page_text.data(), std::strlen(page_text.data()), muted, 1u);
        } else if (current != root) {
            draw_text(this, 8, 307, "ESC: PARENT", 11u, muted, 1u);
        } else {
            draw_text(this, 8, 307, "F5 SETTINGS", 11U, muted, 1U);
        }
        draw_text(this, 282, 307, shown_time.data(), shown_time.size(), text, 1u);
        return present(this);
    }

    CalcResult load_export_picker_page() {
        std::array<picoos::sim::ExportDirectoryEntry,
                   calc::network_export::picker_page_capacity> entries{};
        std::size_t count{};
        bool more{};
        const CalcResult listed = host_export_.list_directories(
            export_picker_.path().value(), export_picker_.page_offset(), entries, count, more);
        if (listed != CALC_OK) return listed;
        return export_picker_.set_page(export_picker_.page_offset(),
                                       std::span(entries.data(), count), more);
    }

    CalcResult render_export_picker() {
        constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
        constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
        constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
        constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
        constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
        constexpr CalcColor accent = CALC_COLOR_RGB(255, 112, 8);
        pixels_.fill(background);
        fill_clipped(0, 0, kDisplayWidth, 44U, panel);
        draw_text(this, 12, 12, "EXPORT FILE", 11U, text, 2U);

        std::string path = active_location_name_ + ":/";
        path.append(export_picker_.path().value());
        if (path.size() > 48U) path = "..." + path.substr(path.size() - 45U);
        draw_text(this, 12, 54, path.data(), path.size(), muted, 1U);

        for (std::size_t index = 0U; index < export_picker_.row_count(); ++index) {
            const auto row = export_picker_.row(index);
            const std::int32_t y = 74 + static_cast<std::int32_t>(index * 18U);
            if (index == export_picker_.selected_row()) {
                fill_clipped(8, y - 4, 304U, 17U, selection);
            }
            const CalcColor color = row.kind == calc::network_export::PickerRowKind::export_here
                ? accent : text;
            draw_text(this, 16, y, row.label.data(), row.label.size(), color, 1U);
        }
        fill_clipped(0, 300, kDisplayWidth, 20U, panel);
        draw_text(this, 8, 307, "UP/DOWN  ENTER  ESC", 19U, muted, 1U);
        return present(this);
    }

    [[nodiscard]] std::size_t exchange_location_count() const {
        return 1U + share_manager_.catalog().count;
    }

    [[nodiscard]] std::string_view exchange_location_name(const std::size_t row) const {
        if (row == 0U) return "Shared";
        const auto& catalog = share_manager_.catalog();
        const std::size_t profile = row - 1U;
        return profile < catalog.count ? catalog.profiles[profile].name_text()
                                       : std::string_view{};
    }

    CalcResult select_exchange_location(const char* heading, ExchangeLocation& location) {
        const auto& catalog = share_manager_.catalog();
        if (headless_) {
            if (catalog.count != 0U) {
                location = {ExchangeLocationKind::smb,
                            catalog.has_default ? catalog.default_index : 0U};
            } else {
                location = {ExchangeLocationKind::shared, 0U};
            }
            return CALC_OK;
        }
        std::size_t selected{};
        for (;;) {
            constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
            constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
            constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
            constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
            constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
            constexpr CalcColor accent = CALC_COLOR_RGB(255, 112, 8);
            pixels_.fill(background);
            fill_clipped(0, 0, kDisplayWidth, 44U, panel);
            draw_text(this, 12, 12, heading, std::strlen(heading), text, 2U);
            draw_text(this, 12, 54, "CHOOSE A LOCATION", 17U, muted, 1U);
            for (std::size_t row = 0U; row < exchange_location_count(); ++row) {
                const std::int32_t y = 82 + static_cast<std::int32_t>(row * 24U);
                if (row == selected) fill_clipped(8, y - 5, 304U, 21U, selection);
                const std::string_view name = exchange_location_name(row);
                draw_text(this, 16, y, name.data(), name.size(),
                          row == 0U ? accent : text, 1U);
            }
            fill_clipped(0, 300, kDisplayWidth, 20U, panel);
            draw_text(this, 8, 307, "UP/DOWN  ENTER  ESC", 19U, muted, 1U);
            CalcResult result = present(this);
            if (result != CALC_OK) return result;
            for (;;) {
                CalcInputEvent event{};
                event.struct_size = static_cast<std::uint32_t>(sizeof(event));
                result = poll_event(this, &event);
                if (result == CALC_ERROR_EXIT_REQUESTED) return result;
                if (result == CALC_ERROR_WOULD_BLOCK) {
                    sleep_milliseconds(this, 10U);
                    continue;
                }
                if (result != CALC_OK) return result;
                if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;
                if (event.key == CALC_KEY_BACK) return CALC_ERROR_EXIT_REQUESTED;
                if (event.key == CALC_KEY_CONFIRM) {
                    location = selected == 0U
                        ? ExchangeLocation{ExchangeLocationKind::shared, 0U}
                        : ExchangeLocation{ExchangeLocationKind::smb, selected - 1U};
                    return CALC_OK;
                }
                if (event.key == CALC_KEY_UP || event.key == CALC_KEY_LEFT) {
                    selected = selected == 0U ? exchange_location_count() - 1U
                                              : selected - 1U;
                    break;
                }
                if (event.key == CALC_KEY_DOWN || event.key == CALC_KEY_RIGHT) {
                    selected = (selected + 1U) % exchange_location_count();
                    break;
                }
            }
        }
    }

    CalcResult activate_exchange_location(const ExchangeLocation& location) {
        host_export_.end();
        host_import_.end();
        std::filesystem::path root;
        if (location.kind == ExchangeLocationKind::shared) {
            root = public_shared_root_;
            active_location_name_ = "Shared";
        } else {
            const auto& catalog = share_manager_.catalog();
            if (location.profile_index >= catalog.count) return CALC_ERROR_NOT_FOUND;
            root = location.profile_index == 0U
                ? simulated_smb_root_
                : simulated_smb_root_.parent_path() /
                      ("sim-network-share-" + std::to_string(location.profile_index + 1U));
            active_location_name_.assign(catalog.profiles[location.profile_index].name_text());
        }
        std::error_code error;
        std::filesystem::create_directories(root, error);
        if (error) return error == std::errc::permission_denied ? CALC_ERROR_PERMISSION_DENIED
                                                                : CALC_ERROR_IO;
        CalcResult result = host_export_.begin(app_data_root_, root);
        if (result == CALC_OK) result = host_import_.begin(app_data_root_, root);
        if (result != CALC_OK) {
            host_export_.end();
            host_import_.end();
        }
        return result;
    }

    CalcResult select_export_destination(std::string& destination) {
        destination.clear();
        ExchangeLocation location{};
        CalcResult result = select_exchange_location("EXPORT FILE", location);
        if (result != CALC_OK) return result;
        result = activate_exchange_location(location);
        if (result != CALC_OK) return result;
        if (headless_) return CALC_OK;
        export_picker_.begin();
        result = load_export_picker_page();
        if (result != CALC_OK) return result;
        result = render_export_picker();
        if (result != CALC_OK) return result;

        for (;;) {
            CalcInputEvent event{};
            event.struct_size = static_cast<std::uint32_t>(sizeof(event));
            result = poll_event(this, &event);
            if (result == CALC_ERROR_EXIT_REQUESTED) return result;
            if (result == CALC_ERROR_WOULD_BLOCK) {
                sleep_milliseconds(this, 10U);
                continue;
            }
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;

            bool redraw = false;
            calc::network_export::PickerResult action{};
            if (event.key == CALC_KEY_UP || event.key == CALC_KEY_LEFT) {
                export_picker_.move_previous();
                redraw = true;
            } else if (event.key == CALC_KEY_DOWN || event.key == CALC_KEY_RIGHT) {
                export_picker_.move_next();
                redraw = true;
            } else if (event.key == CALC_KEY_CONFIRM) {
                action = export_picker_.activate();
            } else if (event.key == CALC_KEY_BACK) {
                action = export_picker_.back();
            } else {
                continue;
            }
            if (action.result != CALC_OK && action.result != CALC_ERROR_WOULD_BLOCK) {
                return action.result;
            }
            if (action.action == calc::network_export::PickerAction::cancelled) {
                return CALC_ERROR_EXIT_REQUESTED;
            }
            if (action.action == calc::network_export::PickerAction::export_here) {
                destination.assign(export_picker_.path().value());
                return CALC_OK;
            }
            if (action.action == calc::network_export::PickerAction::reload) {
                result = load_export_picker_page();
                if (result != CALC_OK) return result;
                redraw = true;
            }
            if (redraw) {
                result = render_export_picker();
                if (result != CALC_OK) return result;
            }
        }
    }

    CalcResult load_import_picker_page() {
        std::array<calc::network_import::Entry,
                   calc::network_import::picker_page_capacity> entries{};
        std::size_t count{};
        bool more{};
        const CalcResult listed = host_import_.list(
            import_picker_.path().value(), import_picker_.page_offset(), entries, count, more);
        if (listed != CALC_OK) return listed;
        return import_picker_.set_page(import_picker_.page_offset(),
                                       std::span(entries.data(), count), more);
    }

    CalcResult render_import_picker() {
        constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
        constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
        constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
        constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
        constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
        constexpr CalcColor accent = CALC_COLOR_RGB(255, 112, 8);
        pixels_.fill(background);
        fill_clipped(0, 0, kDisplayWidth, 44U, panel);
        draw_text(this, 12, 12, "IMPORT FILE", 11U, text, 2U);

        std::string path = active_location_name_ + ":/";
        path.append(import_picker_.path().value());
        if (path.size() > 48U) path = "..." + path.substr(path.size() - 45U);
        draw_text(this, 12, 54, path.data(), path.size(), muted, 1U);

        if (import_picker_.row_count() == 0U)
            draw_text(this, 16, 90, "NO FILES OR FOLDERS", 19U, muted, 1U);
        for (std::size_t index = 0U; index < import_picker_.row_count(); ++index) {
            const auto row = import_picker_.row(index);
            const std::int32_t y = 74 + static_cast<std::int32_t>(index * 18U);
            if (index == import_picker_.selected_row())
                fill_clipped(8, y - 4, 304U, 17U, selection);
            std::string label(row.label);
            if (row.kind == calc::network_import::PickerRowKind::directory) label.push_back('/');
            if (label.size() > 45U) label.resize(45U);
            const CalcColor color = row.kind == calc::network_import::PickerRowKind::file
                ? accent : text;
            draw_text(this, 16, y, label.data(), label.size(), color, 1U);
        }
        fill_clipped(0, 300, kDisplayWidth, 20U, panel);
        draw_text(this, 8, 307, "UP/DOWN  ENTER  ESC", 19U, muted, 1U);
        return present(this);
    }

    CalcResult select_import_source(std::string& source) {
        source.clear();
        ExchangeLocation location{};
        CalcResult result = select_exchange_location("IMPORT FILE", location);
        if (result != CALC_OK) return result;
        result = activate_exchange_location(location);
        if (result != CALC_OK) return result;
        if (headless_) return host_import_.find_first_file(source);
        import_picker_.begin();
        result = load_import_picker_page();
        if (result != CALC_OK) return result;
        result = render_import_picker();
        if (result != CALC_OK) return result;

        for (;;) {
            CalcInputEvent event{};
            event.struct_size = static_cast<std::uint32_t>(sizeof(event));
            result = poll_event(this, &event);
            if (result == CALC_ERROR_EXIT_REQUESTED) return result;
            if (result == CALC_ERROR_WOULD_BLOCK) {
                sleep_milliseconds(this, 10U);
                continue;
            }
            if (result != CALC_OK) return result;
            if (event.type != CALC_INPUT_EVENT_KEY_DOWN) continue;

            bool redraw = false;
            calc::network_import::PickerResult action{};
            if (event.key == CALC_KEY_UP || event.key == CALC_KEY_LEFT) {
                import_picker_.move_previous();
                redraw = true;
            } else if (event.key == CALC_KEY_DOWN || event.key == CALC_KEY_RIGHT) {
                import_picker_.move_next();
                redraw = true;
            } else if (event.key == CALC_KEY_CONFIRM) {
                action = import_picker_.activate();
            } else if (event.key == CALC_KEY_BACK) {
                action = import_picker_.back();
            } else {
                continue;
            }
            if (action.result != CALC_OK && action.result != CALC_ERROR_WOULD_BLOCK &&
                action.result != CALC_ERROR_INVALID_STATE)
                return action.result;
            if (action.action == calc::network_import::PickerAction::cancelled)
                return CALC_ERROR_EXIT_REQUESTED;
            if (action.action == calc::network_import::PickerAction::selected) {
                source.assign(import_picker_.path().value());
                if (!source.empty()) source.push_back('/');
                source.append(action.selected_name);
                return CALC_OK;
            }
            if (action.action == calc::network_import::PickerAction::reload) {
                result = load_import_picker_page();
                if (result != CALC_OK) return result;
                redraw = true;
            }
            if (redraw) {
                result = render_import_picker();
                if (result != CALC_OK) return result;
            }
        }
    }

    bool configure_virtual_accessories() {
        constexpr CalcAccessoryEndpointId loopback_endpoint = 1U;
        constexpr CalcAccessoryEndpointId infrared_transmit_endpoint = 2U;
        constexpr CalcAccessoryEndpointId infrared_capture_endpoint = 3U;
        constexpr CalcAccessoryEndpointId i2c_endpoint = 4U;
        constexpr CalcAccessoryEndpointId spi_endpoint = 5U;
        calc::accessory::EndpointBackend i2c_backend{};
        i2c_backend.context = this;
        i2c_backend.i2c_limits = {sizeof(CalcAccessoryI2cLimits), 10'000U, 400'000U,
                                  256U, 256U, CALC_ACCESSORY_I2C_REPEATED_START, {0U, 0U}};
        i2c_backend.i2c_transfer = virtual_i2c_transfer;
        calc::accessory::EndpointBackend spi_backend{};
        spi_backend.context = this;
        spi_backend.spi_limits = {sizeof(CalcAccessorySpiLimits), 100'000U, 20'000'000U,
                                  4'096U, CALC_ACCESSORY_SPI_MODE_0,
                                  CALC_ACCESSORY_SPI_MSB_FIRST, 0U, 0U};
        spi_backend.spi_transfer = virtual_spi_transfer;
        if (accessory_broker_.add_endpoint(
                virtual_endpoint(loopback_endpoint,
                                 CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO,
                                 UINT64_C(1) << 0U, false, "SIM LOOPBACK"), true) != CALC_OK ||
            accessory_broker_.add_endpoint(
                virtual_endpoint(infrared_transmit_endpoint,
                                 CALC_ACCESSORY_OPERATION_WAVEFORM_TRANSMIT,
                                 UINT64_C(1) << 1U, true, "VIRTUAL IR TX"), false) != CALC_OK ||
            accessory_broker_.add_endpoint(
                virtual_endpoint(infrared_capture_endpoint,
                                 CALC_ACCESSORY_OPERATION_WAVEFORM_CAPTURE,
                                 UINT64_C(1) << 1U, true, "VIRTUAL IR RX"), false) != CALC_OK) {
            return false;
        }
        if (accessory_broker_.add_endpoint(
                virtual_endpoint(i2c_endpoint, CALC_ACCESSORY_OPERATION_I2C_TRANSACTION,
                                 UINT64_C(1) << 2U, false, "VIRTUAL I2C"), true,
                i2c_backend) != CALC_OK ||
            accessory_broker_.add_endpoint(
                virtual_endpoint(spi_endpoint, CALC_ACCESSORY_OPERATION_SPI_TRANSACTION,
                                 UINT64_C(1) << 3U, false, "VIRTUAL SPI"), true,
                spi_backend) != CALC_OK) return false;
        if(!virtual_gpio_.bind(accessory_broker_))return false;
        for (std::size_t index = 0U; index < virtual_i2c_registers_.size(); ++index)
            virtual_i2c_registers_[index] = static_cast<std::uint8_t>(index ^ 0xa5U);
        if (infrared_.configure(accessory_broker_, infrared_transmit_endpoint,
                                infrared_capture_endpoint,
                                calc::infrared_model::simulator_limits()) != CALC_OK) {
            return false;
        }
        constexpr std::array<std::uint32_t, 12U> default_capture{
            9'000U, 4'500U, 560U, 560U, 560U, 1'690U,
            560U, 560U, 560U, 1'690U, 560U, 560U};
        return infrared_.set_capture_fixture(38'000U, 960U, 0U,
                                             default_capture) == CALC_OK;
    }

    static CalcResult accessory_endpoint_count(void* context, std::uint32_t* count) {
        if (count == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        *count = self(context).accessory_broker_.endpoint_count();
        return CALC_OK;
    }

    static CalcResult describe_accessory_endpoint(
        void* context, const std::uint32_t index,
        CalcAccessoryEndpointDescriptor* descriptor) {
        if (descriptor == nullptr ||
            descriptor->struct_size < sizeof(CalcAccessoryEndpointDescriptor)) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        CalcAccessoryEndpointDescriptor value{};
        const CalcResult result = self(context).accessory_broker_.describe(index, value);
        if (result == CALC_OK) *descriptor = value;
        return result;
    }

    static CalcResult acquire_accessory(void* context,
                                        const CalcAccessoryEndpointId endpoint,
                                        const CalcAccessoryOperation operation,
                                        CalcAccessoryLease* lease) {
        if (lease == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).accessory_broker_.acquire(endpoint, operation, *lease);
    }

    static CalcResult release_accessory_lease(void* context,
                                              const CalcAccessoryLease lease) {
        return self(context).accessory_broker_.release_lease(lease);
    }

    static CalcResult request_accessory_job(void* context,
                                            const CalcAccessoryLease lease,
                                            const CalcAccessoryJobRequest* request,
                                            CalcAccessoryJobHandle* handle) {
        if (request == nullptr || handle == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).accessory_broker_.request(lease, *request, *handle);
    }

    static CalcResult accessory_job_status(void* context,
                                           const CalcAccessoryJobHandle handle,
                                           CalcAccessoryJobStatus* status) {
        if (status == nullptr || status->struct_size < sizeof(CalcAccessoryJobStatus)) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        return self(context).accessory_broker_.status(handle, *status);
    }

    static CalcResult read_accessory_result(void* context,
                                            const CalcAccessoryJobHandle handle,
                                            void* destination, const std::size_t capacity,
                                            std::size_t* result_size) {
        if (result_size == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).accessory_broker_.read_result(handle, destination,
                                                           capacity, *result_size);
    }

    static CalcResult cancel_accessory_job(void* context,
                                           const CalcAccessoryJobHandle handle) {
        return self(context).accessory_broker_.cancel(handle);
    }

    static CalcResult release_accessory_job(void* context,
                                            const CalcAccessoryJobHandle handle) {
        return self(context).accessory_broker_.release_job(handle);
    }

    static CalcResult accessory_i2c_limits(void* context, CalcAccessoryEndpointId endpoint,
                                            CalcAccessoryI2cLimits* limits) {
        if (limits == nullptr || limits->struct_size < sizeof(*limits))
            return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).accessory_broker_.query_i2c_limits(endpoint, *limits);
    }

    static CalcResult accessory_i2c_transfer(void* context, CalcAccessoryLease lease,
                                              const CalcAccessoryI2cTransfer* transfer) {
        if (transfer == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).accessory_broker_.i2c_transfer(lease, *transfer);
    }

    static CalcResult accessory_spi_limits(void* context, CalcAccessoryEndpointId endpoint,
                                            CalcAccessorySpiLimits* limits) {
        if (limits == nullptr || limits->struct_size < sizeof(*limits))
            return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).accessory_broker_.query_spi_limits(endpoint, *limits);
    }

    static CalcResult accessory_spi_transfer(void* context, CalcAccessoryLease lease,
                                              const CalcAccessorySpiTransfer* transfer) {
        if (transfer == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).accessory_broker_.spi_transfer(lease, *transfer);
    }

    static CalcResult virtual_i2c_transfer(void* context,
                                            const CalcAccessoryI2cTransfer* transfer) {
        auto& simulator = *static_cast<Simulator*>(context);
        if (transfer->address != 0x50U) return CALC_ERROR_IO;
        const auto* write = static_cast<const std::uint8_t*>(transfer->write_data);
        if (transfer->write_size != 0U) {
            simulator.virtual_i2c_cursor_ = write[0];
            for (std::size_t i = 1U; i < transfer->write_size; ++i)
                simulator.virtual_i2c_registers_[simulator.virtual_i2c_cursor_++] = write[i];
        }
        auto* read = static_cast<std::uint8_t*>(transfer->read_data);
        for (std::size_t i = 0U; i < transfer->read_size; ++i)
            read[i] = simulator.virtual_i2c_registers_[simulator.virtual_i2c_cursor_++];
        return CALC_OK;
    }

    static CalcResult virtual_spi_transfer(void*, const CalcAccessorySpiTransfer* transfer) {
        const auto* transmit = static_cast<const std::uint8_t*>(transfer->transmit_data);
        auto* receive = static_cast<std::uint8_t*>(transfer->receive_data);
        if (receive != nullptr) {
            for (std::size_t i = 0U; i < transfer->size; ++i)
                receive[i] = static_cast<std::uint8_t>((transmit == nullptr ? 0xffU : transmit[i]) ^ 0xa5U);
        }
        return CALC_OK;
    }

    static CalcResult infrared_limits(void* context, CalcInfraredLimits* limits) {
        if (limits == nullptr || limits->struct_size < sizeof(CalcInfraredLimits)) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        *limits = self(context).infrared_.limits();
        return CALC_OK;
    }

    static CalcResult request_infrared_transmit(
        void* context, const CalcInfraredTransmitRequest* request,
        CalcInfraredHandle* handle) {
        if (request == nullptr || handle == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).infrared_.request_transmit(*request, *handle);
    }

    static CalcResult request_infrared_capture(
        void* context, const CalcInfraredCaptureRequest* request,
        CalcInfraredHandle* handle) {
        if (request == nullptr || handle == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).infrared_.request_capture(*request, *handle);
    }

    static CalcResult infrared_status(void* context, const CalcInfraredHandle handle,
                                      CalcInfraredStatus* status) {
        if (status == nullptr || status->struct_size < sizeof(CalcInfraredStatus)) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        Simulator& simulator = self(context);
        const CalcResult result = simulator.infrared_.status(handle, *status);
        if (result == CALC_OK &&
            (status->state == CALC_INFRARED_JOB_COMPLETED ||
             status->state == CALC_INFRARED_JOB_FAILED ||
             status->state == CALC_INFRARED_JOB_CANCELLED ||
             status->state == CALC_INFRARED_JOB_TIMED_OUT)) {
            simulator.write_infrared_trace();
        }
        return result;
    }

    static CalcResult read_infrared_capture(void* context,
                                            const CalcInfraredHandle handle,
                                            std::uint32_t* durations,
                                            const std::size_t capacity,
                                            std::size_t* duration_count) {
        if (duration_count == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).infrared_.read_capture(handle, durations, capacity,
                                                    *duration_count);
    }

    static CalcResult cancel_infrared(void* context,
                                      const CalcInfraredHandle handle) {
        Simulator& simulator = self(context);
        const CalcResult result = simulator.infrared_.cancel(handle);
        if (result == CALC_OK) simulator.write_infrared_trace();
        return result;
    }

    static CalcResult release_infrared(void* context,
                                       const CalcInfraredHandle handle) {
        return self(context).infrared_.release(handle);
    }

    static CalcResult open_tcp_stream(void* context,
                                      const CalcTcpStreamOpenRequest* request,
                                      CalcTcpStreamHandle* handle) {
        if (request == nullptr || handle == nullptr)
            return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).host_tcp_stream_.open(*request, *handle);
    }

    static CalcResult tcp_stream_status(void* context,
                                        const CalcTcpStreamHandle handle,
                                        CalcTcpStreamStatus* status) {
        if (status == nullptr || status->struct_size < sizeof(CalcTcpStreamStatus))
            return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).host_tcp_stream_.status(handle, *status);
    }

    static CalcResult write_tcp_stream(void* context,
                                       const CalcTcpStreamHandle handle,
                                       const void* data, const std::size_t size,
                                       std::size_t* written) {
        if (written == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).host_tcp_stream_.write(handle, data, size, *written);
    }

    static CalcResult read_tcp_stream(void* context,
                                      const CalcTcpStreamHandle handle,
                                      void* destination, const std::size_t capacity,
                                      std::size_t* received) {
        if (received == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).host_tcp_stream_.read(handle, destination, capacity,
                                                   *received);
    }

    static CalcResult close_tcp_stream(void* context,
                                       const CalcTcpStreamHandle handle) {
        return self(context).host_tcp_stream_.close(handle);
    }
    static CalcResult open_named_tcp_stream(void* context,const char* name,std::uint16_t port,
                                            std::uint32_t timeout,CalcTcpStreamHandle* handle) {
        if(!handle)return CALC_ERROR_INVALID_ARGUMENT;
        return self(context).host_tcp_stream_.open_hostname(name,port,timeout,*handle);
    }

    static CalcResult fill_secure_random(void*, void* destination,
                                         const std::size_t size) {
        if (destination == nullptr || size == 0U ||
            size > CALC_SECURE_RANDOM_MAXIMUM_BYTES)
            return CALC_ERROR_INVALID_ARGUMENT;
        const NTSTATUS result = BCryptGenRandom(
            nullptr, static_cast<PUCHAR>(destination), static_cast<ULONG>(size),
            BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        return result == 0 ? static_cast<CalcResult>(CALC_OK)
                           : static_cast<CalcResult>(CALC_ERROR_IO);
    }

    void write_infrared_trace() const {
        const auto& trace = infrared_.last_trace();
        if (ir_trace_path_.empty() || trace.kind == 0U || trace.terminal_state == 0U) return;
        std::ofstream output(ir_trace_path_, std::ios::binary | std::ios::trunc);
        if (!output) return;
        output << "PICOOS_IR_TRACE_V1\n"
               << "kind=" << trace.kind << "\n"
               << "state=" << trace.terminal_state << "\n"
               << "result=" << trace.result << "\n"
               << "carrier_hz=" << trace.carrier_hz << "\n"
               << "duty_per_mille=" << trace.duty_per_mille << "\n"
               << "repeat_count=" << trace.repeat_count << "\n"
               << "inter_frame_gap_us=" << trace.inter_frame_gap_microseconds << "\n"
               << "emitter=" << (trace.emitter_off ? "off" : "on") << "\n"
               << "initial=";
        for (std::size_t index = 0U; index < trace.initial_count; ++index) {
            if (index != 0U) output << ',';
            output << trace.initial[index];
        }
        output << "\nrepeat=";
        for (std::size_t index = 0U; index < trace.repeat_duration_count; ++index) {
            if (index != 0U) output << ',';
            output << trace.repeat[index];
        }
        output << '\n';
    }

    static CalcResult request_export(void* context, const char* local_path,
                                     const std::size_t local_path_length,
                                     const char* proposed_filename,
                                     const std::size_t proposed_filename_length,
                                     CalcNetworkExportHandle* handle) {
        if (local_path == nullptr || local_path_length == 0U ||
            proposed_filename == nullptr || proposed_filename_length == 0U ||
            handle == nullptr) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        *handle = CALC_INVALID_NETWORK_EXPORT_HANDLE;
        const std::string_view local(local_path, local_path_length);
        const std::string_view filename(proposed_filename, proposed_filename_length);
        if (local.find('\0') != std::string_view::npos ||
            filename.find('\0') != std::string_view::npos) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        Simulator& simulator = self(context);
        if (simulator.export_handle_ != CALC_INVALID_NETWORK_EXPORT_HANDLE) {
            return CALC_ERROR_INVALID_STATE;
        }
        std::string destination;
        CalcResult result = simulator.select_export_destination(destination);
        if (result != CALC_OK) return result;
        result = simulator.host_export_.start(local, destination, filename);
        if (result != CALC_OK) return result;
        ++simulator.next_export_handle_;
        if (simulator.next_export_handle_ == CALC_INVALID_NETWORK_EXPORT_HANDLE) {
            ++simulator.next_export_handle_;
        }
        simulator.export_handle_ = simulator.next_export_handle_;
        *handle = simulator.export_handle_;
        return CALC_OK;
    }

    static CalcResult export_status(void* context, const CalcNetworkExportHandle handle,
                                    CalcNetworkExportStatus* status) {
        if (status == nullptr || status->struct_size < sizeof(CalcNetworkExportStatus)) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        Simulator& simulator = self(context);
        if (handle == CALC_INVALID_NETWORK_EXPORT_HANDLE ||
            handle != simulator.export_handle_) {
            return CALC_ERROR_NOT_FOUND;
        }
        if (simulator.host_export_.status().state == calc::network_export::State::connecting ||
            simulator.host_export_.status().state == calc::network_export::State::transferring ||
            simulator.host_export_.status().state == calc::network_export::State::publishing) {
            static_cast<void>(simulator.host_export_.poll());
        }
        const auto current = simulator.host_export_.status();
        std::uint32_t state{};
        switch (current.state) {
            case calc::network_export::State::connecting:
                state = CALC_NETWORK_EXPORT_CONNECTING;
                break;
            case calc::network_export::State::transferring:
                state = CALC_NETWORK_EXPORT_TRANSFERRING;
                break;
            case calc::network_export::State::publishing:
                state = CALC_NETWORK_EXPORT_PUBLISHING;
                break;
            case calc::network_export::State::completed:
                state = CALC_NETWORK_EXPORT_COMPLETED;
                break;
            case calc::network_export::State::failed:
                state = CALC_NETWORK_EXPORT_FAILED;
                break;
            case calc::network_export::State::cancelled:
                state = CALC_NETWORK_EXPORT_CANCELLED;
                break;
            case calc::network_export::State::idle:
                return CALC_ERROR_INVALID_STATE;
        }
        *status = {static_cast<std::uint32_t>(sizeof(CalcNetworkExportStatus)), state,
                   current.result, 0U, current.bytes_transferred, current.bytes_total};
        return CALC_OK;
    }

    static CalcResult cancel_export(void* context, const CalcNetworkExportHandle handle) {
        Simulator& simulator = self(context);
        if (handle == CALC_INVALID_NETWORK_EXPORT_HANDLE ||
            handle != simulator.export_handle_) {
            return CALC_ERROR_NOT_FOUND;
        }
        return simulator.host_export_.cancel();
    }

    static CalcResult release_export(void* context, const CalcNetworkExportHandle handle) {
        Simulator& simulator = self(context);
        if (handle == CALC_INVALID_NETWORK_EXPORT_HANDLE ||
            handle != simulator.export_handle_) {
            return CALC_ERROR_NOT_FOUND;
        }
        const CalcResult result = simulator.host_export_.release();
        if (result == CALC_OK) simulator.export_handle_ = CALC_INVALID_NETWORK_EXPORT_HANDLE;
        return result;
    }

    void reset_export_job() {
        const auto state = host_export_.status().state;
        if (state == calc::network_export::State::connecting ||
            state == calc::network_export::State::transferring ||
            state == calc::network_export::State::publishing) {
            static_cast<void>(host_export_.cancel());
        }
        if (host_export_.status().state == calc::network_export::State::completed ||
            host_export_.status().state == calc::network_export::State::failed ||
            host_export_.status().state == calc::network_export::State::cancelled) {
            static_cast<void>(host_export_.release());
        }
        export_handle_ = CALC_INVALID_NETWORK_EXPORT_HANDLE;
    }

    static CalcResult request_import(void* context, const char* local_directory,
                                     const std::size_t local_directory_length,
                                     CalcNetworkImportHandle* handle) {
        if ((local_directory == nullptr && local_directory_length != 0U) || handle == nullptr)
            return CALC_ERROR_INVALID_ARGUMENT;
        *handle = CALC_INVALID_NETWORK_IMPORT_HANDLE;
        const std::string_view destination(
            local_directory == nullptr ? "" : local_directory, local_directory_length);
        if (destination.find('\0') != std::string_view::npos)
            return CALC_ERROR_INVALID_ARGUMENT;
        Simulator& simulator = self(context);
        if (simulator.import_handle_ != CALC_INVALID_NETWORK_IMPORT_HANDLE)
            return CALC_ERROR_INVALID_STATE;
        std::string source;
        CalcResult result = simulator.select_import_source(source);
        if (result != CALC_OK) return result;
        result = simulator.host_import_.start(source, destination);
        if (result != CALC_OK) return result;
        ++simulator.next_import_handle_;
        if (simulator.next_import_handle_ == CALC_INVALID_NETWORK_IMPORT_HANDLE)
            ++simulator.next_import_handle_;
        simulator.import_handle_ = simulator.next_import_handle_;
        *handle = simulator.import_handle_;
        return CALC_OK;
    }

    static CalcResult import_status(void* context, const CalcNetworkImportHandle handle,
                                    CalcNetworkImportStatus* status) {
        if (status == nullptr || status->struct_size < sizeof(CalcNetworkImportStatus))
            return CALC_ERROR_INVALID_ARGUMENT;
        Simulator& simulator = self(context);
        if (handle == CALC_INVALID_NETWORK_IMPORT_HANDLE || handle != simulator.import_handle_)
            return CALC_ERROR_NOT_FOUND;
        const auto before = simulator.host_import_.status().state;
        if (before == calc::network_import::State::connecting ||
            before == calc::network_import::State::transferring ||
            before == calc::network_import::State::publishing)
            static_cast<void>(simulator.host_import_.poll());
        const auto current = simulator.host_import_.status();
        std::uint32_t state{};
        switch (current.state) {
            case calc::network_import::State::connecting:
                state = CALC_NETWORK_IMPORT_CONNECTING;
                break;
            case calc::network_import::State::transferring:
                state = CALC_NETWORK_IMPORT_TRANSFERRING;
                break;
            case calc::network_import::State::publishing:
                state = CALC_NETWORK_IMPORT_PUBLISHING;
                break;
            case calc::network_import::State::completed:
                state = CALC_NETWORK_IMPORT_COMPLETED;
                break;
            case calc::network_import::State::failed:
                state = CALC_NETWORK_IMPORT_FAILED;
                break;
            case calc::network_import::State::cancelled:
                state = CALC_NETWORK_IMPORT_CANCELLED;
                break;
            case calc::network_import::State::idle:
                return CALC_ERROR_INVALID_STATE;
        }
        *status = {};
        status->struct_size = static_cast<std::uint32_t>(sizeof(*status));
        status->state = state;
        status->result = current.result;
        status->bytes_transferred = current.bytes_transferred;
        status->bytes_total = current.bytes_total;
        const std::string_view local = simulator.host_import_.local_path();
        if (local.size() >= CALC_NETWORK_IMPORT_LOCAL_PATH_CAPACITY)
            return CALC_ERROR_NO_SPACE;
        if (!local.empty()) std::memcpy(status->local_path, local.data(), local.size());
        status->local_path[local.size()] = '\0';
        status->local_path_length = static_cast<std::uint32_t>(local.size());
        return CALC_OK;
    }

    static CalcResult cancel_import(void* context, const CalcNetworkImportHandle handle) {
        Simulator& simulator = self(context);
        if (handle == CALC_INVALID_NETWORK_IMPORT_HANDLE || handle != simulator.import_handle_)
            return CALC_ERROR_NOT_FOUND;
        return simulator.host_import_.cancel();
    }

    static CalcResult release_import(void* context, const CalcNetworkImportHandle handle) {
        Simulator& simulator = self(context);
        if (handle == CALC_INVALID_NETWORK_IMPORT_HANDLE || handle != simulator.import_handle_)
            return CALC_ERROR_NOT_FOUND;
        const CalcResult result = simulator.host_import_.release();
        if (result == CALC_OK)
            simulator.import_handle_ = CALC_INVALID_NETWORK_IMPORT_HANDLE;
        return result;
    }

    void reset_import_job() {
        const auto state = host_import_.status().state;
        if (state == calc::network_import::State::connecting ||
            state == calc::network_import::State::transferring ||
            state == calc::network_import::State::publishing)
            static_cast<void>(host_import_.cancel());
        if (host_import_.status().state == calc::network_import::State::completed ||
            host_import_.status().state == calc::network_import::State::failed ||
            host_import_.status().state == calc::network_import::State::cancelled)
            static_cast<void>(host_import_.release());
        import_handle_ = CALC_INVALID_NETWORK_IMPORT_HANDLE;
    }

    static void log(void*, const CalcLogLevel level, const char* message, const std::size_t length) {
        const char* label = "debug";
        if (level == CALC_LOG_INFO) {
            label = "info";
        } else if (level == CALC_LOG_WARNING) {
            label = "warning";
        } else if (level == CALC_LOG_ERROR) {
            label = "error";
        }
        std::cerr << "[app " << label << "] ";
        if (message != nullptr) {
            std::cerr.write(message, static_cast<std::streamsize>(length));
        }
        std::cerr << '\n';
    }

    static std::uint64_t monotonic_microseconds(void* context) {
        const auto elapsed = Clock::now() - self(context).started_;
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
    }

    std::string local_time_text() const {
        CalcWallClock clock{sizeof(CalcWallClock),0U,0,0U,0};
        if (wall_clock_.read(&clock) != CALC_OK) return "--:--";
        return calc::time::local_hhmm(clock).data();
    }

    static CalcResult wall_clock(void* context, CalcWallClock* clock) {
        return self(context).wall_clock_.read(clock);
    }

    static void sleep_milliseconds(void* context, const std::uint32_t milliseconds) {
        Simulator& simulator = self(context);
        simulator.pump_messages();
        std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
        simulator.pump_messages();
    }

    static CalcResult play_tone(void* context, const std::uint32_t frequency_hz,
                                const std::uint32_t duration_milliseconds,
                                const std::uint32_t volume) {
        Simulator& simulator = self(context);
        return simulator.audio_state_.play(monotonic_microseconds(context), frequency_hz,
                                           duration_milliseconds, volume)
                   ? CALC_OK : CALC_ERROR_INVALID_ARGUMENT;
    }

    static CalcResult stop_audio(void* context) {
        self(context).audio_state_.stop();
        return CALC_OK;
    }

    static CalcResult is_audio_playing(void* context, std::uint32_t* playing) {
        if (playing == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        *playing = self(context).audio_state_.playing(monotonic_microseconds(context)) ? 1U : 0U;
        return CALC_OK;
    }

    static CalcResult clear(void* context, const CalcColor color) {
        self(context).pixels_.fill(color);
        return CALC_OK;
    }

    void fill_clipped(const std::int32_t x, const std::int32_t y, const std::uint32_t width,
                      const std::uint32_t height, const CalcColor color) {
        const std::int64_t left = std::max<std::int64_t>(0, x);
        const std::int64_t top = std::max<std::int64_t>(0, y);
        const std::int64_t right = std::min<std::int64_t>(
            kDisplayWidth, static_cast<std::int64_t>(x) + width);
        const std::int64_t bottom = std::min<std::int64_t>(
            kDisplayHeight, static_cast<std::int64_t>(y) + height);
        if (left >= right || top >= bottom) {
            return;
        }
        for (std::int64_t row = top; row < bottom; ++row) {
            const auto offset = static_cast<std::size_t>(row) * kDisplayWidth;
            std::fill(
                pixels_.begin() + static_cast<std::ptrdiff_t>(offset + static_cast<std::size_t>(left)),
                pixels_.begin() + static_cast<std::ptrdiff_t>(offset + static_cast<std::size_t>(right)),
                color);
        }
    }

    static CalcResult fill_rectangle(void* context, const std::int32_t x, const std::int32_t y,
                                     const std::uint32_t width, const std::uint32_t height,
                                     const CalcColor color) {
        self(context).fill_clipped(x, y, width, height, color);
        return CALC_OK;
    }

    static CalcResult draw_text(void* context, const std::int32_t x, const std::int32_t y,
                                const char* text, const std::size_t length, const CalcColor color,
                                const std::uint32_t scale) {
        if (text == nullptr || scale == 0u) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        Simulator& simulator = self(context);
        std::int32_t cursor_x = x;
        std::int32_t cursor_y = y;
        const std::int32_t advance = static_cast<std::int32_t>(
            calc::font5x7::character_advance * scale);
        for (std::size_t index = 0; index < length;) {
            const auto decoded = calc::font5x7::decode_utf8(text + index, length - index);
            index += decoded.bytes;
            if (decoded.codepoint == '\n') {
                cursor_x = x;
                cursor_y += static_cast<std::int32_t>(calc::font5x7::line_advance * scale);
                continue;
            }
            const auto rows = calc::font5x7::glyph(decoded.codepoint);
            for (std::uint32_t row = 0; row < rows.size(); ++row) {
                for (std::uint32_t column = 0;
                     column < calc::font5x7::glyph_width; ++column) {
                    if ((rows[row] & (1u << (calc::font5x7::glyph_width - 1U - column))) != 0u) {
                        simulator.fill_clipped(
                            cursor_x + static_cast<std::int32_t>(column * scale),
                            cursor_y + static_cast<std::int32_t>(row * scale),
                            scale, scale, color);
                    }
                }
            }
            cursor_x += advance;
        }
        return CALC_OK;
    }

    static CalcResult present(void* context) {
        Simulator& simulator = self(context);
        simulator.pump_messages();
        if (simulator.foreground_exit_.requested()) {
            return CALC_ERROR_EXIT_REQUESTED;
        }
        if (simulator.exit_requested_) {
            return CALC_ERROR_EXIT_REQUESTED;
        }
        if (!simulator.headless_ && simulator.window_ != nullptr) {
            InvalidateRect(simulator.window_, nullptr, FALSE);
            UpdateWindow(simulator.window_);
        }
        return CALC_OK;
    }

    static CalcResult draw_indexed4(void* context, const std::int32_t x, const std::int32_t y,
                                    const std::uint32_t width, const std::uint32_t height,
                                    const CalcColor* palette, const std::size_t palette_count,
                                    const std::uint8_t* packed_pixels,
                                    const std::size_t packed_length,
                                    const std::int32_t transparent_index) {
        const std::uint64_t count = static_cast<std::uint64_t>(width) * height;
        const std::uint64_t required = (count + 1U) / 2U;
        if (width == 0U || height == 0U || width > 1'024U || height > 1'024U ||
            palette == nullptr || palette_count == 0U || palette_count > 16U ||
            packed_pixels == nullptr || required > packed_length ||
            transparent_index < -1 || transparent_index >= static_cast<std::int32_t>(palette_count))
            return CALC_ERROR_INVALID_ARGUMENT;
        for (std::uint64_t offset = 0U; offset < count; ++offset) {
            const std::uint8_t byte = packed_pixels[offset / 2U];
            const std::uint8_t index = (offset & 1U) == 0U ? byte >> 4U : byte & 0x0fU;
            if (index >= palette_count) return CALC_ERROR_INVALID_ARGUMENT;
        }
        Simulator& simulator = self(context);
        for (std::uint32_t row = 0U; row < height; ++row) {
            for (std::uint32_t column = 0U; column < width; ++column) {
                const std::uint64_t offset = static_cast<std::uint64_t>(row) * width + column;
                const std::uint8_t byte = packed_pixels[offset / 2U];
                const std::uint8_t index = (offset & 1U) == 0U ? byte >> 4U : byte & 0x0fU;
                const std::int64_t target_x = static_cast<std::int64_t>(x) + column;
                const std::int64_t target_y = static_cast<std::int64_t>(y) + row;
                if (index != transparent_index && target_x >= 0 && target_x < kDisplayWidth &&
                    target_y >= 0 && target_y < kDisplayHeight)
                    simulator.fill_clipped(static_cast<std::int32_t>(target_x),
                                           static_cast<std::int32_t>(target_y), 1U, 1U,
                                           palette[index]);
            }
        }
        return CALC_OK;
    }

    static CalcResult poll_event(void* context, CalcInputEvent* event) {
        if (event == nullptr || event->struct_size < sizeof(CalcInputEvent)) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        Simulator& simulator = self(context);
        simulator.pump_messages();
        if (simulator.foreground_exit_.requested()) {
            return CALC_ERROR_EXIT_REQUESTED;
        }
        if (simulator.next_input_event(*event)) {
            return CALC_OK;
        }
        return simulator.exit_requested_ ? CALC_ERROR_EXIT_REQUESTED : CALC_ERROR_WOULD_BLOCK;
    }

    void pump_messages() {
        ble_fixture_.poll(monotonic_microseconds(this)/1000U);
        if (print_service_.available()) {
            const CalcResult print_result = print_service_.pump();
            static_cast<void>(print_result);
        }
        if (headless_) {
            return;
        }
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
            if (message.message == WM_QUIT) {
                exit_requested_ = true;
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    void enqueue_key(const UINT virtual_key, const bool pressed, const bool repeated) {
        if (pressed && repeated) return;
        std::uint8_t raw{};
        if (virtual_key >= 'A' && virtual_key <= 'Z') {
            raw = static_cast<std::uint8_t>('a' + (virtual_key - 'A'));
        } else if (virtual_key >= '0' && virtual_key <= '9') {
            raw = static_cast<std::uint8_t>(virtual_key);
        }
        switch (virtual_key) {
            case VK_UP: raw = calc::input::raw_up; break;
            case VK_DOWN: raw = calc::input::raw_down; break;
            case VK_LEFT: raw = calc::input::raw_left; break;
            case VK_RIGHT: raw = calc::input::raw_right; break;
            case VK_RETURN: raw = calc::input::raw_enter; break;
            case VK_SPACE: raw = ' '; break;
            case VK_ESCAPE: raw = calc::input::raw_escape; break;
            case VK_BACK: raw = calc::input::raw_backspace; break;
            case VK_TAB: raw = calc::input::raw_tab; break;
            case VK_HOME: raw = calc::input::raw_home; break;
            case VK_END: raw = calc::input::raw_end; break;
            case VK_DELETE: raw = calc::input::raw_delete; break;
            case VK_PAUSE: raw = calc::input::raw_break; break;
            case VK_F1: raw = calc::input::raw_f1; break;
            case VK_F2: raw = calc::input::raw_f2; break;
            case VK_F3: raw = calc::input::raw_f3; break;
            case VK_F4: raw = calc::input::raw_f4; break;
            case VK_F5: raw = calc::input::raw_f5; break;
            case VK_F6: raw = calc::input::raw_f6; break;
            case VK_F7: raw = calc::input::raw_f7; break;
            case VK_F8: raw = calc::input::raw_f8; break;
            case VK_F9: raw = calc::input::raw_f9; break;
            case VK_F10: raw = calc::input::raw_f10; break;
            case VK_SHIFT: raw = calc::input::raw_shift_left; break;
            case VK_CONTROL: raw = calc::input::raw_control; break;
            case VK_MENU: raw = calc::input::raw_alt; break;
            case VK_OEM_MINUS: raw = '-'; break;
            case VK_OEM_PLUS: raw = '='; break;
            case VK_OEM_4: raw = '['; break;
            case VK_OEM_6: raw = ']'; break;
            case VK_OEM_5: raw = '\\'; break;
            case VK_OEM_1: raw = ';'; break;
            case VK_OEM_7: raw = '\''; break;
            case VK_OEM_COMMA: raw = ','; break;
            case VK_OEM_PERIOD: raw = '.'; break;
            case VK_OEM_2: raw = '/'; break;
            case VK_OEM_3: raw = '`'; break;
            default: break;
        }
        if (raw == 0U) return;
        const std::uint32_t key = calc::input::mapped_key(raw);
        const std::uint32_t event_type = pressed ? CALC_INPUT_EVENT_KEY_DOWN :
                                                   CALC_INPUT_EVENT_KEY_UP;
        if (application_active_ && key == CALC_KEY_FUNCTION_10) {
            static_cast<void>(foreground_exit_.consume(event_type, key));
            return;
        }
        input_policy_.feed({raw, pressed ? calc::input::PhysicalState::pressed :
                                          calc::input::PhysicalState::released},
                           monotonic_microseconds(this));
    }

    bool next_input_event(CalcInputEvent& event) {
        if (pending_input_event_valid_) {
            event = pending_input_event_;
            pending_input_event_ = {};
            pending_input_event_valid_ = false;
            return true;
        }
        calc::input::Event raw{};
        if (!input_policy_.poll(monotonic_microseconds(this), raw)) return false;
        const bool released = raw.state == calc::input::PhysicalState::released;
        const bool printable = calc::input::is_printable(raw.code);
        event = {static_cast<std::uint32_t>(sizeof(CalcInputEvent)),
                 static_cast<std::uint32_t>(released ? CALC_INPUT_EVENT_KEY_UP :
                                                       CALC_INPUT_EVENT_KEY_DOWN),
                 calc::input::mapped_key(raw.code), raw.modifiers,
                 printable ? raw.code : 0U, raw.timestamp_microseconds};
        if (printable && !released) {
            pending_input_event_ = {
                static_cast<std::uint32_t>(sizeof(CalcInputEvent)), CALC_INPUT_EVENT_TEXT,
                CALC_KEY_NONE, raw.modifiers, raw.code, raw.timestamp_microseconds};
            pending_input_event_valid_ = true;
        }
        return true;
    }

    void paint(const HDC device_context) const {
        RECT client{};
        GetClientRect(window_, &client);
        BITMAPINFO bitmap{};
        bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmap.bmiHeader.biWidth = static_cast<LONG>(kDisplayWidth);
        bitmap.bmiHeader.biHeight = -static_cast<LONG>(kDisplayHeight);
        bitmap.bmiHeader.biPlanes = 1;
        bitmap.bmiHeader.biBitCount = 32;
        bitmap.bmiHeader.biCompression = BI_RGB;
        SetStretchBltMode(device_context, COLORONCOLOR);
        StretchDIBits(
            device_context, 0, 0, client.right - client.left, client.bottom - client.top,
            0, 0, static_cast<int>(kDisplayWidth), static_cast<int>(kDisplayHeight),
            pixels_.data(), &bitmap, DIB_RGB_COLORS, SRCCOPY);
    }

    static LRESULT CALLBACK window_proc(const HWND window, const UINT message,
                                        const WPARAM wparam, const LPARAM lparam) {
        Simulator* simulator = reinterpret_cast<Simulator*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
            simulator = static_cast<Simulator*>(create->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(simulator));
        }
        if (simulator == nullptr) {
            return DefWindowProcW(window, message, wparam, lparam);
        }
        switch (message) {
            case WM_PAINT: {
                PAINTSTRUCT paint{};
                const HDC device_context = BeginPaint(window, &paint);
                simulator->paint(device_context);
                EndPaint(window, &paint);
                return 0;
            }
            case WM_ERASEBKGND: return 1;
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
                simulator->enqueue_key(static_cast<UINT>(wparam), true,
                    (static_cast<std::uint64_t>(lparam) & (1ull << 30u)) != 0u);
                return 0;
            case WM_KEYUP:
            case WM_SYSKEYUP:
                simulator->enqueue_key(static_cast<UINT>(wparam), false, false);
                return 0;
            case WM_CHAR:
                return 0;
            case WM_CLOSE:
                simulator->exit_requested_ = true;
                return 0;
            case WM_DESTROY:
                simulator->window_ = nullptr;
                PostQuitMessage(0);
                return 0;
            default: return DefWindowProcW(window, message, wparam, lparam);
        }
    }

    bool headless_{};
    bool exit_requested_{};
    bool application_active_{};
    calc::lifecycle::ForegroundExit foreground_exit_{};
    HWND window_{};
    Clock::time_point started_;
    picoos::sim::HostWallClock wall_clock_;
    std::array<CalcColor, kDisplayWidth * kDisplayHeight> pixels_{};
    calc::input::Policy input_policy_{};
    CalcInputEvent pending_input_event_{};
    bool pending_input_event_valid_{};
    picoos::sim::HostFiles files_;
    std::filesystem::path store_packages_;
    calc::document::Service document_{files_.api()};
    picoos::sim::HostPrinterStore printer_store_;
    calc::print::Manager printer_manager_;
    picoos::sim::HostShareStore share_store_;
    calc::shares::Manager share_manager_;
    picoos::sim::HostPrinterDiscovery printer_discovery_;
    picoos::sim::HostPrintBackend print_backend_;
    calc::print::Service print_service_;
    calc::resources::Service resources_;
    std::ifstream active_package_file_;
    picoos::sim::HostExport host_export_;
    calc::network_export::FolderPicker export_picker_;
    picoos::sim::HostImport host_import_;
    calc::network_import::FilePicker import_picker_;
    std::filesystem::path app_data_root_;
    std::filesystem::path public_shared_root_;
    std::filesystem::path simulated_smb_root_;
    std::string active_location_name_;
    calc::accessory::Broker accessory_broker_;
    calc::accessory::VirtualGpio virtual_gpio_;
    std::array<std::uint8_t, 256U> virtual_i2c_registers_{};
    std::uint8_t virtual_i2c_cursor_{};
    calc::infrared_model::Service infrared_;
    picoos::sim::HostTcpStream host_tcp_stream_;
    std::filesystem::path ir_trace_path_;
    std::vector<std::uint8_t> external_memory_storage_;
    calc::memory::ExternalArena external_memory_;
    calc::sim::HostBufferedMemory buffered_memory_;
    calc::sim::HostBleData ble_data_;
    calc::sim::HostBleFixture ble_fixture_{ble_data_};
    calc::sim::HostKeyboardOutput keyboard_output_;
    CalcCoreApi core_{};
    CalcDisplayApi display_{};
    CalcInputApi input_{};
    CalcTimeApi time_{};
    CalcAudioApi audio_{};
    CalcNetworkExportApi network_export_api_{};
    CalcNetworkImportApi network_import_api_{};
    CalcAccessoryIoApi accessory_api_{};
    CalcInfraredApi infrared_api_{};
    CalcTcpStreamApi tcp_stream_api_{};
    CalcSecureRandomApi secure_random_api_{};
    bool virtual_accessories_available_{};
    calc::audio::State audio_state_{};
    CalcNetworkExportHandle next_export_handle_{};
    CalcNetworkExportHandle export_handle_{};
    CalcNetworkImportHandle next_import_handle_{};
    CalcNetworkImportHandle import_handle_{};
    CalcApi api_{};
};

bool reset_data_directory(const std::filesystem::path& data_directory) {
    std::error_code reset_error;
    const auto current = std::filesystem::current_path(reset_error).lexically_normal();
    if (reset_error || data_directory == data_directory.root_path() ||
        data_directory == current || data_directory.parent_path().empty()) {
        std::cerr << "Refusing unsafe simulator data reset.\n";
        return false;
    }
    std::filesystem::remove_all(data_directory, reset_error);
    if (reset_error) {
        std::cerr << "Could not reset the simulated application data directory.\n";
        return false;
    }
    return true;
}

bool parse_options(const int argc, wchar_t** argv, Options& options) {
    for (int index = 1; index < argc; ++index) {
        const std::wstring_view argument(argv[index]);
        if (argument == L"--headless") {
            options.headless = true;
        } else if (argument == L"--no-buffered-memory") {
            options.buffered_memory = false;
        } else if (argument == L"--module" && index + 1 < argc) {
            options.module = argv[++index];
        } else if (argument == L"--apps" && index + 1 < argc) {
            options.apps = argv[++index];
        } else if (argument == L"--modules" && index + 1 < argc) {
            options.modules = argv[++index];
        } else if (argument == L"--launch-app" && index + 1 < argc) {
            options.launch_app = argv[++index];
        } else if (argument == L"--screenshot" && index + 1 < argc) {
            options.screenshot = argv[++index];
        } else if (argument == L"--data-root" && index + 1 < argc) {
            options.data_root = argv[++index];
        } else if (argument == L"--export-root" && index + 1 < argc) {
            options.export_root = argv[++index];
        } else if (argument == L"--ir-fixture" && index + 1 < argc) {
            options.ir_fixture = argv[++index];
        } else if (argument == L"--ir-trace" && index + 1 < argc) {
            options.ir_trace = argv[++index];
        } else if (argument == L"--ble-fixture" && index + 1 < argc) {
            options.ble_fixture = argv[++index];
        } else if (argument == L"--ble-trace" && index + 1 < argc) {
            options.ble_trace = argv[++index];
        } else if (argument == L"--reset-data") {
            options.reset_data = true;
        } else if (argument == L"--printer-scan") {
            options.printer_scan = true;
        } else if (argument == L"--board" && index + 1 < argc) {
            const std::wstring_view board(argv[++index]);
            if (board == L"pico2w") options.board = BoardProfile::pico2w;
            else if (board == L"pico-plus2w") options.board = BoardProfile::pico_plus2w;
            else return false;
        } else {
            return false;
        }
    }
    const unsigned modes = static_cast<unsigned>(!options.module.empty()) +
                           static_cast<unsigned>(!options.apps.empty()) +
                           static_cast<unsigned>(options.printer_scan);
    return modes == 1U && (!options.headless || !options.screenshot.empty()) &&
           (!options.reset_data || !options.data_root.empty()) &&
           (options.apps.empty() || options.module.empty()) &&
           (!options.apps.empty() || (options.modules.empty() && options.launch_app.empty()));
}

}  // namespace

int wmain(const int argc, wchar_t** argv) {
    Options options;
    if (!parse_options(argc, argv, options)) {
        std::wcerr << L"Usage: picoos-sim (--module <app.dll> | --apps <directory> | "
                      L"--printer-scan) "
                      L"[--modules <host-module-directory>] [--launch-app <package-stem>] "
                      L"[--data-root <directory> [--reset-data]] "
                      L"[--export-root <simulated-network-share>] "
                      L"[--ir-fixture <capture-fixture>] [--ir-trace <trace-file>] "
                      L"[--ble-fixture <peer-script> --ble-trace <trace-file>] "
                      L"[--board pico2w|pico-plus2w] [--no-buffered-memory] "
                      L"[--headless --screenshot <output.ppm>]\n";
        return 2;
    }
    if (options.printer_scan) {
        const std::filesystem::path data_directory = std::filesystem::absolute(
            options.data_root.empty() ? std::filesystem::path("./sim-data")
                                      : options.data_root).lexically_normal();
        if (options.reset_data && !reset_data_directory(data_directory)) return 8;
        picoos::sim::HostPrinterStore store;
        calc::print::Manager manager;
        CalcResult result = store.begin(data_directory / "_picoos-system");
        if (result == CALC_OK) result = manager.begin(store.backend());
        picoos::sim::PrinterDiscoveryStats stats{};
        if (result == CALC_OK) {
            const picoos::sim::HostPrinterDiscovery discovery;
            result = discovery.scan(manager, stats);
        }
        std::cout << "Wi-Fi interfaces: " << stats.wifi_interfaces
                  << "\nPackets: " << stats.packets_received
                  << "\nRaw advertisements: " << stats.raw_instances
                  << "\nIPP/IPPS devices: " << stats.descriptive_matches
                  << "\nCapability-incomplete: " << stats.missing_capabilities
                  << "\nCandidates: " << stats.candidates
                  << "\nPort-9100 failures: " << stats.raw_probe_failures
                  << "\nIPP capability queries: " << stats.ipp_queries
                  << "\nIPP capability failures: " << stats.ipp_query_failures
                  << "\nProfiles saved: " << stats.saved_profiles << '\n';
        const calc::print::Catalog& catalog = manager.catalog();
        for (std::size_t index = 0U; index < catalog.count; ++index) {
            const calc::print::Profile& profile = catalog.profiles[index];
            std::cout << (catalog.has_default && catalog.default_index == index ? "* " : "  ")
                      << profile.label_text() << " at " << profile.host_text()
                      << " model=\"" << profile.model_text() << "\" languages=0x"
                      << std::hex << profile.languages << std::dec << "\n";
        }
        if (result != CALC_OK) {
            std::cerr << "Printer scan failed with error " << result << ".\n";
            return 10;
        }
        return 0;
    }
    const std::size_t external_memory_bytes =
        options.board == BoardProfile::pico_plus2w ? kPlusExternalMemoryBytes : 0U;
    Simulator simulator(options.headless, external_memory_bytes, options.buffered_memory);
    if ((!options.ble_fixture.empty() || !options.ble_trace.empty()) &&
        (options.ble_fixture.empty() || options.ble_fixture.lexically_normal()==options.ble_trace.lexically_normal() ||
         !simulator.load_ble_fixture(options.ble_fixture,options.ble_trace))) {
        std::cerr << "BLE fixture requires a valid script and a separate writable --ble-trace file.\n";
        return 9;
    }
    if (!options.ir_fixture.empty() && !simulator.load_infrared_fixture(options.ir_fixture)) {
        std::wcerr << L"Could not load infrared fixture " << options.ir_fixture << L".\n";
        return 9;
    }
    if (!options.ir_trace.empty()) simulator.set_ir_trace_path(options.ir_trace);
    if (!options.headless && !simulator.create_window()) {
        std::cerr << "Could not create the simulator window. Win32 error " << GetLastError() << "\n";
        return 3;
    }
    if (!options.apps.empty()) {
        const auto root_entries = discover_entries(options.apps);
        const std::filesystem::path data_directory = std::filesystem::absolute(
            options.data_root.empty() ? std::filesystem::path("./sim-data") : options.data_root)
                                                        .lexically_normal();
        if (options.reset_data && !reset_data_directory(data_directory)) return 8;
        const std::filesystem::path export_directory = std::filesystem::absolute(
            options.export_root.empty()
                ? data_directory.parent_path() / "sim-network-share"
                : options.export_root).lexically_normal();
        const CalcResult printing_result =
            simulator.configure_printing(data_directory / "_picoos-system");
        if (printing_result != CALC_OK) {
            std::cerr << "Printing service unavailable (error " << printing_result << ").\n";
        }
        const CalcResult shares_result = simulator.configure_shares(
            data_directory / "_picoos-system", export_directory);
        if (shares_result != CALC_OK) {
            std::cerr << "Mapped shares unavailable (error " << shares_result << ").\n";
        }
        std::filesystem::path module_directory = options.modules;
        if (module_directory.empty()) {
            module_directory = std::filesystem::absolute(argv[0]).parent_path().parent_path() /
                               "apps";
        }
        module_directory = std::filesystem::absolute(module_directory).lexically_normal();
        const CalcResult result = simulator.run_launcher(
            options.apps, module_directory, data_directory, export_directory, options.launch_app);
        if (result != CALC_OK) {
            std::cerr << "Launcher returned error " << result << ".\n";
            return 6;
        }
        if (!options.screenshot.empty() && !simulator.write_screenshot(options.screenshot)) {
            std::wcerr << L"Could not write screenshot " << options.screenshot << L".\n";
            return 7;
        }
        std::cout << "PicoOS launcher exited cleanly after discovering " << root_entries.size()
                  << " root item(s).\n";
        return 0;
    }
    const std::array<std::uint8_t, CALC_APPLICATION_ID_SIZE> application_id{
        0x8e, 0x26, 0x8f, 0x8c, 0xb7, 0xd8, 0x4f, 0x0d,
        0x99, 0xb3, 0x2e, 0x91, 0x5c, 0x4d, 0xc8, 0xe1};
    const std::filesystem::path data_directory = std::filesystem::absolute(
        options.data_root.empty()
            ? std::filesystem::path("./sim-data") / options.module.stem()
            : options.data_root).lexically_normal();
    if (options.reset_data && !reset_data_directory(data_directory)) return 8;
    const std::filesystem::path export_directory = std::filesystem::absolute(
        options.export_root.empty()
            ? data_directory.parent_path() / "sim-network-share"
            : options.export_root).lexically_normal();
    const CalcResult printing_result =
        simulator.configure_printing(data_directory.parent_path() / "_picoos-system");
    if (printing_result != CALC_OK) {
        std::cerr << "Printing service unavailable (error " << printing_result << ").\n";
    }
    const CalcResult shares_result = simulator.configure_shares(
        data_directory.parent_path() / "_picoos-system", export_directory);
    if (shares_result != CALC_OK) {
        std::cerr << "Mapped shares unavailable (error " << shares_result << ").\n";
    }
    const CalcResult result = simulator.run_application_module(
        options.module, application_id, data_directory, export_directory,
        static_cast<std::uint32_t>(
            options.headless ? CALC_LAUNCH_FLAG_AUTOMATED_TEST : CALC_LAUNCH_FLAG_NONE));
    if (result != CALC_OK) {
        std::cerr << "App returned error " << result << ".\n";
        return 6;
    }
    if (!options.screenshot.empty() && !simulator.write_screenshot(options.screenshot)) {
        std::wcerr << L"Could not write screenshot " << options.screenshot << L".\n";
        return 7;
    }
    std::cout << "PicoOS app exited cleanly.\n";
    return 0;
}
