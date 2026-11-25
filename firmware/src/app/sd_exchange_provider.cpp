#include "app/sd_exchange_provider.hpp"

#include <calc/scoped_path.hpp>
#include <calc/directory_page.hpp>

#include <algorithm>
#include <climits>
#include <cstring>

namespace calc::app {
namespace {

CalcResult fatfs_result(const FRESULT value) {
    switch (value) {
        case FR_OK: return CALC_OK;
        case FR_NO_FILE:
        case FR_NO_PATH: return CALC_ERROR_NOT_FOUND;
        case FR_EXIST: return CALC_ERROR_ALREADY_EXISTS;
        case FR_LOCKED: return CALC_ERROR_RESOURCE_BUSY;
        case FR_TOO_MANY_OPEN_FILES: return CALC_ERROR_NO_SPACE;
        case FR_TIMEOUT: return CALC_ERROR_TIMEOUT;
        case FR_DENIED:
        case FR_WRITE_PROTECTED: return CALC_ERROR_PERMISSION_DENIED;
        case FR_NOT_ENOUGH_CORE: return CALC_ERROR_OUT_OF_MEMORY;
        case FR_INVALID_OBJECT:
        case FR_INVALID_PARAMETER: return CALC_ERROR_INVALID_ARGUMENT;
        default: return CALC_ERROR_IO;
    }
}

}  // namespace

network_transfer::Endpoint SdExchangeProvider::endpoint() {
    return {this, stat_file, open_read, open_write_new, read, write, flush, close,
            rename, remove};
}

CalcResult SdExchangeProvider::scoped(const std::string_view relative,
                                      std::array<char, 337U>& path,
                                      const bool allow_root) const {
    // Picker roots are represented by an empty relative path. Only directory
    // enumeration and metadata may address the root itself; file mutations
    // still require a validated nonempty child path.
    if (relative.empty() && allow_root) {
        std::memcpy(path.data(), root.data(), root.size());
        path[root.size()] = '\0';
        return CALC_OK;
    }
    std::size_t length{};
    return files::make_scoped_path(root, relative, path.data(), path.size(), length) ==
                   files::ScopedPathError::none
        ? CALC_OK : CALC_ERROR_INVALID_ARGUMENT;
}

CalcResult SdExchangeProvider::list(const std::string_view relative,
                                    const std::size_t offset,
                                    const std::span<network_import::Entry> entries,
                                    std::size_t& count, bool& more,
                                    const bool directories_only) const {
    count = 0U;
    more = false;
    if (entries.empty()) return CALC_ERROR_INVALID_ARGUMENT;
    std::array<char, 337U> path{};
    CalcResult result = scoped(relative, path, true);
    if (result != CALC_OK) return result;
    DIR directory{};
    const FRESULT opened = f_opendir(&directory, path.data());
    if (opened != FR_OK) return fatfs_result(opened);
    result = directory_page::read(entries, offset, count, more, [&](auto visit) -> CalcResult {
        const auto rewound = f_readdir(&directory, nullptr);
        if (rewound != FR_OK) return fatfs_result(rewound);
        FILINFO details{};
        for (;;) {
            const FRESULT next = f_readdir(&directory, &details);
            if (next != FR_OK) {
                return fatfs_result(next);
            }
            if (details.fname[0] == '\0') break;
            if (std::strcmp(details.fname, ".") == 0 || std::strcmp(details.fname, "..") == 0)
                continue;
            const bool directory_entry = (details.fattrib & AM_DIR) != 0U;
            const std::size_t length = std::strlen(details.fname);
            if ((!directory_entry && directories_only) || length == 0U ||
                length > network_import::maximum_entry_name ||
                (!directory_entry && network_transfer::reserved_staging_name(details.fname)) ||
                std::strchr(details.fname, '/') != nullptr ||
                std::strchr(details.fname, '\\') != nullptr)
                continue;
            network_import::Entry entry{};
            std::memcpy(entry.name.data(), details.fname, length);
            entry.name[length] = '\0';
            entry.length = length;
            entry.size = details.fsize;
            entry.kind = directory_entry ? network_import::EntryKind::directory
                                         : network_import::EntryKind::file;
            visit(entry);
        }
        return CALC_OK;
    });
    const FRESULT closed = f_closedir(&directory);
    if (result == CALC_OK && closed != FR_OK) result = fatfs_result(closed);
    return result;
}

CalcResult SdExchangeProvider::reset() {
    CalcResult result = CALC_OK;
    for (auto& slot : slots_) {
        if (!slot.open) continue;
        const auto closed = fatfs_result(f_close(&slot.file));
        if (closed == CALC_OK) slot = {};
        else if (result == CALC_OK) result = closed;
    }
    return result;
}

SdExchangeProvider::Slot* SdExchangeProvider::allocate() {
    const auto available = std::find_if(slots_.begin(), slots_.end(),
                                        [](const Slot& slot) { return !slot.open; });
    return available == slots_.end() ? nullptr : &*available;
}

SdExchangeProvider& SdExchangeProvider::self(void* context) {
    return *static_cast<SdExchangeProvider*>(context);
}

CalcResult SdExchangeProvider::stat_file(void* context, const std::string_view relative,
                                         network_transfer::FileInfo& info) {
    auto& owner = self(context);
    std::array<char, 337U> path{};
    CalcResult result = owner.scoped(relative, path, true);
    info = {};
    if (result != CALC_OK) return result;
    FILINFO details{};
    const FRESULT status = f_stat(path.data(), &details);
    if (status == FR_NO_FILE || status == FR_NO_PATH) return CALC_OK;
    if (status != FR_OK) return fatfs_result(status);
    info.exists = true;
    info.directory = (details.fattrib & AM_DIR) != 0U;
    info.size = details.fsize;
    return CALC_OK;
}

CalcResult SdExchangeProvider::open_read(void* context, const std::string_view relative,
                                         network_transfer::FileHandle& file) {
    file = nullptr;
    auto& owner = self(context);
    std::array<char, 337U> path{};
    CalcResult result = owner.scoped(relative, path);
    if (result != CALC_OK) return result;
    Slot* slot = owner.allocate();
    if (slot == nullptr) return CALC_ERROR_RESOURCE_BUSY;
    const FRESULT opened = f_open(&slot->file, path.data(), FA_READ | FA_OPEN_EXISTING);
    if (opened != FR_OK) return fatfs_result(opened);
    slot->open = true;
    file = slot;
    return CALC_OK;
}

CalcResult SdExchangeProvider::open_write_new(void* context,
                                              const std::string_view relative,
                                              network_transfer::FileHandle& file) {
    file = nullptr;
    auto& owner = self(context);
    std::array<char, 337U> path{};
    CalcResult result = owner.scoped(relative, path);
    if (result != CALC_OK) return result;
    Slot* slot = owner.allocate();
    if (slot == nullptr) return CALC_ERROR_RESOURCE_BUSY;
    const FRESULT opened = f_open(&slot->file, path.data(), FA_WRITE | FA_CREATE_NEW);
    if (opened != FR_OK) return fatfs_result(opened);
    slot->open = true;
    file = slot;
    return CALC_OK;
}

CalcResult SdExchangeProvider::read(void*, const network_transfer::FileHandle file,
                                    const std::span<std::byte> destination,
                                    std::size_t& count) {
    count = 0U;
    if (file == nullptr || destination.size() > UINT_MAX)
        return CALC_ERROR_INVALID_ARGUMENT;
    auto& slot = *static_cast<Slot*>(file);
    if (!slot.open) return CALC_ERROR_INVALID_ARGUMENT;
    UINT transferred{};
    const FRESULT result = f_read(&slot.file, destination.data(),
                                  static_cast<UINT>(destination.size()), &transferred);
    count = transferred;
    return fatfs_result(result);
}

CalcResult SdExchangeProvider::write(void*, const network_transfer::FileHandle file,
                                     const std::span<const std::byte> source,
                                     std::size_t& count) {
    count = 0U;
    if (file == nullptr || source.size() > UINT_MAX) return CALC_ERROR_INVALID_ARGUMENT;
    auto& slot = *static_cast<Slot*>(file);
    if (!slot.open) return CALC_ERROR_INVALID_ARGUMENT;
    UINT transferred{};
    const FRESULT result = f_write(&slot.file, source.data(),
                                   static_cast<UINT>(source.size()), &transferred);
    count = transferred;
    if (result == FR_OK && transferred != source.size()) return CALC_ERROR_NO_SPACE;
    return fatfs_result(result);
}

CalcResult SdExchangeProvider::flush(void*, const network_transfer::FileHandle file) {
    if (file == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& slot = *static_cast<Slot*>(file);
    if (!slot.open) return CALC_ERROR_INVALID_ARGUMENT;
    return fatfs_result(f_sync(&slot.file));
}

CalcResult SdExchangeProvider::close(void*, network_transfer::FileHandle& file) {
    if (file == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& slot = *static_cast<Slot*>(file);
    if (!slot.open) return CALC_ERROR_INVALID_ARGUMENT;
    const FRESULT result = f_close(&slot.file);
    if (result == FR_OK) {
        slot = {};
        file = nullptr;
    }
    return fatfs_result(result);
}

CalcResult SdExchangeProvider::rename(void* context, const std::string_view old_relative,
                                      const std::string_view new_relative) {
    auto& owner = self(context);
    std::array<char, 337U> old_path{};
    std::array<char, 337U> new_path{};
    CalcResult result = owner.scoped(old_relative, old_path);
    if (result != CALC_OK) return result;
    result = owner.scoped(new_relative, new_path);
    if (result != CALC_OK) return result;
    return fatfs_result(f_rename(old_path.data(), new_path.data()));
}

CalcResult SdExchangeProvider::remove(void* context, const std::string_view relative) {
    auto& owner = self(context);
    std::array<char, 337U> path{};
    const CalcResult result = owner.scoped(relative, path);
    if (result != CALC_OK) return result;
    return fatfs_result(f_unlink(path.data()));
}

}  // namespace calc::app
