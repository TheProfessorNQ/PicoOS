#include "hal/keyboard.hpp"
#include "app/battery_popup.hpp"
#include <hardware/i2c.h>
#include <picoos/stm32/stock_extension.hpp>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <vector>
#if defined(PICOOS_CONTROLLER_UPDATE)
#include <picoos/stm32/update_entry.hpp>
#endif

namespace {
using namespace picoos::stm32;
void require(bool value, const char* message) {
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
struct Queue { std::size_t capacity{}, width{}; std::deque<std::vector<std::uint8_t>> values; };
struct Fake {
    TransportEndpoint endpoint{ControllerProfile::diagnostic, StockExtension::build_identity};
    bool custom{}, bad_version{}, fail_alloc{}, worker_enabled{}, caps{};
    bool qualified_battery{}, wrong_battery_echo{};
    std::uint8_t battery_value{};
    std::vector<int> lcd_steps;
    calc::hal::Keyboard* keyboard{};
    unsigned popup_count{};
    unsigned hz{}, frames{}, fifo_reads{}, allocations{}, locks{};
    std::uint64_t now{100000};
    std::vector<std::uint8_t> request;
    std::deque<std::array<std::uint8_t, 2>> fifo;
    void (*worker)(void*){}; void* worker_context{};
    std::vector<void*> memory;
    std::vector<Queue*> queues;
#if defined(PICOOS_CONTROLLER_UPDATE)
    picoos::stm32::update::ApplicationMaintenance maintenance{StockExtension::build_identity};
    std::array<std::uint8_t,32> maintenance_reply{};
    bool admission_cap{}, corrupt_admission{}, stale_admission{};
    unsigned admission_requests{};
#endif
    ~Fake() { for (auto* p : queues) delete p; for (auto* p : memory) std::free(p); }
};
Fake* f{};
void step() { try { f->worker(f->worker_context); } catch (int) {} }
void pumps(calc::hal::Keyboard& keyboard, unsigned count = 24) {
    for (unsigned i = 0; i < count; ++i) {
        if (f->worker_enabled) step();
        calc::hal::KeyEvent e{}; static_cast<void>(keyboard.poll(e));
    }
}
void key(std::uint8_t id, bool down, std::uint8_t mods = 0) {
    require(f->endpoint.server().model().keyboard().transition(id, down, mods,
        static_cast<std::uint32_t>(f->now / 1000)), "transition");
}
}
void* pvPortMalloc(std::size_t n) {
    if (f->fail_alloc) return nullptr;
    require(n <= 256, "optional state stays bounded");
    ++f->allocations; auto* p = std::malloc(n); f->memory.push_back(p); return p;
}
SemaphoreHandle_t xSemaphoreCreateMutex() { return f; }
int xSemaphoreTake(SemaphoreHandle_t, unsigned) { require(f->locks++ == 0, "no nested bus lock"); return pdPASS; }
int xSemaphoreGive(SemaphoreHandle_t) { require(f->locks-- == 1, "balanced bus lock"); return pdPASS; }
void vSemaphoreDelete(SemaphoreHandle_t) {}
QueueHandle_t xQueueCreate(std::size_t n, std::size_t size) {
    require(size <= 16, "reset marker does not enlarge RTOS sample queue");
    auto* q = new Queue{n, size, {}}; f->queues.push_back(q); return q;
}
void vQueueDelete(QueueHandle_t) {} // Lifetime owned by this fixture.
void xQueueReset(QueueHandle_t q) { static_cast<Queue*>(q)->values.clear(); }
std::size_t uxQueueSpacesAvailable(QueueHandle_t q) {
    const auto& queue = *static_cast<Queue*>(q); return queue.capacity - queue.values.size();
}
int xQueueSend(QueueHandle_t q, const void* p, unsigned) {
    auto& queue = *static_cast<Queue*>(q);
    if (queue.values.size() == queue.capacity) return 0;
    const auto* bytes = static_cast<const std::uint8_t*>(p);
    queue.values.emplace_back(bytes, bytes + queue.width); return pdPASS;
}
int xQueueReceive(QueueHandle_t q, void* p, unsigned) {
    auto& queue = *static_cast<Queue*>(q); if (queue.values.empty()) return 0;
    std::memcpy(p, queue.values.front().data(), queue.width); queue.values.pop_front(); return pdPASS;
}
int xTaskCreate(void (*worker)(void*), const char*, unsigned, void* context, unsigned, TaskHandle_t* task) {
    if (!f->worker_enabled) return 0;
    f->worker = worker; f->worker_context = context; *task = f; return pdPASS;
}
void vTaskDelay(unsigned ms) { require(f->locks == 0, "worker releases bus between polls"); f->now += ms * 1000U; throw 1; }
std::size_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 600; }
void sleep_ms(unsigned ms) { f->now += ms * 1000U; }
std::uint64_t time_us_64() { return f->now; }
unsigned i2c_init(i2c_inst_t*, unsigned hz) { f->hz = hz; return hz; }
unsigned i2c_set_baudrate(i2c_inst_t*, unsigned hz) { f->hz = hz; return hz; }
int i2c_write_timeout_us(i2c_inst_t*, std::uint8_t address, const std::uint8_t* p,
                         std::size_t n, bool, unsigned) {
    require(address == 0x1f, "controller address");
    if (f->worker_enabled && f->worker) require(f->locks == 1, "all transactions share bus lock");
    f->request.assign(p, p + n);
#if defined(PICOOS_CONTROLLER_UPDATE)
    if(n==32 && p[0]=='P' && p[1]=='U') {
        require(f->custom && f->admission_cap,"maintenance to unrecognized controller");
        ++f->admission_requests;
        require(f->maintenance.receive(p,n,f->maintenance_reply.data(),static_cast<std::uint32_t>(f->now/1000)),"bad maintenance frame");
        if(f->stale_admission) {
            using namespace picoos::stm32::update;
            write32(f->maintenance_reply.data()+4,read32(f->maintenance_reply.data()+4)+1);
            write32(f->maintenance_reply.data()+28,crc32(f->maintenance_reply.data(),28)^0xFFFFFFFFU);
        }
        if(f->corrupt_admission)f->maintenance_reply[28]^=1;
        return static_cast<int>(n);
    }
#endif
    if (p[0] == 0x50) {
        require(f->custom, "no framed command ever sent to factory controller");
        ++f->frames; static_cast<void>(f->endpoint.receive(p, n, f->now / 1000));
    }
    return static_cast<int>(n);
}
int i2c_read_timeout_us(i2c_inst_t*, std::uint8_t, std::uint8_t* p, std::size_t n, bool, unsigned) {
    std::memset(p, 0, n);
    const auto reg = f->request[0];
#if defined(PICOOS_CONTROLLER_UPDATE)
    if(f->request.size()==32 && f->request[1]=='U') {
        require(n==32,"maintenance reply length");
        std::memcpy(p,f->maintenance_reply.data(),32);return static_cast<int>(n);
    }
#endif
    if (reg == 0x50) {
        require(n == 32, "fixed response size");
        std::memcpy(p, f->endpoint.response_data(), f->endpoint.response_size());
    } else if (reg == 0x0f && f->custom) {
        std::array<std::uint8_t, 12> identity{};
        static_cast<void>(StockExtension::identify(identity.data(), identity.size()));
        if (f->qualified_battery)
            picoos_stm32_write_u32_le(identity.data() + 4, battery::controller_build);
#if defined(PICOOS_CONTROLLER_UPDATE)
        if(f->admission_cap) {
            using namespace picoos::stm32::update;
            write32(identity.data()+8,read32(identity.data()+8)|rtc_admission_capability|power_admission_capability);
        }
#endif
        if (f->bad_version) identity[2] = 99;
        require(n == 2 || n == 12, "bounded identity read");
        std::memcpy(p, identity.data(), n);
    } else if (reg == 0x0b || reg == battery::report_register) {
        require(reg == (f->qualified_battery ? battery::report_register : 0x0b), "battery route matches controller");
        p[0] = f->wrong_battery_echo ? 0 : reg;
        p[1] = f->battery_value;
    } else if (reg == 0x09) {
        ++f->fifo_reads;
        require(n == 2, "factory FIFO read size");
        if (!f->fifo.empty()) { std::memcpy(p, f->fifo.front().data(), n); f->fifo.pop_front(); }
    } else if (reg == 0x04) p[0] = f->caps ? 0x20 : 0;
    else if (reg == 0x85 || reg == 0x8a) {
        p[0] = reg & 0x7fU;
        p[1] = reg==0x8a ? static_cast<std::uint8_t>(f->request[1]&0xe0U) : f->request[1];
    }
    else if (!f->custom) require(n == 2, "factory register never over-read");
    return static_cast<int>(n);
}
namespace {
struct PopupDisplay {
    std::vector<calc::hal::Color> pixels = std::vector<calc::hal::Color>(320*320);
    std::string label;
    bool readable{true};
    bool read_region(int x,int y,int w,int h,std::span<std::uint8_t> dest) {
        if (!readable) return false;
        for(int j=y;j<y+h;++j) for(int i=x;i<x+w;++i) {
            auto c=pixels[j*320+i];
            dest[0]=static_cast<std::uint8_t>(c>>16); dest[1]=static_cast<std::uint8_t>(c>>8);
            dest[2]=static_cast<std::uint8_t>(c); dest=dest.subspan(3);
        }
        return dest.empty();
    }
    void restore_region(int x,int y,int w,int h,std::span<const std::uint8_t> src) {
        for(int j=y;j<y+h;++j) for(int i=x;i<x+w;++i) {
            pixels[j*320+i]=calc::hal::rgb(src[0],src[1],src[2]);src=src.subspan(3);
        }
    }
    void fill_rectangle(int x,int y,int w,int h,calc::hal::Color c) {
        for(int j=y;j<y+h;++j) for(int i=x;i<x+w;++i) pixels[j*320+i]=c;
    }
    void draw_text(int,int,const char* text,calc::hal::Color,calc::hal::Color,int) { label=text; }
};
void test_popup_display() {
    using namespace calc::hal;
    using Status=BatteryState::Status;
    PopupDisplay display;
    for(unsigned i=0;i<display.pixels.size();++i) display.pixels[i]=(i*191U)&0xffffffU;
    const auto original=display.pixels;
    auto check=[&](BatteryState state,const char* expected) {
        bool shown=false;
        calc::app::show_battery_popup(display,state,[&]{
            shown=true;
            require(display.label==expected,"battery state label");
            for (int i=0;i<14;++i) {
                const auto left=display.pixels[(153+i)*320+105+i];
                const auto right=display.pixels[(153+i)*320+118-i];
                require((left==colors::red && right==colors::red)==(state.status==Status::absent),"both red diagonals only for absent battery");
            }
        });
        require(shown && display.pixels==original,"popup restores every original pixel");
    };
    check({Status::absent,0,false},"No battery");
    check({Status::valid,78,true},"78%  Charging");
    check({Status::valid,0,false},"0%");
    check({Status::settling,0,false},"Estimating...");
    check({},"Unavailable");
    display.readable=false; display.label.clear();
    calc::app::show_battery_popup(display,BatteryState{},[]{require(false,"failed read must not show popup");});
    require(display.pixels==original && display.label.empty(),"failed capture leaves screen untouched");
}
}

