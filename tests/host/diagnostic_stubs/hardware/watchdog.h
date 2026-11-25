#pragma once
inline unsigned diagnostic_watchdog_updates{};
inline void watchdog_update(){++diagnostic_watchdog_updates;}
