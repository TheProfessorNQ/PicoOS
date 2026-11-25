#include "host_printer_store.hpp"

#include <calc/atomic_file.hpp>

#include <cerrno>
#include <cstdio>
#include <io.h>
#include <string_view>
#include <system_error>

namespace picoos::sim {
namespace {

std::filesystem::path from_view(const std::string_view path) {
    std::u8string utf8;
    utf8.reserve(path.size());
    for (const unsigned char byte : path) utf8.push_back(static_cast<char8_t>(byte));
    return std::filesystem::path(utf8);
}

bool exists(void*, const std::string_view path, bool& found) {
    std::error_code error;
    found = std::filesystem::exists(from_view(path), error);
    return !error;
}

bool remove(void*, const std::string_view path) {
    std::error_code error;
    const bool removed = std::filesystem::remove(from_view(path), error);
    return removed && !error;
}

bool rename(void*, const std::string_view old_path, const std::string_view new_path) {
    std::error_code error;
    std::filesystem::rename(from_view(old_path), from_view(new_path), error);
    return !error;
}

bool write_synced(void*, const std::string_view path, const void* data,
                  const std::size_t size) {
    std::FILE* file{};
    if (_wfopen_s(&file, from_view(path).c_str(), L"w+b") != 0 || file == nullptr)
        return false;
    const bool wrote = size == 0U || std::fwrite(data, 1U, size, file) == size;
    const bool synced = wrote && std::fflush(file) == 0 && _commit(_fileno(file)) == 0;
    const bool closed = std::fclose(file) == 0;
    return synced && closed;
}

calc::files::AtomicFileBackend atomic_backend() {
    return {nullptr, exists, remove, rename, write_synced};
}

}  // namespace

CalcResult HostPrinterStore::begin(const std::filesystem::path& system_data_root) {
    active_ = false;
    path_.clear();
    std::error_code error;
    std::filesystem::create_directories(system_data_root, error);
    if (error) return error == std::errc::permission_denied ? CALC_ERROR_PERMISSION_DENIED
                                                            : CALC_ERROR_IO;
    const std::filesystem::path canonical =
        std::filesystem::weakly_canonical(system_data_root, error);
    if (error) return CALC_ERROR_IO;
    path_ = canonical / "printers.pprf";
    if (path_.generic_string().size() > 300U) {
        path_.clear();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    active_ = true;
    return CALC_OK;
}

calc::print::CatalogStore HostPrinterStore::backend() {
    return {this, load, replace};
}

CalcResult HostPrinterStore::load(void* context, void* destination,
                                  const std::size_t capacity,
                                  std::size_t& bytes_read) {
    auto& self = *static_cast<HostPrinterStore*>(context);
    bytes_read = 0U;
    if (!self.active_) return CALC_ERROR_INVALID_STATE;
    if (destination == nullptr || capacity == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    if (calc::files::recover_atomic_replace(atomic_backend(), self.path_.generic_string()) !=
        calc::files::AtomicFileError::none) return CALC_ERROR_IO;
    std::FILE* file{};
    const errno_t opened = _wfopen_s(&file, self.path_.c_str(), L"rb");
    if (opened != 0 || file == nullptr)
        return opened == ENOENT ? CALC_ERROR_NOT_FOUND
             : opened == EACCES ? CALC_ERROR_PERMISSION_DENIED : CALC_ERROR_IO;
    bytes_read = std::fread(destination, 1U, capacity, file);
    const bool read_error = std::ferror(file) != 0;
    const int extra = read_error ? EOF : std::fgetc(file);
    const bool closed = std::fclose(file) == 0;
    if (read_error || !closed) return CALC_ERROR_IO;
    if (extra != EOF) return CALC_ERROR_NO_SPACE;
    return CALC_OK;
}

CalcResult HostPrinterStore::replace(void* context, const void* data,
                                     const std::size_t size) {
    auto& self = *static_cast<HostPrinterStore*>(context);
    if (!self.active_) return CALC_ERROR_INVALID_STATE;
    if ((data == nullptr && size != 0U) || size != calc::print::encoded_catalog_size)
        return CALC_ERROR_INVALID_ARGUMENT;
    const calc::files::AtomicFileError result = calc::files::atomic_replace(
        atomic_backend(), self.path_.generic_string(), data, size);
    return result == calc::files::AtomicFileError::none ? CALC_OK : CALC_ERROR_IO;
}

}  // namespace picoos::sim
