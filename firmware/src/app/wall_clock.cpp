#include "app/wall_clock.hpp"
#include <picoos/stm32/f103_rtc.hpp>

#include <calc/wall_clock.hpp>

#include <pico/aon_timer.h>
#include <pico/time.h>

#include <ctime>
#include <limits>

namespace calc::app {
namespace {
class ClockLock final {
public:
    explicit ClockLock(mutex_t& mutex) : mutex_(mutex) { mutex_enter_blocking(&mutex_); }
    ~ClockLock() { mutex_exit(&mutex_); }
private:
    mutex_t& mutex_;
};
}

WallClock::WallClock() {
    mutex_init(&mutex_);
    api_ = {static_cast<std::uint32_t>(sizeof(CalcTimeApi)), this, read};
}

CalcResult WallClock::set_utc_offset(const std::int32_t minutes) {
    if (!time::valid_utc_offset(minutes)) return CALC_ERROR_INVALID_ARGUMENT;
    const ClockLock lock(mutex_);
    utc_offset_minutes_ = minutes;
    return CALC_OK;
}

CalcResult WallClock::set_manual(const std::int64_t unix_seconds,
                                 const std::uint32_t nanoseconds,
                                 const std::int32_t utc_offset_minutes) {
    const ClockLock lock(mutex_);
    const auto result = set(unix_seconds, nanoseconds, utc_offset_minutes,
                            CALC_WALL_CLOCK_MANUALLY_SET);
    if (result == CALC_OK && ++revision_ == 0) ++revision_;
    return result;
}

CalcResult WallClock::set_network(const std::int64_t unix_seconds,
                                  const std::uint32_t nanoseconds) {
    const ClockLock lock(mutex_);
    const auto result = set(unix_seconds, nanoseconds, utc_offset_minutes_,
                            CALC_WALL_CLOCK_NETWORK_SYNCHRONIZED);
    if (result == CALC_OK && ++revision_ == 0) ++revision_;
    return result;
}

CalcResult WallClock::set_saved(std::int64_t seconds, std::int32_t offset) {
    const ClockLock lock(mutex_);
    if (revision_ != 0 || restored_) return CALC_OK; // Late SD recovery cannot undo a newer clock.
    return set(seconds, 0, offset, CALC_WALL_CLOCK_MANUALLY_SET);
}

bool WallClock::controller_sync_pending() {
    const ClockLock lock(mutex_);
    return known_ && revision_ != 0 && synced_revision_ != revision_;
}

void WallClock::sync_controller(ControllerClockIo io) {
    // Single maintenance-task owner. Never hold clock mutex across the I2C lock.
    const auto now = time_us_64();
    if (!io.read || !io.set || now < next_sync_) return;
    next_sync_ = now + 1'000'000U;
    picoos::stm32::HardwareRtcSnapshot rtc{};
    if (!io.read(io.context, rtc) || rtc.oscillator != 1 || rtc.pending) return;
    std::uint32_t revision{};
    timespec current{};
    {
        const ClockLock lock(mutex_);
        if (revision_ == 0) {
            if (!restored_ && rtc.valid && set(rtc.seconds, 0, utc_offset_minutes_, 0) == CALC_OK)
                restored_ = true;
            return;
        }
        if (!known_ || synced_revision_ == revision_ || !aon_timer_get_time(&current) ||
            current.tv_sec < picoos::stm32::F103Rtc::first_second ||
            current.tv_sec > picoos::stm32::F103Rtc::last_second) return;
        revision = revision_;
        const auto difference = static_cast<std::int64_t>(rtc.seconds) - current.tv_sec;
        if (pending_revision_ == revision && rtc.valid && difference >= -2 && difference <= 2) {
            synced_revision_ = revision;
            pending_revision_ = 0;
            return;
        }
    }
    // A set acknowledgement only queues the write. A subsequent coherent read
    // confirms it; failed writes cannot be reported as synchronized.
    if (io.set(io.context, static_cast<std::uint32_t>(current.tv_sec))) {
        const ClockLock lock(mutex_);
        pending_revision_ = revision;
    }
}

void WallClock::set_unknown() {
    const ClockLock lock(mutex_);
    known_ = false;
    flags_ = CALC_WALL_CLOCK_NONE;
    restored_ = false;
}

CalcResult WallClock::set(const std::int64_t unix_seconds, const std::uint32_t nanoseconds,
                          const std::int32_t utc_offset_minutes,
                          const std::uint32_t flags) {
    if (unix_seconds < 0 || nanoseconds >= 1'000'000'000U ||
        !time::valid_utc_offset(utc_offset_minutes) ||
        unix_seconds > std::numeric_limits<time_t>::max()) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const timespec value{static_cast<time_t>(unix_seconds),
                         static_cast<long>(nanoseconds)};
    const bool set_result = aon_timer_is_running() ? aon_timer_set_time(&value)
                                                    : aon_timer_start(&value);
    if (!set_result) return CALC_ERROR_IO;
    utc_offset_minutes_ = utc_offset_minutes;
    flags_ = flags | CALC_WALL_CLOCK_KNOWN;
    known_ = true;
    return CALC_OK;
}

CalcResult WallClock::read(void* context, CalcWallClock* clock) {
    if (clock == nullptr || clock->struct_size < sizeof(CalcWallClock)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    auto& self = *static_cast<WallClock*>(context);
    const ClockLock lock(self.mutex_);
    clock->flags = CALC_WALL_CLOCK_NONE;
    clock->unix_seconds = 0;
    clock->nanoseconds = 0U;
    clock->utc_offset_minutes = 0;
    if (!self.known_) return CALC_ERROR_WOULD_BLOCK;
    timespec value{};
    if (!aon_timer_get_time(&value) || value.tv_sec < 0 || value.tv_nsec < 0 ||
        value.tv_nsec >= 1'000'000'000L) {
        self.known_ = false;
        self.flags_ = CALC_WALL_CLOCK_NONE;
        return CALC_ERROR_IO;
    }
    clock->flags = self.flags_;
    clock->unix_seconds = static_cast<std::int64_t>(value.tv_sec);
    clock->nanoseconds = static_cast<std::uint32_t>(value.tv_nsec);
    clock->utc_offset_minutes = self.utc_offset_minutes_;
    return CALC_OK;
}

}  // namespace calc::app
