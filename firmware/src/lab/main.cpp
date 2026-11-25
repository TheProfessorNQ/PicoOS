#include <calc/lab_test_protocol.hpp>
#include <calc/print_renderer.hpp>
#include <picoos/stm32/self_test.hpp>

#include "hal/secure_random.hpp"
#include "app/wifi_tcp_stream.hpp"
#if defined(PICOOS_LAB_SSH)
#include "lab/mbedtls_entropy_bridge.hpp"
#include "lab/ssh_probe.hpp"
#endif

#include <pico/cyw43_arch.h>
#include <pico/stdlib.h>

#include <lwip/ip4_addr.h>
#include <lwip/pbuf.h>
#include <lwip/tcp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string_view>

namespace {

constexpr std::uint16_t raw_print_port = 9100U;
constexpr std::uint16_t ssh_port = 22U;
constexpr std::uint32_t connect_timeout_ms = 15'000U;
constexpr std::uint32_t transfer_timeout_ms = 30'000U;
constexpr std::uint32_t fake_small_bytes = 4U * 1024U;
constexpr std::uint32_t fake_large_bytes = 256U * 1024U;
constexpr std::uint32_t fake_reconnect_bytes = 16U * 1024U;

enum class Mode {
    fake,
    pdf,
    postscript,
    pcl5e,
    plain_text,
    ssh_banner,
    ssh_api,
#if defined(PICOOS_LAB_SSH)
    ssh_authenticated,
#endif
};

struct Configuration {
    std::array<char, calc::lab::maximum_ssid_bytes + 1U> ssid{};
    std::array<char, calc::lab::maximum_password_bytes + 1U> password{};
    std::array<char, 16U> target{};
    std::array<char, calc::lab::maximum_ssh_username_bytes + 1U> ssh_username{};
    std::array<char, calc::lab::maximum_ssh_password_bytes + 1U> ssh_password{};
    std::size_t ssid_size{};
    std::size_t password_size{};
    std::size_t ssh_username_size{};
    std::size_t ssh_password_size{};
    Mode mode{Mode::fake};
    bool valid{};
};

Configuration configuration;
std::array<char, calc::lab::maximum_command_bytes + 1U> command_buffer{};
std::size_t command_size{};
std::atomic<bool> cancel_requested{};

template <typename Value, std::size_t Size>
void secure_wipe(std::array<Value, Size>& values) {
    volatile Value* bytes = values.data();
    for (std::size_t index = 0U; index < values.size(); ++index) bytes[index] = {};
}

#if defined(PICOOS_LAB_SSH)
void forget_ssh_password() {
    secure_wipe(configuration.ssh_password);
    configuration.ssh_password_size = 0U;
}
#endif

class ConfigurationSecretWiper final {
public:
    explicit ConfigurationSecretWiper(Configuration& value) : value_(value) {}
    ~ConfigurationSecretWiper() {
        secure_wipe(value_.password);
        secure_wipe(value_.ssh_password);
    }

