#pragma once

#include <calc/package_validator.hpp>

#include <cstdint>
#include <span>

namespace calc::capp {

enum class ApplicationPlacement : std::uint8_t {
    xip,
    sram,
    pinned_xip,
};

enum class ApplicationMemoryError {
    none,
    missing_segment,
    invalid_layout,
    source_read,
    memory_write,
};

struct ApplicationMemoryPlan {
    ApplicationPlacement placement{ApplicationPlacement::xip};
    CalcCappSegmentV0 executable_image{};
    CalcCappSegmentV0 initialized_data{};
    CalcCappSegmentV0 bss{};
    std::uint32_t heap_start{};
    std::uint32_t heap_size{};
    std::uint32_t stack_bottom{};
    std::uint32_t stack_top{};
};

struct SegmentSource {
    void* context{};
    bool (*read)(void* context, std::uint32_t file_offset,
                 std::span<std::uint8_t> destination){};
};

struct ApplicationMemory {
    void* context{};
    bool (*write)(void* context, std::uint32_t address,
                  std::span<const std::uint8_t> source){};
    bool (*zero)(void* context, std::uint32_t address, std::uint32_t size){};
};

struct ApplicationMemoryResult {
    ApplicationMemoryError error{ApplicationMemoryError::invalid_layout};
    ApplicationMemoryPlan plan{};

    [[nodiscard]] bool valid() const { return error == ApplicationMemoryError::none; }
};

[[nodiscard]] ApplicationMemoryResult plan_application_memory(
    const ValidatedPackage& package,
    ApplicationPlacement placement = ApplicationPlacement::xip);
[[nodiscard]] ApplicationMemoryError initialize_application_memory(
    const ValidatedPackage& package, SegmentSource source, ApplicationMemory memory,
    ApplicationMemoryPlan& plan,
    ApplicationPlacement placement = ApplicationPlacement::xip);

}  // namespace calc::capp
