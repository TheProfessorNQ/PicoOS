#include "app/audio.hpp"

#include "hal/picocalc_board.hpp"

#include <calc/audio_model.hpp>

#include <hardware/clocks.h>
#include <hardware/gpio.h>
#include <hardware/pwm.h>

#include <algorithm>
#include <cstdint>

namespace calc::app {
namespace {

void enable_slices(const bool enabled) {
    const unsigned left = pwm_gpio_to_slice_num(hal::board::audio_left_pin);
    const unsigned right = pwm_gpio_to_slice_num(hal::board::audio_right_pin);
    pwm_set_enabled(left, enabled);
    if (right != left) pwm_set_enabled(right, enabled);
}

}  // namespace

Audio::Audio() {
    api_ = {static_cast<std::uint32_t>(sizeof(CalcAudioApi)), this,
            play_tone, stop, is_playing};
    gpio_set_function(hal::board::audio_left_pin, GPIO_FUNC_PWM);
    gpio_set_function(hal::board::audio_right_pin, GPIO_FUNC_PWM);
    pwm_set_gpio_level(hal::board::audio_left_pin, 0U);
    pwm_set_gpio_level(hal::board::audio_right_pin, 0U);
    enable_slices(false);
}

void Audio::silence(const bool cancel_timer) {
    if (cancel_timer && alarm_id_ > 0) static_cast<void>(cancel_alarm(alarm_id_));
    alarm_id_ = 0;
    pwm_set_gpio_level(hal::board::audio_left_pin, 0U);
    pwm_set_gpio_level(hal::board::audio_right_pin, 0U);
    enable_slices(false);
    playing_ = false;
}

void Audio::stop_now() {
    silence(true);
}

CalcResult Audio::play_tone(void* context, const std::uint32_t frequency_hz,
                            const std::uint32_t duration_milliseconds,
                            const std::uint32_t volume) {
    if (context == nullptr ||
        !audio::valid_tone(frequency_hz, duration_milliseconds, volume))
        return CALC_ERROR_INVALID_ARGUMENT;
    auto& self = *static_cast<Audio*>(context);
    self.silence(true);
    if (volume == 0U) return CALC_OK;

    const std::uint64_t system_hz = clock_get_hz(clk_sys);
    const std::uint64_t denominator = static_cast<std::uint64_t>(frequency_hz) * 65'536U;
    std::uint32_t divider16 = static_cast<std::uint32_t>(
        (system_hz * 16U + denominator - 1U) / denominator);
    divider16 = std::clamp<std::uint32_t>(divider16, 16U, 4'095U);
    const std::uint64_t wrap_plus_one =
        (system_hz * 16U) / (static_cast<std::uint64_t>(frequency_hz) * divider16);
    if (wrap_plus_one == 0U || wrap_plus_one > 65'536U) return CALC_ERROR_UNSUPPORTED;
    const auto wrap = static_cast<std::uint16_t>(wrap_plus_one - 1U);
    const auto level = static_cast<std::uint16_t>(
        (wrap_plus_one * volume) / (audio::maximum_volume * 2U));

    const unsigned left_slice = pwm_gpio_to_slice_num(hal::board::audio_left_pin);
    const unsigned right_slice = pwm_gpio_to_slice_num(hal::board::audio_right_pin);
    const std::uint8_t divider_integer = static_cast<std::uint8_t>(divider16 / 16U);
    const std::uint8_t divider_fraction = static_cast<std::uint8_t>(divider16 % 16U);
    pwm_set_clkdiv_int_frac(left_slice, divider_integer, divider_fraction);
    pwm_set_wrap(left_slice, wrap);
    if (right_slice != left_slice) {
        pwm_set_clkdiv_int_frac(right_slice, divider_integer, divider_fraction);
        pwm_set_wrap(right_slice, wrap);
    }
    pwm_set_gpio_level(hal::board::audio_left_pin, level);
    pwm_set_gpio_level(hal::board::audio_right_pin, level);
    enable_slices(true);
    self.playing_ = true;
    if (duration_milliseconds != 0U) {
        self.alarm_id_ = add_alarm_in_ms(duration_milliseconds, alarm_callback, &self, true);
        if (self.alarm_id_ < 0) {
            self.silence(false);
            return CALC_ERROR_IO;
        }
    }
    return CALC_OK;
}

CalcResult Audio::stop(void* context) {
    if (context == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    static_cast<Audio*>(context)->silence(true);
    return CALC_OK;
}

CalcResult Audio::is_playing(void* context, std::uint32_t* playing) {
    if (context == nullptr || playing == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    *playing = static_cast<Audio*>(context)->playing_ ? 1U : 0U;
    return CALC_OK;
}

std::int64_t Audio::alarm_callback(alarm_id_t, void* context) {
    static_cast<Audio*>(context)->silence(false);
    return 0;
}

}  // namespace calc::app
