#include <calc/accessory_io.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {

CalcResult test_i2c(void*, const CalcAccessoryI2cTransfer* transfer) {
    auto* output = static_cast<std::uint8_t*>(transfer->read_data);
    const auto* input = static_cast<const std::uint8_t*>(transfer->write_data);
    for (std::size_t i = 0U; i < transfer->read_size; ++i)
        output[i] = static_cast<std::uint8_t>((input == nullptr ? 0U : input[0]) + i);
    return transfer->address == 0x50U ? CALC_OK : CALC_ERROR_IO;
}

CalcResult test_spi(void*, const CalcAccessorySpiTransfer* transfer) {
    const auto* input = static_cast<const std::uint8_t*>(transfer->transmit_data);
    auto* output = static_cast<std::uint8_t*>(transfer->receive_data);
    for (std::size_t i = 0U; i < transfer->size; ++i)
        if (output != nullptr) output[i] = static_cast<std::uint8_t>(input[i] ^ 0xffU);
    return CALC_OK;
}

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

CalcAccessoryEndpointDescriptor endpoint(const CalcAccessoryEndpointId id,
                                         const CalcAccessoryOperation operations,
                                         const std::uint64_t conflicts,
                                         const std::uint32_t flags,
                                         const char* name) {
    CalcAccessoryEndpointDescriptor descriptor{};
    descriptor.struct_size = sizeof(descriptor);
    descriptor.endpoint_id = id;
    descriptor.profile_revision = 1U;
    descriptor.flags = flags;
    descriptor.operations = operations;
    descriptor.conflict_groups = conflicts;
    descriptor.minimum_logic_millivolts = 0U;
    descriptor.maximum_logic_millivolts = 3'300U;
    descriptor.maximum_request_bytes = 64U;
    descriptor.maximum_result_bytes = 64U;
    descriptor.maximum_job_milliseconds = 100U;
    descriptor.queue_depth = 1U;
    const std::size_t length = std::min(std::strlen(name), sizeof(descriptor.name) - 1U);
    std::copy_n(name, length, descriptor.name);
    return descriptor;
}

}  // namespace

