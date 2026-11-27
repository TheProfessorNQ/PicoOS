#include "package_writer.hpp"

#include <calc/api.h>
#include <calc/package_validator.hpp>
#include <calc/resource_service.hpp>
#include <calc/sha256.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct MemorySource {
    std::vector<std::uint8_t>* bytes{};
    bool fail_reads{};
    std::uint32_t denied_start{}, denied_end{};
    std::size_t total_read{};

    static bool read(void* context, const std::uint32_t offset,
                     const std::span<std::uint8_t> destination) {
        auto& source = *static_cast<MemorySource*>(context);
        if (source.fail_reads || source.bytes == nullptr ||
            offset > source.bytes->size() ||
            destination.size() > source.bytes->size() - offset) return false;
        if (offset < source.denied_end && offset + destination.size() > source.denied_start) return false;
        source.total_read += destination.size();
        std::copy_n(source.bytes->begin() + offset, destination.size(), destination.begin());
        return true;
    }

    calc::capp::PackageSource package_source() {
        return {this, static_cast<std::uint32_t>(bytes->size()), read};
    }
};

void require(const bool condition, const std::string_view message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void write_u32(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint32_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
    bytes[offset + 2U] = static_cast<std::uint8_t>(value >> 16U);
    bytes[offset + 3U] = static_cast<std::uint8_t>(value >> 24U);
}

std::uint32_t read_u32(const std::span<const std::uint8_t> bytes,
                       const std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (static_cast<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (static_cast<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

void write_u16(const std::span<std::uint8_t> bytes, const std::size_t offset,
               const std::uint16_t value) {
    bytes[offset] = static_cast<std::uint8_t>(value);
    bytes[offset + 1U] = static_cast<std::uint8_t>(value >> 8U);
}

void reseal(std::vector<std::uint8_t>& bytes) {
    const std::uint32_t hash_offset = read_u32(bytes, 92U);
    const auto digest = calc::capp::sha256(
        std::span<const std::uint8_t>(bytes).first(read_u32(bytes, 120U)));
    std::copy(digest.begin(), digest.end(), bytes.begin() + hash_offset);
}

calc::capp::PackageSpec make_spec(const std::string_view greeting) {
    calc::capp::PackageSpec spec{};
    spec.application_id = {0x63, 0x6a, 0xc9, 0x88, 0xa3, 0x9d, 0x45, 0xd2,
                           0x96, 0xf0, 0x75, 0xa2, 0x25, 0x0f, 0x9d, 0xe7};
    spec.display_name = "Resource Check";
    spec.version = "0.1.0";
    spec.author = "PicoOS";
    spec.description = "Packaged resource conformance fixture";
    spec.abi_minimum = CALC_ABI_VERSION;
    spec.abi_maximum = CALC_ABI_VERSION;
    spec.stack_size = 4096U;
    spec.icon.transparent_index_zero = true;
    spec.icon.palette[1] = 0xffffU;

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

    spec.resources.push_back({"config/defaults.txt", {0x31U, 0x32U, 0x33U}});
    spec.resources.push_back({"docs/greeting.txt",
                              {greeting.begin(), greeting.end()}});
    spec.resources.push_back({"empty.bin", {}});
    return spec;
}

std::vector<std::uint8_t> make_package(const std::string_view greeting) {
    std::string error;
    auto bytes = calc::capp::create_package(make_spec(greeting), error);
    require(!bytes.empty(), "resource package should be created: " + error);
    return bytes;
}

calc::capp::ValidatedPackage validate(MemorySource& source) {
    const auto result = calc::capp::validate_package_stream(source.package_source(),
                                                             CALC_ABI_VERSION);
    require(result.valid(), calc::capp::package_validation_error_text(result.error));
    return result.package;
}

}  // namespace

int main() {
    auto bytes = make_package("Hello from a packaged resource.\n");
    MemorySource source{&bytes};
    const auto package = validate(source);
    require(package.format_minor == CALC_CAPP_RESOURCE_FORMAT && package.resource_count == 3U,
            "format 0.5 resource directory should validate");

    auto changed_bytes = make_package("A different resource payload.\n");
    MemorySource changed_source{&changed_bytes};
    const auto changed = validate(changed_source);
    require(package.package_digest != changed.package_digest,
            "resource edits must change whole-package identity");
    require(package.executable_digest == changed.executable_digest,
            "resource edits must not change executable-flash identity");

    auto large_spec = make_spec("large");
    large_spec.resources[1].bytes.resize(600U * 1024U, 0x3cU);
    std::string large_error;
    auto large_bytes = calc::capp::create_package(large_spec, large_error);
    require(large_bytes.size() > 512U * 1024U,
            "resources may make a package larger than one flash-cache block");
    MemorySource large_source{&large_bytes};
    large_source.denied_start = read_u32(large_bytes, 120U);
    large_source.denied_end = read_u32(large_bytes, 92U);
    const auto large_package = validate(large_source);
    require(large_source.total_read < large_bytes.size() / 10U, "launch reads only control data and hash index");
    large_source.denied_end = 0U;
    const auto boundary = large_package.resource_payload_offset;
    // The second resource starts four bytes after the area starts.
    large_bytes[boundary + CALC_CAPP_RESOURCE_CHUNK_BYTES + 5U] ^= 1U;
    calc::resources::Service damaged;
    require(damaged.begin(large_source.package_source(), large_package) == CALC_OK, "bind without touching payload");
    auto* reader = damaged.api();
    CalcResourceHandle book{};
    require(reader->open(reader->context,"docs/greeting.txt",17,&book) == CALC_OK, "open damaged book");
    std::array<std::uint8_t,32> excerpt{};
    std::size_t n{};
    require(reader->read_at(reader->context,book,0,excerpt.data(),16,&n) == CALC_OK && n == 16,
            "unaffected chunk is readable");
    const auto before_repeated_read = large_source.total_read;
    require(reader->read_at(reader->context,book,16,excerpt.data(),16,&n)==CALC_OK &&
            n==16 && excerpt[0]==0x3c && large_source.total_read==before_repeated_read,
            "adjacent slices of the same verified block require no backing reads");
    excerpt.fill(0xee);
    require(reader->read_at(reader->context,book,1012,excerpt.data(),16,&n) == CALC_ERROR_IO && n == 0 &&
                excerpt[0] == 0 && excerpt[8] == 0xee, "cross-chunk failure returns no damaged bytes");
    const auto after_failure = large_source.total_read;
    require(reader->read_at(reader->context,book,0,excerpt.data(),16,&n)==CALC_OK &&
            n==16 && large_source.total_read>after_failure && excerpt[0]=='l',
            "a failed refill invalidates the overwritten cache slot");
    require(!calc::capp::validate_package_stream(large_source.package_source(), CALC_ABI_VERSION,
                calc::capp::ValidationScope::entire_file).valid(), "installation rejects damaged payload");
    large_bytes[boundary + CALC_CAPP_RESOURCE_CHUNK_BYTES + 5U] ^= 1U;
    require(calc::capp::validate_package_stream(large_source.package_source(), CALC_ABI_VERSION,
                calc::capp::ValidationScope::entire_file).valid(), "installation accepts intact chunks");
    large_bytes[boundary - 1U] ^= 1U;
    require(!calc::capp::validate_package_stream(large_source.package_source(), CALC_ABI_VERSION).valid(),
            "damaged chunk index prevents launch");
    require(large_package.segments[0].file_size == 256U &&
                large_package.executable_digest == package.executable_digest,
            "large resources must not enlarge or change the executable flash image");

    auto duplicate_name = bytes;
    const std::size_t first_entry = package.resource_table_offset;
    const std::size_t second_entry = first_entry + CALC_CAPP_RESOURCE_ENTRY_SIZE_V0;
    constexpr std::string_view first_name = "config/defaults.txt";
    write_u16(duplicate_name, second_entry,
              static_cast<std::uint16_t>(first_name.size()));
    std::fill_n(duplicate_name.begin() + static_cast<std::ptrdiff_t>(second_entry + 16U),
                CALC_CAPP_RESOURCE_NAME_BYTES_V0, std::uint8_t{0});
    std::copy(first_name.begin(), first_name.end(),
              duplicate_name.begin() + static_cast<std::ptrdiff_t>(second_entry + 16U));
    reseal(duplicate_name);
    MemorySource duplicate_source{&duplicate_name};
    require(calc::capp::validate_package_stream(duplicate_source.package_source(),
                                                 CALC_ABI_VERSION).error ==
                calc::capp::PackageValidationError::invalid_resource,
            "case-folded duplicate resource names should be rejected");

    auto overlapping_payload = bytes;
    write_u32(overlapping_payload, second_entry + 4U,
              read_u32(overlapping_payload, first_entry + 4U));
    reseal(overlapping_payload);
    MemorySource overlap_source{&overlapping_payload};
    require(calc::capp::validate_package_stream(overlap_source.package_source(),
                                                 CALC_ABI_VERSION).error ==
                calc::capp::PackageValidationError::overlapping_ranges,
            "overlapping resource payloads should be rejected");

    calc::resources::Service service;
    require(service.begin(source.package_source(), package) == CALC_OK,
            "service should accept a validated resource package");
    const CalcResourcesApi* api = service.api();

    CalcResourceHandle missing = 99U;
    require(api->open(api->context, "missing.txt", 11U, &missing) == CALC_ERROR_NOT_FOUND &&
                missing == CALC_INVALID_RESOURCE_HANDLE,
            "missing resources should report not found");

    constexpr std::string_view resource_name = "docs/greeting.txt";
    CalcResourceHandle greeting{};
    require(api->open(api->context, resource_name.data(), resource_name.size(), &greeting) ==
                CALC_OK && greeting != CALC_INVALID_RESOURCE_HANDLE,
            "known resource should open");
    std::uint64_t size{};
    require(api->size(api->context, greeting, &size) == CALC_OK && size == 32U,
            "resource size should be exact");

    std::array<char, 64> buffer{};
    std::size_t count{};
    require(api->read_at(api->context, greeting, 6U, buffer.data(), 4U, &count) == CALC_OK &&
                count == 4U && std::string_view(buffer.data(), count) == "from",
            "offset reads should return the requested slice");
    require(api->read_at(api->context, greeting, size - 2U, buffer.data(), 8U, &count) ==
                CALC_OK && count == 2U,
            "reads at EOF should be short");
    require(api->read_at(api->context, greeting, size, buffer.data(), 8U, &count) == CALC_OK &&
                count == 0U,
            "reads exactly at EOF should succeed with zero bytes");
    require(api->read_at(api->context, greeting, size + 1U, buffer.data(), 1U, &count) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "reads beyond EOF should be rejected");
    require(api->read_at(api->context, greeting, 0U, buffer.data(),
                         CALC_RESOURCE_MAX_READ_BYTES + 1U, &count) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "oversized single reads should be rejected");

    std::array<CalcResourceHandle, calc::resources::Service::maximum_open_handles> handles{};
    handles[0] = greeting;
    for (std::size_t index = 1U; index < handles.size(); ++index) {
        require(api->open(api->context, resource_name.data(), resource_name.size(),
                          &handles[index]) == CALC_OK,
                "four simultaneous handles should be available");
    }
    CalcResourceHandle fifth{};
    require(api->open(api->context, resource_name.data(), resource_name.size(), &fifth) ==
                CALC_ERROR_OUT_OF_MEMORY,
            "a fifth simultaneous handle should be refused");
    const CalcResourceHandle stale = handles[1];
    require(api->close(api->context, stale) == CALC_OK,
            "closing a live handle should succeed");
    require(api->size(api->context, stale, &size) == CALC_ERROR_INVALID_ARGUMENT,
            "a closed handle should become stale");
    for (const auto handle : handles) {
        if (handle != stale) require(api->close(api->context, handle) == CALC_OK,
                                     "remaining handles should close");
    }

    require(service.begin(source.package_source(), package)==CALC_OK, "begin a fresh session");
    CalcResourceHandle io_handle{};
    require(api->open(api->context, resource_name.data(), resource_name.size(), &io_handle) ==
                CALC_OK,
            "resource should reopen after handle cleanup");
    source.fail_reads = true;
    require(api->read_at(api->context, io_handle, 0U, buffer.data(), 1U, &count) ==
                CALC_ERROR_IO,
            "backing-store read failure should surface as I/O error");
    source.fail_reads = false;
    require(api->read_at(api->context,io_handle,0U,buffer.data(),1U,&count)==CALC_OK && buffer[0]=='H',
            "retry after backing read recovers");
    require(service.begin(changed_source.package_source(),changed)==CALC_OK &&
            api->open(api->context,resource_name.data(),resource_name.size(),&io_handle)==CALC_OK &&
            api->read_at(api->context,io_handle,0U,buffer.data(),1U,&count)==CALC_OK && buffer[0]=='A',
            "same chunk number in another package returns new bytes");
    service.reset();
    require(api->size(api->context, io_handle, &size) == CALC_ERROR_INVALID_ARGUMENT,
            "reset should invalidate every open handle");

    std::cout << "resource service tests passed\n";
    return 0;
}
