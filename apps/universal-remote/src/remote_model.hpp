#ifndef PICOOS_UNIVERSAL_REMOTE_MODEL_HPP
#define PICOOS_UNIVERSAL_REMOTE_MODEL_HPP

#include <calc/api.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace picoos::remote {

constexpr std::size_t maximum_devices = 4U;
constexpr std::size_t maximum_name_bytes = 24U;
constexpr std::size_t maximum_durations = 128U;
constexpr std::size_t encoded_capacity = 4'096U;
constexpr std::size_t maximum_macro_steps = 16U;
constexpr std::uint32_t maximum_macro_delay_milliseconds = 10'000U;
constexpr std::uint32_t maximum_macro_total_milliseconds = 60'000U;

enum class Protocol : std::uint8_t { raw = 0U, nec = 1U, samsung = 2U, sony_sirc = 3U };

struct Signal {
    Protocol protocol{Protocol::raw};
    std::uint32_t carrier_hz{38'000U};
    std::uint32_t duty_per_mille{333U};
    std::array<std::uint32_t, maximum_durations> durations{};
    std::size_t duration_count{};
};

struct Device {
    std::uint32_t id{};
    std::array<char, maximum_name_bytes + 1U> name{};
    std::size_t name_length{};
    Signal power{};

    bool set_name(const std::string_view value) {
        if (value.empty() || value.size() > maximum_name_bytes) return false;
        name = {};
        std::copy(value.begin(), value.end(), name.begin());
        name_length = value.size();
        return true;
    }
    [[nodiscard]] std::string_view name_view() const { return {name.data(), name_length}; }
};

struct Store {
    std::array<Device, maximum_devices> devices{};
    std::size_t count{};

