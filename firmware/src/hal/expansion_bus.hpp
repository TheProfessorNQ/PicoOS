#ifndef CALC_FIRMWARE_EXPANSION_BUS_HPP
#define CALC_FIRMWARE_EXPANSION_BUS_HPP
#include <calc/expansion_bus.hpp>
namespace calc::hal {
// Call once before starting tasks on a PicoCalc, not on bare-board lab images.
void initialize_expansion_safety();
// Defaults to unknown. There is deliberately no app/config-file admission
// route yet; physical profiles remain disabled until restricted validation.
expansion::Coordinator& expansion_bus();
}
#endif
