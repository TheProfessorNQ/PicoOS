#ifndef CALC_FIRMWARE_APP_AUDIO_HPP
#define CALC_FIRMWARE_APP_AUDIO_HPP

#include <calc/api.h>

#include <pico/time.h>

#include <cstdint>

namespace calc::app {

class Audio final {
public:
    Audio();

    [[nodiscard]] const CalcAudioApi* api() const { return &api_; }
    void stop_now();

private:
    static CalcResult play_tone(void* context, std::uint32_t frequency_hz,
                                std::uint32_t duration_milliseconds,
                                std::uint32_t volume);
    static CalcResult stop(void* context);
    static CalcResult is_playing(void* context, std::uint32_t* playing);
    static std::int64_t alarm_callback(alarm_id_t id, void* context);
    void silence(bool cancel_timer);

    CalcAudioApi api_{};
    alarm_id_t alarm_id_{};
    volatile bool playing_{};
};

}  // namespace calc::app

#endif
