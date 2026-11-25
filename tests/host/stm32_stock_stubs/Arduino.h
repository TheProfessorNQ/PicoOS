#pragma once
#include <cstdint>
inline std::uint32_t fake_irq_mask{};
inline unsigned fake_disable_count{};
inline std::uint32_t fake_millis{};
inline std::uint32_t millis() { return fake_millis; }
inline std::uint32_t __get_PRIMASK() { return fake_irq_mask; }
inline void __disable_irq() { ++fake_disable_count; fake_irq_mask = 1U; }
inline void __set_PRIMASK(std::uint32_t value) { fake_irq_mask = value; }
struct FakeRcc { std::uint32_t APB1ENR{}, BDCR{}; };
struct FakePwr { std::uint32_t CR{}; };
struct FakeRtc { std::uint32_t CRH{}, CRL{}, PRLH{}, PRLL{}, CNTH{}, CNTL{}; };
struct FakeBkp { std::uint32_t DR1{}, DR2{}; };
inline FakeRcc fake_rcc;
inline FakePwr fake_pwr;
inline FakeRtc fake_rtc;
inline FakeBkp fake_bkp;
inline auto* RCC = &fake_rcc;
inline auto* PWR = &fake_pwr;
inline auto* RTC = &fake_rtc;
inline auto* BKP = &fake_bkp;
