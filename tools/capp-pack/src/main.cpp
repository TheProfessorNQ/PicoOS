#include "capp_reader.hpp"
#include "elf_reader.hpp"
#include "fixture_writer.hpp"
#include "icon_reader.hpp"
#include "manifest_reader.hpp"
#include "package_writer.hpp"

#include <calc/api.h>

#include <array>
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

std::string resource_name(const std::filesystem::path& path) {
    const auto utf8 = path.generic_u8string();
    return {reinterpret_cast<const char*>(utf8.data()), utf8.size()};
}

bool load_resources(const calc::capp::AppManifest& manifest,
                    std::vector<calc::capp::PackageResource>& resources,
                    std::string& error) {
    resources.clear();
    if (!manifest.has_resources) return true;
    std::error_code ec;
    if (!std::filesystem::is_directory(manifest.resource_directory, ec) || ec) {
        error = "configured resources directory is missing";
        return false;
    }
    for (std::filesystem::recursive_directory_iterator iterator(
             manifest.resource_directory,
             std::filesystem::directory_options::skip_permission_denied, ec), end;
         iterator != end && !ec; iterator.increment(ec)) {
        if (iterator->is_symlink(ec)) {
            error = "resource tree may not contain symbolic links";
            return false;
        }
        if (!iterator->is_regular_file(ec)) continue;
        calc::capp::PackageResource resource;
        resource.name = resource_name(
            std::filesystem::relative(iterator->path(), manifest.resource_directory, ec));
        if (ec) break;
        resource.bytes = calc::capp::read_file(iterator->path().string(), error);
        if (!error.empty()) return false;
        resources.push_back(std::move(resource));
    }
    if (ec) {
        error = "could not enumerate the resources directory";
        return false;
    }
    const auto fold = [](const unsigned char value) {
        return value >= 'A' && value <= 'Z'
            ? static_cast<unsigned char>(value + ('a' - 'A')) : value;
    };
    std::sort(resources.begin(), resources.end(), [&](const auto& left, const auto& right) {
        const std::size_t count = std::min(left.name.size(), right.name.size());
        for (std::size_t index = 0U; index < count; ++index) {
            const auto a = fold(static_cast<unsigned char>(left.name[index]));
            const auto b = fold(static_cast<unsigned char>(right.name[index]));
            if (a != b) return a < b;
        }
        return left.name.size() < right.name.size();
    });
    if (resources.empty()) {
        error = "configured resources directory contains no files";
        return false;
    }
    return true;
}

void print_usage() {
    std::cout << "Usage:\n"
                 "  capp-pack version\n"
                 "  capp-pack inspect <application.capp>\n"
                 "  capp-pack validate <application.capp>\n"
                 "  capp-pack identity <application.capp>\n"
                 "  capp-pack manifest-identity <app.toml>\n"
                 "  capp-pack budget <application.capp>\n"
                 "  capp-pack fixture <output.capp>\n"
                 "  capp-pack fixture-recovery <update|fault|watchdog> <output.capp>\n"
                 "  capp-pack fixture-resources <output.capp>\n"
                 "  capp-pack fixture-pin-refresh <base|update> <output.capp>\n"
                 "  capp-pack fixture-flash-edge <filler|edge> <output.capp>\n"
                 "  capp-pack pack-elf <app.elf> <icon.picon> <output.capp> <uuid>\n"
                 "      <name> <version> <author> <description> <stack> <heap>\n"
                 "  capp-pack pack-manifest <xip.elf> <sram.elf|-> <app.toml> <output.capp>\n";
}

int print_identity(const char* path) {
    std::string read_error;
    const auto bytes = calc::capp::read_file(path, read_error);
    if (!read_error.empty()) {
        std::cerr << path << ": " << read_error << '\n';
        return 2;
    }
    const auto parsed = calc::capp::parse_header(bytes);
    if (!parsed.valid) {
        std::cerr << path << ": invalid package: " << parsed.error << '\n';
        return 3;
    }
    std::cout << calc::capp::format_application_id(parsed.header.application_id) << '\n';
    return 0;
}