int main() {
    calc::accessory::Broker broker;
    calc::accessory::EndpointBackend i2c_backend{};
    i2c_backend.i2c_limits = {sizeof(CalcAccessoryI2cLimits), 10'000U, 400'000U,
                              16U, 16U, CALC_ACCESSORY_I2C_REPEATED_START, {0U, 0U}};
    i2c_backend.i2c_transfer = test_i2c;
    calc::accessory::EndpointBackend spi_backend{};
    spi_backend.spi_limits = {sizeof(CalcAccessorySpiLimits), 100'000U, 8'000'000U,
                              16U, CALC_ACCESSORY_SPI_MODE_0,
                              CALC_ACCESSORY_SPI_MSB_FIRST, 0U, 0U};
    spi_backend.spi_transfer = test_spi;
    require(broker.add_endpoint(endpoint(1U, CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO,
                                         1U, CALC_ACCESSORY_ENDPOINT_SIMULATED,
                                         "SIM LOOPBACK"), true) == CALC_OK,
            "public simulated endpoint is configured");
    require(broker.add_endpoint(endpoint(2U, CALC_ACCESSORY_OPERATION_WAVEFORM_CAPTURE,
                                         2U, CALC_ACCESSORY_ENDPOINT_SIMULATED |
                                                 CALC_ACCESSORY_ENDPOINT_SERVICE_MANAGED,
                                         "VIRTUAL IR RX"), false) == CALC_OK,
            "service-managed endpoint is configured");
    require(broker.add_endpoint(endpoint(3U, CALC_ACCESSORY_OPERATION_I2C_TRANSACTION,
                                         2U, CALC_ACCESSORY_ENDPOINT_SIMULATED,
                                         "SIM I2C"), true, i2c_backend) == CALC_OK,
            "conflicting public endpoint is configured");
    require(broker.add_endpoint(endpoint(4U, CALC_ACCESSORY_OPERATION_SPI_TRANSACTION,
                                         4U, CALC_ACCESSORY_ENDPOINT_SIMULATED,
                                         "SIM SPI"), true, spi_backend) == CALC_OK,
            "public SPI endpoint is configured");
    require(broker.endpoint_count() == 3U, "hidden service endpoint is not enumerated");
    CalcAccessoryEndpointDescriptor descriptor{};
    require(broker.describe(0U, descriptor) == CALC_OK && descriptor.endpoint_id == 1U,
            "first public descriptor is stable");
    require(broker.describe(3U, descriptor) == CALC_ERROR_NOT_FOUND,
            "descriptor enumeration is bounded");

    CalcAccessoryLease loopback{};
    require(broker.acquire(1U, CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO,
                           loopback) == CALC_OK,
            "logical endpoint can be leased");
    CalcAccessoryLease duplicate{};
    require(broker.acquire(1U, CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO,
                           duplicate) == CALC_ERROR_RESOURCE_BUSY,
            "exclusive endpoint rejects a second lease");
    require(broker.acquire(2U, CALC_ACCESSORY_OPERATION_WAVEFORM_CAPTURE,
                           duplicate) == CALC_ERROR_PERMISSION_DENIED,
            "service-managed endpoint rejects app ownership");

    constexpr std::array<std::uint8_t, 6U> payload{'P', 'i', 'c', 'O', 'S', '!'};
    CalcAccessoryJobRequest request{sizeof(CalcAccessoryJobRequest), 0U, 20U, 0U,
                                    payload.data(), payload.size(), payload.size()};
    CalcAccessoryJobHandle job{};
    require(broker.request(loopback, request, job) == CALC_OK &&
                job != CALC_INVALID_ACCESSORY_JOB_HANDLE,
            "bounded job copies its request");
    require(broker.release_lease(loopback) == CALC_ERROR_INVALID_STATE,
            "lease cannot outlive its job");
    CalcAccessoryJobStatus status{};
    require(broker.status(job, status) == CALC_OK &&
                status.state == CALC_ACCESSORY_JOB_ACTIVE,
            "first poll activates queued job");
    require(broker.status(job, status) == CALC_OK &&
                status.state == CALC_ACCESSORY_JOB_COMPLETED,
            "echo job reaches terminal state");
    std::array<std::uint8_t, payload.size()> result{};
    std::size_t result_size{};
    require(broker.read_result(job, result.data(), result.size(), result_size) == CALC_OK &&
                result_size == payload.size() && result == payload,
            "completed result is retrieved synchronously");
    require(broker.release_job(job) == CALC_OK && broker.release_lease(loopback) == CALC_OK,
            "terminal job and lease release cleanly");

    CalcAccessoryLease i2c{};
    require(broker.acquire(3U, CALC_ACCESSORY_OPERATION_I2C_TRANSACTION, i2c) == CALC_OK,
            "public conflicting resource leases");
    CalcAccessoryLease managed{};
    require(broker.acquire(2U, CALC_ACCESSORY_OPERATION_WAVEFORM_CAPTURE,
                           managed, true) == CALC_ERROR_RESOURCE_BUSY,
            "resource conflict is reported across endpoint classes");
    require(broker.release_lease(i2c) == CALC_OK &&
                broker.acquire(2U, CALC_ACCESSORY_OPERATION_WAVEFORM_CAPTURE,
                               managed, true) == CALC_OK,
            "managed service can lease after conflict clears");
    broker.reset();
    require(!broker.has_active_lease(2U), "lifecycle reset releases every lease");

    CalcAccessoryI2cLimits i2c_limits{};
    require(broker.query_i2c_limits(3U, i2c_limits) == CALC_OK &&
                i2c_limits.maximum_clock_hz == 400'000U,
            "I2C limits are queryable before leasing");
    require(broker.acquire(3U, CALC_ACCESSORY_OPERATION_I2C_TRANSACTION, i2c) == CALC_OK,
            "I2C endpoint reacquires after reset");
    const std::array<std::uint8_t, 1U> i2c_write{0x20U};
    std::array<std::uint8_t, 3U> i2c_read{};
    const CalcAccessoryI2cTransfer i2c_transfer{
        sizeof(CalcAccessoryI2cTransfer), 100'000U, 0x50U, 0U, 25U,
        i2c_write.data(), i2c_write.size(), i2c_read.data(), i2c_read.size()};
    require(broker.i2c_transfer(i2c, i2c_transfer) == CALC_OK &&
                i2c_read == std::array<std::uint8_t, 3U>{0x20U, 0x21U, 0x22U},
            "typed I2C combined transaction reaches its backend");
    auto invalid_i2c = i2c_transfer;
    invalid_i2c.address = 0x02U;
    require(broker.i2c_transfer(i2c, invalid_i2c) == CALC_ERROR_INVALID_ARGUMENT,
            "reserved I2C addresses are rejected before hardware");
    require(broker.release_lease(i2c) == CALC_OK, "I2C lease releases");

    CalcAccessorySpiLimits spi_limits{};
    require(broker.query_spi_limits(4U, spi_limits) == CALC_OK &&
                spi_limits.mode_mask == CALC_ACCESSORY_SPI_MODE_0,
            "SPI limits advertise supported modes");
    CalcAccessoryLease spi{};
    require(broker.acquire(4U, CALC_ACCESSORY_OPERATION_SPI_TRANSACTION, spi) == CALC_OK,
            "SPI endpoint leases");
    const std::array<std::uint8_t, 3U> spi_write{0x12U, 0x34U, 0x56U};
    std::array<std::uint8_t, 3U> spi_read{};
    const CalcAccessorySpiTransfer spi_transfer{
        sizeof(CalcAccessorySpiTransfer), 1'000'000U, 0U, 0U, 0U, 25U,
        spi_write.data(), spi_read.data(), spi_write.size()};
    require(broker.spi_transfer(spi, spi_transfer) == CALC_OK &&
                spi_read == std::array<std::uint8_t, 3U>{0xedU, 0xcbU, 0xa9U},
            "typed full-duplex SPI transaction reaches its backend");
    auto invalid_spi = spi_transfer;
    invalid_spi.mode = 3U;
    require(broker.spi_transfer(spi, invalid_spi) == CALC_ERROR_INVALID_ARGUMENT,
            "unsupported SPI mode is rejected before hardware");
    require(broker.release_lease(spi) == CALC_OK, "SPI lease releases");

    require(broker.acquire(1U, CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO,
                           loopback) == CALC_OK,
            "broker remains reusable after reset");
    std::array<std::uint8_t, 64U> slow_payload{};
    request = {sizeof(CalcAccessoryJobRequest), 0U, 1U, 0U,
               slow_payload.data(), slow_payload.size(), slow_payload.size()};
    require(broker.request(loopback, request, job) == CALC_OK &&
                broker.status(job, status) == CALC_OK &&
                broker.status(job, status) == CALC_OK &&
                status.state == CALC_ACCESSORY_JOB_TIMED_OUT &&
                status.result == CALC_ERROR_TIMEOUT,
            "bounded job timeout is deterministic");
    require(broker.release_job(job) == CALC_OK && broker.release_lease(loopback) == CALC_OK,
            "timed-out job releases safely");

    std::cout << "Accessory broker tests passed\n";
    return 0;
}
