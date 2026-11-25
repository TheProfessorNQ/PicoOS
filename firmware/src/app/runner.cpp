#include "app/runner.hpp"

#include "app/trampoline.h"

#include <calc/capp_format.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::app {
namespace {

std::array<char, 39> data_path(
    const std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE>& application_id) {
    constexpr char digits[] = "0123456789abcdef";
    std::array<char, 39> path{};
    path[0] = '/';
    path[1] = 'd';
    path[2] = 'a';
    path[3] = 't';
    path[4] = 'a';
    path[5] = '/';
    for (std::size_t index = 0; index < application_id.size(); ++index) {
        path[6U + index * 2U] = digits[application_id[index] >> 4U];
        path[7U + index * 2U] = digits[application_id[index] & 0x0fU];
    }
    return path;
}

}  // namespace

RunResult Runner::run(const PrepareResult& prepared, const CalcApi* api,
                      const capp::ApplicationMemory memory,
                      const std::uint32_t launch_flags,
                      const ShellRestoration restoration) {
    if ((prepared.status != PrepareStatus::ready && prepared.status != PrepareStatus::reused) ||
        prepared.memory_error != capp::ApplicationMemoryError::none) {
        return {};
    }
    if (api == nullptr || api->struct_size < sizeof(CalcApi) ||
        api->abi_version < prepared.package.abi_minimum ||
        api->abi_version > prepared.package.abi_maximum || memory.zero == nullptr) {
        return {RunStatus::invalid_api, CALC_ERROR_INCOMPATIBLE_ABI};
    }
    const auto path = data_path(prepared.package.application_id);
    const CalcLaunchInfo launch_info{
        static_cast<std::uint32_t>(sizeof(CalcLaunchInfo)), launch_flags,
        prepared.package.application_id.data(), path.data(), path.size() - 1U};
    const std::uint32_t entry_address = prepared.placement == capp::ApplicationPlacement::sram
        ? CALC_CAPP_APP_RAM_ADDRESS_V0 + prepared.package.alternate_entry_offset + 1U
        : prepared.xip_address + prepared.package.entry_offset + 1U;
    const PicoOsAppCall call{entry_address, prepared.memory_plan.stack_bottom,
                            prepared.memory_plan.stack_top, api, &launch_info};
    const CalcResult result = picoos_call_with_stack(&call);

    constexpr std::uint32_t arena_size =
        CALC_CAPP_APP_RAM_LIMIT_V0 - CALC_CAPP_APP_RAM_ADDRESS_V0;
    const bool shell_restored =
        restoration.restore == nullptr || restoration.restore(restoration.context);
    const bool memory_cleared =
        shell_restored && memory.zero(memory.context, CALC_CAPP_APP_RAM_ADDRESS_V0, arena_size);
    if (!shell_restored || !memory_cleared) {
        return {RunStatus::cleanup_failed, result};
    }
    return {RunStatus::returned, result};
}

}  // namespace calc::app