int print_manifest_identity(const char* path) {
    calc::capp::AppManifest manifest;
    std::string error;
    if (!calc::capp::read_manifest(path, manifest, error)) {
        std::cerr << path << ": " << error << '\n';
        return 2;
    }
    std::cout << calc::capp::format_application_id(manifest.application_id.data()) << '\n';
    return 0;
}

int print_budget(const char* path) {
    std::string read_error;
    const auto bytes = calc::capp::read_file(path, read_error);
    if (!read_error.empty()) {
        std::cerr << path << ": " << read_error << '\n';
        return 2;
    }
    const auto parsed = calc::capp::parse_package(bytes);
    if (!parsed.valid) {
        std::cerr << path << ": invalid package: " << parsed.error << '\n';
        return 3;
    }
    std::uint32_t xip_bytes{};
    std::uint32_t mutable_end = CALC_CAPP_APP_RAM_ADDRESS_V0;
    std::uint32_t sram_code_bytes{};
    std::uint32_t sram_mutable_end = CALC_CAPP_SRAM_DATA_ADDRESS_V0;
    for (const auto& segment : parsed.segments) {
        if (segment.type == CALC_CAPP_SEGMENT_XIP_IMAGE) xip_bytes = segment.memory_size;
        if (segment.type == CALC_CAPP_SEGMENT_DATA || segment.type == CALC_CAPP_SEGMENT_BSS)
            mutable_end = std::max(mutable_end, segment.memory_address + segment.memory_size);
        if (segment.type == CALC_CAPP_SEGMENT_SRAM_IMAGE)
            sram_code_bytes = segment.memory_size;
        if (segment.type == CALC_CAPP_SEGMENT_SRAM_DATA ||
            segment.type == CALC_CAPP_SEGMENT_SRAM_BSS)
            sram_mutable_end = std::max(sram_mutable_end,
                                        segment.memory_address + segment.memory_size);
    }
    const std::uint32_t static_ram = mutable_end - CALC_CAPP_APP_RAM_ADDRESS_V0;
    const std::uint64_t total_ram = static_cast<std::uint64_t>(static_ram) +
        parsed.header.requested_heap_size + parsed.header.requested_stack_size;
    const std::uint32_t ram_capacity =
        CALC_CAPP_APP_RAM_LIMIT_V0 - CALC_CAPP_APP_RAM_ADDRESS_V0;
    std::uint64_t resource_bytes{};
    for (const auto& resource : parsed.resources) resource_bytes += resource.file_size;
    std::cout << "Budget: package=" << bytes.size()
              << " xip=" << xip_bytes << '/' << (CALC_CAPP_XIP_LIMIT_V0 - CALC_CAPP_XIP_ADDRESS_V0)
              << " ram=" << total_ram << '/' << ram_capacity
              << " (static=" << static_ram << " heap=" << parsed.header.requested_heap_size
              << " stack=" << parsed.header.requested_stack_size << ")"
              << " resources=" << resource_bytes << " bytes/"
              << parsed.resources.size() << " files";
    if (sram_code_bytes != 0U) {
        const std::uint32_t sram_data = sram_mutable_end - CALC_CAPP_SRAM_DATA_ADDRESS_V0 +
            parsed.header.requested_heap_size + parsed.header.requested_stack_size;
        std::cout << " sram-code=" << sram_code_bytes << "/"
                  << (CALC_CAPP_SRAM_CODE_LIMIT_V0 - CALC_CAPP_APP_RAM_ADDRESS_V0)
                  << " sram-data=" << sram_data << "/"
                  << (CALC_CAPP_APP_RAM_LIMIT_V0 - CALC_CAPP_SRAM_DATA_ADDRESS_V0)
                  << " preferred=SRAM";
    } else {
        std::cout << " preferred=XIP";
    }
    if (parsed.header.relocation_count != 0U) {
        constexpr std::uint32_t persistent_unit_bytes = 64U * 1024U;
        const std::uint32_t pin_units =
            (xip_bytes + persistent_unit_bytes - 1U) / persistent_unit_bytes;
        std::cout << " relocations=" << parsed.header.relocation_count
                  << " pin-units=" << pin_units;
    }
    std::cout << '\n';
    return 0;
}

