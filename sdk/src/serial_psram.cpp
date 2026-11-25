#include <calc/serial_psram.hpp>
#include <algorithm>

namespace calc::memory::serial {
namespace {
Frame make_frame(const std::array<std::uint8_t, 8>& wire, const unsigned bytes) {
    Frame result{};
    result.bits = bytes * 8U;
    result.rx_words = result.bits / 32U + 1U; // terminal PUSH, even for a full word
    result.tx[0] = result.bits - 1U;
    for (unsigned i = 0U; i < bytes; ++i)
        result.tx[1U + i / 4U] |= static_cast<std::uint32_t>(wire[i]) << (24U - (i % 4U) * 8U);
    return result;
}
bool valid_burst(const std::uint32_t offset, const std::size_t bytes) {
    return bytes != 0U && bytes <= burst_bytes && offset < capacity &&
           bytes <= capacity - offset && bytes <= 1024U - (offset % 1024U);
}
std::array<std::uint8_t, 8> header(const std::uint8_t command, const std::uint32_t offset) {
    return {command, static_cast<std::uint8_t>(offset >> 16U),
            static_cast<std::uint8_t>(offset >> 8U), static_cast<std::uint8_t>(offset), 0, 0, 0, 0};
}
}
CalcResult timing(const std::uint32_t system_hz, Timing& result) {
    result = {};
    // Integer divider avoids fractional-clock duty-cycle jitter. The six-cycle
    // loop has equal high/low halves. Reject clocks too slow for refresh.
    if (system_hz < 60'000'000U || system_hz > 300'000'000U)
        return CALC_ERROR_UNSUPPORTED;
    const auto divider = (system_hz + 119'999'999U) / 120'000'000U;
    const auto cycles = selected_overhead_cycles + 64U * cycles_per_bit;
    const auto ns = (static_cast<std::uint64_t>(cycles) * divider * 1'000'000'000ULL + system_hz - 1U) / system_hz;
    if (ns > 7'000U) return CALC_ERROR_UNSUPPORTED;
    result = {system_hz, static_cast<std::uint16_t>(divider), system_hz / divider / cycles_per_bit,
              static_cast<std::uint32_t>(ns)};
    return CALC_OK;
}
CalcResult read_frame(const std::uint32_t offset, const std::size_t bytes, Frame& frame) {
    frame = {};
    if (!valid_burst(offset, bytes)) return CALC_ERROR_INVALID_ARGUMENT;
    frame = make_frame(header(0x03U, offset), 4U + static_cast<unsigned>(bytes));
    return CALC_OK;
}
CalcResult write_frame(const std::uint32_t offset, const void* data, const std::size_t bytes, Frame& frame) {
    frame = {};
    if (!valid_burst(offset, bytes) || data == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto wire = header(0x02U, offset);
    const auto* source = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < bytes; ++i) wire[4U + i] = source[i];
    frame = make_frame(wire, 4U + static_cast<unsigned>(bytes));
    return CALC_OK;
}
Frame reset_enable_frame() { return make_frame(header(0x66U, 0), 1U); }
Frame reset_frame() { return make_frame(header(0x99U, 0), 1U); }
Frame identity_frame() { return make_frame(header(0x9fU, 0), 8U); }
bool valid_frame(const Frame& frame) {
    if (frame.bits < 8U || frame.bits > 64U || frame.bits % 8U != 0U ||
        frame.tx[0] != frame.bits - 1U || frame.rx_words != frame.bits / 32U + 1U || frame.tx[3] != 0U)
        return false;
    const auto command = frame.tx[1] >> 24U;
    if (command == 0x66U || command == 0x99U)
        return frame.bits == 8U && (frame.tx[1] & 0xffffffU) == 0U && frame.tx[2] == 0U;
    if (command == 0x9fU)
        return frame.bits == 64U && (frame.tx[1] & 0xffffffU) == 0U && frame.tx[2] == 0U;
    if ((command != 0x03U && command != 0x02U) || frame.bits <= 32U) return false;
    const auto bytes = (frame.bits - 32U) / 8U;
    if (!valid_burst(frame.tx[1] & 0xffffffU, bytes)) return false;
    if (command == 0x03U) return frame.tx[2] == 0U;
    return bytes == 4U || (frame.tx[2] & ((1U << ((4U - bytes) * 8U)) - 1U)) == 0U;
}
CalcResult unpack(const Frame& frame, const std::uint32_t* received, const std::size_t words,
                  void* destination, const std::size_t bytes) {
    if (received == nullptr || destination == nullptr || bytes == 0U || bytes > burst_bytes ||
        frame.bits != (4U + bytes) * 8U || words != frame.bits / 32U + 1U || words != frame.rx_words)
        return CALC_ERROR_INVALID_ARGUMENT;
    auto* out = static_cast<std::uint8_t*>(destination);
    // First 32 received bits coincide with command/address. A partial ISR is
    // left-shifted, hence its valid payload occupies the low bytes.
    for (std::size_t i = 0; i < bytes; ++i)
        out[i] = static_cast<std::uint8_t>(received[1] >> ((bytes - 1U - i) * 8U));
    return CALC_OK;
}
std::size_t next_burst(const std::uint32_t offset, const std::size_t remaining) {
    if (offset >= capacity) return 0U;
    return std::min({remaining, burst_bytes, static_cast<std::size_t>(1024U - offset % 1024U),
                     static_cast<std::size_t>(capacity - offset)});
}
bool valid_span(const std::uint32_t offset, const void* data, const std::size_t bytes) {
    return data != nullptr && bytes != 0U && bytes <= 4096U && offset < capacity && bytes <= capacity - offset;
}
CalcResult Device::exchange(const Frame& frame, std::array<std::uint32_t, 3>& rx) {
    rx = {};
    const CalcResult result = transport_.exchange(transport_.context, frame, rx);
    transport_.delay_us(transport_.context, 1U); // CE-high guard, including failure
    if (result != CALC_OK) healthy_ = false;
    return result;
}
CalcResult Device::initialize(std::array<std::uint8_t, 4>& identity) {
    healthy_ = false;
    identity = {};
    if (transport_.exchange == nullptr || transport_.delay_us == nullptr) return CALC_ERROR_INVALID_STATE;
    transport_.delay_us(transport_.context, 150U);
    std::array<std::uint32_t, 3> rx{};
    CalcResult result = exchange(reset_enable_frame(), rx);
    if (result == CALC_OK) result = exchange(reset_frame(), rx);
    transport_.delay_us(transport_.context, 150U);
    if (result == CALC_OK) result = exchange(identity_frame(), rx);
    if (result != CALC_OK) return result;
    result = unpack(identity_frame(), rx.data(), 3U, identity.data(), identity.size());
    if (result != CALC_OK) return result;
    // Manufacturer 0x0d, KGD 0x5d: datasheet figure 6-7. Reject wrong/stuck lines; raw
    // identity remains available to the restricted physical test for review.
    if (identity[0] != 0x0dU || identity[1] != 0x5dU) return CALC_ERROR_IO;
    healthy_ = true;
    return CALC_OK;
}
CalcResult Device::read(const std::uint32_t offset, void* data, const std::size_t bytes) {
    if (!valid_span(offset, data, bytes)) return CALC_ERROR_INVALID_ARGUMENT;
    if (!healthy_) return CALC_ERROR_INVALID_STATE;
    auto* out = static_cast<std::uint8_t*>(data);
    for (std::size_t done = 0; done < bytes;) {
        const auto address = offset + static_cast<std::uint32_t>(done);
        const auto count = next_burst(address, bytes - done);
        Frame frame{};
        CalcResult result = read_frame(address, count, frame);
        std::array<std::uint32_t, 3> rx{};
        if (result == CALC_OK) result = exchange(frame, rx);
        if (result == CALC_OK) result = unpack(frame, rx.data(), frame.rx_words, out + done, count);
        if (result != CALC_OK) { healthy_ = false; return result; }
        done += count;
    }
    return CALC_OK;
}
CalcResult Device::write(const std::uint32_t offset, const void* data, const std::size_t bytes) {
    if (!valid_span(offset, data, bytes)) return CALC_ERROR_INVALID_ARGUMENT;
    if (!healthy_) return CALC_ERROR_INVALID_STATE;
    const auto* source = static_cast<const std::uint8_t*>(data);
    for (std::size_t done = 0; done < bytes;) {
        const auto address = offset + static_cast<std::uint32_t>(done);
        const auto count = next_burst(address, bytes - done);
        Frame frame{};
        CalcResult result = write_frame(address, source + done, count, frame);
        std::array<std::uint32_t, 3> rx{};
        if (result == CALC_OK) result = exchange(frame, rx);
        if (result != CALC_OK) { healthy_ = false; return result; }
        done += count;
    }
    return CALC_OK;
}
}
