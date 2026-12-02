#pragma once
#include <calc/keyboard_receiver.hpp>
#include <calc/ui.hpp>
#include "../../common/text_line.hpp"

namespace keyboard_app {
inline CalcResult pair_receiver(const CalcApi* os,const CalcBleClientApi* api,calc::sdk::Canvas& canvas) {
    if(!api)return CALC_ERROR_UNSUPPORTED;
    constexpr auto bg=CALC_COLOR_RGB(9,13,25);
    calc::ui::ListBox list{1,{12,83,296,130}};
    picoos::terminal_ui::TextLine<> status{3,{12,220,296,22},0xffffff,bg};
    calc::ui::Form<2> form;
    form.add(list);form.add(status);
    std::array<CalcBluetoothPeer,8> peers{};std::array<std::string_view,8> names{};
    unsigned count=0;bool pairing=false,full=true,started=false;
    auto clock=[&](){return os->core->monotonic_microseconds(os->core->context);};
    const auto deadline=clock()+30000000;
    uint64_t next=0, choose_after=0, rescan_after=0;
    status.set_text("Searching for receivers...");
    struct Cancel {const CalcBleClientApi* api;~Cancel(){api->scan(api->context,0);}} cancel{api};
    for(;;){
        if(!started && clock()>=next){
            const auto r=api->scan(api->context,1);
            if(r==CALC_OK){started=true;rescan_after=clock()+7000000;}
            else if(r!=CALC_ERROR_WOULD_BLOCK)return r;
            next=started?clock():clock()+150000;
        }
        if(!pairing && clock()>=deadline && !count)return CALC_ERROR_NOT_FOUND;
        if(!pairing && started && !count && clock()>=rescan_after)started=false;
        if(!pairing && clock()>=next){
            for(unsigned i=0;started && i<64;++i){
                CalcBluetoothPeer p{};if(api->peer(api->context,0,i,&p)!=CALC_OK)break;
                if(!calc::receiver::receiver_name(p.name))continue;
                auto end=peers.begin()+count;
                if(std::any_of(peers.begin(),end,[&](const auto& known){return known.token==p.token;}))continue;
                if(count==peers.size())break;
                peers[count]=p;names[count]=peers[count].name;++count;
                list.set_items({names.data(),count});
                if(count==1){
                    choose_after=clock()+1000000;
                    status.set_text("Receiver found...");
                }else{
                    form.focus(1);
                    status.set_text("Select your receiver and press Enter");
                }
            }
            next=clock()+200000;
        }
        if(pairing){
            uint32_t state{};if(api->pair_state(api->context,&state)!=CALC_OK)return CALC_ERROR_IO;
            if(state==CALC_BLE_PAIR_SAVED)return CALC_OK;
            if(state==CALC_BLE_PAIR_FAILED)return CALC_ERROR_IO;
        }
        if(full){
            canvas.clear(bg);canvas.text(12,12,"Pair USB receiver",0xff9330,2);
            canvas.text(12,52,"Click receiver 3 times within 2 seconds.",0xffffff);
            canvas.text(12,68,"A single receiver pairs automatically.",0xffffff);
        }
        auto r=full?form.draw(canvas):form.draw_updates(canvas,bg);
        if(r!=CALC_OK)return r;
        full=false;canvas.present();
        CalcInputEvent e{};e.struct_size=sizeof(e);r=os->input->poll_event(os->input->context,&e);
        if(r==CALC_ERROR_EXIT_REQUESTED)return r;
        bool selected=false;
        if(r==CALC_OK){
            if(e.type==CALC_INPUT_EVENT_KEY_DOWN && e.key==CALC_KEY_BACK)return CALC_ERROR_CANCELLED;
            const auto action=form.handle(e).action;
            selected=action==calc::ui::Action::activated;
        }else if(r!=CALC_ERROR_WOULD_BLOCK)return r;
        if(!pairing && count && (selected || (count==1 && clock()>=choose_after))){
            r=api->pair_begin(api->context,peers[list.selected_index()].token);
            if(r!=CALC_OK)return r;
            pairing=true;list.set_enabled(false);status.set_text("Pairing receiver...");
        }
        os->core->sleep_milliseconds(os->core->context,15);
    }
}
}
