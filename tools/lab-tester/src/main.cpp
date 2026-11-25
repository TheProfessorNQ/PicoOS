#include <calc/lab_test_protocol.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commctrl.h>
#include <iphlpapi.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

constexpr wchar_t window_class_name[] = L"PicoOSLabTesterWindow";
constexpr wchar_t tester_version[] = L"0.3";
constexpr UINT message_log = WM_APP + 1U;
constexpr int id_com = 100;
constexpr int id_refresh = 101;
constexpr int id_connect = 102;
constexpr int id_ssid = 103;
constexpr int id_password = 104;
constexpr int id_mode = 105;
constexpr int id_target = 106;
constexpr int id_run = 107;
constexpr int id_cancel = 108;
constexpr int id_results = 109;
constexpr int id_log = 110;
constexpr std::uint16_t fake_port = 9100U;

std::wstring utf16(const std::string_view value) {
    if (value.empty()) return {};
    const int required = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                              value.data(), static_cast<int>(value.size()),
                                              nullptr, 0);
    if (required <= 0) return L"<invalid UTF-8>";
    std::wstring result(static_cast<std::size_t>(required), L'\0');
    static_cast<void>(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                          value.data(), static_cast<int>(value.size()),
                                          result.data(), required));
    return result;
}

std::string utf8(const std::wstring_view value) {
    if (value.empty()) return {};
    const int required = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                              value.data(), static_cast<int>(value.size()),
                                              nullptr, 0, nullptr, nullptr);
    if (required <= 0) return {};
    std::string result(static_cast<std::size_t>(required), '\0');
    static_cast<void>(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                          value.data(), static_cast<int>(value.size()),
                                          result.data(), required, nullptr, nullptr));
    return result;
}

std::wstring control_text(const HWND control) {
    const int length = GetWindowTextLengthW(control);
    std::wstring result(static_cast<std::size_t>(std::max(length, 0)) + 1U, L'\0');
    const int copied = GetWindowTextW(control, result.data(), static_cast<int>(result.size()));
    result.resize(static_cast<std::size_t>(std::max(copied, 0)));
    return result;
}

std::string hex_encode(const std::string_view value) {
    if (value.empty()) return "-";
    constexpr char digits[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(value.size() * 2U);
    for (const unsigned char byte : value) {
        encoded.push_back(digits[byte >> 4U]);
        encoded.push_back(digits[byte & 0x0fU]);
    }
    return encoded;
}

std::wstring clock_text() {
    SYSTEMTIME time{};
    GetLocalTime(&time);
    std::array<wchar_t, 32U> text{};
    static_cast<void>(swprintf_s(text.data(), text.size(), L"%04u-%02u-%02u %02u:%02u:%02u",
                                 time.wYear, time.wMonth, time.wDay,
                                 time.wHour, time.wMinute, time.wSecond));
    return text.data();
}

std::wstring windows_error_text(const DWORD error) {
    std::array<wchar_t, 256U> message{};
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, error, 0,
        message.data(), static_cast<DWORD>(message.size()), nullptr);
    std::wstring text = length == 0U ? L"Unknown error" : std::wstring(message.data(), length);
    while (!text.empty() && (text.back() == L'\r' || text.back() == L'\n' ||
                             text.back() == L' ' || text.back() == L'.'))
        text.pop_back();
    return text;
}

struct PortInfo {
    std::wstring name;
    bool usb{};
};

