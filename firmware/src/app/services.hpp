#ifndef CALC_FIRMWARE_APP_SERVICES_HPP
#define CALC_FIRMWARE_APP_SERVICES_HPP

#include "hal/display.hpp"
#include "hal/keyboard.hpp"

#include "app/audio.hpp"
#include "app/device_exchange.hpp"
#include "app/device_print.hpp"
#include "app/network_worker.hpp"

#include <calc/api.h>
#include <calc/external_memory.hpp>
#include <calc/foreground_exit.hpp>
#include <calc/input_policy.hpp>
#include <calc/document_service.hpp>
#include <calc/print_service.hpp>
#include <calc/package_validator.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace calc::app {

class LocalDatagrams;
class TcpStreamProvider;
class PackageResources;
class MainboardMemory;

class Services final {
public:
    Services(hal::Display& display, hal::Keyboard& keyboard,
             const CalcFilesApi* files = nullptr,
             const CalcTimeApi* time = nullptr,
             Audio* audio = nullptr,
             const CalcSharedFilesApi* shared_files = nullptr,
             memory::ExternalArena* external_memory = nullptr,
             TcpStreamProvider* tcp_stream = nullptr,
             DevicePrint* print_service = nullptr,
             PackageResources* package_resources = nullptr,
             DeviceExchange* exchange = nullptr,
             const CalcSecureRandomApi* secure_random = nullptr,
             NetworkWorker* worker = nullptr,
             MainboardMemory* mainboard_memory = nullptr);

    [[nodiscard]] const CalcApi* api() const { return &api_; }
    // Resident launcher only, before admitting the next foreground app.
    [[nodiscard]] CalcResult select_tcp_stream(TcpStreamProvider* provider);
    void set_network_poll(void* context,void (*poll)(void*)){network_poll_context_=context;network_poll_=poll;}
    void set_datagram_provider(LocalDatagrams* provider);
    // Copies are resident-owned; teardown revokes app access synchronously while
    // the radio owner finishes asynchronous disconnect independently.
    void set_accessory(const CalcAccessoryIoApi* api, void* context, CalcResult (*cleanup)(void*));
    void set_ble_data(const CalcBleDataApi* api,void* context,void (*cleanup)(void*));
    void set_bluetooth_hid(const CalcBluetoothHidApi* api,void* context,void (*cleanup)(void*),void (*poll)(void*)=nullptr);
    void set_ble_client(const CalcBleClientApi* api,void* context,void (*cleanup)(void*));
    void set_bluetooth_serial(const CalcBluetoothSerialApi* api,void* context,void (*cleanup)(void*));
    void set_bluetooth_input(const CalcBluetoothInputApi* api,void* context,void (*cleanup)(void*));
    // Shell-only, once, when no app has been admitted before late SD recovery.
    void enable_after_storage_recovery(const CalcFilesApi* files,
        const CalcSharedFilesApi* shared, TcpStreamProvider* tcp,
        DevicePrint* print, PackageResources* resources, DeviceExchange* exchange);
    [[nodiscard]] CalcResult begin_package_resources(
        const capp::ValidatedPackage& package);
    [[nodiscard]] bool restore_after_application();

private:
    void* accessory_context_{};
    CalcResult (*accessory_cleanup_)(void*){};
    void* bt_input_context_{};
    void (*bt_input_cleanup_)(void*){};
    void* serial_context_{};
    void (*serial_cleanup_)(void*){};
    void* ble_client_context_{};
    void (*ble_client_cleanup_)(void*){};
    void* ble_context_{};
    void (*ble_cleanup_)(void*){};
    void* hid_context_{};
    void (*hid_cleanup_)(void*){};
    void (*hid_poll_)(void*){};
    LocalDatagrams* datagram_provider_{};
    void* network_poll_context_{};
    void (*network_poll_)(void*){};
    static Services& self(void* context);
    static void log(void* context, CalcLogLevel level, const char* message, std::size_t length);
    static std::uint64_t monotonic_microseconds(void* context);
    static void sleep_milliseconds(void* context, std::uint32_t milliseconds);
    static CalcResult clear(void* context, CalcColor color);
    static CalcResult fill_rectangle(void* context, std::int32_t x, std::int32_t y,
                                     std::uint32_t width, std::uint32_t height, CalcColor color);
    static CalcResult draw_text(void* context, std::int32_t x, std::int32_t y,
                                const char* text, std::size_t length, CalcColor color,
                                std::uint32_t scale);
    static CalcResult present(void* context);
    static CalcResult draw_indexed4(void* context, std::int32_t x, std::int32_t y,
                                    std::uint32_t width, std::uint32_t height,
                                    const CalcColor* palette, std::size_t palette_count,
                                    const std::uint8_t* packed_pixels,
                                    std::size_t packed_length,
                                    std::int32_t transparent_index);
    static CalcResult poll_event(void* context, CalcInputEvent* event);
    static CalcResult request_export(void* context, const char* local_path,
                                     std::size_t local_path_length,
                                     const char* proposed_filename,
                                     std::size_t proposed_filename_length,
                                     CalcNetworkExportHandle* handle);
    static CalcResult export_status(void* context, CalcNetworkExportHandle handle,
                                    CalcNetworkExportStatus* status);
    static CalcResult cancel_export(void* context, CalcNetworkExportHandle handle);
    static CalcResult release_export(void* context, CalcNetworkExportHandle handle);
    static CalcResult request_import(void* context, const char* local_directory,
                                     std::size_t local_directory_length,
                                     CalcNetworkImportHandle* handle);
    static CalcResult import_status(void* context, CalcNetworkImportHandle handle,
                                    CalcNetworkImportStatus* status);
    static CalcResult cancel_import(void* context, CalcNetworkImportHandle handle);
    static CalcResult release_import(void* context, CalcNetworkImportHandle handle);

