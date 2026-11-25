#pragma once

#include "capp_reader.hpp"

#include <string>

namespace calc::capp {

[[nodiscard]] bool read_picon(const std::string& path, IconV0& icon, std::string& error);

}  // namespace calc::capp
