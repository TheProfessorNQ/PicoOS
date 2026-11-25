#include "app/bluetooth_client.hpp"
#include "bluetooth_stubs/radio_fixture.hpp"
#include <ble/core.h>
#include <span>
namespace {
btstack_packet_handler_t query{};
btstack_context_callback_registration_t* waiting_write{};
btstack_timer_source_t* timer{};
std::vector<gatt_client_notification_t*> listeners;
std::vector<std::uint8_t> written;
const std::uint8_t* retained{};
std::uint16_t retained_size{};
std::uint8_t query_error{};
void connected_client(){std::vector<std::uint8_t> p(36);p[0]=HCI_EVENT_META_GAP;p[2]=GAP_SUBEVENT_LE_CONNECTION_COMPLETE;p[4]=42;p[8]=1;event(p);}
void response(std::vector<std::uint8_t> p){p[1]=static_cast<std::uint8_t>(p.size()-2);require(query!=nullptr,"pending query callback");query(HCI_EVENT_PACKET,0,p.data(),static_cast<std::uint16_t>(p.size()));}
void complete(std::uint8_t error=0){response({GATT_EVENT_QUERY_COMPLETE,0,42,0,0,0,0,0,error});}
void value(std::uint8_t kind,std::uint16_t handle,std::span<const std::uint8_t> bytes){
    std::vector<std::uint8_t> p(12+bytes.size());p[0]=kind;p[2]=42;little_endian_store_16(p.data(),8,handle);little_endian_store_16(p.data(),10,static_cast<std::uint16_t>(bytes.size()));std::copy(bytes.begin(),bytes.end(),p.begin()+12);response(p);
}
}
extern "C" {
void gatt_client_init(){}
void gatt_client_mtu_enable_auto_negotiation(std::uint8_t enabled){require(!enabled,"bounded default MTU");}
void btstack_run_loop_set_timer(btstack_timer_source_t*,std::uint32_t){}
void btstack_run_loop_add_timer(btstack_timer_source_t* t){require(!timer,"single timer");timer=t;}
int btstack_run_loop_remove_timer(btstack_timer_source_t* t){if(timer==t)timer=nullptr;return 1;}
std::uint8_t gatt_client_discover_primary_services(btstack_packet_handler_t cb,hci_con_handle_t){query=cb;return query_error;}
std::uint8_t gatt_client_discover_characteristics_for_service(btstack_packet_handler_t cb,hci_con_handle_t,gatt_client_service_t* s){require(s->start_group_handle==1 && s->end_group_handle==20,"explicit service range");query=cb;return query_error;}
std::uint8_t gatt_client_read_value_of_characteristic_using_value_handle(btstack_packet_handler_t cb,hci_con_handle_t,std::uint16_t){query=cb;return query_error;}
std::uint8_t gatt_client_write_value_of_characteristic(btstack_packet_handler_t cb,hci_con_handle_t,std::uint16_t,std::uint16_t n,std::uint8_t* p){query=cb;retained=p;retained_size=n;return query_error;}
std::uint8_t gatt_client_write_value_of_characteristic_without_response(hci_con_handle_t,std::uint16_t,std::uint16_t n,std::uint8_t* p){written.assign(p,p+n);return 0;}
std::uint8_t gatt_client_request_to_write_without_response(btstack_context_callback_registration_t* p,hci_con_handle_t){waiting_write=p;return query_error;}
std::uint8_t gatt_client_write_client_characteristic_configuration(btstack_packet_handler_t cb,hci_con_handle_t,gatt_client_characteristic_t*,std::uint16_t){query=cb;return query_error;}
void gatt_client_listen_for_characteristic_value_updates(gatt_client_notification_t* p,btstack_packet_handler_t cb,hci_con_handle_t,gatt_client_characteristic_t*){query=cb;listeners.push_back(p);}
void gatt_client_stop_listening_for_characteristic_value_updates(gatt_client_notification_t* p){std::erase(listeners,p);}
void gatt_client_deserialize_service(const std::uint8_t* p,int o,gatt_client_service_t* s){s->start_group_handle=little_endian_read_16(p,o);s->end_group_handle=little_endian_read_16(p,o+2);reverse_128(p+o+4,s->uuid128);}
void gatt_client_deserialize_characteristic(const std::uint8_t* p,int o,gatt_client_characteristic_t* c){c->start_handle=little_endian_read_16(p,o);c->value_handle=little_endian_read_16(p,o+2);c->end_handle=little_endian_read_16(p,o+4);c->properties=little_endian_read_16(p,o+6);reverse_128(p+o+8,c->uuid128);}
}
int main(){
    using namespace calc::app::bluetooth;namespace bt=calc::bluetooth;
    Manager manager;require(manager.initialize(true,true),"initialize");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    ClientTransport client(manager);const auto* api=client.api();auto* ctx=api->context;
    CalcApi root{};root.struct_size=sizeof(root);root.abi_version=26;root.capabilities=CALC_CAPABILITY_BLE_CLIENT;root.ble_client=api;require(calc_ble_client_is_available(&root),"advertised API complete");
    bt::PeerHandle peer{};const bt::Address address{{0,0,0,0,0,1},bt::AddressKind::le_public};
    require(manager.model().restore_peer(address,"Sensor","Bench sensor",false,peer)==bt::Result::ok,"saved peer");
    CalcBluetoothPeer target{};require(api->peer(ctx,1,0,&target)==CALC_OK && std::string_view(target.name)=="Bench sensor","explicit alias target");
    std::uint32_t session{},state{};
    require(api->open(ctx,1,target.token,&session)==CALC_OK && timer,"connect bounded by radio timer");
    require(!manager.claim_profile() && api->scan(ctx,1)==CALC_ERROR_RESOURCE_BUSY,"exclusive ownership");connected_client();
    auto next=[&](std::uint32_t kind){CalcBleClientEvent e{};e.struct_size=sizeof(e);require(api->poll_event(ctx,session,&e)==CALC_OK && e.kind==kind,"event kind");return e;};
    require(next(CALC_BLE_CLIENT_LINK).status==CALC_BLE_CLIENT_CONNECTED && !timer,"connected event");
    CalcBleClientRequest r{};r.struct_size=sizeof(r);r.operation=CALC_BLE_CLIENT_SERVICES;
    require(api->request(ctx,session,&r)==CALC_OK,"discover");require(api->request(ctx,session,&r)==CALC_ERROR_WOULD_BLOCK,"no overlapping requests");
    std::vector<std::uint8_t> service(28);service[0]=GATT_EVENT_SERVICE_QUERY_RESULT;service[2]=42;service[8]=1;service[10]=20;service[27]=0xab;response(service);complete();
    auto e=next(CALC_BLE_CLIENT_SERVICE);require(e.start_handle==1 && e.end_handle==20 && e.uuid[0]==0xab,"service result canonical UUID");next(CALC_BLE_CLIENT_COMPLETE);
    r.operation=CALC_BLE_CLIENT_CHARACTERISTICS;r.start_handle=1;r.end_handle=20;
    require(api->request(ctx,session,&r)==CALC_OK,"characteristic discovery");
    std::vector<std::uint8_t> characteristic(32);characteristic[0]=GATT_EVENT_CHARACTERISTIC_QUERY_RESULT;characteristic[2]=42;characteristic[8]=2;characteristic[10]=3;characteristic[12]=6;characteristic[14]=0x1e;response(characteristic);complete();
    e=next(CALC_BLE_CLIENT_CHARACTERISTIC);require(e.value_handle==3 && e.properties==0x1e,"characteristic bounds and properties");next(CALC_BLE_CLIENT_COMPLETE);
    r.operation=CALC_BLE_CLIENT_WRITE;r.value_handle=3;r.size=3;r.data[0]=7;r.data[1]=8;r.data[2]=9;
    require(api->request(ctx,session,&r)==CALC_OK,"write accepted");r.data[0]=99;
    require(retained_size==3 && retained[0]==7,"async write owns copy");complete(ATT_ERROR_WRITE_NOT_PERMITTED);
    require(next(CALC_BLE_CLIENT_COMPLETE).status==ATT_ERROR_WRITE_NOT_PERMITTED,"ATT errors preserved");
    r.operation=CALC_BLE_CLIENT_WRITE_COMMAND;require(api->request(ctx,session,&r)==CALC_OK && waiting_write,"flow controlled command");
    r.data[0]=100;auto* ready=waiting_write;waiting_write=nullptr;ready->callback(ready->context);
    require(written==std::vector<std::uint8_t>({99,8,9}),"copied command sent without UI polling");next(CALC_BLE_CLIENT_COMPLETE);
    r.operation=CALC_BLE_CLIENT_READ;r.size=0;require(api->request(ctx,session,&r)==CALC_OK,"read");
    const std::uint8_t bytes[]{1,2,3,4};value(GATT_EVENT_CHARACTERISTIC_VALUE_QUERY_RESULT,3,bytes);complete();
    e=next(CALC_BLE_CLIENT_VALUE);require(e.size==4 && e.data[3]==4,"read bytes");next(CALC_BLE_CLIENT_COMPLETE);
    r.operation=CALC_BLE_CLIENT_SUBSCRIBE;r.subscription=1;r.end_handle=6;r.properties=0x10;
    require(api->request(ctx,session,&r)==CALC_OK && listeners.size()==1,"subscribe");complete();next(CALC_BLE_CLIENT_COMPLETE);
    value(GATT_EVENT_NOTIFICATION,3,bytes);require(next(CALC_BLE_CLIENT_NOTIFICATION).size==4,"subscription copied");
    r.subscription=0;require(api->request(ctx,session,&r)==CALC_OK,"unsubscribe");complete();next(CALC_BLE_CLIENT_COMPLETE);require(listeners.empty(),"listener removed");
    r.subscription=1;query_error=GATT_CLIENT_IN_WRONG_STATE;require(api->request(ctx,session,&r)==CALC_ERROR_WOULD_BLOCK && listeners.empty() && !timer,"busy rollback");query_error=0;
    require(api->request(ctx,session,&r)==CALC_OK,"subscribe again");complete();next(CALC_BLE_CLIENT_COMPLETE);
    for(unsigned i=0;i<33;++i)value(GATT_EVENT_NOTIFICATION,3,bytes);
    require(next(CALC_BLE_CLIENT_FAULT).status==static_cast<std::uint32_t>(CALC_ERROR_OUT_OF_MEMORY) && disconnected==1,"overflow visible and disconnects");drop();
    require(listeners.empty() && !timer,"disconnect clears listeners and timer");api->close(ctx,session);
    require(api->status(ctx,session,&state)==CALC_ERROR_INVALID_STATE,"old handle revoked");
    require(api->open(ctx,1,target.token,&session)==CALC_OK,"reopen");connected_client();next(CALC_BLE_CLIENT_LINK);
    r.operation=CALC_BLE_CLIENT_READ;require(api->request(ctx,session,&r)==CALC_OK,"timeout request");
    auto* expired=timer;timer=nullptr;expired->process(expired);require(next(CALC_BLE_CLIENT_FAULT).status==static_cast<std::uint32_t>(CALC_ERROR_TIMEOUT),"radio timer independent of app polling");
    client.app_exit();require(!manager.claim_profile(),"revoked link still owned");drop();require(!timer && manager.claim_profile(),"released only after disconnect");manager.release_profile();
    require(api->open(ctx,1,target.token,&session)==CALC_OK,"cancel connecting");client.app_exit();require(api->status(ctx,session,&state)==CALC_ERROR_INVALID_STATE && !manager.claim_profile(),"cancel revokes immediately");
    connected_client();require(!manager.claim_profile(),"late connection disconnected before release");drop();
    require(manager.claim_profile(),"cleanup complete");manager.release_profile();
    require(api->open(ctx,1,target.token,&session)==CALC_OK,"cancel watchdog setup");client.app_exit();
    auto* cleanup_timer=timer;timer=nullptr;cleanup_timer->process(cleanup_timer);
    require(power_off>0 && !manager.claim_profile(),"stalled cancellation powers off without prematurely releasing ownership");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});require(!manager.profile_owned() && !timer,"OFF releases stalled cancellation");
    std::cout<<"BLE client discovery, copied requests, ATT errors, notification overflow, timeouts and cleanup passed\n";
}
