#pragma once
#include <calc/api.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <span>
#include <string_view>

namespace calc::receiver {
struct InputField {
    uint8_t report_id;
    uint16_t application_page;
    uint8_t application_usage;
    uint16_t usage_page, first_usage, last_usage;
    uint8_t width, count;
    int16_t logical_min, logical_max;
    uint8_t flags; // HID Input flags: array 0, padding 1, variable 2, relative variable 6.
};
inline bool receiver_name(std::string_view name) {
    if(name.size()!=16 || !name.starts_with("PicoKey-"))return false;
    return std::all_of(name.begin()+8,name.end(),[](char c){return (c>='0'&&c<='9')||(c>='A'&&c<='F');});
}
// The BLE client checks the selected saved bond before issuing GATT writes.
// One acknowledged write at a time. ATT 0x11 means USB did not accept it.
class Receiver {
    const CalcBleClientApi* api_;
    enum class Stage { link,services,characteristics,profile,ready };
    Stage stage_{Stage::link};
    uint32_t handle_{};
    uint16_t first_{},last_{},input_{},media_input_{},control_{},reports_{};
    std::span<const InputField> fields_;
    unsigned profile_step_{};
    bool pending_{};
    struct Frame {uint8_t size{},bytes[20]{};};
    std::array<Frame,16> queue_{};
    unsigned head_{},count_{};
    uint64_t blocked_since_{};
    static bool uuid(const uint8_t* uuid,uint8_t characteristic) {
        uint8_t expected[]{0xb5,0x9c,0,characteristic,0xda,0x35,0x48,0xbf,0xa1,0x4d,0x0e,0x72,0x27,0x92,0xb4,0x41};
        return std::equal(expected,expected+16,uuid);
    }
    CalcResult submit_front() {
        const auto& frame=queue_[head_];
        CalcBleClientRequest request{};
        request.struct_size=sizeof(request);
        request.operation=CALC_BLE_CLIENT_WRITE;
        request.value_handle=reports_?reports_:frame.bytes[0]==3?media_input_:input_;
        request.size=frame.size;
        std::copy_n(frame.bytes,frame.size,request.data);
        const auto result=api_->request(api_->context,handle_,&request);
        pending_=result==CALC_OK;
        return result==CALC_ERROR_WOULD_BLOCK?static_cast<CalcResult>(CALC_OK):result;
    }
    CalcResult append(const Frame& f) {
        if(!ready())return CALC_ERROR_INVALID_STATE;
        if(count_==queue_.size())return CALC_ERROR_WOULD_BLOCK;
        queue_[(head_+count_)%queue_.size()]=f;
        if(++count_!=1)return CALC_OK;
        const auto result=submit_front();
        if(result!=CALC_OK)count_=0;
        return result;
    }
    void profile_request(CalcBleClientRequest& r) const {
        r.operation=CALC_BLE_CLIENT_WRITE;r.value_handle=control_;
        if(!profile_step_){r.size=3;r.data[0]=1;r.data[1]=1;r.data[2]=static_cast<uint8_t>(fields_.size());return;}
        if(profile_step_>fields_.size()){r.size=1;r.data[0]=3;return;}
        const auto& f=fields_[profile_step_-1];
        auto word=[&](unsigned at,uint16_t n){r.data[at]=static_cast<uint8_t>(n);r.data[at+1]=static_cast<uint8_t>(n>>8);};
        r.size=19;r.data[0]=2;r.data[1]=f.report_id;word(2,f.application_page);r.data[4]=f.application_usage;
        word(5,f.usage_page);word(7,f.first_usage);word(9,f.last_usage);
        r.data[11]=f.width;r.data[12]=f.count;word(13,static_cast<uint16_t>(f.logical_min));
        word(15,static_cast<uint16_t>(f.logical_max));r.data[17]=f.flags;
    }
public:
    // The immutable field definitions must outlive the session.
    explicit Receiver(const CalcApi* api,std::span<const InputField> fields={}):
        api_(calc_ble_client_is_available(api)?api->ble_client:nullptr),fields_(fields){}
    const CalcBleClientApi* pairing() const {
        return api_ && api_->struct_size>=sizeof(*api_) && api_->pair_begin && api_->pair_state && api_->receiver_pairing_version==CALC_BLE_RECEIVER_BUTTON_PAIRING?api_:nullptr;
    }
    CalcResult open(uint32_t peer,uint32_t* handle) {
        if(fields_.size()>16)return CALC_ERROR_INVALID_ARGUMENT;
        if(!pairing())return CALC_ERROR_UNSUPPORTED;
        const auto r=api_->open(api_->context,2,peer,&handle_);*handle=handle_;
        return r;
    }
    void close() {
        if(handle_)api_->close(api_->context,handle_);
        handle_=first_=last_=input_=media_input_=control_=reports_=0;
        pending_=false;head_=count_=profile_step_=0;blocked_since_=0;stage_=Stage::link;
    }
    bool ready() const {return handle_ && stage_==Stage::ready;}
    bool ready_for_motion() const {return ready() && count_==0;}
    CalcResult send_report(uint8_t id,std::span<const uint8_t> payload) {
        if(!ready() || !reports_)return CALC_ERROR_UNSUPPORTED;
        if(payload.empty() || payload.size()>19 || id>8)return CALC_ERROR_INVALID_ARGUMENT;
        unsigned expected=id==0?8:id==1?5:id==2?2:0;
        if(id>=3){
            unsigned bits=0;
            for(const auto& f:fields_)if(f.report_id==id)bits+=unsigned(f.width)*f.count;
            expected=bits/8;
        }
        if(payload.size()!=expected)return CALC_ERROR_INVALID_ARGUMENT;
        Frame f{};f.size=static_cast<uint8_t>(payload.size()+1);f.bytes[0]=id;
        std::copy(payload.begin(),payload.end(),f.bytes+1);return append(f);
    }
    CalcResult keyboard(const CalcKeyboardReport& report) {
        static_assert(sizeof(report)==8);
        Frame f{};f.size=9;f.bytes[0]=reports_?0:1;std::memcpy(f.bytes+1,&report,8);return append(f);
    }
    CalcResult mouse(uint8_t buttons,int8_t x,int8_t y,int8_t wheel=0) {
        if(reports_)return append({6,{1,buttons,static_cast<uint8_t>(x),static_cast<uint8_t>(y),static_cast<uint8_t>(wheel),0}});
        return append({5,{2,buttons,static_cast<uint8_t>(x),static_cast<uint8_t>(y),static_cast<uint8_t>(wheel)}});
    }
    bool supports_media() const {return ready() && (reports_ || media_input_);}
    CalcResult consumer(uint16_t usage) {
        if(!supports_media())return CALC_ERROR_UNSUPPORTED;
        if(reports_)return append({3,{2,static_cast<uint8_t>(usage),static_cast<uint8_t>(usage>>8)}});
        return append({3,{3,static_cast<uint8_t>(usage),static_cast<uint8_t>(usage>>8)}});
    }
    CalcResult poll(uint64_t now) {
        uint32_t state{};
        if(!handle_ || api_->status(api_->context,handle_,&state)!=CALC_OK ||
           state>=CALC_BLE_CLIENT_CLOSING)return CALC_ERROR_INVALID_STATE;
        if(state==CALC_BLE_CLIENT_CONNECTING)return CALC_OK;
        if(stage_==Stage::link)stage_=Stage::services;
        CalcBleClientEvent e{};e.struct_size=sizeof(e);
        for(unsigned i=0;i<32;++i) {
            const auto result=api_->poll_event(api_->context,handle_,&e);
            if(result==CALC_ERROR_WOULD_BLOCK)break;
            if(result!=CALC_OK || e.kind==CALC_BLE_CLIENT_FAULT)return CALC_ERROR_IO;
            if(e.kind==CALC_BLE_CLIENT_SERVICE && uuid(e.uuid,1)){first_=e.start_handle;last_=e.end_handle;}
            if(e.kind==CALC_BLE_CLIENT_CHARACTERISTIC && (e.properties&8) && uuid(e.uuid,2))input_=e.value_handle;
            if(e.kind==CALC_BLE_CLIENT_CHARACTERISTIC && (e.properties&8) && uuid(e.uuid,3))media_input_=e.value_handle;
            if(e.kind==CALC_BLE_CLIENT_CHARACTERISTIC && (e.properties&8) && uuid(e.uuid,4))control_=e.value_handle;
            if(e.kind==CALC_BLE_CLIENT_CHARACTERISTIC && (e.properties&8) && uuid(e.uuid,5))reports_=e.value_handle;
            if(e.kind!=CALC_BLE_CLIENT_COMPLETE)continue;
            pending_=false;
            if(e.status==0x11 && (stage_==Stage::profile || (stage_==Stage::ready && count_))){
                if(!blocked_since_)blocked_since_=now;
                if(now-blocked_since_>(stage_==Stage::profile?10000000U:1000000U))return CALC_ERROR_TIMEOUT;
                break;
            }
            if(e.status)return CALC_ERROR_IO;
            if(stage_==Stage::services){if(!first_)return CALC_ERROR_NOT_FOUND;stage_=Stage::characteristics;}
            else if(stage_==Stage::characteristics){
                if(control_ && reports_)stage_=Stage::profile;
                else if(!fields_.empty() || control_ || reports_ || !input_)return CALC_ERROR_UNSUPPORTED;
                else stage_=Stage::ready;
            }else if(stage_==Stage::profile){
                blocked_since_=0;
                if(++profile_step_>fields_.size()+1)stage_=Stage::ready;
            }
            else if(count_){head_=(head_+1)%queue_.size();--count_;blocked_since_=0;}
        }
        if(pending_ || (ready() && !count_))return CALC_OK;
        if(ready())return submit_front();
        CalcBleClientRequest r{};r.struct_size=sizeof(r);
        if(stage_==Stage::services)r.operation=CALC_BLE_CLIENT_SERVICES;
        else if(stage_==Stage::profile)profile_request(r);
        else {r.operation=CALC_BLE_CLIENT_CHARACTERISTICS;r.start_handle=first_;r.end_handle=last_;}
        const auto result=api_->request(api_->context,handle_,&r);
        pending_=result==CALC_OK;
        if(result==CALC_ERROR_WOULD_BLOCK)return CALC_OK;
        return result;
    }
};
}
