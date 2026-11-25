#ifndef PICOOS_SIM_HOST_WIFI_STORE_HPP
#define PICOOS_SIM_HOST_WIFI_STORE_HPP

#include <calc/wifi_profiles.hpp>

#include <filesystem>

namespace picoos::sim {

// Simulator implementation of the OS-owned wifi profile store. The fixed
// filename keeps wifi profiles outside every application's private data.
class HostWifiStore final {
public:
    [[nodiscard]] CalcResult begin(const std::filesystem::path& system_data_root);
    [[nodiscard]] calc::wifi::Store backend();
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

