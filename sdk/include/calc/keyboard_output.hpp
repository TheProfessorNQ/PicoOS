#ifndef CALC_KEYBOARD_OUTPUT_HPP
#define CALC_KEYBOARD_OUTPUT_HPP
#include <calc/api.h>
#include <array>
#include <cstdint>

namespace calc::hid {
struct PointerReport { std::uint8_t buttons{};std::int8_t x{},y{},wheel{},pan{}; };
static_assert(sizeof(PointerReport)==5);
struct OutputReport {
    union { CalcKeyboardReport keyboard{};PointerReport pointer;std::uint16_t consumer; };
    std::uint8_t interface{},report_id{};
};
// One owner and one ordered queue across both HID interfaces. Caller serializes.
class KeyboardOutput final {
public:
    static constexpr std::size_t queue_capacity=8;
    void connection(bool connected) {
        if(connected_==connected)return;
        connected_=connected;handle_=0;head_=count_=0;inflight_=false;
        release_=3;leds_=0;current_={};buttons_=0;
        if(consumer_)release_|=4;
    }
    void leds(std::uint8_t value){leds_=value&31u;}
    CalcKeyboardReport current()const{return current_;}
    PointerReport current_pointer()const{return {buttons_,0,0,0,0};}
    CalcKeyboardOutputStatus status()const{return {sizeof(CalcKeyboardOutputStatus),connected_,handle_!=0,leds_};}
    CalcResult open(CalcKeyboardOutputHandle& handle){
        handle=0;if(!connected_)return CALC_ERROR_INVALID_STATE;
        if(handle_)return CALC_ERROR_RESOURCE_BUSY;
        if(release_ || inflight_)return CALC_ERROR_WOULD_BLOCK;
        if(++generation_==0)++generation_;
        handle=handle_=generation_;return CALC_OK;
    }
    CalcResult send(CalcKeyboardOutputHandle handle,const CalcKeyboardReport& report){
        if(!valid(handle))return CALC_ERROR_INVALID_STATE;
        if(report.reserved)return CALC_ERROR_INVALID_ARGUMENT;
        for(std::size_t i=0;i<6;++i){
            const auto k=report.keys[i];if(k && (k<4 || k>0x73))return CALC_ERROR_INVALID_ARGUMENT;
            for(std::size_t j=0;j<i;++j)if(k && k==report.keys[j])return CALC_ERROR_INVALID_ARGUMENT;
        }
        OutputReport item{};item.keyboard=report;return enqueue(item);
    }
    CalcResult pointer(CalcKeyboardOutputHandle handle,std::uint32_t buttons,std::int32_t x,std::int32_t y,std::int32_t wheel){
        if(!valid(handle))return CALC_ERROR_INVALID_STATE;
        if((buttons&~31u) || x < -127 || x>127 || y < -127 || y>127 || wheel < -127 || wheel>127)
            return CALC_ERROR_INVALID_ARGUMENT;
        OutputReport item{};item.interface=1;item.report_id=1;
        item.pointer={static_cast<std::uint8_t>(buttons),static_cast<std::int8_t>(x),static_cast<std::int8_t>(y),static_cast<std::int8_t>(wheel),0};
        return enqueue(item);
    }
    std::uint16_t current_consumer()const{return consumer_;}
    CalcResult consumer(CalcKeyboardOutputHandle handle,std::uint32_t usage){
        if(!valid(handle))return CALC_ERROR_INVALID_STATE;
        if(usage>0x3ff)return CALC_ERROR_INVALID_ARGUMENT;
        OutputReport item{};item.interface=1;item.report_id=2;
        item.consumer=static_cast<std::uint16_t>(usage);
        return enqueue(item);
    }
    CalcResult close(CalcKeyboardOutputHandle handle){
        if(!handle || handle!=handle_)return CALC_ERROR_INVALID_ARGUMENT;
        reclaim();return CALC_OK;
    }
    void reclaim(){handle_=0;suspend();}
    // OS sleep releases both interfaces and discards pending input, keeping owner.
    void suspend(){head_=count_=0;release_=consumer_?7:3;}
    bool front(OutputReport& report)const{
        if(!connected_ || inflight_)return false;
        if(release_){report={};if(!(release_&1)){report.interface=1;if(release_&2){report.report_id=1;report.pointer={};}else{report.report_id=2;report.consumer=0;}}return true;}
        if(!count_)return false;
        report=queue_[head_];return true;
    }
    void submitted(){
        OutputReport report{};if(!front(report))return;
        inflight_=true;inflight_interface_=report.interface;
        inflight_release_=release_?static_cast<std::uint8_t>(1u<<report.report_id):0;
        if(report.report_id==2)consumer_=report.consumer;
        else if(report.interface)buttons_=report.pointer.buttons;else current_=report.keyboard;
        if(!release_ && count_){head_=static_cast<std::uint8_t>((head_+1)%queue_.size());--count_;}
    }
    void completed(std::uint8_t interface){
        if(!inflight_ || interface!=inflight_interface_)return;
        release_&=static_cast<std::uint8_t>(~inflight_release_);inflight_=false;
    }
private:
    bool valid(CalcKeyboardOutputHandle handle)const{return handle && handle==handle_ && connected_;}
    CalcResult enqueue(const OutputReport& item){
        if(count_==queue_.size())return CALC_ERROR_WOULD_BLOCK;
        queue_[(head_+count_)%queue_.size()]=item;++count_;return CALC_OK;
    }
    std::array<OutputReport,queue_capacity> queue_{};
    CalcKeyboardReport current_{};
    CalcKeyboardOutputHandle handle_{},generation_{};
    std::uint8_t head_{},count_{},leds_{},buttons_{},release_{3},inflight_interface_{},inflight_release_{};
    std::uint16_t consumer_{};
    bool connected_{},inflight_{};
};
}
#endif