    ConfigurationSecretWiper(const ConfigurationSecretWiper&) = delete;
    ConfigurationSecretWiper& operator=(const ConfigurationSecretWiper&) = delete;

private:
    Configuration& value_;
};
calc::hal::SecureRandom secure_random;

bool lab_wifi_ready(void*) {
    return cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
}

calc::app::WifiTcpStreamBackend wifi_tcp_stream(true, nullptr, lab_wifi_ready);

void emit(const char* phase, const char* state, const char* detail = nullptr) {
    if (detail == nullptr)
        std::printf("PICOOS-LAB|%lu|%s|%s\r\n",
                    static_cast<unsigned long>(calc::lab::protocol_version), phase, state);
    else
        std::printf("PICOOS-LAB|%lu|%s|%s|%s\r\n",
                    static_cast<unsigned long>(calc::lab::protocol_version), phase, state,
                    detail);
    stdio_flush();
}

bool poll_line(std::string_view& line) {
    for (;;) {
        const int value = getchar_timeout_us(0U);
        if (value == PICO_ERROR_TIMEOUT) return false;
        const char character = static_cast<char>(value);
        if (character == '\r') continue;
        if (character == '\n') {
            command_buffer[command_size] = '\0';
            line = {command_buffer.data(), command_size};
            command_size = 0U;
            return true;
        }
        if (command_size < calc::lab::maximum_command_bytes)
            command_buffer[command_size++] = character;
        else
            command_size = 0U;
    }
}

bool cancelled() {
    std::string_view line;
    while (poll_line(line)) {
        const bool is_cancel = line == "CANCEL";
        secure_wipe(command_buffer);
        if (is_cancel) cancel_requested.store(true, std::memory_order_relaxed);
    }
    return cancel_requested.load(std::memory_order_relaxed);
}

std::string_view take_token(std::string_view& input) {
    while (!input.empty() && input.front() == ' ') input.remove_prefix(1U);
    const std::size_t separator = input.find(' ');
    const std::string_view token = input.substr(0U, separator);
    if (separator == std::string_view::npos)
        input = {};
    else
        input.remove_prefix(separator + 1U);
    return token;
}

bool parse_mode(const std::string_view text, Mode& mode) {
    if (text == "fake") mode = Mode::fake;
    else if (text == "pdf") mode = Mode::pdf;
    else if (text == "ps") mode = Mode::postscript;
    else if (text == "pcl") mode = Mode::pcl5e;
    else if (text == "text") mode = Mode::plain_text;
    else if (text == "ssh") mode = Mode::ssh_banner;
    else if (text == "sshapi") mode = Mode::ssh_api;
#if defined(PICOOS_LAB_SSH)
    else if (text == "sshauth") mode = Mode::ssh_authenticated;
#endif
    else return false;
    return true;
}

bool configure(std::string_view arguments) {
    const std::string_view ssid = take_token(arguments);
    const std::string_view password = take_token(arguments);
    const std::string_view target = take_token(arguments);
    const std::string_view mode_text = take_token(arguments);
    const std::string_view ssh_username = take_token(arguments);
    const std::string_view ssh_password = take_token(arguments);
    if (ssid.empty() || target.empty() || mode_text.empty() || !arguments.empty() ||
        target.size() >= configuration.target.size()) return false;

    Configuration candidate{};
    ConfigurationSecretWiper candidate_wiper(candidate);
    if (!calc::lab::decode_hex_text(ssid, candidate.ssid, candidate.ssid_size) ||
        candidate.ssid_size == 0U ||
        !calc::lab::decode_hex_text(password, candidate.password,
                                    candidate.password_size) ||
        !parse_mode(mode_text, candidate.mode)) return false;
#if defined(PICOOS_LAB_SSH)
    if (candidate.mode == Mode::ssh_authenticated) {
        if (ssh_username.empty() || ssh_password.empty() ||
            !calc::lab::decode_hex_text(ssh_username, candidate.ssh_username,
                                        candidate.ssh_username_size) ||
            candidate.ssh_username_size == 0U ||
            !calc::lab::decode_hex_text(ssh_password, candidate.ssh_password,
                                        candidate.ssh_password_size) ||
            candidate.ssh_password_size == 0U)
            return false;
    } else
#endif
    if (!ssh_username.empty() || !ssh_password.empty()) {
        return false;
    }
    ip4_addr_t address{};
    std::array<char, 16U> target_text{};
    std::copy(target.begin(), target.end(), target_text.begin());
    if (ip4addr_aton(target_text.data(), &address) == 0) return false;
    std::copy(target.begin(), target.end(), candidate.target.begin());
    candidate.valid = true;
    secure_wipe(configuration.password);
    secure_wipe(configuration.ssh_password);
    configuration = candidate;
    return true;
}

class RawConnection final {
public:
    bool open(const char* target, const std::uint16_t port = raw_print_port) {
        reset_state();
        ip4_addr_t address{};
        if (ip4addr_aton(target, &address) == 0) return false;
        cyw43_arch_lwip_begin();
        tcp_pcb* created = tcp_new_ip_type(IPADDR_TYPE_V4);
        pcb_.store(created, std::memory_order_release);
        if (created != nullptr) {
            tcp_arg(created, this);
            tcp_err(created, error_callback);
            tcp_recv(created, receive_callback);
            tcp_sent(created, sent_callback);
            const err_t result = tcp_connect(created, &address, port,
                                             connected_callback);
            if (result != ERR_OK) failed_.store(true, std::memory_order_relaxed);
        }
        cyw43_arch_lwip_end();
        if (created == nullptr) return false;

        const std::uint64_t deadline = time_us_64() + connect_timeout_ms * 1'000ULL;
        while (!connected_.load(std::memory_order_acquire) &&
               !failed_.load(std::memory_order_relaxed) && time_us_64() < deadline) {
            if (cancelled()) {
                abort();
                return false;
            }
            sleep_ms(1U);
        }
        if (!connected_.load(std::memory_order_acquire)) {
            abort();
            return false;
        }
        last_progress_ = time_us_64();
        return true;
    }