std::vector<PortInfo> com_ports() {
    std::vector<PortInfo> ports;
    HKEY key{};
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM", 0,
                      KEY_READ, &key) != ERROR_SUCCESS) return ports;
    for (DWORD index = 0U;; ++index) {
        std::array<wchar_t, 256U> name{};
        std::array<wchar_t, 256U> data{};
        DWORD name_size = static_cast<DWORD>(name.size());
        DWORD data_bytes = static_cast<DWORD>(data.size() * sizeof(wchar_t));
        DWORD type{};
        const LSTATUS result = RegEnumValueW(key, index, name.data(), &name_size, nullptr,
                                             &type, reinterpret_cast<BYTE*>(data.data()),
                                             &data_bytes);
        if (result == ERROR_NO_MORE_ITEMS) break;
        if (result == ERROR_SUCCESS && type == REG_SZ && data[0] != L'\0')
            ports.push_back({data.data(),
                             std::wstring_view(name.data()).find(L"USBSER") !=
                                 std::wstring_view::npos});
    }
    RegCloseKey(key);
    std::sort(ports.begin(), ports.end(), [](const PortInfo& left, const PortInfo& right) {
        if (left.usb != right.usb) return left.usb;
        return left.name < right.name;
    });
    ports.erase(std::unique(ports.begin(), ports.end(),
                            [](const PortInfo& left, const PortInfo& right) {
                                return left.name == right.name;
                            }),
                ports.end());
    return ports;
}

std::wstring local_ipv4() {
    // Ask the Windows route table which source address it would use for an
    // ordinary off-LAN IPv4 destination. No packet is sent. This avoids
    // selecting isolated instrument/virtual adapters such as a 10.0.0.1 CMM
    // interface that has no default route.
    SOCKADDR_INET destination{};
    destination.Ipv4.sin_family = AF_INET;
    static_cast<void>(InetPtonW(AF_INET, L"1.1.1.1",
                                &destination.Ipv4.sin_addr));
    MIB_IPFORWARD_ROW2 route{};
    SOCKADDR_INET source{};
    if (GetBestRoute2(nullptr, 0U, nullptr, &destination, 0U, &route, &source) ==
            NO_ERROR &&
        source.si_family == AF_INET && source.Ipv4.sin_addr.s_addr != INADDR_ANY) {
        std::array<wchar_t, INET_ADDRSTRLEN> text{};
        if (InetNtopW(AF_INET, &source.Ipv4.sin_addr, text.data(),
                      static_cast<DWORD>(text.size())) != nullptr)
            return text.data();
    }

    // Last-resort compatibility path when no default IPv4 route exists. This
    // may select a non-routed adapter, so the UI keeps the field editable.
    std::array<char, 256U> hostname{};
    if (gethostname(hostname.data(), static_cast<int>(hostname.size())) != 0)
        return L"127.0.0.1";
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* addresses{};
    if (getaddrinfo(hostname.data(), nullptr, &hints, &addresses) != 0)
        return L"127.0.0.1";
    std::wstring selected = L"127.0.0.1";
    for (const addrinfo* entry = addresses; entry != nullptr; entry = entry->ai_next) {
        const auto* address = reinterpret_cast<const sockaddr_in*>(entry->ai_addr);
        std::array<wchar_t, INET_ADDRSTRLEN> text{};
        if (InetNtopW(AF_INET, const_cast<IN_ADDR*>(&address->sin_addr),
                      text.data(), static_cast<DWORD>(text.size())) == nullptr) continue;
        if (std::wstring_view(text.data()) != L"127.0.0.1") {
            selected = text.data();
            break;
        }
    }
    freeaddrinfo(addresses);
    return selected;
}

class Application final {
public:
    int run(const HINSTANCE instance, const int show) {
        instance_ = instance;
        WSADATA winsock{};
        if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0) return 2;
        WNDCLASSW window_class{};
        window_class.lpfnWndProc = window_proc;
        window_class.hInstance = instance;
        window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        window_class.lpszClassName = window_class_name;
        if (RegisterClassW(&window_class) == 0) return 3;
        window_ = CreateWindowExW(0, window_class_name, L"PicoOS Lab Tester 0.3",
                                  WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                  900, 700, nullptr, nullptr, instance, this);
        if (window_ == nullptr) return 4;
        initialize_results();
        create_controls();
        refresh_ports();
        listener_thread_ = std::thread([this] { listener_loop(); });
        ShowWindow(window_, show);
        UpdateWindow(window_);
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            if (IsDialogMessageW(window_, &message) == FALSE) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        shutdown();
        WSACleanup();
        return static_cast<int>(message.wParam);
    }

