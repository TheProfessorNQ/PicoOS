#include <calc/ble_example_profile.hpp>
#include "app/bluetooth_data_transport.hpp"
#include "bluetooth_stubs/radio_fixture.hpp"
#include "picoos_profiles.h"
#include "app/bluetooth_hid_transport.hpp"
#include "app/bluetooth_attributes.hpp"
#include "bluetooth_stubs/classic_hid_fixture.hpp"
#include <ble/att_db.h>
#include <ble/core.h>
namespace d=calc::bluetooth::data;
using calc::app::bluetooth::DataTransport;
using calc::app::bluetooth::Manager;
namespace {
att_connection_t connection{42,23,23,false,0,0,0,0}; // No encryption, authentication or pairing.
att_write_callback_t write_callback{};
att_read_callback_t read_callback{};
std::vector<att_service_handler_t*> services;
unsigned att_initializations{};
std::uint16_t dispatch_read(hci_con_handle_t c,std::uint16_t a,std::uint16_t o,std::uint8_t* b,std::uint16_t n){
    for(auto* s:services)if(a>=s->start_handle && a<=s->end_handle)return s->read_callback(c,a,o,b,n);
    return read_callback(c,a,o,b,n);
}
int dispatch_write(hci_con_handle_t c,std::uint16_t a,std::uint16_t m,std::uint16_t o,std::uint8_t* b,std::uint16_t n){
    for(auto* s:services)if(a>=s->start_handle && a<=s->end_handle)return s->write_callback(c,a,m,o,b,n);
    return write_callback(c,a,m,o,b,n);
}
btstack_context_callback_registration_t* pending{};
bool inline_send{},fail_send{};
std::vector<std::uint8_t> scan_response;
std::vector<std::vector<std::uint8_t>> sent;
constexpr std::uint16_t rx=258;
constexpr std::uint16_t tx=260;
constexpr std::uint16_t cccd=261;
std::vector<std::uint8_t> request(std::vector<std::uint8_t> bytes){
    std::array<std::uint8_t,512> response{};
    const auto size=att_handle_request(&connection,bytes.data(),static_cast<std::uint16_t>(bytes.size()),response.data());
    return {response.begin(),response.begin()+size};
}
std::vector<std::uint8_t> write_value(std::uint8_t opcode,std::uint16_t handle,std::span<const std::uint8_t> bytes){
    std::vector<std::uint8_t> p{opcode,static_cast<std::uint8_t>(handle),static_cast<std::uint8_t>(handle>>8)};
    p.insert(p.end(),bytes.begin(),bytes.end());return request(p);
}
void subscribe(bool enabled=true){const std::uint8_t bytes[]{static_cast<std::uint8_t>(enabled),0};
    require(write_value(ATT_WRITE_REQUEST,cccd,bytes)==std::vector<std::uint8_t>{ATT_WRITE_RESPONSE},"unpaired CCCD write");}
void drain_one(){require(pending!=nullptr,"pending can-send");auto* p=pending;pending=nullptr;p->callback(p->context);}
d::Event next(DataTransport& data,std::uint32_t session,d::Kind kind){d::Event e{};
    require(data.event(session,e)==d::Result::ok && e.kind==kind,"expected event");return e;}
}
extern "C" {
void gap_scan_response_set_data(std::uint8_t size,std::uint8_t* data){if(size)scan_response.assign(data,data+size);else scan_response.clear();}
void att_server_init(const std::uint8_t* db,att_read_callback_t read,att_write_callback_t write){
    ++att_initializations;att_set_db(db);read_callback=read;write_callback=write;att_set_read_callback(dispatch_read);att_set_write_callback(dispatch_write);
}
std::uint8_t att_server_request_to_send_notification(btstack_context_callback_registration_t* p,hci_con_handle_t handle){
    require(handle==42 && !pending,"single connection and can-send registration");
    if(inline_send)p->callback(p->context);else pending=p;return ERROR_CODE_SUCCESS;
}
void att_server_register_service_handler(att_service_handler_t* s){
    for(auto* old:services)require(s->end_handle<old->start_handle || s->start_handle>old->end_handle,"nonoverlapping fixed service registration");
    services.push_back(s);
}
std::uint8_t att_server_register_can_send_now_callback(btstack_context_callback_registration_t* p,hci_con_handle_t c){return att_server_request_to_send_notification(p,c);}
bool gap_authenticated(hci_con_handle_t){return true;}
bool gap_secure_connection(hci_con_handle_t){return true;}
std::uint8_t gap_encryption_key_size(hci_con_handle_t){return 16;}
std::uint8_t gap_whitelist_clear(){return 0;}
std::uint8_t gap_whitelist_add(bd_addr_type_t,const bd_addr_t){return 0;}
std::vector<std::uint8_t> indicated;
std::uint8_t att_server_indicate(hci_con_handle_t handle,std::uint16_t attr,const std::uint8_t* bytes,std::uint16_t size){
    require(handle==42 && attr==ATT_CHARACTERISTIC_2A05_01_VALUE_HANDLE,"cache indication for subscribed host");
    indicated.assign(bytes,bytes+size);return ERROR_CODE_SUCCESS;
}
std::uint16_t att_server_get_mtu(hci_con_handle_t){return connection.mtu;}
std::uint8_t att_server_notify(hci_con_handle_t handle,std::uint16_t attribute,const std::uint8_t* bytes,std::uint16_t size){
    require(handle==42 && attribute!=0 && size<=20,"notification handle/MTU");
    if(fail_send)return ERROR_CODE_COMMAND_DISALLOWED;
    sent.emplace_back(bytes,bytes+size);return ERROR_CODE_SUCCESS;
}
}
int main(){
    Manager manager;require(manager.initialize(true,true),"manager initialize");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    calc::app::bluetooth::HidTransport hid(manager);
    require(hid.initialize(),"resident HID helper registered before app profiles");
    DataTransport data(manager);std::uint32_t session{};
    auto a=d::example_advertising();require(data.open(a,d::example_profile(),session)==d::Result::ok,"data open");
    require(!manager.start_scan() && !manager.claim_profile(),"data ownership excludes other profiles");
    require(data.advertise(session,true)==d::Result::ok && advertising && !bondable,"open advertising");
    require(interval==160 && interval_max==160 && advert_type==0 && channels==7 && filter==0,"100ms ADV_IND all channels");
    require(adv==std::vector<std::uint8_t>(a.data.begin(),a.data.begin()+a.data_size) &&
            scan_response==std::vector<std::uint8_t>(a.response.begin(),a.response.begin()+a.response_size),"exact advertising payloads");
    a.interval_units=320;require(data.configure(session,a)==d::Result::ok && interval==320 && advertising,"runtime advertising update");
    auto invalid=a;invalid.data_size=32;require(data.configure(session,invalid)==d::Result::invalid && interval==320 && advertising,"invalid update preserves active data");
    connect();const auto link=next(data,session,d::Kind::connected).link;
    require(!advertising && !pairing && !data.state().subscribed(),"actual link distinct from CCCD, no forced pairing");
    const auto before_rejection=disconnected;
    std::vector<std::uint8_t> second(36);second[0]=HCI_EVENT_META_GAP;second[2]=GAP_SUBEVENT_LE_CONNECTION_COMPLETE;second[4]=43;second[6]=1;
    event(second);require(disconnected==before_rejection+1 && data.state().connection()==42,"reject second central without stealing current link");
    event({HCI_EVENT_DISCONNECTION_COMPLETE,0,0,43,0,0});require(data.state().connection()==42,"unrelated disconnect ignored");
    disconnected=0;
    // Read the declaration bytes through the actual ATT parser, not mock lookups.
    auto service=request({ATT_READ_REQUEST,0,1});
    require(service==std::vector<std::uint8_t>({ATT_READ_RESPONSE,0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,1,0,0x40,0x6e}),"exact MODUS service UUID");
    auto response=request({ATT_READ_REQUEST,static_cast<std::uint8_t>(rx-1),1});
    require(response.size()==20 && response[0]==ATT_READ_RESPONSE && response[1]==0x0c,"RX Write and Write Without Response properties");
    service[13]=2;require(std::equal(service.begin()+1,service.end(),response.begin()+4),"exact RX UUID");
    response=request({ATT_READ_REQUEST,static_cast<std::uint8_t>(tx-1),1});
    require(response.size()==20 && response[1]==0x12,"TX Read and Notify properties");
    service[13]=3;require(std::equal(service.begin()+1,service.end(),response.begin()+4),"exact TX UUID");
    response=request({ATT_READ_REQUEST,static_cast<std::uint8_t>(rx),1});
    require(response.size()==5 && response[4]==ATT_ERROR_READ_NOT_PERMITTED,"RX not readable");
    response=write_value(ATT_WRITE_REQUEST,tx,{});
    require(response.size()==5 && response[4]==ATT_ERROR_WRITE_NOT_PERMITTED,"TX not writable");
    std::array<std::uint8_t,20> bytes{};
    for(unsigned i=0;i<bytes.size();++i)bytes[i]=static_cast<std::uint8_t>(i);
    for(unsigned size:{0U,1U,20U}){
        require(write_value(ATT_WRITE_REQUEST,rx,std::span(bytes).first(size))==std::vector<std::uint8_t>{ATT_WRITE_RESPONSE},"unpaired Write Request");
        const auto e=next(data,session,d::Kind::received);require(e.value.size==size && std::equal(bytes.begin(),bytes.begin()+size,e.value.bytes.begin()),"exact RX bytes");
        require(write_value(ATT_WRITE_COMMAND,rx,std::span(bytes).first(size)).empty(),"Write Command no ATT response");
        require(next(data,session,d::Kind::received).value.size==size,"Write Command delivered");
    }
    require(data.notify(session,link,1,bytes)==d::Result::unsubscribed,"notify requires subscription");
    const std::uint8_t invalid_cccd[]{2,0};response=write_value(ATT_WRITE_REQUEST,cccd,invalid_cccd);
    require(response.size()==5 && response[4]==ATT_ERROR_VALUE_NOT_ALLOWED,"indications rejected");
    require(dispatch_write(42,rx,ATT_TRANSACTION_MODE_ACTIVE,0,bytes.data(),1)==ATT_ERROR_REQUEST_NOT_SUPPORTED,"prepared writes rejected");
    subscribe();next(data,session,d::Kind::subscription);
    require(request({ATT_READ_REQUEST,static_cast<std::uint8_t>(cccd),1})==std::vector<std::uint8_t>({ATT_READ_RESPONSE,1,0}),"CCCD readable");
    require(data.set_value(session,link,1,bytes)==d::Result::ok,"set TX Read snapshot");
    response=request({ATT_READ_BLOB_REQUEST,static_cast<std::uint8_t>(tx),1,17,0});
    require(response==std::vector<std::uint8_t>({ATT_READ_BLOB_RESPONSE,17,18,19}),"TX Read offset");
    response=request({ATT_READ_BLOB_REQUEST,static_cast<std::uint8_t>(tx),1,21,0});
    require(response.size()==5 && response[4]==ATT_ERROR_INVALID_OFFSET,"TX Read invalid offset");
    for(unsigned i=0;i<d::tx_capacity;++i){bytes[0]=static_cast<std::uint8_t>(i);require(data.notify(session,link,1,bytes)==d::Result::ok,"enqueue while radio busy");}
    require(data.notify(session,link,1,bytes)==d::Result::busy,"full TX busy");
    // Release asynchronous callback, then allow nested immediate callbacks. All
    // queued chunks must drain without any application/display polling.
    inline_send=true;drain_one();require(sent.size()==d::tx_capacity && !pending,"autonomous bounded drain");
    for(unsigned i=0;i<sent.size();++i)require(sent[i].size()==20 && sent[i][0]==i,"notification FIFO");
    inline_send=false;require(data.notify(session,link,1,bytes)==d::Result::ok,"pending before unsubscribe");
    subscribe(false);next(data,session,d::Kind::subscription);drain_one();require(sent.size()==d::tx_capacity,"no stale notification after unsubscribe");
    for(unsigned i=0;i<d::event_capacity;++i)require(write_value(ATT_WRITE_COMMAND,rx,bytes).empty(),"queued command while foreground busy");
    require(write_value(ATT_WRITE_COMMAND,rx,bytes).empty(),"overflow command has no ATT reply");
    next(data,session,d::Kind::overflow);require(disconnected==1,"overflow causes explicit disconnect");
    drop();data.close(session);require(data.open(a,d::example_profile(),session)==d::Result::ok,"reopen after failed link");
    require(data.advertise(session,true)==d::Result::ok,"restart advertising");connect();const auto newlink=next(data,session,d::Kind::connected).link;
    require(newlink!=link && data.notify(session,link,1,bytes)==d::Result::stale,"stale link rejected");
    require(request({ATT_READ_REQUEST,static_cast<std::uint8_t>(tx),1})==std::vector<std::uint8_t>{ATT_READ_RESPONSE},"no prior readable data leak");
    subscribe();next(data,session,d::Kind::subscription);inline_send=true;fail_send=true;
    require(data.notify(session,newlink,1,bytes)==d::Result::ok,"accepted enqueue before asynchronous failure");
    next(data,session,d::Kind::transport_error);require(disconnected==2,"send failure disconnect");
    drop();data.close(session);require(data.open(a,d::example_profile(),session)==d::Result::ok,"reopen for exit");
    require(data.advertise(session,true)==d::Result::ok,"advertise for exit");connect();next(data,session,d::Kind::connected);
    manager.app_exit();d::Event e{};require(data.event(session,e)==d::Result::stale && !manager.claim_profile(),"manager exit revokes app, retains radio until disconnect");
    drop();require(manager.claim_profile(),"profile released after disconnect");manager.release_profile();
    fail_send=false;inline_send=false;
    calc::bluetooth::PeerHandle peer{};
    const calc::bluetooth::Address address{{0,0,0,0,0,1},calc::bluetooth::AddressKind::le_public};
    require(manager.model().restore_peer(address,"Test PC","",false,peer)==calc::bluetooth::Result::ok,"restore selected host");
    stored_bond=true;const auto* public_hid=hid.api();CalcBluetoothPeer listed{};
    require(public_hid->peer(public_hid->context,0,&listed)==CALC_OK && std::string_view(listed.name)=="Test PC","public API lists named saved host");
    std::uint32_t hid_session{};
    require(public_hid->open(public_hid->context,listed.token,&hid_session)==CALC_OK && hid_session,"public explicit target opens HID without reset");
    require(address_mode==GAP_RANDOM_ADDRESS_TYPE_OFF && advertising && filter==2 && !bondable && interval==32 && interval_max==48,
        "saved keyboard identity restored after generic GATT; scans open, connections filtered");
    clock_ms+=calc::bluetooth::hid::Owner::connection_timeout_ms;
    hid.poll();
    require(advertising && interval==1600 && interval_max==2400 && filter==2,"same session survives fast to slow reconnect");
    require(!manager.set_enabled(false),"cannot power off an owned app session");
    CalcKeyboardReport key{};key.keys[0]=4;
    require(public_hid->keyboard(public_hid->context,hid_session,&key)==CALC_ERROR_WOULD_BLOCK,"no input before secure subscription");
    require(public_hid->pointer(public_hid->context,hid_session,0,128,0,0)==CALC_ERROR_INVALID_ARGUMENT,"pointer never truncates out of range movement");
    std::uint32_t blocked{};require(data.open(a,d::example_profile(),blocked)==d::Result::busy,"data cannot steal HID role");
    const auto links_before=disconnected;connect();
    require(disconnected==links_before,"inactive data does not disconnect HID");
    std::vector<std::uint8_t> secure(12);secure[0]=SM_EVENT_REENCRYPTION_COMPLETE;secure[2]=42;event(secure,true);
    connection.authenticated=connection.secure_connection=1;connection.encryption_key_size=16;
    calc::app::bluetooth::attribute_battery_level(78);
    auto read_handle=[](std::uint16_t handle){
        return request({ATT_READ_REQUEST,static_cast<std::uint8_t>(handle),static_cast<std::uint8_t>(handle>>8)});
    };
    require(read_handle(ATT_CHARACTERISTIC_2A19_01_VALUE_HANDLE)==std::vector<std::uint8_t>{ATT_READ_RESPONSE,78},"live BAS percentage");
    require(read_handle(ATT_CHARACTERISTIC_2A50_01_VALUE_HANDLE)==std::vector<std::uint8_t>({ATT_READ_RESPONSE,2,0x8a,0x2e,9,0,0x24,2}),"DIS PnP ID");
    require(read_handle(ATT_CHARACTERISTIC_ORG_BLUETOOTH_CHARACTERISTIC_HID_INFORMATION_01_VALUE_HANDLE).back()==0,"on-demand HID does not promise background availability");
    constexpr auto changed=ATT_CHARACTERISTIC_2A05_01_VALUE_HANDLE;
    constexpr auto ccc=ATT_CHARACTERISTIC_2A05_01_CLIENT_CONFIGURATION_HANDLE;
    const std::uint8_t subscribe_indications[]{2,0};
    require(write_value(ATT_WRITE_REQUEST,ccc,subscribe_indications)==std::vector<std::uint8_t>{ATT_WRITE_RESPONSE},"cache subscription");
    hid.poll();require(indicated.empty() && schema_stamps.size()==1,"first discovery records schema without interrupting pairing");
    schema_stamps.begin()->second.back()^=1; // Simulate a previously acknowledged firmware layout.
    write_value(ATT_WRITE_REQUEST,ccc,subscribe_indications);hid.poll();
    require(indicated==std::vector<std::uint8_t>({1,0,255,255}),"invalidate full old cache on schema change");
    std::uint8_t ack[]{ATT_EVENT_HANDLE_VALUE_INDICATION_COMPLETE,5,0,42,0,static_cast<std::uint8_t>(changed),0};
    for(auto* handler:services)if(handler->start_handle==changed)handler->packet_handler(HCI_EVENT_PACKET,0,ack,sizeof(ack));
    indicated.clear();
    write_value(ATT_WRITE_REQUEST,ccc,subscribe_indications);hid.poll();
    require(indicated.empty(),"acknowledged unchanged schema needs no second indication");
    const std::uint8_t enable[]{1,0};
    require(write_value(ATT_WRITE_REQUEST,ATT_CHARACTERISTIC_ORG_BLUETOOTH_CHARACTERISTIC_REPORT_01_CLIENT_CONFIGURATION_HANDLE,enable)==std::vector<std::uint8_t>{ATT_WRITE_RESPONSE},"HID subscribe");
    CalcBluetoothHidStatus hs{};hs.struct_size=sizeof(hs);
    require(public_hid->status(public_hid->context,hid_session,&hs)==CALC_OK && hs.state==CALC_BT_HID_CONNECTED && (hs.subscriptions&1),"public status exposes secure connected subscription");
    require(std::string_view(manager.keyboard_link_status().stage)=="KEYBOARD READY","keyboard notification subscription recorded");
    require(public_hid->keyboard(public_hid->context,hid_session,&key)==CALC_OK,"public secure HID key");
    drain_one();require(sent.back().size()==8 && sent.back()[2]==4,"real HID report after profile switch");
    constexpr auto control=ATT_CHARACTERISTIC_ORG_BLUETOOTH_CHARACTERISTIC_HID_CONTROL_POINT_01_VALUE_HANDLE;
    const std::uint8_t sleep[]{0},wake[]{1};
    write_value(ATT_WRITE_COMMAND,control,sleep);
    require(public_hid->status(public_hid->context,hid_session,&hs)==CALC_OK && hs.state==CALC_BT_HID_SUSPENDED &&
        public_hid->keyboard(public_hid->context,hid_session,&key)==CALC_ERROR_WOULD_BLOCK && !pending,
        "host suspend retains link and suppresses input");
    write_value(ATT_WRITE_COMMAND,control,wake);drain_one();
    require(sent.back()[2]==0,"resume sends neutral state");
    drop();require(advertising && interval==32 && filter==2,"link loss restarts fast advertising for same host");
    require(public_hid->status(public_hid->context,hid_session,&hs)==CALC_OK && hs.state==CALC_BT_HID_WAITING &&
        hs.subscriptions==0,"release old reports and retain selected session");
    connect();event(secure,true);
    write_value(ATT_WRITE_REQUEST,ATT_CHARACTERISTIC_ORG_BLUETOOTH_CHARACTERISTIC_REPORT_01_CLIENT_CONFIGURATION_HANDLE,enable);
    require(public_hid->keyboard(public_hid->context,hid_session,&key)==CALC_OK,"existing app token works after secure reconnect");drain_one();
    CalcGamepadReport pad{0x8001,0,-127,127,0,-1};
    require(public_hid->gamepad(public_hid->context,hid_session,&pad)==CALC_ERROR_WOULD_BLOCK,"gamepad requires its own subscription");
    require(write_value(ATT_WRITE_REQUEST,ATT_CHARACTERISTIC_ORG_BLUETOOTH_CHARACTERISTIC_REPORT_04_CLIENT_CONFIGURATION_HANDLE,enable)==std::vector<std::uint8_t>{ATT_WRITE_RESPONSE},"gamepad subscribe through real ATT");
    require(public_hid->gamepad(public_hid->context,hid_session,&pad)==CALC_OK,"public gamepad report");
    drain_one();require(sent.back()==std::vector<std::uint8_t>({1,128,129,127,0,255}),"real gamepad report bytes");
    pad.reserved=1;require(public_hid->gamepad(public_hid->context,hid_session,&pad)==CALC_ERROR_INVALID_ARGUMENT,"reserved fields rejected");
    response=write_value(ATT_WRITE_REQUEST,rx,bytes);require(response.size()==5 && response[4]==ATT_ERROR_INVALID_HANDLE,"app attributes absent during HID");
    manager.app_exit();drain_one();require(sent.back()[2]==0,"HID release on manager exit");
    drain_one();require(sent.back()==std::vector<std::uint8_t>(6,0),"gamepad neutral on exit");
    pending=nullptr;drop();
    require(public_hid->keyboard(public_hid->context,hid_session,&key)==CALC_ERROR_INVALID_STATE,"app exit revokes public token");
    require(att_initializations==1 && services.size()==3,"stable single ATT database and two handlers across switches");
    require(manager.forget(peer)==Manager::ForgetResult::removed,"fresh host enrollment starts without a saved bond");
    const auto before_host_setup=disconnected;
    require(manager.pair_new_host(),"open host enrollment");
    connect();compare();require(manager.confirm(),"confirm matching host code");paired();
    require(disconnected==before_host_setup && !bondable,"host remains connected after bond storage");
    const auto map_handle=ATT_CHARACTERISTIC_ORG_BLUETOOTH_CHARACTERISTIC_REPORT_MAP_01_VALUE_HANDLE;
    response=request({ATT_READ_REQUEST,static_cast<uint8_t>(map_handle),static_cast<uint8_t>(map_handle>>8)});
    require(response.size()>1 && response.front()==ATT_READ_RESPONSE,"host can discover report map after pairing");
    require(write_value(ATT_WRITE_REQUEST,ATT_CHARACTERISTIC_ORG_BLUETOOTH_CHARACTERISTIC_REPORT_01_CLIENT_CONFIGURATION_HANDLE,enable)==std::vector<std::uint8_t>{ATT_WRITE_RESPONSE},"host subscribes during setup");
    require(public_hid->keyboard(public_hid->context,hid_session,&key)==CALC_ERROR_INVALID_STATE,"setup alone cannot send input");
    const auto prompt=manager.model().pending_alias_prompt();
    require(prompt && manager.model().dismiss_alias_prompt(prompt)==calc::bluetooth::Result::ok,"accept saved device name");
    require(public_hid->peer(public_hid->context,0,&listed)==CALC_OK,"enumerate the newly bonded host");
    uint32_t fresh_session{};
    require(public_hid->open(public_hid->context,0xffff,&fresh_session)!=CALC_OK && manager.owns_pairing_connection(42),"another target cannot take the setup link");
    require(public_hid->open(public_hid->context,listed.token,&fresh_session)==CALC_OK && fresh_session && !advertising && !manager.owns_pairing_connection(42),"explicit selection takes existing host link");
    require(public_hid->status(public_hid->context,fresh_session,&hs)==CALC_OK && hs.state==CALC_BT_HID_CONNECTED && hs.subscriptions==1,"only current host subscriptions retained");
    require(public_hid->keyboard(public_hid->context,fresh_session,&key)==CALC_OK,"keyboard works without a second connection");
    drain_one();require(sent.back()[2]==4,"report delivered on same link");
    require(public_hid->close(public_hid->context,fresh_session)==CALC_OK,"close adopted link");
    drain_one();pending=nullptr;event({HCI_EVENT_DISCONNECTION_COMPLETE,0,0,42,0,0x13});
    require(manager.keyboard_link_status().disconnect_reason==0x13 && std::string_view(manager.keyboard_link_status().stage)=="KEYBOARD READY","preserve last stage and controller disconnect reason");
    // A completely unrelated two-service application, supplied at runtime.
    const auto previous_address=std::array<std::uint8_t,6>{random_address[0],random_address[1],random_address[2],random_address[3],random_address[4],random_address[5]};
    auto custom=d::example_profile();custom.services[0][0]=0x77;custom.service_count=2;std::copy_n(custom.services[0],16,custom.services[1]);custom.services[1][3]=9;
    custom.characteristic_count=3;custom.characteristics[2]=custom.characteristics[1];custom.characteristics[2].uuid[0]=0x99;custom.characteristics[2].service=1;
    custom.characteristics[2].value[0]=42;custom.characteristics[2].value_size=1;
    custom.descriptor_count=1;auto& desc=custom.descriptors[0];desc.characteristic=2;
    const std::uint8_t du[]{0,0,0x29,1,0,0,0x10,0,0x80,0,0,0x80,0x5f,0x9b,0x34,0xfb};std::copy_n(du,16,desc.uuid);desc.value_size=3;std::copy_n("abc",3,desc.value);
    require(data.open(a,custom,session)==d::Result::ok,"arbitrary app-defined profile admitted");
    custom.characteristics[2].value[0]=99; // Resident copy is independent.
    require(data.advertise(session,true)==d::Result::ok && !std::equal(previous_address.begin(),previous_address.end(),random_address),"schema change isolates central GATT cache identity");
    connect();next(data,session,d::Kind::connected);
    require(request({ATT_READ_REQUEST,8,1})==std::vector<std::uint8_t>({ATT_READ_RESPONSE,42}),"third characteristic initial value is copied");
    require(request({ATT_READ_REQUEST,10,1})==std::vector<std::uint8_t>({ATT_READ_RESPONSE,'a','b','c'}),"custom read-only descriptor encoded");
    require(write_value(ATT_WRITE_REQUEST,265,enable)==std::vector<std::uint8_t>{ATT_WRITE_RESPONSE},"third characteristic CCCD");
    const auto sub=next(data,session,d::Kind::subscription);require(sub.value.characteristic==2,"subscription event identifies characteristic");
    require(data.notify(session,data.state().link(),2,bytes)==d::Result::ok,"notify arbitrary characteristic");drain_one();
    data.close(session);drop();
    calc::bluetooth::PeerHandle classic_peer{};classic_key=true;
    require(manager.model().restore_peer({{0,0,0,0,0,2},calc::bluetooth::AddressKind::classic},"Classic computer","Classic desk",false,classic_peer)==calc::bluetooth::Result::ok,"Classic output peer");
    CalcBluetoothPeer classic_choice{};require(public_hid->peer(public_hid->context,1,&classic_choice)==CALC_OK && std::string_view(classic_choice.name)=="Classic desk","public HID lists Classic alias");
    require(public_hid->open(public_hid->context,classic_choice.token,&hid_session)==CALC_OK,"same public HID opens Classic host");
    classic_fixture::opened(64);classic_fixture::opened(65);
    hs.struct_size=sizeof(hs);require(public_hid->status(public_hid->context,hid_session,&hs)==CALC_OK && hs.subscriptions==15,"public Classic status");
    pad.reserved=0;require(public_hid->gamepad(public_hid->context,hid_session,&pad)==CALC_OK,"public Classic gamepad");classic_fixture::drain(65);
    require(classic_fixture::sent.back().second==std::vector<std::uint8_t>({0xa1,4,1,128,129,127,0,255}),"public Classic report matches BLE payload");
    require(public_hid->close(public_hid->context,hid_session)==CALC_OK,"public Classic close");
    for(unsigned i=0;i<4;++i)classic_fixture::drain(65);
    drop();require(public_hid->keyboard(public_hid->context,hid_session,&key)==CALC_ERROR_INVALID_STATE,"Classic token retired after release");
    require(data.open(a,d::example_profile(),session)==d::Result::ok && data.advertise(session,true)==d::Result::ok,"shutdown setup");
    connection.authenticated=connection.secure_connection=connection.encryption_key_size=0;
    connect();next(data,session,d::Kind::connected);manager.shutdown();
    require(data.event(session,e)==d::Result::stale,"shutdown revokes app before power-off");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});require(data.state().state()==d::State::closed,"power-off finishes pending cleanup");
    std::cout<<"Real GATT/ATT data transport, open access, read offsets, queued RX/TX and cleanup passed\n";
}
