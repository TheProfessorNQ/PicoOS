#include "fixture_writer.hpp"

#include "capp_reader.hpp"
#include "package_writer.hpp"
#include <calc/sha256.hpp>

#include <calc/api.h>
#include <calc/capp_format.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <span>
#include <string_view>
#include <vector>

namespace calc::capp {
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

std::uint32_t align_up(const std::uint32_t value, const std::uint32_t alignment) {
    return (value + alignment - 1U) & ~(alignment - 1U);
}

void append_u16(std::vector<std::uint8_t>& bytes, const std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
}

void append_u32(std::vector<std::uint8_t>& bytes, const std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16U));
    bytes.push_back(static_cast<std::uint8_t>(value >> 24U));
}

void append_metadata(std::vector<std::uint8_t>& metadata, const std::uint16_t type,
                     const std::string_view value) {
    append_u16(metadata, type);
    append_u16(metadata, 0);
    append_u32(metadata, static_cast<std::uint32_t>(value.size()));
    metadata.insert(metadata.end(), value.begin(), value.end());
    while (metadata.size() % 4U != 0U) {
        metadata.push_back(0);
    }
}

std::vector<std::uint8_t> make_metadata(const LoaderFixture variant) {
    std::vector<std::uint8_t> metadata(16, 0);
    std::copy(std::begin(CALC_CAPP_METADATA_MAGIC), std::end(CALC_CAPP_METADATA_MAGIC),
              metadata.begin());
    const char* name = "Loader Check";
    if (variant == LoaderFixture::fault) name = "Fault Check";
    if (variant == LoaderFixture::watchdog) name = "Watchdog Check";
    append_metadata(metadata, CALC_CAPP_METADATA_DISPLAY_NAME, name);
    append_metadata(metadata, CALC_CAPP_METADATA_VERSION,
                    variant == LoaderFixture::update ? "0.0.1" : "0.0.0");
    append_metadata(metadata, CALC_CAPP_METADATA_AUTHOR, "PicoOS");
    append_metadata(metadata, CALC_CAPP_METADATA_DESCRIPTION,
                    "Firmware loader conformance fixture");
    write_u32(metadata, 8, static_cast<std::uint32_t>(metadata.size()));
    write_u16(metadata, 12, 4);
    return metadata;
}

std::array<std::uint8_t, CALC_CAPP_ICON_BYTES_V0> make_icon() {
    std::array<std::uint8_t, CALC_CAPP_ICON_BYTES_V0> icon{};
    std::copy(std::begin(CALC_CAPP_ICON_MAGIC), std::end(CALC_CAPP_ICON_MAGIC), icon.begin());
    write_u16(icon, 4, CALC_CAPP_ICON_INDEXED4_RGB565);
    write_u16(icon, 6, CALC_CAPP_ICON_WIDTH_V0);
    write_u16(icon, 8, CALC_CAPP_ICON_HEIGHT_V0);
    write_u16(icon, 10, CALC_CAPP_ICON_PALETTE_ENTRIES_V0);
    write_u32(icon, 12, 1);
    write_u16(icon, 16, CALC_CAPP_ICON_HEADER_SIZE_V0);
    write_u16(icon, 18, CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0);
    write_u32(icon, 20, CALC_CAPP_ICON_BYTES_V0);
    write_u16(icon, 24U + 2U, 0x249fU);
    write_u16(icon, 24U + 4U, 0xffffU);
    write_u16(icon, 24U + 6U, 0x2de8U);

    constexpr std::size_t pixel_offset =
        CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0;
    for (std::size_t y = 0; y < 32U; ++y) {
        for (std::size_t x = 0; x < 32U; x += 2U) {
            const auto pixel = [x, y](const std::size_t current_x) -> std::uint8_t {
                if (current_x < 2U || current_x > 29U || y < 2U || y > 29U) {
                    return 0;
                }
                if (current_x == 2U || current_x == 29U || y == 2U || y == 29U) {
                    return 3;
                }
                const bool letter_l = (current_x >= 9U && current_x <= 12U && y >= 8U && y <= 23U) ||
                                      (current_x >= 9U && current_x <= 20U && y >= 20U && y <= 23U);
                const bool check = y >= 14U && y <= 17U && current_x >= 16U && current_x <= 23U &&
                                   current_x - 16U >= y - 14U;
                return (letter_l || check) ? 2U : 1U;
            };
            const std::uint8_t left = pixel(x);
            const std::uint8_t right = pixel(x + 1U);
            icon[pixel_offset + y * 16U + x / 2U] =
                static_cast<std::uint8_t>((left << 4U) | right);
        }
    }
    return icon;
}