private:
    static LRESULT CALLBACK window_proc(const HWND window, const UINT message,
                                        const WPARAM wparam, const LPARAM lparam) {
        Application* self = reinterpret_cast<Application*>(
            GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
            self = static_cast<Application*>(create->lpCreateParams);
            self->window_ = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        return self == nullptr ? DefWindowProcW(window, message, wparam, lparam)
                               : self->dispatch(message, wparam, lparam);
    }

    LRESULT dispatch(const UINT message, const WPARAM wparam, const LPARAM lparam) {
        switch (message) {
            case WM_COMMAND:
                command(LOWORD(wparam), HIWORD(wparam));
                return 0;
            case WM_SIZE:
                layout(LOWORD(lparam), HIWORD(lparam));
                return 0;
            case message_log: {
                auto* text = reinterpret_cast<std::wstring*>(lparam);
                if (text != nullptr) {
                    append_log(*text);
                    delete text;
                }
                return 0;
            }
            case WM_CLOSE:
                DestroyWindow(window_);
                return 0;
            case WM_DESTROY:
                window_ = nullptr;
                PostQuitMessage(0);
                return 0;
            default:
                return DefWindowProcW(window_, message, wparam, lparam);
        }
    }

    HWND make(const wchar_t* class_name, const wchar_t* text, const DWORD style,
              const int id) const {
        const bool is_static = std::wstring_view(class_name) == WC_STATICW;
        const HWND control = CreateWindowExW(
            std::wstring_view(class_name) == WC_EDITW ? WS_EX_CLIENTEDGE : 0,
            class_name, text,
            WS_CHILD | WS_VISIBLE | (is_static ? 0U : WS_TABSTOP) | style,
            0, 0, 10, 10, window_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        return control;
    }

    void create_controls() {
        font_ = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        title_ = make(WC_STATICW, L"Bare Pico 2 W — USB, Wi-Fi, TCP, SSH and Printing Tests",
                      SS_LEFT, 0);
        com_label_ = make(WC_STATICW, L"USB serial:", SS_LEFT, 0);
        com_ = make(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL, id_com);
        refresh_ = make(WC_BUTTONW, L"Refresh", BS_PUSHBUTTON, id_refresh);
        connect_ = make(WC_BUTTONW, L"Connect", BS_PUSHBUTTON, id_connect);
        ssid_label_ = make(WC_STATICW, L"Wi-Fi name:", SS_LEFT, 0);
        ssid_ = make(WC_EDITW, L"", ES_AUTOHSCROLL, id_ssid);
        password_label_ = make(WC_STATICW, L"Wi-Fi password:", SS_LEFT, 0);
        password_ = make(WC_EDITW, L"", ES_AUTOHSCROLL | ES_PASSWORD, id_password);
        mode_label_ = make(WC_STATICW, L"Test route:", SS_LEFT, 0);
        mode_ = make(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL, id_mode);
        constexpr std::array modes{
            L"Exact validation using this PC",
            L"Physical printer — direct PDF",
            L"Physical printer — PostScript",
            L"Physical printer — PCL 5e",
            L"Physical printer — plain text",
            L"SSH server — identification probe"};
        for (const wchar_t* item : modes)
            SendMessageW(mode_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item));
        SendMessageW(mode_, CB_SETCURSEL, 0, 0);
        target_label_ = make(WC_STATICW, L"Target IPv4 (port 9100):", SS_LEFT, 0);
        target_ = make(WC_EDITW, local_ipv4().c_str(), ES_AUTOHSCROLL, id_target);
        run_ = make(WC_BUTTONW, L"Run Tests", BS_DEFPUSHBUTTON, id_run);
        cancel_ = make(WC_BUTTONW, L"Cancel", BS_PUSHBUTTON, id_cancel);
        results_ = make(WC_BUTTONW, L"Open Results Folder", BS_PUSHBUTTON, id_results);
        status_ = make(WC_STATICW, L"Not connected", SS_LEFT, 0);
        log_ = make(WC_EDITW, L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY |
                                 WS_VSCROLL | WS_HSCROLL, id_log);
        append_log(L"Results file: " + results_file_.wstring());
        append_log(L"PicoOS Lab Tester " + std::wstring(tester_version) +
                   L" — overlapped USB serial transport.");
        append_log(L"Fake raw printer will listen on TCP port 9100 at " + local_ipv4());
        RECT client{};
        GetClientRect(window_, &client);
        layout(client.right, client.bottom);
    }

    void layout(const int width, const int height) const {
        if (title_ == nullptr) return;
        constexpr int margin = 16;
        constexpr int label_width = 155;
        constexpr int row_height = 28;
        int y = 14;
        MoveWindow(title_, margin, y, width - margin * 2, 28, TRUE);
        y += 38;
        MoveWindow(com_label_, margin, y + 5, label_width, 22, TRUE);
        MoveWindow(com_, margin + label_width, y, 180, 200, TRUE);
        MoveWindow(refresh_, margin + label_width + 188, y, 90, row_height, TRUE);
        MoveWindow(connect_, margin + label_width + 286, y, 100, row_height, TRUE);
        MoveWindow(status_, margin + label_width + 398, y + 5,
                   width - margin * 2 - label_width - 398, 22, TRUE);
        y += 36;
        MoveWindow(ssid_label_, margin, y + 5, label_width, 22, TRUE);
        MoveWindow(ssid_, margin + label_width, y, 280, row_height, TRUE);
        MoveWindow(password_label_, margin + label_width + 300, y + 5, 125, 22, TRUE);
        MoveWindow(password_, margin + label_width + 425, y,
                   width - margin * 2 - label_width - 425, row_height, TRUE);
        y += 36;
        MoveWindow(mode_label_, margin, y + 5, label_width, 22, TRUE);
        MoveWindow(mode_, margin + label_width, y, 290, 180, TRUE);
        MoveWindow(target_label_, margin + label_width + 310, y + 5, 180, 22, TRUE);
        MoveWindow(target_, margin + label_width + 490, y,
                   width - margin * 2 - label_width - 490, row_height, TRUE);
        y += 40;
        MoveWindow(run_, margin, y, 120, 32, TRUE);
        MoveWindow(cancel_, margin + 130, y, 100, 32, TRUE);
        MoveWindow(results_, margin + 240, y, 165, 32, TRUE);
        y += 44;
        MoveWindow(log_, margin, y, width - margin * 2,
                   std::max(40, height - y - margin), TRUE);
    }

    void command(const int id, const int notification) {
        if (id == id_refresh && notification == BN_CLICKED) refresh_ports();
        else if (id == id_connect && notification == BN_CLICKED) connect_serial();
        else if (id == id_run && notification == BN_CLICKED) run_tests();
        else if (id == id_cancel && notification == BN_CLICKED) send_serial("CANCEL\r\n");
        else if (id == id_results && notification == BN_CLICKED)
            static_cast<void>(ShellExecuteW(window_, L"open", results_directory_.c_str(),
                                            nullptr, nullptr, SW_SHOWNORMAL));
        else if (id == id_mode && notification == CBN_SELCHANGE) {
            const LRESULT selection = SendMessageW(mode_, CB_GETCURSEL, 0, 0);
            SetWindowTextW(target_label_, selection == 5
                                              ? L"Target IPv4 (port 22):"
                                              : L"Target IPv4 (port 9100):");
            const std::wstring local = local_ipv4();
            if (selection == 0)
                SetWindowTextW(target_, local.c_str());
            else if (control_text(target_) == local)
                SetWindowTextW(target_, L"");
        }
    }

    void refresh_ports() {
        const std::wstring previous = control_text(com_);
        SendMessageW(com_, CB_RESETCONTENT, 0, 0);
        const auto ports = com_ports();
        int selection = 0;
        for (std::size_t index = 0U; index < ports.size(); ++index) {
            SendMessageW(com_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(ports[index].name.c_str()));
            if (ports[index].name == previous) selection = static_cast<int>(index);
        }
        if (!ports.empty()) SendMessageW(com_, CB_SETCURSEL, selection, 0);
        append_log(L"Found " + std::to_wstring(ports.size()) + L" serial port(s).");
    }

    void connect_serial() {
        if (serial_ != INVALID_HANDLE_VALUE) {
            close_serial();
            SetWindowTextW(connect_, L"Connect");
            SetWindowTextW(status_, L"Not connected");
            return;
        }
        const std::wstring port = control_text(com_);
        if (port.empty()) {
            MessageBoxW(window_, L"No serial port is selected.", L"PicoOS Lab",
                        MB_OK | MB_ICONWARNING);
            return;
        }
        const std::wstring path = L"\\\\.\\" + port;
        serial_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                              OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
        if (serial_ == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            append_log(L"Could not open " + port + L". Windows error " +
                       std::to_wstring(error) + L" (" + windows_error_text(error) + L").");
            return;
        }
        DCB dcb{};
        dcb.DCBlength = sizeof(dcb);
        if (GetCommState(serial_, &dcb) == FALSE) {
            close_serial();
            append_log(L"Could not read serial settings.");
            return;
        }
        dcb.BaudRate = CBR_115200;
        dcb.ByteSize = 8U;
        dcb.Parity = NOPARITY;
        dcb.StopBits = ONESTOPBIT;
        dcb.fBinary = TRUE;
        dcb.fParity = FALSE;
        dcb.fOutxCtsFlow = FALSE;
        dcb.fOutxDsrFlow = FALSE;
        dcb.fDtrControl = DTR_CONTROL_ENABLE;
        dcb.fDsrSensitivity = FALSE;
        dcb.fOutX = FALSE;
        dcb.fInX = FALSE;
        dcb.fRtsControl = RTS_CONTROL_ENABLE;
        dcb.fAbortOnError = FALSE;
        if (SetCommState(serial_, &dcb) == FALSE) {
            const DWORD error = GetLastError();
            close_serial();
            append_log(L"Could not configure " + port + L". Windows error " +
                       std::to_wstring(error) + L" (" + windows_error_text(error) + L").");
            return;
        }
        COMMTIMEOUTS timeouts{};
        timeouts.ReadIntervalTimeout = MAXDWORD;
        timeouts.ReadTotalTimeoutConstant = 100U;
        timeouts.WriteTotalTimeoutConstant = 2'000U;
        if (SetCommTimeouts(serial_, &timeouts) == FALSE) {
            const DWORD error = GetLastError();
            close_serial();
            append_log(L"Could not configure USB timeouts. Windows error " +
                       std::to_wstring(error) + L" (" + windows_error_text(error) + L").");
            return;
        }
        static_cast<void>(SetupComm(serial_, 4'096U, 4'096U));
        static_cast<void>(PurgeComm(serial_, PURGE_RXABORT | PURGE_RXCLEAR |
                                            PURGE_TXABORT | PURGE_TXCLEAR));
        static_cast<void>(EscapeCommFunction(serial_, SETDTR));
        static_cast<void>(EscapeCommFunction(serial_, SETRTS));
        serial_stop_.store(false);
        serial_thread_ = std::thread([this] { serial_loop(); });
        SetWindowTextW(connect_, L"Disconnect");
        SetWindowTextW(status_, (L"Connected to " + port).c_str());
        append_log(L"Opened " + port + L"; requesting PicoOS Lab handshake.");
        send_serial("HELLO\r\n");
    }

    void close_serial() {
        serial_stop_.store(true);
        if (serial_ != INVALID_HANDLE_VALUE) CancelIoEx(serial_, nullptr);
        if (serial_thread_.joinable()) serial_thread_.join();
        std::scoped_lock lock(serial_mutex_);
        if (serial_ != INVALID_HANDLE_VALUE) {
            CloseHandle(serial_);
            serial_ = INVALID_HANDLE_VALUE;
        }
    }

    void serial_loop() {
        std::array<char, 512U> bytes{};
        std::string line;
        OVERLAPPED operation{};
        operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (operation.hEvent == nullptr) {
            post_log(L"Could not create the USB read event.");
            return;
        }
        while (!serial_stop_.load()) {
            ResetEvent(operation.hEvent);
            DWORD received{};
            BOOL complete = ReadFile(serial_, bytes.data(), static_cast<DWORD>(bytes.size()),
                                     &received, &operation);
            DWORD error = complete == FALSE ? GetLastError() : ERROR_SUCCESS;
            if (complete == FALSE && error == ERROR_IO_PENDING) {
                DWORD wait{};
                do {
                    wait = WaitForSingleObject(operation.hEvent, 250U);
                } while (wait == WAIT_TIMEOUT && !serial_stop_.load());
                if (wait == WAIT_OBJECT_0) {
                    complete = GetOverlappedResult(serial_, &operation, &received, FALSE);
                    if (complete == FALSE) error = GetLastError();
                } else {
                    static_cast<void>(CancelIoEx(serial_, &operation));
                    DWORD ignored{};
                    static_cast<void>(GetOverlappedResult(serial_, &operation, &ignored, TRUE));
                    error = wait == WAIT_FAILED ? GetLastError() : ERROR_OPERATION_ABORTED;
                }
            }
            if (complete == FALSE) {
                if (!serial_stop_.load() && error != ERROR_OPERATION_ABORTED)
                    post_log(L"USB read failed. Windows error " +
                             std::to_wstring(error) + L" (" +
                             windows_error_text(error) + L").");
                break;
            }
            for (DWORD index = 0U; index < received; ++index) {
                const char value = bytes[index];
                if (value == '\r') continue;
                if (value == '\n') {
                    if (!line.empty()) post_log(L"PICO  " + utf16(line));
                    line.clear();
                } else if (line.size() < 1024U) {
                    line.push_back(value);
                }
            }
        }
        CancelIoEx(serial_, &operation);
        CloseHandle(operation.hEvent);
    }

    void send_serial(const std::string_view text) {
        std::scoped_lock lock(serial_mutex_);
        if (serial_ == INVALID_HANDLE_VALUE) return;
        OVERLAPPED operation{};
        operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (operation.hEvent == nullptr) {
            post_log(L"Could not create the USB write event.");
            return;
        }
        DWORD written{};
        BOOL complete = WriteFile(serial_, text.data(), static_cast<DWORD>(text.size()),
                                  &written, &operation);
        DWORD error = complete == FALSE ? GetLastError() : ERROR_SUCCESS;
        if (complete == FALSE && error == ERROR_IO_PENDING) {
            const DWORD wait = WaitForSingleObject(operation.hEvent, 2'500U);
            if (wait == WAIT_OBJECT_0) {
                complete = GetOverlappedResult(serial_, &operation, &written, FALSE);
                if (complete == FALSE) error = GetLastError();
            } else {
                static_cast<void>(CancelIoEx(serial_, &operation));
                DWORD ignored{};
                static_cast<void>(GetOverlappedResult(serial_, &operation, &ignored, TRUE));
                error = wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError();
            }
        }
        CloseHandle(operation.hEvent);
        if (complete == FALSE || written != text.size()) {
            post_log(L"USB write failed: requested " + std::to_wstring(text.size()) +
                     L" bytes, wrote " + std::to_wstring(written) +
                     L". Windows error " + std::to_wstring(error) + L" (" +
                     windows_error_text(error) + L").");
        }
    }

    void run_tests() {
        if (serial_ == INVALID_HANDLE_VALUE) {
            MessageBoxW(window_, L"Connect to the PicoOS Lab serial port first.",
                        L"PicoOS Lab", MB_OK | MB_ICONWARNING);
            return;
        }
        const std::string ssid = utf8(control_text(ssid_));
        const std::string password = utf8(control_text(password_));
        const std::string target = utf8(control_text(target_));
        if (ssid.empty() || ssid.size() > calc::lab::maximum_ssid_bytes ||
            password.size() > calc::lab::maximum_password_bytes) {
            MessageBoxW(window_, L"Enter a Wi-Fi name up to 32 bytes and a password up to 63 bytes.",
                        L"PicoOS Lab", MB_OK | MB_ICONWARNING);
            return;
        }
        IN_ADDR parsed{};
        if (InetPtonA(AF_INET, target.c_str(), &parsed) != 1) {
            MessageBoxW(window_, L"Enter a numeric IPv4 address for the target.",
                        L"PicoOS Lab", MB_OK | MB_ICONWARNING);
            return;
        }
        const LRESULT selection = SendMessageW(mode_, CB_GETCURSEL, 0, 0);
        constexpr std::array<std::string_view, 6U> modes{
            "fake", "pdf", "ps", "pcl", "text", "ssh"};
        if (selection < 0 || static_cast<std::size_t>(selection) >= modes.size()) return;
        if (selection > 0 && selection < 5 &&
            MessageBoxW(window_,
                        L"This will send one page directly to the selected printer on TCP port 9100. Continue?",
                        L"Physical printer test", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return;
        const std::string command = "CONFIG " + hex_encode(ssid) + " " +
            hex_encode(password) + " " + target + " " +
            std::string(modes[static_cast<std::size_t>(selection)]) + "\r\nRUN\r\n";
        const wchar_t* port = selection == 5 ? L":22" : L":9100";
        append_log(L"Starting " + control_text(mode_) + L" at " + control_text(target_) +
                   port + L". Wi-Fi credentials are not logged or saved.");
        send_serial(command);
    }

    void listener_loop() {
        listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listener_ == INVALID_SOCKET) {
            post_log(L"Fake printer could not create a socket.");
            return;
        }
        BOOL reuse = TRUE;
        static_cast<void>(setsockopt(listener_, SOL_SOCKET, SO_REUSEADDR,
                                     reinterpret_cast<const char*>(&reuse), sizeof(reuse)));
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_port = htons(fake_port);
        if (bind(listener_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 ||
            listen(listener_, 2) != 0) {
            post_log(L"Fake printer could not listen on port 9100. Another program may own it.");
            closesocket(listener_);
            listener_ = INVALID_SOCKET;
            return;
        }
        post_log(L"Fake printer is listening on TCP port 9100.");
        while (!listener_stop_.load()) {
            fd_set readable{};
            FD_ZERO(&readable);
            FD_SET(listener_, &readable);
            timeval timeout{};
            timeout.tv_usec = 200'000;
            const int selected = select(0, &readable, nullptr, nullptr, &timeout);
            if (selected <= 0) continue;
            const SOCKET peer = accept(listener_, nullptr, nullptr);
            if (peer == INVALID_SOCKET) continue;
            const DWORD receive_timeout_ms = 1'000U;
            static_cast<void>(setsockopt(
                peer, SOL_SOCKET, SO_RCVTIMEO,
                reinterpret_cast<const char*>(&receive_timeout_ms),
                sizeof(receive_timeout_ms)));
            std::uint64_t total{};
            std::uint32_t crc = 0xffff'ffffU;
            std::array<std::uint8_t, 4096U> buffer{};
            for (;;) {
                const int count = recv(peer, reinterpret_cast<char*>(buffer.data()),
                                       static_cast<int>(buffer.size()), 0);
                if (count == SOCKET_ERROR && WSAGetLastError() == WSAETIMEDOUT &&
                    !listener_stop_.load()) continue;
                if (count <= 0) break;
                total += static_cast<std::uint32_t>(count);
                crc = calc::lab::crc32_update(
                    crc, std::span<const std::uint8_t>(buffer.data(),
                                                       static_cast<std::size_t>(count)));
            }
            closesocket(peer);
            crc = ~crc;
            bool valid{};
            if (total == 4U * 1024U || total == 256U * 1024U || total == 16U * 1024U)
                valid = crc == calc::lab::pattern_crc32(static_cast<std::uint32_t>(total));
            std::array<wchar_t, 160U> result{};
            static_cast<void>(swprintf_s(result.data(), result.size(),
                L"FAKE PRINTER  %s  bytes=%llu crc=%08lX",
                valid ? L"PASS" : L"FAIL", static_cast<unsigned long long>(total),
                static_cast<unsigned long>(crc)));
            post_log(result.data());
        }
        closesocket(listener_);
        listener_ = INVALID_SOCKET;
    }

    void initialize_results() {
        std::array<wchar_t, 512U> local{};
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local.data(),
                                                      static_cast<DWORD>(local.size()));
        results_directory_ = length == 0U || length >= local.size()
                                 ? std::filesystem::current_path() / "PicoOS Lab Results"
                                 : std::filesystem::path(local.data()) / "PicoOS Lab" / "Results";
        std::error_code error;
        std::filesystem::create_directories(results_directory_, error);
        SYSTEMTIME time{};
        GetLocalTime(&time);
        std::array<wchar_t, 80U> name{};
        static_cast<void>(swprintf_s(name.data(), name.size(),
            L"picoos-lab-%04u%02u%02u-%02u%02u%02u.txt", time.wYear, time.wMonth,
            time.wDay, time.wHour, time.wMinute, time.wSecond));
        results_file_ = results_directory_ / name.data();
    }

    void append_log(const std::wstring_view message) {
        if (log_ != nullptr) {
            const std::wstring line = clock_text() + L"  " + std::wstring(message) + L"\r\n";
            const int length = GetWindowTextLengthW(log_);
            SendMessageW(log_, EM_SETSEL, length, length);
            SendMessageW(log_, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(line.c_str()));
            SendMessageW(log_, EM_SCROLLCARET, 0, 0);
            const HANDLE file = CreateFileW(results_file_.c_str(), FILE_APPEND_DATA,
                                             FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                                             FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file != INVALID_HANDLE_VALUE) {
                const std::string encoded = utf8(line);
                DWORD written{};
                static_cast<void>(WriteFile(file, encoded.data(),
                                            static_cast<DWORD>(encoded.size()),
                                            &written, nullptr));
                CloseHandle(file);
            }
        }
    }

    void post_log(const std::wstring_view message) const {
        const HWND target = window_;
        if (target == nullptr) return;
        auto* copy = new std::wstring(message);
        if (PostMessageW(target, message_log, 0,
                         reinterpret_cast<LPARAM>(copy)) == FALSE) delete copy;
    }

    void shutdown() {
        close_serial();
        listener_stop_.store(true);
        if (listener_thread_.joinable()) listener_thread_.join();
        if (font_ != nullptr) DeleteObject(font_);
    }

    HINSTANCE instance_{};
    HWND window_{};
    HFONT font_{};
    HWND title_{};
    HWND com_label_{};
    HWND com_{};
    HWND refresh_{};
    HWND connect_{};
    HWND ssid_label_{};
    HWND ssid_{};
    HWND password_label_{};
    HWND password_{};
    HWND mode_label_{};
    HWND mode_{};
    HWND target_label_{};
    HWND target_{};
    HWND run_{};
    HWND cancel_{};
    HWND results_{};
    HWND status_{};
    HWND log_{};
    std::filesystem::path results_directory_;
    std::filesystem::path results_file_;
    HANDLE serial_{INVALID_HANDLE_VALUE};
    std::atomic<bool> serial_stop_{};
    std::thread serial_thread_;
    std::mutex serial_mutex_;
    SOCKET listener_{INVALID_SOCKET};
    std::atomic<bool> listener_stop_{};
    std::thread listener_thread_;
};

}  // namespace

int WINAPI wWinMain(const HINSTANCE instance, HINSTANCE, PWSTR, const int show) {
    Application application;
    return application.run(instance, show);
}
