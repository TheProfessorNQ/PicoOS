#ifndef CALC_FIRMWARE_APP_CATALOG_HPP
#define CALC_FIRMWARE_APP_CATALOG_HPP

#include <calc/capp_format.h>
#include <calc/store_files.h>
#include <calc/identity_audit.hpp>
#include <calc/launcher_model.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::app {

enum class PackageSummaryStatus : std::uint8_t {
    launchable,
    invalid,
    identity_conflict,
    identity_audit_incomplete,
};

struct AppSummary {
    std::uint8_t startup_flags{};
    std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE> application_id{};
    std::array<char, 33> display_name{};
    std::array<char, 17> version{};
    std::array<char, 161> description{};
    std::array<char, 273> path{};
    std::array<std::uint16_t, CALC_CAPP_ICON_PALETTE_ENTRIES_V0> palette{};
    std::array<std::uint8_t, CALC_CAPP_ICON_PIXEL_BYTES_V0> pixels{};
    bool transparent_index_zero{};
    PackageSummaryStatus status{PackageSummaryStatus::invalid};
};

struct FolderSummary {
    std::array<char, 65> display_name{};
    std::array<char, 273> path{};
};

struct DirectorySummary {
    std::size_t app_count{};
    std::size_t folder_count{};
};

// Compact ID-to-name queries for views that must not depend on the current
// launcher page. No icons, descriptions or executable bytes are retained.
struct SavedAppName {
    identity::ApplicationId application_id{};
    std::array<char, 33> display_name{};
    PackageSummaryStatus status{PackageSummaryStatus::invalid};
};

struct CatalogKey {
    launcher::EntryKind kind{launcher::EntryKind::none};
    std::array<char, 65> name{};
    std::array<char, 273> path{};
};
struct CatalogPage {
    DirectorySummary listing{};
    std::size_t count{}, first{}, total{};
    bool complete{true};
};

class Catalog final {
public:
    explicit Catalog(void (*progress)() = nullptr) : progress_(progress) {}
    void set_available(bool available) { available_ = available; }
    // Bounded sorted cursor paging. Reverse selects the closest preceding keys.
    // Keys/entries hold one visual page; app/folder summaries are compact.
    [[nodiscard]] CatalogPage scan_page(const char* directory, const char* search,
        const CatalogKey* anchor, bool reverse, std::span<CatalogKey> keys,
        std::span<AppSummary> apps, std::span<FolderSummary> folders,
        std::span<launcher::Selection> entries) const;
    [[nodiscard]] bool inspect(const char* path, AppSummary& app) const;
    [[nodiscard]] DirectorySummary scan_directory(
        const char* directory, std::span<AppSummary> apps,
        std::span<FolderSummary> folders) const;
    void audit_identities(const char* root, identity::Audit& audit) const;
    // Resolve saved IDs across the entire app tree while performing the same
    // bounded identity audit used for ordinary directory listings.
    [[nodiscard]] DirectorySummary scan_saved(
        const char* root, std::span<const identity::ApplicationId> ids,
        std::span<AppSummary> apps, identity::Audit& audit) const;
    bool store_inventory(std::span<CalcStoreItem> items) const;
    void resolve_names(const char* root, std::span<SavedAppName> names,
                       identity::Audit& audit) const;
private:
    void (*progress_)(){};
    bool available_{true};
};

}  // namespace calc::app

#endif
