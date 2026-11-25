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

constexpr std::uint32_t sd_initial_hz = 250'000;
constexpr std::uint32_t sd_transfer_hz = 12'000'000;
constexpr std::uint8_t command_idle = 0;
constexpr std::uint8_t command_send_if_condition = 8;
constexpr std::uint8_t command_send_csd = 9;
constexpr std::uint8_t command_set_block_length = 16;
constexpr std::uint8_t command_read_single_block = 17;
constexpr std::uint8_t command_write_single_block = 24;
constexpr std::uint8_t command_application = 55;
constexpr std::uint8_t command_read_ocr = 58;
constexpr std::uint8_t application_command_initialize = 41;
constexpr std::uint8_t data_token = 0xfe;
constexpr std::uint8_t r1_idle = 0x01;

class SdSpiCard final {
public:
    void configure_bus() {
        spi_init(spi0, sd_initial_hz);
        spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
        gpio_set_function(calc::hal::board::sd_miso_pin, GPIO_FUNC_SPI);
        gpio_set_function(calc::hal::board::sd_sck_pin, GPIO_FUNC_SPI);
        gpio_set_function(calc::hal::board::sd_mosi_pin, GPIO_FUNC_SPI);
        gpio_pull_up(calc::hal::board::sd_miso_pin);

        gpio_init(calc::hal::board::sd_cs_pin);
        gpio_set_dir(calc::hal::board::sd_cs_pin, GPIO_OUT);
        gpio_set_drive_strength(calc::hal::board::sd_cs_pin, GPIO_DRIVE_STRENGTH_8MA);
        gpio_put(calc::hal::board::sd_cs_pin, true);
        configured_ = true;
        initialized_ = false;
    }

