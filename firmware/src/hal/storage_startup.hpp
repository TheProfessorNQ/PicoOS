#pragma once
#include <cstdint>

namespace calc::hal {
// Recovery is only for a volume which has never become available this boot.
// Once ready, normal I/O failures must not trigger a remount under open handles.
class StorageStartup final {
public:
    StorageStartup(bool ready, std::uint64_t now) : ready_(ready), next_(now + 5000U) {}
    bool due(std::uint64_t now, bool idle) const { return !ready_ && idle && now >= next_; }
    void attempted(bool ready, std::uint64_t now) { ready_ = ready; next_ = now + 5000U; }
private:
    bool ready_{};
    std::uint64_t next_{};
};
}
