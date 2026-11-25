#include "app/wifi_store.hpp"

#include <calc/atomic_file.hpp>

#include <array>
#include <climits>
#include <cstring>
#include <string_view>

#include <ff.h>

namespace calc::app {
namespace {

constexpr std::string_view catalog_path = "0:/picoos/wifi.pwif";

bool copy_path(const std::string_view path, std::array<char, 64U>& output) {
    if (path.size() >= output.size()) return false;
    std::memcpy(output.data(), path.data(), path.size());
    output[path.size()] = '\0';
    return true;
}

bool exists(void*, const std::string_view path, bool& found) {
    std::array<char, 64U> buffer{};
    if (!copy_path(path, buffer)) return false;
    FILINFO info{};
    const FRESULT result = f_stat(buffer.data(), &info);
    found = result == FR_OK;
    return result == FR_OK || result == FR_NO_FILE || result == FR_NO_PATH;
}

bool remove(void*, const std::string_view path) {
    std::array<char, 64U> buffer{};
    return copy_path(path, buffer) && f_unlink(buffer.data()) == FR_OK;
}

bool rename(void*, const std::string_view old_path, const std::string_view new_path) {
    std::array<char, 64U> old_buffer{};
    std::array<char, 64U> new_buffer{};
    return copy_path(old_path, old_buffer) && copy_path(new_path, new_buffer) &&
           f_rename(old_buffer.data(), new_buffer.data()) == FR_OK;
}

bool write_synced(void*, const std::string_view path, const void* data,
                  const std::size_t length) {
    std::array<char, 64U> buffer{};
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

files::AtomicFileBackend atomic_backend() {
    return {nullptr, exists, remove, rename, write_synced};
}

}  // namespace

CalcResult WifiStore::load(void*, void* destination, const std::size_t capacity,
                              std::size_t& bytes_read) {
    bytes_read = 0U;
    if (destination == nullptr || capacity == 0U || capacity > UINT_MAX)
        return CALC_ERROR_INVALID_ARGUMENT;
    static_cast<void>(f_mkdir("0:/picoos"));
    if (files::recover_atomic_replace(atomic_backend(), catalog_path) !=
        files::AtomicFileError::none)
        return CALC_ERROR_IO;

    FIL file{};
    const FRESULT open_result = f_open(&file, catalog_path.data(), FA_READ);
    if (open_result == FR_NO_FILE || open_result == FR_NO_PATH)
        return CALC_ERROR_NOT_FOUND;
    if (open_result != FR_OK) return CALC_ERROR_IO;
    const auto length=f_size(&file);
    if (length > capacity || (length != wifi::encoded_size && length != wifi::legacy_encoded_size)) {
        static_cast<void>(f_close(&file));
        return CALC_ERROR_IO;
    }
    UINT read{};
    const FRESULT read_result = f_read(&file, destination, static_cast<UINT>(length), &read);
    const FRESULT close_result = f_close(&file);
    if (read_result != FR_OK || close_result != FR_OK || read != length)
        return CALC_ERROR_IO;
    bytes_read = read;
    return CALC_OK;
}

CalcResult WifiStore::replace(void*, const void* data, const std::size_t size) {
    if (data == nullptr || size != wifi::encoded_size)
        return CALC_ERROR_INVALID_ARGUMENT;
    return replace_named(catalog_path.data(),data,size);
}
CalcResult WifiStore::replace_named(const char* path,const void* data,std::size_t size){
    if(path==nullptr || data==nullptr || size==0 || size>4096)return CALC_ERROR_INVALID_ARGUMENT;
    static_cast<void>(f_mkdir("0:/picoos"));
    static_cast<void>(f_mkdir("0:/shared"));
    return files::atomic_replace(atomic_backend(), path, data, size) ==
                   files::AtomicFileError::none
               ? CALC_OK : CALC_ERROR_IO;
}

CalcResult WifiStore::recover_named(const char* path){
    return files::recover_atomic_replace(atomic_backend(),path)==files::AtomicFileError::none?CALC_OK:CALC_ERROR_IO;
}

}  // namespace calc::app