void write_segment(const std::span<std::uint8_t> bytes, const std::size_t offset,
                   const std::uint16_t type, const std::uint16_t flags,
                   const std::uint32_t file_offset, const std::uint32_t file_size,
                   const std::uint32_t memory_address, const std::uint32_t memory_size,
                   const std::uint32_t alignment) {
    write_u16(bytes, offset, type);
    write_u16(bytes, offset + 2U, flags);
    write_u32(bytes, offset + 4U, file_offset);
    write_u32(bytes, offset + 8U, file_size);
    write_u32(bytes, offset + 12U, memory_address);
    write_u32(bytes, offset + 16U, memory_size);
    write_u32(bytes, offset + 20U, alignment);
}

}  // namespace

std::vector<std::uint8_t> create_loader_fixture(const LoaderFixture variant) {
    const std::vector<std::uint8_t> metadata = make_metadata(variant);
    const auto icon = make_icon();
    const std::uint32_t metadata_offset = CALC_CAPP_HEADER_SIZE_V0;
    const std::uint32_t icon_offset =
        align_up(metadata_offset + static_cast<std::uint32_t>(metadata.size()), 4);
    const std::uint32_t segment_table_offset = icon_offset + CALC_CAPP_ICON_BYTES_V0;
    const std::uint32_t xip_offset = align_up(
        segment_table_offset + 3U * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0, 256);
    constexpr std::uint32_t xip_size = 256;
    const std::uint32_t data_offset = xip_offset + xip_size;
    constexpr std::uint32_t data_size = 8;
    const std::uint32_t hash_offset = data_offset + data_size;
    const std::uint32_t file_size = hash_offset + 32U;

    std::vector<std::uint8_t> bytes(file_size, 0);
    std::copy(std::begin(CALC_CAPP_MAGIC), std::end(CALC_CAPP_MAGIC), bytes.begin());
    write_u32(bytes, 8, CALC_CAPP_HEADER_SIZE_V0);
    write_u32(bytes, 12, file_size);
    write_u32(bytes, 16, CALC_CAPP_FLAG_EXECUTABLE);
    write_u32(bytes, 20, CALC_ABI_VERSION);
    write_u32(bytes, 24, CALC_ABI_VERSION);
    constexpr std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id = {
        0x6f, 0x1e, 0xd5, 0x6b, 0x3a, 0x7f, 0x4d, 0x19,
        0x9e, 0x87, 0x85, 0x7f, 0x65, 0x25, 0xb8, 0x91};
    std::copy(application_id.begin(), application_id.end(), bytes.begin() + 28);
    if (variant == LoaderFixture::fault) bytes[28] = 0x70U;
    if (variant == LoaderFixture::watchdog) bytes[28] = 0x71U;
    write_u32(bytes, 44, metadata_offset);
    write_u32(bytes, 48, static_cast<std::uint32_t>(metadata.size()));
    write_u32(bytes, 52, icon_offset);
    write_u32(bytes, 56, CALC_CAPP_ICON_BYTES_V0);
    write_u32(bytes, 60, segment_table_offset);
    write_u16(bytes, 64, 3);
    write_u16(bytes, 66, CALC_CAPP_SEGMENT_ENTRY_SIZE_V0);
    write_u32(bytes, 84, 4096);
    write_u32(bytes, 92, hash_offset);
    write_u16(bytes, 96, 32);
    write_u16(bytes, 98, CALC_CAPP_HASH_SHA256);
    write_u32(bytes, 100, CALC_CAPP_TARGET_PICOOS_RP2350_ARM_S);
    write_u32(bytes, 104, CALC_CAPP_EXECUTION_XIP_SLOT_V0);

    std::copy(metadata.begin(), metadata.end(), bytes.begin() + metadata_offset);
    std::copy(icon.begin(), icon.end(), bytes.begin() + icon_offset);
    write_segment(bytes, segment_table_offset, CALC_CAPP_SEGMENT_XIP_IMAGE,
                  CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_EXECUTE, xip_offset,
                  xip_size, CALC_CAPP_XIP_ADDRESS_V0, xip_size, 256);
    write_segment(bytes, segment_table_offset + CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                  CALC_CAPP_SEGMENT_DATA,
                  CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE, data_offset,
                  data_size, CALC_CAPP_APP_RAM_ADDRESS_V0, data_size, 8);
    write_segment(bytes, segment_table_offset + 2U * CALC_CAPP_SEGMENT_ENTRY_SIZE_V0,
                  CALC_CAPP_SEGMENT_BSS,
                  CALC_CAPP_SEGMENT_READ | CALC_CAPP_SEGMENT_WRITE, 0, 0,
                  CALC_CAPP_APP_RAM_ADDRESS_V0 + data_size, data_size, 8);

    // Thumb: movs r0, #0; bx lr. The update changes executable bytes but still
    // returns CALC_OK. The other variants intentionally trigger recovery paths.
    bytes[xip_offset] = 0x00;
    bytes[xip_offset + 1U] = 0x20;
    bytes[xip_offset + 2U] = 0x70;
    bytes[xip_offset + 3U] = 0x47;
    if (variant == LoaderFixture::update) bytes[xip_offset + 4U] = 0x01U;
    if (variant == LoaderFixture::fault) bytes[xip_offset + 1U] = 0xDEU; // udf #0
    if (variant == LoaderFixture::watchdog) {
        bytes[xip_offset] = 0xFEU; // b .
        bytes[xip_offset + 1U] = 0xE7U;
    }

    const Sha256Digest digest = sha256(std::span<const std::uint8_t>(bytes).first(hash_offset));
    std::copy(digest.begin(), digest.end(), bytes.begin() + hash_offset);
    return bytes;
}

