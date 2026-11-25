#pragma once
#include <calc/api.h>
#include <calc/ble_data_server.hpp>
#include <algorithm>

namespace calc::bluetooth::data {
// Resident/simulator boundary adapter. Never instantiate inside an app: backend
// owns radio serialization and every pointer crossing the ABI is copied.
template<class Backend> class Api final {
public:
    explicit Api(Backend& backend):backend_(backend),api_{sizeof(CalcBleDataApi),this,
        open,configure,advertise,status,poll_event,notify,set_value,disconnect,close}{}
    Api(const Api&)=delete;
    Api& operator=(const Api&)=delete;
    const CalcBleDataApi* api() const {return &api_;}
private:
    static Backend& backend(void* context){return static_cast<Api*>(context)->backend_;}
    static CalcResult result(Result r){
        switch(r){
        case Result::ok:return CALC_OK;
        case Result::invalid:return CALC_ERROR_INVALID_ARGUMENT;
        case Result::stale:return CALC_ERROR_NOT_FOUND;
        case Result::busy:return CALC_ERROR_WOULD_BLOCK;
        case Result::disconnected:return CALC_ERROR_INVALID_STATE;
        case Result::unsubscribed:return CALC_ERROR_PERMISSION_DENIED;
        case Result::overflow:return CALC_ERROR_NO_SPACE;
        case Result::fault:return CALC_ERROR_IO;
        case Result::no_memory:return CALC_ERROR_OUT_OF_MEMORY;
        case Result::disabled:return CALC_ERROR_PERMISSION_DENIED;
        }return CALC_ERROR_IO;
    }
    static bool config(const CalcBleDataConfig* in,Advertising& out){
        if(!in || in->struct_size<sizeof(*in) || in->reserved || in->reserved2)return false;
        std::copy_n(in->advertising,31,out.data.begin());std::copy_n(in->scan_response,31,out.response.begin());
        std::copy_n(in->name,32,out.name.begin());out.data_size=in->advertising_size;out.response_size=in->scan_response_size;
        out.name_size=in->name_size;out.interval_units=in->interval_units;return valid_advertising(out);
    }
    static CalcResult open(void* c,const CalcBleDataConfig* in,const CalcBleGattProfile* profile,CalcBleDataSession* out){
        if(!out)return CALC_ERROR_INVALID_ARGUMENT;
        *out=0;Advertising a{};if(!profile || !valid_profile(*profile) || !config(in,a))return CALC_ERROR_INVALID_ARGUMENT;
        return result(backend(c).open(a,*profile,*out));
    }
    static CalcResult configure(void* c,CalcBleDataSession s,const CalcBleDataConfig* in){
        Advertising a{};if(!config(in,a))return CALC_ERROR_INVALID_ARGUMENT;return result(backend(c).configure(s,a));
    }
    static CalcResult advertise(void* c,CalcBleDataSession s,std::uint32_t enabled){
        if(enabled>1)return CALC_ERROR_INVALID_ARGUMENT;
        return result(backend(c).advertise(s,enabled!=0));
    }
    static CalcResult status(void* c,CalcBleDataSession s,CalcBleDataStatus* out){
        if(!out || out->struct_size<sizeof(*out))return CALC_ERROR_INVALID_ARGUMENT;
        *out={sizeof(*out),0,0,0};Snapshot snap{};const auto r=backend(c).inspect(s,snap);
        if(r==Result::ok){out->state=static_cast<std::uint32_t>(snap.state);out->link_token=snap.link;out->subscribed=snap.subscribed;}
        return result(r);
    }
    static CalcResult poll_event(void* c,CalcBleDataSession s,CalcBleDataEvent* out){
        if(!out || out->struct_size<sizeof(*out))return CALC_ERROR_INVALID_ARGUMENT;
        *out={};out->struct_size=sizeof(*out);Event e{};const auto r=backend(c).event(s,e);
        if(r==Result::ok){out->kind=static_cast<std::uint32_t>(e.kind);out->link_token=e.link;out->size=e.value.size;out->characteristic=e.value.characteristic;std::copy(e.value.bytes.begin(),e.value.bytes.end(),out->data);}
        return result(r);
    }
    static CalcResult transmit(void* c,CalcBleDataSession s,std::uint32_t link,std::uint32_t id,const void* bytes,std::uint32_t size,bool read){
        if(size>(read?CALC_BLE_GATT_MAX_VALUE:payload_limit) || (size && !bytes))return CALC_ERROR_INVALID_ARGUMENT;
        const std::span<const std::uint8_t> value{static_cast<const std::uint8_t*>(bytes),size};
        return result(read?backend(c).set_value(s,link,id,value):backend(c).notify(s,link,id,value));
    }
    static CalcResult notify(void* c,CalcBleDataSession s,std::uint32_t l,std::uint32_t id,const void* b,std::uint32_t n){return transmit(c,s,l,id,b,n,false);}
    static CalcResult set_value(void* c,CalcBleDataSession s,std::uint32_t l,std::uint32_t id,const void* b,std::uint32_t n){return transmit(c,s,l,id,b,n,true);}
    static CalcResult disconnect(void* c,CalcBleDataSession s){return result(backend(c).disconnect(s));}
    static CalcResult close(void* c,CalcBleDataSession s){return result(backend(c).close(s));}
    Backend& backend_;CalcBleDataApi api_;
};
static_assert(static_cast<unsigned>(Kind::transport_error)==CALC_BLE_DATA_TRANSPORT_ERROR_EVENT);
static_assert(static_cast<unsigned>(State::failed)==CALC_BLE_DATA_FAILED);
}