int inspect(const char* path, const bool quiet) {
    std::string read_error;
    const auto bytes = calc::capp::read_file(path, read_error);
    if (!read_error.empty()) {
        std::cerr << path << ": " << read_error << '\n';
        return 2;
    }

    const auto parsed = calc::capp::parse_header(bytes);
    if (!parsed.valid) {
        std::cerr << path << ": invalid package: " << parsed.error << '\n';
        return 3;
    }

    if (!quiet) {
        const auto& header = parsed.header;
        std::cout << "CAPP " << header.format_major << '.' << header.format_minor << '\n'
                  << "Name:            " << parsed.metadata.display_name << '\n'
                  << "Version:         " << parsed.metadata.version << '\n'
                  << "Author:          " << parsed.metadata.author << '\n'
                  << "Description:     " << parsed.metadata.description << '\n'
                  << "File size:       " << header.file_size << " bytes\n"
                  << "Application ID:  " << calc::capp::format_application_id(header.application_id) << '\n'
                  << "ABI range:       " << header.abi_minimum << ".." << header.abi_maximum << '\n'
                  << "Metadata:        " << header.metadata_size << " bytes\n"
                  << "Icon:            " << header.icon_size << " bytes\n"
                  << "Segments:        " << header.segment_count << '\n'
                  << "Entry offset:    0x" << std::hex << header.entry_offset << std::dec << '\n'
                  << "Stack / heap:    " << header.requested_stack_size << " / "
                  << header.requested_heap_size << " bytes\n"
                  << "Target / model:  " << header.target_id << " / "
                  << header.execution_model << '\n'
                  << "Relocations:     " << header.relocation_count << '\n';
        std::cout << "Resources:       " << header.resource_count << '\n';
        for (const auto& resource : parsed.resources) {
            std::cout << "Resource:        " << resource.name << " ("
                      << resource.file_size << " bytes)\n";
        }
        for (std::size_t index = 0; index < parsed.segments.size(); ++index) {
            const auto& segment = parsed.segments[index];
            std::cout << "Segment " << index << ":       type=" << segment.type
                      << " flags=0x" << std::hex << segment.flags
                      << " file=0x" << segment.file_offset << "+0x" << segment.file_size
                      << " memory=0x" << segment.memory_address << "+0x" << segment.memory_size
                      << std::dec << '\n';
        }
    }
    return 0;
}

int write_fixture(const char* path, const calc::capp::LoaderFixture variant) {
    const auto bytes = calc::capp::create_loader_fixture(variant);
    const auto parsed = calc::capp::parse_package(bytes);
    if (!parsed.valid) {
        std::cerr << "internal fixture is invalid: " << parsed.error << '\n';
        return 4;
    }
    std::string error;
    if (!calc::capp::write_file(path, bytes, error)) {
        std::cerr << path << ": " << error << '\n';
        return 2;
    }
    std::cout << "Wrote " << path << " (" << bytes.size() << " bytes)\n";
    return 0;
}

int write_resource_fixture(const char* path) {
    std::string error;
    const auto bytes = calc::capp::create_resource_fixture(error);
    if (bytes.empty()) {
        std::cerr << "could not create resource fixture: " << error << '\n';
        return 1;
    }
    if (!calc::capp::write_file(path, bytes, error)) {
        std::cerr << "could not write resource fixture: " << error << '\n';
        return 1;
    }
    return 0;
}