    Device* add(const std::string_view name) {
        if (count == devices.size()) return nullptr;
        Device& device = devices[count];
        device = {};
        device.id = static_cast<std::uint32_t>(count + 1U);
        if (!device.set_name(name)) return nullptr;
        ++count;
        return &device;
    }
};

struct MacroStep {
    std::uint32_t device_id{};
    std::uint32_t delay_milliseconds{};
};

inline bool valid_signal(const Signal& signal) {
    if (signal.carrier_hz < 20'000U || signal.carrier_hz > 80'000U ||
        signal.duty_per_mille < 100U || signal.duty_per_mille > 500U ||
        signal.duration_count < 2U || signal.duration_count > maximum_durations ||
        (signal.duration_count & 1U) != 0U) {
        return false;
    }
    for (std::size_t index = 0U; index < signal.duration_count; ++index) {
        if (signal.durations[index] < 10U || signal.durations[index] > 1'000'000U) return false;
    }
    return true;
}

inline bool encode_nec(const std::uint8_t address, const std::uint8_t command,
                       Signal& signal) {
    signal = {};
    signal.protocol = Protocol::nec;
    signal.carrier_hz = 38'000U;
    signal.duty_per_mille = 333U;
    signal.durations[0] = 9'000U;
    signal.durations[1] = 4'500U;
    const std::uint32_t data = static_cast<std::uint32_t>(address) |
        (static_cast<std::uint32_t>(address ^ 0xffU) << 8U) |
        (static_cast<std::uint32_t>(command) << 16U) |
        (static_cast<std::uint32_t>(command ^ 0xffU) << 24U);
    std::size_t output = 2U;
    for (std::uint32_t bit = 0U; bit < 32U; ++bit) {
        signal.durations[output++] = 560U;
        signal.durations[output++] = (data & (UINT32_C(1) << bit)) != 0U ? 1'690U : 560U;
    }
    signal.durations[output++] = 560U;
    signal.durations[output++] = 40'000U;
    signal.duration_count = output;
    return valid_signal(signal);
}

inline bool encode_samsung(const std::uint32_t data, Signal& signal) {
    signal = {};
    signal.protocol = Protocol::samsung;
    signal.carrier_hz = 38'000U;
    signal.duty_per_mille = 333U;
    signal.durations[0] = 4'500U;
    signal.durations[1] = 4'500U;
    std::size_t output = 2U;
    for (std::uint32_t bit = 0U; bit < 32U; ++bit) {
        signal.durations[output++] = 560U;
        signal.durations[output++] = (data & (UINT32_C(1) << bit)) != 0U ? 1'690U : 560U;
    }
    signal.durations[output++] = 560U;
    signal.durations[output++] = 40'000U;
    signal.duration_count = output;
    return valid_signal(signal);
}

inline bool encode_sony_sirc12(const std::uint8_t command, const std::uint8_t address,
                               Signal& signal) {
    signal = {};
    signal.protocol = Protocol::sony_sirc;
    signal.carrier_hz = 40'000U;
    signal.duty_per_mille = 333U;
    signal.durations[0] = 2'400U;
    signal.durations[1] = 600U;
    const std::uint16_t data = static_cast<std::uint16_t>(command & 0x7fU) |
                               static_cast<std::uint16_t>((address & 0x1fU) << 7U);
    std::size_t output = 2U;
    for (std::uint32_t bit = 0U; bit < 12U; ++bit) {
        signal.durations[output++] = (data & (UINT16_C(1) << bit)) != 0U ? 1'200U : 600U;
        signal.durations[output++] = 600U;
    }
    signal.duration_count = output;
    return valid_signal(signal);
}

inline bool normalize_pair(const Signal& first, const Signal& second, Signal& normalized,
                           const std::uint32_t tolerance_per_mille = 200U) {
    if (!valid_signal(first) || !valid_signal(second) ||
        first.duration_count != second.duration_count || tolerance_per_mille > 500U) {
        return false;
    }
    const std::uint32_t carrier_difference = first.carrier_hz > second.carrier_hz
        ? first.carrier_hz - second.carrier_hz : second.carrier_hz - first.carrier_hz;
    if (carrier_difference > 2'000U) return false;
    normalized = {};
    normalized.protocol = Protocol::raw;
    normalized.carrier_hz = (first.carrier_hz + second.carrier_hz) / 2U;
    normalized.duty_per_mille = (first.duty_per_mille + second.duty_per_mille) / 2U;
    normalized.duration_count = first.duration_count;
    for (std::size_t index = 0U; index < first.duration_count; ++index) {
        const std::uint32_t left = first.durations[index];
        const std::uint32_t right = second.durations[index];
        const std::uint32_t average = (left + right) / 2U;
        const std::uint32_t difference = left > right ? left - right : right - left;
        const std::uint32_t tolerance = std::max<std::uint32_t>(100U,
            static_cast<std::uint32_t>((static_cast<std::uint64_t>(average) *
                                        tolerance_per_mille) / 1'000U));
        if (difference > tolerance) return false;
        normalized.durations[index] = average;
    }
    return valid_signal(normalized);
}

inline bool valid_macro(const std::span<const MacroStep> steps) {
    if (steps.empty() || steps.size() > maximum_macro_steps) return false;
    std::uint32_t total{};
    for (const MacroStep& step : steps) {
        if (step.device_id == 0U || step.delay_milliseconds > maximum_macro_delay_milliseconds ||
            step.delay_milliseconds > maximum_macro_total_milliseconds - total) {
            return false;
        }
        total += step.delay_milliseconds;
    }
    return total <= maximum_macro_total_milliseconds;
}

inline std::uint32_t crc32(const std::span<const std::uint8_t> bytes) {
    std::uint32_t crc = 0xffffffffU;
    for (const std::uint8_t byte : bytes) {
        crc ^= byte;
        for (std::uint32_t bit = 0U; bit < 8U; ++bit) {
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xedb88320U : 0U);
        }
    }
    return ~crc;
}

inline void write_u16(std::span<std::uint8_t> bytes, const std::size_t offset,
                      const std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
}

inline void write_u32(std::span<std::uint8_t> bytes, const std::size_t offset,
                      const std::uint32_t value) {
    for (std::size_t index = 0U; index < 4U; ++index) {
        bytes[offset + index] = static_cast<std::uint8_t>(value >> (index * 8U));
    }
}

inline std::uint16_t read_u16(const std::span<const std::uint8_t> bytes,
                              const std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(bytes[offset + 1U] << 8U);
}

inline std::uint32_t read_u32(const std::span<const std::uint8_t> bytes,
                              const std::size_t offset) {
    std::uint32_t value{};
    for (std::size_t index = 0U; index < 4U; ++index) {
        value |= static_cast<std::uint32_t>(bytes[offset + index]) << (index * 8U);
    }
    return value;
}

inline bool encode_store(const Store& store, std::span<std::uint8_t> output,
                         std::size_t& size) {
    size = 0U;
    if (store.count > maximum_devices || output.size() < 16U) return false;
    std::size_t required = 12U + 4U;
    for (std::size_t index = 0U; index < store.count; ++index) {
        const Device& device = store.devices[index];
        if (device.id == 0U || device.name_length == 0U ||
            device.name_length > maximum_name_bytes || !valid_signal(device.power) ||
            device.power.duration_count > (encoded_capacity - required) / 4U) return false;
        required += 20U + device.name_length + device.power.duration_count * 4U;
    }
    if (required > output.size() || required > encoded_capacity) return false;
    std::fill(output.begin(), output.begin() + static_cast<std::ptrdiff_t>(required),
              std::uint8_t{});
    output[0] = 'I'; output[1] = 'R'; output[2] = 'E'; output[3] = 'M';
    write_u16(output, 4U, 1U);
    write_u16(output, 6U, static_cast<std::uint16_t>(store.count));
    write_u32(output, 8U, static_cast<std::uint32_t>(required - 16U));
    std::size_t cursor = 12U;
    for (std::size_t index = 0U; index < store.count; ++index) {
        const Device& device = store.devices[index];
        write_u32(output, cursor, device.id); cursor += 4U;
        output[cursor++] = static_cast<std::uint8_t>(device.name_length);
        output[cursor++] = static_cast<std::uint8_t>(device.power.protocol);
        write_u16(output, cursor, 0U); cursor += 2U;
        write_u32(output, cursor, device.power.carrier_hz); cursor += 4U;
        write_u32(output, cursor, device.power.duty_per_mille); cursor += 4U;
        write_u16(output, cursor, static_cast<std::uint16_t>(device.power.duration_count));
        cursor += 2U;
        write_u16(output, cursor, 0U); cursor += 2U;
        std::copy_n(device.name.begin(), device.name_length,
                    output.begin() + static_cast<std::ptrdiff_t>(cursor));
        cursor += device.name_length;
        for (std::size_t duration = 0U; duration < device.power.duration_count; ++duration) {
            write_u32(output, cursor, device.power.durations[duration]);
            cursor += 4U;
        }
    }
    write_u32(output, cursor, crc32(output.first(cursor)));
    size = cursor + 4U;
    return size == required;
}

inline bool decode_store(const std::span<const std::uint8_t> input, Store& store) {
    store = {};
    if (input.size() < 16U || input.size() > encoded_capacity || input[0] != 'I' ||
        input[1] != 'R' || input[2] != 'E' || input[3] != 'M' ||
        read_u16(input, 4U) != 1U) return false;
    const std::size_t count = read_u16(input, 6U);
    if (count > maximum_devices || read_u32(input, 8U) != input.size() - 16U ||
        read_u32(input, input.size() - 4U) != crc32(input.first(input.size() - 4U))) {
        return false;
    }
    std::size_t cursor = 12U;
    for (std::size_t index = 0U; index < count; ++index) {
        if (cursor > input.size() - 20U - 4U) return false;
        Device device{};
        device.id = read_u32(input, cursor); cursor += 4U;
        const std::size_t name_length = input[cursor++];
        const std::uint8_t protocol = input[cursor++];
        if (read_u16(input, cursor) != 0U) return false;
        cursor += 2U;
        device.power.carrier_hz = read_u32(input, cursor); cursor += 4U;
        device.power.duty_per_mille = read_u32(input, cursor); cursor += 4U;
        const std::size_t duration_count = read_u16(input, cursor); cursor += 2U;
        if (read_u16(input, cursor) != 0U) return false;
        cursor += 2U;
        if (device.id == 0U || name_length == 0U || name_length > maximum_name_bytes ||
            protocol > static_cast<std::uint8_t>(Protocol::sony_sirc) ||
            duration_count > maximum_durations ||
            name_length > input.size() - 4U - cursor ||
            duration_count > (input.size() - 4U - cursor - name_length) / 4U) return false;
        device.name_length = name_length;
        std::copy_n(input.begin() + static_cast<std::ptrdiff_t>(cursor), name_length,
                    device.name.begin());
        cursor += name_length;
        device.power.protocol = static_cast<Protocol>(protocol);
        device.power.duration_count = duration_count;
        for (std::size_t duration = 0U; duration < duration_count; ++duration) {
            device.power.durations[duration] = read_u32(input, cursor);
            cursor += 4U;
        }
        if (!valid_signal(device.power)) return false;
        store.devices[index] = device;
    }
    if (cursor != input.size() - 4U) return false;
    store.count = count;
    return true;
}

}  // namespace picoos::remote

#endif
