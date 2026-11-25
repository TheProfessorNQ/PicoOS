#pragma once
#include <cstdint>
inline constexpr std::uint32_t ADC_CS_START_ONCE_BITS=4, ADC_CS_READY_BITS=256, ADC_CS_ERR_BITS=512;
struct StubAdc { std::uint32_t cs{ADC_CS_READY_BITS}, result{2048}; };
inline StubAdc adc_storage{};
inline StubAdc* adc_hw=&adc_storage;
inline unsigned adc_selected{},adc_pin{};
inline void adc_init() {}
inline void adc_gpio_init(unsigned pin) { adc_pin=pin; }
inline void adc_select_input(unsigned channel) { adc_selected=channel; }
