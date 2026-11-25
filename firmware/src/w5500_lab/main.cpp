#include <calc/w5500.hpp>

#include <hardware/gpio.h>
#include <hardware/spi.h>
#include <pico/bootrom.h>
#include <pico/stdlib.h>

#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace {

constexpr std::uint32_t protocol_version = 1U;
constexpr std::uint32_t spi_clock_hz = 1'000'000U;
constexpr std::uint32_t sck_pin = 2U;
constexpr std::uint32_t mosi_pin = 3U;
constexpr std::uint32_t miso_pin = 4U;
constexpr std::uint32_t chip_select_pin = 5U;
constexpr std::uint32_t reset_pin = 21U;
constexpr std::size_t command_capacity = 96U;

struct SpiContext {
    bool active{};
};

SpiContext spi_context;
std::array<char, command_capacity + 1U> command_buffer{};
std::size_t command_length{};

const char* result_text(const CalcResult result) {
    switch (result) {
        case CALC_OK: return "ok";
        case CALC_ERROR_INVALID_ARGUMENT: return "invalid-argument";
        case CALC_ERROR_UNSUPPORTED: return "unsupported";
        case CALC_ERROR_IO: return "io";
        case CALC_ERROR_NOT_FOUND: return "not-found";
        case CALC_ERROR_INVALID_STATE: return "invalid-state";
        case CALC_ERROR_RESOURCE_BUSY: return "resource-busy";
        case CALC_ERROR_TIMEOUT: return "timeout";
        default: return "other";
    }
}

void emit(const char* phase, const char* state, const char* detail = nullptr) {
    if (detail == nullptr) {
        std::printf("PICOOS-W5500-LAB|%lu|%s|%s\r\n",
                    static_cast<unsigned long>(protocol_version), phase, state);
    } else {
        std::printf("PICOOS-W5500-LAB|%lu|%s|%s|%s\r\n",
                    static_cast<unsigned long>(protocol_version), phase, state, detail);
    }
    stdio_flush();
}

CalcResult spi_begin(void* context) {
    auto& state = *static_cast<SpiContext*>(context);
    if (state.active) return CALC_ERROR_INVALID_STATE;
    gpio_put(chip_select_pin, false);
    state.active = true;
    return CALC_OK;
}

CalcResult spi_transfer(void*, const std::uint8_t* transmit, std::uint8_t* receive,
                        const std::size_t size) {
    if (size == 0U || (transmit == nullptr && receive == nullptr))
        return CALC_ERROR_INVALID_ARGUMENT;
    int transferred{};
    if (transmit != nullptr && receive != nullptr) {
        transferred = spi_write_read_blocking(spi0, transmit, receive, size);
    } else if (transmit != nullptr) {
        transferred = spi_write_blocking(spi0, transmit, size);
    } else {
        transferred = spi_read_blocking(spi0, 0U, receive, size);
    }
    return transferred == static_cast<int>(size) ? CALC_OK : CALC_ERROR_IO;
}

CalcResult spi_end(void* context) {
    auto& state = *static_cast<SpiContext*>(context);
    if (!state.active) return CALC_ERROR_INVALID_STATE;
    gpio_put(chip_select_pin, true);
    state.active = false;
    return CALC_OK;
}

void spi_abort(void* context) {
    auto& state = *static_cast<SpiContext*>(context);
    gpio_put(chip_select_pin, true);
    state.active = false;
}

calc::network::w5500::SpiTransport transport() {
    return {&spi_context, spi_begin, spi_transfer, spi_end, spi_abort};
}

calc::network::w5500::Device device(transport());

std::uint64_t milliseconds(void*) {
    return time_us_64() / 1'000ULL;
}

calc::network::w5500::TcpStream tcp_stream(device, {nullptr, milliseconds});

CalcResult raw_common_read(const std::uint16_t address, std::uint8_t& value) {
    const std::array<std::uint8_t, 3U> header{
        static_cast<std::uint8_t>(address >> 8U),
        static_cast<std::uint8_t>(address),
        0x00U};
    CalcResult result = spi_begin(&spi_context);
    if (result == CALC_OK) {
        result = spi_transfer(&spi_context, header.data(), nullptr, header.size());
    }
    if (result == CALC_OK) {
        result = spi_transfer(&spi_context, nullptr, &value, 1U);
    }
    if (result == CALC_OK) result = spi_end(&spi_context);
    if (result != CALC_OK) spi_abort(&spi_context);
    return result;
}

