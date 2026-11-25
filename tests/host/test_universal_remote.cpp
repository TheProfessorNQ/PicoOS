#include "remote_model.hpp"

#include <array>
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
    using namespace picoos::remote;
    Signal nec{};
    Signal samsung{};
    Signal sony{};
    require(encode_nec(0x10U, 0x20U, nec) && nec.duration_count == 68U,
            "NEC encoder emits bounded even mark/space frame");
    require(encode_samsung(0xe0e040bfU, samsung) && samsung.duration_count == 68U,
            "Samsung encoder emits bounded frame");
    require(encode_sony_sirc12(0x15U, 0x01U, sony) && sony.duration_count == 26U &&
                sony.carrier_hz == 40'000U,
            "Sony SIRC encoder emits bounded frame");

    Signal jittered = nec;
    jittered.protocol = Protocol::raw;
    nec.protocol = Protocol::raw;
    jittered.durations[3] += 20U;
    Signal normalized{};
    require(normalize_pair(nec, jittered, normalized) && normalized.protocol == Protocol::raw,
            "two stable learning captures normalize");
    jittered.durations[3] += 1'000U;
    require(!normalize_pair(nec, jittered, normalized),
            "unstable captures are rejected");

    constexpr std::array<MacroStep, 2U> macro{{{1U, 250U}, {2U, 500U}}};
    require(valid_macro(macro), "bounded macro is accepted");
    constexpr std::array<MacroStep, 1U> bad_macro{{{0U, 0U}}};
    require(!valid_macro(bad_macro), "macro rejects invalid device reference");

    Store store{};
    Device* device = store.add("Living Room TV");
    require(device != nullptr, "saved device is added");
    device->power = nec;
    std::array<std::uint8_t, encoded_capacity> bytes{};
    std::size_t size{};
    require(encode_store(store, bytes, size), "device store encodes explicitly");
    Store decoded{};
    require(decode_store(std::span<const std::uint8_t>(bytes.data(), size), decoded) &&
                decoded.count == 1U && decoded.devices[0].name_view() == "Living Room TV" &&
                decoded.devices[0].power.duration_count == nec.duration_count,
            "device store round trips");
    bytes[size - 1U] ^= 0x80U;
    require(!decode_store(std::span<const std::uint8_t>(bytes.data(), size), decoded),
            "corrupt device store is rejected");

    std::cout << "Universal remote model tests passed\n";
    return 0;
}
