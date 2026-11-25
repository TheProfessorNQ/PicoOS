#include "host_import.hpp"

#include <calc/network_import.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void write_file(const std::filesystem::path& path, const std::string_view data) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(data.data(), static_cast<std::streamsize>(data.size()));
    require(stream.good(), "test remote file written");
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

calc::network_import::Entry entry(const std::string_view name,
                                  const calc::network_import::EntryKind kind,
                                  const std::uint64_t size = 0U) {
    calc::network_import::Entry value{};
    require(name.size() <= calc::network_import::maximum_entry_name,
            "test entry name fits");
    std::copy(name.begin(), name.end(), value.name.begin());
    value.name[name.size()] = '\0';
    value.length = name.size();
    value.kind = kind;
    value.size = size;
    return value;
}

void finish(picoos::sim::HostImport& backend) {
    for (std::size_t count = 0U; count < 100U && backend.status().state !=
         calc::network_import::State::completed; ++count) {
        require(backend.poll() == CALC_OK, "import poll succeeds");
    }
    require(backend.status().state == calc::network_import::State::completed,
            "import reaches completed state");
}

}  // namespace

int main() {
    using calc::network_import::EntryKind;
    using calc::network_import::PickerAction;
    using calc::network_import::PickerRowKind;
    using calc::network_import::State;

    calc::network_import::FilePicker picker;
    picker.begin();
    const std::array root_page{entry("Reports", EntryKind::directory),
                               entry("readme.txt", EntryKind::file, 12U)};
    require(picker.set_page(0U, root_page, true) == CALC_OK &&
                picker.row_count() == 3U && picker.row(0U).kind ==
                    PickerRowKind::directory &&
                picker.row(1U).kind == PickerRowKind::file &&
                picker.row(2U).kind == PickerRowKind::next_page,
            "file picker exposes folders, files, and paging");
    picker.move_next();
    const auto selected = picker.activate();
    require(selected.action == PickerAction::selected &&
                selected.selected_name == "readme.txt",
            "file activation selects rather than enters a remote file");
    picker.begin();
    require(picker.set_page(0U, root_page, false) == CALC_OK &&
                picker.activate().action == PickerAction::reload &&
                picker.path().value() == "Reports",
            "directory activation enters and requests a new page");
    const std::array child_page{entry("result.csv", EntryKind::file, 20U)};
    require(picker.set_page(0U, child_page, false) == CALC_OK &&
                picker.row(0U).kind == PickerRowKind::parent &&
                picker.back().action == PickerAction::reload && picker.path().at_root(),
            "Back returns from a child directory");
    require(picker.set_page(0U, root_page, false) == CALC_OK &&
                picker.back().action == PickerAction::cancelled,
            "Back at the configured root cancels import selection");
    picker.begin();
    require(picker.set_page(0U, {}, false) == CALC_OK && picker.row_count() == 0U &&
                picker.activate().result == CALC_ERROR_INVALID_STATE,
            "empty remote directory cannot create a selection");

    const auto base = std::filesystem::temp_directory_path() / "picoos-network-import-tests";
    const auto local_root = base / "local";
    const auto remote_root = base / "remote";
    std::error_code error;
    std::filesystem::remove_all(base, error);
    require(!error, "old import test directory removed");
    std::filesystem::create_directories(local_root / "inbox", error);
    require(!error, "local destination created");
    std::filesystem::create_directories(remote_root / "Reports" / "Daily", error);
    require(!error, "remote source directory created");
    std::filesystem::create_directories(remote_root / "Archive", error);
    require(!error, "second remote directory created");
    const std::string payload(12'000U, 'I');
    write_file(remote_root / "Reports" / "Daily" / "result.csv", payload);
    write_file(remote_root / "root.txt", "root");

    picoos::sim::HostImport backend;
    require(backend.begin(local_root, remote_root) == CALC_OK,
            "host import backend starts");
    std::array<calc::network_import::Entry, 2U> entries{};
    std::size_t count{};
    bool more{};
    require(backend.list({}, 0U, entries, count, more) == CALC_OK && count == 2U && more &&
                entries[0].kind == EntryKind::directory &&
                entries[0].view() == "Archive" && entries[1].view() == "Reports",
            "remote listing is directories-first, sorted, and paged");
    require(backend.list("Reports/Daily", 0U, entries, count, more) == CALC_OK &&
                count == 1U && !more && entries[0].kind == EntryKind::file &&
                entries[0].view() == "result.csv" && entries[0].size == payload.size(),
            "remote child listing reports regular files and sizes");
    require(backend.list("..", 0U, entries, count, more) == CALC_ERROR_INVALID_ARGUMENT,
            "remote listing cannot escape configured root");
    std::string first;
    require(backend.find_first_file(first) == CALC_OK && first == "Reports/Daily/result.csv",
            "headless selection deterministically finds the first relative file");

    require(backend.start("Reports/Daily/result.csv", "inbox") == CALC_OK,
            "import starts with selected remote file and scoped local folder");
    require(backend.local_path() == "inbox/result.csv",
            "import reports its eventual app-private local path");
    finish(backend);
    require(read_file(local_root / "inbox" / "result.csv") == payload,
            "completed import matches remote bytes");
    require(read_file(remote_root / "Reports" / "Daily" / "result.csv") == payload,
            "completed import preserves remote source");
    require(!std::filesystem::exists(local_root / "inbox" / ".picoos-import.part"),
            "completed import leaves no temporary local file");
    require(backend.release() == CALC_OK, "completed import releases");

    require(backend.start("Reports/Daily/result.csv", "inbox") ==
                CALC_ERROR_ALREADY_EXISTS,
            "existing local destination fails without replacement");
    require(backend.start("../root.txt", "inbox") == CALC_ERROR_INVALID_ARGUMENT,
            "remote traversal is rejected");
    require(backend.start("root.txt", "../inbox") == CALC_ERROR_INVALID_ARGUMENT,
            "local traversal is rejected");

    require(backend.start("root.txt", {}) == CALC_OK,
            "root destination import starts");
    require(backend.poll() == CALC_OK && backend.cancel() == CALC_OK &&
                backend.status().state == State::cancelled,
            "active import cancels");
    require(!std::filesystem::exists(local_root / "root.txt") &&
                !std::filesystem::exists(local_root / ".picoos-import.part"),
            "cancel removes local temporary and unpublished final files");
    require(std::filesystem::exists(remote_root / "root.txt"),
            "cancel preserves remote source");
    require(backend.release() == CALC_OK, "cancelled import releases");

    backend.set_failure_after(4'096U);
    require(backend.start("Reports/Daily/result.csv", {}) == CALC_OK,
            "failure-injected import starts");
    require(backend.poll() == CALC_OK && backend.poll() == CALC_OK &&
                backend.poll() == CALC_ERROR_IO && backend.status().state == State::failed,
            "injected download failure becomes terminal");
    require(!std::filesystem::exists(local_root / "result.csv") &&
                !std::filesystem::exists(local_root / ".picoos-import.part"),
            "failed import removes incomplete local data");
    require(backend.release() == CALC_OK, "failed import releases");

    backend.end();
    std::filesystem::remove_all(base, error);
    require(!error, "import test directory cleanup succeeds");
    std::cout << "Network import foundation tests passed\n";
    return 0;
}
