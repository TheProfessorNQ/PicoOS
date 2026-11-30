#pragma once
#include <calc/api.h>
namespace picoos::ota {
CalcResult run_resident_download(const CalcApi& api, bool controller, bool preview, uint32_t installed);
}
