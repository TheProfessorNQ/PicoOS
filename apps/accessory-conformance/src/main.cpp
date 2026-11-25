#include <calc/cpp.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

volatile std::uint32_t initialized_marker = 0x41434359U;

CalcResult line(const CalcDisplayApi& display, const int y,
                const std::string_view text, const CalcColor color) {
    return display.draw_text(display.context, 16, y, text.data(), text.size(), color, 2U);
}

bool accessory_terminal(const std::uint32_t state) {
    return state == CALC_ACCESSORY_JOB_COMPLETED ||
           state == CALC_ACCESSORY_JOB_FAILED ||
           state == CALC_ACCESSORY_JOB_CANCELLED ||
           state == CALC_ACCESSORY_JOB_TIMED_OUT;
}

bool infrared_terminal(const std::uint32_t state) {
    return state == CALC_INFRARED_JOB_COMPLETED ||
           state == CALC_INFRARED_JOB_FAILED ||
           state == CALC_INFRARED_JOB_CANCELLED ||
           state == CALC_INFRARED_JOB_TIMED_OUT;
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo*) {
    constexpr CalcCapability required =
        CALC_CAPABILITY_CORE | CALC_CAPABILITY_DISPLAY |
        CALC_CAPABILITY_ACCESSORY_IO | CALC_CAPABILITY_INFRARED;
    if (!calc::sdk::compatible(api, required, 18U) || api->core == nullptr ||
        api->display == nullptr) {
        return CALC_ERROR_INCOMPATIBLE_ABI;
    }

    if (initialized_marker != 0x41434359U) return CALC_ERROR_IO;
    initialized_marker = initialized_marker + 1U;

    calc::sdk::AccessoryIo accessory(api);
    std::uint32_t endpoint_count{};
    CalcResult result = accessory.endpoint_count(endpoint_count);
    if (result != CALC_OK || endpoint_count == 0U) return CALC_ERROR_IO;
    CalcAccessoryEndpointDescriptor descriptor{};
    result = accessory.describe(0U, descriptor);
    if (result != CALC_OK ||
        (descriptor.operations & CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO) == 0U) {
        return CALC_ERROR_IO;
    }
    CalcAccessoryLease lease{};
    result = accessory.acquire(descriptor.endpoint_id,
                               CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO, lease);
    if (result != CALC_OK) return result;
    constexpr std::array<std::uint8_t, 8U> echo{'P', 'i', 'c', 'O', 'S', ' ', 'I', 'O'};
    const CalcAccessoryJobRequest request{sizeof(CalcAccessoryJobRequest), 0U, 100U, 0U,
                                          echo.data(), echo.size(), echo.size()};
    CalcAccessoryJobHandle accessory_job{};
    result = accessory.request(lease, request, accessory_job);
    if (result != CALC_OK) return result;
    CalcAccessoryJobStatus accessory_status{};
    do {
        result = accessory.status(accessory_job, accessory_status);
        if (result != CALC_OK) return result;
    } while (!accessory_terminal(accessory_status.state));
    std::array<std::uint8_t, echo.size()> echoed{};
    std::size_t echoed_size{};
    if (accessory_status.result != CALC_OK ||
        accessory.read_result(accessory_job, echoed.data(), echoed.size(), echoed_size) != CALC_OK ||
        echoed_size != echo.size() || echoed != echo ||
        accessory.release_job(accessory_job) != CALC_OK ||
        accessory.release_lease(lease) != CALC_OK) {
        return CALC_ERROR_IO;
    }

    CalcAccessoryEndpointId i2c_endpoint{};
    CalcAccessoryEndpointId spi_endpoint{};
    for (std::uint32_t index = 0U; index < endpoint_count; ++index) {
        CalcAccessoryEndpointDescriptor candidate{};
        if (accessory.describe(index, candidate) != CALC_OK) return CALC_ERROR_IO;
        if ((candidate.operations & CALC_ACCESSORY_OPERATION_I2C_TRANSACTION) != 0U)
            i2c_endpoint = candidate.endpoint_id;
        if ((candidate.operations & CALC_ACCESSORY_OPERATION_SPI_TRANSACTION) != 0U)
            spi_endpoint = candidate.endpoint_id;
    }
    if (!accessory.buses_available() || i2c_endpoint == 0U || spi_endpoint == 0U)
        return CALC_ERROR_IO;
    CalcAccessoryI2cLimits i2c_limits{};
    if (accessory.i2c_limits(i2c_endpoint, i2c_limits) != CALC_OK ||
        accessory.acquire(i2c_endpoint, CALC_ACCESSORY_OPERATION_I2C_TRANSACTION, lease) != CALC_OK)
        return CALC_ERROR_IO;
    constexpr std::array<std::uint8_t, 1U> register_address{0x10U};
    std::array<std::uint8_t, 3U> register_data{};
    const CalcAccessoryI2cTransfer i2c_transfer{
        sizeof(CalcAccessoryI2cTransfer), 100'000U, 0x50U, 0U, 100U,
        register_address.data(), register_address.size(), register_data.data(), register_data.size()};
    if (accessory.i2c_transfer(lease, i2c_transfer) != CALC_OK ||
        register_data != std::array<std::uint8_t, 3U>{0xb5U, 0xb4U, 0xb7U} ||
        accessory.release_lease(lease) != CALC_OK) return CALC_ERROR_IO;

    CalcAccessorySpiLimits spi_limits{};
    if (accessory.spi_limits(spi_endpoint, spi_limits) != CALC_OK ||
        accessory.acquire(spi_endpoint, CALC_ACCESSORY_OPERATION_SPI_TRANSACTION, lease) != CALC_OK)
        return CALC_ERROR_IO;
    constexpr std::array<std::uint8_t, 3U> spi_out{0x00U, 0x55U, 0xffU};
    std::array<std::uint8_t, 3U> spi_in{};
    const CalcAccessorySpiTransfer spi_transfer{
        sizeof(CalcAccessorySpiTransfer), 1'000'000U, 0U, 0U, 0U, 100U,
        spi_out.data(), spi_in.data(), spi_out.size()};
    if (accessory.spi_transfer(lease, spi_transfer) != CALC_OK ||
        spi_in != std::array<std::uint8_t, 3U>{0xa5U, 0xf0U, 0x5aU} ||
        accessory.release_lease(lease) != CALC_OK) return CALC_ERROR_IO;

    // Simulator-only loopback suite above requires IR; GPIO samples are bounded
    // inputs and never drive an unknown accessory connected to real hardware.
    if (accessory.gpio_available()) {
        for (std::uint32_t index=0;index<endpoint_count;++index) {
            CalcAccessoryEndpointDescriptor pin{};
            if(accessory.describe(index,pin)!=CALC_OK)return CALC_ERROR_IO;
            if((pin.operations & CALC_ACCESSORY_OPERATION_ANALOG_INPUT)==0)continue;
            if(accessory.acquire(pin.endpoint_id,CALC_ACCESSORY_OPERATION_ANALOG_INPUT,lease)!=CALC_OK)return CALC_ERROR_IO;
            const CalcGpioConfiguration config{sizeof(CalcGpioConfiguration),CALC_GPIO_PULL_NONE,0,0};
            std::uint32_t value{};
            if(accessory.gpio_configure(lease,config)!=CALC_OK || accessory.gpio_read(lease,value)!=CALC_OK ||
                value>4095 || accessory.release_lease(lease)!=CALC_OK)return CALC_ERROR_IO;
        }
    }

    calc::sdk::Infrared infrared(api);
    CalcInfraredLimits limits{};
    if (infrared.limits(limits) != CALC_OK ||
        (limits.capabilities & CALC_INFRARED_CAPABILITY_TRANSMIT) == 0U ||
        (limits.capabilities & CALC_INFRARED_CAPABILITY_RAW_CARRIER_CAPTURE) == 0U) {
        return CALC_ERROR_IO;
    }
    constexpr std::array<std::uint32_t, 4U> frame{9'000U, 4'500U, 560U, 560U};
    constexpr std::array<std::uint32_t, 2U> repeat{560U, 1'690U};
    const CalcInfraredTransmitRequest transmit{
        sizeof(CalcInfraredTransmitRequest), 0U, 38'000U, 333U,
        frame.data(), frame.size(), repeat.data(), repeat.size(), 1U, 40'000U};
    CalcInfraredHandle infrared_job{};
    result = infrared.transmit(transmit, infrared_job);
    if (result != CALC_OK) return result;
    CalcInfraredStatus infrared_status{};
    do {
        result = infrared.status(infrared_job, infrared_status);
        if (result != CALC_OK) return result;
    } while (!infrared_terminal(infrared_status.state));
    if (infrared_status.result != CALC_OK || infrared.release(infrared_job) != CALC_OK) {
        return CALC_ERROR_IO;
    }

    const CalcInfraredCaptureRequest capture{
        sizeof(CalcInfraredCaptureRequest), 0U, 1'000U, 20'000U, 64U, 0U};
    result = infrared.capture(capture, infrared_job);
    if (result != CALC_OK) return result;
    do {
        result = infrared.status(infrared_job, infrared_status);
        if (result != CALC_OK) return result;
    } while (!infrared_terminal(infrared_status.state));
    std::array<std::uint32_t, 64U> durations{};
    std::size_t duration_count{};
    if (infrared_status.result != CALC_OK || infrared_status.carrier_hz != 38'000U ||
        infrared.read_capture(infrared_job, durations, duration_count) != CALC_OK ||
        duration_count < 2U || infrared.release(infrared_job) != CALC_OK) {
        return CALC_ERROR_IO;
    }

    const CalcDisplayApi& display = *api->display;
    if ((result = display.clear(display.context, CALC_COLOR_RGB(8, 12, 22))) != CALC_OK ||
        (result = line(display, 58, "ACCESSORY BROKER", CALC_COLOR_RGB(255, 112, 8))) != CALC_OK ||
        (result = line(display, 112, "GPIO + I2C + SPI + IR", 0x00ffffffU)) != CALC_OK ||
        (result = line(display, 166, "BOUNDS + CLEANUP", 0x00ffffffU)) != CALC_OK ||
        (result = line(display, 220, "PASS", CALC_COLOR_RGB(70, 210, 120))) != CALC_OK) {
        return result;
    }
    return display.present(display.context);
}
