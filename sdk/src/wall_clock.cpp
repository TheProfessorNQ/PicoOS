#include <calc/wall_clock.hpp>

#include <limits>

namespace calc::time {
namespace {

std::int64_t days_from_civil(int year, unsigned month, unsigned day) {
    year -= month <= 2U ? 1 : 0;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned year_of_era = static_cast<unsigned>(year - era * 400);
    const int adjusted_month = static_cast<int>(month) + (month > 2U ? -3 : 9);
    const unsigned day_of_year = (153U * static_cast<unsigned>(adjusted_month) + 2U) / 5U +
                                 day - 1U;
    const unsigned day_of_era = year_of_era * 365U + year_of_era / 4U -
                                year_of_era / 100U + day_of_year;
    return static_cast<std::int64_t>(era) * 146097 + static_cast<std::int64_t>(day_of_era) -
           719468;
}

void civil_from_days(const std::int64_t days, int& year, unsigned& month, unsigned& day) {
    const std::int64_t shifted = days + 719468;
    const std::int64_t era = (shifted >= 0 ? shifted : shifted - 146096) / 146097;
    const unsigned day_of_era = static_cast<unsigned>(shifted - era * 146097);
    const unsigned year_of_era = (day_of_era - day_of_era / 1460U + day_of_era / 36524U -
                                  day_of_era / 146096U) / 365U;
    year = static_cast<int>(year_of_era) + static_cast<int>(era * 400);
    const unsigned day_of_year = day_of_era -
                                 (365U * year_of_era + year_of_era / 4U - year_of_era / 100U);
    const unsigned month_prime = (5U * day_of_year + 2U) / 153U;
    day = day_of_year - (153U * month_prime + 2U) / 5U + 1U;
    month = static_cast<unsigned>(static_cast<int>(month_prime) +
                                  (month_prime < 10U ? 3 : -9));
    year += month <= 2U ? 1 : 0;
}

bool leap(const int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

unsigned days_in_month(const int year, const unsigned month) {
    constexpr unsigned lengths[] = {31U, 28U, 31U, 30U, 31U, 30U,
                                    31U, 31U, 30U, 31U, 30U, 31U};
    return month == 2U && leap(year) ? 29U : lengths[month - 1U];
}

bool digits(const std::string_view text, const std::size_t offset,
            const std::size_t count, unsigned& value) {
    value = 0U;
    for (std::size_t index = 0U; index < count; ++index) {
        const char character = text[offset + index];
        if (character < '0' || character > '9') return false;
        value = value * 10U + static_cast<unsigned>(character - '0');
    }
    return true;
}

}  // namespace

bool valid_utc_offset(const std::int32_t minutes) {
    return minutes >= -14 * 60 && minutes <= 14 * 60;
}

std::array<char, 7> utc_offset_text(const std::int32_t minutes) {
    if (!valid_utc_offset(minutes)) return {'-', '-', ':', '-', '-', '\0', '\0'};
    const auto magnitude = static_cast<unsigned>(minutes < 0 ? -minutes : minutes);
    const unsigned hours = magnitude / 60U;
    const unsigned remainder = magnitude % 60U;
    return {minutes < 0 ? '-' : '+', static_cast<char>('0' + hours / 10U),
            static_cast<char>('0' + hours % 10U), ':',
            static_cast<char>('0' + remainder / 10U),
            static_cast<char>('0' + remainder % 10U), '\0'};
}

bool WallClockModel::set(const std::int64_t unix_seconds, const std::uint32_t nanoseconds,
                         const std::int32_t utc_offset_minutes, const std::uint32_t flags,
                         const std::uint64_t monotonic_microseconds) {
    if (unix_seconds < 0 || nanoseconds >= 1'000'000'000U ||
        !valid_utc_offset(utc_offset_minutes)) {
        return false;
    }
    unix_seconds_ = unix_seconds;
    nanoseconds_ = nanoseconds;
    utc_offset_minutes_ = utc_offset_minutes;
    flags_ = flags | CALC_WALL_CLOCK_KNOWN;
    monotonic_microseconds_ = monotonic_microseconds;
    known_ = true;
    return true;
}

void WallClockModel::clear() {
    *this = {};
}

bool WallClockModel::get(const std::uint64_t monotonic_microseconds,
                         CalcWallClock& output) const {
    output = {static_cast<std::uint32_t>(sizeof(CalcWallClock)), CALC_WALL_CLOCK_NONE,
              0, 0U, 0};
    if (!known_ || monotonic_microseconds < monotonic_microseconds_) {
        return false;
    }
    const std::uint64_t elapsed_us = monotonic_microseconds - monotonic_microseconds_;
    const std::uint64_t extra_seconds = elapsed_us / 1'000'000U;
    if (extra_seconds > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() -
                                                   unix_seconds_)) {
        return false;
    }
    const std::uint64_t subsecond_ns =
        static_cast<std::uint64_t>(nanoseconds_) + (elapsed_us % 1'000'000U) * 1'000U;
    output.flags = flags_;
    output.unix_seconds = unix_seconds_ + static_cast<std::int64_t>(extra_seconds) +
                          static_cast<std::int64_t>(subsecond_ns / 1'000'000'000U);
    output.nanoseconds = static_cast<std::uint32_t>(subsecond_ns % 1'000'000'000U);
    output.utc_offset_minutes = utc_offset_minutes_;
    return true;
}

std::array<char, 6> local_hhmm(const CalcWallClock& clock) {
    std::array<char, 6> text{'-', '-', ':', '-', '-', '\0'};
    if ((clock.flags & CALC_WALL_CLOCK_KNOWN) == 0U ||
        !valid_utc_offset(clock.utc_offset_minutes)) {
        return text;
    }
    constexpr std::int64_t seconds_per_day = 86'400;
    std::int64_t local = clock.unix_seconds +
                         static_cast<std::int64_t>(clock.utc_offset_minutes) * 60;
    local %= seconds_per_day;
    if (local < 0) local += seconds_per_day;
    const auto hour = static_cast<unsigned>(local / 3'600);
    const auto minute = static_cast<unsigned>((local / 60) % 60);
    text[0] = static_cast<char>('0' + hour / 10U);
    text[1] = static_cast<char>('0' + hour % 10U);
    text[3] = static_cast<char>('0' + minute / 10U);
    text[4] = static_cast<char>('0' + minute % 10U);
    return text;
}

std::array<char, 17> local_datetime(const CalcWallClock& clock) {
    std::array<char, 17> text{'-', '-', '-', '-', '-', '-', '-', '-', '-', '-', ' ', '-',
                              '-', ':', '-', '-', '\0'};
    if ((clock.flags & CALC_WALL_CLOCK_KNOWN) == 0U ||
        !valid_utc_offset(clock.utc_offset_minutes)) return text;
    constexpr std::int64_t seconds_per_day = 86'400;
    const std::int64_t local = clock.unix_seconds +
                               static_cast<std::int64_t>(clock.utc_offset_minutes) * 60;
    std::int64_t days = local / seconds_per_day;
    std::int64_t day_seconds = local % seconds_per_day;
    if (day_seconds < 0) {
        day_seconds += seconds_per_day;
        --days;
    }
    int year{};
    unsigned month{};
    unsigned day{};
    civil_from_days(days, year, month, day);
    if (year < 0 || year > 9999) return text;
    const unsigned hour = static_cast<unsigned>(day_seconds / 3'600);
    const unsigned minute = static_cast<unsigned>((day_seconds / 60) % 60);
    text[0] = static_cast<char>('0' + (year / 1000) % 10);
    text[1] = static_cast<char>('0' + (year / 100) % 10);
    text[2] = static_cast<char>('0' + (year / 10) % 10);
    text[3] = static_cast<char>('0' + year % 10);
    text[4] = '-';
    text[5] = static_cast<char>('0' + month / 10U);
    text[6] = static_cast<char>('0' + month % 10U);
    text[7] = '-';
    text[8] = static_cast<char>('0' + day / 10U);
    text[9] = static_cast<char>('0' + day % 10U);
    text[10] = ' ';
    text[11] = static_cast<char>('0' + hour / 10U);
    text[12] = static_cast<char>('0' + hour % 10U);
    text[13] = ':';
    text[14] = static_cast<char>('0' + minute / 10U);
    text[15] = static_cast<char>('0' + minute % 10U);
    text[16] = '\0';
    return text;
}

bool parse_local_datetime(const std::string_view text, const std::int32_t utc_offset_minutes,
                          std::int64_t& unix_seconds) {
    if (text.size() != 16U || text[4] != '-' || text[7] != '-' || text[10] != ' ' ||
        text[13] != ':' || !valid_utc_offset(utc_offset_minutes)) return false;
    unsigned year{};
    unsigned month{};
    unsigned day{};
    unsigned hour{};
    unsigned minute{};
    if (!digits(text, 0U, 4U, year) || !digits(text, 5U, 2U, month) ||
        !digits(text, 8U, 2U, day) || !digits(text, 11U, 2U, hour) ||
        !digits(text, 14U, 2U, minute) || year < 1970U || year > 9999U ||
        month < 1U || month > 12U || day < 1U ||
        day > days_in_month(static_cast<int>(year), month) || hour > 23U || minute > 59U)
        return false;
    const std::int64_t local_seconds =
        days_from_civil(static_cast<int>(year), month, day) * 86'400 +
        static_cast<std::int64_t>(hour) * 3'600 + static_cast<std::int64_t>(minute) * 60;
    const std::int64_t result = local_seconds -
                                static_cast<std::int64_t>(utc_offset_minutes) * 60;
    if (result < 0) return false;
    unix_seconds = result;
    return true;
}

}  // namespace calc::time
