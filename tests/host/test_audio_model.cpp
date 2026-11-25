#include <calc/audio_model.hpp>

#include <cstdlib>
#include <iostream>

namespace {
void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
}

int main() {
    require(!calc::audio::valid_tone(19U, 100U, 128U), "low frequency rejected");
    require(!calc::audio::valid_tone(440U, 100U, 256U), "high volume rejected");
    calc::audio::State state;
    require(state.play(1'000U, 440U, 100U, 128U), "valid tone starts");
    require(state.playing(100'999U) && state.frequency_hz() == 440U,
            "finite tone remains active before deadline");
    require(!state.playing(101'000U), "finite tone stops at deadline");
    require(state.play(200'000U, 220U, 0U, 255U) && state.playing(99'000'000U),
            "zero duration is continuous");
    state.stop();
    require(!state.playing(99'000'001U), "explicit stop clears continuous tone");
    require(state.play(0U, 440U, 1U, 0U) && !state.playing(0U),
            "zero volume is accepted silence");
    std::cout << "audio model tests passed\n";
    return 0;
}
