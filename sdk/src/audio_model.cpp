#include <calc/audio_model.hpp>

#include <limits>

namespace calc::audio {

bool valid_tone(const std::uint32_t frequency_hz,
                const std::uint32_t duration_milliseconds,
                const std::uint32_t volume) {
    return frequency_hz >= minimum_frequency_hz && frequency_hz <= maximum_frequency_hz &&
           duration_milliseconds <= maximum_duration_milliseconds && volume <= maximum_volume;
}

bool State::play(const std::uint64_t now_microseconds, const std::uint32_t frequency_hz,
                 const std::uint32_t duration_milliseconds, const std::uint32_t volume) {
    if (!valid_tone(frequency_hz, duration_milliseconds, volume)) return false;
    const std::uint64_t duration_microseconds =
        static_cast<std::uint64_t>(duration_milliseconds) * 1'000U;
    if (duration_microseconds > std::numeric_limits<std::uint64_t>::max() - now_microseconds)
        return false;
    frequency_hz_ = frequency_hz;
    volume_ = volume;
    continuous_ = duration_milliseconds == 0U;
    end_microseconds_ = now_microseconds + duration_microseconds;
    active_ = volume != 0U;
    return true;
}

void State::stop() {
    active_ = false;
    continuous_ = false;
    frequency_hz_ = 0U;
    volume_ = 0U;
    end_microseconds_ = 0U;
}

bool State::playing(const std::uint64_t now_microseconds) {
    if (active_ && !continuous_ && now_microseconds >= end_microseconds_) stop();
    return active_;
}

}  // namespace calc::audio
