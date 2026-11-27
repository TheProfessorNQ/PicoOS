#pragma once

#include <calc/api.h>
#include <calc/package_validator.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <memory>

namespace calc::resources {

class Service final {
public:
    static constexpr std::size_t maximum_open_handles = 4U;

    Service();

    [[nodiscard]] CalcResult begin(capp::PackageSource source,
                                   const capp::ValidatedPackage& package);
    void reset();
    [[nodiscard]] bool available() const { return active_; }
    [[nodiscard]] const CalcResourcesApi* api() const { return &api_; }

private:
    struct Slot {
        std::uint32_t file_offset{};
        std::uint32_t file_size{};
        std::uint16_t generation{};
        bool open{};
    };

    static Service& self(void* context);
    static CalcResult open(void* context, const char* name, std::size_t name_length,
                           CalcResourceHandle* handle);
    static CalcResult size(void* context, CalcResourceHandle handle,
                           std::uint64_t* size);
    static CalcResult read_at(void* context, CalcResourceHandle handle,
                              std::uint64_t offset, void* destination,
                              std::size_t capacity, std::size_t* bytes_read);
    static CalcResult close(void* context, CalcResourceHandle handle);

    [[nodiscard]] Slot* find(CalcResourceHandle handle);
    [[nodiscard]] bool read(std::uint32_t offset,
                            std::span<std::uint8_t> destination) const;

    static constexpr std::uint32_t no_chunk = UINT32_MAX;
    using Chunk = std::array<std::uint8_t, CALC_CAPP_RESOURCE_CHUNK_BYTES>;
    std::unique_ptr<Chunk> cached_bytes_;
    std::uint32_t cached_chunk_{no_chunk};
    capp::PackageSource source_{};
    capp::ValidatedPackage package_{};
    std::array<Slot, maximum_open_handles> slots_{};
    std::uint16_t next_generation_{1U};
    bool active_{};
    CalcResourcesApi api_{};
};

}  // namespace calc::resources
