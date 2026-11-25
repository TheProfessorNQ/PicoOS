#pragma once

#include <calc/api.h>
#include <cstdint>
#include <optional>

namespace picoos::sim {
// UTC always comes from Windows. Launcher settings override presentation only;
// direct standalone app runs default to the host's current local offset.
class HostWallClock final {
public:
    [[nodiscard]] CalcResult set_utc_offset(std::int32_t minutes);
    [[nodiscard]] CalcResult read(CalcWallClock* clock) const;
private:
    std::optional<std::int32_t> offset_;
};
}