int write_pin_refresh_fixture(const char* path, const bool updated) {
    std::string error;
    const auto bytes = calc::capp::create_pin_refresh_fixture(updated, error);
    if (bytes.empty() || !calc::capp::parse_package(bytes).valid) {
        std::cerr << "Invalid pin refresh fixture: " << error << '\n';
        return 1;
    }
    if (!calc::capp::write_file(path, bytes, error)) {
        std::cerr << path << ": " << error << '\n';
        return 2;
    }
    return 0;
}

int write_flash_edge_fixture(const char* path, const bool filler) {
    std::string error;
    const auto bytes = calc::capp::create_flash_edge_fixture(filler, error);
    if (bytes.empty() || !calc::capp::parse_package(bytes).valid) {
        std::cerr << "Invalid flash edge fixture: " << error << '\n';
        return 1;
    }
    if (!calc::capp::write_file(path, bytes, error)) {
        std::cerr << path << ": " << error << '\n';
        return 2;
    }
    return 0;
}

bool parse_uuid(const std::string_view text, std::array<std::uint8_t, 16>& id) {
    std::array<char, 32> digits{};
    std::size_t count = 0;
    for (const char value : text) {
        if (value == '-') continue;
        if (count >= digits.size()) return false;
        digits[count++] = value;
    }
    if (count != digits.size()) return false;
    for (std::size_t index = 0; index < id.size(); ++index) {
        unsigned int value{};
        const char* begin = digits.data() + index * 2u;
        const auto parsed = std::from_chars(begin, begin + 2u, value, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != begin + 2u || value > 0xffu) return false;
        id[index] = static_cast<std::uint8_t>(value);
    }
    return true;
}

bool parse_u32(const std::string_view text, std::uint32_t& value) {
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value, 10);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

int pack_elf(const char* const argv[]) {
    calc::capp::PackageSpec spec;
    std::string error;
    if (!parse_uuid(argv[5], spec.application_id)) {
        std::cerr << "application ID must be a 16-byte UUID\n";
        return 2;
    }
    spec.display_name = argv[6];
    spec.version = argv[7];
    spec.author = argv[8];
    spec.description = argv[9];
    spec.abi_minimum = CALC_ABI_VERSION;
    spec.abi_maximum = CALC_ABI_VERSION;
    if (!parse_u32(argv[10], spec.stack_size) || !parse_u32(argv[11], spec.heap_size)) {
        std::cerr << "stack and heap sizes must be unsigned decimal byte counts\n";
        return 2;
    }
    if (!calc::capp::read_application_elf(argv[2], spec.image, error)) {
        std::cerr << argv[2] << ": " << error << '\n';
        return 3;
    }
    if (!calc::capp::read_picon(argv[3], spec.icon, error)) {
        std::cerr << argv[3] << ": " << error << '\n';
        return 3;
    }
    const auto package = calc::capp::create_package(spec, error);
    if (package.empty()) {
        std::cerr << "could not assemble package: " << error << '\n';
        return 4;
    }
    if (!calc::capp::write_file(argv[4], package, error)) {
        std::cerr << argv[4] << ": " << error << '\n';
        return 2;
    }
    std::cout << "Packed " << spec.display_name << " into " << argv[4]
              << " (" << package.size() << " bytes)\n";
    return 0;
}