    CalcResult write(const std::uint8_t* data, const std::size_t size) {
        if (data == nullptr || size == 0U || !connected_.load(std::memory_order_acquire))
            return CALC_ERROR_INVALID_ARGUMENT;
        std::size_t offset{};
        while (offset < size) {
            if (cancelled()) {
                abort();
                return CALC_ERROR_CANCELLED;
            }
            if (failed_.load(std::memory_order_relaxed) || peer_closed_.load())
                return CALC_ERROR_IO;
            std::size_t accepted{};
            cyw43_arch_lwip_begin();
            tcp_pcb* pcb = pcb_.load(std::memory_order_acquire);
            if (pcb != nullptr) {
                const std::size_t available = tcp_sndbuf(pcb);
                accepted = std::min<std::size_t>({size - offset, available, 1024U});
                if (accepted != 0U) {
                    const err_t result = tcp_write(pcb, data + offset,
                                                   static_cast<u16_t>(accepted),
                                                   TCP_WRITE_FLAG_COPY);
                    if (result == ERR_OK) {
                        static_cast<void>(tcp_output(pcb));
                    } else if (result == ERR_MEM) {
                        accepted = 0U;
                    } else {
                        accepted = 0U;
                        failed_.store(true, std::memory_order_relaxed);
                    }
                }
            }
            cyw43_arch_lwip_end();
            if (accepted == 0U) {
                if (time_us_64() - last_progress_ > transfer_timeout_ms * 1'000ULL)
                    return CALC_ERROR_TIMEOUT;
                sleep_ms(1U);
                continue;
            }
            offset += accepted;
            queued_.fetch_add(static_cast<std::uint32_t>(accepted),
                              std::memory_order_relaxed);
            last_progress_ = time_us_64();
        }
        return CALC_OK;
    }

    CalcResult read_identification(std::span<char> destination,
                                   std::size_t& received) {
        received = 0U;
        if (destination.empty() || !connected_.load(std::memory_order_acquire))
            return CALC_ERROR_INVALID_ARGUMENT;
        const std::uint64_t deadline = time_us_64() + connect_timeout_ms * 1'000ULL;
        while (time_us_64() < deadline) {
            if (cancelled()) {
                abort();
                return CALC_ERROR_CANCELLED;
            }
            const std::size_t available = receive_size_.load(std::memory_order_acquire);
            const auto newline = std::find(receive_buffer_.begin(),
                                           receive_buffer_.begin() + available, '\n');
            if (newline != receive_buffer_.begin() + available) {
                std::size_t line_size = static_cast<std::size_t>(
                    std::distance(receive_buffer_.begin(), newline));
                if (line_size != 0U && receive_buffer_[line_size - 1U] == '\r') --line_size;
                if (line_size == 0U || line_size >= destination.size())
                    return CALC_ERROR_IO;
                std::copy_n(receive_buffer_.begin(), line_size, destination.begin());
                destination[line_size] = '\0';
                received = line_size;
                return CALC_OK;
            }
            if (failed_.load(std::memory_order_relaxed)) return CALC_ERROR_IO;
            if (peer_closed_.load(std::memory_order_relaxed)) return CALC_ERROR_NOT_FOUND;
            sleep_ms(1U);
        }
        return CALC_ERROR_TIMEOUT;
    }

    bool finish() {
        const std::uint64_t deadline = time_us_64() + transfer_timeout_ms * 1'000ULL;
        while (acked_.load(std::memory_order_acquire) <
                   queued_.load(std::memory_order_acquire) &&
               !failed_.load(std::memory_order_relaxed) && time_us_64() < deadline) {
            if (cancelled()) {
                abort();
                return false;
            }
            sleep_ms(1U);
        }
        if (failed_.load(std::memory_order_relaxed) ||
            acked_.load() != queued_.load()) {
            abort();
            return false;
        }
        cyw43_arch_lwip_begin();
        tcp_pcb* pcb = pcb_.exchange(nullptr, std::memory_order_acq_rel);
        if (pcb != nullptr) {
            tcp_arg(pcb, nullptr);
            tcp_err(pcb, nullptr);
            tcp_recv(pcb, nullptr);
            tcp_sent(pcb, nullptr);
            if (tcp_close(pcb) != ERR_OK) tcp_abort(pcb);
        }
        cyw43_arch_lwip_end();
        connected_.store(false);
        return true;
    }

    void abort() {
        cyw43_arch_lwip_begin();
        tcp_pcb* pcb = pcb_.exchange(nullptr, std::memory_order_acq_rel);
        if (pcb != nullptr) {
            tcp_arg(pcb, nullptr);
            tcp_err(pcb, nullptr);
            tcp_recv(pcb, nullptr);
            tcp_sent(pcb, nullptr);
            tcp_abort(pcb);
        }
        cyw43_arch_lwip_end();
        connected_.store(false);
    }

    [[nodiscard]] std::uint32_t bytes() const { return queued_.load(); }

private:
    void reset_state() {
        abort();
        connected_.store(false);
        failed_.store(false);
        peer_closed_.store(false);
        queued_.store(0U);
        acked_.store(0U);
        receive_size_.store(0U);
    }

    static err_t connected_callback(void* argument, tcp_pcb*, const err_t error) {
        auto& self = *static_cast<RawConnection*>(argument);
        if (error == ERR_OK)
            self.connected_.store(true, std::memory_order_release);
        else
            self.failed_.store(true, std::memory_order_relaxed);
        return ERR_OK;
    }

    static err_t sent_callback(void* argument, tcp_pcb*, const u16_t length) {
        auto& self = *static_cast<RawConnection*>(argument);
        self.acked_.fetch_add(length, std::memory_order_release);
        return ERR_OK;
    }

    static err_t receive_callback(void* argument, tcp_pcb* pcb, pbuf* packet,
                                  const err_t error) {
        auto& self = *static_cast<RawConnection*>(argument);
        if (packet == nullptr) {
            self.peer_closed_.store(true, std::memory_order_relaxed);
            return ERR_OK;
        }
        if (error == ERR_OK) {
            const std::size_t used = self.receive_size_.load(std::memory_order_relaxed);
            const std::size_t capacity = self.receive_buffer_.size() - used;
            const u16_t copied = pbuf_copy_partial(
                packet, self.receive_buffer_.data() + used,
                static_cast<u16_t>(std::min<std::size_t>(packet->tot_len, capacity)), 0U);
            self.receive_size_.store(used + copied, std::memory_order_release);
            tcp_recved(pcb, packet->tot_len);
        }
        pbuf_free(packet);
        return ERR_OK;
    }

    static void error_callback(void* argument, err_t) {
        auto& self = *static_cast<RawConnection*>(argument);
        self.pcb_.store(nullptr, std::memory_order_release);
        self.failed_.store(true, std::memory_order_relaxed);
    }

    std::atomic<tcp_pcb*> pcb_{};
    std::atomic<bool> connected_{};
    std::atomic<bool> failed_{};
    std::atomic<bool> peer_closed_{};
    std::atomic<std::uint32_t> queued_{};
    std::atomic<std::uint32_t> acked_{};
    std::array<char, calc::lab::maximum_ssh_identification_bytes + 2U> receive_buffer_{};
    std::atomic<std::size_t> receive_size_{};
    std::uint64_t last_progress_{};
};

CalcResult socket_sink(void* context, const std::uint8_t* data, const std::size_t size) {
    return static_cast<RawConnection*>(context)->write(data, size);
}

bool send_pattern(const char* name, const std::uint32_t size) {
    char detail[64]{};
    const std::uint32_t expected_crc = calc::lab::pattern_crc32(size);
    std::snprintf(detail, sizeof(detail), "bytes=%lu crc=%08lX",
                  static_cast<unsigned long>(size),
                  static_cast<unsigned long>(expected_crc));
    emit(name, "BEGIN", detail);
    RawConnection connection;
    if (!connection.open(configuration.target.data())) {
        emit(name, cancel_requested.load() ? "CANCELLED" : "FAIL", "connect");
        return false;
    }
    std::array<std::uint8_t, 1024U> chunk{};
    std::uint32_t offset{};
    while (offset < size) {
        const std::size_t count = std::min<std::uint32_t>(chunk.size(), size - offset);
        for (std::size_t index = 0U; index < count; ++index)
            chunk[index] = calc::lab::pattern_byte(offset + static_cast<std::uint32_t>(index));
        const CalcResult result = connection.write(chunk.data(), count);
        if (result != CALC_OK) {
            connection.abort();
            emit(name, result == CALC_ERROR_CANCELLED ? "CANCELLED" : "FAIL", "send");
            return false;
        }
        offset += static_cast<std::uint32_t>(count);
    }
    if (!connection.finish()) {
        emit(name, cancel_requested.load() ? "CANCELLED" : "FAIL", "finish");
        return false;
    }
    emit(name, "PASS", detail);
    return true;
}

bool probe_ssh_banner() {
    emit("SSH_BANNER", "BEGIN", "port=22");
    RawConnection connection;
    if (!connection.open(configuration.target.data(), ssh_port)) {
        emit("SSH_BANNER", cancel_requested.load() ? "CANCELLED" : "FAIL", "connect");
        return false;
    }
    std::array<char, calc::lab::maximum_ssh_identification_bytes + 1U> identification{};
    std::size_t received{};
    const CalcResult read_result = connection.read_identification(identification, received);
    const auto newline = std::find(identification.begin(),
                                   identification.begin() + received, '\n');
    std::size_t line_size = newline == identification.begin() + received
                                ? received
                                : static_cast<std::size_t>(newline - identification.begin());
    if (line_size != 0U && identification[line_size - 1U] == '\r') --line_size;
    line_size = std::min(line_size, identification.size() - 1U);
    identification[line_size] = '\0';
    const std::string_view line(identification.data(), line_size);
    const bool valid = read_result == CALC_OK && calc::lab::validate_ssh_identification(line);
    connection.abort();
    if (!valid) {
        emit("SSH_BANNER", read_result == CALC_ERROR_CANCELLED ? "CANCELLED" : "FAIL",
             read_result == CALC_ERROR_TIMEOUT ? "timeout" : "invalid-identification");
        return false;
    }
    std::array<char, calc::lab::maximum_ssh_identification_bytes + 16U> detail{};
    static_cast<void>(std::snprintf(detail.data(), detail.size(), "server=%s",
                                    identification.data()));
    emit("SSH_BANNER", "PASS", detail.data());
    return true;
}

bool probe_ssh_app_stream() {
    emit("SSH_APP_STREAM", "BEGIN", "port=22 abi=0.12 transport=wifi");
    const CalcTcpStreamApi* api = wifi_tcp_stream.api();
    ip4_addr_t address{};
    if (api == nullptr || ip4addr_aton(configuration.target.data(), &address) == 0) {
        emit("SSH_APP_STREAM", "FAIL", "configuration");
        return false;
    }
    CalcTcpStreamOpenRequest request{};
    request.struct_size = sizeof(request);
    request.ipv4_address[0] = ip4_addr1(&address);
    request.ipv4_address[1] = ip4_addr2(&address);
    request.ipv4_address[2] = ip4_addr3(&address);
    request.ipv4_address[3] = ip4_addr4(&address);
    request.port = ssh_port;
    request.timeout_milliseconds = connect_timeout_ms;
    CalcTcpStreamHandle handle{};
    CalcResult result = api->open(api->context, &request, &handle);
    CalcTcpStreamStatus status{};
    status.struct_size = sizeof(status);
    const std::uint64_t deadline = time_us_64() + connect_timeout_ms * 1'000ULL;
    while (result == CALC_OK && time_us_64() < deadline) {
        result = api->status(api->context, handle, &status);
        if (result != CALC_OK || status.state != CALC_TCP_STREAM_CONNECTING) break;
        sleep_ms(1U);
    }
    std::array<char, calc::lab::maximum_ssh_identification_bytes + 1U> identification{};
    std::size_t received{};
    while (result == CALC_OK && status.state == CALC_TCP_STREAM_CONNECTED &&
           received < calc::lab::maximum_ssh_identification_bytes &&
           time_us_64() < deadline) {
        std::size_t count{};
        result = api->read(api->context, handle, identification.data() + received,
                           identification.size() - 1U - received, &count);
        if (result == CALC_ERROR_WOULD_BLOCK) {
            result = CALC_OK;
            sleep_ms(1U);
            continue;
        }
        if (result == CALC_OK) {
            received += count;
            if (std::find(identification.begin(), identification.begin() + received,
                          '\n') != identification.begin() + received)
                break;
        }
    }
    if (handle != CALC_INVALID_TCP_STREAM_HANDLE)
        static_cast<void>(api->close(api->context, handle));
    const auto newline = std::find(identification.begin(),
                                   identification.begin() + received, '\n');
    std::size_t line_size = newline == identification.begin() + received
                                ? received
                                : static_cast<std::size_t>(newline - identification.begin());
    if (line_size != 0U && identification[line_size - 1U] == '\r') --line_size;
    line_size = std::min(line_size, identification.size() - 1U);
    identification[line_size] = '\0';
    const std::string_view line(identification.data(), line_size);
    const bool valid = result == CALC_OK && calc::lab::validate_ssh_identification(line);
    if (!valid) {
        char failure[96]{};
        std::snprintf(failure, sizeof(failure),
                      "result=%d state=%lu terminal=%d received=%lu",
                      static_cast<int>(result),
                      static_cast<unsigned long>(status.state),
                      static_cast<int>(status.result),
                      static_cast<unsigned long>(received));
        emit("SSH_APP_STREAM", "FAIL", failure);
        return false;
    }
    std::array<char, calc::lab::maximum_ssh_identification_bytes + 24U> detail{};
    static_cast<void>(std::snprintf(detail.data(), detail.size(), "server=%s",
                                    identification.data()));
    emit("SSH_APP_STREAM", "PASS", detail.data());
    return true;
}

#if defined(PICOOS_LAB_SSH)
bool probe_authenticated_ssh() {
    emit("SSH_AUTH", "BEGIN", "port=22 host-key=ecdsa-p256");
    const CalcTcpStreamApi* api = wifi_tcp_stream.api();
    ip4_addr_t address{};
    if (api == nullptr || ip4addr_aton(configuration.target.data(), &address) == 0) {
        forget_ssh_password();
        emit("SSH_AUTH", "FAIL", "configuration");
        return false;
    }
    const std::array<std::uint8_t, 4U> address_bytes{
        ip4_addr1(&address), ip4_addr2(&address), ip4_addr3(&address),
        ip4_addr4(&address)};
    constexpr std::array<std::uint8_t, 32U> expected_fingerprint{
        0x64, 0x2B, 0x55, 0xB8, 0x8F, 0x1A, 0x17, 0x69,
        0xF0, 0x12, 0x1C, 0x5D, 0xF1, 0xD6, 0x2E, 0x3B,
        0xD3, 0x94, 0x34, 0xB5, 0xBB, 0x7C, 0x4F, 0xDE,
        0x15, 0x5C, 0x62, 0xFC, 0x27, 0x73, 0x85, 0x49};
    const auto report = calc::lab::run_ssh_probe(
        *api, address_bytes,
        {configuration.ssh_username.data(), configuration.ssh_username_size},
        {configuration.ssh_password.data(), configuration.ssh_password_size},
        expected_fingerprint);
    forget_ssh_password();
    char detail[256]{};
    std::snprintf(detail, sizeof(detail),
                  "result=%d lib=%d verified=%s auth=%s pty=%s command=%s kex=%s hostkey=%s cipher=%s",
                  static_cast<int>(report.result), report.library_result,
                  report.host_key_verified ? "yes" : "no",
                  report.authenticated ? "yes" : "no",
                  report.pty_allocated ? "yes" : "no",
                  report.command_verified ? "yes" : "no",
                  report.key_exchange.data(), report.host_key.data(),
                  report.cipher.data());
    emit("SSH_AUTH", report.result == CALC_OK ? "PASS" : "FAIL", detail);
    return report.result == CALC_OK;
}
#endif

calc::print::Language selected_language(const Mode mode) {
    switch (mode) {
        case Mode::pdf: return calc::print::Language::pdf;
        case Mode::postscript: return calc::print::Language::postscript;
        case Mode::pcl5e: return calc::print::Language::pcl5e;
        case Mode::plain_text: return calc::print::Language::plain_text;
        case Mode::ssh_banner: return calc::print::Language::automatic;
        case Mode::ssh_api: return calc::print::Language::automatic;
#if defined(PICOOS_LAB_SSH)
        case Mode::ssh_authenticated: return calc::print::Language::automatic;
#endif
        case Mode::fake: return calc::print::Language::automatic;
    }
    return calc::print::Language::automatic;
}

template <std::size_t Size>
void assign(std::array<char, Size>& output, const char* text) {
    const std::size_t length = std::min<std::size_t>(std::strlen(text), Size - 1U);
    std::copy_n(text, length, output.begin());
}

bool print_report() {
    const calc::print::Language language = selected_language(configuration.mode);
    calc::print::Profile profile{};
    assign(profile.id, "picoos.lab.printer");
    assign(profile.display_name, "PicoOS Lab Printer");
    assign(profile.host, configuration.target.data());
    assign(profile.model, "Physical port-9100 test");
    profile.evidence = calc::print::evidence_raw_port;
    profile.languages = calc::print::language_bit(language);
    profile.paper_sizes = calc::print::paper_letter;
    profile.default_paper = calc::print::paper_letter;

    emit("PRINT", "BEGIN");
    RawConnection connection;
    if (!connection.open(configuration.target.data())) {
        emit("PRINT", cancel_requested.load() ? "CANCELLED" : "FAIL", "connect");
        return false;
    }
    calc::print::Renderer renderer;
    CalcResult result = renderer.begin(profile, {&connection, socket_sink});
    if (result == CALC_OK) result = renderer.begin_page(calc::pdf::letter);
    if (result == CALC_OK)
        result = renderer.text(54, 54, "PicoOS Hardware Laboratory", 3U,
                               CALC_COLOR_RGB(16, 54, 110));
    if (result == CALC_OK)
        result = renderer.text(54, 112, "Raspberry Pi Pico 2 W", 2U,
                               CALC_COLOR_RGB(0, 0, 0));
    if (result == CALC_OK)
        result = renderer.text(54, 150, "Wi-Fi raw printing on TCP port 9100", 1U,
                               CALC_COLOR_RGB(0, 0, 0));
    if (result == CALC_OK)
        result = renderer.text(54, 180, "Metrology glyphs: \xC2\xB1  \xE2\x8C\x96  \xE2\x8C\x80", 2U,
                               CALC_COLOR_RGB(0, 0, 0));
    if (result == CALC_OK)
        result = renderer.stroke_rectangle(48, 42, 516, 190, 2U,
                                           CALC_COLOR_RGB(230, 122, 24));
    if (result == CALC_OK) result = renderer.end_page();
    if (result == CALC_OK) result = renderer.finish();
    if (result != CALC_OK || !connection.finish()) {
        connection.abort();
        emit("PRINT", cancel_requested.load() ? "CANCELLED" : "FAIL", "render/send");
        return false;
    }
    char detail[40]{};
    std::snprintf(detail, sizeof(detail), "bytes=%lu",
                  static_cast<unsigned long>(connection.bytes()));
    emit("PRINT", "PASS", detail);
    return true;
}

bool connect_wifi() {
    emit("WIFI", "BEGIN");
    cyw43_arch_enable_sta_mode();
    const std::uint32_t authentication = configuration.password_size == 0U
                                             ? CYW43_AUTH_OPEN
                                             : CYW43_AUTH_WPA2_AES_PSK;
    const int result = cyw43_arch_wifi_connect_timeout_ms(
        configuration.ssid.data(), configuration.password.data(), authentication, 30'000U);
    if (result != 0) {
        char detail[32]{};
        std::snprintf(detail, sizeof(detail), "error=%d", result);
        emit("WIFI", "FAIL", detail);
        return false;
    }
    emit("WIFI", "PASS");
    return true;
}

void run_tests() {
    cancel_requested.store(false);
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);
    emit("RUN", "BEGIN");
    bool success = connect_wifi();
    if (success && configuration.mode == Mode::fake)
        success = send_pattern("RAW_SMALL", fake_small_bytes) &&
                  send_pattern("RAW_LARGE", fake_large_bytes) &&
                  send_pattern("RAW_RECONNECT", fake_reconnect_bytes);
    else if (success && configuration.mode == Mode::ssh_banner)
        success = probe_ssh_banner();
    else if (success && configuration.mode == Mode::ssh_api)
        success = probe_ssh_app_stream();
#if defined(PICOOS_LAB_SSH)
    else if (success && configuration.mode == Mode::ssh_authenticated)
        success = probe_authenticated_ssh();
#endif
    else if (success)
        success = print_report();
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0);
    emit("RUN", cancel_requested.load() ? "CANCELLED" : success ? "PASS" : "FAIL");
}

void run_stm32_self_test() {
    emit("STM32_LOGIC", "BEGIN", "target=rp2350-arm-s");
    const auto report = picoos::stm32::run_self_test();
    char detail[112]{};
    std::snprintf(detail, sizeof(detail),
                  "mask=%08lX failed=%08lX duplicates=%lu overflows=%lu",
                  static_cast<unsigned long>(report.passed),
                  static_cast<unsigned long>(report.failed),
                  static_cast<unsigned long>(report.duplicate_transactions),
                  static_cast<unsigned long>(report.queue_overflows));
    emit("STM32_LOGIC", report.failed == 0U ? "PASS" : "FAIL", detail);
}

void run_secure_random_self_test() {
    emit("SECURE_RANDOM", "BEGIN", "bytes=48 health-checks=enabled");
    std::array<std::uint8_t, CALC_SECURE_RANDOM_MAXIMUM_BYTES> bytes{};
    const std::uint64_t started = time_us_64();
    const CalcSecureRandomApi* api = secure_random.api();
    const CalcResult result = api == nullptr
                                  ? static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED)
                                  : api->fill(api->context, bytes.data(), bytes.size());
    const std::uint64_t elapsed = time_us_64() - started;
    const bool all_zero = std::all_of(bytes.begin(), bytes.end(),
                                      [](const std::uint8_t value) { return value == 0U; });
    const bool duplicate_halves =
        std::equal(bytes.begin(), bytes.begin() + bytes.size() / 2U,
                   bytes.begin() + bytes.size() / 2U);
    secure_wipe(bytes);
    char detail[112]{};
    std::snprintf(detail, sizeof(detail),
                  "result=%d blocks=%lu elapsed_us=%llu zero=%s duplicate=%s",
                  static_cast<int>(result),
                  static_cast<unsigned long>(secure_random.accepted_blocks()),
                  static_cast<unsigned long long>(elapsed), all_zero ? "yes" : "no",
                  duplicate_halves ? "yes" : "no");
    emit("SECURE_RANDOM",
         result == CALC_OK && !all_zero && !duplicate_halves ? "PASS" : "FAIL",
         detail);
}