    [[nodiscard]] CalcResult capture_exit_shortcut();
    [[nodiscard]] bool next_key_event(hal::KeyEvent& event);
    void queue_key_event(const hal::KeyEvent& event);
    [[nodiscard]] CalcResult modal_key(std::uint32_t& key);
    [[nodiscard]] CalcResult wait_for_exchange(NetworkWorker::Operation operation, void* context);
    [[nodiscard]] CalcResult activate_exchange(ExchangeLocation location);
    [[nodiscard]] CalcResult read_exchange_page(std::string_view path, std::size_t offset,
        std::span<network_import::Entry> entries, std::size_t& count, bool& more,
        bool directories_only);
    [[nodiscard]] CalcResult start_copy();
    void collect_copy();
    void stop_copy();
    [[nodiscard]] CalcResult select_exchange_location(const char* heading,
                                                      ExchangeLocation& location,
                                                      std::string_view& name);
    [[nodiscard]] CalcResult select_export_directory(std::string_view location,
                                                     std::array<char, 321U>& path,
                                                     std::size_t& length);
    [[nodiscard]] CalcResult select_import_file(std::string_view location,
                                                std::array<char, 321U>& path,
                                                std::size_t& length);
    [[nodiscard]] CalcResult render_export_picker(std::string_view location,
                                                  const network_export::FolderPicker& picker,
                                                  bool full, std::size_t previous_row);
    [[nodiscard]] CalcResult render_import_picker(std::string_view location,
                                                  const network_import::FilePicker& picker,
                                                  bool full, std::size_t previous_row);

    hal::Display& display_;
    hal::Keyboard& keyboard_;
    Audio* audio_{};
    memory::ExternalArena* external_memory_{};
    MainboardMemory* mainboard_memory_{};
    TcpStreamProvider* tcp_stream_{};
    DevicePrint* print_service_{};
    PackageResources* package_resources_{};
    DeviceExchange* exchange_{};
    NetworkWorker* worker_{};
    bool copy_running_{};
    std::optional<document::Service> document_;
    lifecycle::ForegroundExit foreground_exit_{};
    static constexpr std::size_t pending_key_capacity = 8U;
    std::array<hal::KeyEvent, pending_key_capacity> pending_key_events_{};
    std::size_t pending_key_head_{};
    std::size_t pending_key_count_{};
    CalcInputEvent pending_input_event_{};
    bool pending_input_event_valid_{};
    CalcCoreApi core_{};
    CalcDisplayApi display_api_{};
    CalcInputApi input_{};
    CalcNetworkExportApi network_export_api_{};
    CalcNetworkImportApi network_import_api_{};
    CalcApi api_{};
};

}  // namespace calc::app

#endif
