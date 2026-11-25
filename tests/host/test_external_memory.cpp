#include <calc/external_memory.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

CalcMemoryInfo query(const CalcMemoryApi& api) {
    CalcMemoryInfo info{};
    info.struct_size = static_cast<std::uint32_t>(sizeof(info));
    require(api.query_external(api.context, &info) == CALC_OK, "external memory query succeeds");
    return info;
}

}  // namespace

int main() {
    std::array<std::byte, 1'041> storage{};
    calc::memory::ExternalArena arena(storage.data() + 1U, storage.size() - 1U);
    require(arena.available() && arena.api() != nullptr, "non-empty arena is available");
    const CalcMemoryApi& api = *arena.api();
    require(api.struct_size == sizeof(CalcMemoryApi), "memory service reports full table size");

    CalcMemoryInfo too_short{};
    too_short.struct_size = sizeof(too_short) - 1U;
    require(api.query_external(api.context, &too_short) == CALC_ERROR_INVALID_ARGUMENT,
            "short query structure is rejected");

    const CalcMemoryInfo initial = query(api);
    require(initial.capacity_bytes >= 1'024U && initial.available_bytes == initial.capacity_bytes,
            "alignment adjustment leaves the expected usable capacity");
    require(initial.alignment_bytes == calc::memory::external_alignment,
            "documented external alignment is reported");
    constexpr std::uint32_t expected_properties =
        CALC_MEMORY_PROPERTY_READABLE | CALC_MEMORY_PROPERTY_WRITABLE |
        CALC_MEMORY_PROPERTY_VOLATILE | CALC_MEMORY_PROPERTY_EXTERNAL;
    require((initial.properties & expected_properties) == expected_properties,
            "external memory properties are reported");

    CalcMemoryRegion region{};
    region.struct_size = static_cast<std::uint32_t>(sizeof(region));
    require(api.acquire_external(api.context, 128U, 512U, &region) == CALC_OK,
            "bounded preferred lease succeeds");
    require(region.size == 512U && region.data != nullptr,
            "preferred lease size and pointer are returned");
    require(reinterpret_cast<std::uintptr_t>(region.data) % initial.alignment_bytes == 0U,
            "lease pointer has the advertised alignment");
    require(query(api).available_bytes == 0U, "only one foreground lease is exposed");

    CalcMemoryRegion second{};
    second.struct_size = static_cast<std::uint32_t>(sizeof(second));
    require(api.acquire_external(api.context, 1U, 1U, &second) == CALC_ERROR_INVALID_STATE,
            "a second simultaneous lease is rejected");
    require(api.release_external(api.context, storage.data()) == CALC_ERROR_INVALID_ARGUMENT,
            "a foreign pointer cannot release the lease");
    require(api.release_external(api.context, region.data) == CALC_OK,
            "the exact leased pointer releases the arena");
    require(query(api).available_bytes == initial.capacity_bytes,
            "released capacity becomes available again");

    region = {};
    region.struct_size = static_cast<std::uint32_t>(sizeof(region));
    require(api.acquire_external(api.context, 64U, 0U, &region) == CALC_OK,
            "zero preferred size leases all available memory");
    require(region.size == initial.capacity_bytes, "all available memory is granted");
    arena.reset();
    require(query(api).available_bytes == initial.capacity_bytes,
            "OS reset automatically reclaims an outstanding lease");

    region = {};
    region.struct_size = static_cast<std::uint32_t>(sizeof(region));
    require(api.acquire_external(api.context, 513U, 512U, &region) ==
                CALC_ERROR_INVALID_ARGUMENT,
            "preferred size smaller than minimum is rejected");
    require(api.acquire_external(api.context, static_cast<std::size_t>(initial.capacity_bytes) + 1U,
                                 0U, &region) == CALC_ERROR_NO_SPACE,
            "minimum larger than capacity reports no space");

    calc::memory::ExternalArena absent(nullptr, 0U);
    require(!absent.available() && absent.api() == nullptr,
            "a board without external memory exposes no service table");

    std::cout << "External memory service tests passed\n";
    return 0;
}
