#ifndef CALC_FIRMWARE_HAL_APPLICATION_FLASH_HPP
#define CALC_FIRMWARE_HAL_APPLICATION_FLASH_HPP

#include "app/cache.hpp"

namespace calc::hal {

class ApplicationFlash final {
public:
    [[nodiscard]] app::CacheStorage storage();

private:
    static bool erase(void* context, std::uint32_t offset, std::uint32_t size);
    static bool program(void* context, std::uint32_t offset,
                        std::span<const std::uint8_t> bytes);
    static bool read(void* context, std::uint32_t offset, std::span<std::uint8_t> bytes);
};

}  // namespace calc::hal

#endif
