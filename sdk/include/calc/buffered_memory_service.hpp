#pragma once
#include <calc/buffered_memory.hpp>

namespace calc::memory {
// One serialized foreground owner, shared by hardware and emulator providers.
class BufferedService final {
public:
    explicit BufferedService(expansion::Coordinator& bus);
    BufferedService(const BufferedService&) = delete;
    BufferedService& operator=(const BufferedService&) = delete;
    CalcResult begin(const BufferedBackend& backend);
    CalcResult end();
    const CalcBufferedMemoryApi* api() const { return &api_; }
private:
    static CalcResult query(void*, CalcBufferedMemoryInfo*);
    static CalcResult acquire(void*, std::uint32_t, std::uint32_t, CalcBufferedMemoryAllocation*);
    static CalcResult read(void*, CalcBufferedMemoryHandle, std::uint32_t, void*, std::uint32_t);
    static CalcResult write(void*, CalcBufferedMemoryHandle, std::uint32_t, const void*, std::uint32_t);
    static CalcResult release(void*, CalcBufferedMemoryHandle);
    BufferedBank bank_;
    BufferedBackend backend_{};
    bool active_{};
    CalcBufferedMemoryApi api_{};
};
}
