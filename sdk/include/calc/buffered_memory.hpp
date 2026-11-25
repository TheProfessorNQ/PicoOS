#ifndef CALC_BUFFERED_MEMORY_HPP
#define CALC_BUFFERED_MEMORY_HPP

#include <calc/expansion_bus.hpp>
#include <cstddef>
#include <cstdint>

namespace calc::memory {
inline constexpr std::uint32_t serial_bank_capacity = 8U * 1024U * 1024U;
inline constexpr std::size_t buffered_call_limit = 4096U;

struct BufferedBackend {
    void* context{};
    std::uint32_t capacity{};
    // Synchronous, complete-or-error. On return all device outputs must be
    // deselected/quiescent, even on failure; never retain caller pointers.
    CalcResult (*read)(void*, std::uint32_t, void*, std::size_t){};
    CalcResult (*write)(void*, std::uint32_t, const void*, std::size_t){};
    // Optional matched lifecycle pair, called under the memory transaction.
    // close must handle a partially failed open. A failed close retains both
    // transaction and lease; reset may retry but must never steal ownership.
    CalcResult (*open)(void*){};
    CalcResult (*close)(void*){};
};

// Internal service core behind BufferedService and the public ABI.
// One serialized foreground caller owns this object. Coordinator
// serializes its transfers against OTHER devices, not concurrent app calls.
class BufferedBank final {
public:
    explicit BufferedBank(expansion::Coordinator& bus) : bus_(bus) {}
    BufferedBank(const BufferedBank&) = delete;
    BufferedBank& operator=(const BufferedBank&) = delete;

    CalcResult set_backend(const BufferedBackend& backend);
    CalcResult acquire(std::uint32_t minimum_bytes, std::uint32_t preferred_bytes,
                       expansion::Lease& handle, std::uint32_t& granted_bytes);
    CalcResult read(expansion::Lease handle, std::uint32_t offset,
                    void* destination, std::size_t size);
    CalcResult write(expansion::Lease handle, std::uint32_t offset,
                     const void* source, std::size_t size);
    CalcResult release(expansion::Lease handle);
    CalcResult reset();
    CalcResult query(CalcBufferedMemoryInfo& info);

private:
    CalcResult validate(expansion::Lease handle, std::uint32_t offset,
                        const void* data, std::size_t size) const;
    CalcResult finish(CalcResult result);
    expansion::Coordinator& bus_;
    BufferedBackend backend_{};
    expansion::Lease lease_{};
    expansion::Ticket ticket_{};
    std::uint32_t granted_{};
    bool healthy_{};
    bool transferring_{};
    bool opened_{};
    bool closing_{};
};
} // namespace calc::memory
#endif
