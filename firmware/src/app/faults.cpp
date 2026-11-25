#include "app/faults.hpp"
#include "app/fault_record.hpp"

#include <hardware/exception.h>
#include <hardware/structs/scb.h>
#include <hardware/structs/watchdog.h>
#include <hardware/watchdog.h>

#include <cstddef>
#include <cstdint>

namespace {

using namespace calc::app::fault_record;

extern "C" void picoos_hard_fault_handler();
extern "C" void picoos_memory_fault_handler();
extern "C" void picoos_bus_fault_handler();
extern "C" void picoos_usage_fault_handler();
extern "C" void picoos_secure_fault_handler();

}  // namespace

extern "C" [[noreturn]] void picoos_record_fault(const std::uint32_t reason,
                                                   const std::uint32_t* frame) {
    std::uint32_t program_counter{};
    const auto address = reinterpret_cast<std::uintptr_t>(frame);
    if (address >= 0x2000'0000U && address <= 0x2008'0000U - 8U * sizeof(std::uint32_t)) {
        program_counter = frame[6];
    }
    calc::app::fault_record::record(watchdog_hw->scratch,reason,program_counter,scb_hw->cfsr);
    watchdog_reboot(0U, 0U, 1U);
    while (true) {
        __asm volatile("wfi");
    }
}

namespace calc::app {

BootFaultRecord FaultManager::consume_boot_record() {
    return fault_record::consume(watchdog_hw->scratch,watchdog_caused_reboot());
}

FaultActivityScope::FaultActivityScope(FaultActivity phase)
    : previous_(fault_record::activity(watchdog_hw->scratch)) { set(phase); }
FaultActivityScope::~FaultActivityScope() { set(previous_); }
void FaultActivityScope::set(FaultActivity phase) { fault_record::set_activity(watchdog_hw->scratch,phase); }

void FaultManager::install_handlers() {
    static_cast<void>(exception_set_exclusive_handler(HARDFAULT_EXCEPTION,
                                                       picoos_hard_fault_handler));
    static_cast<void>(exception_set_exclusive_handler(MEMMANAGE_EXCEPTION,
                                                       picoos_memory_fault_handler));
    static_cast<void>(exception_set_exclusive_handler(BUSFAULT_EXCEPTION,
                                                       picoos_bus_fault_handler));
    static_cast<void>(exception_set_exclusive_handler(USAGEFAULT_EXCEPTION,
                                                       picoos_usage_fault_handler));
    static_cast<void>(exception_set_exclusive_handler(SECUREFAULT_EXCEPTION,
                                                       picoos_secure_fault_handler));
    scb_hw->shcsr |= (1U << 16U) | (1U << 17U) | (1U << 18U) | (1U << 19U);
}

void FaultManager::begin_application(
    const std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE>& application_id) {
    const std::uint32_t fingerprint = static_cast<std::uint32_t>(application_id[0]) |
        (static_cast<std::uint32_t>(application_id[1]) << 8U) |
        (static_cast<std::uint32_t>(application_id[2]) << 16U) |
        (static_cast<std::uint32_t>(application_id[3]) << 24U);
    watchdog_hw->scratch[1] = fingerprint;
    watchdog_hw->scratch[2] = 0U;
    watchdog_hw->scratch[3] = 0U;
    watchdog_hw->scratch[0] = running_magic;
}

void FaultManager::end_application() {
    watchdog_hw->scratch[0] = 0U;
    watchdog_hw->scratch[1] = 0U;
    watchdog_hw->scratch[2] = 0U;
    watchdog_hw->scratch[3] = 0U;
}

}  // namespace calc::app
