#include <calc/printer_manager.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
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
    require(source.size() < Size, "test string fits");
    std::copy(source.begin(), source.end(), destination.begin());
    destination[source.size()] = '\0';
}

calc::print::Profile printer(const std::string_view id, const std::string_view name,
                             const std::string_view host) {
    calc::print::Profile profile{};
    assign(profile.id, id);
    assign(profile.display_name, name);
    assign(profile.host, host);
    assign(profile.model, "Laser Printer 4000");
    profile.evidence = calc::print::evidence_mdns | calc::print::evidence_raw_port;
    profile.languages = calc::print::language_bit(calc::print::Language::pdf) |
                        calc::print::language_bit(calc::print::Language::pcl5e);
    profile.paper_sizes = calc::print::paper_letter | calc::print::paper_a4;
    profile.default_paper = calc::print::paper_letter;
    profile.resolution_dpi = 600U;
    profile.last_seen_unix_seconds = 1'794'000'000;
    return profile;
}

struct MemoryStore {
    std::array<std::uint8_t, calc::print::encoded_catalog_size> bytes{};
    std::size_t size{};
    bool present{};
    bool fail_load{};
    bool fail_replace{};
    std::size_t replacements{};

    static CalcResult load(void* context, void* destination, const std::size_t capacity,
                           std::size_t& bytes_read) {
        auto& self = *static_cast<MemoryStore*>(context);
        bytes_read = 0U;
        if (self.fail_load) return CALC_ERROR_IO;
        if (!self.present) return CALC_ERROR_NOT_FOUND;
        if (self.size > capacity) return CALC_ERROR_NO_SPACE;
        std::copy_n(self.bytes.data(), self.size,
                    static_cast<std::uint8_t*>(destination));
        bytes_read = self.size;
        return CALC_OK;
    }

    static CalcResult replace(void* context, const void* data, const std::size_t size) {
        auto& self = *static_cast<MemoryStore*>(context);
        if (self.fail_replace) return CALC_ERROR_IO;
        if (size != self.bytes.size()) return CALC_ERROR_INVALID_ARGUMENT;
        std::copy_n(static_cast<const std::uint8_t*>(data), size, self.bytes.data());
        self.size = size;
        self.present = true;
        ++self.replacements;
        return CALC_OK;
    }

    [[nodiscard]] calc::print::CatalogStore backend() {
        return {this, load, replace};
    }
};

}  // namespace

int main() {
    using namespace calc::print;

    MemoryStore store;
    Manager manager;
    require(manager.begin(store.backend()) == CALC_OK &&
                manager.state() == ManagerState::empty && manager.catalog().count == 0U,
            "missing catalog starts as an empty usable store");

    std::size_t index{};
    require(manager.merge(printer("printer.office", "Office", "office.local"), index) ==
                CALC_OK && index == 0U && manager.catalog().count == 1U &&
                store.replacements == 1U,
            "discovery is durably committed");
    require(manager.make_default(0U) == CALC_OK && manager.catalog().has_default,
            "default printer is durably selected");
    require(manager.set_display_name(0U, "Inspection Room") == CALC_OK &&
                manager.catalog().profiles[0].name_text() == "Inspection Room" &&
                (manager.catalog().profiles[0].flags & profile_user_name) != 0U,
            "user printer name is stored as an explicit override");
    require(manager.set_preferred_language(0U, Language::pcl5e) == CALC_OK &&
                effective_language(manager.catalog().profiles[0]) == Language::pcl5e,
            "supported printer language can be pinned");
    require(manager.set_preferred_language(0U, Language::postscript) ==
                CALC_ERROR_UNSUPPORTED,
            "unsupported printer language is rejected");
    require(manager.set_preferred_language(0U, static_cast<Language>(99U)) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "unknown printer language value is rejected safely");
    require(manager.set_default_paper(0U, paper_a4) == CALC_OK &&
                manager.catalog().profiles[0].default_paper == paper_a4,
            "supported paper override is persisted");

    Manager restored;
    require(restored.begin(store.backend()) == CALC_OK &&
                restored.state() == ManagerState::loaded && restored.catalog().count == 1U &&
                restored.catalog().has_default &&
                restored.catalog().profiles[0].name_text() == "Inspection Room" &&
                effective_language(restored.catalog().profiles[0]) == Language::pcl5e,
            "catalog and preferences survive a service restart");

    const Catalog before_failure = restored.catalog();
    store.fail_replace = true;
    require(restored.set_display_name(0U, "Must Not Commit") == CALC_ERROR_IO &&
                restored.catalog().profiles[0].name_text() ==
                    before_failure.profiles[0].name_text() &&
                restored.catalog().sequence == before_failure.sequence,
            "failed atomic replace rolls back the visible catalog");
    store.fail_replace = false;

    require(restored.merge(printer("printer.shipping", "Shipping", "shipping.local"),
                           index) == CALC_OK &&
                restored.make_default(1U) == CALC_OK && restored.remove(0U) == CALC_OK &&
                restored.catalog().count == 1U && restored.catalog().has_default &&
                restored.catalog().default_index == 0U &&
                restored.catalog().profiles[0].id_text() == "printer.shipping",
            "removing an earlier profile keeps the later default selected");
    require(restored.remove(0U) == CALC_OK && restored.catalog().count == 0U &&
                !restored.catalog().has_default && restored.state() == ManagerState::empty,
            "removing the default clears it and returns to empty state");

    MemoryStore corrupt;
    corrupt.present = true;
    corrupt.size = corrupt.bytes.size();
    corrupt.bytes.fill(0x5aU);
    Manager recovery;
    require(recovery.begin(corrupt.backend()) == CALC_ERROR_IO &&
                recovery.state() == ManagerState::corrupt &&
                recovery.catalog_error() == CatalogError::magic,
            "corrupt catalog is reported and not treated as empty");
    require(recovery.reset() == CALC_OK && recovery.state() == ManagerState::empty,
            "explicit reset recovers a corrupt catalog");
    Manager recovered;
    require(recovered.begin(corrupt.backend()) == CALC_OK &&
                recovered.state() == ManagerState::empty,
            "reset writes a valid empty catalog");

    MemoryStore unavailable;
    unavailable.fail_load = true;
    Manager failed;
    require(failed.begin(unavailable.backend()) == CALC_ERROR_IO &&
                failed.state() == ManagerState::io_error,
            "storage errors remain distinct from a missing catalog");

    std::cout << "printer manager tests passed\n";
    return 0;
}
