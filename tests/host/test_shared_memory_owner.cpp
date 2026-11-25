#include "app/mainboard_memory.hpp"
#include "hal/aligned_w5500_spi.hpp"
#include "hal/expansion_bus.hpp"
#include <hardware/gpio.h>
#include <cstdlib>
#include <iostream>
namespace {
void require(bool ok,const char* why) { if(!ok) { std::cerr<<why<<'\n';std::exit(1); } }
}
int main() {
    using namespace calc;
    auto& bus=hal::expansion_bus();
    app::MainboardMemory memory(hal::SerialPsram::Mode::shared_candidate);
    hal::AlignedW5500Spi ethernet;
    expansion::Lease handle{}; std::uint32_t granted{};
    require(memory.begin_foreground()==CALC_OK && memory.acquire(4,64,handle,granted)==CALC_ERROR_UNSUPPORTED,
        "shared owner starts without admission");
    require(memory.restore_after_application()==CALC_OK &&
        bus.configure(expansion::Profile::aligned_memory_w5500)==CALC_OK,"explicit host-only wiring admission");
    expansion_stub::allow_pio=true; expansion_stub::complete_burst=true; expansion_stub::stream_loopback=true;
    require(ethernet.initialize()==CALC_OK && memory.begin_foreground()==CALC_OK &&
        memory.acquire(4,64,handle,granted)==CALC_ERROR_UNSUPPORTED,
        "live Ethernet profile alone cannot enable memory");
    require(memory.set_shared_admission(true)==CALC_ERROR_RESOURCE_BUSY &&
        memory.restore_after_application()==CALC_OK && memory.set_shared_admission(true)==CALC_OK,
        "only idle resident explicitly admits shared memory");
    require(ethernet.initialize()==CALC_OK && memory.begin_foreground()==CALC_OK &&
        memory.acquire(4,64,handle,granted)==CALC_OK && granted==64,"actual foreground bank shares with live Ethernet owner");
    std::array<std::uint8_t,4> data{};
    require(ethernet.begin_operation()==CALC_OK && memory.read(handle,0,data.data(),data.size())==CALC_ERROR_RESOURCE_BUSY,
        "socket operation excludes memory without losing allocation");
    require(ethernet.end_operation()==CALC_OK && memory.read(handle,0,data.data(),data.size())==CALC_OK,
        "same allocation resumes after network operation");
    require(ethernet.begin_operation()==CALC_OK && memory.restore_after_application()==CALC_ERROR_RESOURCE_BUSY,
        "app exit cannot steal bus from active socket operation");
    require(memory.read(handle,0,data.data(),data.size())==CALC_ERROR_INVALID_STATE &&
        memory.begin_foreground()==CALC_ERROR_RESOURCE_BUSY && memory.set_shared_admission(false)==CALC_ERROR_RESOURCE_BUSY,
        "failed cleanup revokes app and blocks admission changes and next foreground");
    require(ethernet.end_operation()==CALC_OK && memory.restore_after_application()==CALC_OK,
        "cleanup retries only after peer releases transaction");
    std::array<std::uint8_t,4> tx{1,2,3,4},rx{};
    require(ethernet.begin()==CALC_OK && ethernet.transfer(tx.data(),rx.data(),tx.size())==CALC_OK &&
        ethernet.end()==CALC_OK && tx==rx,"memory cleanup preserves Ethernet lease and transfer");
    require(memory.begin_foreground()==CALC_OK && memory.acquire(4,64,handle,granted)==CALC_OK,"next app can acquire memory");
    expansion_stub::complete_burst=false;
    require(memory.read(handle,0,data.data(),data.size())==CALC_ERROR_IO,"memory timeout surfaced");
    expansion_stub::complete_burst=true; // The injected stalled PSRAM frame is over.
    require(memory.restore_after_application()==CALC_OK && ethernet.begin()==CALC_OK &&
        ethernet.transfer(tx.data(),rx.data(),tx.size())==CALC_OK && ethernet.end()==CALC_OK,
        "failed memory transfer releases bus without disabling Ethernet");
    require(memory.set_shared_admission(false)==CALC_OK && memory.begin_foreground()==CALC_OK &&
        memory.acquire(4,64,handle,granted)==CALC_ERROR_UNSUPPORTED &&
        memory.restore_after_application()==CALC_OK,"resident can disable memory without changing live Ethernet profile");
    app::MainboardMemory restarted(hal::SerialPsram::Mode::shared_candidate);
    require(restarted.begin_foreground()==CALC_OK && restarted.acquire(4,64,handle,granted)==CALC_ERROR_UNSUPPORTED &&
        restarted.restore_after_application()==CALC_OK,"new owner never inherits runtime admission");
    require(ethernet.close()==CALC_OK && expansion_stub::allocated_sms==0 &&
        !expansion_stub::overlapping_sms,"no resource leaks or overlapping engines");
    std::cout<<"Shared foreground memory owner admission, busy cleanup, retry and Ethernet survival passed (host only)\n";
}
