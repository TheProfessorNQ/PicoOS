#ifndef CALC_ACCESSORY_SPI_HPP
#define CALC_ACCESSORY_SPI_HPP

#include <calc/api.h>

#include <cstddef>
#include <cstdint>

namespace calc::accessory {

inline constexpr std::uint32_t spi_minimum_clock_hz = 100'000U;
inline constexpr std::uint32_t spi_maximum_clock_hz = 20'000'000U;
inline constexpr std::size_t spi_maximum_chunk_bytes = 4'096U;
inline constexpr std::size_t spi_maximum_transaction_bytes = 65'535U;

enum class SpiMode : std::uint8_t {
    mode0 = 0U,
};

struct SpiConfiguration {
    std::uint32_t clock_hz{1'000'000U};
    SpiMode mode{SpiMode::mode0};
};

enum class SpiState : std::uint8_t {
    unavailable,
    idle,
    selected,
    faulted,
};

[[nodiscard]] CalcResult validate_spi_configuration(const SpiConfiguration& configuration);

/*
 * Hardware-independent transaction guard used by the resident accessory SPI
 * backend. It deliberately is not an application ABI: physical pins and the
 * PIO state machine remain PicoOS-owned implementation details.
 */
class SpiSession final {
public:
    [[nodiscard]] CalcResult configure(const SpiConfiguration& configuration);
    [[nodiscard]] CalcResult begin();
    [[nodiscard]] CalcResult account_transfer(std::size_t bytes);
    [[nodiscard]] CalcResult finish();
    [[nodiscard]] CalcResult fail(CalcResult result);
    void abort();
    void shutdown();

    [[nodiscard]] SpiState state() const { return state_; }
    [[nodiscard]] const SpiConfiguration& configuration() const { return configuration_; }
    [[nodiscard]] std::size_t transaction_bytes() const { return transaction_bytes_; }
    [[nodiscard]] CalcResult fault_result() const { return fault_result_; }

private:
    SpiConfiguration configuration_{};
    SpiState state_{SpiState::unavailable};
    std::size_t transaction_bytes_{};
    CalcResult fault_result_{CALC_OK};
};

}  // namespace calc::accessory

#endif