void handle(const std::string_view line) {
    if (line == "HELLO") {
        emit("HELLO", "PASS", "board=pico2w");
    } else if (line == "STATUS") {
        emit("STATUS", configuration.valid ? "CONFIGURED" : "WAITING");
    } else if (line == "RUN") {
        if (!configuration.valid)
            emit("RUN", "FAIL", "not-configured");
        else
            run_tests();
    } else if (line == "CANCEL") {
        cancel_requested.store(true);
        emit("CANCEL", "PASS");
    } else if (line == "STM32_SELFTEST") {
        run_stm32_self_test();
    } else if (line == "SECURE_RANDOM_SELFTEST") {
        run_secure_random_self_test();
    } else if (line.starts_with("CONFIG ")) {
        emit("CONFIG", configure(line.substr(7U)) ? "PASS" : "FAIL");
    } else if (!line.empty()) {
        emit("COMMAND", "FAIL", "unknown");
    }
}

}  // namespace

int main() {
    stdio_init_all();
    sleep_ms(500U);
    const bool secure_random_ready = secure_random.initialize();
#if defined(PICOOS_LAB_SSH)
    calc::lab::configure_mbedtls_entropy(secure_random.api());
#endif
    const int radio_result = cyw43_arch_init();
    if (radio_result != 0) {
        emit("RADIO", "FAIL");
        for (;;) sleep_ms(1'000U);
    }
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0);
    emit("READY", secure_random_ready ? "PASS" : "DEGRADED",
         secure_random_ready ? "credentials=ram-only secure-random=ready"
                             : "credentials=ram-only secure-random=failed");
    std::uint64_t next_ready = time_us_64() + 2'000'000ULL;
    for (;;) {
        std::string_view line;
        if (poll_line(line)) {
            handle(line);
            secure_wipe(command_buffer);
        }
        if (time_us_64() >= next_ready) {
            emit("READY", "PASS", configuration.valid ? "configured" : "waiting");
            next_ready = time_us_64() + 2'000'000ULL;
        }
        sleep_ms(1U);
    }
}
