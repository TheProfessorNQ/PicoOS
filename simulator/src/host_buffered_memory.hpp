#pragma once
#include <calc/buffered_memory_service.hpp>
#include <mutex>
#include <vector>
namespace calc::sim {
// Logical memory provider only: the virtual accessory broker does not model
// PicoCalc pin wiring. Hardware admission is tested separately.
class HostBufferedMemory final {
public:
    explicit HostBufferedMemory(std::size_t bytes = 8U * 1024U * 1024U);
    CalcResult begin();
    CalcResult end() { return service_.end(); }
    const CalcBufferedMemoryApi* api() const { return service_.api(); }
private:
    std::mutex mutex_;
    expansion::Coordinator bus_;
    memory::BufferedService service_;
    std::vector<std::uint8_t> storage_;
};
}
