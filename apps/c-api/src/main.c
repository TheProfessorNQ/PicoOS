#include <calc/api.h>

#include <stddef.h>
#include <stdint.h>

static volatile uint32_t initialized_marker = UINT32_C(0x43414249);

CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api, const CalcLaunchInfo* launch) {
    const size_t api_v0_1_size = offsetof(CalcApi, input) + sizeof(api->input);
    if (api == NULL || launch == NULL || api->struct_size < api_v0_1_size ||
        !calc_abi_is_compatible((CALC_ABI_VERSION_MAJOR << 16U) | 1U, api->abi_version) ||
        api->display == NULL || api->display->struct_size < CALC_DISPLAY_API_V0_1_SIZE ||
        api->display->clear == NULL || api->display->draw_text == NULL ||
        api->display->present == NULL) {
        return CALC_ERROR_INCOMPATIBLE_ABI;
    }
    if (initialized_marker != UINT32_C(0x43414249)) return CALC_ERROR_IO;
    initialized_marker += 1U;
    CalcResult result = api->display->clear(api->display->context,
                                            CALC_COLOR_RGB(8, 12, 22));
    if (result == CALC_OK)
        result = api->display->draw_text(api->display->context, 28, 82, "PURE C11", 8U,
                                         CALC_COLOR_RGB(16, 108, 255), 3U);
    if (result == CALC_OK)
        result = api->display->draw_text(api->display->context, 28, 145,
                                         "C ABI PASS", 10U,
                                         CALC_COLOR_RGB(70, 210, 120), 2U);
    if (result == CALC_OK) result = api->display->present(api->display->context);
    return result;
}
