#pragma once
#include <calc/keyboard_output.hpp>
#include <cstdio>
namespace calc::sim {
// A report sink, never SendInput or another host input-injection mechanism.
class HostKeyboardOutput {
public:
    HostKeyboardOutput(){model_.connection(true);pump();}
    const CalcKeyboardOutputApi* api()const{return &api_;}
    void reclaim(){model_.reclaim();pump();}
private:
    void pump(){hid::OutputReport report{};while(model_.front(report)){
        if(report.report_id==2)std::printf("[media capture] usage=%04x\n",report.consumer);
        else if(report.interface)std::printf("[mouse capture] buttons=%u x=%d y=%d wheel=%d\n",report.pointer.buttons,report.pointer.x,report.pointer.y,report.pointer.wheel);
        else {const auto& k=report.keyboard;std::printf("[keyboard capture] modifiers=%02x keys=%02x,%02x,%02x,%02x,%02x,%02x\n",k.modifiers,k.keys[0],k.keys[1],k.keys[2],k.keys[3],k.keys[4],k.keys[5]);}
        model_.submitted();model_.completed(report.interface);
    }}
    static CalcResult status(void* c,CalcKeyboardOutputStatus* out){
        if(!out || out->struct_size<sizeof(*out))return CALC_ERROR_INVALID_ARGUMENT;
        auto& s=*static_cast<HostKeyboardOutput*>(c);s.pump();*out=s.model_.status();return CALC_OK;
    }
    static CalcResult open(void* c,CalcKeyboardOutputHandle* h){if(!h)return CALC_ERROR_INVALID_ARGUMENT;return static_cast<HostKeyboardOutput*>(c)->model_.open(*h);}
    static CalcResult send(void* c,CalcKeyboardOutputHandle h,const CalcKeyboardReport* r){
        if(!r)return CALC_ERROR_INVALID_ARGUMENT;
        auto& s=*static_cast<HostKeyboardOutput*>(c);auto result=s.model_.send(h,*r);s.pump();return result;
    }
    static CalcResult close(void* c,CalcKeyboardOutputHandle h){auto& s=*static_cast<HostKeyboardOutput*>(c);auto r=s.model_.close(h);s.pump();return r;}
    static CalcResult pointer(void* c,CalcKeyboardOutputHandle h,std::uint32_t buttons,std::int32_t x,std::int32_t y,std::int32_t wheel){
        auto& s=*static_cast<HostKeyboardOutput*>(c);auto r=s.model_.pointer(h,buttons,x,y,wheel);s.pump();return r;
    }
    static CalcResult consumer(void* c,CalcKeyboardOutputHandle h,std::uint32_t usage){
        auto& s=*static_cast<HostKeyboardOutput*>(c);auto r=s.model_.consumer(h,usage);s.pump();return r;
    }
    hid::KeyboardOutput model_;
    CalcKeyboardOutputApi api_{sizeof(api_),this,status,open,send,close,pointer,consumer};
};
}
