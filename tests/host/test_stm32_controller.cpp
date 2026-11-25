#include <picoos/stm32/backlight.hpp>
#include <picoos/stm32/client.hpp>
#include <picoos/stm32/diagnostic.hpp>
#include <picoos/stm32/hardware.hpp>
#include <picoos/stm32/model.hpp>
#include <picoos/stm32/protocol.h>
#include <picoos/stm32/self_test.hpp>
#include <picoos/stm32/server.hpp>
#include <picoos/stm32/transport.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>

namespace {

struct LoopbackTransport {
    picoos::stm32::TransportEndpoint endpoint{};
    std::uint64_t now_milliseconds{};
    bool lose_first_response{};
};

enum class HardwareCall : std::uint8_t {
    rtc,
    backlights,
    pico_power,
    stop,
    hard_shutdown,
};

struct FakeHardware {
    std::uint64_t now_milliseconds{};
    std::array<bool, picoos::stm32::key_count> keys{};
    picoos::stm32::PmuSample pmu{};
    picoos::stm32::BacklightState backlights{};
    std::array<HardwareCall, 32U> calls{};
    std::size_t call_count{};
    std::uint64_t rtc_epoch{};
    bool headphone{};
    bool rtc_valid{};
    bool pico_powered{true};
    std::uint8_t fail_backlight_writes{};
    std::uint8_t fail_pico_power_writes{};
    std::uint8_t fail_stop_entries{};
    std::uint8_t fail_headphone_reads{};
    std::uint8_t fail_pmu_reads{};

