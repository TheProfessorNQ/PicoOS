#ifndef CALC_AUDIO_MODEL_HPP
#define CALC_AUDIO_MODEL_HPP

#include <cstdint>

namespace calc::audio {

constexpr std::uint32_t minimum_frequency_hz = 20U;
constexpr std::uint32_t maximum_frequency_hz = 20'000U;
constexpr std::uint32_t maximum_duration_milliseconds = 600'000U;
constexpr std::uint32_t maximum_volume = 255U;

[[nodiscard]] bool valid_tone(std::uint32_t frequency_hz,
                              std::uint32_t duration_milliseconds,
                              std::uint32_t volume);

class State final {
public:
    [[nodiscard]] bool play(std::uint64_t now_microseconds, std::uint32_t frequency_hz,
                            std::uint32_t duration_milliseconds, std::uint32_t volume);
    void stop();
    [[nodiscard]] bool playing(std::uint64_t now_microseconds);
    [[nodiscard]] std::uint32_t frequency_hz() const { return frequency_hz_; }
    [[nodiscard]] std::uint32_t volume() const { return volume_; }

private:
    std::uint64_t end_microseconds_{};
    std::uint32_t frequency_hz_{};
    std::uint32_t volume_{};
    bool active_{};
    bool continuous_{};
};

}  // namespace calc::audio

#endif
