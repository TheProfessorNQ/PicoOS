#include "hal/status_led.hpp"
#include "../../controller/stock/picocalc_keyboard/picoos_standby.h"
#include "../../controller/stock/picocalc_keyboard/reg.h"
#include <cstdlib>
#include <iostream>

namespace {
void require(bool ok,const char* message) {
    if(!ok) { std::cerr<<message<<'\n';std::exit(1); }
}
bool pico_led{},soft_off{},front_on{};
unsigned pico_writes{},front_lit_writes{};
std::uint8_t lcd=64;
constexpr int PC13=13, LOW=0, HIGH=1, LOW_BAT_VAL=10;
enum { XPOWERS_CHG_LED_OFF, XPOWERS_CHG_LED_ON,
       XPOWERS_CHG_LED_BLINK_1HZ, XPOWERS_CHG_LED_BLINK_4HZ };
struct FakePmu {
    int percent=80,mode=XPOWERS_CHG_LED_OFF;
    unsigned shutdowns{};
    bool charging{};
    bool isBatteryConnect() const { return true; }
    int getBatteryPercent() const { return percent; }
    bool isCharging() const { return charging; }
    void setChargingLedMode(int value) { mode=value; }
    void shutdown() { ++shutdowns; }
} PMU;
void digitalWrite(int pin,int value) {
    require(pin==PC13,"unexpected front LED pin");
    front_on=value==LOW;
    if(front_on)++front_lit_writes;
}
void delay(int) {}
}
void cyw43_arch_gpio_put(unsigned pin,bool on) {
    require(pin==CYW43_WL_GPIO_LED_PIN,"unexpected Pico LED pin");
    pico_led=on;++pico_writes;
}
std::uint8_t reg_get_value(reg_id reg) {
    require(reg==REG_ID_BKL,"unexpected controller register");return lcd;
}
bool picoos_power_suspended() { return soft_off; }
// Compile the production battery handlers, including warning/shutdown policy.
#include "../../controller/stock/picocalc_keyboard/battery.ino"

int main() {
    PicoosWakeKeys<68> keys{};
    require(!keys.sample(67,true,true) && !keys.sample(67,true,false) &&
            keys.sample(64,true,false) && !keys.sample(67,false,false) && keys.sample(67,true,false),
            "held wake key must release without blocking other keys");
    const uint8_t discharge[]={0x08,0x40}, vbus[]={0x28,0x40}, no_battery[]={0,0x40}, charge[]={8,0x20};
    require(picoos_battery_only(discharge) && !picoos_battery_only(vbus) &&
            !picoos_battery_only(no_battery) && !picoos_battery_only(charge), "battery-only admission");
    calc::hal::StatusLed led{true};
    led.toggle();require(pico_led,"heartbeat on");
    led.suspend(true);require(!pico_led,"sleep must clear lit Pico LED");
    led.suspend(false);require(pico_led,"wake restores heartbeat state");
    led.toggle();led.suspend(true);led.suspend(false);
    require(!pico_led,"wake must preserve unlit heartbeat state");
    led.suspend(true);led.toggle();require(!pico_led,"sleep masks heartbeat changes");
    led.suspend(false);require(pico_led,"wake restores latest desired state");
    const auto writes=pico_writes;
    calc::hal::StatusLed absent{false};absent.toggle();absent.suspend(true);absent.suspend(false);
    require(pico_writes==writes,"uninitialized radio must not be touched");
    calc::hal::StatusLed powered_down{true, [] { return false; }};
    powered_down.toggle();powered_down.suspend(true);powered_down.suspend(false);
    require(pico_writes==writes,"heartbeat must not reload the sleeping wireless chip");

    low_bat();require(front_on,"normal battery indicator on");
    lcd=0;indicator_led_refresh();require(!front_on,"sleep clears front indicator");
    const auto lit=front_lit_writes;
    low_bat();start_chg();stop_chg();show_bat_segs();
    require(!front_on && front_lit_writes==lit,"callbacks must never flash front LED during sleep");
    start_chg();require(PMU.mode==XPOWERS_CHG_LED_BLINK_1HZ,"charging indication preserved");
    lcd=64;indicator_led_refresh();require(front_on,"front indicator restored on wake");
    soft_off=true;indicator_led_refresh();low_bat();
    require(!front_on,"soft-off must also mask front indicator");
    soft_off=false;indicator_led_refresh();require(front_on,"soft-off wake restores indicator");
    PMU.percent=5;low_bat();require(!front_on && PMU.mode==XPOWERS_CHG_LED_ON,"low battery policy preserved");
    lcd=0;indicator_led_refresh();lcd=64;indicator_led_refresh();
    require(!front_on,"wake must not override low battery LED state");
    PMU.percent=80;low_bat();lcd=0;PMU.percent=0;
    for(int i=0;i<4;++i)low_bat();
    require(PMU.shutdowns==1 && PMU.mode==XPOWERS_CHG_LED_BLINK_4HZ,
            "critical battery warning and cutoff must survive sleep");
    std::cout<<"Sleep indicator and battery-policy checks passed\n";
}
