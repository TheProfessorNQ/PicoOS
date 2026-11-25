#pragma once
#include <ctime>
bool aon_timer_is_running();
bool aon_timer_start(const timespec*);
bool aon_timer_set_time(const timespec*);
bool aon_timer_get_time(timespec*);
