#include "app/update_status.hpp"

#include <calc/api.h>
#include <calc/capp_format.h>

#include <array>
#include <cstddef>

#include <ff.h>

namespace calc::app::update {

Report load(const bool storage_ready) {
    Report report{};
    if (!release::parse_version(PICOOS_VERSION, report.installed)) {
        report.source = SourceState::invalid;
        return report;
    }
    if (!storage_ready) {
        report.source = SourceState::no_storage;
        return report;
    }
    FIL file{};
    const FRESULT open = f_open(&file, "0:/picoos/release.info", FA_READ);
    if (open == FR_NO_FILE || open == FR_NO_PATH) {
        report.source = SourceState::missing;
        return report;
    }
    if (open != FR_OK) {
        report.source = SourceState::io_error;
        return report;
    }
    std::array<char, 256> bytes{};
    const FSIZE_t size = f_size(&file);
    if (size == 0U || size > bytes.size()) {
        static_cast<void>(f_close(&file));
        report.source = SourceState::invalid;
        return report;
    }
    UINT read{};
    const FRESULT read_result = f_read(&file, bytes.data(), static_cast<UINT>(size), &read);
    const FRESULT close_result = f_close(&file);
    if (read_result != FR_OK || close_result != FR_OK || read != size) {
        report.source = SourceState::io_error;
        return report;
    }
    if (release::parse_info(std::span<const char>(bytes.data(), read), report.bundle) !=
        release::ParseError::none) {
        report.source = SourceState::invalid;
        return report;
    }
    constexpr release::Version supported_abi{CALC_ABI_VERSION_MAJOR,
                                              CALC_ABI_VERSION_MINOR, 0U};
    constexpr release::Version supported_package{0U, CALC_CAPP_RESOURCE_FORMAT, 0U};
    report.compatibility = release::evaluate(report.installed, supported_abi,
                                             supported_package, report.bundle);
    report.source = SourceState::ready;
    return report;
}

const char* short_text(const Report& report) {
    if (report.source == SourceState::no_storage) return "NO SD";
    if (report.source == SourceState::missing) return "NO INFO";
    if (report.source == SourceState::invalid) return "INVALID";
    if (report.source == SourceState::io_error) return "IO ERROR";
    if (report.compatibility == release::Compatibility::current) return "CURRENT";
    if (report.compatibility == release::Compatibility::update_available) return "AVAILABLE";
    if (report.compatibility == release::Compatibility::bundle_older) return "OLDER";
    return "INCOMPAT";
}

}  // namespace calc::app::update