int pack_manifest(const char* const argv[]) {
    calc::capp::AppManifest manifest;
    std::string error;
    if (!calc::capp::read_manifest(argv[4], manifest, error)) {
        std::cerr << argv[4] << ": " << error << '\n';
        return 2;
    }
    calc::capp::PackageSpec spec;
    spec.application_id = manifest.application_id;
    spec.display_name = manifest.display_name;
    spec.version = manifest.version;
    spec.author = manifest.author;
    spec.description = manifest.description;
    spec.abi_minimum = manifest.abi_minimum;
    spec.abi_maximum = CALC_ABI_VERSION;
    spec.stack_size = manifest.stack_size;
    spec.heap_size = manifest.heap_size;
    spec.startup_flags = manifest.startup_flags;
    if (!calc::capp::read_application_elf(argv[2], spec.image, error)) {
        std::cerr << argv[2] << ": " << error << '\n';
        return 3;
    }
    const bool hybrid = std::string_view(argv[3]) != "-";
    if (hybrid && !calc::capp::read_sram_application_elf(argv[3], spec.sram_image, error)) {
        std::cerr << argv[3] << ": " << error << '\n';
        return 3;
    }
    if (!calc::capp::read_picon(manifest.icon_path.string(), spec.icon, error)) {
        std::cerr << manifest.icon_path << ": " << error << '\n';
        return 3;
    }
    if (!load_resources(manifest, spec.resources, error)) {
        std::cerr << manifest.resource_directory << ": " << error << '\n';
        return 3;
    }
    const auto package = calc::capp::create_package(spec, error);
    if (package.empty()) {
        std::cerr << "could not assemble package: " << error << '\n';
        return 4;
    }
    if (!calc::capp::write_file(argv[5], package, error)) {
        std::cerr << argv[5] << ": " << error << '\n';
        return 2;
    }
    std::cout << "Packed " << spec.display_name << " from " << argv[4] << " into "
              << argv[5] << " (" << package.size() << " bytes, "
              << (hybrid ? "hybrid SRAM/XIP, " : "XIP only, ")
              << spec.image.relocations.size() << " relocations, "
              << spec.resources.size() << " resources)\n";
    return 0;
}

}  // namespace

int main(const int argc, const char* const argv[]) {
    if (argc == 2 && std::string_view(argv[1]) == "version") {
        std::cout << "capp-pack 0.1.0 (experimental CAPP v0)\n";
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "inspect") {
        return inspect(argv[2], false);
    }
    if (argc == 3 && std::string_view(argv[1]) == "validate") {
        return inspect(argv[2], true);
    }
    if (argc == 3 && std::string_view(argv[1]) == "identity") {
        return print_identity(argv[2]);
    }
    if (argc == 3 && std::string_view(argv[1]) == "manifest-identity") {
        return print_manifest_identity(argv[2]);
    }
    if (argc == 3 && std::string_view(argv[1]) == "budget") {
        return print_budget(argv[2]);
    }
    if (argc == 3 && std::string_view(argv[1]) == "fixture") {
        return write_fixture(argv[2], calc::capp::LoaderFixture::normal);
    }
    if (argc == 4 && std::string_view(argv[1]) == "fixture-recovery") {
        const std::string_view variant(argv[2]);
        if (variant == "update") return write_fixture(argv[3], calc::capp::LoaderFixture::update);
        if (variant == "fault") return write_fixture(argv[3], calc::capp::LoaderFixture::fault);
        if (variant == "watchdog") return write_fixture(argv[3], calc::capp::LoaderFixture::watchdog);
    }
    if (argc == 3 && std::string_view(argv[1]) == "fixture-resources") {
        return write_resource_fixture(argv[2]);
    }
    if (argc == 4 && std::string_view(argv[1]) == "fixture-pin-refresh") {
        const std::string_view variant(argv[2]);
        if (variant == "base" || variant == "update")
            return write_pin_refresh_fixture(argv[3], variant == "update");
    }
    if (argc == 4 && std::string_view(argv[1]) == "fixture-flash-edge") {
        const std::string_view variant(argv[2]);
        if (variant == "filler" || variant == "edge")
            return write_flash_edge_fixture(argv[3], variant == "filler");
    }
    if (argc == 12 && std::string_view(argv[1]) == "pack-elf") {
        return pack_elf(argv);
    }
    if (argc == 6 && std::string_view(argv[1]) == "pack-manifest") {
        return pack_manifest(argv);
    }

    print_usage();
    return 1;
}
