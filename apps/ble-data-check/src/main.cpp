#include <calc/cpp.hpp>
#include <calc/ble_example_profile.hpp>
#include <array>
#include <algorithm>
#include <string_view>
namespace {
volatile std::uint32_t initialized_marker=0x424c4501U;
constexpr CalcColor background=CALC_COLOR_RGB(8,12,22),white=CALC_COLOR_RGB(245,247,250),blue=CALC_COLOR_RGB(16,108,255);
struct View {
    const CalcDisplayApi& d;std::array<std::array<char,48>,5> old{};bool dirty{};
    void text(int x,int y,std::string_view s,CalcColor color=white){d.draw_text(d.context,x,y,s.data(),s.size(),color,1);}
    void start(){d.clear(d.context,background);text(12,20,"BLE DATA CHECK",blue);text(12,42,"Unpaired 20-byte echo diagnostic");
        text(12,60,"Device: PicoOS Data Lab");text(12,88,"State:");text(12,112,"RX writes:");text(12,136,"TX queued:");
        text(12,164,"Last RX (hex):");text(12,270,"F1: advertise  F2: disconnect");text(12,294,"Esc / F10: close Bluetooth + exit");dirty=true;}
    void row(unsigned index,std::string_view s){
        if(s==std::string_view(old[index].data()))return;
        const int x=index<3?100:12,y=index<3?88+static_cast<int>(index)*24:index==3?184:224;
        const auto width=static_cast<std::uint32_t>(6*std::max(s.size(),std::string_view(old[index].data()).size()));
        d.fill_rectangle(d.context,x,y,width,12,background);text(x,y,s);
        old[index].fill(0);std::copy_n(s.data(),std::min(s.size(),old[index].size()-1),old[index].data());dirty=true;
    }
    void number(unsigned row_index,unsigned value){std::array<char,11> text{};auto p=text.size()-1;do{text[--p]=static_cast<char>('0'+value%10);value/=10;}while(value);row(row_index,{text.data()+p,text.size()-1-p});}
    void present(){if(dirty){d.present(d.context);dirty=false;}}
};
}
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,const CalcLaunchInfo* launch){
    if(!launch || !calc::sdk::compatible(api,CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT,24))return CALC_ERROR_INCOMPATIBLE_ABI;
    if(initialized_marker!=0x424c4501U)return CALC_ERROR_IO;
    initialized_marker=0x424c4502U;
    View view{*api->display};view.start();
    const bool automated=(launch->flags&CALC_LAUNCH_FLAG_AUTOMATED_TEST)!=0;
    const bool available=calc_ble_data_is_available(api);
    const auto* ble=available?api->ble_data:nullptr;void* context=available?ble->context:nullptr;
    const auto profile=calc::bluetooth::data::example_profile();
    CalcBleDataConfig cfg{};cfg.struct_size=sizeof(cfg);cfg.interval_units=160;
    constexpr std::uint8_t advertising[]{2,1,6,17,7,0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,1,0,0x40,0x6e};
    constexpr std::string_view name="PicoOS Data Lab";
    std::copy(std::begin(advertising),std::end(advertising),cfg.advertising);cfg.advertising_size=sizeof(advertising);
    std::copy(name.begin(),name.end(),cfg.name);cfg.name_size=static_cast<std::uint8_t>(name.size());
    cfg.scan_response[0]=static_cast<std::uint8_t>(name.size()+1);cfg.scan_response[1]=9;
    std::copy(name.begin(),name.end(),cfg.scan_response+2);cfg.scan_response_size=static_cast<std::uint8_t>(name.size()+2);
    CalcBleDataSession session{};unsigned received{},sent{};CalcBleDataEvent pending{};bool has_pending{};
    const auto start=api->core->monotonic_microseconds(api->core->context);
    CalcResult result=available?CALC_OK:CALC_ERROR_UNSUPPORTED;
    view.number(1,0);view.number(2,0);
    for(;;){
        if(available && !session){
            result=ble->open(context,&cfg,&profile,&session);
            if(result==CALC_OK)result=ble->advertise(context,session,1);
            if(result!=CALC_OK)view.row(0,result==CALC_ERROR_WOULD_BLOCK?"Waiting":"Open failed");
            view.row(4,result==CALC_OK?"Echoes RX only while subscribed":result==CALC_ERROR_WOULD_BLOCK?"Waiting for radio / profile":"Close app and check Bluetooth");
        }
        if(session){
            if(!has_pending){
                CalcBleDataEvent event{};event.struct_size=sizeof(event);
                if(ble->poll_event(context,session,&event)==CALC_OK){
                    if(event.kind==CALC_BLE_DATA_RECEIVED_EVENT){
                        ++received;view.number(1,received);std::array<char,41> hex{};constexpr char digits[]="0123456789ABCDEF";
                        for(unsigned i=0;i<event.size;++i){hex[2*i]=digits[event.data[i]>>4];hex[2*i+1]=digits[event.data[i]&15];}
                        view.row(3,{hex.data(),2*event.size});pending=event;has_pending=true;
                    }else if(event.kind==CALC_BLE_DATA_OVERFLOW_EVENT || event.kind==CALC_BLE_DATA_TRANSPORT_ERROR_EVENT){view.row(4,"Transport fault: close + reopen app");}
                }
            }
            if(has_pending){
                result=ble->notify(context,session,pending.link_token,1,pending.data,pending.size);
                if(result==CALC_OK){ble->set_read_value(context,session,pending.link_token,1,pending.data,pending.size);++sent;view.number(2,sent);has_pending=false;}
                else if(result!=CALC_ERROR_WOULD_BLOCK && result!=CALC_ERROR_PERMISSION_DENIED){has_pending=false;view.row(4,"Send failed; inspect link state");}
            }
            CalcBleDataStatus status{};status.struct_size=sizeof(status);
            if(ble->status(context,session,&status)==CALC_OK){
                constexpr std::string_view names[]{"Closed","Idle","Advertising","Connected","Closing","Failed"};
                view.row(0,status.state<6?names[status.state]:"Unknown");
            }
        }else if(!available){view.row(0,"Unavailable");view.row(4,"BLE data candidate required");}
        view.present();
        if(automated && api->core->monotonic_microseconds(api->core->context)-start>=500000)break;
        CalcInputEvent input{};input.struct_size=sizeof(input);const auto read=api->input->poll_event(api->input->context,&input);
        if(read==CALC_ERROR_EXIT_REQUESTED || (read==CALC_OK && input.type==CALC_INPUT_EVENT_KEY_DOWN && input.key==CALC_KEY_BACK))break;
        if(session && read==CALC_OK && input.type==CALC_INPUT_EVENT_KEY_DOWN){
            if(input.key==CALC_KEY_MENU)ble->advertise(context,session,1);
            if(input.key==CALC_KEY_FUNCTION_2)ble->disconnect(context,session);
        }
        api->core->sleep_milliseconds(api->core->context,5);
    }
    if(session)ble->close(context,session);
    return available?CALC_OK:CALC_ERROR_UNSUPPORTED;
}
