#ifndef CALC_FIRMWARE_APP_UPDATE_STATUS_HPP
#define CALC_FIRMWARE_APP_UPDATE_STATUS_HPP

#include <calc/release_info.hpp>

#include <cstdint>

namespace calc::app::update {

enum class SourceState : std::uint8_t { ready, no_storage, missing, invalid, io_error };

struct Report {
    SourceState source{SourceState::missing};
    release::Version installed{};
    release::Info bundle{};
    release::Compatibility compatibility{release::Compatibility::incompatible};
};

[[nodiscard]] Report load(bool storage_ready);
[[nodiscard]] const char* short_text(const Report& report);

}  // namespace calc::app::update

#endif
