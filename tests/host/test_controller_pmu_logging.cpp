#include <iostream>
#include <cstdlib>
#if defined(PICOOS_REPRODUCE_PMU_LOGGING)
#define XPOWERS_CHIP_AXP2101
#include "XPowersLib.h"
#else
#include "picoos_pmu.h"
#endif
void require(bool ok, const char* why) { if (!ok) { std::cerr << why << '\n'; std::exit(1); } }
int main() {
    TwoWire wire;
    wire.registers[0x03] = XPOWERS_AXP2101_CHIP_ID;
    XPowersPMU pmu;
    require(pmu.begin(wire, AXP2101_SLAVE_ADDRESS, SDA, SCL), "PMU setup");
    const auto stock = XPOWERS_AXP2101_BAT_INSERT_IRQ | XPOWERS_AXP2101_BAT_REMOVE_IRQ |
        XPOWERS_AXP2101_VBUS_INSERT_IRQ | XPOWERS_AXP2101_VBUS_REMOVE_IRQ |
        XPOWERS_AXP2101_PKEY_SHORT_IRQ | XPOWERS_AXP2101_PKEY_LONG_IRQ |
        XPOWERS_AXP2101_BAT_CHG_DONE_IRQ | XPOWERS_AXP2101_BAT_CHG_START_IRQ;
    bool blocked = false;
    try {
        require(pmu.disableIRQ(XPOWERS_AXP2101_ALL_IRQ), "disable IRQ");
        require(pmu.enableIRQ(stock), "stock IRQs");
        for (unsigned i=0;i<100;++i)
            require(pmu.enableIRQ(XPOWERS_AXP2101_WARNING_LEVEL1_IRQ), "shutdown IRQ");
    } catch (const std::runtime_error&) { blocked = true; }
#if defined(PICOOS_REPRODUCE_PMU_LOGGING)
    require(blocked, "actual pinned dependency must reproduce unopened UART blockage");
    Serial.used = 0; // Allow the pinned destructor's own log in this reproduction.
#else
    require(!blocked && Serial.calls == 0, "PMU must not write to unopened default UART");
    const auto expected = stock | XPOWERS_AXP2101_WARNING_LEVEL1_IRQ;
    require(wire.registers[0x40] == (expected & 255) &&
        wire.registers[0x41] == ((expected >> 8) & 255) &&
        wire.registers[0x42] == ((expected >> 16) & 255), "IRQ update must preserve factory bits");
    wire.fail = true;
    require(!pmu.enableIRQ(XPOWERS_AXP2101_WARNING_LEVEL1_IRQ), "PMU write failure must remain visible");
#endif
    std::cout << "PMU logging check passed\n";
}
