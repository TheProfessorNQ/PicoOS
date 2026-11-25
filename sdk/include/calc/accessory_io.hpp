#ifndef CALC_ACCESSORY_IO_HPP
#define CALC_ACCESSORY_IO_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::accessory {

struct EndpointBackend {
    void* context{};
    CalcAccessoryI2cLimits i2c_limits{};
    CalcAccessorySpiLimits spi_limits{};
    CalcResult (*i2c_transfer)(void*, const CalcAccessoryI2cTransfer*){};
    CalcResult (*spi_transfer)(void*, const CalcAccessorySpiTransfer*){};
    CalcResult (*acquire)(void*, CalcAccessoryOperation){};
    CalcResult (*release)(void*){};
    CalcResult (*gpio_configure)(void*, const CalcGpioConfiguration&){};
    CalcResult (*gpio_read)(void*, std::uint32_t&){};
    CalcResult (*gpio_write)(void*, std::uint32_t){};
};

constexpr std::size_t maximum_endpoints = 12U;
constexpr std::size_t maximum_leases = 8U;
constexpr std::size_t maximum_job_bytes = 512U;
constexpr std::size_t diagnostic_chunk_bytes = 16U;

class Broker final {
public:
    CalcResult add_endpoint(const CalcAccessoryEndpointDescriptor& descriptor,
                            bool application_visible,
                            const EndpointBackend& backend = {});
    [[nodiscard]] std::uint32_t endpoint_count() const;
    CalcResult describe(std::uint32_t index,
                        CalcAccessoryEndpointDescriptor& descriptor) const;

    CalcResult acquire(CalcAccessoryEndpointId endpoint_id,
                       CalcAccessoryOperation operation,
                       CalcAccessoryLease& lease,
                       bool service_managed = false);
    CalcResult release_lease(CalcAccessoryLease lease);

    CalcResult request(CalcAccessoryLease lease,
                       const CalcAccessoryJobRequest& request,
                       CalcAccessoryJobHandle& handle);
    CalcResult status(CalcAccessoryJobHandle handle,
                      CalcAccessoryJobStatus& status);
    CalcResult read_result(CalcAccessoryJobHandle handle, void* destination,
                           std::size_t capacity, std::size_t& result_size) const;
    CalcResult cancel(CalcAccessoryJobHandle handle);
    CalcResult release_job(CalcAccessoryJobHandle handle);
    CalcResult query_i2c_limits(CalcAccessoryEndpointId endpoint_id,
                                CalcAccessoryI2cLimits& limits) const;
    CalcResult i2c_transfer(CalcAccessoryLease lease,
                            const CalcAccessoryI2cTransfer& transfer);
    CalcResult query_spi_limits(CalcAccessoryEndpointId endpoint_id,
                                CalcAccessorySpiLimits& limits) const;
    CalcResult spi_transfer(CalcAccessoryLease lease,
                            const CalcAccessorySpiTransfer& transfer);

    CalcResult gpio_configure(CalcAccessoryLease, const CalcGpioConfiguration&);
    CalcResult gpio_read(CalcAccessoryLease, std::uint32_t&);
    CalcResult gpio_write(CalcAccessoryLease, std::uint32_t);
    CalcResult reset();
    [[nodiscard]] bool has_active_lease(CalcAccessoryEndpointId endpoint_id) const;

private:
    struct EndpointRecord {
        CalcAccessoryEndpointDescriptor descriptor{};
        bool application_visible{};
        bool occupied{};
        EndpointBackend backend{};
    };

    struct LeaseRecord {
        CalcAccessoryLease handle{};
        CalcAccessoryEndpointId endpoint_id{};
        CalcAccessoryOperation operation{};
        std::uint64_t conflict_groups{};
        bool service_managed{};
        bool configured{};
    };

    struct JobRecord {
        CalcAccessoryJobHandle handle{};
        CalcAccessoryLease lease{};
        std::uint32_t state{};
        CalcResult result{CALC_OK};
        std::uint32_t timeout_milliseconds{};
        std::uint32_t elapsed_milliseconds{};
        std::size_t input_size{};
        std::size_t completed{};
        std::array<std::uint8_t, maximum_job_bytes> input{};
        std::array<std::uint8_t, maximum_job_bytes> output{};
    };

    [[nodiscard]] EndpointRecord* endpoint(CalcAccessoryEndpointId endpoint_id);
    [[nodiscard]] const EndpointRecord* endpoint(CalcAccessoryEndpointId endpoint_id) const;
    [[nodiscard]] LeaseRecord* lease(CalcAccessoryLease handle);
    [[nodiscard]] const LeaseRecord* lease(CalcAccessoryLease handle) const;
    CalcResult poll_job();
    [[nodiscard]] static bool terminal(std::uint32_t state);
    [[nodiscard]] static std::uint32_t next_nonzero(std::uint32_t value);

    std::array<EndpointRecord, maximum_endpoints> endpoints_{};
    std::array<LeaseRecord, maximum_leases> leases_{};
    std::size_t endpoint_size_{};
    std::uint32_t next_lease_{};
    std::uint32_t next_job_{};
    JobRecord job_{};
};

}  // namespace calc::accessory

#endif
