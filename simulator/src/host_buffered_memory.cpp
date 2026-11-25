#include "host_buffered_memory.hpp"
#include <cstring>
#include <limits>
#include <stdexcept>
namespace calc::sim {
HostBufferedMemory::HostBufferedMemory(std::size_t bytes)
    : bus_({&mutex_, [](void* p) { static_cast<std::mutex*>(p)->lock(); },
                        [](void* p) { static_cast<std::mutex*>(p)->unlock(); }}), service_(bus_) {
    if (bytes > memory::serial_bank_capacity) throw std::length_error("buffered memory size");
    storage_.resize(bytes);
    static_cast<void>(bus_.configure(expansion::Profile::isolated_memory));
}
CalcResult HostBufferedMemory::begin() {
    if (storage_.empty()) return service_.begin({});
    return service_.begin({this, static_cast<std::uint32_t>(storage_.size()),
        [](void* p, std::uint32_t offset, void* data, std::size_t size) -> CalcResult {
            const auto& s = static_cast<HostBufferedMemory*>(p)->storage_;
            if (offset > s.size() || size > s.size() - offset) return CALC_ERROR_INVALID_ARGUMENT;
            std::memcpy(data, s.data() + offset, size); return CALC_OK;
        },
        [](void* p, std::uint32_t offset, const void* data, std::size_t size) -> CalcResult {
            auto& s = static_cast<HostBufferedMemory*>(p)->storage_;
            if (offset > s.size() || size > s.size() - offset) return CALC_ERROR_INVALID_ARGUMENT;
            std::memcpy(s.data() + offset, data, size); return CALC_OK;
        }, nullptr, nullptr});
}
}
