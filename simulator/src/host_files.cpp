#include "host_files.hpp"

#include <calc/atomic_file.hpp>
#include <calc/scoped_path.hpp>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <io.h>
#include <string>
#include <string_view>
#include <system_error>

namespace picoos::sim {
namespace {

CalcResult error_result(const std::error_code& error) {
    if (!error) return CALC_OK;
    if (error == std::errc::no_such_file_or_directory) return CALC_ERROR_NOT_FOUND;
    if (error == std::errc::file_exists) return CALC_ERROR_ALREADY_EXISTS;
    if (error == std::errc::permission_denied) return CALC_ERROR_PERMISSION_DENIED;
    if (error == std::errc::no_space_on_device) return CALC_ERROR_NO_SPACE;
    return CALC_ERROR_IO;
}

std::filesystem::path from_view(const std::string_view path) {
    std::u8string utf8;
    utf8.reserve(path.size());
    for (const unsigned char byte : path) {
        utf8.push_back(static_cast<char8_t>(byte));
    }
    return std::filesystem::path(utf8);
}

bool backend_exists(void*, const std::string_view path, bool& found) {
    std::error_code error;
    found = std::filesystem::exists(from_view(path), error);
    return !error;
}

bool backend_remove(void*, const std::string_view path) {
    std::error_code error;
    const bool removed = std::filesystem::remove(from_view(path), error);
    return removed && !error;
}

bool backend_rename(void*, const std::string_view old_path, const std::string_view new_path) {
    std::error_code error;
    std::filesystem::rename(from_view(old_path), from_view(new_path), error);
    return !error;
}

bool sync_file(std::FILE* file) {
    return std::fflush(file) == 0 && _commit(_fileno(file)) == 0;
}

bool backend_write(void*, const std::string_view path, const void* data,
                   const std::size_t length) {
    std::FILE* file{};
    if (_wfopen_s(&file, from_view(path).c_str(), L"w+b") != 0 || file == nullptr) return false;
    const bool wrote = length == 0U || std::fwrite(data, 1U, length, file) == length;
    const bool synced = wrote && sync_file(file);
    const bool closed = std::fclose(file) == 0;
    return synced && closed;
}

calc::files::AtomicFileBackend backend() {
    return {nullptr, backend_exists, backend_remove, backend_rename, backend_write};
}

}  // namespace

HostFiles::HostFiles() {
    api_ = {static_cast<std::uint32_t>(sizeof(CalcFilesApi)), this, open, close, read,
            write, seek, flush, stat, remove, rename, make_directory, replace};
    shared_api_ = {static_cast<std::uint32_t>(sizeof(CalcSharedFilesApi)), this,
                   shared_read, shared_replace};
}

HostFiles::~HostFiles() { end(); }

CalcResult HostFiles::begin(const std::filesystem::path& root) {
    end();
    std::error_code error;
    std::filesystem::create_directories(root, error);
    if (error) return error_result(error);
    root_ = std::filesystem::weakly_canonical(root, error);
    if (error) return error_result(error);
    root_utf8_ = root_.generic_string();
    if (root_utf8_.size() > calc::files::maximum_scoped_path) return CALC_ERROR_INVALID_ARGUMENT;
    records_root_ = root_.parent_path() / "_picoos-system" / "records";
    std::filesystem::create_directories(records_root_, error);
    if (error) return error_result(error);
    records_root_ = std::filesystem::weakly_canonical(records_root_, error);
    if (error) return error_result(error);
    public_shared_root_ = root_.parent_path() / "shared";
    std::filesystem::create_directories(public_shared_root_, error);
    if (error) return error_result(error);
    public_shared_root_ = std::filesystem::weakly_canonical(public_shared_root_, error);
    if (error) return error_result(error);
    active_ = true;
    return CALC_OK;
}

void HostFiles::end() {
    for (Slot& entry : slots_) {
        if (entry.file != nullptr) {
            static_cast<void>(std::fclose(entry.file));
            entry.file = nullptr;
            ++entry.generation;
            if (entry.generation == 0U) entry.generation = 1U;
        }
        entry.readable = false;
        entry.writable = false;
    }
    active_ = false;
    root_.clear();
    records_root_.clear();
    public_shared_root_.clear();
    root_utf8_.clear();
}

CalcResult HostFiles::shared_scoped(const std::uint8_t* owner_id, const char* path,
                                    const std::size_t length, const bool create_owner,
                                    std::filesystem::path& output) const {
    if (!active_ || owner_id == nullptr || path == nullptr)
        return active_ ? CALC_ERROR_INVALID_ARGUMENT : CALC_ERROR_INVALID_STATE;
    bool nonzero{};
    constexpr char digits[] = "0123456789abcdef";
    std::array<char, CALC_APPLICATION_ID_SIZE * 2U + 1U> identity{};
    for (std::size_t index = 0U; index < CALC_APPLICATION_ID_SIZE; ++index) {
        nonzero = nonzero || owner_id[index] != 0U;
        identity[index * 2U] = digits[owner_id[index] >> 4U];
        identity[index * 2U + 1U] = digits[owner_id[index] & 0x0fU];
    }
    if (!nonzero) return CALC_ERROR_INVALID_ARGUMENT;
    const std::filesystem::path owner_root = records_root_ / identity.data();
    if (create_owner) {
        std::error_code error;
        std::filesystem::create_directories(owner_root, error);
        if (error) return error_result(error);
    }
    const std::string owner_utf8 = owner_root.generic_string();
    std::array<char, calc::files::maximum_scoped_path + 1U> full{};
    std::size_t full_length{};
    if (calc::files::make_scoped_path(owner_utf8, {path, length}, full.data(), full.size(),
                                      full_length) != calc::files::ScopedPathError::none)
        return CALC_ERROR_INVALID_ARGUMENT;
    output = from_view({full.data(), full_length});
    std::filesystem::path current = records_root_;
    for (const auto& component : output.lexically_relative(records_root_)) {
        current /= component;
        std::error_code error;
        const auto status = std::filesystem::symlink_status(current, error);
        if (!error && std::filesystem::is_symlink(status)) return CALC_ERROR_PERMISSION_DENIED;
        if (error == std::errc::no_such_file_or_directory) break;
        if (error) return error_result(error);
    }
    return CALC_OK;
}

HostFiles& HostFiles::self(void* context) { return *static_cast<HostFiles*>(context); }

CalcResult HostFiles::scoped(const char* path, const std::size_t length,
                             std::filesystem::path& output) const {
    if (!active_ || path == nullptr) return active_ ? CALC_ERROR_INVALID_ARGUMENT
                                                    : CALC_ERROR_INVALID_STATE;
    std::array<char, calc::files::maximum_scoped_path + 1U> full{};
    std::size_t full_length{};
    if (calc::files::make_scoped_path(root_utf8_, {path, length}, full.data(), full.size(),
                                      full_length) != calc::files::ScopedPathError::none) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    output = from_view({full.data(), full_length});
    std::filesystem::path current = root_;
    for (const auto& component : output.lexically_relative(root_)) {
        current /= component;
        std::error_code error;
        const auto status = std::filesystem::symlink_status(current, error);
        if (!error && std::filesystem::is_symlink(status)) return CALC_ERROR_PERMISSION_DENIED;
        if (error == std::errc::no_such_file_or_directory) break;
        if (error) return error_result(error);
    }
    return CALC_OK;
}

HostFiles::Slot* HostFiles::slot(const CalcFileHandle value) {
    const std::uint32_t index = value & 0xffU;
    const std::uint32_t generation = value >> 8U;
    if (index == 0U || index > slots_.size()) return nullptr;
    Slot& candidate = slots_[index - 1U];
    return candidate.file != nullptr && candidate.generation == generation ? &candidate : nullptr;
}

CalcFileHandle HostFiles::handle(const std::size_t index) const {
    return (slots_[index].generation << 8U) | static_cast<std::uint32_t>(index + 1U);
}

bool HostFiles::recover(const std::filesystem::path& path) {
    return calc::files::recover_atomic_replace(backend(), path.generic_string()) ==
           calc::files::AtomicFileError::none;
}

CalcResult HostFiles::open(void* context, const char* path, const std::size_t length,
                           const std::uint32_t flags, CalcFileHandle* file_handle) {
    if (file_handle == nullptr || (flags & (CALC_FILE_OPEN_READ | CALC_FILE_OPEN_WRITE)) == 0U ||
        (flags & ~(CALC_FILE_OPEN_READ | CALC_FILE_OPEN_WRITE | CALC_FILE_OPEN_CREATE |
                   CALC_FILE_OPEN_TRUNCATE | CALC_FILE_OPEN_EXCLUSIVE)) != 0U ||
        ((flags & (CALC_FILE_OPEN_CREATE | CALC_FILE_OPEN_TRUNCATE |
                   CALC_FILE_OPEN_EXCLUSIVE)) != 0U &&
         (flags & CALC_FILE_OPEN_WRITE) == 0U)) return CALC_ERROR_INVALID_ARGUMENT;
    HostFiles& owner = self(context);
    std::filesystem::path full;
    const CalcResult scoped_result = owner.scoped(path, length, full);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(full)) return CALC_ERROR_IO;
    const auto available = std::find_if(owner.slots_.begin(), owner.slots_.end(),
                                        [](const Slot& entry) { return entry.file == nullptr; });
    if (available == owner.slots_.end()) return CALC_ERROR_OUT_OF_MEMORY;
    std::error_code error;
    const bool exists = std::filesystem::exists(full, error);
    if (error) return error_result(error);
    if ((flags & CALC_FILE_OPEN_EXCLUSIVE) != 0U && exists) return CALC_ERROR_ALREADY_EXISTS;
    const bool writable = (flags & CALC_FILE_OPEN_WRITE) != 0U;
    const bool readable = (flags & CALC_FILE_OPEN_READ) != 0U;
    const bool create = (flags & CALC_FILE_OPEN_CREATE) != 0U;
    const bool truncate = (flags & CALC_FILE_OPEN_TRUNCATE) != 0U;
    const wchar_t* mode = (truncate || (!exists && (create || (flags & CALC_FILE_OPEN_EXCLUSIVE) != 0U)))
                              ? (readable ? L"w+b" : L"wb")
                              : (writable ? L"r+b" : L"rb");
    if (_wfopen_s(&available->file, full.c_str(), mode) != 0 || available->file == nullptr) {
        return errno == ENOENT ? CALC_ERROR_NOT_FOUND
             : errno == EACCES ? CALC_ERROR_PERMISSION_DENIED : CALC_ERROR_IO;
    }
    available->readable = readable;
    available->writable = writable;
    *file_handle = owner.handle(static_cast<std::size_t>(available - owner.slots_.begin()));
    return CALC_OK;
}