bool report_raw_registers() {
    std::uint8_t mode{};
    std::uint8_t version{};
    std::uint8_t phy{};
    CalcResult result = raw_common_read(0x0000U, mode);
    if (result == CALC_OK) result = raw_common_read(0x0039U, version);
    if (result == CALC_OK) result = raw_common_read(0x002eU, phy);
    char detail[72]{};
    std::snprintf(detail, sizeof(detail),
                  "result=%ld,mr=0x%02X,version=0x%02X,phy=0x%02X",
                  static_cast<long>(result), static_cast<unsigned>(mode),
                  static_cast<unsigned>(version), static_cast<unsigned>(phy));
    const bool plausible = result == CALC_OK && version == 0x04U;
    emit("RAW", plausible ? "PASS" : "FAIL", detail);
    return plausible;
}

void hardware_reset() {
    spi_abort(&spi_context);
    gpio_put(reset_pin, true);
    sleep_ms(1U);
    gpio_put(reset_pin, false);
    sleep_ms(5U);
    gpio_put(reset_pin, true);
    sleep_ms(250U);
}

calc::network::w5500::NetworkConfiguration configuration() {
    return {{0x02U, 0x50U, 0x49U, 0x43U, 0x4fU, 0x53U},
            {192U, 168U, 50U, 2U},
            {255U, 255U, 255U, 0U},
            {0U, 0U, 0U, 0U}};
}

bool report_result(const char* phase, const CalcResult result) {
    char detail[48]{};
    std::snprintf(detail, sizeof(detail), "result=%ld,name=%s",
                  static_cast<long>(result), result_text(result));
    emit(phase, result == CALC_OK ? "PASS" : "FAIL", detail);
    return result == CALC_OK;
}

bool report_link() {
    bool linked{};
    const CalcResult result = device.link_up(linked);
    if (result != CALC_OK) return report_result("LINK", result);
    emit("LINK", linked ? "UP" : "DOWN", "source=phycfgr");
    return true;
}

bool run_tests() {
    emit("RUN", "BEGIN", "spi_hz=1000000");
    hardware_reset();
    emit("HARD_RESET", "PASS", "low_ms=5,settle_ms=250");
    static_cast<void>(report_raw_registers());
    if (!report_result("PROBE", device.probe())) {
        emit("RUN", "FAIL", "stage=probe");
        return false;
    }
    if (!report_result("SOFT_RESET", device.soft_reset())) {
        emit("RUN", "FAIL", "stage=soft-reset");
        return false;
    }
    if (!report_result("CONFIGURE", device.configure(configuration()))) {
        emit("RUN", "FAIL", "stage=configure");
        return false;
    }
    std::uint16_t free_bytes{};
    const CalcResult buffer_result = device.socket_tx_free(0U, free_bytes);
    char detail[64]{};
    std::snprintf(detail, sizeof(detail), "result=%ld,tx_free=%u,expected=16384",
                  static_cast<long>(buffer_result), static_cast<unsigned>(free_bytes));
    const bool buffer_ok = buffer_result == CALC_OK &&
                           free_bytes == calc::network::w5500::socket_buffer_bytes;
    emit("BUFFER", buffer_ok ? "PASS" : "FAIL", detail);
    if (!buffer_ok) {
        emit("RUN", "FAIL", "stage=buffer");
        return false;
    }
    if (!report_link()) {
        emit("RUN", "FAIL", "stage=link");
        return false;
    }
    emit("RUN", "PASS", "ip=192.168.50.2");
    return true;
}

