#include <calc/cpp.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

constexpr std::string_view source_path = "conformance/network-export.bin";
volatile std::uint32_t initialized_marker = 0x4e455850U;

CalcResult poll_transfer_input(const CalcApi& api) {
    CalcInputEvent event{};
    event.struct_size = sizeof(event);
    const auto result = api.input->poll_event(api.input->context, &event);
    if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN &&
        event.key == CALC_KEY_BACK) return CALC_ERROR_EXIT_REQUESTED;
    return result == CALC_ERROR_WOULD_BLOCK ? static_cast<CalcResult>(CALC_OK) : result;
}

void trace(const CalcApi& api, std::string_view message) {
    api.core->log(api.core->context, CALC_LOG_INFO, message.data(), message.size());
}

CalcResult label(const CalcDisplayApi& display, const int y,
                 const std::string_view value, const CalcColor color) {
    return display.draw_text(display.context, 22, y, value.data(), value.size(), color, 2U);
}

std::string_view proposed_name(const std::uint64_t value, std::array<char, 40>& storage) {
    constexpr std::string_view prefix = "picoos-export-";
    constexpr std::string_view suffix = ".bin";
    std::size_t length{};
    for (const char character : prefix) storage[length++] = character;
    std::array<char, 20> reversed{};
    std::size_t digits{};
    std::uint64_t remaining = value;
    do {
        reversed[digits++] = static_cast<char>('0' + remaining % 10U);
        remaining /= 10U;
    } while (remaining != 0U);
    while (digits != 0U) storage[length++] = reversed[--digits];
    for (const char character : suffix) storage[length++] = character;
    return {storage.data(), length};
}