CalcResult HostFiles::close(void* context, const CalcFileHandle value) {
    Slot* entry = self(context).slot(value);
    if (entry == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    const int closed = std::fclose(entry->file);
    entry->file = nullptr;
    entry->readable = false;
    entry->writable = false;
    ++entry->generation;
    if (entry->generation == 0U) entry->generation = 1U;
    return closed == 0 ? CALC_OK : CALC_ERROR_IO;
}

CalcResult HostFiles::read(void* context, const CalcFileHandle value, void* destination,
                           const std::size_t capacity, std::size_t* bytes_read) {
    if ((destination == nullptr && capacity != 0U) || bytes_read == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;
    Slot* entry = self(context).slot(value);
    if (entry == nullptr || !entry->readable) return CALC_ERROR_PERMISSION_DENIED;
    *bytes_read = std::fread(destination, 1U, capacity, entry->file);
    return std::ferror(entry->file) == 0 ? CALC_OK : CALC_ERROR_IO;
}

CalcResult HostFiles::write(void* context, const CalcFileHandle value, const void* source,
                            const std::size_t length, std::size_t* bytes_written) {
    if ((source == nullptr && length != 0U) || bytes_written == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;
    Slot* entry = self(context).slot(value);
    if (entry == nullptr || !entry->writable) return CALC_ERROR_PERMISSION_DENIED;
    *bytes_written = std::fwrite(source, 1U, length, entry->file);
    return *bytes_written == length ? CALC_OK
         : errno == ENOSPC ? CALC_ERROR_NO_SPACE : CALC_ERROR_IO;
}

CalcResult HostFiles::seek(void* context, const CalcFileHandle value, const std::int64_t offset,
                           const std::uint32_t origin, std::uint64_t* position) {
    Slot* entry = self(context).slot(value);
    if (entry == nullptr || position == nullptr || origin > CALC_FILE_SEEK_END)
        return CALC_ERROR_INVALID_ARGUMENT;
    const int native_origin = origin == CALC_FILE_SEEK_BEGIN ? SEEK_SET
                            : origin == CALC_FILE_SEEK_CURRENT ? SEEK_CUR : SEEK_END;
    if (_fseeki64(entry->file, offset, native_origin) != 0) return CALC_ERROR_INVALID_ARGUMENT;
    const auto current = _ftelli64(entry->file);
    if (current < 0) return CALC_ERROR_IO;
    *position = static_cast<std::uint64_t>(current);
    return CALC_OK;
}

CalcResult HostFiles::flush(void* context, const CalcFileHandle value) {
    Slot* entry = self(context).slot(value);
    if (entry == nullptr || !entry->writable) return CALC_ERROR_PERMISSION_DENIED;
    return sync_file(entry->file) ? CALC_OK : CALC_ERROR_IO;
}

CalcResult HostFiles::stat(void* context, const char* path, const std::size_t length,
                           CalcFileInfo* info) {
    if (info == nullptr || info->struct_size < sizeof(CalcFileInfo))
        return CALC_ERROR_INVALID_ARGUMENT;
    HostFiles& owner = self(context);
    std::filesystem::path full;
    const CalcResult scoped_result = owner.scoped(path, length, full);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(full)) return CALC_ERROR_IO;
    std::error_code error;
    const auto status = std::filesystem::status(full, error);
    if (error) return error_result(error);
    info->flags = std::filesystem::is_directory(status) ? CALC_FILE_INFO_DIRECTORY
                                                        : CALC_FILE_INFO_NONE;
    info->size = std::filesystem::is_regular_file(status)
                     ? std::filesystem::file_size(full, error) : 0U;
    return error_result(error);
}

CalcResult HostFiles::remove(void* context, const char* path, const std::size_t length) {
    HostFiles& owner = self(context);
    std::filesystem::path full;
    const CalcResult scoped_result = owner.scoped(path, length, full);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(full)) return CALC_ERROR_IO;
    std::error_code error;
    const bool removed = std::filesystem::remove(full, error);
    return removed ? CALC_OK : error ? error_result(error) : CALC_ERROR_NOT_FOUND;
}

CalcResult HostFiles::rename(void* context, const char* old_path, const std::size_t old_length,
                             const char* new_path, const std::size_t new_length) {
    HostFiles& owner = self(context);
    std::filesystem::path old_full;
    std::filesystem::path new_full;
    CalcResult scoped_result = owner.scoped(old_path, old_length, old_full);
    if (scoped_result != CALC_OK) return scoped_result;
    scoped_result = owner.scoped(new_path, new_length, new_full);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(old_full) || !owner.recover(new_full)) return CALC_ERROR_IO;
    std::error_code error;
    std::filesystem::rename(old_full, new_full, error);
    return error_result(error);
}

