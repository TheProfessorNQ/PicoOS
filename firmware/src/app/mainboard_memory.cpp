#include "app/mainboard_memory.hpp"
#include "hal/expansion_bus.hpp"
#include <cstdio>

namespace calc::app {
MainboardMemory::MainboardMemory(hal::SerialPsram::Mode mode)
    : engine_(mode), device_(engine_.transport()), service_(hal::expansion_bus()),
      shared_(mode==hal::SerialPsram::Mode::shared_candidate), admitted_(!shared_) {}
memory::BufferedBackend MainboardMemory::backend() {
    return {this, memory::serial::capacity,
        [](void* p, std::uint32_t offset, void* data, std::size_t size) {
            return static_cast<MainboardMemory*>(p)->device_.read(offset, data, size);
        },
        [](void* p, std::uint32_t offset, const void* data, std::size_t size) {
            return static_cast<MainboardMemory*>(p)->device_.write(offset, data, size);
        },
        [](void* p) {
            auto& self = *static_cast<MainboardMemory*>(p);
            const CalcResult opened = self.engine_.open();
            if (opened != CALC_OK) {
                std::printf("psram_open result=%d\n",static_cast<int>(opened));
                return opened;
            }
            const auto initialized = self.device_.initialize(self.identity_);
            std::printf("psram_init result=%d id=%02x%02x%02x%02x\n",
                static_cast<int>(initialized),static_cast<unsigned>(self.identity_[0]),
                static_cast<unsigned>(self.identity_[1]),static_cast<unsigned>(self.identity_[2]),
                static_cast<unsigned>(self.identity_[3]));
            return initialized;
        },
        [](void* p) {
            auto& self = *static_cast<MainboardMemory*>(p);
            self.device_.invalidate();
            self.identity_ = {};
            return self.engine_.close();
        }};
}
CalcResult MainboardMemory::begin_foreground() {
    const auto result=service_.begin(admitted_ ? backend() : memory::BufferedBackend{});
    if(result==CALC_OK) foreground_=true;
    return result; // no probe or allocation until acquire
}
CalcResult MainboardMemory::restore_after_application() {
    const auto result=service_.end();
    if(result==CALC_OK) foreground_=false;
    return result;
}
CalcResult MainboardMemory::set_shared_admission(bool enabled) {
    if(!shared_) return CALC_ERROR_UNSUPPORTED;
    if(foreground_) return CALC_ERROR_RESOURCE_BUSY;
    admitted_=enabled;
    return CALC_OK;
}
CalcResult MainboardMemory::acquire(std::uint32_t minimum, std::uint32_t preferred,
                                   expansion::Lease& handle, std::uint32_t& granted) {
    CalcBufferedMemoryAllocation allocation{sizeof(CalcBufferedMemoryAllocation), 0, 0, 0, 0};
    const auto* api = service_.api();
    const auto result = api->acquire(api->context, minimum, preferred, &allocation);
    handle = allocation.handle; granted = allocation.capacity_bytes;
    return result;
}
CalcResult MainboardMemory::read(expansion::Lease handle, std::uint32_t offset, void* data, std::size_t size) {
    if (size > CALC_BUFFERED_MEMORY_MAXIMUM_TRANSFER) return CALC_ERROR_INVALID_ARGUMENT;
    const auto* api = service_.api();
    return api->read(api->context, handle, offset, data, static_cast<std::uint32_t>(size));
}
CalcResult MainboardMemory::write(expansion::Lease handle, std::uint32_t offset, const void* data, std::size_t size) {
    if (size > CALC_BUFFERED_MEMORY_MAXIMUM_TRANSFER) return CALC_ERROR_INVALID_ARGUMENT;
    const auto* api = service_.api();
    return api->write(api->context, handle, offset, data, static_cast<std::uint32_t>(size));
}
CalcResult MainboardMemory::release(expansion::Lease handle) {
    const auto* api = service_.api();
    return api->release(api->context, handle);
}
}
