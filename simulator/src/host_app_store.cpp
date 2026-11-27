#include "host_files.hpp"
#include "capp_reader.hpp"
#include <calc/capp_discovery.hpp>
#include <calc/sha256.hpp>
#include <calc/store_filename.hpp>
#include <calc/store_version.hpp>
#include <windows.h>
#include <algorithm>
#include <fstream>
#include <cstring>
#include <map>

namespace picoos::sim {
namespace {
namespace fs = std::filesystem;
using Id = std::array<uint8_t, 16>;
struct Installed {
    fs::path path;
    std::string version;
};
bool plain(const fs::path &p) {
    const DWORD flags = GetFileAttributesW(p.c_str());
    return flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_REPARSE_POINT);
}
bool inventory(const fs::path &root, std::map<Id, Installed> &entries) {
    if (!plain(root))
        return false;
    for (const auto &entry : fs::recursive_directory_iterator(root)) {
        if (!plain(entry.path()))
            return false;
        if (!entry.is_regular_file() || _wcsicmp(entry.path().extension().c_str(), L".capp"))
            continue;
        auto size = entry.file_size();
        if (size < CALC_CAPP_HEADER_SIZE_V0 || size > CALC_CAPP_MAX_FILE_SIZE_V0)
            continue;
        std::ifstream in(entry.path(), std::ios::binary);
        if (!in)
            return false;
        std::array<uint8_t, CALC_CAPP_HEADER_SIZE_V0> bytes{};
        in.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
        calc::capp::DiscoveryHeader header{};
        if (!in || !calc::capp::decode_discovery_header(bytes, static_cast<uint32_t>(size),
                                                        CALC_ABI_VERSION, header))
            continue;
        std::vector<uint8_t> metadata(header.metadata_size), icon(header.icon_size);
        in.seekg(header.metadata_offset);
        in.read(reinterpret_cast<char *>(metadata.data()), metadata.size());
        in.seekg(header.icon_offset);
        in.read(reinterpret_cast<char *>(icon.data()), icon.size());
        calc::capp::MetadataV0 info;
        calc::capp::IconV0 image{};
        if (!in)
            return false;
        if (!calc::capp::parse_launcher_sections(metadata, icon, info, image))
            continue;
        if (!entries.emplace(header.application_id, Installed{entry.path(), info.version}).second)
            return false;
    }
    return true;
}
Id id_of(const uint8_t *bytes) {
    Id id{};
    std::copy_n(bytes, id.size(), id.begin());
    return id;
}
} // namespace
const CalcFilesApi *HostFiles::store_api(const fs::path &packages) {
    package_root_ = packages;
    store_ = {api_, store_inventory, store_install};
    store_.files.struct_size = sizeof(store_);
    return &store_.files;
}
CalcResult HostFiles::store_inventory(void *ctx, CalcStoreItem *items, size_t count) try {
    auto &self = *static_cast<HostFiles *>(ctx);
    if (!self.active_ || !items || count > 128)
        return CALC_ERROR_INVALID_ARGUMENT;
    std::map<Id, Installed> installed;
    if (!inventory(self.package_root_, installed))
        return CALC_ERROR_IO;
    for (size_t i = 0; i < count; ++i) {
        items[i].installed[0] = 0;
        auto found = installed.find(id_of(items[i].id));
        if (found != installed.end())
            strcpy_s(items[i].installed, found->second.version.c_str());
    }
    return CALC_OK;
} catch (const fs::filesystem_error &) {
    return CALC_ERROR_IO;
}
CalcResult HostFiles::store_install(void *ctx, const uint8_t *id, const char *version, uint32_t size,
                                    const uint8_t *hash, uint32_t diagnostic) try {
    auto &self = *static_cast<HostFiles *>(ctx);
    if (!self.active_ || !id || !version || !hash || !size || size > 4194304 || diagnostic > 1)
        return CALC_ERROR_INVALID_ARGUMENT;
    fs::path stage;
    if (self.scoped("store.tmp", 9, stage) != CALC_OK || !plain(stage) || fs::file_size(stage) != size)
        return CALC_ERROR_IO;
    std::string error;
    auto bytes = calc::capp::read_file(stage.string(), error);
    if (!error.empty() || memcmp(calc::capp::sha256(bytes).data(), hash, 32))
        return CALC_ERROR_IO;
    auto app = calc::capp::parse_package(bytes);
    calc::store::Version next{}, current{};
    if (!app.valid || memcmp(id, app.header.application_id, 16) || version != app.metadata.version ||
        app.header.abi_minimum > CALC_ABI_VERSION || app.header.abi_maximum < CALC_ABI_VERSION ||
        !calc::store::parse_version(version, next))
        return CALC_ERROR_INCOMPATIBLE_ABI;
    std::map<Id, Installed> installed;
    if (!inventory(self.package_root_, installed))
        return CALC_ERROR_IO;
    auto found = installed.find(id_of(id));
    fs::path dest;
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (found != installed.end()) {
        if (!calc::store::parse_version(found->second.version, current) || current >= next)
            return CALC_ERROR_ALREADY_EXISTS;
        dest = found->second.path;
        flags |= MOVEFILE_REPLACE_EXISTING;
    } else {
        auto folder = self.package_root_;
        if (diagnostic) {
            folder /= "Diagnostics";
            fs::create_directory(folder);
            if (!plain(folder))
                return CALC_ERROR_IO;
        }
        const auto identity = id_of(id);
        for (const unsigned suffix : {0U, 4U, 16U}) {
            const auto name = calc::store::package_filename(app.metadata.display_name, identity, suffix);
            dest = folder / name.data();
            if (GetFileAttributesW(dest.c_str()) == INVALID_FILE_ATTRIBUTES) {
                if (GetLastError() == ERROR_FILE_NOT_FOUND) break;
                return CALC_ERROR_IO;
            }
            if (suffix == identity.size()) return CALC_ERROR_ALREADY_EXISTS;
        }
    }
    return MoveFileExW(stage.c_str(), dest.c_str(), flags) ? CALC_OK : CALC_ERROR_IO;
} catch (const fs::filesystem_error &) {
    return CALC_ERROR_IO;
}
} // namespace picoos::sim