std::string_view import_directory(const std::uint64_t value,
                                  std::array<char, 48>& storage) {
    constexpr std::string_view prefix = "conformance/import-";
    std::size_t length{};
    for (const char character : prefix) storage[length++] = character;
    std::array<char, 20> reversed{};
    std::size_t digits{};
    std::uint64_t remaining = value;
    do {
        reversed[digits++] = static_cast<char>('0' + remaining % 10U);
        remaining /= 10U;
    } while (remaining != 0U);
    while (digits != 0U) storage[length++] = reversed[--digits];
    return {storage.data(), length};
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo* launch) {
    constexpr CalcCapability required = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
                                        CALC_CAPABILITY_FILES | CALC_CAPABILITY_NETWORK |
                                        CALC_CAPABILITY_NETWORK_IMPORT | CALC_CAPABILITY_INPUT;
    if (!calc::sdk::compatible(api, required, 19U) || launch == nullptr ||
        api->files == nullptr || api->display == nullptr || api->core == nullptr ||
        api->input == nullptr) {
        return CALC_ERROR_INCOMPATIBLE_ABI;
    }
    if (initialized_marker != 0x4e455850U) return CALC_ERROR_IO;
    initialized_marker = initialized_marker + 1U;

    const CalcFilesApi& files = *api->files;
    CalcResult result = files.make_directory(files.context, "conformance", 11U);
    if (result != CALC_OK && result != CALC_ERROR_ALREADY_EXISTS) return result;
    constexpr std::array<std::uint8_t, 16> payload{
        'P', 'i', 'c', 'O', 'S', ' ', 'e', 'x', 'p', 'o', 'r', 't', ' ', 'O', 'K', '\n'};
    result = files.replace(files.context, source_path.data(), source_path.size(),
                           payload.data(), payload.size());
    if (result != CALC_OK) return result;

    calc::sdk::NetworkExport exporter(api);
    std::array<char, 40> filename_storage{};
    const std::uint64_t stamp = api->core->monotonic_microseconds(api->core->context);
    const std::string_view filename = proposed_name(stamp, filename_storage);
    CalcNetworkExportHandle handle{};
    trace(*api, "network-files: export picker");
    result = exporter.request(source_path, filename, handle);
    if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
    if (result != CALC_OK) return result;

    CalcNetworkExportStatus status{};
    trace(*api, "network-files: export running");
    for (;;) {
        // Status/sleep alone do not service input or the foreground watchdog.
        // Keep Escape/F10 responsive even when a transfer takes many seconds.
        result = poll_transfer_input(*api);
        if (result != CALC_OK) {
            static_cast<void>(exporter.cancel(handle));
            return result == CALC_ERROR_EXIT_REQUESTED ? static_cast<CalcResult>(CALC_OK) : result;
        }
        result = exporter.status(handle, status);
        if (result != CALC_OK) return result;
        if (status.state == CALC_NETWORK_EXPORT_COMPLETED ||
            status.state == CALC_NETWORK_EXPORT_FAILED ||
            status.state == CALC_NETWORK_EXPORT_CANCELLED) {
            break;
        }
        api->core->sleep_milliseconds(api->core->context, 1U);
    }
    const CalcResult job_result = status.result;
    result = exporter.release(handle);
    if (result != CALC_OK) return result;
    if (job_result != CALC_OK || status.bytes_transferred != payload.size() ||
        status.bytes_total != payload.size()) {
        return job_result == CALC_OK ? static_cast<CalcResult>(CALC_ERROR_IO) : job_result;
    }
    trace(*api, "network-files: export complete");

    std::array<char, 48> import_directory_storage{};
    const std::string_view destination = import_directory(stamp, import_directory_storage);
    result = files.make_directory(files.context, destination.data(), destination.size());
    if (result != CALC_OK) return result;
    calc::sdk::NetworkImport importer(api);
    CalcNetworkImportHandle import_handle{};
    trace(*api, "network-files: import picker");
    result = importer.request(destination, import_handle);
    if (result == CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
    if (result != CALC_OK) return result;
    CalcNetworkImportStatus import_status{};
    trace(*api, "network-files: import running");
    for (;;) {
        result = poll_transfer_input(*api);
        if (result != CALC_OK) {
            static_cast<void>(importer.cancel(import_handle));
            return result == CALC_ERROR_EXIT_REQUESTED ? static_cast<CalcResult>(CALC_OK) : result;
        }
        result = importer.status(import_handle, import_status);
        if (result != CALC_OK) return result;
        if (import_status.state == CALC_NETWORK_IMPORT_COMPLETED ||
            import_status.state == CALC_NETWORK_IMPORT_FAILED ||
            import_status.state == CALC_NETWORK_IMPORT_CANCELLED)
            break;
        api->core->sleep_milliseconds(api->core->context, 1U);
    }
    const CalcResult import_result = import_status.result;
    const std::string_view imported_path(import_status.local_path,
                                         import_status.local_path_length);
    CalcFileInfo imported{};
    imported.struct_size = sizeof(imported);
    const bool imported_file = import_result == CALC_OK &&
        imported_path.starts_with(destination) &&
        files.stat(files.context, imported_path.data(), imported_path.size(), &imported) ==
            CALC_OK && (imported.flags & CALC_FILE_INFO_DIRECTORY) == 0U &&
        imported.size == import_status.bytes_total;
    result = importer.release(import_handle);
    if (result != CALC_OK) return result;
    if (!imported_file)
        return import_result == CALC_OK ? static_cast<CalcResult>(CALC_ERROR_IO)
                                       : import_result;
    trace(*api, "network-files: import complete");

    const CalcDisplayApi& display = *api->display;
    if ((result = display.clear(display.context, CALC_COLOR_RGB(8, 12, 22))) != CALC_OK ||
        (result = label(display, 72, "NETWORK FILES", CALC_COLOR_RGB(255, 112, 8))) != CALC_OK ||
        (result = label(display, 125, "EXPORT + IMPORT", 0x00ffffffU)) != CALC_OK ||
        (result = label(display, 178, "PASS", CALC_COLOR_RGB(70, 210, 120))) != CALC_OK) {
        return result;
    }
    return display.present(display.context);
}