std::vector<std::uint8_t> create_pin_refresh_fixture(const bool updated, std::string& error) {
    PackageSpec spec{};
    spec.application_id = {0x91, 0x35, 0xc8, 0x26, 0x55, 0xad, 0x46, 0xef,
                           0xa7, 0x43, 0x8b, 0xd0, 0x22, 0xa5, 0x9c, 0x61};
    spec.display_name = "Pin Update Check";
    spec.version = updated ? "0.2.0" : "0.1.0";
    spec.author = "PicoOS";
    spec.description = "Disposable pin refresh and growth check";
    spec.abi_minimum = spec.abi_maximum = CALC_ABI_VERSION;
    spec.stack_size = 4096U;
    spec.icon.transparent_index_zero = true;
    spec.icon.palette[1] = 0x249fU;
    spec.icon.palette[2] = 0xffffU;
    spec.icon.palette[3] = 0x2de8U;
    const auto icon = make_icon();
    std::copy_n(icon.begin() + CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0,
                spec.icon.pixels.size(), spec.icon.pixels.begin());
    spec.image.xip.resize(updated ? 65792U : 256U, 0U);
    // Thumb: ldr r1,[pc,#4]; ldr r0,[r1]; subs r0,#revision; bx lr.
    // The pointer at +8 must be relocated; the loaded revision at +12 must
    // match the executable instruction. Both versions return CALC_OK.
    write_u16(spec.image.xip, 0U, 0x4901U);
    write_u16(spec.image.xip, 2U, 0x6808U);
    write_u16(spec.image.xip, 4U, updated ? 0x3802U : 0x3801U);
    write_u16(spec.image.xip, 6U, 0x4770U);
    write_u32(spec.image.xip, 8U, CALC_CAPP_XIP_ADDRESS_V0 + 12U);
    write_u32(spec.image.xip, 12U, updated ? 2U : 1U);
    spec.image.relocations.push_back(
        {CALC_CAPP_SEGMENT_XIP_IMAGE, CALC_CAPP_RELOCATION_XIP_DELTA_32, 8U});
    spec.image.data.resize(8U, 0U);
    spec.image.data_address = CALC_CAPP_APP_RAM_ADDRESS_V0;
    spec.image.bss_address = CALC_CAPP_APP_RAM_ADDRESS_V0 + 8U;
    spec.image.bss_size = 8U;
    return create_package(spec, error);
}

