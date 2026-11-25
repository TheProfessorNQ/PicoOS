#ifndef PICOOS_SIM_HOST_SHARE_STORE_HPP
#define PICOOS_SIM_HOST_SHARE_STORE_HPP

#include <calc/share_catalog.hpp>

#include <filesystem>

namespace picoos::sim {

class HostShareStore final {
public:
    [[nodiscard]] CalcResult begin(const std::filesystem::path& system_data_root);
    [[nodiscard]] calc::shares::CatalogStore backend();
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    static CalcResult load(void* context, void* destination, std::size_t capacity,
                           std::size_t& bytes_read);
    static CalcResult replace(void* context, const void* data, std::size_t size);

    std::filesystem::path path_;
    bool active_{};
};

}  // namespace picoos::sim

#endif
