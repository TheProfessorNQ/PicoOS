#ifndef CALC_FILES_HPP
#define CALC_FILES_HPP

#include <calc/api.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

namespace calc::sdk {

class Files final {
public:
    explicit Files(const CalcFilesApi* files) : files_(files) {}

    [[nodiscard]] bool valid() const {
        return files_ != nullptr && files_->struct_size >= sizeof(CalcFilesApi) &&
               files_->open != nullptr && files_->close != nullptr &&
               files_->read != nullptr && files_->stat != nullptr &&
               files_->replace != nullptr;
    }

    CalcResult stat(const std::string_view path, CalcFileInfo& info) const {
        if (!valid()) return CALC_ERROR_INCOMPATIBLE_ABI;
        info = {sizeof(CalcFileInfo), 0U, 0U};
        return files_->stat(files_->context, path.data(), path.size(), &info);
    }

    CalcResult read_all(const std::string_view path, const std::span<std::uint8_t> destination,
                        std::size_t& size) const {
        size = 0U;
        CalcFileInfo info{};
        CalcResult result = stat(path, info);
        if (result != CALC_OK) return result;
        if ((info.flags & CALC_FILE_INFO_DIRECTORY) != 0U ||
            info.size > destination.size() || info.size > std::numeric_limits<std::size_t>::max())
            return CALC_ERROR_NO_SPACE;
        CalcFileHandle handle{CALC_INVALID_FILE_HANDLE};
        result = files_->open(files_->context, path.data(), path.size(), CALC_FILE_OPEN_READ,
                              &handle);
        if (result != CALC_OK) return result;
        const std::size_t expected = static_cast<std::size_t>(info.size);
        while (result == CALC_OK && size < expected) {
            std::size_t read{};
            result = files_->read(files_->context, handle, destination.data() + size,
                                  expected - size, &read);
            if (result == CALC_OK && read == 0U) result = CALC_ERROR_IO;
            if (read > expected - size) result = CALC_ERROR_IO;
            else size += read;
        }
        const CalcResult close_result = files_->close(files_->context, handle);
        if (result == CALC_OK && close_result != CALC_OK) result = close_result;
        return result;
    }

    CalcResult replace(const std::string_view path,
                       const std::span<const std::uint8_t> bytes) const {
        return valid() ? files_->replace(files_->context, path.data(), path.size(),
                                         bytes.data(), bytes.size())
                       : static_cast<CalcResult>(CALC_ERROR_INCOMPATIBLE_ABI);
    }

private:
    const CalcFilesApi* files_{};
};

}  // namespace calc::sdk

#endif
