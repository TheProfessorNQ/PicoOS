#ifndef CALC_FIRMWARE_APP_WORK_PROGRESS_HPP
#define CALC_FIRMWARE_APP_WORK_PROGRESS_HPP

#include "app/cache.hpp"

#include <algorithm>

namespace calc::app {

// Resident loading/maintenance only. Report completed work, never spin-loop activity.
// The callback must not re-enter storage or run application code.
struct WorkProgress {
    void* context{};
    void (*completed)(void*){};
    void report() const { if (completed != nullptr) completed(context); }
};

class ProgressStorage final {
public:
    ProgressStorage(CacheStorage storage, WorkProgress progress)
        : storage_(storage), progress_(progress) {}
    CacheStorage storage() {
        return {this, storage_.size, erase, program, read};
    }
private:
    static bool erase(void* context, std::uint32_t offset, std::uint32_t size) {
        auto& self = *static_cast<ProgressStorage*>(context);
        if (self.storage_.erase == nullptr || size == 0U ||
            offset > self.storage_.size || size > self.storage_.size - offset ||
            offset % cache_erase_size != 0U || size % cache_erase_size != 0U)
            return false;
        // Bound each lockout to at most one 64 KiB flash block. Report only
        // after returning from the driver, with XIP and interrupts restored.
        while (size != 0U) {
            const auto chunk = std::min(size, std::uint32_t{64U * 1024U});
            if (!self.storage_.erase(self.storage_.context, offset, chunk)) return false;
            self.progress_.report();
            offset += chunk;
            size -= chunk;
        }
        return true;
    }
    static bool program(void* context, std::uint32_t offset, std::span<const std::uint8_t> bytes) {
        auto& self = *static_cast<ProgressStorage*>(context);
        if (self.storage_.program == nullptr || !self.storage_.program(self.storage_.context, offset, bytes))
            return false;
        if (!bytes.empty()) self.progress_.report();
        return true;
    }
    static bool read(void* context, std::uint32_t offset, std::span<std::uint8_t> bytes) {
        auto& self = *static_cast<ProgressStorage*>(context);
        if (self.storage_.read == nullptr || !self.storage_.read(self.storage_.context, offset, bytes))
            return false;
        if (!bytes.empty()) self.progress_.report();
        return true;
    }
    CacheStorage storage_;
    WorkProgress progress_;
};
} // namespace calc::app
#endif
