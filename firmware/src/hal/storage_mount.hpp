#pragma once
#include <ff.h>
#include <array>

namespace calc::hal {
// No clients may own this volume yet. This helper never writes or formats it.
inline FRESULT mount_startup_volume(FATFS& filesystem, const char*& phase) {
    phase = "mount";
    FRESULT result = f_mount(&filesystem, "0:", 1);
    for (const char* path : std::array{"0:/", "0:/apps"}) {
        if (result != FR_OK) break;
        phase = path;
        DIR directory{};
        result = f_opendir(&directory, path);
        if (path[3] != '\0' && (result == FR_NO_PATH || result == FR_NO_FILE)) {
            result = FR_OK;
            break;
        }
        if (result == FR_OK) {
            FILINFO first{};
            result = f_readdir(&directory, &first);
            const auto closed = f_closedir(&directory);
            if (result == FR_OK) result = closed;
        }
    }
    if (result != FR_OK) static_cast<void>(f_mount(nullptr, "0:", 0));
    else phase = "ready";
    return result;
}
}
