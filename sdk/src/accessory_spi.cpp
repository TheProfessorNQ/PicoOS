#include <calc/accessory_spi.hpp>

namespace calc::accessory {

CalcResult validate_spi_configuration(const SpiConfiguration& configuration) {
    if (configuration.mode != SpiMode::mode0 ||
        configuration.clock_hz < spi_minimum_clock_hz ||
        configuration.clock_hz > spi_maximum_clock_hz) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    return CALC_OK;
}

CalcResult SpiSession::configure(const SpiConfiguration& configuration) {
    if (state_ == SpiState::selected) {
        return CALC_ERROR_INVALID_STATE;
    }
    const CalcResult validation = validate_spi_configuration(configuration);
    if (validation != CALC_OK) {
        return validation;
    }
    configuration_ = configuration;
    transaction_bytes_ = 0U;
    fault_result_ = CALC_OK;
    state_ = SpiState::idle;
    return CALC_OK;
}

CalcResult SpiSession::begin() {
    if (state_ == SpiState::unavailable) {
        return CALC_ERROR_UNSUPPORTED;
    }
    if (state_ != SpiState::idle) {
        return CALC_ERROR_INVALID_STATE;
    }
    transaction_bytes_ = 0U;
    fault_result_ = CALC_OK;
    state_ = SpiState::selected;
    return CALC_OK;
}

CalcResult SpiSession::account_transfer(const std::size_t bytes) {
    if (state_ != SpiState::selected) {
        return CALC_ERROR_INVALID_STATE;
    }
    if (bytes == 0U || bytes > spi_maximum_chunk_bytes ||
        bytes > spi_maximum_transaction_bytes - transaction_bytes_) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    transaction_bytes_ += bytes;
    return CALC_OK;
}

CalcResult SpiSession::finish() {
    if (state_ != SpiState::selected) {
        return CALC_ERROR_INVALID_STATE;
    }
    state_ = SpiState::idle;
    transaction_bytes_ = 0U;
    return CALC_OK;
}

CalcResult SpiSession::fail(const CalcResult result) {
    if (state_ != SpiState::selected || result >= CALC_OK) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    fault_result_ = result;
    state_ = SpiState::faulted;
    return CALC_OK;
}

void SpiSession::abort() {
    if (state_ != SpiState::unavailable) {
        state_ = SpiState::idle;
    }
    transaction_bytes_ = 0U;
    fault_result_ = CALC_OK;
}

void SpiSession::shutdown() {
    state_ = SpiState::unavailable;
    transaction_bytes_ = 0U;
    fault_result_ = CALC_OK;
}

}  // namespace calc::accessory
