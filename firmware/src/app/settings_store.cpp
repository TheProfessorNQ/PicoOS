#include "app/settings_store.hpp"

#include <calc/atomic_file.hpp>

#include <array>
#include <climits>
#include <cstring>
#include <string_view>

#include <ff.h>

namespace calc::app {
namespace {

constexpr std::string_view settings_path = "0:/picoos/settings.bin";

bool copy_path(std::string_view path, std::array<char, 64>& output) {
    if (path.size() >= output.size()) return false;
    std::memcpy(output.data(), path.data(), path.size());
    output[path.size()] = '\0';
    return true;
}

bool exists(void*, std::string_view path, bool& found) {
    std::array<char, 64> buffer{};
    if (!copy_path(path, buffer)) return false;
    FILINFO info{};
    const FRESULT result = f_stat(buffer.data(), &info);
    found = result == FR_OK;
    return result == FR_OK || result == FR_NO_FILE || result == FR_NO_PATH;
}

bool remove(void*, std::string_view path) {
    std::array<char, 64> buffer{};
    return copy_path(path, buffer) && f_unlink(buffer.data()) == FR_OK;
}

bool rename(void*, std::string_view old_path, std::string_view new_path) {
    std::array<char, 64> old_buffer{};
    std::array<char, 64> new_buffer{};
    return copy_path(old_path, old_buffer) && copy_path(new_path, new_buffer) &&
           f_rename(old_buffer.data(), new_buffer.data()) == FR_OK;
}

bool write_synced(void*, std::string_view path, const void* data, std::size_t length) {
    std::array<char, 64> buffer{};
    if (!copy_path(path, buffer) || length > UINT_MAX) return false;
    FIL file{};
    if (f_open(&file, buffer.data(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    UINT written{};
    const FRESULT write_result = f_write(&file, data, static_cast<UINT>(length), &written);
    const FRESULT sync_result = write_result == FR_OK && written == length
                                    ? f_sync(&file) : FR_DISK_ERR;
    const FRESULT close_result = f_close(&file);
    return sync_result == FR_OK && close_result == FR_OK;
}

files::AtomicFileBackend backend() {
    return {nullptr, exists, remove, rename, write_synced};
}

}  // namespace

SettingsLoadStatus SettingsStore::load(settings::Values& values) {
    values = {};
    static_cast<void>(f_mkdir("0:/picoos"));
    if (files::recover_atomic_replace(backend(), settings_path) != files::AtomicFileError::none)
        return SettingsLoadStatus::io_error;
    FIL file{};
    const FRESULT open_result = f_open(&file, settings_path.data(), FA_READ);
    if (open_result == FR_NO_FILE || open_result == FR_NO_PATH) return SettingsLoadStatus::defaulted;
    if (open_result != FR_OK) return SettingsLoadStatus::io_error;
    std::array<std::uint8_t, settings::encoded_size> bytes{};
    UINT read{};
    const FRESULT read_result = f_read(&file, bytes.data(), bytes.size(), &read);
    const FRESULT close_result = f_close(&file);
    if (read_result != FR_OK || close_result != FR_OK || read != bytes.size())
        return SettingsLoadStatus::io_error;
    return settings::decode(bytes, values) == settings::DecodeError::none
               ? SettingsLoadStatus::loaded : SettingsLoadStatus::invalid;
}

bool SettingsStore::save(settings::Values& values) {
    static_cast<void>(f_mkdir("0:/picoos"));
    ++values.sequence;
    const auto bytes = settings::encode(values);
    if (files::atomic_replace(backend(), settings_path, bytes.data(), bytes.size()) ==
        files::AtomicFileError::none) return true;
    --values.sequence;
    return false;
}

}  // namespace calc::app
