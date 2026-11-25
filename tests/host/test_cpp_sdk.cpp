#include <calc/cpp.hpp>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {

struct DisplayState {
    unsigned clears{};
    unsigned rectangles{};
    unsigned presents{};
    std::string text;
};

struct ExportState {
    unsigned requests{};
    unsigned statuses{};
    unsigned cancellations{};
    unsigned releases{};
};

struct ImportState {
    unsigned requests{};
    unsigned statuses{};
    unsigned cancellations{};
    unsigned releases{};
};

struct TcpState {
    unsigned opens{};
    unsigned statuses{};
    unsigned writes{};
    unsigned reads{};
    unsigned closes{};
};

struct RandomState {
    unsigned fills{};
};

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

CalcResult clear(void* context, CalcColor) {
    ++static_cast<DisplayState*>(context)->clears;
    return CALC_OK;
}

CalcResult rectangle(void* context, std::int32_t, std::int32_t, std::uint32_t,
                     std::uint32_t, CalcColor) {
    ++static_cast<DisplayState*>(context)->rectangles;
    return CALC_OK;
}

CalcResult text(void* context, std::int32_t, std::int32_t, const char* value,
                std::size_t length, CalcColor, std::uint32_t) {
    static_cast<DisplayState*>(context)->text.assign(value, length);
    return CALC_OK;
}

CalcResult present(void* context) {
    ++static_cast<DisplayState*>(context)->presents;
    return CALC_OK;
}

CalcResult indexed4(void* context, std::int32_t, std::int32_t, std::uint32_t,
                    std::uint32_t, const CalcColor*, std::size_t, const std::uint8_t*,
                    std::size_t, std::int32_t) {
    ++static_cast<DisplayState*>(context)->rectangles;
    return CALC_OK;
}

CalcResult request_export(void* context, const char*, std::size_t, const char*, std::size_t,
                          CalcNetworkExportHandle* handle) {
    ++static_cast<ExportState*>(context)->requests;
    *handle = 42U;
    return CALC_OK;
}

CalcResult export_status(void* context, CalcNetworkExportHandle,
                         CalcNetworkExportStatus* status) {
    ++static_cast<ExportState*>(context)->statuses;
    *status = {sizeof(CalcNetworkExportStatus), CALC_NETWORK_EXPORT_COMPLETED,
               CALC_OK, 0U, 8U, 8U};
    return CALC_OK;
}

CalcResult cancel_export(void* context, CalcNetworkExportHandle) {
    ++static_cast<ExportState*>(context)->cancellations;
    return CALC_OK;
}

CalcResult release_export(void* context, CalcNetworkExportHandle) {
    ++static_cast<ExportState*>(context)->releases;
    return CALC_OK;
}

CalcResult request_import(void* context, const char*, std::size_t,
                          CalcNetworkImportHandle* handle) {
    ++static_cast<ImportState*>(context)->requests;
    *handle = 43U;
    return CALC_OK;
}

CalcResult import_status(void* context, CalcNetworkImportHandle,
                         CalcNetworkImportStatus* status) {
    ++static_cast<ImportState*>(context)->statuses;
    *status = {};
    status->struct_size = sizeof(*status);
    status->state = CALC_NETWORK_IMPORT_COMPLETED;
    status->result = CALC_OK;
    status->bytes_transferred = 7U;
    status->bytes_total = 7U;
    constexpr char path[] = "inbox/a.txt";
    std::copy_n(path, sizeof(path), status->local_path);
    status->local_path_length = sizeof(path) - 1U;
    return CALC_OK;
}

CalcResult cancel_import(void* context, CalcNetworkImportHandle) {
    ++static_cast<ImportState*>(context)->cancellations;
    return CALC_OK;
}

CalcResult release_import(void* context, CalcNetworkImportHandle) {
    ++static_cast<ImportState*>(context)->releases;
    return CALC_OK;
}

CalcResult open_tcp(void* context, const CalcTcpStreamOpenRequest*,
                    CalcTcpStreamHandle* handle) {
    ++static_cast<TcpState*>(context)->opens;
    *handle = 77U;
    return CALC_OK;
}

CalcResult tcp_status(void* context, CalcTcpStreamHandle,
                      CalcTcpStreamStatus* status) {
    ++static_cast<TcpState*>(context)->statuses;
    *status = {sizeof(CalcTcpStreamStatus), CALC_TCP_STREAM_CONNECTED,
               CALC_OK, 0U, 3U, 2U};
    return CALC_OK;
}

CalcResult write_tcp(void* context, CalcTcpStreamHandle, const void*,
                     const std::size_t size, std::size_t* written) {
    ++static_cast<TcpState*>(context)->writes;
    *written = size;
    return CALC_OK;
}

