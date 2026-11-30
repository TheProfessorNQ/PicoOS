#pragma once
#include <calc/api.h>
namespace picoos::ota {
CalcResult download_from_settings(const CalcApi& api, bool controller_target, bool preview, uint32_t installed);
}
