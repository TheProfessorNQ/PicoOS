#include "app/catalog.hpp"

#include <calc/api.h>
#include <calc/capp_discovery.hpp>
#include <calc/capp_format.h>
#include <ff.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>

namespace calc::app {
namespace {

std::array<std::uint8_t, 4U * 1024U> metadata_buffer{};
std::array<std::uint8_t, CALC_CAPP_ICON_BYTES_V0> icon_buffer{};

std::uint16_t read_u16(const std::span<const std::uint8_t> bytes, const std::size_t offset) {
    return static_cast<std::uint16_t>(bytes[offset]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[offset + 1U]) << 8U);
}

std::uint32_t read_u32(const std::span<const std::uint8_t> bytes, const std::size_t offset) {
    return static_cast<std::uint32_t>(bytes[offset]) |
           (static_cast<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (static_cast<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (static_cast<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

bool bytes_zero(const std::span<const std::uint8_t> bytes) {
    return std::all_of(bytes.begin(), bytes.end(), [](const std::uint8_t value) { return value == 0U; });
}

bool has_capp_extension(const char* name) {
    if (name == nullptr) {
        return false;
    }
    const std::size_t length = std::strlen(name);
    if (length < 5U) {
        return false;
    }
    constexpr char extension[] = ".capp";
    for (std::size_t index = 0; index < 5U; ++index) {
        const auto character = static_cast<unsigned char>(name[length - 5U + index]);
        if (static_cast<char>(std::tolower(character)) != extension[index]) {
            return false;
        }
    }
    return true;
}

bool read_exact(FIL& file, const std::uint32_t offset, const std::span<std::uint8_t> destination) {
    if (destination.size() > UINT32_MAX) return false;
    if (f_lseek(&file, offset) != FR_OK) {
        return false;
    }
    UINT bytes_read{};
    const FRESULT result = f_read(&file, destination.data(),
                                  static_cast<UINT>(destination.size()), &bytes_read);
    return result == FR_OK && bytes_read == destination.size();
}

bool permitted_utf8_text(const std::span<const std::uint8_t> bytes) {
    std::size_t index = 0;
    while (index < bytes.size()) {
        const std::uint8_t first = bytes[index];
        if (first <= 0x7fU) {
            if (first < 0x20U || first == 0x7fU) {
                return false;
            }
            ++index;
            continue;
        }
        std::size_t continuation_count{};
        std::uint32_t code_point{};
        std::uint32_t minimum{};
        if ((first & 0xe0U) == 0xc0U) {
            continuation_count = 1;
            code_point = first & 0x1fU;
            minimum = 0x80U;
        } else if ((first & 0xf0U) == 0xe0U) {
            continuation_count = 2;
            code_point = first & 0x0fU;
            minimum = 0x800U;
        } else if ((first & 0xf8U) == 0xf0U) {
            continuation_count = 3;
            code_point = first & 0x07U;
            minimum = 0x10000U;
        } else {
            return false;
        }
        if (continuation_count > bytes.size() - index - 1U) {
            return false;
        }
        for (std::size_t continuation = 0; continuation < continuation_count; ++continuation) {
            const std::uint8_t next = bytes[index + continuation + 1U];
            if ((next & 0xc0U) != 0x80U) {
                return false;
            }
            code_point = (code_point << 6U) | (next & 0x3fU);
        }
        if (code_point < minimum || code_point > 0x10ffffU ||
            (code_point >= 0xd800U && code_point <= 0xdfffU)) {
            return false;
        }
        index += continuation_count + 1U;
    }
    return true;
}

bool copy_metadata_value(const std::span<const std::uint8_t> value, const std::span<char> output) {
    if (value.empty() || value.size() >= output.size() || !permitted_utf8_text(value)) {
        return false;
    }
    std::copy(value.begin(), value.end(), output.begin());
    output[value.size()] = '\0';
    return true;
}

bool decode_metadata(const std::span<const std::uint8_t> section, AppSummary& summary) {
    if (!std::equal(std::begin(CALC_CAPP_METADATA_MAGIC), std::end(CALC_CAPP_METADATA_MAGIC),
                    section.begin()) ||
        read_u16(section, 4) != 0U || read_u16(section, 6) != 0U ||
        read_u32(section, 8) != section.size() || read_u16(section, 14) != 0U) {
        return false;
    }
    const std::uint16_t entry_count = read_u16(section, 12);
    if (entry_count < 2U || entry_count > 16U) {
        return false;
    }
    std::array<bool, 5> seen{};
    std::size_t cursor = 16;
    for (std::uint16_t index = 0; index < entry_count; ++index) {
        if (section.size() - cursor < 8U) {
            return false;
        }
        const std::uint16_t type = read_u16(section, cursor);
        const std::uint16_t flags = read_u16(section, cursor + 2U);
        const std::uint32_t value_size = read_u32(section, cursor + 4U);
        cursor += 8U;
        if (type < CALC_CAPP_METADATA_DISPLAY_NAME || type > CALC_CAPP_METADATA_DESCRIPTION ||
            flags != 0U || seen[type] || value_size > section.size() - cursor) {
            return false;
        }
        const auto value = section.subspan(cursor, value_size);
        bool accepted = true;
        if (type == CALC_CAPP_METADATA_DISPLAY_NAME) {
            accepted = copy_metadata_value(value, summary.display_name);
        } else if (type == CALC_CAPP_METADATA_VERSION) {
            accepted = copy_metadata_value(value, summary.version);
        } else if (type == CALC_CAPP_METADATA_DESCRIPTION) {
            accepted = value.empty() || copy_metadata_value(value, summary.description);
        } else {
            constexpr std::array<std::uint32_t, 5> limits = {0U, 32U, 16U, 64U, 160U};
            accepted = value_size <= limits[type] && (value.empty() || permitted_utf8_text(value));
        }
        if (!accepted) {
            return false;
        }
        seen[type] = true;
        cursor += value_size;
        const std::size_t padded_cursor = (cursor + 3U) & ~std::size_t{3U};
        if (padded_cursor > section.size() ||
            !bytes_zero(section.subspan(cursor, padded_cursor - cursor))) {
            return false;
        }
        cursor = padded_cursor;
    }
    return cursor == section.size() && seen[CALC_CAPP_METADATA_DISPLAY_NAME] &&
           seen[CALC_CAPP_METADATA_VERSION];
}

bool decode_icon(const std::span<const std::uint8_t> section, AppSummary& summary) {
    if (!std::equal(std::begin(CALC_CAPP_ICON_MAGIC), std::end(CALC_CAPP_ICON_MAGIC),
                    section.begin())) {
        return false;
    }
    const std::uint32_t flags = read_u32(section, 12);
    if (read_u16(section, 4) != CALC_CAPP_ICON_INDEXED4_RGB565 ||
        read_u16(section, 6) != CALC_CAPP_ICON_WIDTH_V0 ||
        read_u16(section, 8) != CALC_CAPP_ICON_HEIGHT_V0 ||
        read_u16(section, 10) != CALC_CAPP_ICON_PALETTE_ENTRIES_V0 ||
        (flags & ~1U) != 0U || read_u16(section, 14) != 0U ||
        read_u16(section, 16) != CALC_CAPP_ICON_HEADER_SIZE_V0 ||
        read_u16(section, 18) !=
            CALC_CAPP_ICON_HEADER_SIZE_V0 + CALC_CAPP_ICON_PALETTE_BYTES_V0 ||
        read_u32(section, 20) != CALC_CAPP_ICON_BYTES_V0) {
        return false;
    }
    summary.transparent_index_zero = (flags & 1U) != 0U;
    for (std::size_t index = 0; index < summary.palette.size(); ++index) {
        summary.palette[index] = read_u16(section, CALC_CAPP_ICON_HEADER_SIZE_V0 + index * 2U);
    }
    std::copy_n(section.begin() + CALC_CAPP_ICON_HEADER_SIZE_V0 +
                    CALC_CAPP_ICON_PALETTE_BYTES_V0,
                summary.pixels.size(), summary.pixels.begin());
    return true;
}

// Old SD cards can retain the former update app at any user-selected path.
// The installed system replaces it by identity without touching user files.
constexpr identity::ApplicationId retired_updater{0xf3,0x41,0xa4,0x51,0x8f,0xc8,0x41,0x76,
                                                 0xae,0x0a,0xf8,0x83,0xf1,0x70,0xcc,0x1a};
bool discover_package(const char* path, AppSummary& summary) {
    FIL file{};
    if (f_open(&file, path, FA_READ) != FR_OK) {
        return false;
    }
    const FSIZE_t physical_size = f_size(&file);
    if (physical_size < CALC_CAPP_HEADER_SIZE_V0 ||
        physical_size > CALC_CAPP_MAX_FILE_SIZE_V0 || physical_size > UINT32_MAX) {
        static_cast<void>(f_close(&file));
        return false;
    }

    std::array<std::uint8_t, CALC_CAPP_HEADER_SIZE_V0> header_bytes{};
    capp::DiscoveryHeader header{};
    bool valid = read_exact(file, 0, header_bytes) &&
                 capp::decode_discovery_header(
                     header_bytes, static_cast<std::uint32_t>(physical_size),
                     CALC_ABI_VERSION, header);
    if (valid) {
        summary.application_id = header.application_id;
        summary.startup_flags = static_cast<std::uint8_t>(header.startup_flags);
    }
    if (valid) {
        valid = read_exact(file, header.metadata_offset,
                           std::span<std::uint8_t>(metadata_buffer).first(header.metadata_size)) &&
                decode_metadata(std::span<const std::uint8_t>(metadata_buffer).first(header.metadata_size),
                                summary);
    }
    if (valid) {
        valid = read_exact(file, header.icon_offset, icon_buffer) && decode_icon(icon_buffer, summary);
    }
    static_cast<void>(f_close(&file));
    if (!valid) {
        return false;
    }

    const int path_length = std::snprintf(summary.path.data(), summary.path.size(), "%s", path);
    if (path_length < 0 || static_cast<std::size_t>(path_length) >= summary.path.size()) {
        return false;
    }
    summary.status = PackageSummaryStatus::launchable;
    return true;
}

AppSummary invalid_summary(const char* path, const char* filename) {
    AppSummary summary{};
    static_cast<void>(std::snprintf(summary.path.data(), summary.path.size(), "%s", path));
    std::size_t name_length = std::strlen(filename);
    if (name_length >= 5U) name_length -= 5U;
    name_length = std::min(name_length, summary.display_name.size() - 1U);
    std::copy_n(filename, name_length, summary.display_name.begin());
    summary.display_name[name_length] = '\0';
    static_cast<void>(std::snprintf(summary.version.data(), summary.version.size(), "INVALID"));
    static_cast<void>(std::snprintf(summary.description.data(), summary.description.size(),
                                    "Package metadata, compatibility, or icon validation failed."));
    summary.status = PackageSummaryStatus::invalid;
    return summary;
}

constexpr std::size_t maximum_audit_entries = 512U;
constexpr std::size_t maximum_audit_depth = 8U;

struct SavedScan {
    std::span<const identity::ApplicationId> ids;
    std::span<AppSummary> apps;
    std::size_t count{};
    std::span<SavedAppName> names{};
    std::span<CalcStoreItem> store{};
};

// Package metadata is needed only at a leaf, not in every recursive directory
// frame. Do not inline this back into audit_directory's bounded recursion.
#if defined(_MSC_VER)
__declspec(noinline)
#else
[[gnu::noinline]]
#endif
void audit_package(const char* path, identity::Audit& audit,
                                     SavedScan* saved) {
    AppSummary summary{};
    if (!discover_package(path, summary) || summary.application_id == retired_updater) return;
    static_cast<void>(audit.observe(summary.application_id));
    if (saved != nullptr) {
        for(auto& item:saved->store){
            if(std::equal(summary.application_id.begin(),summary.application_id.end(),item.id))
                std::copy(summary.version.begin(),summary.version.end(),item.installed);
        }
        for (auto& name : saved->names) {
            if (name.application_id == summary.application_id) {
                name.display_name = summary.display_name;
                name.status = PackageSummaryStatus::launchable;
            }
        }
    }
    if (saved == nullptr || std::find(saved->ids.begin(), saved->ids.end(),
                                     summary.application_id) == saved->ids.end()) return;
    if (saved->count >= saved->apps.size()) {
        audit.mark_incomplete();
        return;
    }
    saved->apps[saved->count++] = summary;
}

void audit_directory(const char* directory_path, identity::Audit& audit,
                     std::size_t& entry_count, const std::size_t depth,
                     SavedScan* saved, void (*progress)()) {
    DIR directory{};
    if (directory_path == nullptr || f_opendir(&directory, directory_path) != FR_OK) {
        audit.mark_incomplete();
        return;
    }
    FILINFO entry{};
    while (true) {
        if (progress != nullptr) progress();
        const FRESULT read_result = f_readdir(&directory, &entry);
        if (read_result != FR_OK) {
            audit.mark_incomplete();
            break;
        }
        if (entry.fname[0] == '\0') break;
        if (std::strcmp(entry.fname, ".") == 0 || std::strcmp(entry.fname, "..") == 0)
            continue;
        if (++entry_count > maximum_audit_entries) {
            audit.mark_incomplete();
            break;
        }
        std::array<char, 273> path{};
        const int path_length = std::snprintf(path.data(), path.size(), "%s/%s",
                                              directory_path, entry.fname);
        if (path_length < 0 || static_cast<std::size_t>(path_length) >= path.size()) {
            audit.mark_incomplete();
            continue;
        }
        if ((entry.fattrib & AM_DIR) != 0U) {
            if (depth >= maximum_audit_depth) audit.mark_incomplete();
            else audit_directory(path.data(), audit, entry_count, depth + 1U, saved, progress);
            continue;
        }
        if (!has_capp_extension(entry.fname)) continue;
        audit_package(path.data(), audit, saved);
    }
    static_cast<void>(f_closedir(&directory));
}

}  // namespace

namespace {
unsigned char folded(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a'-'A') : c; }
bool name_matches(const char* name, const char* query) {
    if (query == nullptr || *query == '\0') return true;
    for (const char* start = name; *start != '\0'; ++start) {
        std::size_t i{};
        while (query[i] != '\0' && start[i] != '\0' &&
               folded(static_cast<unsigned char>(query[i])) == folded(static_cast<unsigned char>(start[i]))) ++i;
        if (query[i] == '\0') return true;
    }
    return false;
}
int compare_key(const CatalogKey& a, const CatalogKey& b) {
    if (a.kind != b.kind) return a.kind < b.kind ? -1 : 1;
    for (std::size_t i{}; ; ++i) {
        const auto left = folded(static_cast<unsigned char>(a.name[i]));
        const auto right = folded(static_cast<unsigned char>(b.name[i]));
        if (left != right) return left < right ? -1 : 1;
        if (left == 0U) break;
    }
    return std::strcmp(a.path.data(), b.path.data());
}
}

bool Catalog::inspect(const char* path, AppSummary& app) const {
    app = {};
    return available_ && path != nullptr && discover_package(path, app) && app.application_id != retired_updater;
}

CatalogPage Catalog::scan_page(const char* directory_path, const char* search,
        const CatalogKey* anchor, const bool reverse, std::span<CatalogKey> keys,
        const std::span<AppSummary> apps, const std::span<FolderSummary> folders,
        const std::span<launcher::Selection> entries) const {
    CatalogPage result{};
    const CatalogKey stable_anchor=anchor==nullptr ? CatalogKey{} : *anchor;
    if (anchor!=nullptr) anchor=&stable_anchor;
    const auto limit = std::min({keys.size(), apps.size(), folders.size(), entries.size()});
    if (directory_path == nullptr || limit == 0U) { result.complete = false; return result; }
    keys = keys.first(limit);
    std::size_t eligible{};
    const auto consider = [&](const CatalogKey& key) {
        if (!name_matches(key.name.data(), search)) return;
        ++result.total;
        if (anchor != nullptr) {
            const auto order = compare_key(key, *anchor);
            if (reverse ? order >= 0 : order <= 0) return;
        }
        ++eligible;
        if (result.count == limit) {
            if (reverse) {
                if (compare_key(key, keys[0]) <= 0) return;
                for (std::size_t i=1; i<result.count; ++i) keys[i-1U]=keys[i];
            } else if (compare_key(key, keys[result.count-1U]) >= 0) return;
            --result.count;
        }
        auto at=result.count;
        while (at>0U && compare_key(key,keys[at-1U])<0) { keys[at]=keys[at-1U]; --at; }
        keys[at]=key;
        ++result.count;
    };
    DIR directory{};
    const bool directory_open=available_ && f_opendir(&directory, directory_path)==FR_OK;
    if (!directory_open) result.complete=false;
    if (std::strcmp(directory_path,"0:/apps")==0) {
        CatalogKey settings{}; settings.kind=launcher::EntryKind::settings;
        std::snprintf(settings.name.data(),settings.name.size(),"Settings");
        consider(settings);
    }
    FILINFO entry{};
    std::size_t scanned{};
    while (directory_open) {
        if (progress_ != nullptr) progress_();
        const auto read=f_readdir(&directory,&entry);
        if (read!=FR_OK) { result.complete=false; break; }
        if (entry.fname[0]=='\0') break;
        if (std::strcmp(entry.fname,".")==0 || std::strcmp(entry.fname,"..")==0) continue;
        if (++scanned>maximum_audit_entries) { result.complete=false; break; }
        const bool folder=(entry.fattrib&AM_DIR)!=0U;
        if (!folder && !has_capp_extension(entry.fname)) continue;
        CatalogKey key{};
        key.kind=folder ? launcher::EntryKind::folder : launcher::EntryKind::application;
        const auto length=std::snprintf(key.path.data(),key.path.size(),"%s/%s",directory_path,entry.fname);
        if (length<0 || static_cast<std::size_t>(length)>=key.path.size()) { result.complete=false; continue; }
        if (folder) {
            const auto name_size = std::strlen(entry.fname);
            if (name_size>=key.name.size()) { result.complete=false; continue; }
            std::copy_n(entry.fname, name_size + 1U, key.name.begin());
        } else {
            AppSummary app{};
            if (!discover_package(key.path.data(),app)) app=invalid_summary(key.path.data(),entry.fname);
            if (app.application_id == retired_updater) continue;
            std::copy(app.display_name.begin(),app.display_name.end(),key.name.begin());
        }
        consider(key);
    }
    if (directory_open && f_closedir(&directory)!=FR_OK) result.complete=false;
    result.first=reverse ? eligible-result.count : result.total-eligible;
    for (std::size_t i=0; i<result.count; ++i) {
        const auto& key=keys[i];
        if (key.kind==launcher::EntryKind::application) {
            auto& app=apps[result.listing.app_count];
            if (!discover_package(key.path.data(),app)) {
                const char* name=std::strrchr(key.path.data(),'/');
                app=invalid_summary(key.path.data(),name==nullptr ? key.path.data() : name+1);
            }
            if (std::strcmp(app.display_name.data(),key.name.data())!=0) result.complete=false;
            entries[i]={key.kind,result.listing.app_count++};
        } else if (key.kind==launcher::EntryKind::folder) {
            auto& folder=folders[result.listing.folder_count];
            folder.display_name=key.name; folder.path=key.path;
            entries[i]={key.kind,result.listing.folder_count++};
        } else entries[i]={key.kind,0U};
    }
    return result;
}

DirectorySummary Catalog::scan_directory(const char* directory_path,
                                         const std::span<AppSummary> apps,
                                         const std::span<FolderSummary> folders) const {
    DIR directory{};
    if (!available_ || directory_path == nullptr || f_opendir(&directory, directory_path) != FR_OK) {
        return {};
    }

    DirectorySummary result{};
    FILINFO entry{};
    while (f_readdir(&directory, &entry) == FR_OK && entry.fname[0] != '\0') {
        if (std::strcmp(entry.fname, ".") == 0 || std::strcmp(entry.fname, "..") == 0) {
            continue;
        }

        std::array<char, 273> path{};
        const int path_length = std::snprintf(path.data(), path.size(), "%s/%s",
                                              directory_path, entry.fname);
        if (path_length < 0 || static_cast<std::size_t>(path_length) >= path.size()) {
            continue;
        }

        if ((entry.fattrib & AM_DIR) != 0U) {
            if (result.folder_count >= folders.size()) {
                continue;
            }
            FolderSummary folder{};
            const int name_length = std::snprintf(folder.display_name.data(),
                                                  folder.display_name.size(), "%s", entry.fname);
            const int folder_path_length = std::snprintf(folder.path.data(), folder.path.size(),
                                                         "%s", path.data());
            if (name_length < 0 || folder_path_length < 0 ||
                static_cast<std::size_t>(name_length) >= folder.display_name.size() ||
                static_cast<std::size_t>(folder_path_length) >= folder.path.size()) {
                continue;
            }
            folders[result.folder_count] = folder;
            ++result.folder_count;
            continue;
        }
        if (!has_capp_extension(entry.fname) || result.app_count >= apps.size()) {
            continue;
        }

        AppSummary summary{};
        if (discover_package(path.data(), summary)) {
            if (summary.application_id == retired_updater) continue;
            apps[result.app_count] = summary;
        } else {
            std::printf("Skipping invalid package metadata: %s\n", path.data());
            apps[result.app_count] = invalid_summary(path.data(), entry.fname);
        }
        ++result.app_count;
    }
    static_cast<void>(f_closedir(&directory));
    return result;
}

void Catalog::audit_identities(const char* root, identity::Audit& audit) const {
    audit.reset();
    if (!available_) return;
    std::size_t entry_count{};
    audit_directory(root, audit, entry_count, 0U, nullptr, progress_);
}

DirectorySummary Catalog::scan_saved(const char* root,
                                     const std::span<const identity::ApplicationId> ids,
                                     const std::span<AppSummary> apps,
                                     identity::Audit& audit) const {
    audit.reset();
    SavedScan saved{ids, apps};
    if (!available_) return {};
    std::size_t entry_count{};
    audit_directory(root, audit, entry_count, 0U, &saved, progress_);
    return {saved.count, 0U};
}

bool Catalog::store_inventory(std::span<CalcStoreItem> items) const {
    if(!available_ || items.size()>identity::maximum_packages)return false;
    for(auto& item:items)item.installed[0]=0;
    identity::Audit audit{};
    SavedScan saved{{},{},0,{},items};
    std::size_t entries{};
    audit_directory("0:/apps",audit,entries,0,&saved,progress_);
    return audit.complete() && audit.duplicate_count()==0;
}

void Catalog::resolve_names(const char* root, const std::span<SavedAppName> names,
                            identity::Audit& audit) const {
    audit.reset();
    for (auto& name : names) {
        name.display_name = {};
        name.status = PackageSummaryStatus::invalid;
    }
    if (!available_) return;
    SavedScan saved{{}, {}, 0U, names};
    std::size_t entry_count{};
    audit_directory(root, audit, entry_count, 0U, &saved, progress_);
    for (auto& name : names) {
        if (!audit.complete()) name.status = PackageSummaryStatus::identity_audit_incomplete;
        else if (audit.duplicate(name.application_id)) name.status = PackageSummaryStatus::identity_conflict;
        if (name.status != PackageSummaryStatus::launchable) name.display_name = {};
    }
}

}  // namespace calc::app
