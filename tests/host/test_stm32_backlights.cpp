#include "backlights.hpp"
#include <picoos/stm32/hardware.hpp>
#include <picoos/stm32/server.hpp>
#include <cstdlib>
#include <iostream>

namespace {
std::uint64_t now_milliseconds{};
void require(bool value, const char* message) {
    if (!value) { std::cerr << message << '\n'; std::exit(EXIT_FAILURE); }
}
}

int main() {
    using picoos::stm32::PicoCalcBacklights;
    PicoCalcBacklights disabled;
    require(!disabled.write({255U, 255U}) && fake_writes == 0U,
            "default construction/write must not touch hardware");
    require(!PicoCalcBacklights::write_callback(nullptr, {}), "null callback context rejected");

    PicoCalcBacklights enabled(true);
    timerObj_t foreign{};
    HardwareTimer_Handle[1] = &foreign;
    require(!enabled.write({255U, 255U}) && fake_writes == 0U,
            "occupied timer must be rejected before either output is touched");
    HardwareTimer_Handle[1] = nullptr;
    fake_bad_mapping = true;
    require(!enabled.write({255U, 255U}) && fake_writes == 0U,
            "incompatible variant mapping must not touch hardware");
    fake_bad_mapping = false;

    require(enabled.write({255U, 128U}), "independent PWM write succeeds");
    require(fake_tim1.ARR == 7199U && fake_tim3.ARR == 7199U &&
                fake_tim1.CCR1 == 6776U && fake_tim3.CCR3 == 3388U &&
                fake_pin_af[PA_8] && fake_pin_af[PC_8],
            "real driver configures 10 kHz and correct channels/duties");
    require(enabled.write({0U, 255U}) && !fake_pin_af[PA_8] &&
                fake_pin_low[PA_8] && fake_tim1.CR1 == 0U && fake_pin_af[PC_8],
            "LCD off is static low with stopped timer, keyboard stays lit");
    require(enabled.write({255U, 0U}) && fake_pin_af[PA_8] &&
                !fake_pin_af[PC_8] && fake_pin_low[PC_8] && fake_tim3.CR1 == 0U,
            "LCD restarts and keyboard independently turns off");
    fake_fail_resume[0] = true;
    require(!enabled.write({255U, 128U}) && !fake_pin_af[PA_8] &&
                fake_pin_low[PA_8] && fake_pin_af[PC_8],
            "failed LCD timer is forced low and does not skip keyboard update");
    fake_fail_resume[0] = false;
    require(enabled.write({255U, 128U}), "timer fault remains retryable");

    // Exercise the real server -> model -> permissioned boundary -> board
    // driver route, with only the electrical peripheral calls substituted.
    using namespace picoos::stm32;
    ControllerServer server;
    HardwareBindings bindings{};
    bindings.context = &enabled;
    bindings.capabilities = hardware_capability_backlights;
    bindings.milliseconds = +[](void*, std::uint64_t& value) {
        value = now_milliseconds; return true;
    };
    bindings.write_backlights = PicoCalcBacklights::write_callback;
    ControllerHardwareAdapter blocked(server.model(), bindings);
    const auto writes_before = fake_writes;
    require(blocked.bootstrap({}) && blocked.poll() && fake_writes == writes_before,
            "outer default-deny policy blocks even an opted-in board driver");
    HardwarePolicy policy{};
    policy.allow_backlights = true;
    ControllerHardwareAdapter adapter(server.model(), bindings, policy);
    require(adapter.bootstrap({}) && adapter.poll(), "board route initializes off");
    PicoOsStm32Frame request{}, response{};
    request.command = PICOOS_STM32_COMMAND_BACKLIGHT_SET;
    request.payload_size = 2U;
    request.payload[0] = 255U;
    request.payload[1] = 128U;
    require(server.handle(request, now_milliseconds, response) == PICOOS_STM32_STATUS_OK &&
                adapter.poll() && fake_tim1.CCR1 == 6776U && fake_tim3.CCR3 == 3388U,
            "backlight command reaches independent hardware channels");
    server.model().power().heartbeat(now_milliseconds);
    now_milliseconds = 5001U;
    require(adapter.poll() && !fake_pin_af[PA_8] && !fake_pin_af[PC_8] &&
                fake_tim1.CR1 == 0U && fake_tim3.CR1 == 0U &&
                server.model().power().pico_powered(),
            "heartbeat expiry drives both pins low without cutting Pico power");
    require(enabled.write({255U, 128U}), "fixture relights before ownership loss");
    HardwareTimer_Handle[0] = &foreign;
    const auto previous_lcd = fake_tim1.CCR1;
    require(!enabled.write({0U, 0U}) && fake_tim1.CCR1 == previous_lcd &&
                !fake_pin_af[PC_8] && fake_pin_low[PC_8],
            "lost timer ownership reports failure but still turns other light off");
    std::cout << "STM32 board backlight fixture passed\n";
}
