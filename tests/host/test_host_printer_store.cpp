#include "host_printer_store.hpp"

#include <calc/printer_manager.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string_view>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

template <std::size_t Size>
void assign(std::array<char, Size>& destination, const std::string_view source) {
    std::copy(source.begin(), source.end(), destination.begin());
    destination[source.size()] = '\0';
}

calc::print::Profile printer() {
    calc::print::Profile profile{};
    assign(profile.id, "printer.loopback");
    assign(profile.display_name, "Loopback Printer");
    assign(profile.host, "127.0.0.1");
    profile.evidence = calc::print::evidence_raw_port;
    profile.languages = calc::print::language_bit(calc::print::Language::pdf);
    profile.paper_sizes = calc::print::paper_letter;
    profile.default_paper = calc::print::paper_letter;
    return profile;
}

}  // namespace

int main() {
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("picoos-printer-store-" + std::to_string(nonce));

    picoos::sim::HostPrinterStore store;
    require(store.begin(root) == CALC_OK,
            "host printer store creates its OS-owned data directory");
    calc::print::Manager first;
    require(first.begin(store.backend()) == CALC_OK &&
                first.state() == calc::print::ManagerState::empty,
            "new host store begins empty");
    std::size_t index{};
    require(first.merge(printer(), index) == CALC_OK &&
                first.make_default(index) == CALC_OK &&
                std::filesystem::file_size(store.path()) ==
                    calc::print::encoded_catalog_size,
            "profile manager atomically writes the fixed-size host catalog");

    picoos::sim::HostPrinterStore reopened_store;
    require(reopened_store.begin(root) == CALC_OK, "host store reopens");
    calc::print::Manager restored;
    require(restored.begin(reopened_store.backend()) == CALC_OK &&
                restored.catalog().count == 1U && restored.catalog().has_default &&
                restored.catalog().profiles[0].name_text() == "Loopback Printer",
            "host printer profile survives a complete store and manager restart");

    std::error_code cleanup_error;
    std::filesystem::remove_all(root, cleanup_error);
    require(!cleanup_error, "test printer store cleans up its isolated temporary directory");
    std::cout << "host printer store tests passed\n";
    return 0;
}
