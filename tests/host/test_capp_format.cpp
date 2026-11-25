#include "capp_reader.hpp"
#include "fixture_writer.hpp"
#include <calc/sha256.hpp>

#include <calc/api.h>
#include <calc/capp_format.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

namespace {

constexpr std::uint32_t metadata_offset = 128;
constexpr std::uint32_t metadata_size = 48;
constexpr std::uint32_t icon_offset = 176;
constexpr std::uint32_t segment_table_offset = 744;
constexpr std::uint32_t xip_offset = 1024;
constexpr std::uint32_t xip_size = 256;
constexpr std::uint32_t data_offset = 1280;
constexpr std::uint32_t hash_offset = 1288;
constexpr std::uint32_t file_size = 1320;

void write_u16(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value & 0xffU);
    bytes[offset + 1U] = static_cast<std::uint8_t>((value >> 8U) & 0xffU);
}

void write_u32(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value & 0xffU);
    bytes[offset + 1U] = static_cast<std::uint8_t>((value >> 8U) & 0xffU);
    bytes[offset + 2U] = static_cast<std::uint8_t>((value >> 16U) & 0xffU);
    bytes[offset + 3U] = static_cast<std::uint8_t>((value >> 24U) & 0xffU);
}

void write_text(const std::span<std::uint8_t> bytes, const std::size_t offset,
                const std::string_view text) {
    std::copy(text.begin(), text.end(), bytes.begin() + static_cast<std::ptrdiff_t>(offset));
}

void write_segment(const std::span<std::uint8_t> bytes, const std::size_t offset,
                   const std::uint16_t type, const std::uint16_t flags,
                   const std::uint32_t payload_offset, const std::uint32_t payload_size,
                   const std::uint32_t memory_address, const std::uint32_t memory_size,
                   const std::uint32_t alignment) {
    write_u16(bytes, offset, type);
    write_u16(bytes, offset + 2U, flags);
    write_u32(bytes, offset + 4U, payload_offset);
    write_u32(bytes, offset + 8U, payload_size);
    write_u32(bytes, offset + 12U, memory_address);
    write_u32(bytes, offset + 16U, memory_size);
    write_u32(bytes, offset + 20U, alignment);
}

void seal_package(std::vector<std::uint8_t>& bytes) {
    const auto digest = calc::capp::sha256(std::span<const std::uint8_t>(bytes).first(hash_offset));
    std::copy(digest.begin(), digest.end(), bytes.begin() + hash_offset);
}

std::vector<std::uint8_t> valid_package() {
    std::vector<std::uint8_t> bytes(file_size, 0U);

    std::copy(std::begin(CALC_CAPP_MAGIC), std::end(CALC_CAPP_MAGIC), bytes.begin());
    write_u16(bytes, 4, 0);
    write_u16(bytes, 6, 0);
    write_u32(bytes, 8, CALC_CAPP_HEADER_SIZE_V0);
    write_u32(bytes, 12, file_size);
    write_u32(bytes, 16, CALC_CAPP_FLAG_EXECUTABLE);
    write_u32(bytes, 20, CALC_ABI_VERSION);
    write_u32(bytes, 24, CALC_ABI_VERSION);
    for (std::size_t index = 0; index < CALC_CAPP_APPLICATION_ID_SIZE; ++index) {
        bytes[28U + index] = static_cast<std::uint8_t>(index + 1U);
    }
    write_u32(bytes, 44, metadata_offset);
    write_u32(bytes, 48, metadata_size);
    write_u32(bytes, 52, icon_offset);
    write_u32(bytes, 56, CALC_CAPP_ICON_BYTES_V0);
    write_u32(bytes, 60, segment_table_offset);
    write_u16(bytes, 64, 3);
    write_u16(bytes, 66, CALC_CAPP_SEGMENT_ENTRY_SIZE_V0);
    write_u16(bytes, 78, 0);
    write_u32(bytes, 80, 0);
    write_u32(bytes, 84, 4096);
    write_u32(bytes, 88, 0);
    write_u32(bytes, 92, hash_offset);
    write_u16(bytes, 96, 32);
    write_u16(bytes, 98, CALC_CAPP_HASH_SHA256);
    write_u32(bytes, 100, CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S);
    write_u32(bytes, 104, CALC_CAPP_EXECUTION_XIP_SLOT_V0);

    std::copy(std::begin(CALC_CAPP_METADATA_MAGIC), std::end(CALC_CAPP_METADATA_MAGIC),
              bytes.begin() + metadata_offset);
    write_u32(bytes, metadata_offset + 8U, metadata_size);
    write_u16(bytes, metadata_offset + 12U, 2);
    write_u16(bytes, metadata_offset + 16U, CALC_CAPP_METADATA_DISPLAY_NAME);
    write_u32(bytes, metadata_offset + 20U, 5);
    write_text(bytes, metadata_offset + 24U, "Hello");
    write_u16(bytes, metadata_offset + 32U, CALC_CAPP_METADATA_VERSION);
    write_u32(bytes, metadata_offset + 36U, 5);
    write_text(bytes, metadata_offset + 40U, "0.1.0");

    std::copy(std::begin(CALC_CAPP_ICON_MAGIC), std::end(CALC_CAPP_ICON_MAGIC),
              bytes.begin() + icon_offset);
    write_u16(bytes, icon_offset + 4U, CALC_CAPP_ICON_INDEXED4_RGB565);
    write_u16(bytes, icon_offset + 6U, CALC_CAPP_ICON_WIDTH_V0);
    write_u16(bytes, icon_offset + 8U, CALC_CAPP_ICON_HEIGHT_V0);
    write_u16(bytes, icon_offset + 10U, CALC_CAPP_ICON_PALETTE_ENTRIES_V0);
    write_u32(bytes, icon_offset + 12U, 1);
    write_u16(bytes, icon_offset + 16U, CALC_CAPP_ICON_HEADER_SIZE_V0);
    write_u16(bytes, icon_offset + 18U,
              CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0);
    write_u32(bytes, icon_offset + 20U, CALC_CAPP_ICON_BYTES_V0);
    write_u16(bytes, icon_offset + 24U + 2U, 0xffff);
    std::fill_n(bytes.begin() + icon_offset + 56U, CALC_CAPP_ICON_PIXEL_BYTES_V0,
                static_cast<std::uint8_t>(0x11U));

    write_segment(bytes, segment_table_offset, CALC_CAPP_SEGMENT_XIP_IMAGE,
                  CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_EXECUTE, xip_offset,
                  xip_size, CALC_CAPP_XIP_ADDRESS_V0, xip_size, 256);
    write_segment(bytes, segment_table_offset + CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                  CALC_CAPP_SEGMENT_DATA,
                  CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE, data_offset, 8,
                  CALC_CAPP_APP_RAM_ADDRESS_V0, 8, 8);
    write_segment(bytes, segment_table_offset + 2U * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                  CALC_CAPP_SEGMENT_BSS,
                  CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE, 0, 0,
                  CALC_CAPP_APP_RAM_ADDRESS_V0 + 8U, 8, 8);

    for (std::uint32_t index = 0; index < xip_size; ++index) {
        bytes[xip_offset + index] = static_cast<std::uint8_t>(index);
    }
    std::fill_n(bytes.begin() + data_offset, 8, static_cast<std::uint8_t>(0x5aU));
    seal_package(bytes);
    return bytes;
}

