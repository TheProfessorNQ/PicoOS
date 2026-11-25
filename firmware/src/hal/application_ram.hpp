#ifndef CALC_FIRMWARE_HAL_APPLICATION_RAM_HPP
#define CALC_FIRMWARE_HAL_APPLICATION_RAM_HPP

#include <calc/application_memory.hpp>

namespace calc::hal {

class ApplicationRam final {
public:
    [[nodiscard]] capp::ApplicationMemory memory();

private:
    static bool write(void* context, std::uint32_t address,
                      std::span<const std::uint8_t> source);
    static bool zero(void* context, std::uint32_t address, std::uint32_t size);
};

}  // namespace calc::hal

#endif
