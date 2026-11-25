#include <calc/keyboard_output.hpp>
#include "../../apps/usb-keyboard/src/key_map.hpp"
#include "../../apps/usb-keyboard/src/mouse_mode.hpp"
#include <cstdlib>
#include <iostream>
void check(bool ok,const char* what){if(!ok){std::cerr<<what<<'\n';std::exit(1);}}
int main(){
    calc::hid::KeyboardOutput output;CalcKeyboardOutputHandle h{};calc::hid::OutputReport report{};
    check(output.open(h)==CALC_ERROR_INVALID_STATE && !h,"no host cannot arm");
    output.connection(true);check(output.open(h)==CALC_ERROR_WOULD_BLOCK,"initial release barrier");
    check(output.front(report) && !report.keyboard.keys[0],"connect emits all-up");output.submitted();
    check(output.open(h)==CALC_ERROR_WOULD_BLOCK,"wait for transfer completion");output.completed(report.interface);
    check(output.front(report) && report.interface==1,"connect also releases mouse");output.submitted();output.completed(1);
    check(output.open(h)==CALC_OK && h,"explicit arm");
    CalcKeyboardReport down{0,0,{4,0,0,0,0,0}};
    auto bad=down;bad.keys[1]=4;check(output.send(h,bad)==CALC_ERROR_INVALID_ARGUMENT,"duplicate usages rejected");
    for(unsigned i=0;i<calc::hid::KeyboardOutput::queue_capacity;++i)check(output.send(h,down)==CALC_OK,"bounded queue admission");
    check(output.send(h,down)==CALC_ERROR_WOULD_BLOCK,"full queue rejects without overwrite");
    check(output.front(report) && report.keyboard.keys[0]==4,"press present");output.submitted();
    check(output.close(h)==CALC_OK && !output.status().armed,"close revokes session immediately");
    check(!output.front(report),"in-flight report completes before release");output.completed(report.interface);
    check(output.front(report) && !report.keyboard.keys[0],"close drops pending presses, queues release");output.submitted();output.completed(report.interface);
    check(output.front(report) && report.interface==1,"close releases mouse");output.submitted();output.completed(1);
    auto stale=h;check(output.open(h)==CALC_OK && h!=stale,"fresh generation");
    check(output.send(stale,down)==CALC_ERROR_INVALID_STATE,"stale session rejected");
    check(output.send(h,down)==CALC_OK,"queued before detach");output.connection(false);output.connection(true);
    check(!output.status().armed && output.front(report) && !report.keyboard.keys[0],"detach discards keys, never rearms");
    output.submitted();output.completed(report.interface);check(output.front(report) && report.interface==1,"reconnect mouse release");output.submitted();output.completed(1);check(!output.front(report),"no replay on reconnect");
    output.leds(255);check(output.status().host_leds==31,"bounded host LED mask");
    check(output.open(h)==CALC_OK,"mouse owner");
    check(output.pointer(h,32,0,0,0)==CALC_ERROR_INVALID_ARGUMENT && output.pointer(h,0,128,0,0)==CALC_ERROR_INVALID_ARGUMENT,"pointer range checks");
    check(output.pointer(h,1,4,-2,0)==CALC_OK && output.send(h,down)==CALC_OK,"mixed reports queued");
    check(output.front(report) && report.interface==1 && report.pointer.buttons==1 && report.pointer.y==-2,"pointer order");output.submitted();
    output.completed(0);check(!output.front(report),"wrong endpoint completion ignored");output.completed(1);
    check(output.current_pointer().buttons==1 && output.current_pointer().x==0,"current pointer excludes motion");
    check(output.front(report) && report.interface==0 && report.keyboard.keys[0]==4,"keyboard follows pointer");output.submitted();output.completed(0);
    output.suspend();
    check(output.front(report) && report.interface==0 && report.keyboard.keys[0]==0,"sleep keyboard release");output.submitted();output.completed(0);
    check(output.front(report) && report.interface==1 && report.pointer.buttons==0,"sleep mouse release");output.submitted();output.completed(1);
    check(output.status().armed && !output.front(report),"sleep retains owner but discards all pending input");
    keyboard_app::HeldKeys keys;
    CalcInputEvent e{sizeof(e),CALC_INPUT_EVENT_KEY_DOWN,CALC_KEY_NONE,0,'a',0};
    check(keys.event(e,false) && keys.report().keys[0]==4,"ASCII usage");
    check(!keys.event(e,false),"typematic duplicate ignored");
    e.type=CALC_INPUT_EVENT_TEXT;check(!keys.event(e,false),"text duplicate ignored");
    e.type=CALC_INPUT_EVENT_KEY_UP;check(keys.event(e,false) && !keys.report().keys[0],"release clears usage");
    e.type=CALC_INPUT_EVENT_KEY_DOWN;e.codepoint='A';check(keys.event(e,true) && keys.report().modifiers==0,"host caps uppercase avoids double shift");
    keys.clear();e.codepoint='a';check(keys.event(e,true) && keys.report().modifiers==2,"host caps lowercase inverted");
    keys.clear();e.codepoint='!';check(keys.event(e,false) && keys.report().keys[0]==30 && keys.report().modifiers==2,"US punctuation");
    keys.clear();e.codepoint=0;e.key=CALC_KEY_FUNCTION_6;e.modifiers=CALC_INPUT_MODIFIER_SHIFT;
    check(keys.event(e,false) && keys.report().keys[0]==63 && keys.report().modifiers==0,"green F6 consumes shift");
    keyboard_app::MouseMode mouse;keyboard_app::Motion motion{};
    CalcInputEvent toggle{sizeof(toggle),CALC_INPUT_EVENT_KEY_DOWN,CALC_KEY_NONE,CALC_INPUT_MODIFIER_CONTROL,']',0};
    check(mouse.toggle(toggle) && mouse.active(),"Ctrl+] activates mouse");
    check(mouse.toggle(toggle) && mouse.active(),"toggle typematic suppressed");
    toggle.type=CALC_INPUT_EVENT_KEY_UP;check(mouse.toggle(toggle),"toggle release consumed");
    CalcInputEvent arrow{sizeof(arrow),CALC_INPUT_EVENT_KEY_DOWN,CALC_KEY_RIGHT,0,0,0};
    mouse.event(arrow,100);check(mouse.poll(100,motion) && motion.x==3,"immediate right movement");
    check(!mouse.poll(101,motion),"motion rate bounded");
    check(mouse.poll(700100,motion) && motion.x==6,"held arrow accelerates");
    CalcInputEvent click{sizeof(click),CALC_INPUT_EVENT_KEY_DOWN,CALC_KEY_ALT,0,0,0};
    mouse.event(click,700101);check(mouse.poll(700101,motion) && motion.buttons==2,"physical Alt holds right button");
    click.type=CALC_INPUT_EVENT_KEY_UP;mouse.event(click,700102);check(mouse.poll(700102,motion) && motion.buttons==0,"Alt release ends click despite sticky flag");
    toggle.type=CALC_INPUT_EVENT_KEY_DOWN;mouse.toggle(toggle);check(!mouse.active(),"toggle back to keyboard");
    check(mouse.event(arrow,700103),"old held arrow blocked after mode switch");
    arrow.type=CALC_INPUT_EVENT_KEY_UP;check(mouse.event(arrow,700104),"old arrow release consumed");
    arrow.type=CALC_INPUT_EVENT_KEY_DOWN;check(!mouse.event(arrow,700105),"fresh keyboard arrow allowed");
    std::cout<<"Keyboard ownership, release, backpressure and US mapping passed\n";
}
