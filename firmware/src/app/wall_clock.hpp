#ifndef CALC_FIRMWARE_APP_WALL_CLOCK_HPP
#define CALC_FIRMWARE_APP_WALL_CLOCK_HPP

#include <calc/api.h>
#include <pico/mutex.h>

#include <cstdint>
namespace picoos::stm32 { struct HardwareRtcSnapshot; }

namespace calc::app {
struct ControllerClockIo {
    void* context{};
    bool (*read)(void*, picoos::stm32::HardwareRtcSnapshot&){};
    bool (*set)(void*, std::uint32_t){};
};

class WallClock final {
public:
    WallClock();

    [[nodiscard]] const CalcTimeApi* api() const { return &api_; }
    // Presentation only: never resets the timer or changes source/known flags.
    [[nodiscard]] CalcResult set_utc_offset(std::int32_t utc_offset_minutes);
    [[nodiscard]] CalcResult set_manual(std::int64_t unix_seconds,
                                        std::uint32_t nanoseconds,
                                        std::int32_t utc_offset_minutes);
    [[nodiscard]] CalcResult set_network(std::int64_t unix_seconds,
                                         std::uint32_t nanoseconds);
    void set_unknown();
    // Saved manual time is only a boot fallback, never a fresh RTC seed.
    CalcResult set_saved(std::int64_t seconds, std::int32_t offset);
    void sync_controller(ControllerClockIo io);
    // Thread-safe shutdown barrier: only fresh manual/network revisions need
    // persistence. A saved fallback is never written over retained RTC time.
    [[nodiscard]] bool controller_sync_pending();

private:
    static CalcResult read(void* context, CalcWallClock* clock);
    [[nodiscard]] CalcResult set(std::int64_t unix_seconds, std::uint32_t nanoseconds,
                                 std::int32_t utc_offset_minutes, std::uint32_t flags);

    std::int32_t utc_offset_minutes_{};
    std::uint32_t flags_{};
    bool known_{};
    CalcTimeApi api_{};
    mutex_t mutex_{};
    std::uint64_t next_sync_{};
    std::uint32_t revision_{}, synced_revision_{}, pending_revision_{};
    bool restored_{};
};

}  // namespace calc::app

#endif
