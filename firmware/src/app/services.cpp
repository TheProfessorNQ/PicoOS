#include "app/services.hpp"
#if defined(PICOOS_SCREEN_CAPTURE)
#include "app/remote_ui.hpp"
#endif
#include "app/package_resources.hpp"
#include "app/tcp_stream_provider.hpp"
#include "app/mainboard_memory.hpp"
#include "app/validation_features.hpp"
#include "app/local_datagrams.hpp"
#include "app/usb_keyboard.hpp"

#include <calc/font5x7.hpp>

#include <pico/stdlib.h>
#include <hardware/watchdog.h>

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace calc::app {

void Services::set_bluetooth_input(const CalcBluetoothInputApi* api,void* context,void (*cleanup)(void*)){
    api_.bluetooth_input=api && cleanup?api:nullptr;bt_input_context_=context;bt_input_cleanup_=cleanup;
    if(api_.bluetooth_input)api_.capabilities|=CALC_CAPABILITY_BLUETOOTH_INPUT;
    else api_.capabilities&=~CALC_CAPABILITY_BLUETOOTH_INPUT;
}

void Services::set_bluetooth_serial(const CalcBluetoothSerialApi* api,void* context,void (*cleanup)(void*)){
    api_.bluetooth_serial=api && cleanup?api:nullptr;serial_context_=context;serial_cleanup_=cleanup;
    if(api_.bluetooth_serial)api_.capabilities|=CALC_CAPABILITY_BLUETOOTH_SERIAL;
    else api_.capabilities&=~CALC_CAPABILITY_BLUETOOTH_SERIAL;
}

void Services::set_ble_client(const CalcBleClientApi* api,void* context,void (*cleanup)(void*)){
    api_.ble_client=api && cleanup?api:nullptr;ble_client_context_=context;ble_client_cleanup_=cleanup;
    if(api_.ble_client)api_.capabilities|=CALC_CAPABILITY_BLE_CLIENT;
    else api_.capabilities&=~CALC_CAPABILITY_BLE_CLIENT;
}

void Services::set_bluetooth_hid(const CalcBluetoothHidApi* api,void* context,void (*cleanup)(void*),void (*poll)(void*)){
    hid_poll_=poll;
    api_.bluetooth_hid=api && cleanup?api:nullptr;hid_context_=context;hid_cleanup_=cleanup;
    if(api_.bluetooth_hid)api_.capabilities|=CALC_CAPABILITY_BLUETOOTH_HID;
    else api_.capabilities&=~CALC_CAPABILITY_BLUETOOTH_HID;
}

void Services::set_accessory(const CalcAccessoryIoApi* api,void* context,CalcResult (*cleanup)(void*)) {
    api_.accessory_io=api && cleanup?api:nullptr;accessory_context_=context;accessory_cleanup_=cleanup;
    if(api_.accessory_io)api_.capabilities|=CALC_CAPABILITY_ACCESSORY_IO;
    else api_.capabilities&=~CALC_CAPABILITY_ACCESSORY_IO;
}

void Services::set_ble_data(const CalcBleDataApi* api,void* context,void (*cleanup)(void*)){
    api_.ble_data=api && cleanup?api:nullptr;ble_context_=context;ble_cleanup_=cleanup;
    if(api_.ble_data)api_.capabilities|=CALC_CAPABILITY_BLE_DATA;
    else api_.capabilities&=~CALC_CAPABILITY_BLE_DATA;
}

Services::Services(hal::Display& display, hal::Keyboard& keyboard,
                   const CalcFilesApi* files, const CalcTimeApi* time, Audio* audio,
                   const CalcSharedFilesApi* shared_files,
                   memory::ExternalArena* external_memory,
                   TcpStreamProvider* tcp_stream,
                   DevicePrint* print_service,
                   PackageResources* package_resources,
                   DeviceExchange* exchange,
                   const CalcSecureRandomApi* secure_random,
                   NetworkWorker* worker, MainboardMemory* mainboard_memory)
    : display_(display), keyboard_(keyboard), audio_(audio),
      external_memory_(external_memory), mainboard_memory_(mainboard_memory), tcp_stream_(tcp_stream),
      print_service_(print_service), package_resources_(package_resources),
      exchange_(worker == nullptr ? nullptr : exchange), worker_(worker), document_(std::in_place, files) {
    exchange = exchange_;
    core_ = {static_cast<std::uint32_t>(sizeof(CalcCoreApi)), this, log,
             monotonic_microseconds, sleep_milliseconds};
    display_api_ = {static_cast<std::uint32_t>(sizeof(CalcDisplayApi)), this,
                    static_cast<std::uint32_t>(hal::Display::width),
                    static_cast<std::uint32_t>(hal::Display::height), clear,
                    fill_rectangle, draw_text, present, draw_indexed4};
    input_ = {static_cast<std::uint32_t>(sizeof(CalcInputApi)), this, poll_event};
    network_export_api_ = {static_cast<std::uint32_t>(sizeof(CalcNetworkExportApi)), this,
                           request_export, export_status, cancel_export, release_export};
    network_import_api_ = {static_cast<std::uint32_t>(sizeof(CalcNetworkImportApi)), this,
                           request_import, import_status, cancel_import, release_import};
    std::uint64_t capabilities = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                 CALC_CAPABILITY_INPUT;
    if (files != nullptr) capabilities |= CALC_CAPABILITY_FILES;
    if (time != nullptr) capabilities |= CALC_CAPABILITY_WALL_CLOCK;
    if (audio != nullptr) capabilities |= CALC_CAPABILITY_AUDIO;
    if (shared_files != nullptr) capabilities |= CALC_CAPABILITY_SHARED_FILES;
    if (external_memory != nullptr && external_memory->available()) {
        capabilities |= CALC_CAPABILITY_EXTERNAL_MEMORY;
    }
    if (tcp_stream != nullptr && tcp_stream->available()) {
        capabilities |= CALC_CAPABILITY_TCP_STREAM;
    }
    if (document_->available()) capabilities |= CALC_CAPABILITY_DOCUMENT;
    if (print_service != nullptr && print_service->api() != nullptr)
        capabilities |= CALC_CAPABILITY_PRINT;
    if (exchange != nullptr) {
        capabilities |= CALC_CAPABILITY_NETWORK | CALC_CAPABILITY_NETWORK_IMPORT;
    }
    if (secure_random != nullptr)
        capabilities |= CALC_CAPABILITY_SECURE_RANDOM;
    if (validation::psram && mainboard_memory != nullptr)
        capabilities |= CALC_CAPABILITY_BUFFERED_MEMORY;
    api_ = {static_cast<std::uint32_t>(sizeof(CalcApi)), CALC_ABI_VERSION,
            &core_, &display_api_, &input_, files,
            audio == nullptr ? nullptr : audio->api(),
            exchange == nullptr ? nullptr : &network_export_api_, time, capabilities,
            shared_files, external_memory == nullptr ? nullptr : external_memory->api(),
            nullptr, nullptr,
            tcp_stream == nullptr ? nullptr : tcp_stream->api(),
            document_->api(), print_service == nullptr ? nullptr : print_service->api(),
            nullptr, exchange == nullptr ? nullptr : &network_import_api_,
            secure_random, validation::psram && mainboard_memory != nullptr ? mainboard_memory->api() : nullptr,
            nullptr,usb_keyboard_api(),nullptr,nullptr,nullptr,nullptr,nullptr};
    if(api_.keyboard_output)api_.capabilities|=CALC_CAPABILITY_KEYBOARD_OUTPUT;
}

void Services::set_datagram_provider(LocalDatagrams* provider){
    datagram_provider_=provider;api_.udp=provider?provider->udp_api():nullptr;
    api_.capabilities&=~CALC_CAPABILITY_UDP;
    if(api_.udp)api_.capabilities|=CALC_CAPABILITY_UDP;
}

CalcResult Services::select_tcp_stream(TcpStreamProvider* provider) {
    return calc::app::select_tcp_stream(tcp_stream_, provider, api_);
}

void Services::enable_after_storage_recovery(const CalcFilesApi* files,
    const CalcSharedFilesApi* shared, TcpStreamProvider* tcp,
    DevicePrint* print, PackageResources* resources, DeviceExchange* exchange) {
    if (api_.files != nullptr || files == nullptr) return;
    document_.emplace(files); // Previous service was unavailable; no open document.
    api_.files = files;
    api_.shared_files = shared;
    api_.document = document_->api();
    tcp_stream_ = tcp;
    api_.tcp_stream = tcp == nullptr ? nullptr : tcp->api();
    print_service_ = print;
    api_.print = print == nullptr ? nullptr : print->api();
    package_resources_ = resources;
    exchange_ = worker_ == nullptr ? nullptr : exchange;
    api_.network = exchange_ == nullptr ? nullptr : &network_export_api_;
    api_.network_import = exchange_ == nullptr ? nullptr : &network_import_api_;
    api_.capabilities |= CALC_CAPABILITY_FILES;
    if (shared != nullptr) api_.capabilities |= CALC_CAPABILITY_SHARED_FILES;
    if (api_.document != nullptr) api_.capabilities |= CALC_CAPABILITY_DOCUMENT;
    if (api_.tcp_stream != nullptr) api_.capabilities |= CALC_CAPABILITY_TCP_STREAM;
    if (api_.print != nullptr) api_.capabilities |= CALC_CAPABILITY_PRINT;
    if (exchange_ != nullptr) api_.capabilities |= CALC_CAPABILITY_NETWORK | CALC_CAPABILITY_NETWORK_IMPORT;
}

CalcResult Services::begin_package_resources(
    const capp::ValidatedPackage& package) {
    if(accessory_cleanup_){const auto result=accessory_cleanup_(accessory_context_);if(result!=CALC_OK)return result;}
    usb_keyboard_reclaim();
    if(datagram_provider_){const auto r=datagram_provider_->reset_udp();if(r!=CALC_OK)return r;}
    const auto network_ready=restore_tcp_stream(tcp_stream_,api_);
    if(network_ready!=CALC_OK) return network_ready;
    if (mainboard_memory_ != nullptr) {
        const CalcResult ready = mainboard_memory_->begin_foreground();
        if (ready != CALC_OK) return ready;
    }
    api_.capabilities &= ~CALC_CAPABILITY_RESOURCES;
    api_.resources = nullptr;
    if (package_resources_ == nullptr) {
        return package.resource_count == 0U ? CALC_OK : CALC_ERROR_UNSUPPORTED;
    }
    if (package.resource_count == 0U) return package_resources_->end() ? CALC_OK : CALC_ERROR_IO;
    const CalcResult result = package_resources_->begin();
    if (result == CALC_OK) {
        api_.capabilities |= CALC_CAPABILITY_RESOURCES;
        api_.resources = package_resources_->api();
    }
    return result;
}

bool Services::restore_after_application() {
    const bool gpio_restored=!accessory_cleanup_ || accessory_cleanup_(accessory_context_)==CALC_OK;
    if(bt_input_cleanup_)bt_input_cleanup_(bt_input_context_);
    if(serial_cleanup_)serial_cleanup_(serial_context_);
    if(ble_client_cleanup_)ble_client_cleanup_(ble_client_context_);
    if(hid_cleanup_)hid_cleanup_(hid_context_);
    if(ble_cleanup_)ble_cleanup_(ble_context_);
    usb_keyboard_reclaim();
    const bool udp_restored=!datagram_provider_ || datagram_provider_->reset_udp()==CALC_OK;
    stop_copy();
    keyboard_.reset_input_behavior();
    foreground_exit_.reset();
    pending_key_events_ = {};
    pending_key_head_ = 0U;
    pending_key_count_ = 0U;
    pending_input_event_ = {};
    pending_input_event_valid_ = false;
    if (audio_ != nullptr) audio_->stop_now();
    if (external_memory_ != nullptr) external_memory_->reset();
    const bool memory_restored = mainboard_memory_ == nullptr ||
        mainboard_memory_->restore_after_application() == CALC_OK;
    const bool network_restored=restore_tcp_stream(tcp_stream_,api_)==CALC_OK;
    if (print_service_ != nullptr) print_service_->reclaim();
    const bool resources_restored = package_resources_ == nullptr || package_resources_->end();
    const bool exchange_restored = exchange_ == nullptr || exchange_->reclaim() == CALC_OK;
    api_.capabilities &= ~CALC_CAPABILITY_RESOURCES;
    api_.resources = nullptr;
    document_->restore_after_application();
    return gpio_restored && memory_restored && network_restored && udp_restored && exchange_restored && resources_restored;
}

Services& Services::self(void* context) {
    return *static_cast<Services*>(context);
}

void Services::log(void*, const CalcLogLevel level, const char* message,
                   const std::size_t length) {
    const char* label = level == CALC_LOG_ERROR ? "error"
        : level == CALC_LOG_WARNING ? "warning"
        : level == CALC_LOG_INFO ? "info"
        : "debug";
    std::printf("[app %s] ", label);
    if (message != nullptr && length != 0U) {
        // Pico SDK printf uses its registered USB/UART drivers, while the
        // bundled libc fwrite path does not necessarily use those drivers.
        for (std::size_t offset = 0; offset < length;) {
            const auto chunk = std::min<std::size_t>(length - offset, INT_MAX);
            static_cast<void>(stdio_put_string(message + offset,
                static_cast<int>(chunk), false, true));
            offset += chunk;
        }
    }
    std::printf("\n");
}

std::uint64_t Services::monotonic_microseconds(void*) {
    return time_us_64();
}

void Services::sleep_milliseconds(void* context, const std::uint32_t milliseconds) {
    auto& services=self(context);
    std::uint32_t remaining=milliseconds;
    do {
        if(services.network_poll_)services.network_poll_(services.network_poll_context_);
        if(services.hid_poll_)services.hid_poll_(services.hid_context_);
        const auto slice=std::min<std::uint32_t>(remaining,50);sleep_ms(slice);remaining-=slice;
    }while(remaining);
}

CalcResult Services::clear(void* context, const CalcColor color) {
    self(context).display_.clear(color);
    return CALC_OK;
}

CalcResult Services::fill_rectangle(void* context, const std::int32_t x, const std::int32_t y,
                                    const std::uint32_t width, const std::uint32_t height,
                                    const CalcColor color) {
    if (width > static_cast<std::uint32_t>(INT_MAX) ||
        height > static_cast<std::uint32_t>(INT_MAX)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    self(context).display_.fill_rectangle(x, y, static_cast<int>(width),
                                          static_cast<int>(height), color);
    return CALC_OK;
}

CalcResult Services::draw_text(void* context, const std::int32_t x, const std::int32_t y,
                               const char* text, const std::size_t length,
                               const CalcColor color, const std::uint32_t scale) {
    if (text == nullptr || scale == 0U || scale > 16U) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    auto& display = self(context).display_;
    std::int32_t cursor_x = x;
    std::int32_t cursor_y = y;
    for (std::size_t index = 0; index < length;) {
        const auto decoded = font5x7::decode_utf8(text + index, length - index);
        index += decoded.bytes;
        if (decoded.codepoint == '\n') {
            cursor_x = x;
            cursor_y += static_cast<std::int32_t>(font5x7::line_advance * scale);
        } else {
            display.draw_character_transparent(cursor_x, cursor_y, decoded.codepoint, color,
                                               static_cast<int>(scale));
            cursor_x += static_cast<std::int32_t>(font5x7::character_advance * scale);
        }
    }
    return CALC_OK;
}

CalcResult Services::present(void* context) {
    watchdog_update();
#if defined(PICOOS_SCREEN_CAPTURE)
    remote_ui::poll(self(context).display_);
#endif
    return self(context).capture_exit_shortcut();
}

CalcResult Services::draw_indexed4(void* context, const std::int32_t x, const std::int32_t y,
                                   const std::uint32_t width, const std::uint32_t height,
                                   const CalcColor* palette, const std::size_t palette_count,
                                   const std::uint8_t* packed_pixels,
                                   const std::size_t packed_length,
                                   const std::int32_t transparent_index) {
    const std::uint64_t pixel_count = static_cast<std::uint64_t>(width) * height;
    const std::uint64_t required = (pixel_count + 1U) / 2U;
    if (width == 0U || height == 0U || width > 1'024U || height > 1'024U ||
        palette == nullptr || palette_count == 0U || palette_count > 16U ||
        packed_pixels == nullptr || required > packed_length ||
        transparent_index < -1 || transparent_index >= static_cast<std::int32_t>(palette_count))
        return CALC_ERROR_INVALID_ARGUMENT;
    for (std::uint64_t offset = 0U; offset < pixel_count; ++offset) {
        const std::uint8_t byte = packed_pixels[offset / 2U];
        const std::uint8_t index = (offset & 1U) == 0U ? byte >> 4U : byte & 0x0fU;
        if (index >= palette_count) return CALC_ERROR_INVALID_ARGUMENT;
    }
    auto& display = self(context).display_;
    for (std::uint32_t row = 0U; row < height; ++row) {
        const std::int64_t target_y = static_cast<std::int64_t>(y) + row;
        if (target_y < 0 || target_y >= hal::Display::height) continue;
        std::uint32_t column{};
        while (column < width) {
            const std::uint64_t offset = static_cast<std::uint64_t>(row) * width + column;
            const std::uint8_t byte = packed_pixels[offset / 2U];
            const std::uint8_t index = (offset & 1U) == 0U ? byte >> 4U : byte & 0x0fU;
            std::uint32_t run = 1U;
            while (column + run < width) {
                const std::uint64_t next_offset = offset + run;
                const std::uint8_t next_byte = packed_pixels[next_offset / 2U];
                const std::uint8_t next_index = (next_offset & 1U) == 0U
                                                    ? next_byte >> 4U : next_byte & 0x0fU;
                if (next_index != index) break;
                ++run;
            }
            const std::int64_t left = static_cast<std::int64_t>(x) + column;
            const std::int64_t right = left + run;
            if (index != transparent_index && right > 0 && left < hal::Display::width) {
                const int clipped_left = static_cast<int>(std::max<std::int64_t>(0, left));
                const int clipped_right = static_cast<int>(
                    std::min<std::int64_t>(hal::Display::width, right));
                display.fill_rectangle(clipped_left, static_cast<int>(target_y),
                                       clipped_right - clipped_left, 1, palette[index]);
            }
            column += run;
        }
    }
    return CALC_OK;
}

CalcResult Services::poll_event(void* context, CalcInputEvent* event) {
    watchdog_update();
    if(self(context).network_poll_)self(context).network_poll_(self(context).network_poll_context_);
    if(self(context).hid_poll_)self(context).hid_poll_(self(context).hid_context_);
#if defined(PICOOS_SCREEN_CAPTURE)
    remote_ui::poll(self(context).display_);
#endif
    if (event == nullptr || event->struct_size < sizeof(CalcInputEvent)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    auto& services = self(context);
    services.keyboard_.handle_power_button();
    if (services.foreground_exit_.requested()) {
        return CALC_ERROR_EXIT_REQUESTED;
    }
    if (services.pending_input_event_valid_) {
        *event = services.pending_input_event_;
        services.pending_input_event_ = {};
        services.pending_input_event_valid_ = false;
        return CALC_OK;
    }
    hal::KeyEvent raw{};
    if (!services.next_key_event(raw) || raw.state == hal::KeyState::none) {
        return CALC_ERROR_WOULD_BLOCK;
    }
    if (raw.state != hal::KeyState::pressed && raw.state != hal::KeyState::released) {
        return CALC_ERROR_WOULD_BLOCK;
    }
    const bool released = raw.state == hal::KeyState::released;
    const std::uint32_t key = input::mapped_key(raw.code);
    const bool printable = input::is_printable(raw.code);
    if (key == CALC_KEY_NONE && !printable) return CALC_ERROR_WOULD_BLOCK;
    event->struct_size = static_cast<std::uint32_t>(sizeof(CalcInputEvent));
    event->type = released ? CALC_INPUT_EVENT_KEY_UP : CALC_INPUT_EVENT_KEY_DOWN;
    event->key = key;
    event->modifiers = raw.modifiers;
    event->codepoint = printable ? raw.code : 0U;
    event->timestamp_microseconds = raw.timestamp_microseconds == 0U
        ? time_us_64() : raw.timestamp_microseconds;
    if (printable && !released) {
        services.pending_input_event_ = {
            static_cast<std::uint32_t>(sizeof(CalcInputEvent)), CALC_INPUT_EVENT_TEXT,
            CALC_KEY_NONE, raw.modifiers, raw.code, event->timestamp_microseconds};
        services.pending_input_event_valid_ = true;
    }
    if (services.foreground_exit_.consume(event->type, event->key)) {
        const CalcResult exit_result = services.foreground_exit_.yield_result();
        return exit_result == CALC_OK
            ? static_cast<CalcResult>(CALC_ERROR_WOULD_BLOCK) : exit_result;
    }
    return CALC_OK;
}

CalcResult Services::modal_key(std::uint32_t& key) {
    CalcResult result = present(this);
    if (result != CALC_OK) return result;
    for (;;) {
        CalcInputEvent event{};
        event.struct_size = static_cast<std::uint32_t>(sizeof(CalcInputEvent));
        result = poll_event(this, &event);
        if (result == CALC_ERROR_WOULD_BLOCK) {
            sleep_ms(10U);
            continue;
        }
        if (result != CALC_OK) return result;
        if (event.type == CALC_INPUT_EVENT_KEY_DOWN) {
            key = event.key;
            return CALC_OK;
        }
    }
}

CalcResult Services::wait_for_exchange(const NetworkWorker::Operation operation, void* context) {
    CalcResult result = worker_->start(operation, context);
    if (result != CALC_OK) return result;
    display_.fill_rectangle(0, 300, hal::Display::width, 20, hal::colors::slate);
    display_.draw_text(8, 307, "WAITING FOR FILES   ESC CANCEL", hal::colors::white,
                       hal::colors::slate, 1);
    bool exiting{};
    const auto deadline = make_timeout_time_ms(30'000U);
    while (!worker_->take_result(result)) {
        // Keep the request alive if transport teardown stalls. The watchdog
        // can recover both tasks after the deadline rather than freeing it.
        if (time_reached(deadline)) {
            worker_->cancel();
            sleep_ms(10U);
            continue;
        }
        CalcInputEvent event{};
        event.struct_size = sizeof(event);
        const auto input = poll_event(this, &event);
        if (input == CALC_ERROR_EXIT_REQUESTED ||
            (input == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
             event.key == CALC_KEY_BACK)) {
            worker_->cancel();
            if (!exiting) {
                display_.fill_rectangle(0, 300, hal::Display::width, 20, hal::colors::slate);
                display_.draw_text(8, 307, "CANCELLING FILE OPERATION...", hal::colors::white,
                                   hal::colors::slate, 1);
            }
            exiting = true;
        }
        sleep_ms(10U);
    }
    return exiting ? static_cast<CalcResult>(CALC_ERROR_EXIT_REQUESTED) : result;
}

CalcResult Services::activate_exchange(const ExchangeLocation location) {
    struct Request { DeviceExchange& service; ExchangeLocation location; };
    Request request{*exchange_, location};
    return wait_for_exchange([](void* context, const std::atomic_bool& cancelled) {
        auto& request = *static_cast<Request*>(context);
        return request.service.activate(request.location, cancelled);
    }, &request);
}

CalcResult Services::read_exchange_page(const std::string_view path, const std::size_t offset,
    const std::span<network_import::Entry> entries, std::size_t& count, bool& more,
    const bool directories_only) {
    struct Request {
        DeviceExchange& service;
        std::string_view path;
        std::size_t offset;
        std::span<network_import::Entry> entries;
        std::size_t& count;
        bool& more;
        bool directories_only;
    };
    Request request{*exchange_, path, offset, entries, count, more, directories_only};
    return wait_for_exchange([](void* context, const std::atomic_bool& cancelled) {
        auto& request = *static_cast<Request*>(context);
        return request.service.list(request.path, request.offset, request.entries,
                                    request.count, request.more, request.directories_only,
                                    cancelled);
    }, &request);
}

CalcResult Services::start_copy() {
    const auto result = worker_->start(
        [](void* context, const std::atomic_bool& cancelled) {
            return static_cast<DeviceExchange*>(context)->run_copy(cancelled);
        }, exchange_);
    copy_running_ = result == CALC_OK;
    return result;
}

void Services::collect_copy() {
    CalcResult result{};
    if (copy_running_ && worker_->take_result(result)) copy_running_ = false;
}

void Services::stop_copy() {
    if (!copy_running_) return;
    worker_->cancel();
    const auto deadline = make_timeout_time_ms(30'000U);
    do {
        collect_copy();
        if (copy_running_) {
            if (!time_reached(deadline)) watchdog_update();
            sleep_ms(10U);
        }
    } while (copy_running_);
}

CalcResult Services::select_exchange_location(const char* heading,
                                              ExchangeLocation& location,
                                              std::string_view& name) {
    if (exchange_ == nullptr || heading == nullptr) return CALC_ERROR_UNSUPPORTED;
    std::size_t selected{};
    std::size_t previous = exchange_->location_count();
    bool full = true;
    for (;;) {
        constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
        constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
        constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
        constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
        constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
        constexpr CalcColor accent = CALC_COLOR_RGB(255, 112, 8);
        if (full) {
            display_.clear(background);
            display_.fill_rectangle(0, 0, hal::Display::width, 44, panel);
            static_cast<void>(draw_text(this, 12, 12, heading, std::strlen(heading), text, 2U));
            constexpr std::string_view prompt = "CHOOSE A LOCATION";
            static_cast<void>(draw_text(this, 12, 54, prompt.data(), prompt.size(), muted, 1U));
            display_.fill_rectangle(0, 300, hal::Display::width, 20, panel);
            constexpr std::string_view help = "UP/DOWN  ENTER  ESC";
            static_cast<void>(draw_text(this, 8, 307, help.data(), help.size(), muted, 1U));
        }
        for (std::size_t row = 0U; row < exchange_->location_count(); ++row) {
            if (!full && (previous == selected || (row != previous && row != selected))) continue;
            const int y = 82 + static_cast<int>(row * 24U);
            display_.fill_rectangle(8, y - 5, 304, 21, row == selected ? selection : background);
            const std::string_view label = exchange_->location_name(row);
            static_cast<void>(draw_text(this, 16, y, label.data(), label.size(),
                                        row == 0U ? accent : text, 1U));
        }
        full = false;
        previous = selected;
        std::uint32_t key{};
        CalcResult result = modal_key(key);
        if (result != CALC_OK) return result;
        if (key == CALC_KEY_BACK) return CALC_ERROR_EXIT_REQUESTED;
        if (key == CALC_KEY_CONFIRM) {
            location = selected == 0U
                ? ExchangeLocation{ExchangeProviderKind::shared, 0U}
                : ExchangeLocation{ExchangeProviderKind::smb, selected - 1U};
            name = exchange_->location_name(selected);
            return CALC_OK;
        }
        if (key == CALC_KEY_UP || key == CALC_KEY_LEFT) {
            selected = selected == 0U ? exchange_->location_count() - 1U : selected - 1U;
        } else if (key == CALC_KEY_DOWN || key == CALC_KEY_RIGHT) {
            selected = (selected + 1U) % exchange_->location_count();
        }
    }
}

CalcResult Services::render_export_picker(const std::string_view location,
                                          const network_export::FolderPicker& picker,
                                          const bool full, const std::size_t previous_row) {
    constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
    constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
    constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
    constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
    constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
    constexpr CalcColor accent = CALC_COLOR_RGB(255, 112, 8);
    if (full) {
        display_.clear(background);
        display_.fill_rectangle(0, 0, hal::Display::width, 44, panel);
        constexpr std::string_view heading = "EXPORT FILE";
        static_cast<void>(draw_text(this, 12, 12, heading.data(), heading.size(), text, 2U));
        static_cast<void>(draw_text(this, 12, 52, location.data(), location.size(), accent, 1U));
        const std::string_view path = picker.path().value();
        static_cast<void>(draw_text(this, 12, 62, path.empty() ? "/" : path.data(),
                                    path.empty() ? 1U : path.size(), muted, 1U));
        display_.fill_rectangle(0, 300, hal::Display::width, 20, panel);
        constexpr std::string_view help = "UP/DOWN  ENTER  ESC";
        static_cast<void>(draw_text(this, 8, 307, help.data(), help.size(), muted, 1U));
    }
    for (std::size_t index = 0U; index < picker.row_count(); ++index) {
        if (!full && (previous_row == picker.selected_row() ||
            (index != previous_row && index != picker.selected_row()))) continue;
        const auto row = picker.row(index);
        const int y = 82 + static_cast<int>(index * 18U);
        display_.fill_rectangle(8, y - 4, 304, 17,
                                index == picker.selected_row() ? selection : background);
        static_cast<void>(draw_text(this, 16, y, row.label.data(), row.label.size(),
                                    row.kind == network_export::PickerRowKind::export_here
                                        ? accent : text, 1U));
    }
    return CALC_OK;
}

CalcResult Services::render_import_picker(const std::string_view location,
                                          const network_import::FilePicker& picker,
                                          const bool full, const std::size_t previous_row) {
    constexpr CalcColor background = CALC_COLOR_RGB(9, 13, 25);
    constexpr CalcColor panel = CALC_COLOR_RGB(24, 33, 54);
    constexpr CalcColor selection = CALC_COLOR_RGB(47, 73, 105);
    constexpr CalcColor text = CALC_COLOR_RGB(235, 239, 247);
    constexpr CalcColor muted = CALC_COLOR_RGB(151, 163, 184);
    constexpr CalcColor accent = CALC_COLOR_RGB(255, 112, 8);
    if (full) {
        display_.clear(background);
        display_.fill_rectangle(0, 0, hal::Display::width, 44, panel);
        constexpr std::string_view heading = "IMPORT FILE";
        static_cast<void>(draw_text(this, 12, 12, heading.data(), heading.size(), text, 2U));
        static_cast<void>(draw_text(this, 12, 52, location.data(), location.size(), accent, 1U));
        const std::string_view path = picker.path().value();
        static_cast<void>(draw_text(this, 12, 62, path.empty() ? "/" : path.data(),
                                    path.empty() ? 1U : path.size(), muted, 1U));
        if (picker.row_count() == 0U) {
            constexpr std::string_view empty = "NO FILES OR FOLDERS";
            static_cast<void>(draw_text(this, 16, 90, empty.data(), empty.size(), muted, 1U));
    }
    display_.fill_rectangle(0, 300, hal::Display::width, 20, panel);
    constexpr std::string_view help = "UP/DOWN  ENTER  ESC";
    static_cast<void>(draw_text(this, 8, 307, help.data(), help.size(), muted, 1U));
    }
    for (std::size_t index = 0U; index < picker.row_count(); ++index) {
        if (!full && (previous_row == picker.selected_row() ||
            (index != previous_row && index != picker.selected_row()))) continue;
        const auto row = picker.row(index);
        const int y = 82 + static_cast<int>(index * 18U);
        display_.fill_rectangle(8, y - 4, 304, 17,
                                index == picker.selected_row() ? selection : background);
        std::array<char, network_import::maximum_entry_name + 2U> label{};
        std::memcpy(label.data(), row.label.data(), row.label.size());
        std::size_t label_length = row.label.size();
        if (row.kind == network_import::PickerRowKind::directory &&
            label_length + 1U < label.size())
            label[label_length++] = '/';
        static_cast<void>(draw_text(this, 16, y, label.data(), label_length,
                                    row.kind == network_import::PickerRowKind::file
                                        ? accent : text, 1U));
    }
    return CALC_OK;
}

CalcResult Services::select_export_directory(const std::string_view location,
                                             std::array<char, 321U>& path,
                                             std::size_t& length) {
    network_export::FolderPicker picker;
    picker.begin();
    std::size_t previous_row{};
    for (;;) {
        const bool full = picker.awaiting_page();
        if (full) {
            std::array<network_import::Entry, network_export::picker_page_capacity> source{};
            std::size_t count{};
            bool more{};
            CalcResult result = read_exchange_page(picker.path().value(), picker.page_offset(),
                                                   source, count, more, true);
            if (result != CALC_OK) return result;
            std::array<network_export::DirectoryEntry,
                       network_export::picker_page_capacity> entries{};
            for (std::size_t index = 0U; index < count; ++index) {
                if (source[index].length > network_export::maximum_directory_name)
                    return CALC_ERROR_NO_SPACE;
                std::memcpy(entries[index].name.data(), source[index].name.data(),
                            source[index].length);
                entries[index].name[source[index].length] = '\0';
                entries[index].length = source[index].length;
            }
            result = picker.set_page(picker.page_offset(),
                                     std::span(entries.data(), count), more);
            if (result != CALC_OK) return result;
        }
        static_cast<void>(render_export_picker(location, picker, full, previous_row));
        previous_row = picker.selected_row();
        std::uint32_t key{};
        CalcResult result = modal_key(key);
        if (result != CALC_OK) return result;
        network_export::PickerResult action{};
        if (key == CALC_KEY_UP || key == CALC_KEY_LEFT) picker.move_previous();
        else if (key == CALC_KEY_DOWN || key == CALC_KEY_RIGHT) picker.move_next();
        else if (key == CALC_KEY_CONFIRM) action = picker.activate();
        else if (key == CALC_KEY_BACK) action = picker.back();
        else continue;
        if (action.result != CALC_OK && action.result != CALC_ERROR_WOULD_BLOCK)
            return action.result;
        if (action.action == network_export::PickerAction::cancelled)
            return CALC_ERROR_EXIT_REQUESTED;
        if (action.action == network_export::PickerAction::export_here) {
            const std::string_view selected = picker.path().value();
            if (selected.size() >= path.size()) return CALC_ERROR_NO_SPACE;
            std::memcpy(path.data(), selected.data(), selected.size());
            path[selected.size()] = '\0';
            length = selected.size();
            return CALC_OK;
        }
    }
}

CalcResult Services::select_import_file(const std::string_view location,
                                        std::array<char, 321U>& path,
                                        std::size_t& length) {
    network_import::FilePicker picker;
    picker.begin();
    std::size_t previous_row{};
    for (;;) {
        const bool full = picker.awaiting_page();
        if (full) {
            std::array<network_import::Entry, network_import::picker_page_capacity> entries{};
            std::size_t count{};
            bool more{};
            CalcResult result = read_exchange_page(picker.path().value(), picker.page_offset(),
                                                   entries, count, more, false);
            if (result != CALC_OK) return result;
            result = picker.set_page(picker.page_offset(),
                                     std::span(entries.data(), count), more);
            if (result != CALC_OK) return result;
        }
        static_cast<void>(render_import_picker(location, picker, full, previous_row));
        previous_row = picker.selected_row();
        std::uint32_t key{};
        CalcResult result = modal_key(key);
        if (result != CALC_OK) return result;
        network_import::PickerResult action{};
        if (key == CALC_KEY_UP || key == CALC_KEY_LEFT) picker.move_previous();
        else if (key == CALC_KEY_DOWN || key == CALC_KEY_RIGHT) picker.move_next();
        else if (key == CALC_KEY_CONFIRM) action = picker.activate();
        else if (key == CALC_KEY_BACK) action = picker.back();
        else continue;
        if (action.result != CALC_OK && action.result != CALC_ERROR_WOULD_BLOCK &&
            action.result != CALC_ERROR_INVALID_STATE)
            return action.result;
        if (action.action == network_import::PickerAction::cancelled)
            return CALC_ERROR_EXIT_REQUESTED;
        if (action.action == network_import::PickerAction::selected) {
            const std::string_view directory = picker.path().value();
            const std::size_t separator = directory.empty() ? 0U : 1U;
            if (directory.size() + separator + action.selected_name.size() >= path.size())
                return CALC_ERROR_NO_SPACE;
            std::memcpy(path.data(), directory.data(), directory.size());
            length = directory.size();
            if (separator != 0U) path[length++] = '/';
            std::memcpy(path.data() + static_cast<std::ptrdiff_t>(length),
                        action.selected_name.data(), action.selected_name.size());
            length += action.selected_name.size();
            path[length] = '\0';
            return CALC_OK;
        }
    }
}

CalcResult Services::request_export(void* context, const char* local_path,
                                    const std::size_t local_path_length,
                                    const char* proposed_filename,
                                    const std::size_t proposed_filename_length,
                                    CalcNetworkExportHandle* handle) {
    auto& owner = self(context);
    if (owner.exchange_ == nullptr) return CALC_ERROR_UNSUPPORTED;
    if (local_path == nullptr || proposed_filename == nullptr || handle == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;
    owner.collect_copy();
    if (owner.copy_running_ || owner.exchange_->status().state != network_export::State::idle)
        return CALC_ERROR_RESOURCE_BUSY;
    CalcResult result = owner.exchange_->validate_export_source(
        {local_path, local_path_length});
    if (result != CALC_OK) return result;
    ExchangeLocation location{};
    std::string_view location_name;
    result = owner.select_exchange_location("EXPORT FILE", location, location_name);
    if (result != CALC_OK) return result;
    result = owner.activate_exchange(location);
    if (result != CALC_OK) {
        static_cast<void>(owner.exchange_->reclaim());
        return result;
    }
    std::array<char, 321U> directory{};
    std::size_t directory_length{};
    result = owner.select_export_directory(location_name, directory, directory_length);
    if (result != CALC_OK) {
        static_cast<void>(owner.exchange_->reclaim());
        return result;
    }
    struct Preflight {
        DeviceExchange& service;
        std::string_view source, directory, filename;
    } preflight{*owner.exchange_, {local_path, local_path_length},
                {directory.data(), directory_length},
                {proposed_filename, proposed_filename_length}};
    result = owner.wait_for_exchange([](void* context, const std::atomic_bool& cancelled) {
        if (cancelled.load(std::memory_order_acquire))
            return static_cast<CalcResult>(CALC_ERROR_CANCELLED);
        auto& request = *static_cast<Preflight*>(context);
        return request.service.start_export(request.source, request.directory, request.filename);
    }, &preflight);
    if (result != CALC_OK) {
        static_cast<void>(owner.exchange_->reclaim());
        return result;
    }
    result = owner.start_copy();
    if (result != CALC_OK) {
        static_cast<void>(owner.exchange_->reclaim());
        return result;
    }
    *handle = 1U;
    return CALC_OK;
}

CalcResult Services::export_status(void* context, const CalcNetworkExportHandle handle,
                                   CalcNetworkExportStatus* status) {
    auto& owner = self(context);
    if (owner.exchange_ == nullptr) return CALC_ERROR_UNSUPPORTED;
    if (handle != 1U || status == nullptr || status->struct_size < sizeof(*status))
        return CALC_ERROR_INVALID_ARGUMENT;
    owner.collect_copy();
    auto current = owner.copy_running_ ? owner.exchange_->progress() : owner.exchange_->status();
    if (owner.copy_running_ && current.state >= network_export::State::completed) {
        current.state = network_export::State::publishing;
        current.result = CALC_ERROR_WOULD_BLOCK;
    }
    status->struct_size = static_cast<std::uint32_t>(sizeof(*status));
    status->state = static_cast<std::uint32_t>(current.state);
    status->result = current.result;
    status->reserved = 0U;
    status->bytes_transferred = current.bytes_transferred;
    status->bytes_total = current.bytes_total;
    return CALC_OK;
}

CalcResult Services::cancel_export(void* context, const CalcNetworkExportHandle handle) {
    auto& owner = self(context);
    if (owner.exchange_ == nullptr) return CALC_ERROR_UNSUPPORTED;
    if (handle != 1U) return CALC_ERROR_INVALID_ARGUMENT;
    owner.collect_copy();
    if (!owner.copy_running_) return CALC_ERROR_INVALID_STATE;
    owner.worker_->cancel();
    return CALC_OK;
}

CalcResult Services::release_export(void* context, const CalcNetworkExportHandle handle) {
    auto& owner = self(context);
    if (owner.exchange_ == nullptr) return CALC_ERROR_UNSUPPORTED;
    if (handle != 1U) return CALC_ERROR_INVALID_ARGUMENT;
    owner.collect_copy();
    if (owner.copy_running_) return CALC_ERROR_RESOURCE_BUSY;
    return owner.exchange_->release();
}

CalcResult Services::request_import(void* context, const char* local_directory,
                                    const std::size_t local_directory_length,
                                    CalcNetworkImportHandle* handle) {
    auto& owner = self(context);
    if (owner.exchange_ == nullptr) return CALC_ERROR_UNSUPPORTED;
    if (local_directory == nullptr || handle == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    owner.collect_copy();
    if (owner.copy_running_ || owner.exchange_->status().state != network_export::State::idle)
        return CALC_ERROR_RESOURCE_BUSY;
    CalcResult result = owner.exchange_->validate_import_directory(
        {local_directory, local_directory_length});
    if (result != CALC_OK) return result;
    ExchangeLocation location{};
    std::string_view location_name;
    result = owner.select_exchange_location("IMPORT FILE", location, location_name);
    if (result != CALC_OK) return result;
    result = owner.activate_exchange(location);
    if (result != CALC_OK) {
        static_cast<void>(owner.exchange_->reclaim());
        return result;
    }
    std::array<char, 321U> source{};
    std::size_t source_length{};
    result = owner.select_import_file(location_name, source, source_length);
    if (result != CALC_OK) {
        static_cast<void>(owner.exchange_->reclaim());
        return result;
    }
    struct Preflight {
        DeviceExchange& service;
        std::string_view source, directory;
    } preflight{*owner.exchange_, {source.data(), source_length},
                {local_directory, local_directory_length}};
    result = owner.wait_for_exchange([](void* context, const std::atomic_bool& cancelled) {
        if (cancelled.load(std::memory_order_acquire))
            return static_cast<CalcResult>(CALC_ERROR_CANCELLED);
        auto& request = *static_cast<Preflight*>(context);
        return request.service.start_import(request.source, request.directory);
    }, &preflight);
    if (result != CALC_OK) {
        static_cast<void>(owner.exchange_->reclaim());
        return result;
    }
    result = owner.start_copy();
    if (result != CALC_OK) {
        static_cast<void>(owner.exchange_->reclaim());
        return result;
    }
    *handle = 1U;
    return CALC_OK;
}

CalcResult Services::import_status(void* context, const CalcNetworkImportHandle handle,
                                   CalcNetworkImportStatus* status) {
    auto& owner = self(context);
    if (owner.exchange_ == nullptr) return CALC_ERROR_UNSUPPORTED;
    if (handle != 1U || status == nullptr || status->struct_size < sizeof(*status))
        return CALC_ERROR_INVALID_ARGUMENT;
    owner.collect_copy();
    auto current = owner.copy_running_ ? owner.exchange_->progress() : owner.exchange_->status();
    if (owner.copy_running_ && current.state >= network_export::State::completed) {
        current.state = network_export::State::publishing;
        current.result = CALC_ERROR_WOULD_BLOCK;
    }
    const std::string_view path = !owner.copy_running_ &&
                                  current.state == network_export::State::completed
        ? owner.exchange_->imported_path() : std::string_view{};
    status->struct_size = static_cast<std::uint32_t>(sizeof(*status));
    status->state = static_cast<std::uint32_t>(current.state);
    status->result = current.result;
    status->local_path_length = static_cast<std::uint32_t>(path.size());
    status->bytes_transferred = current.bytes_transferred;
    status->bytes_total = current.bytes_total;
    std::memset(status->local_path, 0, sizeof(status->local_path));
    if (!path.empty()) std::memcpy(status->local_path, path.data(), path.size());
    return CALC_OK;
}

CalcResult Services::cancel_import(void* context, const CalcNetworkImportHandle handle) {
    return cancel_export(context, handle);
}

CalcResult Services::release_import(void* context, const CalcNetworkImportHandle handle) {
    return release_export(context, handle);
}

CalcResult Services::capture_exit_shortcut() {
    keyboard_.handle_power_button();
    if (foreground_exit_.requested()) {
        return CALC_ERROR_EXIT_REQUESTED;
    }
    hal::KeyEvent raw{};
    if (!keyboard_.poll(raw) || raw.state == hal::KeyState::none) {
        return CALC_OK;
    }
    if (raw.state != hal::KeyState::pressed && raw.state != hal::KeyState::released) {
        queue_key_event(raw);
        return CALC_OK;
    }
    const std::uint32_t key = input::mapped_key(raw.code);
    const std::uint32_t event_type = raw.state == hal::KeyState::released
        ? CALC_INPUT_EVENT_KEY_UP : CALC_INPUT_EVENT_KEY_DOWN;
    if (foreground_exit_.consume(event_type, key)) {
        return foreground_exit_.yield_result();
    }
    queue_key_event(raw);
    return CALC_OK;
}

bool Services::next_key_event(hal::KeyEvent& event) {
    if (pending_key_count_ != 0U) {
        event = pending_key_events_[pending_key_head_];
        pending_key_events_[pending_key_head_] = {};
        pending_key_head_ = (pending_key_head_ + 1U) % pending_key_capacity;
        --pending_key_count_;
        return true;
    }
    return keyboard_.poll(event);
}

void Services::queue_key_event(const hal::KeyEvent& event) {
    if (pending_key_count_ == pending_key_capacity) {
        pending_key_head_ = (pending_key_head_ + 1U) % pending_key_capacity;
        --pending_key_count_;
    }
    const std::size_t tail = (pending_key_head_ + pending_key_count_) % pending_key_capacity;
    pending_key_events_[tail] = event;
    ++pending_key_count_;
}

}  // namespace calc::app