bool run_tcp_test() {
    emit("TCP", "BEGIN", "target=192.168.50.1:19000");
    CalcResult result = tcp_stream.initialize(configuration());
    if (!report_result("TCP_INIT", result)) {
        emit("TCP", "FAIL", "stage=initialize");
        return false;
    }

    CalcTcpStreamOpenRequest request{};
    request.struct_size = sizeof(request);
    request.ipv4_address[0] = 192U;
    request.ipv4_address[1] = 168U;
    request.ipv4_address[2] = 50U;
    request.ipv4_address[3] = 1U;
    request.port = 19'000U;
    request.timeout_milliseconds = 5'000U;
    CalcTcpStreamHandle handle{};
    result = tcp_stream.open(request, handle);
    if (!report_result("TCP_OPEN", result)) {
        emit("TCP", "FAIL", "stage=open");
        return false;
    }

    CalcTcpStreamStatus status{};
    const std::uint64_t connect_deadline = milliseconds(nullptr) + 5'500U;
    do {
        status.struct_size = sizeof(status);
        result = tcp_stream.status(handle, status);
        if (result != CALC_OK || status.state == CALC_TCP_STREAM_FAILED ||
            status.state == CALC_TCP_STREAM_PEER_CLOSED) {
            static_cast<void>(tcp_stream.close(handle));
            report_result("TCP_CONNECT", result == CALC_OK ? status.result : result);
            emit("TCP", "FAIL", "stage=connect");
            return false;
        }
        if (status.state == CALC_TCP_STREAM_CONNECTED) break;
        sleep_ms(10U);
    } while (milliseconds(nullptr) < connect_deadline);
    if (status.state != CALC_TCP_STREAM_CONNECTED) {
        static_cast<void>(tcp_stream.close(handle));
        emit("TCP_CONNECT", "FAIL", "result=-7,name=timeout");
        emit("TCP", "FAIL", "stage=connect-timeout");
        return false;
    }
    emit("TCP_CONNECT", "PASS", "state=connected");

    constexpr std::string_view ping = "PICOOS-W5500-PING\n";
    std::size_t written{};
    result = tcp_stream.write(handle, ping.data(), ping.size(), written);
    if (result != CALC_OK || written != ping.size()) {
        static_cast<void>(tcp_stream.close(handle));
        report_result("TCP_SEND", result);
        emit("TCP", "FAIL", "stage=send");
        return false;
    }
    emit("TCP_SEND", "PASS", "bytes=18");

    constexpr std::string_view expected = "PICOOS-W5500-PONG\n";
    std::array<char, 64U> response{};
    std::size_t received{};
    const std::uint64_t receive_deadline = milliseconds(nullptr) + 5'000U;
    do {
        result = tcp_stream.read(handle, response.data(), response.size(), received);
        if (result == CALC_OK) break;
        if (result != CALC_ERROR_WOULD_BLOCK) break;
        sleep_ms(10U);
    } while (milliseconds(nullptr) < receive_deadline);
    const bool response_ok = result == CALC_OK && received == expected.size() &&
        std::equal(expected.begin(), expected.end(), response.begin());
    char detail[64]{};
    std::snprintf(detail, sizeof(detail), "result=%ld,bytes=%u",
                  static_cast<long>(result), static_cast<unsigned>(received));
    emit("TCP_RECEIVE", response_ok ? "PASS" : "FAIL", detail);
    const CalcResult close_result = tcp_stream.close(handle);
    report_result("TCP_CLOSE", close_result);
    if (!response_ok || close_result != CALC_OK) {
        emit("TCP", "FAIL", response_ok ? "stage=close" : "stage=receive");
        return false;
    }
    emit("TCP", "PASS", "round_trip=PICOOS-W5500-PING/PONG");
    return true;
}

bool poll_line(std::string_view& line) {
    for (;;) {
        const int value = getchar_timeout_us(0U);
        if (value == PICO_ERROR_TIMEOUT) return false;
        const char character = static_cast<char>(value);
        if (character == '\r') continue;
        if (character == '\n') {
            command_buffer[command_length] = '\0';
            line = {command_buffer.data(), command_length};
            command_length = 0U;
            return true;
        }
        if (command_length < command_capacity) {
            command_buffer[command_length++] = character;
        } else {
            command_length = 0U;
        }
    }
}

void handle(const std::string_view command) {
    if (command == "HELLO") {
        emit("HELLO", "PASS", "board=rp2040,pins=GP2/GP3/GP4/GP5,rst=GP21");
    } else if (command == "RUN") {
        static_cast<void>(run_tests());
    } else if (command == "PROBE") {
        static_cast<void>(report_result("PROBE", device.probe()));
    } else if (command == "RAW") {
        static_cast<void>(report_raw_registers());
    } else if (command == "LINK") {
        static_cast<void>(report_link());
    } else if (command == "TCP") {
        static_cast<void>(run_tcp_test());
    } else if (command == "RESET") {
        hardware_reset();
        static_cast<void>(report_result("RESET", device.probe()));
    } else if (command == "BOOTSEL") {
        emit("BOOTSEL", "PASS");
        sleep_ms(100U);
        reset_usb_boot(0U, 0U);
    } else if (!command.empty()) {
        emit("COMMAND", "FAIL", "unknown");
    }
}

void initialize_hardware() {
    gpio_init(chip_select_pin);
    gpio_set_dir(chip_select_pin, GPIO_OUT);
    gpio_put(chip_select_pin, true);
    gpio_init(reset_pin);
    gpio_set_dir(reset_pin, GPIO_OUT);
    gpio_put(reset_pin, true);
    spi_init(spi0, spi_clock_hz);
    spi_set_format(spi0, 8U, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(sck_pin, GPIO_FUNC_SPI);
    gpio_set_function(mosi_pin, GPIO_FUNC_SPI);
    gpio_set_function(miso_pin, GPIO_FUNC_SPI);
}

}  // namespace

int main() {
    stdio_init_all();
    initialize_hardware();
    sleep_ms(750U);
    emit("READY", "PASS", "board=rp2040,spi_hz=1000000");
    std::uint64_t next_ready = time_us_64() + 2'000'000ULL;
    for (;;) {
        std::string_view command;
        if (poll_line(command)) handle(command);
        if (time_us_64() >= next_ready) {
            emit("READY", "PASS", "waiting");
            next_ready = time_us_64() + 2'000'000ULL;
        }
        sleep_ms(1U);
    }
}
