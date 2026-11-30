#include "ota/resident_download.hpp"
#include "ota/settings_download.hpp"
#include "app/trampoline.h"
#include <calc/capp_format.h>
#include <mbedtls/memory_buffer_alloc.h>
#include <cstring>

namespace picoos::ota {
namespace {
// Settings holds the exclusive foreground RAM lease while this code runs.
constexpr auto arena_start = CALC_CAPP_APP_RAM_ADDRESS_V0;
constexpr auto stack_top = CALC_CAPP_APP_RAM_LIMIT_V0;
constexpr auto stack_bottom = stack_top - 32u * 1024u;
struct Download {
    const CalcApi& api;
    bool controller, preview;
    uint32_t installed;
};
CalcResult download_on_stack(void* context) {
    const auto& request = *static_cast<const Download*>(context);
    return download_from_settings(request.api, request.controller, request.preview, request.installed);
}
}
CalcResult run_resident_download(const CalcApi& api, bool controller, bool preview, uint32_t installed) {
    if (!api.tcp_stream || !api.files || !api.secure_random || !api.time) return CALC_ERROR_UNSUPPORTED;
    auto* arena = reinterpret_cast<unsigned char*>(arena_start);
    mbedtls_memory_buffer_alloc_init(arena, stack_bottom - arena_start);
    Download request{api, controller, preview, installed};
    const auto result = picoos_run_with_stack("os-update", stack_bottom, stack_top, download_on_stack, &request);
    mbedtls_memory_buffer_alloc_free();
    std::memset(arena, 0, stack_top - arena_start);
    return result;
}
}