CalcResult read_tcp(void* context, CalcTcpStreamHandle, void* destination,
                    const std::size_t capacity, std::size_t* received) {
    ++static_cast<TcpState*>(context)->reads;
    if (capacity < 2U) return CALC_ERROR_NO_SPACE;
    static_cast<std::uint8_t*>(destination)[0] = 'O';
    static_cast<std::uint8_t*>(destination)[1] = 'K';
    *received = 2U;
    return CALC_OK;
}

CalcResult close_tcp(void* context, CalcTcpStreamHandle) {
    ++static_cast<TcpState*>(context)->closes;
    return CALC_OK;
}

CalcResult fill_random(void* context, void* destination, const std::size_t size) {
    ++static_cast<RandomState*>(context)->fills;
    auto* bytes = static_cast<std::uint8_t*>(destination);
    for (std::size_t index = 0U; index < size; ++index)
        bytes[index] = static_cast<std::uint8_t>(0xa0U + index);
    return CALC_OK;
}

}  // namespace

int main() {
    DisplayState state{};
    CalcDisplayApi display{sizeof(CalcDisplayApi), &state, 320U, 320U,
                           clear, rectangle, text, present, indexed4};
    calc::sdk::Canvas canvas(&display);
    require(canvas.valid() && canvas.width() == 320U && canvas.height() == 320U,
            "canvas validates and reports dimensions");
    require(canvas.clear(0U) == CALC_OK &&
                canvas.rectangle(1, 2, 3U, 4U, 0U) == CALC_OK &&
                canvas.text(4, 5, "hello", 0U) == CALC_OK &&
                canvas.present() == CALC_OK && state.clears == 1U &&
                state.rectangles == 1U && state.presents == 1U && state.text == "hello",
            "canvas forwards operations");
    constexpr std::array<CalcColor, 2> palette{0U, 0x00ffffffU};
    constexpr std::array<std::uint8_t, 2> pixels{0x01U, 0x10U};
    require(canvas.indexed4(0, 0, 2U, 2U, palette, pixels, 0) == CALC_OK &&
                state.rectangles == 2U,
            "indexed sprite forwards operation");

    calc::sdk::TextBuffer<5> editor;
    require(editor.assign("ab") && editor.text() == "ab", "text assignment");
    CalcInputEvent event{sizeof(CalcInputEvent), CALC_INPUT_EVENT_TEXT,
                         CALC_KEY_NONE, 0U, 'c', 0U};
    require(editor.handle(event) == calc::sdk::EditAction::changed && editor.text() == "abc",
            "text event appends");
    event = {sizeof(CalcInputEvent), CALC_INPUT_EVENT_KEY_DOWN,
             CALC_KEY_BACKSPACE, 0U, 0U, 0U};
    require(editor.handle(event) == calc::sdk::EditAction::changed && editor.text() == "ab",
            "backspace removes one character");
    editor.clear();
    require(editor.handle(event) == calc::sdk::EditAction::ignored,
            "backspace on empty editor remains editing-only");
    event.key = CALC_KEY_BACK;
    require(editor.handle(event) == calc::sdk::EditAction::cancelled,
            "escape navigation cancels the editor");
    event.key = CALC_KEY_CONFIRM;
    require(editor.handle(event) == calc::sdk::EditAction::accepted, "confirm accepts");

    CalcApi api{};
    api.struct_size = sizeof(api);
    api.abi_version = CALC_ABI_VERSION;
    api.capabilities = CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY;
    require(calc::sdk::compatible(&api, CALC_CAPABILITY_DISPLAY), "compatible API accepted");
    require(!calc::sdk::compatible(&api, CALC_CAPABILITY_FILES), "missing capability rejected");
    api.abi_version = (CALC_ABI_VERSION_MAJOR << 16U) | 6U;
    api.struct_size = static_cast<std::uint32_t>(
        offsetof(CalcApi, capabilities) + sizeof(api.capabilities));
    require(calc::sdk::compatible(&api, CALC_CAPABILITY_DISPLAY, 6U),
            "app may require an older compatible minor and shorter table");
    require(!calc::sdk::compatible(&api, CALC_CAPABILITY_DISPLAY),
            "default helper still requires the current minor");
    api.capabilities |= CALC_CAPABILITY_SHARED_FILES;
    require(!calc::sdk::compatible(&api, CALC_CAPABILITY_SHARED_FILES, 6U),
            "appended service pointer must fit inside the supplied table");
    api.capabilities |= CALC_CAPABILITY_NETWORK;
    require(!calc::sdk::compatible(&api, CALC_CAPABILITY_SHARED_FILES | CALC_CAPABILITY_NETWORK, 6U),
            "network flag must not lower the required size for a later service");

    ExportState export_state{};
    CalcNetworkExportApi export_api{sizeof(CalcNetworkExportApi), &export_state,
                                    request_export, export_status,
                                    cancel_export, release_export};
    api.struct_size = sizeof(api);
    api.abi_version = CALC_ABI_VERSION;
    api.capabilities |= CALC_CAPABILITY_NETWORK;
    api.network = &export_api;
    calc::sdk::NetworkExport exporter(&api);
    CalcNetworkExportHandle handle{};
    CalcNetworkExportStatus export_progress{};
    require(exporter.valid() &&
                exporter.request("reports/result.bin", "result.bin", handle) == CALC_OK &&
                handle == 42U && exporter.status(handle, export_progress) == CALC_OK &&
                export_progress.state == CALC_NETWORK_EXPORT_COMPLETED &&
                exporter.cancel(handle) == CALC_OK && exporter.release(handle) == CALC_OK &&
                export_state.requests == 1U && export_state.statuses == 1U &&
                export_state.cancellations == 1U && export_state.releases == 1U,
            "network export wrapper forwards the provisional ABI 0.9 service");

    ImportState import_state{};
    CalcNetworkImportApi import_api{sizeof(CalcNetworkImportApi), &import_state,
                                    request_import, import_status,
                                    cancel_import, release_import};
    api.capabilities |= CALC_CAPABILITY_NETWORK_IMPORT;
    api.network_import = &import_api;
    calc::sdk::NetworkImport importer(&api);
    CalcNetworkImportHandle import_handle{};
    CalcNetworkImportStatus import_progress{};
    require(importer.valid() && importer.request("inbox", import_handle) == CALC_OK &&
                import_handle == 43U && importer.status(import_handle, import_progress) == CALC_OK &&
                import_progress.state == CALC_NETWORK_IMPORT_COMPLETED &&
                std::string_view(import_progress.local_path,
                                 import_progress.local_path_length) == "inbox/a.txt" &&
                importer.cancel(import_handle) == CALC_OK &&
                importer.release(import_handle) == CALC_OK &&
                import_state.requests == 1U && import_state.statuses == 1U &&
                import_state.cancellations == 1U && import_state.releases == 1U,
            "network import wrapper forwards the provisional ABI 0.19 service");

    TcpState tcp_state{};
    CalcTcpStreamApi tcp_api{sizeof(CalcTcpStreamApi), &tcp_state, open_tcp,
                             tcp_status, write_tcp, read_tcp, close_tcp};
    api.capabilities |= CALC_CAPABILITY_TCP_STREAM;
    api.tcp_stream = &tcp_api;
    calc::sdk::TcpStream tcp(&api);
    CalcTcpStreamOpenRequest open_request{};
    open_request.struct_size = sizeof(open_request);
    open_request.ipv4_address[0] = 127U;
    open_request.ipv4_address[3] = 1U;
    open_request.port = 7U;
    open_request.timeout_milliseconds = 1'000U;
    CalcTcpStreamHandle tcp_handle{};
    CalcTcpStreamStatus tcp_progress{};
    const std::array<std::uint8_t, 3U> outgoing{'S', 'R', '\r'};
    std::array<std::uint8_t, 4U> incoming{};
    std::size_t transferred{};
    require(tcp.valid() && tcp.open(open_request, tcp_handle) == CALC_OK &&
                tcp_handle == 77U && tcp.status(tcp_handle, tcp_progress) == CALC_OK &&
                tcp_progress.state == CALC_TCP_STREAM_CONNECTED &&
                tcp.write(tcp_handle, outgoing, transferred) == CALC_OK && transferred == 3U &&
                tcp.read(tcp_handle, incoming, transferred) == CALC_OK && transferred == 2U &&
                incoming[0] == 'O' && incoming[1] == 'K' &&
                tcp.close(tcp_handle) == CALC_OK && tcp_state.opens == 1U &&
                tcp_state.statuses == 1U && tcp_state.writes == 1U &&
                tcp_state.reads == 1U && tcp_state.closes == 1U,
            "TCP stream wrapper forwards the provisional ABI 0.12 service");
    RandomState random_state{};
    CalcSecureRandomApi random_api{sizeof(CalcSecureRandomApi), &random_state,
                                   fill_random};
    api.capabilities |= CALC_CAPABILITY_SECURE_RANDOM;
    api.secure_random = &random_api;
    calc::sdk::SecureRandom random(&api);
    std::array<std::uint8_t, 32U> random_bytes{};
    require(random.valid() && random.fill(random_bytes) == CALC_OK &&
                random_bytes[0] == 0xa0U && random_bytes[31] == 0xbfU &&
                random_state.fills == 1U,
            "secure-random wrapper forwards the provisional ABI 0.20 service");
    std::cout << "C++ SDK helper tests passed\n";
    return 0;
}
