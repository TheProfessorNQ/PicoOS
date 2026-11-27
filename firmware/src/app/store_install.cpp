#include "app/store_install.hpp"
#include "app/catalog.hpp"
#include <calc/store_filename.hpp>
#include <calc/store_version.hpp>
#include <hardware/watchdog.h>
#include <algorithm>
#include <cstdio>
#include <string_view>
namespace calc::app {
CalcResult app_store::inventory(CalcStoreItem *items, std::size_t count) {
    if (!items || !count || count > identity::maximum_packages)
        return CALC_ERROR_INVALID_ARGUMENT;
    Catalog catalog([] { watchdog_update(); });
    catalog.set_available(true);
    return catalog.store_inventory({items, count}) ? CALC_OK : CALC_ERROR_IO;
}
CalcResult app_store::install(UsbFileStore &backend, const uint8_t *id, const char *version,
                              uint32_t size, const uint8_t *sha, uint32_t diagnostic) {
    if (!id || !sha || !version || diagnostic > 1 || !size || size > usb_transfer::maximum_file_size)
        return CALC_ERROR_INVALID_ARGUMENT;
    store::Version next{}, current{};
    if (!store::parse_version(version, next))
        return CALC_ERROR_INVALID_ARGUMENT;
    identity::ApplicationId wanted{};
    std::copy_n(id, wanted.size(), wanted.begin());
    constexpr char downloaded[] = "0:/data/04723d1537514875a1a23a360641b425/store.tmp";
    Catalog catalog([] { watchdog_update(); });
    catalog.set_available(true);
    AppSummary summary{};
    if (!catalog.inspect(downloaded, summary) || summary.application_id != wanted ||
        std::string_view(summary.version.data()) != version)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    const auto title = summary.display_name;
    identity::Audit audit{};
    const auto found =
        catalog.scan_saved("0:/apps", std::span(&wanted, 1), std::span(&summary, 1), audit);
    if (!audit.complete() || audit.duplicate(wanted))
        return CALC_ERROR_INVALID_STATE;
    std::array<char, usb_transfer::path_capacity> target{};
    if (found.app_count) {
        if (!store::parse_version(summary.version.data(), current) || current >= next)
            return CALC_ERROR_ALREADY_EXISTS;
        const auto path = std::string_view(summary.path.data()).substr(2);
        if (path.size() >= target.size())
            return CALC_ERROR_INVALID_ARGUMENT;
        std::copy(path.begin(), path.end(), target.begin());
    } else {
        if (diagnostic && !backend.mkdir("/apps/Diagnostics"))
            return CALC_ERROR_IO;
        FILINFO entry{};
        for (const unsigned suffix : {0U, 4U, 16U}) {
            const auto filename = store::package_filename(title.data(), wanted, suffix);
            std::snprintf(target.data(), target.size(), "/apps/%s%s", diagnostic ? "Diagnostics/" : "",
                          filename.data());
            std::array<char, 200> full{};
            std::snprintf(full.data(), full.size(), "0:%s", target.data());
            const auto status = f_stat(full.data(), &entry);
            if (status == FR_NO_FILE) break;
            if (status != FR_OK) return CALC_ERROR_IO;
            if (suffix == wanted.size()) return CALC_ERROR_ALREADY_EXISTS;
        }
    }
    capp::Sha256Digest digest{};
    std::copy_n(sha, digest.size(), digest.begin());
    return backend.install_download(downloaded, target.data(), size, digest) ? CALC_OK : CALC_ERROR_IO;
}
} // namespace calc::app
