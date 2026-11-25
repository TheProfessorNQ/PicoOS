#include <calc/external_memory.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>

namespace calc::memory {
namespace {

constexpr std::uint32_t properties =
    CALC_MEMORY_PROPERTY_READABLE | CALC_MEMORY_PROPERTY_WRITABLE |
    CALC_MEMORY_PROPERTY_VOLATILE | CALC_MEMORY_PROPERTY_EXTERNAL;

}  // namespace

ExternalArena::ExternalArena(void* storage, const std::size_t storage_size) {
    if (storage != nullptr && storage_size != 0U) {
        const auto address = reinterpret_cast<std::uintptr_t>(storage);
        const auto remainder = address % external_alignment;
        const auto adjustment = remainder == 0U ? 0U : external_alignment - remainder;
        if (adjustment < storage_size &&
            address <= std::numeric_limits<std::uintptr_t>::max() - adjustment) {
            storage_ = reinterpret_cast<std::byte*>(address + adjustment);
            capacity_ = storage_size - adjustment;
        }
    }
    api_ = {static_cast<std::uint32_t>(sizeof(CalcMemoryApi)), this,
            query_external, acquire_external, release_external};
}

void ExternalArena::reset() {
    leased_ = false;
}

ExternalArena& ExternalArena::self(void* context) {
    return *static_cast<ExternalArena*>(context);
}

CalcResult ExternalArena::query_external(void* context, CalcMemoryInfo* info) {
    if (context == nullptr || info == nullptr || info->struct_size < sizeof(CalcMemoryInfo)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const auto& arena = self(context);
    if (!arena.available()) return CALC_ERROR_UNSUPPORTED;
    *info = {static_cast<std::uint32_t>(sizeof(CalcMemoryInfo)), properties,
             arena.capacity_, arena.leased_ ? 0U : arena.capacity_,
             static_cast<std::uint32_t>(external_alignment), 0U};
    return CALC_OK;
}

CalcResult ExternalArena::acquire_external(void* context, const std::size_t minimum_bytes,
                                           const std::size_t preferred_bytes,
                                           CalcMemoryRegion* region) {
    if (context == nullptr || region == nullptr ||
        region->struct_size < sizeof(CalcMemoryRegion) || minimum_bytes == 0U ||
        (preferred_bytes != 0U && preferred_bytes < minimum_bytes)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    auto& arena = self(context);
    if (!arena.available()) return CALC_ERROR_UNSUPPORTED;
    if (arena.leased_) return CALC_ERROR_INVALID_STATE;
    if (minimum_bytes > arena.capacity_) return CALC_ERROR_NO_SPACE;
    const std::size_t granted = preferred_bytes == 0U
                                    ? arena.capacity_
                                    : std::min(preferred_bytes, arena.capacity_);
    *region = {static_cast<std::uint32_t>(sizeof(CalcMemoryRegion)), properties,
               arena.storage_, granted};
    arena.leased_ = true;
    return CALC_OK;
}

CalcResult ExternalArena::release_external(void* context, void* data) {
    if (context == nullptr || data == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    auto& arena = self(context);
    if (!arena.available()) return CALC_ERROR_UNSUPPORTED;
    if (!arena.leased_) return CALC_ERROR_INVALID_STATE;
    if (data != arena.storage_) return CALC_ERROR_INVALID_ARGUMENT;
    arena.reset();
    return CALC_OK;
}

}  // namespace calc::memory
