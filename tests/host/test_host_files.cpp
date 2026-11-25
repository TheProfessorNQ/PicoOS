#include "host_files.hpp"

#include <calc/api.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <process.h>
#include <string>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    const std::filesystem::path base =
        std::filesystem::temp_directory_path() /
        ("picoos-host-files-" + std::to_string(_getpid()));
    const std::filesystem::path root = base / "private";
    std::error_code error;
    std::filesystem::remove_all(base, error);

    picoos::sim::HostFiles files;
    require(files.begin(root) == CALC_OK, "host file scope begins");
    require(files.public_shared_root() == std::filesystem::weakly_canonical(base / "shared") &&
                std::filesystem::is_directory(files.public_shared_root()),
            "public Shared directory is distinct and ready");
    const CalcFilesApi& api = *files.api();

    constexpr std::array<unsigned char, 5> payload{'h', 'e', 'l', 'l', 'o'};
    require(api.replace(api.context, "settings.bin", 12U, payload.data(), payload.size()) ==
                CALC_OK,
            "recoverable replacement succeeds");

    CalcFileInfo info{static_cast<std::uint32_t>(sizeof(CalcFileInfo)), 0U, 0U};
    require(api.stat(api.context, "settings.bin", 12U, &info) == CALC_OK &&
                info.size == payload.size(),
            "stat reports replacement size");

    CalcFileHandle handle{};
    require(api.open(api.context, "settings.bin", 12U, CALC_FILE_OPEN_READ, &handle) == CALC_OK,
            "read handle opens");
    std::array<unsigned char, 8> buffer{};
    std::size_t read{};
    require(api.read(api.context, handle, buffer.data(), buffer.size(), &read) == CALC_OK &&
                read == payload.size() &&
                std::equal(payload.begin(), payload.end(), buffer.begin()),
            "read returns exact bytes");
    require(api.close(api.context, handle) == CALC_OK, "handle closes");
    require(api.read(api.context, handle, buffer.data(), buffer.size(), &read) ==
                CALC_ERROR_PERMISSION_DENIED,
            "stale handle cannot be reused");

    require(api.open(api.context, "../escape", 9U, CALC_FILE_OPEN_READ, &handle) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "parent traversal rejected by backend");
    require(api.open(api.context, "C:/escape", 9U, CALC_FILE_OPEN_READ, &handle) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "drive path rejected by backend");

    require(api.make_directory(api.context, "nested", 6U) == CALC_OK,
            "directory creation succeeds");
    require(api.rename(api.context, "settings.bin", 12U, "nested/moved.bin", 16U) == CALC_OK,
            "rename remains inside scope");
    require(api.remove(api.context, "nested/moved.bin", 16U) == CALC_OK,
            "file removal succeeds");

    const CalcSharedFilesApi& shared = *files.shared_api();
    constexpr std::array<std::uint8_t, CALC_APPLICATION_ID_SIZE> owner{
        1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U, 16U};
    require(shared.replace(shared.context, owner.data(), "variables.bin", 13U,
                           payload.data(), payload.size()) == CALC_OK,
            "shared record replacement succeeds");
    buffer.fill(0U);
    std::size_t shared_size{};
    require(shared.read(shared.context, owner.data(), "variables.bin", 13U,
                        buffer.data(), buffer.size(), &shared_size) == CALC_OK &&
                shared_size == payload.size() &&
                std::equal(payload.begin(), payload.end(), buffer.begin()),
            "shared record can be read by owner identity");
    require(shared.read(shared.context, owner.data(), "variables.bin", 13U,
                        buffer.data(), 2U, &shared_size) == CALC_ERROR_NO_SPACE &&
                shared_size == payload.size(),
            "shared read reports required capacity");
    require(shared.read(shared.context, owner.data(), "../escape", 9U,
                        buffer.data(), buffer.size(), &shared_size) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "shared paths reject traversal");
    require(std::filesystem::exists(
                base / "_picoos-system" / "records" /
                "0102030405060708090a0b0c0d0e0f10" / "variables.bin") &&
                std::filesystem::is_empty(base / "shared"),
            "structured app records stay hidden outside public Shared");

    files.end();
    std::filesystem::remove_all(base, error);
    require(!error, "test data cleanup succeeds");
    std::cout << "host files tests passed\n";
    return 0;
}
