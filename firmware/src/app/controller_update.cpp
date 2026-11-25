#include "app/controller_update.hpp"
#include "hal/picocalc_board.hpp"
#include "hal/controller_i2c.hpp"
#include "hal/storage.hpp"
#include <picoos/stm32/update_entry.hpp>
#include <picoos/stm32/update_sender.hpp>
#include <picoos/stm32/protocol.h>
#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <pico/stdlib.h>
#include <ff.h>
#include <array>
#include <cstdio>
namespace calc::app {
namespace {
using namespace picoos::stm32::update;
constexpr char queued[] = "0:/shared/controller-update.pcu";
constexpr unsigned timeout_us = 500000;
// These two resident commands synchronously CRC the entire application on
// the 8 MHz recovery clock. Do not apply the small-packet deadline to them.
constexpr unsigned image_check_timeout_us = 3000000;
struct Identity { bool resident{}, application{}; std::uint32_t build{}, capabilities{}; bool unresponsive{}; };
bool transfer(const std::uint8_t* request, std::size_t n, std::uint8_t* response, std::size_t m,
              unsigned deadline_us = timeout_us) {
    return i2c_write_timeout_us(i2c1, hal::board::keyboard_i2c_address, request, n, false, deadline_us) == static_cast<int>(n) &&
        (sleep_ms(2), hal::controller_read_stopped(i2c1, hal::board::keyboard_i2c_address, response, m, deadline_us)) == static_cast<int>(m);
}
Identity identify() {
    const std::uint8_t address = 0x0F; std::uint8_t bytes[12]{};
    // Two-byte probe is safe for the factory controller's short reply.
    i2c_set_baudrate(i2c1, hal::board::keyboard_i2c_hz);
    if (!transfer(&address, 1, bytes, 2)) return {false,false,0,0,true};
    if (bytes[0] != 'P' || (bytes[1] != 'S' && bytes[1] != 'U')) return {};
    if (!transfer(&address, 1, bytes, sizeof(bytes))) return {false,false,0,0,true};
    const bool resident = bytes[0] == 'P' && bytes[1] == 'U' && bytes[2] == 1 && bytes[3] == 1 && read32(bytes + 8) == layout_id;
    const bool app = bytes[0] == 'P' && bytes[1] == 'S' &&
        bytes[2] == PICOOS_STM32_PROTOCOL_MAJOR && bytes[3] == PICOOS_STM32_PROTOCOL_MINOR &&
        (read32(bytes + 8) & updater_capability) != 0;
    // Use the same accepted stock rate for maintenance and ordinary input.
    return {resident, app, read32(bytes + 4), read32(bytes + 8)};
}
bool exchange_update(void*, const std::uint8_t* request, std::uint8_t* reply) { return transfer(request, packet_bytes, reply, packet_bytes); }
bool command(Command command_id, std::uint8_t* reply, std::uint32_t application_build = 0) {
    std::uint8_t request[packet_bytes]{};
    request[0] = 'P'; request[1] = 'U'; request[2] = 1; request[3] = static_cast<std::uint8_t>(command_id);
    if (command_id == Command::enter) {
        write32(request + 4, static_cast<std::uint32_t>(time_us_64()) | 1U);
        write32(request + 12, app_base); write32(request + 16, layout_id);
        write32(request + 20, device_id); write32(request + 24, application_build);
    }
    write32(request + 28, crc32(request, 28) ^ 0xFFFFFFFFU);
    const auto deadline = command_id == Command::installed || command_id == Command::boot ? image_check_timeout_us : timeout_us;
    return transfer(request, packet_bytes, reply, packet_bytes, deadline) && reply[0] == 'P' && reply[1] == 'U' && reply[2] == 1 &&
        reply[3] == (request[3] | 0x80U) && read32(reply + 28) == (crc32(reply, 28) ^ 0xFFFFFFFFU);
}
void report(hal::Display& display, const char* text) {
    display.fill_rectangle(8, 94, 304, 36, hal::colors::black);
    display.draw_text(8, 96, text, hal::colors::white, hal::colors::black, 1);
    std::printf("controller_update=%s\n", text);
}
[[noreturn]] void stopped(hal::Display& display, const char* text) {
    report(display, text);
    for (;;) sleep_ms(100); // retain file/bus ownership after uncertain teardown/reset
}
struct Package {
    FIL file{};
    Image image{};
    bool opened{};
    static bool read(void* context, std::uint32_t offset, std::uint8_t* bytes, std::size_t count) {
        auto& p = *static_cast<Package*>(context); UINT got{};
        return p.opened && offset <= p.image.length && count <= p.image.length - offset &&
            f_lseek(&p.file, package_header_bytes + offset) == FR_OK &&
            f_read(&p.file, bytes, static_cast<UINT>(count), &got) == FR_OK && got == count;
    }
    bool close() { if (!opened) return true; if (f_close(&file) != FR_OK) return false; opened = false; return true; }
    bool check() {
        std::uint8_t header[package_header_bytes]{}; UINT got{};
        if (f_read(&file, header, sizeof(header), &got) != FR_OK || got != sizeof(header) ||
            !decode_package_header(header, sizeof(header), image) || f_size(&file) != package_header_bytes + image.length) return false;
        std::uint32_t crc = 0xFFFFFFFFU; std::uint8_t bytes[256]{};
        for (std::uint32_t at = 0; at < image.length;) {
            const auto count = image.length - at < sizeof(bytes) ? image.length - at : sizeof(bytes);
            if (!read(this, at, bytes, count) || (at == 0 && !valid_vectors(bytes, image.length))) return false;
            crc = crc32(bytes, count, crc); at += static_cast<std::uint32_t>(count);
        }
        return (crc ^ 0xFFFFFFFFU) == image.crc;
    }
};
}
void controller_update_early_hold() {
    i2c_init(i2c1, hal::board::keyboard_i2c_hz);
    gpio_set_function(hal::board::keyboard_sda_pin, GPIO_FUNC_I2C); gpio_set_function(hal::board::keyboard_scl_pin, GPIO_FUNC_I2C);
    gpio_pull_up(hal::board::keyboard_sda_pin); gpio_pull_up(hal::board::keyboard_scl_pin);
    if (identify().resident) { std::uint8_t reply[packet_bytes]{}; (void)command(Command::hold, reply); }
}
void controller_update_boot(hal::Display& display, hal::Storage& storage) {
    auto peer = identify();
    // A Pico-only reset can interrupt the old application's I2C transaction.
    // Let its bounded stock bus recovery run before skipping a queued update.
    // A responsive factory/unknown identity is never retried or sent PU frames.
    const auto identify_deadline = time_us_64() + 4'000'000U;
    while (peer.unresponsive && time_us_64() < identify_deadline) {
        sleep_ms(50);
        peer = identify();
    }
    std::printf("controller_update peer=%s build=%08lx\n",
        peer.resident ? "resident" : peer.application ? "application" : peer.unresponsive ? "unresponsive" : "other",
        static_cast<unsigned long>(peer.build));
    if (!peer.resident && !peer.application) return;
    // This boot-only cursor leaves no permanent RAM cost. On failed close the
    // stopped() path never returns, so its storage remains owned until reset.
    Package package;
    display.clear(hal::colors::black);
    display.draw_text(8, 20, "CONTROLLER MAINTENANCE", hal::colors::white, hal::colors::black, 1);
    std::uint8_t reply[packet_bytes]{};
    for (unsigned phase = 0; phase < 2; ++phase) {
        if (peer.resident && (!command(Command::hold, reply) || reply[12] != 0)) {
            report(display, "RECOVERY LINK FAILED"); return;
        }
        const bool mounted = storage.initialize() == hal::StorageStatus::ready;
        const auto opened = mounted ? f_open(&package.file, queued, FA_READ) : FR_NO_PATH;
        if (opened != FR_OK) {
            if (mounted && !storage.synchronize_and_unmount(true)) stopped(display, "SD SYNC FAILED - RESTART");
            if (peer.resident && (!command(Command::boot, reply) || reply[12] != 0)) report(display, "CONTROLLER RECOVERY REQUIRED");
            else sleep_ms(500);
            return;
        }
        package.opened = true;
        if (!package.check()) {
            if (!package.close()) stopped(display, "PACKAGE CLOSE FAILED - RESTART");
            if (!storage.synchronize_and_unmount(true)) stopped(display, "SD SYNC FAILED - RESTART");
            report(display, "INVALID CONTROLLER PACKAGE"); return;
        }
        if (peer.application) {
            if (!package.close()) stopped(display, "PACKAGE CLOSE FAILED - RESTART");
            if (!storage.synchronize_and_unmount(true)) stopped(display, "SD SYNC FAILED - RESTART");
            report(display, "ENTERING CONTROLLER RECOVERY");
            // The request file remains the durable intent across a Pico power loss.
            // From this point uncertainty cannot reopen the filesystem.
            const bool replied = command(Command::enter, reply, peer.build);
            if (replied && reply[12] != 0) { report(display, "CONTROLLER ENTRY REFUSED"); return; }
            const auto start = time_us_64();
            do { sleep_ms(100); peer = identify(); } while (!peer.resident && time_us_64() - start < 10000000U);
            if (!peer.resident) stopped(display, "ENTRY UNCERTAIN - RESTART");
            continue; // Pico survived; otherwise its next cold boot resumes here.
        }
        const auto check_started = time_us_64();
        const bool installed_replied = command(Command::installed, reply);
        const bool same = installed_replied && reply[12] == 0 &&
            read32(reply + 16) == package.image.length && read32(reply + 20) == package.image.crc && read32(reply + 24) == package.image.build;
        std::printf("controller_update installed_reply=%s current=%s elapsed_ms=%lu\n",
            installed_replied ? "yes" : "no", same ? "yes" : "no",
            static_cast<unsigned long>((time_us_64() - check_started) / 1000U));
        if (!same) {
            Sender sender({&package, Package::read, package.image.length}, {nullptr, exchange_update});
            const auto now = static_cast<std::uint32_t>(time_us_64() / 1000U);
            if (!sender.start(package.image, now | 1U, now)) stopped(display, "UPDATE START FAILED");
            unsigned shown = 101;
            auto shown_state = SendState::idle;
            display.draw_text(8, 158, "KEEP POWER CONNECTED", hal::colors::amber, hal::colors::black, 1);
            while (sender.state() != SendState::complete && sender.state() != SendState::failed) {
                if ((sender.state() == SendState::committing || sender.state() == SendState::verifying) && !package.close()) stopped(display, "PACKAGE CLOSE FAILED - RECOVERY");
                const auto before_poll = sender.state();
                sender.poll(static_cast<std::uint32_t>(time_us_64() / 1000U));
                if (sender.state() == SendState::failed) {
                    std::printf("controller_update failed phase=%u result=%u sent=%lu total=%lu elapsed_ms=%lu\n",
                        static_cast<unsigned>(before_poll), static_cast<unsigned>(sender.error()),
                        static_cast<unsigned long>(sender.sent()), static_cast<unsigned long>(package.image.length),
                        static_cast<unsigned long>(static_cast<std::uint32_t>(time_us_64() / 1000U) - now));
                    break;
                }
                if (sender.state() != shown_state) {
                    shown_state = sender.state();
                    const char* text = shown_state == SendState::checking ? "CHECKING PACKAGE" :
                        shown_state == SendState::probing ? "CHECKING RECOVERY SESSION" :
                        shown_state == SendState::starting || shown_state == SendState::erasing ? "PREPARING CONTROLLER" :
                        shown_state == SendState::sending ? "WRITING CONTROLLER" :
                        shown_state == SendState::complete ? "CONTROLLER VERIFIED" : "VERIFYING CONTROLLER";
                    report(display, text);
                }
                const auto percent = 100U * sender.sent() / package.image.length;
                if (percent != shown) {
                    if (percent % 10U == 0) std::printf("controller_update progress=%u sent=%lu elapsed_ms=%lu\n",
                        static_cast<unsigned>(percent), static_cast<unsigned long>(sender.sent()),
                        static_cast<unsigned long>(static_cast<std::uint32_t>(time_us_64() / 1000U) - now));
                    char text[8]{}; std::snprintf(text, sizeof(text), "%3u%%", static_cast<unsigned>(percent));
                    display.draw_text(8, 138, text, hal::colors::white, hal::colors::black, 1); shown = percent;
                }
                sleep_ms(1);
            }
            if (!package.close()) stopped(display, "PACKAGE CLOSE FAILED - RECOVERY");
            if (sender.state() != SendState::complete) {
                if (!storage.synchronize_and_unmount(true)) stopped(display, "SD SYNC FAILED - RECOVERY");
                report(display, "UPDATE FAILED - PACKAGE RETAINED"); return;
            }
        }
        if (!package.close()) stopped(display, "PACKAGE CLOSE FAILED - RECOVERY");
        char archive[96]{};
        std::snprintf(archive, sizeof(archive), "0:/shared/controller-applied-%08lX-%08lX.pcu", static_cast<unsigned long>(package.image.build), static_cast<unsigned long>(package.image.crc));
        const auto archived = f_rename(queued, archive);
        if (!storage.synchronize_and_unmount(true)) stopped(display, "SD SYNC FAILED - RECOVERY");
        if (archived != FR_OK) { report(display, "ARCHIVE FAILED - PACKAGE RETAINED"); return; }
        report(display, "UPDATE VERIFIED - STARTING");
        const auto command_started = time_us_64();
        const bool boot_replied = command(Command::boot, reply);
        std::printf("controller_update boot_reply=%s result=%d elapsed_ms=%lu\n",
            boot_replied ? "yes" : "no", boot_replied ? static_cast<int>(reply[12]) : -1,
            static_cast<unsigned long>((time_us_64() - command_started) / 1000U));
        if (boot_replied && reply[12] != 0) { report(display, "CONTROLLER BOOT REFUSED"); return; }
        // A lost final reply does not prove BOOT failed. Keep exclusive bus
        // ownership until the running application's exact build is confirmed;
        // never admit ordinary keyboard traffic merely because the file verified.
        const auto boot_started = time_us_64();
        do { sleep_ms(100); peer = identify(); }
        while (!peer.application && time_us_64() - boot_started < 10000000U);
        if (!peer.application || peer.build != package.image.build)
            stopped(display, "CONTROLLER IDENTITY FAILED");
        report(display, "CONTROLLER STARTED");
        return;
    }
}
}
