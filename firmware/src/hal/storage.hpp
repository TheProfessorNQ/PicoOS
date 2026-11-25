#ifndef CALC_FIRMWARE_HAL_STORAGE_HPP
#define CALC_FIRMWARE_HAL_STORAGE_HPP

#include <cstddef>

#include <ff.h>

namespace calc::hal {

enum class StorageStatus {
    ready,
    no_card,
    no_filesystem,
    io_error,
};

class Storage final {
public:
    [[nodiscard]] StorageStatus initialize();
    // Shutdown-only: caller has blocked writers, joined work and closed every
    // file/directory. Failure leaves admission blocked; never cut power then.
    [[nodiscard]] bool synchronize_and_unmount(bool owners_drained);
    [[nodiscard]] std::size_t count_app_packages();
    [[nodiscard]] int last_result() const { return last_result_; }
    [[nodiscard]] const char* last_phase() const { return last_phase_; }

private:
    FATFS filesystem_{};
    bool mounted_{};
    int last_result_{};
    const char* last_phase_{"not-started"};
};

}  // namespace calc::hal

#endif
