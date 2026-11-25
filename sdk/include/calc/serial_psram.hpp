#ifndef CALC_SERIAL_PSRAM_HPP
#define CALC_SERIAL_PSRAM_HPP
#include <calc/api.h>
#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::memory::serial {
// Private resident wire protocol, not a public application ABI.
inline constexpr std::uint32_t capacity = 8U * 1024U * 1024U;
inline constexpr std::size_t burst_bytes = 4U;
inline constexpr unsigned cycles_per_bit = 6U;
inline constexpr unsigned selected_overhead_cycles = 9U;
struct Frame {
    // Count, first/second wire words, and spare autopull word. All four must
    // be queued before enabling the SM; RX is empty and never joined to TX.
    std::array<std::uint32_t, 4> tx{};
    unsigned bits{};
    unsigned rx_words{};
};
struct Timing {
    std::uint32_t system_hz{};
    std::uint16_t divider{};
    std::uint32_t spi_hz{};
    std::uint32_t maximum_selected_ns{};
};
CalcResult timing(std::uint32_t system_hz, Timing& result);
bool valid_frame(const Frame& frame);
CalcResult read_frame(std::uint32_t offset, std::size_t bytes, Frame& frame);
CalcResult write_frame(std::uint32_t offset, const void* data, std::size_t bytes, Frame& frame);
Frame reset_enable_frame();
Frame reset_frame();
Frame identity_frame();
CalcResult unpack(const Frame& frame, const std::uint32_t* received,
                  std::size_t words, void* destination, std::size_t bytes);
std::size_t next_burst(std::uint32_t offset, std::size_t remaining);
bool valid_span(std::uint32_t offset, const void* data, std::size_t bytes);

// A synchronous transport returns only after CE is high, including failures.
// Caller owns a Coordinator memory transaction throughout protocol operations.
struct Transport {
    void* context{};
    CalcResult (*exchange)(void*, const Frame&, std::array<std::uint32_t, 3>&){};
    void (*delay_us)(void*, std::uint32_t){};
};
class Device final {
public:
    explicit Device(Transport transport) : transport_(transport) {}
    CalcResult initialize(std::array<std::uint8_t, 4>& identity);
    CalcResult read(std::uint32_t offset, void* data, std::size_t bytes);
    CalcResult write(std::uint32_t offset, const void* data, std::size_t bytes);
    void invalidate() { healthy_ = false; }
    bool healthy() const { return healthy_; }
private:
    CalcResult exchange(const Frame& frame, std::array<std::uint32_t, 3>& rx);
    Transport transport_;
    bool healthy_{};
};
}
#endif