CalcResult HostFiles::make_directory(void* context, const char* path, const std::size_t length) {
    HostFiles& owner = self(context);
    std::filesystem::path full;
    const CalcResult scoped_result = owner.scoped(path, length, full);
    if (scoped_result != CALC_OK) return scoped_result;
    std::error_code error;
    const bool created = std::filesystem::create_directory(full, error);
    return created ? CALC_OK : error ? error_result(error) : CALC_ERROR_ALREADY_EXISTS;
}

CalcResult HostFiles::replace(void* context, const char* path, const std::size_t length,
                              const void* data, const std::size_t data_length) {
    if (data == nullptr && data_length != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    HostFiles& owner = self(context);
    std::filesystem::path full;
    const CalcResult scoped_result = owner.scoped(path, length, full);
    if (scoped_result != CALC_OK) return scoped_result;
    return calc::files::atomic_replace(backend(), full.generic_string(), data, data_length) ==
                   calc::files::AtomicFileError::none
               ? CALC_OK : CALC_ERROR_IO;
}

CalcResult HostFiles::shared_read(void* context, const std::uint8_t* owner_id,
                                  const char* path, const std::size_t length,
                                  void* destination, const std::size_t capacity,
                                  std::size_t* data_size) {
    if ((destination == nullptr && capacity != 0U) || data_size == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;
    HostFiles& owner = self(context);
    std::filesystem::path full;
    const CalcResult scoped_result = owner.shared_scoped(owner_id, path, length, false, full);
    if (scoped_result != CALC_OK) return scoped_result;
    if (!owner.recover(full)) return CALC_ERROR_IO;
    std::error_code error;
    const std::uintmax_t required = std::filesystem::file_size(full, error);
    if (error) return error_result(error);
    if (required > static_cast<std::uintmax_t>(SIZE_MAX)) return CALC_ERROR_NO_SPACE;
    *data_size = static_cast<std::size_t>(required);
    if (*data_size > capacity) return CALC_ERROR_NO_SPACE;
    std::FILE* file{};
    if (_wfopen_s(&file, full.c_str(), L"rb") != 0 || file == nullptr)
        return errno == ENOENT ? CALC_ERROR_NOT_FOUND : CALC_ERROR_IO;
    const std::size_t count = std::fread(destination, 1U, *data_size, file);
    const bool ok = count == *data_size && std::ferror(file) == 0 && std::fclose(file) == 0;
    return ok ? CALC_OK : CALC_ERROR_IO;
}

CalcResult HostFiles::shared_replace(void* context, const std::uint8_t* owner_id,
                                     const char* path, const std::size_t length,
                                     const void* data, const std::size_t data_length) {
    if (data == nullptr && data_length != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    HostFiles& owner = self(context);
    std::filesystem::path full;
    const CalcResult scoped_result = owner.shared_scoped(owner_id, path, length, true, full);
    if (scoped_result != CALC_OK) return scoped_result;
    return calc::files::atomic_replace(backend(), full.generic_string(), data, data_length) ==
                   calc::files::AtomicFileError::none
               ? CALC_OK : CALC_ERROR_IO;
}

}  // namespace picoos::sim
