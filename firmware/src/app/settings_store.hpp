#ifndef CALC_FIRMWARE_APP_SETTINGS_STORE_HPP
#define CALC_FIRMWARE_APP_SETTINGS_STORE_HPP

#include <calc/settings.hpp>

namespace calc::app {

enum class SettingsLoadStatus { loaded, defaulted, io_error, invalid };

class SettingsStore final {
public:
    [[nodiscard]] SettingsLoadStatus load(settings::Values& values);
    [[nodiscard]] bool save(settings::Values& values);
};

}  // namespace calc::app

#endif
