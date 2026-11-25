#include "hal/accessory_spi.hpp"

#include "accessory_spi.pio.h"
#include "hal/picocalc_board.hpp"
#include "hal/expansion_bus.hpp"

#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/pio.h>
#include <hardware/structs/pio.h>
#include <pico/stdlib.h>

namespace calc::hal {
namespace {

constexpr std::uint32_t pio_cycles_per_bit = 4U;
constexpr std::uint32_t transfer_timeout_ms = 1'000U;

}  // namespace

CalcResult AccessorySpi::initialize(const accessory::SpiConfiguration& configuration) {
    const CalcResult validation = accessory::validate_spi_configuration(configuration);
    if (validation != CALC_OK) {
        return validation;
    }
    if (session_.state() == accessory::SpiState::selected) {
        return CALC_ERROR_INVALID_STATE;
    }
    shutdown();

    // The legacy pin mapping is exclusive. It is deliberately NOT admitted as
    // the future aligned W5500 client, even when a shared profile is selected.
    const CalcResult admitted = expansion_bus().acquire(expansion::Client::generic_spi, lease_);
    if (admitted != CALC_OK) return admitted;

    gpio_init(board::accessory_spi_cs_pin);
    gpio_put(board::accessory_spi_cs_pin, true);
    gpio_set_dir(board::accessory_spi_cs_pin, GPIO_OUT);

    PIO claimed_pio{};
    unsigned claimed_sm{};
    unsigned claimed_offset{};
    if (!pio_claim_free_sm_and_add_program_for_gpio_range(
            &picoos_accessory_spi_program, &claimed_pio, &claimed_sm,
            &claimed_offset, board::accessory_spi_sck_pin, 3U, true)) {
        shutdown();
        return CALC_ERROR_WOULD_BLOCK;
    }

    pio_ = claimed_pio;
    state_machine_ = claimed_sm;
    program_offset_ = claimed_offset;

    const std::uint32_t system_clock_hz = clock_get_hz(clk_sys);
    const float divider = static_cast<float>(system_clock_hz) /
                          static_cast<float>(configuration.clock_hz * pio_cycles_per_bit);
    auto pio_configuration =
        picoos_accessory_spi_program_get_default_config(program_offset_);
    sm_config_set_out_pins(&pio_configuration, board::accessory_spi_mosi_pin, 1U);
    sm_config_set_in_pins(&pio_configuration, board::accessory_spi_miso_pin);
    sm_config_set_sideset_pins(&pio_configuration, board::accessory_spi_sck_pin);
    sm_config_set_out_shift(&pio_configuration, false, true, 8U);
    sm_config_set_in_shift(&pio_configuration, false, true, 8U);
    sm_config_set_clkdiv(&pio_configuration, divider);

    const std::uint64_t output_mask =
        (1ULL << board::accessory_spi_sck_pin) |
        (1ULL << board::accessory_spi_mosi_pin);
    const std::uint64_t pin_mask = output_mask | (1ULL << board::accessory_spi_miso_pin);
    pio_sm_set_pins_with_mask64(pio_, state_machine_, 0U, output_mask);
    pio_sm_set_pindirs_with_mask64(pio_, state_machine_, output_mask, pin_mask);
    pio_gpio_init(pio_, board::accessory_spi_mosi_pin);
    pio_gpio_init(pio_, board::accessory_spi_miso_pin);
    pio_gpio_init(pio_, board::accessory_spi_sck_pin);
    pio_set_input_sync_bypass_with_mask64(
        pio_, 1ULL << board::accessory_spi_miso_pin,
        1ULL << board::accessory_spi_miso_pin);
    pio_sm_init(pio_, state_machine_, program_offset_, &pio_configuration);
    pio_sm_set_enabled(pio_, state_machine_, true);

    actual_clock_hz_ = static_cast<std::uint32_t>(
        static_cast<float>(system_clock_hz) /
        (divider * static_cast<float>(pio_cycles_per_bit)));
    const CalcResult configured = session_.configure(configuration);
    if (configured != CALC_OK) {
        shutdown();
        return configured;
    }
    return CALC_OK;
}

CalcResult AccessorySpi::begin_transaction() {
    if (lease_ == 0U) return CALC_ERROR_INVALID_STATE;
    expansion::Ticket next{};
    const CalcResult admitted = expansion_bus().begin(lease_, next);
    if (admitted != CALC_OK) return admitted;
    const CalcResult result = session_.begin();
    if (result != CALC_OK) {
        static_cast<void>(expansion_bus().end(next));
        return result;
    }
    ticket_ = next;
    pio_sm_clear_fifos(pio_, state_machine_);
    gpio_put(board::accessory_spi_cs_pin, false);
    return CALC_OK;
}

CalcResult AccessorySpi::transfer(const std::uint8_t* transmit,
                                  std::uint8_t* receive,
                                  const std::size_t bytes) {
    if (ticket_ == 0U) return CALC_ERROR_INVALID_STATE;
    const CalcResult accounting = session_.account_transfer(bytes);
    if (accounting != CALC_OK) {
        return accounting;
    }

    std::size_t transmit_remaining = bytes;
    std::size_t receive_remaining = bytes;
    std::size_t transmit_offset{};
    std::size_t receive_offset{};
    auto* const transmit_fifo = reinterpret_cast<io_rw_8*>(&pio_->txf[state_machine_]);
    auto* const receive_fifo = reinterpret_cast<const io_ro_8*>(&pio_->rxf[state_machine_]);
    const absolute_time_t deadline = make_timeout_time_ms(transfer_timeout_ms);

    while (transmit_remaining != 0U || receive_remaining != 0U) {
        bool progressed = false;
        if (transmit_remaining != 0U && !pio_sm_is_tx_fifo_full(pio_, state_machine_)) {
            *transmit_fifo = transmit == nullptr ? 0xffU : transmit[transmit_offset];
            ++transmit_offset;
            --transmit_remaining;
            progressed = true;
        }
        if (receive_remaining != 0U && !pio_sm_is_rx_fifo_empty(pio_, state_machine_)) {
            const std::uint8_t value = *receive_fifo;
            if (receive != nullptr) {
                receive[receive_offset] = value;
            }
            ++receive_offset;
            --receive_remaining;
            progressed = true;
        }
        if (!progressed) {
            if (time_reached(deadline)) {
                static_cast<void>(session_.fail(CALC_ERROR_IO));
                abort_transaction();
                return CALC_ERROR_IO;
            }
            tight_loop_contents();
        }
    }
    return CALC_OK;
}

CalcResult AccessorySpi::end_transaction() {
    if (ticket_ == 0U) return CALC_ERROR_INVALID_STATE;
    const CalcResult result = session_.finish();
    gpio_put(board::accessory_spi_cs_pin, true);
    const CalcResult ended = expansion_bus().end(ticket_);
    ticket_ = 0U;
    return result != CALC_OK ? result : ended;
}

CalcResult AccessorySpi::execute(const CalcAccessorySpiTransfer& transfer) {
    if (transfer.struct_size < sizeof(transfer) || transfer.mode != 0U ||
        transfer.bit_order != 0U || transfer.flags != 0U ||
        transfer.timeout_milliseconds == 0U || transfer.size == 0U ||
        (transfer.transmit_data == nullptr && transfer.receive_data == nullptr))
        return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult result = initialize({transfer.clock_hz, accessory::SpiMode::mode0});
    if (result != CALC_OK) return result;
    result = begin_transaction();
    if (result == CALC_OK) {
        result = this->transfer(static_cast<const std::uint8_t*>(transfer.transmit_data),
                                static_cast<std::uint8_t*>(transfer.receive_data), transfer.size);
    }
    if (result == CALC_OK) result = end_transaction();
    else abort_transaction();
    shutdown();
    return result;
}

void AccessorySpi::abort_transaction() {
    if (lease_ == 0U) return;
    if (pio_ != nullptr) {
        pio_sm_clear_fifos(pio_, state_machine_);
    }
    gpio_put(board::accessory_spi_cs_pin, true);
    session_.abort();
    if (ticket_ != 0U) {
        static_cast<void>(expansion_bus().end(ticket_));
        ticket_ = 0U;
    }
}

void AccessorySpi::shutdown() {
    // An unowned HAL must not reset another client's pins on a failed open.
    if (lease_ == 0U) return;
    abort_transaction();
    if (pio_ != nullptr) {
        gpio_put(board::accessory_spi_cs_pin, true);
        pio_sm_set_enabled(pio_, state_machine_, false);
        pio_remove_program_and_unclaim_sm(
            &picoos_accessory_spi_program, pio_, state_machine_, program_offset_);
        pio_ = nullptr;
    }
    leave_pins_safe();
    session_.shutdown();
    actual_clock_hz_ = 0U;
    static_cast<void>(expansion_bus().release(lease_));
    lease_ = 0U;
}

bool AccessorySpi::available() const {
    return pio_ != nullptr && session_.state() != accessory::SpiState::unavailable;
}

void AccessorySpi::leave_pins_safe() {
    gpio_set_function(board::accessory_spi_sck_pin, GPIO_FUNC_SIO);
    gpio_set_dir(board::accessory_spi_sck_pin, GPIO_IN);
    gpio_disable_pulls(board::accessory_spi_sck_pin);
    gpio_set_function(board::accessory_spi_mosi_pin, GPIO_FUNC_SIO);
    gpio_set_dir(board::accessory_spi_mosi_pin, GPIO_IN);
    gpio_disable_pulls(board::accessory_spi_mosi_pin);
    gpio_set_function(board::accessory_spi_miso_pin, GPIO_FUNC_SIO);
    gpio_set_dir(board::accessory_spi_miso_pin, GPIO_IN);
    gpio_disable_pulls(board::accessory_spi_miso_pin);
    gpio_set_function(board::accessory_spi_cs_pin, GPIO_FUNC_SIO);
    gpio_set_dir(board::accessory_spi_cs_pin, GPIO_OUT);
    gpio_put(board::accessory_spi_cs_pin, true);
}

AccessorySpi& accessory_spi() {
    static AccessorySpi instance;
    return instance;
}

}  // namespace calc::hal
