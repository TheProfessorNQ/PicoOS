#pragma once
#include <calc/input_policy.hpp>
namespace calc::hal { class Display; }
namespace calc::remote_ui {
void feed(char c,hal::Display& display,bool available);
void poll(hal::Display& display);
bool take(input::Event& event);
bool active();
}
