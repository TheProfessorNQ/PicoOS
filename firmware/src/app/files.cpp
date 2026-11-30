#include "app/files.hpp"

#include <calc/atomic_file.hpp>
#include <calc/scoped_path.hpp>

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <limits>
#include <string_view>

namespace calc::app {
namespace {

CalcResult result(const FRESULT value) {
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

bool copy_path(const std::string_view path, std::array<char, 337>& storage) {
    if (path.size() >= storage.size()) {
        return false;
    }
    std::memcpy(storage.data(), path.data(), path.size());
    storage[path.size()] = '\0';
    return true;
}

bool backend_exists(void*, const std::string_view path, bool& found) {
    std::array<char, 337> buffer{};
    if (!copy_path(path, buffer)) {
        return false;
    }
    FILINFO info{};
    const FRESULT status = f_stat(buffer.data(), &info);
    found = status == FR_OK;
    return status == FR_OK || status == FR_NO_FILE || status == FR_NO_PATH;
}

bool backend_remove(void*, const std::string_view path) {
    std::array<char, 337> buffer{};
    return copy_path(path, buffer) && f_unlink(buffer.data()) == FR_OK;
}

bool backend_rename(void*, const std::string_view old_path,
                    const std::string_view new_path) {
    std::array<char, 337> old_buffer{};
    std::array<char, 337> new_buffer{};
    return copy_path(old_path, old_buffer) && copy_path(new_path, new_buffer) &&
           f_rename(old_buffer.data(), new_buffer.data()) == FR_OK;
}

bool backend_write_synced(void*, const std::string_view path, const void* data,
                          const std::size_t length) {
    if (length > UINT_MAX) {
        return false;
    }
    std::array<char, 337> buffer{};
    if (!copy_path(path, buffer)) {
        return false;
    }
    FIL file{};
    if (f_open(&file, buffer.data(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        return false;
    }
    UINT written{};
    const FRESULT write_result =
        f_write(&file, data, static_cast<UINT>(length), &written);
    const FRESULT sync_result = write_result == FR_OK && written == length
                                    ? f_sync(&file)
                                    : FR_DISK_ERR;
    const FRESULT close_result = f_close(&file);
    return sync_result == FR_OK && close_result == FR_OK;
}

files::AtomicFileBackend atomic_backend() {
    return {nullptr, backend_exists, backend_remove, backend_rename, backend_write_synced};
}

}  // namespace

namespace {

class FileLock {
public:
    explicit FileLock(mutex_t& mutex) : mutex_(mutex) { mutex_enter_blocking(&mutex_); }
    ~FileLock() { mutex_exit(&mutex_); }
private:
    mutex_t& mutex_;
};

}  // namespace

Files::Files() {
    mutex_init(&mutex_);
    api_.files = {static_cast<std::uint32_t>(sizeof(CalcFilesApi)), this, open, close, read,
            write, seek, flush, stat, remove, rename, make_directory, replace};
    shared_api_ = {static_cast<std::uint32_t>(sizeof(CalcSharedFilesApi)), this,
                   shared_read, shared_replace};
}

network_transfer::Endpoint Files::exchange_endpoint() {
    return {this, exchange_stat, exchange_open_read, exchange_open_write_new,
            exchange_read, exchange_write, exchange_flush, exchange_close,
            exchange_rename, exchange_remove};
}

CalcResult Files::begin_system_update() {
    const auto closed = end();
    if (closed != CALC_OK) return closed;
    constexpr char path[] = "0:/picoos/updates";
    for (const char* directory : {"0:/picoos", path}) {
        const auto rc = f_mkdir(directory);
        if (rc != FR_OK && rc != FR_EXIST) return result(rc);
    }
    std::memcpy(root_.data(), path, sizeof(path));
    root_length_ = sizeof(path)-1;
    api_.files.struct_size = sizeof(CalcFilesApi);
    active_ = true;
    return CALC_OK;
}

CalcResult Files::begin(const std::uint8_t* application_id) {
    const auto closed = end();
    if (closed != CALC_OK) return closed;
    if (application_id == nullptr) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    constexpr char digits[] = "0123456789abcdef";
    constexpr std::string_view prefix = "0:/data/";
    std::memcpy(root_.data(), prefix.data(), prefix.size());
    for (std::size_t index = 0U; index < CALC_APPLICATION_ID_SIZE; ++index) {
        root_[prefix.size() + index * 2U] = digits[application_id[index] >> 4U];
        root_[prefix.size() + index * 2U + 1U] = digits[application_id[index] & 0x0fU];
    }
    root_length_ = prefix.size() + CALC_APPLICATION_ID_SIZE * 2U;
    root_[root_length_] = '\0';
    const FRESULT data_result = f_mkdir("0:/data");
    if (data_result != FR_OK && data_result != FR_EXIST) {
        return result(data_result);
    }
    const FRESULT root_result = f_mkdir(root_.data());
    if (root_result != FR_OK && root_result != FR_EXIST) {
        return result(root_result);
    }
    const FRESULT picoos_result = f_mkdir("0:/picoos");
    if (picoos_result != FR_OK && picoos_result != FR_EXIST) {
        return result(picoos_result);
    }
    const FRESULT records_result = f_mkdir("0:/picoos/records");
    if (records_result != FR_OK && records_result != FR_EXIST) {
        return result(records_result);
    }
    const FRESULT shared_result = f_mkdir("0:/shared");
    if (shared_result != FR_OK && shared_result != FR_EXIST) {
        return result(shared_result);
    }
    api_.files.struct_size = store_backend_ && std::string_view(root_.data())=="0:/data/04723d1537514875a1a23a360641b425"
        ? sizeof(CalcStoreFiles) : sizeof(CalcFilesApi);
    active_ = true;
    return CALC_OK;
}

CalcResult Files::end() {
    const FileLock lock(mutex_);
    CalcResult failure = CALC_OK;
    active_ = false;
    for (Slot& entry : slots_) {
        if (entry.open) {
            const auto closed = result(f_close(&entry.file));
            if (closed != CALC_OK) {
                if (failure == CALC_OK) failure = closed;
                continue;
            }
            entry.open = false;
            ++entry.generation;
            if (entry.generation == 0U) {
                entry.generation = 1U;
            }
        }
    }
    active_ = false;
    root_length_ = 0U;
    root_[0] = '\0';
    return failure;
}

Files& Files::self(void* context) {
    return *static_cast<Files*>(context);
}

CalcResult Files::scoped(const char* path, const std::size_t path_length,
                         std::array<char, 321>& output, std::string_view& view) const {
    if (!active_ || path == nullptr) {
        return active_ ? CALC_ERROR_INVALID_ARGUMENT : CALC_ERROR_INVALID_STATE;
    }
    std::size_t output_length{};
    if (files::make_scoped_path({root_.data(), root_length_}, {path, path_length},
                                output.data(), output.size(), output_length) !=
        files::ScopedPathError::none) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    view = {output.data(), output_length};
    return CALC_OK;
}

CalcResult Files::shared_scoped(const std::uint8_t* owner_id, const char* path,
                                const std::size_t path_length, const bool create_owner,
                                std::array<char, 321>& output, std::string_view& view) const {
    if (!active_ || owner_id == nullptr || path == nullptr)
        return active_ ? CALC_ERROR_INVALID_ARGUMENT : CALC_ERROR_INVALID_STATE;
    constexpr char digits[] = "0123456789abcdef";
    constexpr std::string_view prefix = "0:/picoos/records/";
    std::array<char, 51> owner_root{};
    std::memcpy(owner_root.data(), prefix.data(), prefix.size());
    bool nonzero{};
    for (std::size_t index = 0U; index < CALC_APPLICATION_ID_SIZE; ++index) {
        nonzero = nonzero || owner_id[index] != 0U;
        owner_root[prefix.size() + index * 2U] = digits[owner_id[index] >> 4U];
        owner_root[prefix.size() + index * 2U + 1U] = digits[owner_id[index] & 0x0fU];
    }
    if (!nonzero) return CALC_ERROR_INVALID_ARGUMENT;
    const std::size_t owner_length = prefix.size() + CALC_APPLICATION_ID_SIZE * 2U;
    owner_root[owner_length] = '\0';
    if (create_owner) {
        const FRESULT directory_result = f_mkdir(owner_root.data());
        if (directory_result != FR_OK && directory_result != FR_EXIST)
            return result(directory_result);
    }
    std::size_t output_length{};
    if (files::make_scoped_path({owner_root.data(), owner_length}, {path, path_length},
                                output.data(), output.size(), output_length) !=
        files::ScopedPathError::none)
        return CALC_ERROR_INVALID_ARGUMENT;
    view = {output.data(), output_length};
    return CALC_OK;
}

Files::Slot* Files::slot(const CalcFileHandle file_handle) {
    if (!active_) return nullptr;
    const std::uint32_t encoded_index = file_handle & 0xffU;
    const std::uint32_t generation = file_handle >> 8U;
    if (encoded_index == 0U || encoded_index > slots_.size()) {
        return nullptr;
    }
    Slot& candidate = slots_[encoded_index - 1U];
    return candidate.open && candidate.generation == generation ? &candidate : nullptr;
}

CalcFileHandle Files::handle(const std::size_t index) const {
    return (slots_[index].generation << 8U) | static_cast<std::uint32_t>(index + 1U);
}

bool Files::recover(const std::string_view full_path) {
    return files::recover_atomic_replace(atomic_backend(), full_path) ==
           files::AtomicFileError::none;
}

CalcResult Files::open(void* context, const char* path, const std::size_t path_length,
                       const std::uint32_t flags, CalcFileHandle* file_handle) {
    if (file_handle == nullptr || (flags & (CALC_FILE_OPEN_READ | CALC_FILE_OPEN_WRITE)) == 0U ||
        (flags & ~(CALC_FILE_OPEN_READ | CALC_FILE_OPEN_WRITE | CALC_FILE_OPEN_CREATE |
                   CALC_FILE_OPEN_TRUNCATE | CALC_FILE_OPEN_EXCLUSIVE)) != 0U ||
        ((flags & (CALC_FILE_OPEN_CREATE | CALC_FILE_OPEN_TRUNCATE |
                   CALC_FILE_OPEN_EXCLUSIVE)) != 0U &&
         (flags & CALC_FILE_OPEN_WRITE) == 0U)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    Files& owner = self(context);
    const FileLock lock(owner.mutex_);
    std::array<char, 321> full{};
    std::string_view full_view;
    const CalcResult scoped_result = owner.scoped(path, path_length, full, full_view);
    if (scoped_result != CALC_OK) {
        return scoped_result;
    }
    if (!owner.recover(full_view)) {
        return CALC_ERROR_IO;
    }
    const auto available = std::find_if(owner.slots_.begin(), owner.slots_.end(),
                                        [](const Slot& entry) { return !entry.open; });
    if (available == owner.slots_.end()) {
        return CALC_ERROR_OUT_OF_MEMORY;
    }
    BYTE mode{};
    if ((flags & CALC_FILE_OPEN_READ) != 0U) mode |= FA_READ;
    if ((flags & CALC_FILE_OPEN_WRITE) != 0U) mode |= FA_WRITE;
    if ((flags & CALC_FILE_OPEN_EXCLUSIVE) != 0U) mode |= FA_CREATE_NEW;
    else if ((flags & CALC_FILE_OPEN_TRUNCATE) != 0U) mode |= FA_CREATE_ALWAYS;
    else if ((flags & CALC_FILE_OPEN_CREATE) != 0U) mode |= FA_OPEN_ALWAYS;
    else mode |= FA_OPEN_EXISTING;

    const FRESULT open_result = f_open(&available->file, full.data(), mode);
    if (open_result != FR_OK) {
        return result(open_result);
    }
    available->open = true;
    const std::size_t index = static_cast<std::size_t>(available - owner.slots_.begin());
    *file_handle = owner.handle(index);
    return CALC_OK;
}

CalcResult Files::close(void* context, const CalcFileHandle file_handle) {
    const FileLock lock(self(context).mutex_);
    Slot* entry = self(context).slot(file_handle);
    if (entry == nullptr) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const FRESULT close_result = f_close(&entry->file);
    if (close_result != FR_OK) return result(close_result);
    entry->open = false;
    ++entry->generation;
    if (entry->generation == 0U) entry->generation = 1U;
    return result(close_result);
}

CalcResult Files::read(void* context, const CalcFileHandle file_handle, void* destination,
                       const std::size_t capacity, std::size_t* bytes_read) {
    if ((destination == nullptr && capacity != 0U) || bytes_read == nullptr || capacity > UINT_MAX) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const FileLock lock(self(context).mutex_);
    Slot* entry = self(context).slot(file_handle);
    if (entry == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    UINT count{};
    const FRESULT read_result =
        f_read(&entry->file, destination, static_cast<UINT>(capacity), &count);
    *bytes_read = count;
    return result(read_result);
}

CalcResult Files::write(void* context, const CalcFileHandle file_handle, const void* source,
                        const std::size_t length, std::size_t* bytes_written) {
    if ((source == nullptr && length != 0U) || bytes_written == nullptr || length > UINT_MAX) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const FileLock lock(self(context).mutex_);
    Slot* entry = self(context).slot(file_handle);
    if (entry == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    UINT count{};
    const FRESULT write_result =
        f_write(&entry->file, source, static_cast<UINT>(length), &count);
    *bytes_written = count;
    if (write_result == FR_OK && count != length) return CALC_ERROR_NO_SPACE;
    return result(write_result);
}

CalcResult Files::seek(void* context, const CalcFileHandle file_handle, const std::int64_t offset,
                       const std::uint32_t origin, std::uint64_t* position) {
    const FileLock lock(self(context).mutex_);
    Slot* entry = self(context).slot(file_handle);
    if (entry == nullptr || position == nullptr || origin > CALC_FILE_SEEK_END) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const std::uint64_t base = origin == CALC_FILE_SEEK_BEGIN ? 0U
        : origin == CALC_FILE_SEEK_CURRENT ? static_cast<std::uint64_t>(f_tell(&entry->file))
        : static_cast<std::uint64_t>(f_size(&entry->file));
    std::uint64_t target{};
    if (offset < 0) {
        const std::uint64_t magnitude = static_cast<std::uint64_t>(-(offset + 1)) + 1U;
        if (magnitude > base) return CALC_ERROR_INVALID_ARGUMENT;
        target = base - magnitude;
    } else {
        const auto positive = static_cast<std::uint64_t>(offset);
        if (positive > std::numeric_limits<FSIZE_t>::max() - base) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        target = base + positive;
    }
    const FRESULT seek_result = f_lseek(&entry->file, static_cast<FSIZE_t>(target));
    *position = static_cast<std::uint64_t>(f_tell(&entry->file));
    return result(seek_result);
}

CalcResult Files::flush(void* context, const CalcFileHandle file_handle) {
    const FileLock lock(self(context).mutex_);
    Slot* entry = self(context).slot(file_handle);
    if (entry == nullptr) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    return result(f_sync(&entry->file));
}

CalcResult Files::stat(void* context, const char* path, const std::size_t path_length,
                       CalcFileInfo* info) {
    if (info == nullptr || info->struct_size < sizeof(CalcFileInfo)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    Files& owner = self(context);
    const FileLock lock(owner.mutex_);
    std::array<char, 321> full{};
    std::string_view view;
    const CalcResult scoped_result = owner.scoped(path, path_length, full, view);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(view)) return CALC_ERROR_IO;
    FILINFO details{};
    const FRESULT stat_result = f_stat(full.data(), &details);
    if (stat_result != FR_OK) return result(stat_result);
    info->flags = (details.fattrib & AM_DIR) != 0U ? CALC_FILE_INFO_DIRECTORY : CALC_FILE_INFO_NONE;
    info->size = static_cast<std::uint64_t>(details.fsize);
    return CALC_OK;
}

CalcResult Files::remove(void* context, const char* path, const std::size_t path_length) {
    Files& owner = self(context);
    const FileLock lock(owner.mutex_);
    std::array<char, 321> full{};
    std::string_view view;
    const CalcResult scoped_result = owner.scoped(path, path_length, full, view);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(view)) return CALC_ERROR_IO;
    return result(f_unlink(full.data()));
}

CalcResult Files::rename(void* context, const char* old_path, const std::size_t old_length,
                         const char* new_path, const std::size_t new_length) {
    Files& owner = self(context);
    const FileLock lock(owner.mutex_);
    std::array<char, 321> old_full{};
    std::array<char, 321> new_full{};
    std::string_view old_view;
    std::string_view new_view;
    CalcResult scoped_result = owner.scoped(old_path, old_length, old_full, old_view);
    if (scoped_result != CALC_OK) return scoped_result;
    scoped_result = owner.scoped(new_path, new_length, new_full, new_view);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(old_view) || !owner.recover(new_view)) return CALC_ERROR_IO;
    return result(f_rename(old_full.data(), new_full.data()));
}

CalcResult Files::make_directory(void* context, const char* path,
                                 const std::size_t path_length) {
    Files& owner = self(context);
    const FileLock lock(owner.mutex_);
    std::array<char, 321> full{};
    std::string_view view;
    const CalcResult scoped_result = owner.scoped(path, path_length, full, view);
    return scoped_result == CALC_OK ? result(f_mkdir(full.data())) : scoped_result;
}

CalcResult Files::replace(void* context, const char* path, const std::size_t path_length,
                          const void* data, const std::size_t data_length) {
    if (data == nullptr && data_length != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    Files& owner = self(context);
    const FileLock lock(owner.mutex_);
    std::array<char, 321> full{};
    std::string_view view;
    const CalcResult scoped_result = owner.scoped(path, path_length, full, view);
    if (scoped_result != CALC_OK) return scoped_result;
    const files::AtomicFileError replace_result =
        files::atomic_replace(atomic_backend(), view, data, data_length);
    return replace_result == files::AtomicFileError::none ? CALC_OK
        : replace_result == files::AtomicFileError::invalid_argument ? CALC_ERROR_INVALID_ARGUMENT
        : CALC_ERROR_IO;
}

CalcResult Files::shared_read(void* context, const std::uint8_t* owner_id,
                              const char* path, const std::size_t path_length,
                              void* destination, const std::size_t capacity,
                              std::size_t* data_size) {
    if ((destination == nullptr && capacity != 0U) || data_size == nullptr || capacity > UINT_MAX)
        return CALC_ERROR_INVALID_ARGUMENT;
    Files& owner = self(context);
    const FileLock lock(owner.mutex_);
    std::array<char, 321> full{};
    std::string_view view;
    const CalcResult scoped_result = owner.shared_scoped(owner_id, path, path_length, false,
                                                         full, view);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(view)) return CALC_ERROR_IO;
    FILINFO info{};
    const FRESULT stat_result = f_stat(full.data(), &info);
    if (stat_result != FR_OK) return result(stat_result);
    if ((info.fattrib & AM_DIR) != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    *data_size = static_cast<std::size_t>(info.fsize);
    if (*data_size > capacity) return CALC_ERROR_NO_SPACE;
    FIL file{};
    const FRESULT open_result = f_open(&file, full.data(), FA_READ | FA_OPEN_EXISTING);
    if (open_result != FR_OK) return result(open_result);
    UINT count{};
    const FRESULT read_result = f_read(&file, destination, static_cast<UINT>(*data_size), &count);
    const FRESULT close_result = f_close(&file);
    return read_result == FR_OK && close_result == FR_OK && count == *data_size
               ? CALC_OK : CALC_ERROR_IO;
}

CalcResult Files::shared_replace(void* context, const std::uint8_t* owner_id,
                                 const char* path, const std::size_t path_length,
                                 const void* data, const std::size_t data_length) {
    if (data == nullptr && data_length != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    Files& owner = self(context);
    const FileLock lock(owner.mutex_);
    std::array<char, 321> full{};
    std::string_view view;
    const CalcResult scoped_result = owner.shared_scoped(owner_id, path, path_length, true,
                                                         full, view);
    if (scoped_result != CALC_OK) return scoped_result;
    const files::AtomicFileError replace_result =
        files::atomic_replace(atomic_backend(), view, data, data_length);
    return replace_result == files::AtomicFileError::none ? CALC_OK
        : replace_result == files::AtomicFileError::invalid_argument ? CALC_ERROR_INVALID_ARGUMENT
        : CALC_ERROR_IO;
}

CalcResult Files::exchange_stat(void* context, const std::string_view path,
                                network_transfer::FileInfo& info) {
    CalcFileInfo details{static_cast<std::uint32_t>(sizeof(CalcFileInfo)), 0U, 0U};
    const CalcResult status = stat(context, path.data(), path.size(), &details);
    info = {};
    if (status == CALC_ERROR_NOT_FOUND) return CALC_OK;
    if (status != CALC_OK) return status;
    info.exists = true;
    info.directory = (details.flags & CALC_FILE_INFO_DIRECTORY) != 0U;
    info.size = details.size;
    return CALC_OK;
}

CalcResult Files::exchange_open_read(void* context, const std::string_view path,
                                     network_transfer::FileHandle& file) {
    CalcFileHandle handle_value{};
    const CalcResult result = open(context, path.data(), path.size(), CALC_FILE_OPEN_READ,
                                   &handle_value);
    file = result == CALC_OK
        ? reinterpret_cast<void*>(static_cast<std::uintptr_t>(handle_value)) : nullptr;
    return result;
}

CalcResult Files::exchange_open_write_new(void* context, const std::string_view path,
                                          network_transfer::FileHandle& file) {
    CalcFileHandle handle_value{};
    const CalcResult result = open(context, path.data(), path.size(),
                                   CALC_FILE_OPEN_WRITE | CALC_FILE_OPEN_CREATE |
                                       CALC_FILE_OPEN_EXCLUSIVE,
                                   &handle_value);
    file = result == CALC_OK
        ? reinterpret_cast<void*>(static_cast<std::uintptr_t>(handle_value)) : nullptr;
    return result;
}

CalcResult Files::exchange_read(void* context, const network_transfer::FileHandle file,
                                const std::span<std::byte> destination,
                                std::size_t& count) {
    const auto handle_value = static_cast<CalcFileHandle>(
        reinterpret_cast<std::uintptr_t>(file));
    return read(context, handle_value, destination.data(), destination.size(), &count);
}

CalcResult Files::exchange_write(void* context, const network_transfer::FileHandle file,
                                 const std::span<const std::byte> source,
                                 std::size_t& count) {
    const auto handle_value = static_cast<CalcFileHandle>(
        reinterpret_cast<std::uintptr_t>(file));
    return write(context, handle_value, source.data(), source.size(), &count);
}

CalcResult Files::exchange_flush(void* context, const network_transfer::FileHandle file) {
    const auto handle_value = static_cast<CalcFileHandle>(
        reinterpret_cast<std::uintptr_t>(file));
    return flush(context, handle_value);
}

CalcResult Files::exchange_close(void* context, network_transfer::FileHandle& file) {
    const auto handle_value = static_cast<CalcFileHandle>(
        reinterpret_cast<std::uintptr_t>(file));
    const CalcResult result = close(context, handle_value);
    if (result == CALC_OK) file = nullptr;
    return result;
}

CalcResult Files::exchange_rename(void* context, const std::string_view old_path,
                                  const std::string_view new_path) {
    return rename(context, old_path.data(), old_path.size(), new_path.data(), new_path.size());
}

CalcResult Files::exchange_remove(void* context, const std::string_view path) {
    return remove(context, path.data(), path.size());
}

}  // namespace calc::app
