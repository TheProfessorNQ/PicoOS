#include <picoos/stm32/power_sequence.hpp>
#include <picoos/stm32/server.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace picoos::stm32;
void check(bool ok, const char* why) { if (!ok) { std::cerr << why << '\n'; std::exit(1); } }
struct Board {
    std::string calls;
    bool safe{true}, rail{true}, clocks{true}, restore_ok{true};
    bool quiesce() { calls += 'Q'; return safe; }
    bool pico_power(bool on) { calls += on ? '1' : '0'; return rail; }
    bool stop() { calls += 'S'; return clocks; }
    bool restore() { calls += 'R'; return restore_ok; }
};
void commit(PowerController& p) { auto token=p.prepare_soft_off(0); check(token.has_value() && p.commit_soft_off(*token,0),"commit"); }
int main() {
    for (unsigned failure=0;failure<5;++failure) {
        PowerController power; PowerSequence sequence; Board board;
        commit(power);
        sequence.poll(power,board,false,true,0);
        check(board.calls.empty(),"unadmitted physical side effect");
        sequence.poll(power,board,true,true,0xFFFFFF80U);
        sequence.poll(power,board,true,true,0x47U);
        check(board.calls.empty(),"power cut before reply delay");
        board.safe=failure!=1;board.rail=failure!=2;board.clocks=failure!=3;
        sequence.poll(power,board,true,true,0x48U);
        if (failure>0 && failure<4) {
            check(sequence.phase()==PowerSequence::Phase::failed,"output failure not latched");
            auto prior=board.calls;sequence.poll(power,board,true,true,1000);
            check(board.calls==prior,"failed power sequence retried");continue;
        }
        check(board.calls=="Q0S","outputs out of order");
        board.restore_ok=failure!=4;
        check(sequence.wake(power,board),"wake not consumed");
        if(failure==4) check(sequence.phase()==PowerSequence::Phase::failed && board.calls=="Q0SR","bad restore enabled Pico");
        else check(!sequence.suspended() && power.pico_powered() && board.calls=="Q0SR1","wake order");
    }
    PowerController power; PowerSequence sequence; Board board;commit(power);
    sequence.poll(power,board,true,false,1);sequence.poll(power,board,true,false,201);
    check(board.calls=="Q0","soft-off without STOP entered STOP");
    ControllerServer server(ControllerProfile::diagnostic);
    PicoOsStm32Frame request{},response{};request.command=PICOOS_STM32_COMMAND_POWER_PREPARE;
    check(server.handle(request,0,response)==PICOOS_STM32_STATUS_UNSUPPORTED,"power enabled by default");
    server.enable_power(true);
    check(server.handle(request,0,response)==PICOOS_STM32_STATUS_OK,"admitted power refused");
    request.command=PICOOS_STM32_COMMAND_BACKLIGHT_SET;request.payload_size=2;
    check(server.handle(request,0,response)==PICOOS_STM32_STATUS_UNSUPPORTED,"unimplemented capability exposed");
    std::cout << "controller power sequence passed\n";
}
