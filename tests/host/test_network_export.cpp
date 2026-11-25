#include "host_export.hpp"

#include <calc/network_export.hpp>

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
    require(stream.good(), "test source file written");
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void finish(picoos::sim::HostExport& backend) {
    for (std::size_t count = 0U; count < 100U && backend.status().state !=
         calc::network_export::State::completed; ++count) {
        require(backend.poll() == CALC_OK, "export poll succeeds");
    }
    require(backend.status().state == calc::network_export::State::completed,
            "export reaches completed state");
}

calc::network_export::DirectoryEntry directory(const std::string_view name) {
    calc::network_export::DirectoryEntry entry{};
    require(name.size() <= calc::network_export::maximum_directory_name,
            "test directory name fits");
    std::copy(name.begin(), name.end(), entry.name.begin());
    entry.name[name.size()] = '\0';
    entry.length = name.size();
    return entry;
}

}  // namespace

int main() {
    using calc::network_export::State;

    calc::network_export::Job job;
    require(job.begin(8U) == CALC_OK && job.status().state == State::connecting,
            "job starts in connecting state");
    require(job.advance(1U) == CALC_ERROR_INVALID_STATE,
            "progress before connection is rejected");
    require(job.connected() == CALC_OK && job.advance(3U) == CALC_OK,
            "connected job accepts bounded progress");
    require(job.begin_publish() == CALC_ERROR_INVALID_STATE,
            "partial job cannot publish");
    require(job.advance(5U) == CALC_OK && job.begin_publish() == CALC_OK &&
                job.complete() == CALC_OK,
            "complete transfer publishes and completes");
    require(job.release() == CALC_OK && job.status().state == State::idle,
            "terminal job releases to idle");

    calc::network_export::DestinationPath destination;
    require(destination.at_root() && !destination.parent(), "picker cannot leave root");
    require(destination.enter("Reports") == CALC_OK &&
                destination.enter("2026") == CALC_OK && destination.value() == "Reports/2026",
            "picker enters child directories");
    require(destination.enter("..") == CALC_ERROR_INVALID_ARGUMENT,
            "picker rejects traversal component");
    require(destination.parent() && destination.value() == "Reports" &&
                destination.parent() && destination.at_root(),
            "picker returns through parents to root");
    require(destination.set("A//B") == CALC_ERROR_INVALID_ARGUMENT,
            "picker rejects malformed relative path");
    const std::string maximum_path(calc::files::maximum_relative_path, 'x');
    require(destination.set(maximum_path) == CALC_OK &&
                destination.enter("child") == CALC_ERROR_NO_SPACE,
            "full-length picker path rejects another component without overflow");
    destination.reset();

    calc::network_export::FolderPicker picker;
    picker.begin();
    require(picker.awaiting_page() && picker.row_count() == 0U,
            "folder picker begins waiting for its root page");
    const std::array root_page{directory("Alpha"), directory("Beta")};
    require(picker.set_page(0U, root_page, true) == CALC_OK && picker.row_count() == 4U &&
                picker.row(0U).kind == calc::network_export::PickerRowKind::export_here &&
                picker.row(3U).kind == calc::network_export::PickerRowKind::next_page,
            "root picker page contains confirmation, folders, and paging");
    picker.move_next();
    require(picker.activate().action == calc::network_export::PickerAction::reload &&
                picker.path().value() == "Alpha" && picker.awaiting_page(),
            "activating a folder enters it and requests a fresh page");
    const std::array alpha_page{directory("Daily")};
    require(picker.set_page(0U, alpha_page, false) == CALC_OK && picker.row_count() == 3U &&
                picker.row(1U).kind == calc::network_export::PickerRowKind::parent,
            "child picker page exposes bounded parent navigation");
    require(picker.back().action == calc::network_export::PickerAction::reload &&
                picker.path().at_root(),
            "Back returns from a child folder to the configured root");
    require(picker.set_page(0U, root_page, true) == CALC_OK,
            "root page can be supplied after returning");
    picker.move_previous();
    const auto next_page = picker.activate();
    require(next_page.action == calc::network_export::PickerAction::reload &&
                next_page.offset == root_page.size(),
            "wrapped selection can request the next directory page");
    const std::array final_page{directory("Gamma")};
    require(picker.set_page(root_page.size(), final_page, false) == CALC_OK &&
                picker.row(picker.row_count() - 1U).kind ==
                    calc::network_export::PickerRowKind::previous_page,
            "later page exposes previous-page navigation");
    require(picker.back().action == calc::network_export::PickerAction::cancelled,
            "Back at the configured root cancels the picker");
    picker.begin();
    require(picker.set_page(0U, {}, false) == CALC_OK &&
                picker.activate().action == calc::network_export::PickerAction::export_here,
            "empty root still permits explicit Export here confirmation");

    const auto base = std::filesystem::temp_directory_path() / "picoos-network-export-tests";
    const auto source_root = base / "source";
    const auto export_root = base / "remote";
    std::error_code error;
    std::filesystem::remove_all(base, error);
    require(!error, "old test directory removed");
    std::filesystem::create_directories(source_root / "reports", error);
    require(!error, "source directory created");
    std::filesystem::create_directories(export_root / "Alpha" / "Daily", error);
    require(!error, "destination directory created");
    std::filesystem::create_directories(export_root / "Beta", error);
    require(!error, "second destination directory created");

    const std::string payload(12'000U, 'P');
    write_file(source_root / "reports" / "result.csv", payload);

    picoos::sim::HostExport backend;
    require(backend.begin(source_root, export_root) == CALC_OK,
            "host export backend starts");
    std::array<picoos::sim::ExportDirectoryEntry, 1U> entries{};
    std::size_t entry_count{};
    bool more{};
    require(backend.list_directories({}, 0U, entries, entry_count, more) == CALC_OK &&
                entry_count == 1U && more &&
                std::string_view(entries[0].name.data(), entries[0].length) == "Alpha",
            "folder list is sorted and paged");
    require(backend.list_directories("Alpha", 0U, entries, entry_count, more) == CALC_OK &&
                entry_count == 1U && !more &&
                std::string_view(entries[0].name.data(), entries[0].length) == "Daily",
            "folder navigation lists a child directory");
    require(backend.list_directories("..", 0U, entries, entry_count, more) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "folder listing cannot escape export root");

    require(backend.start("reports/result.csv", "Alpha/Daily", "result.csv") == CALC_OK,
            "export starts with scoped source and selected folder");
    finish(backend);
    require(read_file(export_root / "Alpha" / "Daily" / "result.csv") == payload,
            "completed export matches source bytes");
    require(std::filesystem::exists(source_root / "reports" / "result.csv"),
            "completed export preserves local source");
    require(!std::filesystem::exists(export_root / "Alpha" / "Daily" /
                                     ".picoos-result.csv.part"),
            "completed export leaves no temporary file");
    require(backend.release() == CALC_OK, "completed export releases");

    require(backend.start("reports/result.csv", "Alpha/Daily", "result.csv") ==
                CALC_ERROR_ALREADY_EXISTS,
            "existing destination fails without replacement");
    require(backend.start("../result.csv", "Alpha", "bad.csv") ==
                CALC_ERROR_INVALID_ARGUMENT,
            "source traversal is rejected");
    require(backend.start("reports/result.csv", "../Alpha", "bad.csv") ==
                CALC_ERROR_INVALID_ARGUMENT,
            "destination traversal is rejected");

    require(backend.start("reports/result.csv", "Beta", "cancelled.csv") == CALC_OK,
            "cancellable export starts");
    require(backend.poll() == CALC_OK && backend.poll() == CALC_OK,
            "cancellable export connects and transfers a chunk");
    require(backend.cancel() == CALC_OK && backend.status().state == State::cancelled,
            "active export cancels");
    require(!std::filesystem::exists(export_root / "Beta" / "cancelled.csv") &&
                !std::filesystem::exists(export_root / "Beta" /
                                         ".picoos-cancelled.csv.part"),
            "cancel removes remote temporary and final files");
    require(std::filesystem::exists(source_root / "reports" / "result.csv"),
            "cancel preserves local source");
    require(backend.release() == CALC_OK, "cancelled export releases");

    backend.set_failure_after(4'096U);
    require(backend.start("reports/result.csv", "Beta", "failed.csv") == CALC_OK,
            "failure-injected export starts");
    require(backend.poll() == CALC_OK && backend.poll() == CALC_OK,
            "failure-injected export reaches threshold");
    require(backend.poll() == CALC_ERROR_IO && backend.status().state == State::failed,
            "injected transport failure becomes terminal failure");
    require(!std::filesystem::exists(export_root / "Beta" / "failed.csv") &&
                !std::filesystem::exists(export_root / "Beta" / ".picoos-failed.csv.part"),
            "failed export removes remote temporary and final files");
    require(backend.release() == CALC_OK, "failed export releases");

    backend.end();
    std::filesystem::remove_all(base, error);
    require(!error, "test directory cleanup succeeds");

    std::cout << "Network export foundation tests passed\n";
    return 0;
}
