#include "app/bluetooth_input.hpp"
#include "bluetooth_stubs/radio_fixture.hpp"
#include <ble/gatt-service/hids_host.h>
#include <classic/hid_host.h>
namespace {
btstack_packet_handler_t profile_callback{};
btstack_timer_source_t* timer{};
btstack_packet_callback_registration_t upstream{};
std::uint8_t* descriptor_memory{};
std::uint16_t descriptor_capacity{},descriptor_size=6;
bool active_client{},classic_mode{};
unsigned declined{};
void packet(std::vector<std::uint8_t> p){p[1]=static_cast<std::uint8_t>(p.size()-2);profile_callback(HCI_EVENT_PACKET,0,p.data(),static_cast<std::uint16_t>(p.size()));}
void upstream_event(std::uint8_t,std::uint16_t,std::uint8_t* p,std::uint16_t){
    if(p[0]==HCI_EVENT_DISCONNECTION_COMPLETE && active_client){
        require(descriptor_memory!=nullptr,"descriptor storage survives upstream cleanup");active_client=false;
    }
}
void client_up(bool classic){
    if(classic){std::vector<std::uint8_t> p(15);p[0]=HCI_EVENT_HID_META;p[2]=HID_SUBEVENT_CONNECTION_OPENED;p[3]=77;p[6]=2;p[12]=42;packet(p);packet({HCI_EVENT_HID_META,0,HID_SUBEVENT_DESCRIPTOR_AVAILABLE,77,0,0});}
    else{std::vector<std::uint8_t> p(36);p[0]=HCI_EVENT_META_GAP;p[2]=GAP_SUBEVENT_LE_CONNECTION_COMPLETE;p[4]=42;p[8]=1;event(p);
        std::vector<std::uint8_t> secure(12);secure[0]=SM_EVENT_REENCRYPTION_COMPLETE;secure[2]=42;event(secure,true);
        packet({HCI_EVENT_GATTSERVICE_META,0,GATTSERVICE_SUBEVENT_HID_SERVICE_CONNECTED,77,0,0,HID_PROTOCOL_MODE_REPORT,1});}
}
void input(std::span<const std::uint8_t> bytes,bool classic){
    const auto header=classic?7U:9U;std::vector<std::uint8_t> p(header+bytes.size());p[0]=classic?HCI_EVENT_HID_META:HCI_EVENT_GATTSERVICE_META;p[2]=classic?HID_SUBEVENT_REPORT:GATTSERVICE_SUBEVENT_HID_REPORT;p[3]=77;
    if(!classic)p[6]=1;
    little_endian_store_16(p.data(),classic?5:7,static_cast<std::uint16_t>(bytes.size()));std::copy(bytes.begin(),bytes.end(),p.begin()+header);packet(p);
}
}
namespace calc::app::bluetooth {void initialize_gatt_client(){}}
extern "C" {
void btstack_run_loop_set_timer(btstack_timer_source_t*,std::uint32_t){}
void btstack_run_loop_add_timer(btstack_timer_source_t* p){require(!timer,"single timer");timer=p;}
int btstack_run_loop_remove_timer(btstack_timer_source_t* p){if(timer==p)timer=nullptr;return 1;}
bool gap_authenticated(hci_con_handle_t){return true;}
bool gap_secure_connection(hci_con_handle_t){return true;}
std::uint8_t gap_encryption_key_size(hci_con_handle_t){return 16;}
gap_security_level_t gap_security_level(hci_con_handle_t){return LEVEL_3;}
void hids_host_init(std::uint8_t* data,std::uint16_t size){require(data || !active_client,"no dangling upstream descriptor");descriptor_memory=data;descriptor_capacity=size;upstream.callback=upstream_event;if(std::find(hci.begin(),hci.end(),&upstream)==hci.end())hci.push_back(&upstream);}
void hid_host_init(std::uint8_t* data,std::uint16_t size){hids_host_init(data,size);}
void hid_host_register_packet_handler(btstack_packet_handler_t cb){profile_callback=cb;}
std::uint8_t hid_host_connect(bd_addr_t address,hid_protocol_mode_t mode,std::uint16_t* cid){require(address[5]==2 && mode==HID_PROTOCOL_MODE_REPORT,"selected Classic report mode");*cid=77;active_client=true;classic_mode=true;return 0;}
std::uint8_t hids_host_connect(hci_con_handle_t link,btstack_packet_handler_t cb,hid_protocol_mode_t mode,std::uint16_t* cid){require(link==42 && mode==HID_PROTOCOL_MODE_REPORT,"selected BLE report mode");profile_callback=cb;*cid=77;active_client=true;classic_mode=false;return 0;}
const std::uint8_t* hid_descriptor_storage_get_descriptor_data(std::uint16_t){return descriptor_memory;}
std::uint16_t hid_descriptor_storage_get_descriptor_len(std::uint16_t){return descriptor_size;}
const std::uint8_t* hids_host_descriptor_storage_get_descriptor_data(std::uint16_t,std::uint8_t){return descriptor_memory;}
std::uint16_t hids_host_descriptor_storage_get_descriptor_len(std::uint16_t,std::uint8_t){return descriptor_size;}
std::uint8_t hid_host_decline_connection(std::uint16_t){++declined;return 0;}
}
int main(){
    using namespace calc::app::bluetooth;namespace bt=calc::bluetooth;
    Manager manager;require(manager.initialize(true,true),"initialize");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    bt::PeerHandle le{},classic{};
    require(manager.model().restore_peer({{0,0,0,0,0,1},bt::AddressKind::le_public},"LE Keyboard","",false,le)==bt::Result::ok,"LE peer");
    require(manager.model().restore_peer({{0,0,0,0,0,2},bt::AddressKind::classic},"Classic Pad","",false,classic)==bt::Result::ok,"Classic peer");classic_key=true;
    InputTransport input_service(manager);const auto* api=input_service.api();auto* ctx=api->context;
    CalcBluetoothPeer target{};std::uint32_t session{};
    auto next=[&](std::uint32_t kind){CalcBluetoothInputEvent e{};e.struct_size=sizeof(e);require(api->poll_event(ctx,session,&e)==CALC_OK && e.kind==kind,"input event");return e;};
    for(bool classic_target:{true,false,true}){
        require(api->peer(ctx,classic_target?1:0,&target)==CALC_OK && api->open(ctx,target.token,&session)==CALC_OK,"open explicit input peer");
        require(timer && descriptor_capacity==1024,"bounded descriptor allocation and connection timer");descriptor_memory[0]=0x05;descriptor_memory[1]=1;client_up(classic_target);
        require(next(CALC_BT_INPUT_LINK).state==CALC_BT_INPUT_CONNECTED && !timer,"connected after descriptor ready");
        std::uint8_t copied[8]{};std::uint32_t size{},total{};
        require(api->descriptor(ctx,session,0,0,copied,8,&size,&total)==CALC_OK && size==6 && total==6 && copied[0]==5,"descriptor copied");
        const std::uint8_t le_report[]{1,4,0};const std::uint8_t classic_report[]{0xa1,1,4,0};input(classic_target?std::span<const std::uint8_t>(classic_report):std::span<const std::uint8_t>(le_report),classic_target);
        const auto e=next(CALC_BT_INPUT_REPORT);require(e.size==3 && e.data[0]==1 && e.data[1]==4,"wire envelope removed, report ID preserved");
        require(api->descriptor(ctx,session,0,7,copied,8,&size,&total)==CALC_ERROR_INVALID_ARGUMENT,"descriptor bounds");
        input_service.app_exit();require(!manager.claim_profile(),"exit retains pending link");drop();require(!active_client && !descriptor_memory && manager.claim_profile(),"upstream cleanup before storage release on role switch");manager.release_profile();
    }
    api->peer(ctx,0,&target);require(api->open(ctx,target.token,&session)==CALC_OK,"overflow setup");client_up(false);next(CALC_BT_INPUT_LINK);
    const std::uint8_t report[]{1,4};for(unsigned i=0;i<33;++i)input(report,false);
    require(next(CALC_BT_INPUT_FAULT).error==CALC_ERROR_OUT_OF_MEMORY,"overflow is terminal and visible");drop();api->close(ctx,session);
    require(api->open(ctx,target.token,&session)==CALC_OK,"descriptor overflow setup");descriptor_size=1024;client_up(false);
    require(next(CALC_BT_INPUT_FAULT).error==CALC_ERROR_OUT_OF_MEMORY,"full upstream descriptor storage rejected");drop();api->close(ctx,session);
    require(api->open(ctx,target.token,&session)==CALC_OK,"preconnection cancel");input_service.app_exit();event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});require(!manager.profile_owned() && !descriptor_memory && !timer,"cancel cleanup after OFF");
    packet({HCI_EVENT_HID_META,0,HID_SUBEVENT_INCOMING_CONNECTION,88,0});require(declined==1,"unsolicited Classic connection declined");
    std::cout<<"HID input BLE/Classic descriptors, reports, role-switch lifetime, overflow and exit passed\n";
}
