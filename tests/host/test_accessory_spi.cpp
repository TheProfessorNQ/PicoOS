#include <calc/accessory_spi.hpp>

#include <cstdlib>
#include <iostream>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    using calc::accessory::SpiConfiguration;
    using calc::accessory::SpiSession;
    using calc::accessory::SpiState;

    require(calc::accessory::validate_spi_configuration(
                SpiConfiguration{calc::accessory::spi_minimum_clock_hz}) == CALC_OK,
            "minimum SPI clock is accepted");
    require(calc::accessory::validate_spi_configuration(
                SpiConfiguration{calc::accessory::spi_maximum_clock_hz}) == CALC_OK,
            "maximum SPI clock is accepted");
    require(calc::accessory::validate_spi_configuration(
                SpiConfiguration{calc::accessory::spi_minimum_clock_hz - 1U}) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "too-slow SPI clock is rejected");
    require(calc::accessory::validate_spi_configuration(
                SpiConfiguration{calc::accessory::spi_maximum_clock_hz + 1U}) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "too-fast SPI clock is rejected");

    SpiSession session;
    require(session.begin() == CALC_ERROR_UNSUPPORTED,
            "unconfigured SPI session is unavailable");
    require(session.configure(SpiConfiguration{8'000'000U}) == CALC_OK &&
                session.state() == SpiState::idle,
            "valid SPI session configures idle");
    require(session.account_transfer(1U) == CALC_ERROR_INVALID_STATE,
            "transfer outside a transaction is rejected");
    require(session.begin() == CALC_OK && session.state() == SpiState::selected,
            "SPI transaction selects the device");
    require(session.begin() == CALC_ERROR_INVALID_STATE,
            "a second transaction cannot overlap");
    require(session.configure(SpiConfiguration{1'000'000U}) == CALC_ERROR_INVALID_STATE,
            "configuration cannot change while selected");
    require(session.account_transfer(0U) == CALC_ERROR_INVALID_ARGUMENT,
            "zero-byte chunk is rejected");
    require(session.account_transfer(calc::accessory::spi_maximum_chunk_bytes + 1U) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "oversized chunk is rejected");

    std::size_t transferred{};
    while (transferred + calc::accessory::spi_maximum_chunk_bytes <=
           calc::accessory::spi_maximum_transaction_bytes) {
        require(session.account_transfer(calc::accessory::spi_maximum_chunk_bytes) == CALC_OK,
                "bounded SPI chunk is accepted");
        transferred += calc::accessory::spi_maximum_chunk_bytes;
    }
    const std::size_t remainder =
        calc::accessory::spi_maximum_transaction_bytes - transferred;
    require(session.account_transfer(remainder) == CALC_OK &&
                session.transaction_bytes() ==
                    calc::accessory::spi_maximum_transaction_bytes,
            "transaction reaches its exact byte bound");
    require(session.account_transfer(1U) == CALC_ERROR_INVALID_ARGUMENT,
            "transaction cannot exceed its byte bound");
    require(session.finish() == CALC_OK && session.state() == SpiState::idle &&
                session.transaction_bytes() == 0U,
            "finished transaction returns idle and clears accounting");

    require(session.begin() == CALC_OK &&
                session.fail(CALC_ERROR_IO) == CALC_OK &&
                session.state() == SpiState::faulted &&
                session.fault_result() == CALC_ERROR_IO,
            "transport failure becomes a recorded fault");
    require(session.begin() == CALC_ERROR_INVALID_STATE,
            "faulted transport cannot begin another transaction");
    session.abort();
    require(session.state() == SpiState::idle && session.fault_result() == CALC_OK,
            "abort restores a safe reusable idle state");

    require(session.begin() == CALC_OK, "recovered session begins again");
    session.abort();
    require(session.state() == SpiState::idle,
            "abort de-selects an active transaction");
    session.shutdown();
    require(session.state() == SpiState::unavailable &&
                session.begin() == CALC_ERROR_UNSUPPORTED,
            "shutdown makes the transport unavailable");

    std::cout << "Accessory SPI transaction tests passed\n";
    return 0;
}