    [[nodiscard]] bool initialize() {
        if (!configured_) {
            configure_bus();
        }

        initialized_ = false;
        block_addressed_ = false;
        spi_set_baudrate(spi0, sd_initial_hz);

        gpio_put(calc::hal::board::sd_cs_pin, true);
        for (int index = 0; index < 10; ++index) {
            static_cast<void>(transfer(0xff));
        }

        const absolute_time_t idle_deadline = make_timeout_time_ms(1'000);
        std::uint8_t response = 0xff;
        do {
            response = send_command(command_idle, 0, 0x95);
            deselect();
        } while (response != r1_idle && !time_reached(idle_deadline));
        if (response != r1_idle) {
            return false;
        }

        bool version_two = false;
        response = send_command(command_send_if_condition, 0x0000'01aa, 0x87);
        if (response == r1_idle) {
            std::array<std::uint8_t, 4> condition{};
            read_bytes(condition.data(), condition.size());
            version_two = condition[2] == 0x01 && condition[3] == 0xaa;
        } else if ((response & 0x04U) == 0U) {
            deselect();
            return false;
        }
        deselect();

        const absolute_time_t initialize_deadline = make_timeout_time_ms(2'000);
        do {
            const std::uint8_t prefix = send_command(command_application, 0, 0x01);
            deselect();
            if (prefix > r1_idle) {
                return false;
            }
            response = send_command(application_command_initialize,
                                    version_two ? 0x4000'0000U : 0U, 0x01);
            deselect();
        } while (response != 0 && !time_reached(initialize_deadline));
        if (response != 0) {
            return false;
        }

        response = send_command(command_read_ocr, 0, 0x01);
        if (response != 0) {
            deselect();
            return false;
        }
        std::array<std::uint8_t, 4> operating_conditions{};
        read_bytes(operating_conditions.data(), operating_conditions.size());
        block_addressed_ = version_two && (operating_conditions[0] & 0x40U) != 0U;
        deselect();

        if (!block_addressed_) {
            response = send_command(command_set_block_length, 512, 0x01);
            deselect();
            if (response != 0) {
                return false;
            }
        }

        spi_set_baudrate(spi0, sd_transfer_hz);
        initialized_ = true;
        return true;
    }

    [[nodiscard]] bool initialized() const {
        return initialized_;
    }

    [[nodiscard]] bool read_sectors(std::uint8_t* destination, std::uint32_t sector,
                                    std::uint32_t count) {
        if (!initialized_ || destination == nullptr || count == 0U) {
            return false;
        }
        for (std::uint32_t index = 0; index < count; ++index) {
            const std::uint32_t address = block_addressed_
                                              ? sector + index
                                              : (sector + index) * 512U;
            if (send_command(command_read_single_block, address, 0x01) != 0 ||
                !read_data_block(destination + index * 512U, 512)) {
                deselect();
                return false;
            }
            deselect();
        }
        return true;
    }

    [[nodiscard]] bool write_sectors(const std::uint8_t* source, std::uint32_t sector,
                                     std::uint32_t count) {
        if (!initialized_ || source == nullptr || count == 0U) {
            return false;
        }
        for (std::uint32_t index = 0; index < count; ++index) {
            const std::uint32_t address = block_addressed_
                                              ? sector + index
                                              : (sector + index) * 512U;
            if (send_command(command_write_single_block, address, 0x01) != 0) {
                deselect();
                return false;
            }
            static_cast<void>(transfer(data_token));
            write_bytes(source + index * 512U, 512);
            static_cast<void>(transfer(0xff));
            static_cast<void>(transfer(0xff));
            const std::uint8_t data_response = static_cast<std::uint8_t>(transfer(0xff) & 0x1fU);
            if (data_response != 0x05U || !wait_ready(500)) {
                deselect();
                return false;
            }
            deselect();
        }
        return true;
    }

    [[nodiscard]] bool synchronize() {
        if (!initialized_ || !select()) {
            deselect();
            return false;
        }
        const bool ready = wait_ready(500);
        deselect();
        return ready;
    }

    [[nodiscard]] bool sector_count(std::uint32_t& count) {
        count = 0;
        if (!initialized_ || send_command(command_send_csd, 0, 0x01) != 0) {
            deselect();
            return false;
        }

        std::array<std::uint8_t, 16> csd{};
        const bool read = read_data_block(csd.data(), csd.size());
        deselect();
        if (!read) {
            return false;
        }

        if ((csd[0] & 0xc0U) == 0x40U) {
            const std::uint32_t size =
                (static_cast<std::uint32_t>(csd[7] & 0x3fU) << 16U) |
                (static_cast<std::uint32_t>(csd[8]) << 8U) |
                static_cast<std::uint32_t>(csd[9]);
            count = (size + 1U) * 1024U;
            return true;
        }

        const std::uint32_t read_block_length = csd[5] & 0x0fU;
        const std::uint32_t size =
            (static_cast<std::uint32_t>(csd[6] & 0x03U) << 10U) |
            (static_cast<std::uint32_t>(csd[7]) << 2U) |
            (static_cast<std::uint32_t>(csd[8] & 0xc0U) >> 6U);
        const std::uint32_t multiplier =
            (static_cast<std::uint32_t>(csd[9] & 0x03U) << 1U) |
            (static_cast<std::uint32_t>(csd[10] & 0x80U) >> 7U);
        const std::uint64_t bytes =
            static_cast<std::uint64_t>(size + 1U) * (1ULL << (multiplier + 2U)) *
            (1ULL << read_block_length);
        count = static_cast<std::uint32_t>(bytes / 512U);
        return count != 0U;
    }

private:
    [[nodiscard]] std::uint8_t transfer(std::uint8_t outgoing) const {
        std::uint8_t incoming{};
        spi_write_read_blocking(spi0, &outgoing, &incoming, 1);
        return incoming;
    }

    void read_bytes(std::uint8_t* destination, std::size_t size) const {
        spi_read_blocking(spi0, 0xff, destination, size);
    }

    void write_bytes(const std::uint8_t* source, std::size_t size) const {
        spi_write_blocking(spi0, source, size);
    }

    [[nodiscard]] bool wait_ready(std::uint32_t timeout_ms) const {
        const absolute_time_t deadline = make_timeout_time_ms(timeout_ms);
        do {
            if (transfer(0xff) == 0xff) {
                return true;
            }
        } while (!time_reached(deadline));
        return false;
    }

    [[nodiscard]] bool select() const {
        gpio_put(calc::hal::board::sd_cs_pin, false);
        if (wait_ready(500)) {
            return true;
        }
        gpio_put(calc::hal::board::sd_cs_pin, true);
        return false;
    }

    void deselect() const {
        gpio_put(calc::hal::board::sd_cs_pin, true);
        static_cast<void>(transfer(0xff));
    }

    [[nodiscard]] std::uint8_t send_command(std::uint8_t command, std::uint32_t argument,
                                            std::uint8_t crc) const {
        deselect();
        if (!select()) {
            return 0xff;
        }

        const std::array<std::uint8_t, 6> packet = {
            static_cast<std::uint8_t>(0x40U | command),
            static_cast<std::uint8_t>(argument >> 24U),
            static_cast<std::uint8_t>(argument >> 16U),
            static_cast<std::uint8_t>(argument >> 8U),
            static_cast<std::uint8_t>(argument), crc};
        write_bytes(packet.data(), packet.size());

        for (int attempt = 0; attempt < 10; ++attempt) {
            const std::uint8_t response = transfer(0xff);
            if ((response & 0x80U) == 0U) {
                return response;
            }
        }
        return 0xff;
    }

    [[nodiscard]] bool read_data_block(std::uint8_t* destination, std::size_t size) const {
        const absolute_time_t deadline = make_timeout_time_ms(200);
        std::uint8_t token = 0xff;
        do {
            token = transfer(0xff);
        } while (token == 0xff && !time_reached(deadline));
        if (token != data_token) {
            return false;
        }

        read_bytes(destination, size);
        static_cast<void>(transfer(0xff));
        static_cast<void>(transfer(0xff));
        return true;
    }

    bool configured_{};
    bool initialized_{};
    bool block_addressed_{};
};

SdSpiCard card;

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

extern "C" DSTATUS disk_status(BYTE physical_drive) {
    if (physical_drive != 0U || !card.initialized()) {
        return STA_NOINIT;
    }
    return 0;
}

extern "C" DSTATUS disk_initialize(BYTE physical_drive) {
    if (physical_drive != 0U) {
        return STA_NOINIT;
    }
    return card.initialize() ? 0 : STA_NOINIT;
}

extern "C" DRESULT disk_read(BYTE physical_drive, BYTE* buffer, LBA_t sector, UINT count) {
    if (physical_drive != 0U || buffer == nullptr || count == 0U ||
        sector > UINT32_MAX) {
        return RES_PARERR;
    }
    return card.read_sectors(buffer, static_cast<std::uint32_t>(sector), count)
               ? RES_OK
               : RES_ERROR;
}

extern "C" DRESULT disk_write(BYTE physical_drive, const BYTE* buffer, LBA_t sector,
                               UINT count) {
    if (physical_drive != 0U || buffer == nullptr || count == 0U ||
        sector > UINT32_MAX) {
        return RES_PARERR;
    }
    return card.write_sectors(buffer, static_cast<std::uint32_t>(sector), count)
               ? RES_OK
               : RES_ERROR;
}

extern "C" DRESULT disk_ioctl(BYTE physical_drive, BYTE command, void* buffer) {
    if (physical_drive != 0U) {
        return RES_PARERR;
    }
    switch (command) {
        case CTRL_SYNC:
            return card.synchronize() ? RES_OK : RES_ERROR;
        case GET_SECTOR_COUNT: {
            if (buffer == nullptr) {
                return RES_PARERR;
            }
            std::uint32_t count{};
            if (!card.sector_count(count)) {
                return RES_ERROR;
            }
            *static_cast<LBA_t*>(buffer) = count;
            return RES_OK;
        }
        case GET_SECTOR_SIZE:
            if (buffer == nullptr) {
                return RES_PARERR;
            }
            *static_cast<WORD*>(buffer) = 512;
            return RES_OK;
        case GET_BLOCK_SIZE:
            if (buffer == nullptr) {
                return RES_PARERR;
            }
            *static_cast<DWORD*>(buffer) = 1;
            return RES_OK;
        default:
            return RES_PARERR;
    }
}

namespace calc::hal {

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
    card.configure_bus();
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