std::vector<std::uint8_t> create_flash_edge_fixture(const bool filler, std::string& error) {
    PackageSpec spec{};
    spec.application_id = {0xa4, 0x72, 0xeb, 0x19, 0x30, 0xc6, 0x49, 0xdd,
                           0x92, 0x51, 0xd3, 0x8a, 0xf0, 0x17, 0x62, 0x01};
    if (!filler) spec.application_id[15] = 0x02U;
    spec.display_name = filler ? "Flash Space Filler" : "Flash Edge Check";
    spec.version = "0.1.0";
    spec.author = "PicoOS";
    spec.description = "Disposable last-unit flash acceptance fixture";
    spec.abi_minimum = spec.abi_maximum = CALC_ABI_VERSION;
    spec.stack_size = 4096U;
    spec.icon.transparent_index_zero = true;
    spec.icon.palette[1] = 0x249fU;
    spec.icon.palette[2] = 0xffffU;
    spec.icon.palette[3] = 0x2de8U;
    const auto icon = make_icon();
    std::copy_n(icon.begin() + CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0,
                spec.icon.pixels.size(), spec.icon.pixels.begin());
    // On standard geometry a four-unit neighbour + 31-unit filler leaves only
    // unit36. Use the ordinary allocator, never a forced physical destination.
    const std::uint32_t size = (filler ? 27U : 1U) * 65536U;
    spec.image.xip.resize(size, 0U);
    const auto entry = size - 16U;
    spec.image.entry_offset = entry;
    // Execute in the last16 bytes, dereference a relocated pointer to the final
    // word, and return CALC_OK only when its marker is intact. No ABI calls/I/O.
    write_u16(spec.image.xip, entry, 0x4901U);      // ldr r1,[pc,#4]
    write_u16(spec.image.xip, entry + 2U, 0x6808U); // ldr r0,[r1]
    write_u16(spec.image.xip, entry + 4U, 0x384dU); // subs r0,#77
    write_u16(spec.image.xip, entry + 6U, 0x4770U); // bx lr
    write_u32(spec.image.xip, entry + 8U, CALC_CAPP_XIP_ADDRESS_V0 + size - 4U);
    write_u32(spec.image.xip, size - 4U, 77U);
    spec.image.relocations.push_back(
        {CALC_CAPP_SEGMENT_XIP_IMAGE, CALC_CAPP_RELOCATION_XIP_DELTA_32, entry + 8U});
    spec.image.data.resize(8U, 0U);
    spec.image.data_address = CALC_CAPP_APP_RAM_ADDRESS_V0;
    spec.image.bss_address = CALC_CAPP_APP_RAM_ADDRESS_V0 + 8U;
    spec.image.bss_size = 8U;
    return create_package(spec, error);
}

std::vector<std::uint8_t> create_resource_fixture(std::string& error) {
    PackageSpec spec{};
    spec.application_id = {0x8e, 0xb2, 0x46, 0x4a, 0x51, 0x11, 0x4e, 0x68,
                           0x9c, 0xbb, 0xd4, 0x79, 0x9c, 0x3a, 0xa1, 0x70};
    spec.display_name = "Resource Check";
    spec.version = "0.1.0";
    spec.author = "PicoOS Project";
    spec.description = "Packaged resource ABI conformance application";
    spec.abi_minimum = CALC_ABI_VERSION;
    spec.abi_maximum = CALC_ABI_VERSION;
    spec.stack_size = 4096U;
    spec.heap_size = 1024U;
    spec.icon.transparent_index_zero = true;
    spec.icon.palette[1] = 0x249fU;
    spec.icon.palette[2] = 0xffffU;
    spec.icon.palette[3] = 0x2de8U;

    spec.image.xip.resize(256U, 0U);
    write_u32(spec.image.xip, 0U, CALC_CAPP_XIP_ADDRESS_V0 | 1U);
    spec.image.data.resize(8U, 0x5aU);
    spec.image.data_address = CALC_CAPP_APP_RAM_ADDRESS_V0;
    spec.image.bss_address = CALC_CAPP_APP_RAM_ADDRESS_V0 + 8U;
    spec.image.bss_size = 8U;
    spec.image.relocations.push_back(
        {CALC_CAPP_SEGMENT_XIP_IMAGE, CALC_CAPP_RELOCATION_XIP_DELTA_32, 0U});
    spec.sram_image.code = {0x00U, 0x20U, 0x70U, 0x47U};
    spec.sram_image.data.resize(8U, 0xa5U);
    spec.sram_image.code_address = CALC_CAPP_APP_RAM_ADDRESS_V0;
    spec.sram_image.data_address = CALC_CAPP_SRAM_DATA_ADDRESS_V0;
    spec.sram_image.bss_address = CALC_CAPP_SRAM_DATA_ADDRESS_V0 + 8U;
    spec.sram_image.bss_size = 8U;
    constexpr std::string_view greeting = "Hello from PicoOS resources!\n";
    spec.resources.push_back({"text/greeting.txt",
                              {greeting.begin(), greeting.end()}});
    return create_package(spec, error);
}

bool write_file(const std::string& path, const std::span<const std::uint8_t> bytes,
                std::string& error) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        error = "could not create output file";
        return false;
    }
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    if (!output) {
        error = "could not write complete output file";
        return false;
    }
    return true;
}

}  // namespace calc::capp
