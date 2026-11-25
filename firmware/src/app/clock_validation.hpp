#pragma once
#include "app/wall_clock.hpp"
namespace calc::app {
// Restricted diagnostic; changes only temporary presentation offsets, restores
// the original on every path, and never changes UTC or persisted settings.
CalcResult run_clock_validation(WallClock& clock);
}
