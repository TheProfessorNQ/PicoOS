#include "hal/storage.hpp"
#include "hal/storage_mount.hpp"
#include "hal/storage_shutdown.hpp"

#include <FreeRTOS.h>
#include <semphr.h>

#include "hal/picocalc_board.hpp"

#include <diskio.h>
#include <hardware/gpio.h>
#include <hardware/spi.h>
#include <pico/stdlib.h>

#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {
bool has_capp_extension(const char* name) {
    if (name == nullptr) {
        return false;
    }
    const std::size_t length = std::strlen(name);
    if (length < 5U) {
        return false;
    }
    constexpr char extension[] = ".capp";
    for (std::size_t index = 0; index < sizeof(extension) - 1U; ++index) {
        const auto character = static_cast<unsigned char>(name[length - 5U + index]);
        if (static_cast<char>(std::tolower(character)) != extension[index]) {
            return false;
        }
    }
    return true;
}

}  // namespace

namespace {

StaticSemaphore_t volume_mutexes[FF_VOLUMES + 1]{};
SemaphoreHandle_t volume_locks[FF_VOLUMES + 1]{};

}  // namespace

extern "C" int ff_mutex_create(int volume) {
    if (volume < 0 || volume > FF_VOLUMES) return 0;
    volume_locks[volume] = xSemaphoreCreateMutexStatic(&volume_mutexes[volume]);
    return volume_locks[volume] != nullptr;
}

extern "C" void ff_mutex_delete(int volume) {
    vSemaphoreDelete(volume_locks[volume]);
    volume_locks[volume] = nullptr;
}

extern "C" int ff_mutex_take(int volume) {
    return xSemaphoreTake(volume_locks[volume], pdMS_TO_TICKS(FF_FS_TIMEOUT)) == pdTRUE;
}

extern "C" void ff_mutex_give(int volume) {
    xSemaphoreGive(volume_locks[volume]);
}

namespace calc::hal {
void configure_sd_bus();

bool Storage::synchronize_and_unmount(bool owners_drained) {
    last_result_=unmount_quiescent_volume(owners_drained,mounted_,last_phase_);
    return last_result_==FR_OK;
}

StorageStatus Storage::initialize() {
    // Startup-only caller: no clients may own volume handles during remount.
    mounted_ = false;
    last_phase_ = "mount";
    static_cast<void>(f_mount(nullptr, "0:", 0));
#if defined(PICOOS_STORAGE_PROBE_FAILURES)
    static unsigned failures = PICOOS_STORAGE_PROBE_FAILURES;
    if (failures != 0U) {
        --failures;
        last_phase_ = "injected";
        last_result_ = FR_NOT_READY;
        return StorageStatus::no_card;
    }
#endif
    configure_sd_bus();
    const FRESULT result = mount_startup_volume(filesystem_, last_phase_);
    last_result_ = result;
    switch (result) {
        case FR_OK:
            mounted_ = true;
            last_phase_ = "ready";
            return StorageStatus::ready;
        case FR_NOT_READY:
        case FR_DISK_ERR:
            return StorageStatus::no_card;
        case FR_NO_FILESYSTEM:
            return StorageStatus::no_filesystem;
        default:
            return StorageStatus::io_error;
    }
}

std::size_t Storage::count_app_packages() {
    if (!mounted_) {
        return 0;
    }

    DIR directory{};
    if (f_opendir(&directory, "0:/apps") != FR_OK) {
        return 0;
    }

    std::size_t count = 0;
    FILINFO entry{};
    while (f_readdir(&directory, &entry) == FR_OK && entry.fname[0] != '\0') {
        if ((entry.fattrib & AM_DIR) == 0U && has_capp_extension(entry.fname)) {
            ++count;
        }
    }
    static_cast<void>(f_closedir(&directory));
    return count;
}

}  // namespace calc::hal
