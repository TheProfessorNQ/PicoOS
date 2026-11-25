#pragma once
// Host-only register/driver fixture. The F103 proof separately compiles against
// the real pinned core. These fakes do not simulate electrical behavior.
#include <cstdint>

inline constexpr std::uint32_t TIM_CR1_CEN = 1U;
inline constexpr std::uint32_t TIM_CCER_CC1E = 1U;
inline constexpr std::uint32_t TIM_CCER_CC3E = 256U;
inline constexpr std::uint32_t TIM_BDTR_MOE = 32768U;
struct TIM_TypeDef {
    std::uint32_t CR1{}, ARR{}, CCR1{}, CCR3{}, CCER{}, BDTR{};
};
inline TIM_TypeDef fake_tim1{}, fake_tim3{};
inline auto* const TIM1 = &fake_tim1;
inline auto* const TIM3 = &fake_tim3;
enum PinName { PA_8, PC_8 };
inline constexpr unsigned PinMap_TIM = 0U;
inline constexpr unsigned HERTZ_FORMAT = 1U;
inline constexpr unsigned TICK_COMPARE_FORMAT = 0U;
inline constexpr unsigned RESOLUTION_8B_COMPARE_FORMAT = 8U;
inline constexpr unsigned TIMER_OUTPUT_COMPARE_PWM1 = 6U;
struct timerObj_t { void* __this{}; };
inline timerObj_t* HardwareTimer_Handle[2]{};
inline unsigned fake_writes{};
inline bool fake_pin_low[2]{true, true};
inline bool fake_pin_af[2]{};
inline bool fake_bad_mapping{};
inline bool fake_fail_resume[2]{};
inline unsigned get_timer_index(TIM_TypeDef* instance) { return instance == TIM1 ? 0U : 1U; }
inline TIM_TypeDef* pinmap_peripheral(PinName pin, unsigned) {
    return fake_bad_mapping ? nullptr : (pin == PA_8 ? TIM1 : TIM3);
}
inline unsigned pinmap_function(PinName pin, unsigned) { return pin == PA_8 ? 1U : 3U; }
inline unsigned STM_PIN_CHANNEL(unsigned function) { return function; }

class HardwareTimer {
public:
    void setup(TIM_TypeDef* instance) {
        ++fake_writes;
        instance_ = instance;
        owner_.__this = this;
        HardwareTimer_Handle[get_timer_index(instance)] = &owner_;
    }
    void pause() { ++fake_writes; instance_->CR1 = 0U; }
    void setOverflow(std::uint32_t hz, unsigned) { instance_->ARR = 72'000'000U / hz - 1U; }
    void setCaptureCompare(std::uint32_t channel, std::uint32_t duty, unsigned format) {
        auto& compare = channel == 1U ? instance_->CCR1 : instance_->CCR3;
        compare = format == RESOLUTION_8B_COMPARE_FORMAT ?
            (instance_->ARR + 1U) * duty / 255U : duty;
    }
    void setMode(std::uint32_t channel, unsigned, PinName pin) {
        channel_ = channel;
        fake_pin_af[pin] = true;
    }
    void refresh() {}
    void resume() {
        if (fake_fail_resume[get_timer_index(instance_)]) return;
        instance_->CR1 = TIM_CR1_CEN;
        instance_->CCER = channel_ == 1U ? TIM_CCER_CC1E : TIM_CCER_CC3E;
        instance_->BDTR = TIM_BDTR_MOE;
    }
    std::uint32_t getTimerClkFreq() { return 72'000'000U; }
    std::uint32_t getPrescaleFactor() { return 1U; }
private:
    timerObj_t owner_{};
    TIM_TypeDef* instance_{};
    std::uint32_t channel_{};
};
