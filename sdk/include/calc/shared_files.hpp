#ifndef CALC_SHARED_FILES_HPP
#define CALC_SHARED_FILES_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::sdk {

using ApplicationId = std::array<std::uint8_t, CALC_APPLICATION_ID_SIZE>;

class SharedFiles final {
public:
    explicit SharedFiles(const CalcSharedFilesApi* files) : files_(files) {}

    [[nodiscard]] bool valid() const {
        return files_ != nullptr && files_->struct_size >= sizeof(CalcSharedFilesApi) &&
               files_->read != nullptr && files_->replace != nullptr;
    }

    CalcResult read(const ApplicationId& owner, const std::string_view path,
                    const std::span<std::uint8_t> destination,
                    std::size_t& data_size) const {
        data_size = 0U;
        return valid() ? files_->read(files_->context, owner.data(), path.data(), path.size(),
                                      destination.data(), destination.size(), &data_size)
                       : static_cast<CalcResult>(CALC_ERROR_INCOMPATIBLE_ABI);
    }

    CalcResult replace(const ApplicationId& owner, const std::string_view path,
                       const std::span<const std::uint8_t> data) const {
        return valid() ? files_->replace(files_->context, owner.data(), path.data(), path.size(),
                                         data.data(), data.size())
                       : static_cast<CalcResult>(CALC_ERROR_INCOMPATIBLE_ABI);
    }

private:
    const CalcSharedFilesApi* files_{};
};

}  // namespace calc::sdk

#endif
