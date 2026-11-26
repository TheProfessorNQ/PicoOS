#include "format.hpp"
#include "install.hpp"
#include <ff.h>
#include <hardware/flash.h>
#include <hardware/regs/m33.h>
#include <hardware/sync.h>
#include <pico/bootrom.h>
#include <pico/stdlib.h>

namespace {
using namespace picoos::ota;
alignas(4) uint8_t scratch[FLASH_SECTOR_SIZE];
FATFS fs;
FIL update_file;
const uint8_t *flash_at(uint32_t offset) { return reinterpret_cast<const uint8_t *>(XIP_BASE + offset); }
bool read_exact(void *dst, unsigned count) {
    UINT got{};
    return f_read(&update_file, dst, count, &got) == FR_OK && got == count;
}
bool program_sector(uint32_t offset) {
    if ((offset % sizeof(scratch)) ||
        !((offset >= os_offset && offset < os_limit) || offset == receipt_offset ||
          offset == alternate_receipt_offset || offset == intent_offset))
        return false;
    if (!std::memcmp(flash_at(offset), scratch, sizeof(scratch)))
        return true;
    // Recovery runs single-core before the scheduler, USB or interrupt-driven SD.
    const uint32_t state = save_and_disable_interrupts();
    flash_range_erase(offset, sizeof(scratch));
    flash_range_program(offset, scratch, sizeof(scratch));
    restore_interrupts(state);
    return !std::memcmp(flash_at(offset), scratch, sizeof(scratch));
}
// A flash rom_chain_image() rolls QMI window 0 to the child partition.
// PicoOS and its pinned apps are linked at absolute physical XIP addresses.
// Keep the cold-boot identity mapping and enter the authenticated reset vector.
void launch(const Image &image) {
    const auto *vectors = flash_at(os_offset);
    const auto stack = le32(vectors), entry = le32(vectors + 4);
    if ((stack & 7u) || stack <= SRAM_BASE || stack > SRAM_END || !(entry & 1u) ||
        entry < XIP_BASE + os_offset || entry >= XIP_BASE + os_offset + image.bytes)
        return;
    save_and_disable_interrupts();
    const auto reg = [](uint32_t offset) -> volatile uint32_t & {
        return *reinterpret_cast<volatile uint32_t *>(PPB_BASE + offset);
    };
    reg(M33_SYST_CSR_OFFSET) = 0;
    reg(M33_NVIC_ICER0_OFFSET) = 0xffffffff;
    reg(M33_NVIC_ICER1_OFFSET) = 0xffffffff;
    reg(M33_NVIC_ICPR0_OFFSET) = 0xffffffff;
    reg(M33_NVIC_ICPR1_OFFSET) = 0xffffffff;
    reg(M33_ICSR_OFFSET) = (1u << 25) | (1u << 27); // Clear pending SysTick and PendSV.
    reg(M33_VTOR_OFFSET) = XIP_BASE + os_offset;
    asm volatile("dsb\n\tisb\n\tmsr msp, %0\n\tcpsie i\n\tbx %1" ::"r"(stack), "r"(entry) : "memory");
    __builtin_unreachable();
}
} // namespace
// FatFs directory walks and cryptography run before FreeRTOS starts.
// Recovery owns main SRAM and can dedicate a larger stack than the CRT default.
extern "C" {
alignas(8) __attribute__((used)) uint8_t ota_stack[32768];
[[noreturn]] void recover();
}
__attribute__((naked)) int main() {
    asm volatile("ldr r0, =ota_stack + 32768\n\tmsr msp, r0\n\tb recover");
}
extern "C" [[noreturn]] void recover() {
    using namespace picoos::ota;
    Image installed{};
    const uint32_t previous = latest_receipt(flash_at(0), installed);
    Header intent{};
    Image required{};
    std::memcpy(intent.data(), flash_at(intent_offset), intent.size());
    const bool pending = authenticate(intent, required);
    if (f_mount(&fs, "0:", 1) == FR_OK &&
        f_open(&update_file, "0:/picoos/armed.pup", FA_READ) == FR_OK) {
        Header header{};
        Image next{};
        if (read_exact(header.data(), header.size()) && authenticate(header, next) &&
            (!previous || next.sequence > installed.sequence) &&
            (!pending || next.sequence > required.sequence || header == intent))
            install(update_file, header, next,
                    previous == receipt_offset ? alternate_receipt_offset : receipt_offset, flash_at(0),
                    scratch, program_sector);
        f_close(&update_file);
    }
    f_mount(nullptr, "0:", 0);
    std::memcpy(intent.data(), flash_at(intent_offset), intent.size());
    if (latest_receipt(flash_at(0), installed) &&
        (!authenticate(intent, required) || required.sequence <= installed.sequence) &&
        calc::capp::sha256({flash_at(os_offset), installed.bytes}) == installed.digest)
        launch(installed);
    // A retry with the signed package on SD can repair an interrupted write.
    reset_usb_boot(0, 0);
}
