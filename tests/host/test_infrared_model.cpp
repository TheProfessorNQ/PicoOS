#include <calc/infrared_model.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

CalcAccessoryEndpointDescriptor endpoint(const CalcAccessoryEndpointId id,
                                         const CalcAccessoryOperation operation,
                                         const std::uint64_t conflicts,
                                         const std::uint32_t flags,
                                         const char* name) {
    CalcAccessoryEndpointDescriptor descriptor{};
    descriptor.struct_size = sizeof(descriptor);
    descriptor.endpoint_id = id;
    descriptor.profile_revision = 1U;
    descriptor.flags = flags;
    descriptor.operations = operation;
    descriptor.conflict_groups = conflicts;
    descriptor.maximum_request_bytes = 512U;
    descriptor.maximum_result_bytes = 512U;
    descriptor.maximum_job_milliseconds = 5'000U;
    descriptor.queue_depth = 1U;
    const std::size_t length = std::min(std::strlen(name), sizeof(descriptor.name) - 1U);
    std::copy_n(name, length, descriptor.name);
    return descriptor;
}

CalcInfraredStatus finish(calc::infrared_model::Service& service,
                          const CalcInfraredHandle handle) {
    CalcInfraredStatus status{};
    for (std::size_t count = 0U; count < 1'000U; ++count) {
        require(service.status(handle, status) == CALC_OK,
                "infrared status polling succeeds");
        if (status.state == CALC_INFRARED_JOB_COMPLETED ||
            status.state == CALC_INFRARED_JOB_FAILED ||
            status.state == CALC_INFRARED_JOB_CANCELLED ||
            status.state == CALC_INFRARED_JOB_TIMED_OUT) {
            return status;
        }
    }
    require(false, "infrared job reaches terminal state");
    return {};
}

}  // namespace