int main() {
    test_popup_display();
    {
        Fake fake; f = &fake;
        calc::hal::Keyboard keyboard; keyboard.initialize();
        calc::hal::BatteryState state{};
        using Status = calc::hal::BatteryState::Status;
        require(keyboard.probe() && keyboard.read_battery(state) && state.status == Status::unavailable, "ambiguous stock zero");
        f->custom = true; f->qualified_battery = true;
        require(keyboard.probe(), "qualified gauge controller detected");
        for (const auto code : {battery::absent, battery::settling, battery::unavailable}) {
            f->battery_value = code;
            const auto expected = code == battery::absent ? Status::absent : code == battery::settling ? Status::settling : Status::unavailable;
            require(keyboard.read_battery(state) && state.status == expected && !state.charging, "battery status decoding");
        }
        f->battery_value = 0;
        require(keyboard.read_battery(state) && state.status == Status::valid && state.percent == 0, "qualified zero");
        f->battery_value = 95 | 0x80;
        require(keyboard.read_battery(state) && state.percent == 95 && state.charging, "qualified charging percentage");
        f->wrong_battery_echo = true;
        require(!keyboard.read_battery(state) && state.status == Status::unavailable, "bad reply clears stale percentage");
    }
    {
        Fake fake; f = &fake;
        calc::hal::Keyboard keyboard; keyboard.initialize();
        require(keyboard.probe() && !keyboard.extended_input(), "factory selected");
#if defined(PICOOS_CONTROLLER_UPDATE)
        require(!keyboard.admit_controller_rtc() && f->admission_requests==0,"factory RTC admission denied");
#endif
        require(f->frames == 0 && f->fifo_reads == 0 && f->allocations == 0 && f->hz == 10000,
                "factory probe is non-consuming and adds no allocation/clock change");
        f->fifo.push_back({1, 'a'}); f->fifo.push_back({3, 'a'});
        calc::hal::KeyEvent e{};
        require(keyboard.poll(e) && e.code == 'a' && e.state == calc::hal::KeyState::pressed, "stock typing retained");
        require(keyboard.poll(e) && e.state == calc::hal::KeyState::released, "stock release retained");
    }
    {
        Fake fake; f = &fake; f->custom = true; f->bad_version = true;
        calc::hal::Keyboard keyboard; keyboard.initialize();
        require(!keyboard.probe() && f->frames == 0 && f->allocations == 0, "unknown protocol fails closed");
        f->bad_version = false; f->fail_alloc = true;
        require(!keyboard.probe() && f->frames == 0, "allocation failure does not consume input");
        f->fail_alloc = false;
        require(keyboard.probe() && keyboard.extended_input() && f->hz == 10000, "custom identity enables framed route at accepted stock rate");
        require(keyboard.probe() && f->allocations == 1, "probe retries reuse one allocation");
        require(!keyboard.start_polling(), "simulated task creation fails");
        pumps(keyboard); require(f->frames != 0 && f->fifo_reads == 0, "synchronous fallback consumes only new reports");
        keyboard.set_lcd_shortcut_handler([](int direction){ f->lcd_steps.push_back(direction); });
        auto transition = [&](std::uint8_t id, bool down, std::uint8_t mods) {
            key(id, down, mods);
            calc::hal::KeyEvent e{};
            require(keyboard.poll(e), "poll physical key");
            return e;
        };
        transition(56,true,1); // Alt held
        require(transition(49,true,1).state==calc::hal::KeyState::none,"Alt comma press consumed");
        f->now+=500000;
        calc::hal::KeyEvent repeat{};
        require(keyboard.poll(repeat) && repeat.state==calc::hal::KeyState::none,"typematic comma consumed");
        transition(56,false,0);
        require(transition(49,false,0).state==calc::hal::KeyState::none,"shortcut survives releasing Alt first");
        transition(56,true,1);transition(56,false,0); // sticky Alt
        require(transition(32,true,0).state==calc::hal::KeyState::none,"sticky Alt period press consumed");
        require(transition(32,false,0).state==calc::hal::KeyState::none,"sticky Alt period release consumed");
        require(f->lcd_steps==std::vector<int>{-1,1},"exactly one brightness step per chord");
        require(transition(49,true,0).code==',' && transition(49,false,0).code==',',"plain comma reaches foreground");
        require(transition(32,true,0).code=='.' && transition(32,false,0).code=='.',"plain period reaches foreground");
        f->keyboard=&keyboard;
        keyboard.set_battery_popup_handler([]{++f->popup_count;f->keyboard->wait_for_battery_popup();});
        transition(56,true,1);transition(56,false,0);
        const auto started=f->now;
        require(transition(52,true,0).state==calc::hal::KeyState::none && f->now>=started+2000000 &&
                f->popup_count==1,"sticky Alt+B opens once and times out even with B held");
        require(transition(52,false,0).state==calc::hal::KeyState::none,"shortcut release suppressed");
        transition(56,true,1);
        key(52,true,1);key(52,false,1);key(56,false,0);key(12,true);key(12,false);
        calc::hal::KeyEvent popup_event{};
        require(keyboard.poll(popup_event) && popup_event.state==calc::hal::KeyState::none &&
                f->popup_count==2,"held Alt+B opens popup");
        require(keyboard.poll(popup_event) && popup_event.code==calc::input::raw_alt &&
                popup_event.state==calc::hal::KeyState::released,"release of Alt delivered after Escape dismissal");
        require(keyboard.poll(popup_event) && popup_event.state==calc::hal::KeyState::none,"Escape release never reaches app");
        transition(56,true,1);transition(56,false,0);
        key(52,true);key(52,false);key(39,true);key(39,false);
        require(keyboard.poll(popup_event) && popup_event.state==calc::hal::KeyState::none,"shortcut hidden from app");
        require(keyboard.poll(popup_event) && popup_event.code=='a' && popup_event.state==calc::hal::KeyState::pressed,"next typing dismissed popup and preserved");
        require(keyboard.poll(popup_event) && popup_event.code=='a' && popup_event.state==calc::hal::KeyState::released,"matching release preserved");
        require(transition(52,true,0).code=='b' && transition(52,false,0).code=='b',"unmodified B still types");
        key(39, true); calc::hal::KeyEvent e{};
        require(keyboard.poll(e) && e.code == 'a' && e.state == calc::hal::KeyState::pressed, "synchronous physical input");
        require(keyboard.set_lcd_backlight(32), "legacy brightness remains available");
    }
    {
        Fake fake; f = &fake; f->custom = true; f->worker_enabled = true;
        calc::hal::Keyboard keyboard; keyboard.initialize();
        require(keyboard.probe() && keyboard.start_polling(), "worker setup");
        pumps(keyboard);
        key(64, true); step(); calc::hal::KeyEvent e{};
        require(keyboard.poll(e) && e.code == calc::input::raw_right, "actual worker to foreground queue");
        keyboard.reset_input_behavior(); pumps(keyboard);
        key(64, false); pumps(keyboard);
        key(39, true); step(); require(keyboard.poll(e) && e.code == 'a', "app boundary suppresses old held keys but accepts new ones");
        bool caps{}; require(keyboard.read_caps_lock(caps) && !caps && keyboard.set_backlight(32), "serialized stock services coexist");
        require(f->fifo_reads == 0 && f->allocations == 1, "no duplicate legacy key stream or repeated allocations");
    }
    {
        Fake fake; f=&fake; f->custom=true; f->worker_enabled=true;
        f->endpoint.server().enable_suspend_ui(true);
        calc::hal::Keyboard keyboard;keyboard.initialize();
        require(keyboard.probe() && keyboard.start_polling(),"suspend worker setup");pumps(keyboard);
        require(keyboard.suspend_ui_available() && !keyboard.soft_off_available(),"suspend independent of power-cut admission");
        require(f->endpoint.server().request_power_off(),"short Power without shutdown admission");pumps(keyboard);
        struct Handler { unsigned requests{}; bool ready{}; } handler;
        keyboard.set_power_handler(&handler,[](void* p){require(f->locks==0,"pause callback outside bus lock");++static_cast<Handler*>(p)->requests;},
            [](void* p){return static_cast<Handler*>(p)->ready;});
        keyboard.handle_power_button();require(handler.requests==0,"active transfer defers suspend");
        handler.ready=true;
        keyboard.handle_power_button();require(handler.requests==1,"deferred Power dispatched when safe");
        keyboard.handle_power_button();require(handler.requests==1,"Power not replayed");
        key(39,true);step();calc::hal::KeyEvent event{};
        // Simulate the sampling worker owning the bus for its next exchange.
        // A queued key must still reach the app, and an empty Power check must
        // not try to take that lock (the fake rejects nested acquisition).
        f->locks=1;
        require(keyboard.poll(event) && event.code=='a',"pre-sleep held key");
        require(f->locks==1 && !keyboard.take_power_request(),"queued input and empty power checks do not wait for worker bus");
        f->locks=0;
        keyboard.suspend_input(true);
        require(keyboard.set_suspend_lighting(true,32,96),"both backlights blank through stock register route");
        key(39,false);step();
        for(unsigned i=0;i<50;++i){key(40,true);step();key(40,false);step();}
        require(f->endpoint.server().request_power_off(),"wake request accepted");
        for(unsigned i=0;i<30;++i)step();
        f->locks=1;
        require(keyboard.take_power_request(),"sleep typing cannot fill queue and starve wake");
        require(f->locks==1 && !keyboard.take_power_request(),"published wake consumed once without bus acquisition");
        f->locks=0;
        keyboard.park_polling(true);
        require(f->endpoint.server().request_power_off(),"parked sampler wake request");
        for(unsigned i=0;i<30;++i)step();
        require(!keyboard.take_power_request(),"worker leaves controller bus quiet while parked");
        for(unsigned i=0;i<30;++i)keyboard.poll_suspended_input();
        require(keyboard.take_power_request(),"foreground periodic polling still observes wake");
        keyboard.park_polling(false);
        require(keyboard.set_suspend_lighting(false,32,96),"restore both lights");
        for(unsigned requested=0;requested<=255;++requested)
            require(keyboard.set_suspend_lighting(false,32,static_cast<std::uint8_t>(requested)),
                    "rounded stock keyboard PWM is a successful restore, not a retry");
        keyboard.suspend_input(false);
        require(keyboard.poll(event) && event.code=='a' && event.state==calc::hal::KeyState::released,"held key receives synthetic release");
        require(keyboard.poll(event) && event.state==calc::hal::KeyState::none,"sleep typing is discarded");
        key(39,true);step();require(keyboard.poll(event) && event.code=='a',"typing works after resume");
        key(39,false);pumps(keyboard);
        std::uint32_t timeout=0;
        keyboard.set_power_handler(&handler,[](void* p){++static_cast<Handler*>(p)->requests;},
            [](void* p){return static_cast<Handler*>(p)->ready;}, &timeout);
        f->now+=9'000'000; keyboard.handle_power_button();
        require(handler.requests==1,"zero standby timeout is disabled");
        timeout=5;
        key(39,true);step();static_cast<void>(keyboard.poll(event));
        f->now+=6'000'000;keyboard.handle_power_button();
        require(handler.requests==1,"a held physical key prevents automatic standby");
        key(39,false);step();static_cast<void>(keyboard.poll(event));keyboard.handle_power_button();
        f->now+=4'999'999;keyboard.handle_power_button();
        require(handler.requests==1,"release restarts the whole inactivity interval");
        ++f->now;keyboard.handle_power_button();keyboard.handle_power_button();
        require(handler.requests==2,"exact deadline suspends once and wake rearms");
        handler.ready=false; f->now+=6'000'000;keyboard.handle_power_button();
        handler.ready=true; keyboard.handle_power_button();
        require(handler.requests==2,"maintenance defers unattended standby");
    }
#if defined(PICOOS_CONTROLLER_UPDATE)
    {
        Fake fake; f=&fake; f->custom=true; f->worker_enabled=true;
        calc::hal::Keyboard keyboard; keyboard.initialize();
        require(keyboard.probe() && keyboard.start_polling(),"admission worker setup");pumps(keyboard);
        require(!keyboard.admit_controller_rtc() && f->admission_requests==0,"missing admission capability denied");
        f->admission_cap=true;
        require(keyboard.admit_controller_rtc() && f->maintenance.rtc_enabled(),"guarded RTC admission enabled");
        pumps(keyboard);
        require(keyboard.admit_controller_power(false) && f->maintenance.power_enabled() &&
            !f->maintenance.stop_enabled(),"soft-off admitted separately from STOP");
        pumps(keyboard);
        require(keyboard.admit_controller_power(true) && f->maintenance.stop_enabled(),"STOP admission guarded by identity");
        pumps(keyboard);
        require(!keyboard.soft_off_available(),"admission alone must not promise board readiness");
        f->endpoint.server().enable_power(true);
        require(keyboard.soft_off_available(),"late board readiness refreshes without input restart");
        f->endpoint.server().enable_power(false);
        require(!keyboard.soft_off_available(),"revoked board capability is not cached forever");
        key(39,true);step();calc::hal::KeyEvent event{};
        require(keyboard.poll(event) && event.code=='a',"input works after admission/session refresh");
        key(39,false);pumps(keyboard);
        f->corrupt_admission=true;
        require(!keyboard.admit_controller_rtc(),"bad reply CRC rejected");pumps(keyboard);
        f->corrupt_admission=false;f->stale_admission=true;
        require(!keyboard.admit_controller_rtc(),"stale admission reply rejected");pumps(keyboard);
        require(f->locks==0 && f->fifo_reads==0,"admission retains serialized input ownership");
    }
#endif
    std::cout << "actual Keyboard HAL stock/custom/task integration passed\n";
}