bool expect(const bool condition, const std::string_view message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
    }
    return condition;
}

}  // namespace

int main() {
    bool passed = true;

    constexpr std::array<std::uint8_t, 3> abc = {'a', 'b', 'c'};
    constexpr std::array<std::uint8_t, 32> abc_digest = {
        0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea,
        0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
        0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c,
        0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad};
    passed &= expect(calc::capp::sha256(abc) == abc_digest, "SHA-256 known vector should match");

    auto valid = valid_package();
    const auto parsed = calc::capp::parse_package(valid);
    passed &= expect(parsed.valid, "complete version 0 package should parse");
    passed &= expect(parsed.metadata.display_name == "Hello", "display name should be decoded");
    passed &= expect(parsed.metadata.version == "0.1.0", "version should be decoded");
    passed &= expect(parsed.icon.palette[1] == 0xffffU, "icon palette should be decoded");
    passed &= expect(parsed.segments.size() == 3U, "three segments should be decoded");

    const auto loader_fixture = calc::capp::create_loader_fixture();
    const auto parsed_fixture = calc::capp::parse_package(loader_fixture);
    passed &= expect(parsed_fixture.valid, "generated loader fixture should validate");
    passed &= expect(parsed_fixture.metadata.display_name == "Loader Check",
                     "generated fixture metadata should be readable");

    auto bad_magic = valid;
    bad_magic[0] = static_cast<std::uint8_t>('X');
    passed &= expect(!calc::capp::parse_package(bad_magic).valid, "bad magic should be rejected");

    auto bad_length = valid;
    write_u32(bad_length, 12, static_cast<std::uint32_t>(bad_length.size() + 1U));
    passed &= expect(!calc::capp::parse_package(bad_length).valid,
                     "incorrect file size should be rejected");

    auto bad_icon = valid;
    write_u32(bad_icon, 56, CALC_CAPP_ICON_BYTES_V0 - 1U);
    passed &= expect(!calc::capp::parse_package(bad_icon).valid,
                     "incorrect icon size should be rejected");

    auto bad_hash = valid;
    bad_hash[xip_offset] ^= 0xffU;
    passed &= expect(!calc::capp::parse_package(bad_hash).valid,
                     "content with a stale digest should be rejected");

    auto overlapping = valid;
    write_u32(overlapping, segment_table_offset + 4U, 768);
    seal_package(overlapping);
    passed &= expect(!calc::capp::parse_package(overlapping).valid,
                     "overlapping package ranges should be rejected");

    auto unknown_metadata = valid;
    write_u16(unknown_metadata, metadata_offset + 16U, 99);
    seal_package(unknown_metadata);
    passed &= expect(!calc::capp::parse_package(unknown_metadata).valid,
                     "unknown metadata type should be rejected");

    std::array<std::uint8_t, 4> tiny = {
        CALC_CAPP_MAGIC[0], CALC_CAPP_MAGIC[1], CALC_CAPP_MAGIC[2], CALC_CAPP_MAGIC[3]};
    passed &= expect(!calc::capp::parse_package(tiny).valid,
                     "truncated header should be rejected");

    if (passed) {
        std::cout << "All CAPP format tests passed.\n";
        return 0;
    }
    return 1;
}
