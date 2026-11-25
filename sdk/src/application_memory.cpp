#include <calc/application_memory.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::capp {
namespace {

std::uint32_t align_up(const std::uint32_t value, const std::uint32_t alignment) {
    return (value + alignment - 1U) & ~(alignment - 1U);
}

ApplicationMemoryResult failure(const ApplicationMemoryError error) {
    ApplicationMemoryResult result{};
    result.error = error;
    return result;
}

}  // namespace

ApplicationMemoryResult plan_application_memory(const ValidatedPackage& package,
                                                const ApplicationPlacement placement) {
    const CalcCappSegmentV0* executable = nullptr;
    const CalcCappSegmentV0* data = nullptr;
    const CalcCappSegmentV0* bss = nullptr;
    for (std::size_t index = 0; index < package.segment_count; ++index) {
        const auto& segment = package.segments[index];
        if (placement == ApplicationPlacement::sram &&
            segment.type == CALC_CAPP_SEGMENT_SRAM_IMAGE) executable = &segment;
        if (segment.type == (placement == ApplicationPlacement::sram
                                ? CALC_CAPP_SEGMENT_SRAM_DATA
                                : CALC_CAPP_SEGMENT_DATA)) data = &segment;
        if (segment.type == (placement == ApplicationPlacement::sram
                                ? CALC_CAPP_SEGMENT_SRAM_BSS
                                : CALC_CAPP_SEGMENT_BSS)) bss = &segment;
    }
    if (data == nullptr || bss == nullptr ||
        (placement == ApplicationPlacement::sram && executable == nullptr)) {
        return failure(ApplicationMemoryError::missing_segment);
    }
    const std::uint64_t data_end =
        static_cast<std::uint64_t>(data->memory_address) + data->memory_size;
    const std::uint64_t bss_end =
        static_cast<std::uint64_t>(bss->memory_address) + bss->memory_size;
    if (data->memory_address < CALC_CAPP_APP_RAM_ADDRESS_V0 ||
        bss->memory_address < CALC_CAPP_APP_RAM_ADDRESS_V0 ||
        data_end > CALC_CAPP_APP_RAM_LIMIT_V0 || bss_end > CALC_CAPP_APP_RAM_LIMIT_V0 ||
        package.requested_stack_size > CALC_CAPP_APP_RAM_LIMIT_V0 -
                                           CALC_CAPP_APP_RAM_ADDRESS_V0) {
        return failure(ApplicationMemoryError::invalid_layout);
    }
    const std::uint32_t mutable_end = static_cast<std::uint32_t>(std::max(data_end, bss_end));
    const std::uint32_t heap_start = align_up(mutable_end, 8U);
    const std::uint64_t heap_end =
        static_cast<std::uint64_t>(heap_start) + package.requested_heap_size;
    const std::uint32_t stack_top = CALC_CAPP_APP_RAM_LIMIT_V0;
    const std::uint32_t stack_bottom = stack_top - package.requested_stack_size;
    if (heap_end > stack_bottom || (heap_start & 7U) != 0U ||
        (stack_bottom & 7U) != 0U || (stack_top & 7U) != 0U) {
        return failure(ApplicationMemoryError::invalid_layout);
    }

    ApplicationMemoryResult result{};
    result.error = ApplicationMemoryError::none;
    result.plan = {placement, executable == nullptr ? CalcCappSegmentV0{} : *executable,
                   *data, *bss, heap_start, package.requested_heap_size,
                   stack_bottom, stack_top};
    return result;
}

ApplicationMemoryError initialize_application_memory(const ValidatedPackage& package,
                                                     const SegmentSource source,
                                                     const ApplicationMemory memory,
                                                     ApplicationMemoryPlan& plan,
                                                     const ApplicationPlacement placement) {
    const ApplicationMemoryResult planned = plan_application_memory(package, placement);
    if (!planned.valid()) return planned.error;
    if (source.read == nullptr || memory.write == nullptr || memory.zero == nullptr) {
        return ApplicationMemoryError::invalid_layout;
    }
    plan = planned.plan;

    constexpr std::uint32_t arena_size =
        CALC_CAPP_APP_RAM_LIMIT_V0 - CALC_CAPP_APP_RAM_ADDRESS_V0;
    if (!memory.zero(memory.context, CALC_CAPP_APP_RAM_ADDRESS_V0, arena_size)) {
        return ApplicationMemoryError::memory_write;
    }

    const auto copy_segment = [&](const CalcCappSegmentV0& segment) {
        std::array<std::uint8_t, 256> chunk{};
        std::uint32_t copied = 0U;
        while (copied < segment.file_size) {
            const std::uint32_t remaining = segment.file_size - copied;
            const std::uint32_t count = std::min<std::uint32_t>(
                remaining, static_cast<std::uint32_t>(chunk.size()));
            const auto bytes = std::span<std::uint8_t>(chunk).first(count);
            if (!source.read(source.context, segment.file_offset + copied, bytes))
                return ApplicationMemoryError::source_read;
            if (!memory.write(memory.context, segment.memory_address + copied, bytes))
                return ApplicationMemoryError::memory_write;
            copied += count;
        }
        return ApplicationMemoryError::none;
    };
    if (placement == ApplicationPlacement::sram) {
        const auto copied = copy_segment(plan.executable_image);
        if (copied != ApplicationMemoryError::none) return copied;
    }
    const auto copied = copy_segment(plan.initialized_data);
    if (copied != ApplicationMemoryError::none) return copied;
    return ApplicationMemoryError::none;
}

}  // namespace calc::capp
