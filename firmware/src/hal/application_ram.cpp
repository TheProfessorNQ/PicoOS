#include "hal/application_ram.hpp"

#include <calc/capp_format.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace calc::hal {
namespace {

bool range_inside_app_ram(const std::uint32_t address, const std::size_t size) {
    return address >= CALC_CAPP_APP_RAM_ADDRESS_V0 &&
           address <= CALC_CAPP_APP_RAM_LIMIT_V0 &&
           size <= CALC_CAPP_APP_RAM_LIMIT_V0 - address;
}

}  // namespace

capp::ApplicationMemory ApplicationRam::memory() {
    return {this, write, zero};
}

bool ApplicationRam::write(void*, const std::uint32_t address,
                           const std::span<const std::uint8_t> source) {
    if (!range_inside_app_ram(address, source.size())) return false;
    std::copy(source.begin(), source.end(), reinterpret_cast<std::uint8_t*>(address));
    return true;
}

bool ApplicationRam::zero(void*, const std::uint32_t address, const std::uint32_t size) {
    if (!range_inside_app_ram(address, size)) return false;
    std::memset(reinterpret_cast<void*>(address), 0, size);
    return true;
}

}  // namespace calc::hal