    void note(const HardwareCall call) {
        if (call_count < calls.size()) calls[call_count++] = call;
    }
};

bool fake_milliseconds(void* context, std::uint64_t& value) {
    value = static_cast<FakeHardware*>(context)->now_milliseconds;
    return true;
}

bool fake_read_key(void* context, const std::uint8_t key_id, bool& pressed) {
    pressed = static_cast<FakeHardware*>(context)->keys[key_id];
    return true;
}

bool fake_read_headphone(void* context, bool& inserted) {
    auto& hardware = *static_cast<FakeHardware*>(context);
    if (hardware.fail_headphone_reads != 0U) {
        --hardware.fail_headphone_reads;
        return false;
    }
    inserted = hardware.headphone;
    return true;
}

bool fake_read_pmu(void* context, picoos::stm32::PmuSample& sample) {
    auto& hardware = *static_cast<FakeHardware*>(context);
    if (hardware.fail_pmu_reads != 0U) {
        --hardware.fail_pmu_reads;
        return false;
    }
    sample = hardware.pmu;
    return true;
}

bool fake_write_rtc(void* context, const bool valid,
                    const std::uint64_t epoch_seconds) {
    auto& hardware = *static_cast<FakeHardware*>(context);
    hardware.rtc_valid = valid;
    hardware.rtc_epoch = epoch_seconds;
    hardware.note(HardwareCall::rtc);
    return true;
}

bool fake_write_backlights(void* context,
                           const picoos::stm32::BacklightState state) {
    auto& hardware = *static_cast<FakeHardware*>(context);
    if (hardware.fail_backlight_writes != 0U) {
        --hardware.fail_backlight_writes;
        return false;
    }
    hardware.backlights = state;
    hardware.note(HardwareCall::backlights);
    return true;
}

bool fake_write_pico_power(void* context, const bool powered) {
    auto& hardware = *static_cast<FakeHardware*>(context);
    if (hardware.fail_pico_power_writes != 0U) {
        --hardware.fail_pico_power_writes;
        return false;
    }
    hardware.pico_powered = powered;
    hardware.note(HardwareCall::pico_power);
    return true;
}

bool fake_enter_stop(void* context) {
    auto& hardware = *static_cast<FakeHardware*>(context);
    if (hardware.fail_stop_entries != 0U) {
        --hardware.fail_stop_entries;
        return false;
    }
    hardware.note(HardwareCall::stop);
    return true;
}

bool fake_hard_shutdown(void* context) {
    static_cast<FakeHardware*>(context)->note(HardwareCall::hard_shutdown);
    return true;
}

picoos::stm32::HardwareBindings fake_bindings(FakeHardware& hardware) {
    return {
        &hardware,
        picoos::stm32::hardware_capability_keyboard |
            picoos::stm32::hardware_capability_headphone |
            picoos::stm32::hardware_capability_pmu |
            picoos::stm32::hardware_capability_rtc_write |
            picoos::stm32::hardware_capability_backlights |
            picoos::stm32::hardware_capability_pico_power |
            picoos::stm32::hardware_capability_stop |
            picoos::stm32::hardware_capability_hard_shutdown,
        fake_milliseconds,
        fake_read_key,
        fake_read_headphone,
        fake_read_pmu,
        fake_write_rtc,
        fake_write_backlights,
        fake_write_pico_power,
        fake_enter_stop,
        fake_hard_shutdown,
    };
}

bool loopback_exchange(void* context, const std::uint8_t* request,
                       const std::size_t request_size, std::uint8_t* response,
                       const std::size_t response_size) {
    auto& loopback = *static_cast<LoopbackTransport*>(context);
    if (response == nullptr || response_size != PICOOS_STM32_FRAME_MAX_SIZE ||
        loopback.endpoint.receive(request, request_size,
                                  loopback.now_milliseconds++) !=
            PICOOS_STM32_CODEC_OK) {
        return false;
    }
    if (loopback.lose_first_response) {
        loopback.lose_first_response = false;
        return false;
    }
    std::fill_n(response, response_size, static_cast<std::uint8_t>(0U));
    std::copy_n(loopback.endpoint.response_data(),
                loopback.endpoint.response_size(), response);
    return true;
}

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void protocol_tests() {
    PicoOsStm32Frame request{};
    request.command = PICOOS_STM32_COMMAND_RTC_SET;
    request.transaction = 0x1234U;
    request.payload_size = 8U;
    picoos_stm32_write_u64_le(request.payload, 1'793'520'000ULL);

    std::array<std::uint8_t, PICOOS_STM32_FRAME_MAX_SIZE> bytes{};
    std::size_t encoded_size{};
    require(picoos_stm32_frame_encode(&request, bytes.data(), bytes.size(),
                                      &encoded_size) == PICOOS_STM32_CODEC_OK,
            "request encodes");
    require(encoded_size == PICOOS_STM32_FRAME_HEADER_SIZE + 8U +
                                PICOOS_STM32_FRAME_CRC_SIZE,
            "encoded size is exact");

    PicoOsStm32Frame decoded{};
    require(picoos_stm32_frame_decode(bytes.data(), encoded_size, &decoded) ==
                PICOOS_STM32_CODEC_OK,
            "request decodes");
    require(decoded.command == request.command &&
                decoded.transaction == request.transaction &&
                decoded.payload_size == request.payload_size &&
                std::memcmp(decoded.payload, request.payload, request.payload_size) == 0,
            "round trip preserves fields");
    require(picoos_stm32_frame_decode(bytes.data(), bytes.size(), &decoded) ==
                PICOOS_STM32_CODEC_OK,
            "fixed 32-byte I2C read with zero padding decodes");
    auto padded_garbage = bytes;
    padded_garbage[encoded_size] = 1U;
    require(picoos_stm32_frame_decode(padded_garbage.data(), padded_garbage.size(),
                                      &decoded) == PICOOS_STM32_CODEC_BAD_LENGTH,
            "nonzero transport padding is rejected");

    auto corrupt = bytes;
    corrupt[8] ^= 0x40U;
    require(picoos_stm32_frame_decode(corrupt.data(), encoded_size, &decoded) ==
                PICOOS_STM32_CODEC_BAD_CRC,
            "payload corruption is rejected");
    require(picoos_stm32_frame_decode(bytes.data(), encoded_size - 1U, &decoded) ==
                PICOOS_STM32_CODEC_TRUNCATED,
            "truncated frame is rejected");
    corrupt = bytes;
    corrupt[0] = 0U;
    require(picoos_stm32_frame_decode(corrupt.data(), encoded_size, &decoded) ==
                PICOOS_STM32_CODEC_BAD_MAGIC,
            "wrong magic is rejected");
    corrupt = bytes;
    corrupt[2] = static_cast<std::uint8_t>(PICOOS_STM32_PROTOCOL_MAJOR + 1U);
    require(picoos_stm32_frame_decode(corrupt.data(), encoded_size, &decoded) ==
                PICOOS_STM32_CODEC_BAD_VERSION,
            "wrong major version is rejected");
    corrupt = bytes;
    corrupt[6] = 0x80U;
    require(picoos_stm32_frame_decode(corrupt.data(), encoded_size, &decoded) ==
                PICOOS_STM32_CODEC_BAD_FLAGS,
            "unknown flags are rejected before CRC");
    require(picoos_stm32_frame_encode(&request, bytes.data(), encoded_size - 1U,
                                      &encoded_size) == PICOOS_STM32_CODEC_NO_SPACE,
            "short destination is rejected");

    std::array<std::uint8_t, 8> endian{};
    picoos_stm32_write_u16_le(endian.data(), 0xA1B2U);
    picoos_stm32_write_u32_le(endian.data() + 2U, 0xC3D4E5F6UL);
    require(picoos_stm32_read_u16_le(endian.data()) == 0xA1B2U,
            "u16 little-endian round trip");
    require(picoos_stm32_read_u32_le(endian.data() + 2U) == 0xC3D4E5F6UL,
            "u32 little-endian round trip");
}

void keyboard_tests() {
    picoos::stm32::KeyboardQueue queue;
    require(queue.transition(5U, true, 1U, 100U), "press accepted");
    require(!queue.transition(5U, true, 1U, 101U), "duplicate press suppressed");
    require(queue.transition(5U, false, 0U, 110U), "release accepted");
    require(queue.held(5U) == false && queue.size() == 2U,
            "held bitmap follows release");
    const auto press = queue.pop();
    const auto release = queue.pop();
    require(press.has_value() && press->sequence == 1U &&
                press->transition == picoos::stm32::KeyTransition::pressed,
            "press event is ordered");
    require(release.has_value() && release->sequence == 2U &&
                release->transition == picoos::stm32::KeyTransition::released,
            "release event is ordered");
    require(!queue.pop().has_value(), "empty queue reports no event");

    queue.reset();
    for (std::uint8_t key = 0U;
         key < static_cast<std::uint8_t>(picoos::stm32::key_queue_capacity + 1U);
         ++key) {
        require(queue.transition(key, true, 0U, key), "overflow fixture accepted");
    }
    const auto snapshot = queue.snapshot();
    require(snapshot.overflow_count == 1U &&
                snapshot.next_sequence == picoos::stm32::key_queue_capacity + 2U,
            "overflow is counted and next sequence retained");
    require(queue.size() == picoos::stm32::key_queue_capacity,
            "queue stays bounded");
    const auto oldest_retained = queue.pop();
    require(oldest_retained.has_value() && oldest_retained->sequence == 2U,
            "overflow drops oldest event while snapshot preserves truth");
    require(queue.held(0U) &&
                queue.held(static_cast<std::uint8_t>(picoos::stm32::key_queue_capacity)),
            "held snapshot includes dropped and newest presses");
}

void rtc_and_power_tests() {
    picoos::stm32::ControllerModel model;
    model.rtc().set(1'000U, 5'000U);
    require(model.rtc().read(7'500U).value_or(0U) == 1'002U,
            "RTC advances from monotonic time");
    require(model.rtc().read(4'000U).value_or(0U) == 1'000U,
            "backwards monotonic input cannot subtract wall time");

    model.power().set_backlights(200U, 80U);
    model.power().heartbeat(10U);
    model.power().poll(5'011U);
    require(model.power().state() == picoos::stm32::PowerState::running &&
                model.power().pico_powered(),
            "heartbeat loss does not reboot or remove Pico power");
    require(model.power().backlights().lcd == 0U &&
                model.power().diagnostics().heartbeat_timeout_count == 1U,
            "heartbeat loss forces backlights safe");

    picoos::stm32::PowerController reset_power;
    reset_power.set_backlights(90U, 40U);
    reset_power.heartbeat(100U);
    reset_power.controller_reset(true, 0xA5A5A5A5U);
    reset_power.set_backlights(70U, 30U);
    reset_power.poll(100'000U);
    require(reset_power.backlights().lcd == 70U &&
                reset_power.backlights().keyboard == 30U &&
                reset_power.diagnostics().heartbeat_timeout_count == 0U,
            "controller reset clears a stale pre-reset heartbeat lease");

    const auto token = model.power().prepare_soft_off(10'000U);
    require(token.has_value() && token.value() != 0U,
            "soft-off prepare returns nonzero token");
    require(!model.commit_soft_off(token.value() + 1U, 10'001U),
            "wrong token cannot remove power");
    require(model.power().state() == picoos::stm32::PowerState::prepared &&
                model.power().pico_powered(),
            "failed commit remains non-destructive");
    require(model.commit_soft_off(token.value(), 10'002U),
            "matching token commits soft-off");
    require(model.power().state() == picoos::stm32::PowerState::soft_off &&
                !model.power().pico_powered(),
            "soft-off removes Pico power");
    require(model.rtc().valid(), "soft-off retains RTC validity");
    require(model.power().wake_from_button() && model.power().pico_powered(),
            "button wakes and restores Pico power");
    require(model.rtc().read(12'000U).value_or(0U) == 1'007U,
            "RTC continues across soft-off");

    const auto expiring = model.power().prepare_soft_off(20'000U);
    require(expiring.has_value(), "second prepare accepted");
    model.power().poll(25'001U);
    require(model.power().state() == picoos::stm32::PowerState::running &&
                model.power().diagnostics().prepare_timeout_count == 1U,
            "uncommitted prepare expires safely");
    require(!model.commit_soft_off(expiring.value(), 25'002U),
            "expired token cannot be reused");

    model.force_hard_off(picoos::stm32::PowerReason::low_battery);
    require(model.power().state() == picoos::stm32::PowerState::hard_off &&
                !model.power().pico_powered() && !model.rtc().valid(),
            "true safety shutdown invalidates retained time");
}

void headphone_tests() {
    picoos::stm32::DebouncedHeadphone headphone;
    require(headphone.sample(false, 0U).has_value() && !headphone.inserted(),
            "initial headphone state is reported");
    require(!headphone.sample(true, 5U).has_value(), "first edge begins debounce");
    require(!headphone.sample(false, 10U).has_value(), "bounce restarts debounce");
    require(!headphone.sample(true, 15U).has_value(), "second edge begins debounce");
    require(!headphone.sample(true, 34U).has_value(), "state waits full debounce");
    const auto inserted = headphone.sample(true, 35U);
    require(inserted.has_value() && inserted.value() && headphone.inserted() &&
                headphone.edge_count() == 1U,
            "stable insertion emits exactly one edge");
}

void gpio_tests() {
    picoos::stm32::GpioBank gpio;
    require(!gpio.add({1U, 0U, false}),
            "GPIO descriptor requires an input or output capability");
    require(gpio.add({7U,
                      static_cast<std::uint8_t>(
                          picoos::stm32::gpio_capability_input |
                          picoos::stm32::gpio_capability_pull_up),
                      true}),
            "allowlisted input channel is accepted");
    require(gpio.add({9U, picoos::stm32::gpio_capability_output, false}),
            "allowlisted output channel is accepted");
    require(!gpio.add({9U, picoos::stm32::gpio_capability_output, false}),
            "duplicate logical channel is rejected");
    require(gpio.configure(7U, picoos::stm32::GpioDirection::input,
                           picoos::stm32::GpioPull::up),
            "input config respects allowlisted pull");
    require(!gpio.write(7U, false), "input channel rejects output writes");
    require(gpio.sample_input(7U, false) && gpio.sample_input(7U, true),
            "input sampling accepts state changes");
    const auto latched = gpio.edges(7U, picoos::stm32::gpio_edge_falling);
    require(latched.has_value() &&
                (latched.value() & picoos::stm32::gpio_edge_rising) != 0U &&
                (latched.value() & picoos::stm32::gpio_edge_falling) != 0U,
            "input edges latch until acknowledged");
    const auto remaining = gpio.edges(7U, picoos::stm32::gpio_edge_rising);
    require(remaining.has_value() &&
                remaining.value() == picoos::stm32::gpio_edge_rising,
            "edge acknowledgement clears only the requested mask");
    require(gpio.configure(9U, picoos::stm32::GpioDirection::output,
                           picoos::stm32::GpioPull::none) &&
                gpio.write(9U, true) && gpio.read(9U).value_or(false),
            "output channel config and atomic value update work");
    gpio.restore_safe();
    require(!gpio.read(7U).has_value() && !gpio.read(9U).has_value() &&
                gpio.find(7U)->value && !gpio.find(9U)->value,
            "safe restore disables channels and applies descriptor defaults");
}

void server_tests() {
    picoos::stm32::ControllerServer server;
    PicoOsStm32Frame request{};
    PicoOsStm32Frame response{};
    request.transaction = 7U;
    request.command = PICOOS_STM32_COMMAND_IDENTIFY;
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_OK,
            "identify request succeeds");
    require(response.command == request.command &&
                response.transaction == request.transaction &&
                response.flags == PICOOS_STM32_FRAME_RESPONSE &&
                response.payload_size == 14U &&
                response.payload[0] == PICOOS_STM32_STATUS_OK,
            "identify response preserves routing and status");
    const auto advertised = picoos_stm32_read_u32_le(response.payload + 6U);
    require((advertised & PICOOS_STM32_CAPABILITY_RTC) != 0U &&
                (advertised & PICOOS_STM32_CAPABILITY_PMU_TELEMETRY) != 0U &&
                (advertised & PICOOS_STM32_CAPABILITY_GPIO) == 0U,
            "identify advertises only implemented host capabilities");

    request = {};
    request.command = PICOOS_STM32_COMMAND_RTC_SET;
    request.transaction = 8U;
    request.payload_size = 8U;
    picoos_stm32_write_u64_le(request.payload, 55'000U);
    require(server.handle(request, 1'000U, response) == PICOOS_STM32_STATUS_OK,
            "RTC set succeeds");
    request = {};
    request.command = PICOOS_STM32_COMMAND_RTC_READ;
    request.transaction = 9U;
    require(server.handle(request, 4'500U, response) == PICOOS_STM32_STATUS_OK &&
                response.payload[1] == 1U &&
                picoos_stm32_read_u64_le(response.payload + 4U) == 55'003U,
            "RTC response carries retained epoch");

    require(server.model().keyboard().transition(3U, true, 2U, 77U),
            "server keyboard fixture accepted");
    request = {};
    request.command = PICOOS_STM32_COMMAND_KEY_NEXT;
    request.transaction = 10U;
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_OK &&
                response.payload_size == 13U && response.payload[1] == 1U &&
                picoos_stm32_read_u32_le(response.payload + 2U) == 1U &&
                response.payload[10] == 3U &&
                response.payload[11] ==
                    static_cast<std::uint8_t>(picoos::stm32::KeyTransition::pressed),
            "key-next response is exact and sequenced");

    request = {};
    request.command = PICOOS_STM32_COMMAND_KEY_SNAPSHOT;
    request.transaction = 11U;
    request.payload_size = 1U;
    request.payload[0] = 0U;
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_OK &&
                response.payload[3] == 10U && (response.payload[12] & 0x08U) != 0U,
            "held-key snapshot page carries current physical truth");
    request.payload[0] = 2U;
    require(server.handle(request, 0U, response) ==
                PICOOS_STM32_STATUS_INVALID_ARGUMENT &&
                response.flags ==
                    (PICOOS_STM32_FRAME_RESPONSE | PICOOS_STM32_FRAME_ERROR),
            "invalid snapshot page produces bounded error response");

    request = {};
    request.command = PICOOS_STM32_COMMAND_POWER_PREPARE;
    request.transaction = 12U;
    require(server.handle(request, 10'000U, response) == PICOOS_STM32_STATUS_OK &&
                response.payload_size == 7U,
            "power prepare returns token and expiry");
    const std::uint32_t token = picoos_stm32_read_u32_le(response.payload + 1U);
    request = {};
    request.command = PICOOS_STM32_COMMAND_POWER_COMMIT;
    request.transaction = 13U;
    request.payload_size = 4U;
    picoos_stm32_write_u32_le(request.payload, token ^ 1U);
    require(server.handle(request, 10'001U, response) ==
                PICOOS_STM32_STATUS_STALE_TOKEN &&
                server.model().power().pico_powered(),
            "server rejects wrong commit without removing power");
    picoos_stm32_write_u32_le(request.payload, token);
    require(server.handle(request, 10'002U, response) == PICOOS_STM32_STATUS_OK &&
                !server.model().power().pico_powered() &&
                server.model().rtc().valid(),
            "server commits soft-off while retaining RTC");

    request = {};
    request.command = PICOOS_STM32_COMMAND_TELEMETRY_READ;
    request.transaction = 14U;
    request.payload_size = 1U;
    require(server.handle(request, 0U, response) ==
                PICOOS_STM32_STATUS_INVALID_STATE,
            "telemetry fails honestly before the first PMU sample");
    picoos::stm32::PmuSample sample{};
    sample.validity = picoos::stm32::pmu_valid_battery_percent |
                      picoos::stm32::pmu_valid_battery_voltage |
                      picoos::stm32::pmu_valid_vbus_voltage |
                      picoos::stm32::pmu_valid_system_voltage |
                      picoos::stm32::pmu_valid_battery_current;
    sample.state_flags = picoos::stm32::pmu_state_battery_present |
                         picoos::stm32::pmu_state_vbus_present |
                         picoos::stm32::pmu_state_charging;
    sample.battery_percent = 73U;
    sample.charger_state = picoos::stm32::ChargerState::constant_current;
    sample.battery_millivolts = 3'912U;
    sample.vbus_millivolts = 5'041U;
    sample.system_millivolts = 4'203U;
    sample.battery_milliamps = -321;
    sample.fault_flags = 0x11223344UL;
    sample.last_irq_flags = 0x55667788UL;
    sample.warning_threshold_percent = 5U;
    sample.shutdown_threshold_percent = 1U;
    server.model().telemetry().update(sample, 12'345U);
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_OK &&
                response.payload_size == 21U && response.payload[1] == 0U &&
                picoos_stm32_read_u32_le(response.payload + 4U) == 1U &&
                picoos_stm32_read_u32_le(response.payload + 8U) == 12'345U &&
                response.payload[15] == 73U &&
                picoos_stm32_read_u16_le(response.payload + 17U) == 3'912U,
            "telemetry page zero is coherent and bounded");
    request.payload[0] = 1U;
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_OK &&
                response.payload_size == 22U && response.payload[1] == 1U &&
                picoos_stm32_read_u32_le(response.payload + 4U) == 1U &&
                picoos_stm32_read_u16_le(response.payload + 8U) == 4'203U &&
                static_cast<std::int16_t>(
                    picoos_stm32_read_u16_le(response.payload + 10U)) == -321 &&
                picoos_stm32_read_u32_le(response.payload + 12U) == 0x11223344UL &&
                picoos_stm32_read_u32_le(response.payload + 16U) == 0x55667788UL,
            "telemetry page one carries signed current and PMU causes");
    request.payload[0] = 2U;
    require(server.handle(request, 0U, response) ==
                PICOOS_STM32_STATUS_INVALID_ARGUMENT,
            "telemetry page bounds are enforced");

    request = {};
    request.command = PICOOS_STM32_COMMAND_GPIO_DESCRIBE;
    request.payload_size = 1U;
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_UNSUPPORTED,
            "GPIO stays unsupported until a physical allowlist is installed");
    require(server.model().gpio().add(
                {42U,
                 static_cast<std::uint8_t>(picoos::stm32::gpio_capability_input |
                                           picoos::stm32::gpio_capability_pull_up),
                 false}),
            "server GPIO fixture installs a logical channel");
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_OK &&
                response.payload[2] == 1U && response.payload[3] == 42U,
            "GPIO description exposes logical identity without STM32 pin names");
    request = {};
    request.command = PICOOS_STM32_COMMAND_GPIO_CONFIGURE;
    request.payload_size = 3U;
    request.payload[0] = 42U;
    request.payload[1] = static_cast<std::uint8_t>(
        picoos::stm32::GpioDirection::input);
    request.payload[2] = static_cast<std::uint8_t>(picoos::stm32::GpioPull::up);
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_OK,
            "GPIO configure validates an allowlisted direction and pull");
    require(server.model().gpio().sample_input(42U, true),
            "server GPIO input fixture records a rising edge");
    request = {};
    request.command = PICOOS_STM32_COMMAND_GPIO_EDGES;
    request.payload_size = 2U;
    request.payload[0] = 42U;
    request.payload[1] = picoos::stm32::gpio_edge_rising;
    require(server.handle(request, 0U, response) == PICOOS_STM32_STATUS_OK &&
                response.payload[2] == picoos::stm32::gpio_edge_rising,
            "GPIO edge read acknowledges the requested latch");
    request.command = 0xFFU;
    request.payload_size = 0U;
    require(server.handle(request, 0U, response) ==
                PICOOS_STM32_STATUS_INVALID_COMMAND,
            "unknown command fails closed");
    request = {};
    request.command = PICOOS_STM32_COMMAND_STATUS;
    request.flags = PICOOS_STM32_FRAME_RESPONSE;
    require(server.handle(request, 0U, response) ==
                PICOOS_STM32_STATUS_INVALID_ARGUMENT,
            "response-shaped input cannot be treated as a request");
}

void transport_tests() {
    picoos::stm32::TransportEndpoint invalid_sync_endpoint;
    PicoOsStm32Frame invalid_sync{};
    invalid_sync.command = PICOOS_STM32_COMMAND_SESSION_SYNC;
    invalid_sync.transaction = 0U;
    invalid_sync.payload_size = 4U;
    std::array<std::uint8_t, PICOOS_STM32_FRAME_MAX_SIZE> invalid_sync_bytes{};
    std::size_t invalid_sync_size{};
    require(picoos_stm32_frame_encode(
                &invalid_sync, invalid_sync_bytes.data(),
                invalid_sync_bytes.size(), &invalid_sync_size) ==
                PICOOS_STM32_CODEC_OK &&
                invalid_sync_endpoint.receive(invalid_sync_bytes.data(),
                                              invalid_sync_size, 0U) ==
                    PICOOS_STM32_CODEC_OK,
            "zero-nonce session-sync fixture reaches the endpoint");
    PicoOsStm32Frame invalid_sync_response{};
    require(picoos_stm32_frame_decode(
                invalid_sync_endpoint.response_data(),
                invalid_sync_endpoint.response_size(), &invalid_sync_response) ==
                PICOOS_STM32_CODEC_OK &&
                invalid_sync_response.payload[0] ==
                    PICOOS_STM32_STATUS_INVALID_ARGUMENT &&
                invalid_sync_endpoint.diagnostics().session_resynchronizations ==
                    0U,
            "zero session nonce cannot clear the replay window");

    picoos::stm32::TransportEndpoint endpoint;
    PicoOsStm32Frame request{};
    request.command = PICOOS_STM32_COMMAND_POWER_PREPARE;
    request.transaction = 100U;
    std::array<std::uint8_t, PICOOS_STM32_FRAME_MAX_SIZE> bytes{};
    std::size_t size{};
    require(picoos_stm32_frame_encode(&request, bytes.data(), bytes.size(), &size) ==
                PICOOS_STM32_CODEC_OK,
            "transport fixture encodes");
    require(endpoint.receive(bytes.data(), size, 1'000U) ==
                PICOOS_STM32_CODEC_OK,
            "transport accepts a valid request");
    PicoOsStm32Frame response{};
    require(picoos_stm32_frame_decode(endpoint.response_data(),
                                      endpoint.response_size(), &response) ==
                PICOOS_STM32_CODEC_OK &&
                response.payload[0] == PICOOS_STM32_STATUS_OK,
            "transport emits a valid server response");
    const auto token = picoos_stm32_read_u32_le(response.payload + 1U);
    const std::array<std::uint8_t, PICOOS_STM32_FRAME_MAX_SIZE> first_response = [&] {
        std::array<std::uint8_t, PICOOS_STM32_FRAME_MAX_SIZE> copy{};
        std::copy_n(endpoint.response_data(), endpoint.response_size(), copy.begin());
        return copy;
    }();
    const auto first_response_size = endpoint.response_size();
    require(endpoint.receive(bytes.data(), size, 1'100U) ==
                PICOOS_STM32_CODEC_OK &&
                endpoint.diagnostics().duplicate_transactions == 1U &&
                endpoint.response_size() == first_response_size &&
                std::memcmp(endpoint.response_data(), first_response.data(),
                            first_response_size) == 0,
            "exact duplicate transaction replays without executing twice");

    request.command = PICOOS_STM32_COMMAND_STATUS;
    require(picoos_stm32_frame_encode(&request, bytes.data(), bytes.size(), &size) ==
                PICOOS_STM32_CODEC_OK &&
                endpoint.receive(bytes.data(), size, 1'200U) ==
                    PICOOS_STM32_CODEC_OK &&
                picoos_stm32_frame_decode(endpoint.response_data(),
                                           endpoint.response_size(), &response) ==
                    PICOOS_STM32_CODEC_OK &&
                response.payload[0] == PICOOS_STM32_STATUS_INVALID_ARGUMENT &&
                endpoint.diagnostics().reused_transaction_ids == 1U,
            "transaction ID reuse with different content is rejected");

    request.command = PICOOS_STM32_COMMAND_POWER_PREPARE;
    require(picoos_stm32_frame_encode(&request, bytes.data(), bytes.size(), &size) ==
                PICOOS_STM32_CODEC_OK &&
                endpoint.receive(bytes.data(), size, 1'210U) == PICOOS_STM32_CODEC_OK &&
                endpoint.response_size() == first_response_size &&
                std::memcmp(endpoint.response_data(), first_response.data(), first_response_size) == 0,
            "rejected transaction reuse cannot poison the original replay response");

    request = {};
    request.command = PICOOS_STM32_COMMAND_POWER_COMMIT;
    request.transaction = 101U;
    request.payload_size = 4U;
    picoos_stm32_write_u32_le(request.payload, token);
    require(picoos_stm32_frame_encode(&request, bytes.data(), bytes.size(), &size) ==
                PICOOS_STM32_CODEC_OK,
            "commit fixture encodes");
    endpoint.note_bus_recovery();
    require(endpoint.receive(bytes.data(), size, 1'300U) ==
                PICOOS_STM32_CODEC_OK &&
                !endpoint.server().model().power().pico_powered() &&
                endpoint.diagnostics().bus_recoveries == 1U,
            "I2C recovery clears replay state without losing prepared power state");

    picoos::stm32::TransportEndpoint reset_controller;
    request.transaction = 102U;
    require(picoos_stm32_frame_encode(&request, bytes.data(), bytes.size(), &size) ==
                PICOOS_STM32_CODEC_OK &&
                reset_controller.receive(bytes.data(), size, 1'301U) ==
                    PICOOS_STM32_CODEC_OK &&
                picoos_stm32_frame_decode(reset_controller.response_data(),
                                           reset_controller.response_size(),
                                           &response) == PICOOS_STM32_CODEC_OK &&
                response.payload[0] == PICOOS_STM32_STATUS_STALE_TOKEN &&
                reset_controller.server().model().power().pico_powered(),
            "controller reset makes old commit tokens stale and non-destructive");

    bytes[size - 1U] ^= 0x80U;
    require(reset_controller.receive(bytes.data(), size, 1'400U) ==
                PICOOS_STM32_CODEC_BAD_CRC &&
                picoos_stm32_frame_decode(reset_controller.response_data(),
                                           reset_controller.response_size(),
                                           &response) == PICOOS_STM32_CODEC_OK &&
                response.payload[0] == PICOOS_STM32_STATUS_INTEGRITY &&
                reset_controller.diagnostics().malformed_frames == 1U,
            "corrupt transport frame produces a bounded integrity response");

    bytes[size - 1U] ^= 0x80U;
    require(reset_controller.receive(bytes.data(), size, 1'410U) == PICOOS_STM32_CODEC_OK &&
                picoos_stm32_frame_decode(reset_controller.response_data(),
                    reset_controller.response_size(), &response) == PICOOS_STM32_CODEC_OK &&
                response.payload[0] == PICOOS_STM32_STATUS_STALE_TOKEN,
            "CRC failure cannot overwrite the cached response for a valid retry");

    picoos::stm32::TransportEndpoint truncation_endpoint;
    for (std::size_t truncated = 0U; truncated < size; ++truncated) {
        require(truncation_endpoint.receive(bytes.data(), truncated, 0U) !=
                    PICOOS_STM32_CODEC_OK &&
                    truncation_endpoint.response_size() <=
                        PICOOS_STM32_FRAME_MAX_SIZE &&
                    picoos_stm32_frame_decode(truncation_endpoint.response_data(),
                                               truncation_endpoint.response_size(),
                                               &response) ==
                        PICOOS_STM32_CODEC_OK,
                "every truncated transport length fails with a valid bounded response");
    }
}

void client_tests() {
    LoopbackTransport lost_sync{};
    lost_sync.lose_first_response = true;
    picoos::stm32::ControllerClient lost_sync_client(
        {&lost_sync, loopback_exchange});
    require(lost_sync_client.synchronize(0x01020304U) ==
                picoos::stm32::ClientResult::ok &&
                lost_sync_client.diagnostics().retries == 1U &&
                lost_sync.endpoint.diagnostics().session_resynchronizations == 2U,
            "lost session-sync response safely retries the identical nonce");

    LoopbackTransport loopback{};
    picoos::stm32::ControllerClient client(
        {&loopback, loopback_exchange});
    PicoOsStm32Frame response{};
    PicoOsStm32Status remote_status{};
    require(client.transact(PICOOS_STM32_COMMAND_IDENTIFY, nullptr, 0U, response,
                            remote_status) ==
                picoos::stm32::ClientResult::session_required,
            "RP client refuses ordinary commands before session synchronization");
    require(client.synchronize(0x11223344U) ==
                picoos::stm32::ClientResult::ok &&
                loopback.endpoint.diagnostics().session_resynchronizations == 1U,
            "RP client establishes an explicit controller session");
    loopback.lose_first_response = true;
    require(client.transact(PICOOS_STM32_COMMAND_IDENTIFY, nullptr, 0U, response,
                            remote_status) == picoos::stm32::ClientResult::ok &&
                remote_status == PICOOS_STM32_STATUS_OK &&
                response.payload[1] == PICOOS_STM32_PROTOCOL_MINOR,
            "RP client validates a fixed-size padded response");
    require(client.diagnostics().retries == 1U &&
                client.diagnostics().io_errors == 1U &&
                client.diagnostics().session_synchronizations == 1U &&
                loopback.endpoint.diagnostics().duplicate_transactions == 1U,
            "lost response retry reuses the exact transaction idempotently");

    const std::uint8_t page = 0U;
    require(client.transact(PICOOS_STM32_COMMAND_TELEMETRY_READ, &page, 1U,
                            response, remote_status) ==
                picoos::stm32::ClientResult::remote_error &&
                remote_status == PICOOS_STM32_STATUS_INVALID_STATE &&
                client.diagnostics().remote_errors == 1U,
            "RP client preserves an explicit remote status");
    require(client.transact(PICOOS_STM32_COMMAND_STATUS, nullptr,
                            static_cast<std::uint8_t>(
                                PICOOS_STM32_PAYLOAD_MAX_SIZE + 1U),
                            response, remote_status) ==
                picoos::stm32::ClientResult::invalid_argument,
            "RP client rejects oversized payloads before I2C");

    picoos::stm32::ControllerClient restarted_client(
        {&loopback, loopback_exchange});
    require(restarted_client.synchronize(0x55667788U) ==
                picoos::stm32::ClientResult::ok &&
                loopback.endpoint.diagnostics().session_resynchronizations == 2U,
            "restarted RP explicitly clears the controller replay window");
    require(restarted_client.transact(PICOOS_STM32_COMMAND_STATUS, nullptr, 0U,
                                      response, remote_status) ==
                picoos::stm32::ClientResult::ok &&
                remote_status == PICOOS_STM32_STATUS_OK,
            "first transaction ID after RP restart may safely reuse one");
}

void shared_self_test_tests() {
    const auto report = picoos::stm32::run_self_test();
    require(report.failed == 0U &&
                report.passed == picoos::stm32::self_test_all &&
                report.duplicate_transactions == 1U &&
                report.queue_overflows == 1U,
            "shared STM32 runtime self-test passes all fixed-memory checks");
}

void backlight_pwm_tests() {
    using namespace picoos::stm32;
    require(backlight_pwm_duty(0U) == 0U &&
                backlight_pwm_duty(1U) == 1U &&
                backlight_pwm_duty(128U) == 120U &&
                backlight_pwm_duty(255U) == 240U,
            "normalized brightness maps to stock-safe PWM endpoints");
    for (std::uint32_t level = 1U; level <= 255U; ++level) {
        const auto duty = backlight_pwm_duty(static_cast<std::uint8_t>(level));
        require(duty != 0U && duty <= 240U &&
                    duty >= backlight_pwm_duty(static_cast<std::uint8_t>(level - 1U)),
                "all nonzero brightness levels are bounded and monotonic");
    }
    struct Pwm {
        std::array<std::uint8_t, 2> duty{};
        std::array<unsigned, 2> calls{};
        bool fail_lcd{};
        bool fail_keyboard{};
    } pwm;
    const auto write = +[](void* context, BacklightChannel channel,
                           std::uint8_t duty) -> bool {
        auto& state = *static_cast<Pwm*>(context);
        const auto index = channel == BacklightChannel::lcd ? 0U : 1U;
        ++state.calls[index];
        if (index == 0U ? state.fail_lcd : state.fail_keyboard) return false;
        state.duty[index] = duty;
        return true;
    };
    require(!write_backlight_pair(&pwm, nullptr, {255U, 255U}) &&
                pwm.calls[0] == 0U && pwm.calls[1] == 0U,
            "missing PWM backend cannot acknowledge an output");
    require(write_backlight_pair(&pwm, write, {255U, 128U}) &&
                pwm.duty[0] == 240U && pwm.duty[1] == 120U,
            "LCD and keyboard retain independent brightness");
    pwm.fail_lcd = true;
    require(!write_backlight_pair(&pwm, write, {}) &&
                pwm.duty[0] == 240U && pwm.duty[1] == 0U &&
                pwm.calls[0] == 2U && pwm.calls[1] == 2U,
            "LCD failure still attempts keyboard off and reports incomplete pair");
    pwm.fail_lcd = false;
    require(write_backlight_pair(&pwm, write, {}) &&
                pwm.duty[0] == 0U && pwm.duty[1] == 0U,
            "failed pair remains safe to retry");
    pwm.fail_keyboard = true;
    require(!write_backlight_pair(&pwm, write, {64U, 32U}) &&
                pwm.duty[0] == 60U && pwm.duty[1] == 0U,
            "keyboard failure cannot acknowledge the complete pair");
}

void hardware_adapter_tests() {
    using namespace picoos::stm32;

    ControllerModel invalid_model;
    HardwareBindings invalid_bindings{};
    invalid_bindings.capabilities = hardware_capability_keyboard;
    invalid_bindings.milliseconds = fake_milliseconds;
    ControllerHardwareAdapter invalid_adapter(invalid_model, invalid_bindings);
    require(!invalid_adapter.valid(),
            "adapter rejects advertised hardware without its callback");

    FakeHardware inert_hardware{};
    ControllerModel inert_model;
    HardwareBindings inert_bindings{};
    inert_bindings.context = &inert_hardware;
    inert_bindings.milliseconds = fake_milliseconds;
    ControllerHardwareAdapter inert_adapter(inert_model, inert_bindings);
    require(inert_adapter.bootstrap({0U, 0U, 1U, true, false}),
            "inert adapter bootstraps with every output permission disabled");
    const auto inert_token = inert_model.power().prepare_soft_off(1U);
    require(inert_token.has_value() &&
                inert_model.commit_soft_off(inert_token.value(), 2U) &&
                inert_adapter.poll() && inert_hardware.call_count == 0U &&
                inert_adapter.diagnostics().blocked_outputs >= 2U,
            "default adapter policy cannot touch backlights, Pico power, or sleep");

    FakeHardware hardware{};
    hardware.now_milliseconds = 1'000U;
    hardware.keys[7U] = true;
    hardware.headphone = true;
    hardware.pmu.validity = pmu_valid_battery_percent;
    hardware.pmu.battery_percent = 61U;
    ControllerModel model;
    const HardwarePolicy enabled{true, true, true, true, true};
    ControllerHardwareAdapter adapter(model, fake_bindings(hardware), enabled);
    require(adapter.valid() &&
                adapter.bootstrap({hardware.now_milliseconds, 1'700'000'000ULL,
                                   0x12345678U, true, true}) &&
                adapter.poll(),
            "enabled fake adapter boots and samples its hardware boundary");
    require(model.keyboard().held(7U) && model.keyboard().size() == 1U &&
                adapter.diagnostics().held_state_repairs == 1U,
            "first matrix scan repairs a key held across controller reset");
    require(model.headphone().initialized() && model.headphone().inserted() &&
                model.telemetry().initialized() &&
                model.telemetry().snapshot().sample.battery_percent == 61U,
            "adapter imports headphone and coherent PMU inputs");
    const auto telemetry_generation = model.telemetry().snapshot().generation;
    const auto input_failures = adapter.diagnostics().input_failures;
    hardware.pmu.battery_percent = 10U;
    hardware.headphone = false;
    hardware.fail_pmu_reads = 1U;
    hardware.fail_headphone_reads = 1U;
    hardware.now_milliseconds += 1U;
    require(adapter.poll() &&
                model.telemetry().snapshot().generation == telemetry_generation &&
                model.telemetry().snapshot().sample.battery_percent == 61U &&
                model.headphone().inserted() &&
                adapter.diagnostics().input_failures == input_failures + 2U,
            "failed PMU/headphone reads preserve the last coherent inputs");
    require(model.rtc().read(hardware.now_milliseconds).value_or(0U) ==
                1'700'000'000ULL &&
                adapter.diagnostics().rtc_writes == 0U,
            "boot restores retained RTC state without rewriting it");

    model.power().set_backlights(180U, 70U);
    hardware.now_milliseconds += 1U;
    require(adapter.poll() && hardware.backlights.lcd == 180U &&
                hardware.backlights.keyboard == 70U,
            "adapter applies explicit backlight output");
    model.rtc().set(1'800'000'000ULL, hardware.now_milliseconds);
    hardware.now_milliseconds += 1'000U;
    require(adapter.poll() && hardware.rtc_valid &&
                hardware.rtc_epoch == 1'800'000'001ULL,
            "adapter writes an explicitly changed RTC value once");

    const auto token = model.power().prepare_soft_off(hardware.now_milliseconds);
    require(token.has_value() &&
                model.commit_soft_off(token.value(), hardware.now_milliseconds + 1U),
            "power transition fixture commits soft-off");
    hardware.call_count = 0U;
    hardware.fail_backlight_writes = 1U;
    hardware.fail_pico_power_writes = 1U;
    hardware.now_milliseconds += 2U;
    require(adapter.poll() && hardware.call_count == 0U &&
                hardware.pico_powered,
            "failed fail-dark output blocks Pico power removal and Stop entry");
    hardware.now_milliseconds += 1U;
    require(adapter.poll() && hardware.call_count == 1U &&
                hardware.calls[0] == HardwareCall::backlights &&
                hardware.pico_powered,
            "failed Pico power output blocks Stop entry after fail-dark succeeds");
    hardware.now_milliseconds += 1U;
    require(adapter.poll() && hardware.call_count == 3U &&
                hardware.calls[0] == HardwareCall::backlights &&
                hardware.calls[1] == HardwareCall::pico_power &&
                hardware.calls[2] == HardwareCall::stop &&
                !hardware.pico_powered &&
                adapter.diagnostics().output_failures >= 2U,
            "soft-off retries in fail-dark, Pico-power, then Stop order");
    require(adapter.wake_from_button(), "button wake leaves modeled soft-off");
    hardware.call_count = 0U;
    hardware.now_milliseconds += 1U;
    require(adapter.poll() && hardware.call_count == 1U &&
                hardware.calls[0] == HardwareCall::pico_power &&
                hardware.pico_powered,
            "wake restores Pico power without inventing a backlight level");

    FakeHardware interrupted_hardware{};
    interrupted_hardware.now_milliseconds = 20'000U;
    ControllerModel interrupted_model;
    ControllerHardwareAdapter interrupted_adapter(
        interrupted_model, fake_bindings(interrupted_hardware), enabled);
    require(interrupted_adapter.bootstrap(
                {interrupted_hardware.now_milliseconds, 1'900'000'000ULL,
                 0xABCDEF01U, true, true}) &&
                interrupted_adapter.poll(),
            "interrupted-stop fixture initializes the hardware boundary");
    const auto interrupted_token = interrupted_model.power().prepare_soft_off(
        interrupted_hardware.now_milliseconds);
    require(interrupted_token.has_value() &&
                interrupted_model.commit_soft_off(
                    interrupted_token.value(),
                    interrupted_hardware.now_milliseconds + 1U),
            "interrupted-stop fixture commits protected soft-off");
    interrupted_hardware.fail_stop_entries = 1U;
    interrupted_hardware.call_count = 0U;
    interrupted_hardware.now_milliseconds += 2U;
    require(interrupted_adapter.poll() &&
                !interrupted_hardware.pico_powered &&
                interrupted_model.power().state() == PowerState::soft_off &&
                interrupted_hardware.call_count == 1U &&
                interrupted_hardware.calls[0] == HardwareCall::pico_power,
            "failed Stop leaves observed Pico-off state available for recovery");
    const auto interrupted_rtc = interrupted_model.rtc().read(
        interrupted_hardware.now_milliseconds);
    require(interrupted_rtc.has_value() &&
                interrupted_adapter.bootstrap(
                    {interrupted_hardware.now_milliseconds,
                     interrupted_rtc.value(), 0xABCDEF02U, false, true}),
            "controller reset imports Pico-off and retained-RTC truth");
    interrupted_hardware.call_count = 0U;
    interrupted_hardware.now_milliseconds += 1U;
    require(interrupted_adapter.poll() &&
                interrupted_hardware.call_count == 2U &&
                interrupted_hardware.calls[0] == HardwareCall::backlights &&
                interrupted_hardware.calls[1] == HardwareCall::stop,
            "reset between Pico-off and Stop resumes fail-dark Stop without toggling Pico power");

    require(model.gpio().add({9U, gpio_capability_output, false}) &&
                model.gpio().configure(9U, GpioDirection::output, GpioPull::none) &&
                model.gpio().write(9U, true),
            "reset fixture configures an allowlisted output");
    const auto stale_token = model.power().prepare_soft_off(hardware.now_milliseconds);
    require(stale_token.has_value(), "reset fixture obtains a prepare token");
    const auto retained = model.rtc().read(hardware.now_milliseconds);
    hardware.keys[7U] = true;
    require(retained.has_value() &&
                adapter.bootstrap({hardware.now_milliseconds, retained.value(),
                                   0x87654321U, true, true}) &&
                !model.commit_soft_off(stale_token.value(),
                                       hardware.now_milliseconds) &&
                model.power().pico_powered() &&
                model.gpio().find(9U) != nullptr &&
                !model.gpio().find(9U)->configured &&
                !model.headphone().initialized() &&
                !model.telemetry().initialized(),
            "controller reset makes a prepared token stale and restores GPIO safe state");
    require(adapter.poll() && model.keyboard().held(7U) &&
                adapter.diagnostics().held_state_repairs == 2U &&
                model.headphone().initialized() && !model.headphone().inserted() &&
                model.telemetry().initialized() &&
                model.telemetry().snapshot().sample.battery_percent == 10U,
            "post-reset scan reconstructs held keys and refreshes volatile inputs");
    const auto new_token = model.power().prepare_soft_off(hardware.now_milliseconds);
    require(new_token.has_value() && new_token.value() != stale_token.value(),
            "reset nonce prevents a stale token matching a new prepare cycle");

    require(model.power().cancel_soft_off(),
            "hard-off fixture cancels the outstanding prepare");
    model.force_hard_off(PowerReason::low_battery);
    hardware.call_count = 0U;
    hardware.now_milliseconds += 1U;
    require(adapter.poll() && hardware.call_count == 3U &&
                hardware.calls[0] == HardwareCall::rtc &&
                hardware.calls[1] == HardwareCall::pico_power &&
                hardware.calls[2] == HardwareCall::hard_shutdown &&
                !hardware.rtc_valid,
            "hard-off invalidates RTC and removes power before PMU shutdown");
    hardware.pico_powered = true;
    hardware.now_milliseconds += 1U;
    require(adapter.bootstrap(
                {hardware.now_milliseconds, 0U, 0x87654322U, true, false}) &&
                model.power().state() == PowerState::running &&
                model.power().pico_powered() && !model.rtc().valid(),
            "restart after true power loss returns running with invalid wall time");
}

void diagnostic_runtime_tests() {
    using namespace picoos::stm32;

    FakeHardware hardware{};
    hardware.now_milliseconds = 30'000U;
    hardware.keys[4U] = true;
    hardware.headphone = true;
    hardware.pmu.validity = pmu_valid_battery_percent;
    hardware.pmu.battery_percent = 88U;
    DiagnosticRuntime runtime(fake_bindings(hardware));
    require(runtime.bootstrap({hardware.now_milliseconds, 2'000'000'000ULL,
                               0xCAFEBABEU, true, true}) &&
                runtime.poll() && hardware.call_count == 0U,
            "diagnostic runtime samples inputs but has no physical-output path");

    auto exchange = [&](PicoOsStm32Frame request) {
        std::array<std::uint8_t, PICOOS_STM32_FRAME_MAX_SIZE> bytes{};
        std::size_t size{};
        require(picoos_stm32_frame_encode(&request, bytes.data(), bytes.size(),
                                          &size) == PICOOS_STM32_CODEC_OK &&
                    runtime.receive(bytes.data(), size,
                                    hardware.now_milliseconds) ==
                        PICOOS_STM32_CODEC_OK,
                "diagnostic request reaches the restricted endpoint");
        PicoOsStm32Frame response{};
        require(picoos_stm32_frame_decode(runtime.response_data(),
                                          runtime.response_size(), &response) ==
                    PICOOS_STM32_CODEC_OK,
                "diagnostic endpoint emits a bounded response");
        return response;
    };

    PicoOsStm32Frame request{};
    request.command = PICOOS_STM32_COMMAND_SESSION_SYNC;
    request.transaction = 0U;
    request.payload_size = 4U;
    picoos_stm32_write_u32_le(request.payload, 0x1234ABCDU);
    auto response = exchange(request);
    require(response.payload[0] == PICOOS_STM32_STATUS_OK,
            "diagnostic runtime accepts harmless session synchronization");

    request = {};
    request.command = PICOOS_STM32_COMMAND_IDENTIFY;
    request.transaction = 1U;
    response = exchange(request);
    require(response.payload[0] == PICOOS_STM32_STATUS_OK &&
                picoos_stm32_read_u32_le(response.payload + 6U) ==
                    ControllerServer::diagnostic_capabilities,
            "diagnostic identity advertises only key and diagnostic reads");

    request = {};
    request.command = PICOOS_STM32_COMMAND_KEY_NEXT;
    request.transaction = 2U;
    response = exchange(request);
    require(response.payload[0] == PICOOS_STM32_STATUS_OK &&
                response.payload[1] == 1U && response.payload[10] == 4U,
            "diagnostic runtime exposes observed key transitions");

    const std::array<std::uint8_t, 5U> forbidden{
        PICOOS_STM32_COMMAND_RTC_SET,
        PICOOS_STM32_COMMAND_POWER_PREPARE,
        PICOOS_STM32_COMMAND_BACKLIGHT_SET,
        PICOOS_STM32_COMMAND_TELEMETRY_READ,
        PICOOS_STM32_COMMAND_GPIO_CONFIGURE,
    };
    std::uint16_t transaction = 3U;
    for (const auto command : forbidden) {
        request = {};
        request.command = command;
        request.transaction = transaction++;
        response = exchange(request);
        require(response.payload[0] == PICOOS_STM32_STATUS_UNSUPPORTED &&
                    (response.flags & PICOOS_STM32_FRAME_ERROR) != 0U &&
                    hardware.call_count == 0U,
                "diagnostic runtime rejects every state-changing service group");
    }
}

}  // namespace

int main() {
    protocol_tests();
    keyboard_tests();
    rtc_and_power_tests();
    headphone_tests();
    gpio_tests();
    server_tests();
    transport_tests();
    client_tests();
    shared_self_test_tests();
    backlight_pwm_tests();
    hardware_adapter_tests();
    diagnostic_runtime_tests();
    std::cout << "STM32 controller protocol/model tests passed\n";
    return 0;
}
