#pragma once
#include <string_view>
namespace picoos::hid_lab {
void initialize();
void command(std::string_view text);
void poll();
}
