#include <calc/api.h>
#include <calc/capp_discovery.hpp>
#include <calc/capp_format.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>

namespace {

void write_u16(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
}

void write_u32(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    bytes[offset + 2U] = static_cast<std::uint8_t>(value >> 16U);
    bytes[offset + 3U] = static_cast<std::uint8_t>(value >> 24U);
}

std::array<std::uint8_t, CALC_CAPP_HEADER_SIZE_V0> header(const std::uint16_t minor) {
    constexpr std::uint32_t physical_size = 4096U;
    std::array<std::uint8_t, CALC_CAPP_HEADER_SIZE_V0> bytes{};
    std::copy(std::begin(CALC_CAPP_MAGIC), std::end(CALC_CAPP_MAGIC), bytes.begin());
    write_u16(bytes, 4U, 0U);
    write_u16(bytes, 6U, minor);
    write_u32(bytes, 8U, CALC_CAPP_HEADER_SIZE_V0);
    write_u32(bytes, 12U, physical_size);
    write_u32(bytes, 16U, CALC_CAPP_FLAG_EXECUTABLE);
    write_u32(bytes, 20U, CALC_ABI_VERSION);
    write_u32(bytes, 24U, CALC_ABI_VERSION);
    bytes[28U] = 1U;
    write_u32(bytes, 44U, 128U);
    write_u32(bytes, 48U, 48U);
    write_u32(bytes, 52U, 176U);
    write_u32(bytes, 56U, CALC_CAPP_ICON_BYTES_V0);
    write_u32(bytes, 60U, 744U);
    const bool xip_only = minor == 0U || minor == 4U;
    write_u16(bytes, 64U, xip_only ? 3U : 6U);
    write_u16(bytes, 66U, CALC_CAPP_SEGMENT_ENTRY_SIZE_V0);
    if (minor == 2U || minor == 4U) {
        write_u32(bytes, 68U, 936U);
        write_u32(bytes, 72U, 1U);
        write_u16(bytes, 76U, CALC_CAPP_RELOCATION_ENTRY_SIZE_V0);
    }
    write_u16(bytes, 78U, 0U);
    write_u32(bytes, 84U, 4096U);
    write_u32(bytes, 92U, physical_size - 32U);
    write_u16(bytes, 96U, 32U);
    write_u16(bytes, 98U, CALC_CAPP_HASH_SHA256);
    write_u32(bytes, 100U, CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S);
    write_u32(bytes, 104U, xip_only ? CALC_CAPP_EXECUTION_XIP_SLOT_V0
                                       : CALC_CAPP_EXECUTION_HYBRID_V0);
    return bytes;
}

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    constexpr std::uint32_t physical_size = 4096U;
    calc::capp::DiscoveryHeader decoded{};
    auto legacy = header(0U);
    require(calc::capp::decode_discovery_header(legacy, physical_size,
                                                 CALC_ABI_VERSION, decoded),
            "legacy header remains discoverable");
    auto hybrid = header(1U);
    auto requested=hybrid;
    write_u32(requested,16U,CALC_CAPP_FLAG_EXECUTABLE|CALC_CAPP_STARTUP_WIFI|CALC_CAPP_STARTUP_BLUETOOTH);
    require(calc::capp::decode_discovery_header(requested,physical_size,CALC_ABI_VERSION,decoded) &&
            decoded.startup_flags==(CALC_CAPP_STARTUP_WIFI|CALC_CAPP_STARTUP_BLUETOOTH),"combined startup hints");
    for(auto bad:{1U|32U,1U|CALC_CAPP_STARTUP_ETHERNET|CALC_CAPP_STARTUP_WIFI,0U}) {
        write_u32(requested,16U,bad);
        require(!calc::capp::decode_discovery_header(requested,physical_size,CALC_ABI_VERSION,decoded),"unsupported flags rejected");
    }
    require(calc::capp::decode_discovery_header(hybrid, physical_size,
                                                 CALC_ABI_VERSION, decoded),
            "hybrid header is discoverable");
    auto relocatable = header(2U);
    require(calc::capp::decode_discovery_header(relocatable, physical_size,
                                                 CALC_ABI_VERSION, decoded) &&
                decoded.format_minor == 2U && decoded.application_id[0] == 1U,
            "relocatable header is discoverable");
    auto large = header(4U);
    require(calc::capp::decode_discovery_header(large, physical_size, CALC_ABI_VERSION, decoded) &&
                decoded.format_minor == 4U, "relocatable XIP-only header is discoverable");
    write_u32(large, 108U, 4U);
    require(!calc::capp::decode_discovery_header(large, physical_size, CALC_ABI_VERSION, decoded),
            "XIP-only package cannot declare an SRAM entry");

    auto future = relocatable;
    write_u16(future, 6U, 3U);
    require(!calc::capp::decode_discovery_header(future, physical_size,
                                                  CALC_ABI_VERSION, decoded),
            "future minor is rejected");
    auto malformed_relocations = relocatable;
    write_u32(malformed_relocations, 72U, 0U);
    require(!calc::capp::decode_discovery_header(malformed_relocations, physical_size,
                                                  CALC_ABI_VERSION, decoded),
            "minor 2 requires relocation entries");
    auto odd_alternate_entry = hybrid;
    write_u32(odd_alternate_entry, 108U, 1U);
    require(!calc::capp::decode_discovery_header(odd_alternate_entry, physical_size,
                                                  CALC_ABI_VERSION, decoded),
            "odd alternate entry is rejected");
    auto reserved = relocatable;
    reserved[127U] = 1U;
    require(!calc::capp::decode_discovery_header(reserved, physical_size,
                                                  CALC_ABI_VERSION, decoded),
            "nonzero reserved byte is rejected");

    std::cout << "CAPP discovery tests passed\n";
    return 0;
}
