#ifndef CALC_FIRMWARE_APP_FAULTS_HPP
#define CALC_FIRMWARE_APP_FAULTS_HPP

#include <calc/capp_format.h>

#include <array>
#include <cstdint>

namespace calc::app {

enum class FaultReason : std::uint32_t {
    none = 0,
    hard_fault = 1,
    memory_fault = 2,
    bus_fault = 3,
    usage_fault = 4,
    secure_fault = 5,
    watchdog_timeout = 6,
};

enum class FaultActivity : std::uint8_t {
    none, printer_allocate, printer_mdns, printer_decode, printer_extract,
    printer_raw, printer_ipp, printer_snmp, printer_cleanup,
};

struct BootFaultRecord {
    FaultReason reason{FaultReason::none};
    std::uint32_t program_counter{};
    std::uint32_t status{};
    std::uint32_t application_fingerprint{};
    bool application_related{};
    FaultActivity activity{FaultActivity::none};
};

// Scoped evidence only. It neither starts a watchdog nor changes safe-mode policy.
class FaultActivityScope final {
public:
    explicit FaultActivityScope(FaultActivity activity);
    ~FaultActivityScope();
    void set(FaultActivity activity);
    FaultActivityScope(const FaultActivityScope&)=delete;
    FaultActivityScope& operator=(const FaultActivityScope&)=delete;
private:
    FaultActivity previous_;
};

class FaultManager final {
public:
    [[nodiscard]] BootFaultRecord consume_boot_record();
    void install_handlers();
    void begin_application(
        const std::array<std::uint8_t, CALC_CAPP_APPLICATION_ID_SIZE>& application_id);
    void end_application();
};

}  // namespace calc::app

#endif
