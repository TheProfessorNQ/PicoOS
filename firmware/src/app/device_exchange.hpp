#ifndef CALC_FIRMWARE_APP_DEVICE_EXCHANGE_HPP
#define CALC_FIRMWARE_APP_DEVICE_EXCHANGE_HPP

#include "app/files.hpp"
#include "app/sd_exchange_provider.hpp"
#include "app/smb_client.hpp"

#include <calc/network_import.hpp>
#include <calc/network_transfer.hpp>
#include <calc/share_catalog.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <atomic>
#include <pico/mutex.h>

namespace calc::app {

enum class ExchangeProviderKind : std::uint8_t { shared, smb };

struct ExchangeLocation {
    ExchangeProviderKind kind{ExchangeProviderKind::shared};
    std::size_t profile_index{};
};

// Device-side provider/session and transfer coordinator. UI remains OS-owned
// and supplies only a selected location plus confined relative paths.
class DeviceExchange final {
public:
    DeviceExchange(Files& files, SdExchangeProvider& shared,
                   shares::Manager& shares, SmbClient* smb)
        : files_(files), shared_(shared), shares_(shares), smb_(smb) {
        mutex_init(&progress_mutex_);
    }

    [[nodiscard]] CalcResult activate(ExchangeLocation location,
                                      const std::atomic_bool& cancelled);
    [[nodiscard]] CalcResult validate_export_source(std::string_view path);
    [[nodiscard]] CalcResult validate_import_directory(std::string_view path);
    [[nodiscard]] CalcResult list(std::string_view relative, std::size_t offset,
                                  std::span<network_import::Entry> entries,
                                  std::size_t& count, bool& more,
                                  bool directories_only, const std::atomic_bool& cancelled);
    [[nodiscard]] CalcResult start_export(std::string_view local_source,
                                          std::string_view destination_directory,
                                          std::string_view filename);
    [[nodiscard]] CalcResult start_import(std::string_view remote_source,
                                          std::string_view local_directory);
    [[nodiscard]] CalcResult poll();
    [[nodiscard]] CalcResult run_copy(const std::atomic_bool& cancelled);
    [[nodiscard]] network_export::Status progress();
    [[nodiscard]] CalcResult cancel();
    [[nodiscard]] CalcResult release();
    [[nodiscard]] CalcResult reclaim();

    [[nodiscard]] network_export::Status status() const { return copy_.status(); }
    [[nodiscard]] std::string_view imported_path() const {
        return {imported_path_.data(), imported_path_length_};
    }
    [[nodiscard]] bool provider_active() const { return provider_active_; }
    [[nodiscard]] std::size_t location_count() const {
        return 1U + shares_.catalog().count;
    }
    [[nodiscard]] std::string_view location_name(std::size_t row) const;

private:
    [[nodiscard]] static CalcResult join(std::string_view directory,
                                         std::string_view name,
                                         std::span<char> output,
                                         std::size_t& length);
    [[nodiscard]] static std::string_view basename(std::string_view path);
    [[nodiscard]] CalcResult end_provider();
    void publish_progress();

    Files& files_;
    SdExchangeProvider& shared_;
    shares::Manager& shares_;
    SmbClient* smb_{};
    network_transfer::Endpoint provider_{};
    network_transfer::CopyJob copy_{};
    std::array<char, network_transfer::CopyJob::maximum_path + 1U> final_path_{};
    std::array<char, network_transfer::CopyJob::maximum_path + 1U> temporary_path_{};
    std::array<char, CALC_NETWORK_IMPORT_LOCAL_PATH_CAPACITY> imported_path_{};
    std::size_t imported_path_length_{};
    bool provider_active_{};
    mutex_t progress_mutex_{};
    network_export::Status progress_{};
};

}  // namespace calc::app

#endif
