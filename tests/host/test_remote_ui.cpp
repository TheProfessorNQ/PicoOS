#include "app/remote_ui_protocol.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
using calc::remote_ui::Protocol;
void check(bool ok,const char* why) {if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
int main() {
    struct State {std::vector<std::string> replies;unsigned captures{};bool success=true;} state;
    Protocol protocol([](void* p,std::uint32_t,std::uint32_t,const char* text){
        static_cast<State*>(p)->replies.emplace_back(text);},
        [](void* p,std::uint32_t,std::uint32_t){auto& s=*static_cast<State*>(p);++s.captures;return s.success;},&state,true);
    auto send=[&](std::string_view text,std::uint64_t now=0,bool available=true){
        for(char c:text) protocol.feed(c,now,available);
        protocol.feed('\n',now,available);
    };
    calc::input::Event event;
    send("PFT1 12345678 0 OPEN");check(state.replies.empty(),"ignore other protocol");
    send("PUI1 12345678 0 OPEN",0,false);check(state.replies.back()=="ERR BUSY","maintenance exclusion");
    send("PUI1 12345678 0 OPEN");check(state.replies.back()=="OK OPEN","open");
    send("PUI1 12345678 1 KEY b7 4");check(state.replies.back()=="OK KEY","tap accepted");
    send("PUI1 12345678 1 KEY b7 4");check(state.replies.back()=="ERR SEQUENCE","duplicate tap rejected");
    send("PUI1 12345678 2 SNAP");check(state.captures==0 && state.replies.back()=="ERR KEY_PENDING","capture cannot overtake tap");
    check(protocol.take(event,10) && event.code==0xb7 && event.modifiers==4 && event.state==calc::input::PhysicalState::pressed,"press");
    check(protocol.take(event,11) && event.state==calc::input::PhysicalState::released && state.replies.back()=="KEY_DONE","release acknowledges delivery");
    check(!protocol.take(event,12),"one tap only");
    send("PUI1 12345678 3 SNAP");check(state.captures==1 && state.replies.back()=="OK SNAP","capture");
    state.success=false;
    send("PUI1 12345678 4 SNAP");check(state.replies.back()=="ERR CAPTURE","capture errors propagate");
    send("PUI1 12345678 5 KEY a2 0");check(state.replies.back()=="ERR COMMAND","no held modifier injection");
    send("PUI1 12345678 6 KEY 100 0");check(state.replies.back()=="ERR COMMAND","no truncated code");
    send("PUI1 12345678 7 KEY 41 8");check(state.replies.back()=="ERR COMMAND","invalid modifiers");
    send("PUI1 87654321 8 KEY 41 0");check(state.replies.back()=="ERR SESSION","wrong token");
    send("PUI1 12345678 8 KEY 41 0",10);
    protocol.tick(30010,true);check(!protocol.take(event,30010000),"expiration discards undelivered tap");
    send(std::string(150,'x'));send("PUI1 12345678 0 OPEN");check(state.replies.back()=="OK OPEN","overflow line recovery");
    send("PUI1 12345678 1 KEY 90 0");protocol.tick(1,false);
    check(!protocol.take(event,1),"disconnect discards queued F10");
    send("PUI1 12345678 0 OPEN");send("PUI1 12345678 1 KEY b7 0");
    check(protocol.take(event,2) && event.state==calc::input::PhysicalState::pressed,"press before USB loss");
    protocol.tick(3,false);
    check(protocol.take(event,4) && event.state==calc::input::PhysicalState::released,
          "USB loss cannot leave an injected key held");
    check(!protocol.take(event,5),"release only once after cancellation");
    send("PUI1 12345678 0 OPEN");send("PUI1 12345678 1 CLOSE");
    check(state.replies.back()=="OK CLOSED","close");
    send("PUI1 12345678 0 OPEN");send("PUI1 12345678 1 CAPS");
    check(state.replies.back()=="OK CAPS SNAP KEY","test build advertises input");
    send("PUI1 12345678 2 CLOSE");

    State captured;
    Protocol capture_only([](void* p,std::uint32_t,std::uint32_t,const char* text){
        static_cast<State*>(p)->replies.emplace_back(text);},
        [](void* p,std::uint32_t,std::uint32_t){++static_cast<State*>(p)->captures;return true;},&captured);
    auto capture_send=[&](std::string_view text,bool available=true){
        for(char c:text) capture_only.feed(c,0,available);
        capture_only.feed('\n',0,available);
    };
    capture_send("PUI1 12345678 0 OPEN",false);
    check(captured.replies.back()=="ERR BUSY","capture respects file maintenance exclusion");
    capture_send("PUI1 12345678 0 OPEN");capture_send("PUI1 12345678 1 CAPS");
    check(captured.replies.back()=="OK CAPS SNAP","default build advertises capture only");
    capture_send("PUI1 12345678 2 KEY 41 0");
    check(captured.replies.back()=="ERR DISABLED" && !capture_only.take(event,1),
          "capture-only cannot queue or deliver a key");
    capture_send("PUI1 12345678 3 SNAP");
    check(captured.captures==1 && captured.replies.back()=="OK SNAP","capture remains usable after rejected input");
    capture_send("PUI1 12345678 4 CLOSE");
    check(!capture_only.active() && captured.replies.back()=="OK CLOSED","capture closes cleanly");
    capture_send("PUI1 12345678 0 OPEN");capture_only.tick(30000,true);
    check(!capture_only.active(),"capture session expires");
    capture_send("PUI1 12345678 0 OPEN");capture_only.tick(1,false);
    check(!capture_only.active(),"capture session closes on USB loss");
    std::cout<<"Remote UI protocol bounds, sequencing, taps and capture gates passed\n";
}
