#ifndef CALC_EXTERNAL_MEMORY_HPP
#define CALC_EXTERNAL_MEMORY_HPP

#include <calc/api.h>

#include <cstddef>
#include <cstdint>

namespace calc::memory {

inline constexpr std::size_t external_alignment = 16U;

class ExternalArena final {
public:
    ExternalArena(void* storage, std::size_t storage_size);

    ExternalArena(const ExternalArena&) = delete;
    ExternalArena& operator=(const ExternalArena&) = delete;

    [[nodiscard]] bool available() const { return capacity_ != 0U; }
    [[nodiscard]] const CalcMemoryApi* api() const { return available() ? &api_ : nullptr; }
    void reset();

private:
    static ExternalArena& self(void* context);
    static CalcResult query_external(void* context, CalcMemoryInfo* info);
    static CalcResult acquire_external(void* context, std::size_t minimum_bytes,
                                       std::size_t preferred_bytes,
                                       CalcMemoryRegion* region);
    static CalcResult release_external(void* context, void* data);

    std::byte* storage_{};
    std::size_t capacity_{};
    bool leased_{};
    CalcMemoryApi api_{};
};

}  // namespace calc::memory

#endif
