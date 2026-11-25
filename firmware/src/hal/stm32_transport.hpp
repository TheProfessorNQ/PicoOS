#ifndef CALC_FIRMWARE_HAL_STM32_TRANSPORT_HPP
#define CALC_FIRMWARE_HAL_STM32_TRANSPORT_HPP

#include <cstddef>
#include <cstdint>

namespace calc::hal {

void stm32_controller_set_build(std::uint32_t build);

// Private transport callback for picoos::stm32::ControllerClient. It is
// Caller owns Keyboard's bus lock. Only invoke after the non-consuming stock+
// identity/capability check, never against a factory controller.
[[nodiscard]] bool stm32_controller_exchange(void* context,
                                             const std::uint8_t* request,
                                             std::size_t request_size,
                                             std::uint8_t* fixed_response,
                                             std::size_t fixed_response_size);

}  // namespace calc::hal

#endif