int main() {
    constexpr CalcAccessoryEndpointId tx_endpoint = 10U;
    constexpr CalcAccessoryEndpointId rx_endpoint = 11U;
    constexpr CalcAccessoryEndpointId i2c_endpoint = 12U;
    calc::accessory::Broker broker;
    constexpr std::uint32_t managed = CALC_ACCESSORY_ENDPOINT_SIMULATED |
                                      CALC_ACCESSORY_ENDPOINT_SERVICE_MANAGED;
    require(broker.add_endpoint(endpoint(tx_endpoint,
                                         CALC_ACCESSORY_OPERATION_WAVEFORM_TRANSMIT,
                                         4U, managed, "VIRTUAL IR TX"), false) == CALC_OK &&
                broker.add_endpoint(endpoint(rx_endpoint,
                                             CALC_ACCESSORY_OPERATION_WAVEFORM_CAPTURE,
                                             4U, managed, "VIRTUAL IR RX"), false) == CALC_OK &&
                broker.add_endpoint(endpoint(i2c_endpoint,
                                             CALC_ACCESSORY_OPERATION_I2C_TRANSACTION,
                                             4U, CALC_ACCESSORY_ENDPOINT_SIMULATED,
                                             "SIM I2C"), true) == CALC_OK,
            "infrared and conflicting logical endpoints configure");

    calc::infrared_model::Service service;
    const CalcInfraredLimits limits = calc::infrared_model::simulator_limits();
    require(service.configure(broker, tx_endpoint, rx_endpoint, limits) == CALC_OK,
            "infrared service layers over broker");
    constexpr std::array<std::uint32_t, 8U> fixture{
        9'000U, 4'500U, 560U, 560U, 560U, 1'690U, 560U, 560U};
    require(service.set_capture_fixture(38'000U, 950U, 0U, fixture) == CALC_OK,
            "carrier-aware capture fixture loads");

    CalcAccessoryLease i2c{};
    require(broker.acquire(i2c_endpoint, CALC_ACCESSORY_OPERATION_I2C_TRANSACTION,
                           i2c) == CALC_OK,
            "conflicting I2C lease starts");
    CalcInfraredCaptureRequest capture{sizeof(CalcInfraredCaptureRequest), 0U,
                                       1'000U, 20'000U, 8U, 0U};
    CalcInfraredHandle handle{};
    require(service.request_capture(capture, handle) == CALC_ERROR_RESOURCE_BUSY,
            "IR capture reports broker conflict");
    require(broker.release_lease(i2c) == CALC_OK,
            "conflicting lease releases");

    constexpr std::array<std::uint32_t, 4U> frame{9'000U, 4'500U, 560U, 560U};
    constexpr std::array<std::uint32_t, 2U> repeat{560U, 1'690U};
    CalcInfraredTransmitRequest transmit{sizeof(CalcInfraredTransmitRequest), 0U,
                                         38'000U, 333U, frame.data(), frame.size(),
                                         repeat.data(), repeat.size(), 2U, 40'000U};
    require(service.request_transmit(transmit, handle) == CALC_OK,
            "bounded transmit request is accepted");
    const CalcInfraredStatus transmitted = finish(service, handle);
    require(transmitted.state == CALC_INFRARED_JOB_COMPLETED &&
                transmitted.repeats_completed == 2U && !service.emitter_on() &&
                service.last_trace().emitter_off,
            "transmit completes and leaves emitter off");
    require(service.release(handle) == CALC_OK,
            "transmit handle releases");

    transmit.initial_duration_count = 3U;
    require(service.request_transmit(transmit, handle) == CALC_ERROR_INVALID_ARGUMENT,
            "odd duration list is rejected");
    transmit.initial_duration_count = frame.size();
    transmit.carrier_hz = limits.maximum_carrier_hz + 1U;
    require(service.request_transmit(transmit, handle) == CALC_ERROR_INVALID_ARGUMENT,
            "unsupported carrier is rejected");

    capture.maximum_duration_count = 4U;
    require(service.request_capture(capture, handle) == CALC_OK,
            "capture request starts");
    const CalcInfraredStatus captured = finish(service, handle);
    require(captured.state == CALC_INFRARED_JOB_COMPLETED &&
                captured.carrier_hz == 38'000U && captured.quality_per_mille == 950U &&
                captured.duration_count == 4U && captured.observed_duration_count == 8U &&
                (captured.flags & CALC_INFRARED_STATUS_TRUNCATED) != 0U,
            "capture reports carrier, quality, and truncation");
    std::array<std::uint32_t, 3U> too_small{};
    std::size_t count{};
    require(service.read_capture(handle, too_small.data(), too_small.size(), count) ==
                CALC_ERROR_NO_SPACE && count == 4U,
            "capture read reports required size");
    std::array<std::uint32_t, 4U> learned{};
    require(service.read_capture(handle, learned.data(), learned.size(), count) == CALC_OK &&
                count == learned.size() && learned[0] == fixture[0],
            "capture result copies only during read call");
    require(service.release(handle) == CALC_OK,
            "capture handle releases");

    service.clear_capture_fixture();
    require(service.request_capture(capture, handle) == CALC_OK,
            "empty fixture models timeout");
    const CalcInfraredStatus timed_out = finish(service, handle);
    require(timed_out.state == CALC_INFRARED_JOB_TIMED_OUT &&
                timed_out.result == CALC_ERROR_TIMEOUT && !service.emitter_on(),
            "capture timeout is terminal and safe");
    require(service.release(handle) == CALC_OK,
            "timeout handle releases");

    require(service.set_capture_fixture(38'000U, 950U, 0U, fixture) == CALC_OK &&
                service.request_capture(capture, handle) == CALC_OK &&
                service.cancel(handle) == CALC_OK && !service.emitter_on(),
            "cancellation leaves output safe");
    service.reset();
    require(!broker.has_active_lease(rx_endpoint),
            "application cleanup reclaims broker lease");

    std::cout << "Infrared service model tests passed\n";
    return 0;
}
