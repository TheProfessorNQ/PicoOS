#include <calc/api.h>

#include <cstdint>
#include <string_view>

namespace {

volatile std::uint32_t initialized_data = 0x13579bdfU;
volatile std::uint32_t zero_data;
volatile std::uint32_t constructor_data;
volatile std::uint32_t destructor_data;

class Probe final {
public:
    Probe() { constructor_data = 0x43544f52U; }
    ~Probe() { destructor_data = 0x44544f52U; }
};

Probe probe;

CalcResult draw(const CalcDisplayApi& display, int y, std::string_view value, CalcColor color) {
    return display.draw_text(display.context, 22, y, value.data(), value.size(), color, 2U);
}

bool check_external_memory(const CalcApi& api) {
    if (!calc_api_has_capability(&api, CALC_CAPABILITY_EXTERNAL_MEMORY)) {
        return api.memory == nullptr;
    }
    if (api.memory == nullptr || api.memory->struct_size < sizeof(CalcMemoryApi)) return false;
    CalcMemoryInfo info{};
    info.struct_size = static_cast<std::uint32_t>(sizeof(info));
    if (api.memory->query_external(api.memory->context, &info) != CALC_OK ||
        info.available_bytes < 64U || info.alignment_bytes == 0U) return false;
    CalcMemoryRegion region{};
    region.struct_size = static_cast<std::uint32_t>(sizeof(region));
    if (api.memory->acquire_external(api.memory->context, 64U, 4'096U, &region) != CALC_OK ||
        region.data == nullptr || region.size < 64U) return false;
    auto* bytes = static_cast<std::uint8_t*>(region.data);
    bytes[0] = 0x5aU;
    bytes[region.size - 1U] = 0xa5U;
    return api.memory->release_external(api.memory->context, region.data) == CALC_OK;
}

}  // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,
                                                 const CalcLaunchInfo*) {
    if (api == nullptr || api->struct_size < sizeof(CalcApi) || api->display == nullptr)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    const bool passed = initialized_data == 0x13579bdfU && zero_data == 0U &&
                        constructor_data == 0x43544f52U && destructor_data == 0U &&
                        check_external_memory(*api);
    zero_data = 1U;
    const CalcDisplayApi& display = *api->display;
    CalcResult result = display.clear(display.context, CALC_COLOR_RGB(8, 12, 22));
    if (result != CALC_OK ||
        (result = draw(display, 65, "LIFECYCLE", CALC_COLOR_RGB(16, 108, 255))) != CALC_OK ||
        (result = draw(display, 115, "DATA + BSS + CTOR", 0x00ffffffU)) != CALC_OK ||
        (result = draw(display, 165, passed ? "PASS" : "FAIL",
                       passed ? CALC_COLOR_RGB(70, 210, 120)
                              : CALC_COLOR_RGB(255, 112, 8))) != CALC_OK) return result;
    result = display.present(display.context);
    if (result != CALC_OK) return result;
    if (!passed) return CALC_ERROR_IO;
    return CALC_OK;
}
