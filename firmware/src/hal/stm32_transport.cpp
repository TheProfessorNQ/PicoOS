#include "hal/stm32_transport.hpp"
#include "hal/controller_i2c.hpp"

#include "hal/picocalc_board.hpp"

#include <hardware/i2c.h>
#include <hardware/gpio.h>
#include <pico/error.h>
#include <pico/stdlib.h>
#include <picoos/stm32/protocol.h>
#include <cstdio>

namespace calc::hal {
namespace {

// A 32-byte response takes about 30 ms at the stock 10 kHz bus rate;
// allow bounded clock stretching and controller interrupt service as well.
constexpr std::uint32_t transaction_timeout_microseconds = 150'000U;
constexpr std::uint32_t controller_response_delay_milliseconds = 16U;
std::uint32_t controller_build{};

void report_recovery_snapshot() {
    // Private read-only diagnostic introduced by this exact app build. Never
    // issue its32-byte read to factory or earlier two-byte default replies.
    if (controller_build != 0x5354010FU) return;
    const std::uint8_t reg = 0x10;
    if (i2c_write_timeout_us(i2c1, board::keyboard_i2c_address, &reg, 1, false,
                             transaction_timeout_microseconds) != 1) return;
    sleep_ms(controller_response_delay_milliseconds);
    std::uint8_t data[32]{};
    const auto read = controller_read_stopped(i2c1, board::keyboard_i2c_address,
        data, sizeof(data), transaction_timeout_microseconds);
    if (read != 32 || data[0] != 'D' || data[1] != 'I' || data[2] != 1 ||
        picoos_stm32_read_u16_le(data + 30) != picoos_stm32_crc16_ccitt(data, 30)) return;
    std::printf("controller_recovery count=%lu state=%lx error=%lx remaining=%u sr1=%x cr1=%x cr2=%x rx_age=%u tx_age=%u\n",
        static_cast<unsigned long>(picoos_stm32_read_u32_le(data + 4)),
        static_cast<unsigned long>(picoos_stm32_read_u32_le(data + 8)),
        static_cast<unsigned long>(picoos_stm32_read_u32_le(data + 12)),
        picoos_stm32_read_u16_le(data + 16), picoos_stm32_read_u16_le(data + 18),
        picoos_stm32_read_u16_le(data + 20), picoos_stm32_read_u16_le(data + 22),
        picoos_stm32_read_u16_le(data + 24), picoos_stm32_read_u16_le(data + 26));
}

bool transfer_succeeded(const int result, const int expected) {
    return result == expected && result != PICO_ERROR_GENERIC &&
           result != PICO_ERROR_TIMEOUT;
}

void record_transfer(int written, std::size_t size, int read, unsigned command) {
    static std::uint32_t attempts{}, write_errors{}, read_errors{};
    static std::uint64_t report_at{};
    ++attempts;
    if (written != static_cast<int>(size)) ++write_errors;
    else if (read != PICOOS_STM32_FRAME_MAX_SIZE) ++read_errors;
    const auto now = time_us_64();
    if (report_at == 0) report_at = now + 30'000'000U;
    if (now >= report_at) {
        std::printf("controller_wire totals attempts=%lu write_errors=%lu read_errors=%lu last_cmd=%u written=%d read=%d sda=%u scl=%u\n",
            static_cast<unsigned long>(attempts), static_cast<unsigned long>(write_errors),
            static_cast<unsigned long>(read_errors), command, written, read,
            gpio_get(board::keyboard_sda_pin), gpio_get(board::keyboard_scl_pin));
        report_at = now + 30'000'000U;
        if (read_errors || write_errors) report_recovery_snapshot();
    }
}

}  // namespace

void stm32_controller_set_build(std::uint32_t build) { controller_build = build; }

bool stm32_controller_exchange(void*, const std::uint8_t* request,
                               const std::size_t request_size,
                               std::uint8_t* fixed_response,
                               const std::size_t fixed_response_size) {
    if (request == nullptr || request_size == 0U ||
        request_size > PICOOS_STM32_FRAME_MAX_SIZE || fixed_response == nullptr ||
        fixed_response_size != PICOOS_STM32_FRAME_MAX_SIZE) {
        return false;
    }
    const int written = i2c_write_timeout_us(
        i2c1, board::keyboard_i2c_address, request, request_size, false,
        transaction_timeout_microseconds);
    if (!transfer_succeeded(written, static_cast<int>(request_size))) {
        record_transfer(written, request_size, 0, request_size >= 4 ? request[3] : 0);
        static unsigned write_failures{};
        if (++write_failures <= 3 || write_failures % 128 == 0)
            std::printf("controller_wire write=%d size=%u cmd=%u sda=%u scl=%u\n", written,
                static_cast<unsigned>(request_size), request_size >= 4 ? request[3] : 0,
                gpio_get(board::keyboard_sda_pin), gpio_get(board::keyboard_scl_pin));
        return false;
    }

    sleep_ms(controller_response_delay_milliseconds);
    const int read = controller_read_stopped(
        i2c1, board::keyboard_i2c_address, fixed_response, fixed_response_size,
        transaction_timeout_microseconds);
    if (read != static_cast<int>(fixed_response_size)) {
        std::printf("controller_wire read=%d cmd=%u prefix=%02x%02x%02x%02x sda=%u scl=%u\n",
            read, request_size >= 4 ? request[3] : 0,
            fixed_response[0], fixed_response[1], fixed_response[2], fixed_response[3],
            gpio_get(board::keyboard_sda_pin), gpio_get(board::keyboard_scl_pin));
    }
    record_transfer(written, request_size, read, request_size >= 4 ? request[3] : 0);
    static unsigned traces{};
    if (request_size >= 4 && request[3] == PICOOS_STM32_COMMAND_SESSION_SYNC &&
        (++traces <= 3 || traces % 64 == 0)) {
        std::printf("controller_wire sync read=%d bytes=", read);
        for (std::size_t i = 0; i < fixed_response_size; ++i) std::printf("%02x", fixed_response[i]);
        std::printf("\n");
    }
    return transfer_succeeded(read, static_cast<int>(fixed_response_size));
}

}  // namespace calc::hal
