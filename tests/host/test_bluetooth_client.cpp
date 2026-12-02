#include "app/bluetooth_client.hpp"
#include <calc/keyboard_receiver.hpp>
#include "../../accessories/keyboard-receiver/receiver/input_profile.h"
#include "../../apps/usb-keyboard/src/mouse_mode.hpp"
#include "bluetooth_stubs/radio_fixture.hpp"
#include <ble/core.h>
#include <span>
constexpr unsigned BLE_GATT_STATUS_SUCCESS=0, NRF_SUCCESS=0;
#include "../../accessories/keyboard-receiver/receiver/write_reply.h"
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
// Model S140's write authorization contract at the far end of the retained
// GATT request. The Calc advances its queue only after a valid ATT reply.
void receiver_reply(std::uint8_t att_status=0, bool stack_fails=false){
    struct Request{uint16_t offset,len;const uint8_t* data;} request{0,retained_size,retained};
    struct Reply{
        struct{struct{uint16_t gatt_status;unsigned update;uint16_t offset,len;const uint8_t* p_data;} write;} params;
    } reply{};
    reply.params.write.gatt_status=att_status;
    bool aborted=false;
    auto authorize=[&](uint16_t link,const Reply* result){
        const auto& w=result->params.write;
        require(link==42 && w.update && w.gatt_status==att_status,"S140 write authorization");
        if(!att_status)require(!w.offset && w.len==retained_size && w.p_data==retained,"accepted report supplied to S140");
        else require(!w.len && !w.p_data,"busy report isn't committed");
        if(!stack_fails)complete(att_status);
        return stack_fails?1U:0U;
    };
    finishReceiverWrite(42,request,reply,authorize,[&](uint16_t link){aborted=link==42;});
    require(aborted==stack_fails,"failed authorization triggers receiver release and disconnect");
}
void value(std::uint8_t kind,std::uint16_t handle,std::span<const std::uint8_t> bytes){
    std::vector<std::uint8_t> p(12+bytes.size());p[0]=kind;p[2]=42;little_endian_store_16(p.data(),8,handle);little_endian_store_16(p.data(),10,static_cast<std::uint16_t>(bytes.size()));std::copy(bytes.begin(),bytes.end(),p.begin()+12);response(p);
}
}
extern "C" {
bool gap_authenticated(hci_con_handle_t){return valid_security;}
bool gap_secure_connection(hci_con_handle_t){return valid_security;}
std::uint8_t gap_encryption_key_size(hci_con_handle_t){return valid_security?16:0;}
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
    require(api->peer(ctx,2,0,&target)==CALC_ERROR_NOT_FOUND,"regular peers excluded from receiver list");
    require(manager.start_scan(),"scan for receiver");
    bt::ScanHandle sighting{};
    require(manager.model().observe({address,0,bt::Transport::low_energy,bt::Profile::none,"PicoKey-ABCDEF01",-35},sighting)==bt::Result::ok,"observe receiver");
    require(manager.pair_receiver(sighting),"button pairing");connected_client();
    std::vector<uint8_t> consent(12);consent[0]=SM_EVENT_JUST_WORKS_REQUEST;consent[2]=42;consent[11]=1;event(consent,true);
    mitm=false;paired();drop();
    require(api->peer(ctx,2,0,&target)==CALC_OK && std::string_view(target.name)=="PicoKey-ABCDEF01","receiver list after enrollment");
    require(api->open(ctx,2,target.token,&session)==CALC_OK,"open saved secure peer");
    connected_client();
    require(api->status(ctx,session,&state)==CALC_OK && state==CALC_BLE_CLIENT_CONNECTING,"link awaits encrypted bond");
    require(api->request(ctx,session,&r)==CALC_ERROR_INVALID_STATE,"GATT blocked during authentication");
    std::vector<std::uint8_t> encrypted(12);encrypted[0]=SM_EVENT_REENCRYPTION_COMPLETE;encrypted[2]=42;
    event(encrypted,true);next(CALC_BLE_CLIENT_LINK);
    valid_security=false;
    require(api->request(ctx,session,&r)==CALC_ERROR_PERMISSION_DENIED,"reject lost encryption");
    client.app_exit();drop();valid_security=true;
    calc::receiver::Receiver receiver(&root);
    require(receiver.open(target.token,&session)==CALC_OK,"receiver opens saved link");
    connected_client();event(encrypted,true);
    require(receiver.poll(1)==CALC_OK && !receiver.ready(),"start receiver service lookup");
    const std::array<std::uint8_t,16> uuid{0x41,0xb4,0x92,0x27,0x72,0x0e,0x4d,0xa1,0xbf,0x48,0x35,0xda,1,0,0x9c,0xb5};
    std::copy(uuid.begin(),uuid.end(),service.begin()+12);service[10]=20;response(service);complete();
    require(receiver.poll(2)==CALC_OK && !receiver.ready(),"receiver requests characteristic");
    std::copy(uuid.begin(),uuid.end(),characteristic.begin()+16);characteristic[28]=2;
    response(characteristic);characteristic[28]=3;characteristic[10]=16;response(characteristic);complete();require(receiver.poll(3)==CALC_OK && receiver.ready(),"receiver protocol matched");
    CalcKeyboardReport key{};key.modifiers=2;key.keys[0]=23; // Shift+T
    require(receiver.keyboard(key)==CALC_OK && receiver.keyboard({})==CALC_OK && receiver.mouse(1,-3,5)==CALC_OK,"queue press, release, mouse");
    require(receiver.poll(4)==CALC_OK && retained_size==9 && retained[0]==1 && retained[1]==2 && retained[3]==23,"first report is Shift+T");
    receiver_reply(0x11);require(receiver.poll(5)==CALC_OK && retained[1]==2 && retained[3]==23,"busy USB retries same report");
    receiver_reply();require(receiver.poll(6)==CALC_OK && retained_size==9 && std::all_of(retained+1,retained+9,[](auto byte){return byte==0;}),"then release Shift and all keys");
    receiver_reply();require(receiver.poll(7)==CALC_OK && retained_size==5 && retained[0]==2 && retained[1]==1 && retained[2]==253 && retained[3]==5,"relative USB mouse report");
    receiver_reply();require(receiver.poll(8)==CALC_OK,"mouse acknowledged");
    require(receiver.supports_media() && receiver.consumer(0x224)==CALC_OK && receiver.consumer(0)==CALC_OK,"queue receiver Back and release");
    require(retained_size==3 && retained[0]==3 && retained[1]==0x24 && retained[2]==2,"receiver forwards 16-bit usage");
    receiver_reply();require(receiver.poll(9)==CALC_OK && retained_size==3 && retained[1]==0 && retained[2]==0,"receiver media release follows press");
    receiver_reply();require(receiver.poll(10)==CALC_OK,"receiver media acknowledged");
    keyboard_app::MouseMode mode;
    CalcInputEvent toggle{sizeof(toggle),CALC_INPUT_EVENT_KEY_DOWN,CALC_KEY_NONE,CALC_INPUT_MODIFIER_CONTROL,']',0};
    require(mode.toggle(toggle),"enter receiver mouse mode");
    CalcInputEvent arrow{sizeof(arrow),CALC_INPUT_EVENT_KEY_DOWN,CALC_KEY_RIGHT,0,0,0};
    mode.event(arrow,100);
    keyboard_app::Motion motion{};
    require(mode.poll(100,motion,receiver.ready_for_motion()) && motion.x>0 &&
        receiver.mouse(0,static_cast<int8_t>(motion.x),0)==CALC_OK && retained_size==5 && retained[2]>0,
        "initial motion submitted immediately");
    for(unsigned i=1;i<=50;++i)
        require(!mode.poll(100+20000*i,motion,receiver.ready_for_motion()),"slow receiver must not queue arrow repeats");
    auto button=arrow;button.key=CALC_KEY_CONFIRM;
    mode.event(button,1000200);
    require(mode.poll(1000200,motion,receiver.ready_for_motion()) && motion.buttons==1 && !motion.x &&
        receiver.mouse(1,0,0)==CALC_OK,"press while busy preserves button without queued motion");
    button.type=arrow.type=CALC_INPUT_EVENT_KEY_UP;
    mode.event(arrow,1000300);mode.event(button,1000301);
    require(mode.poll(1000301,motion,receiver.ready_for_motion()) && !motion.buttons && !motion.x &&
        receiver.mouse(0,0,0)==CALC_OK,"release while busy");
    receiver_reply();require(receiver.poll(1000400)==CALC_OK && retained[1]==1 && !retained[2],"click follows last movement");
    receiver_reply();require(receiver.poll(1000500)==CALC_OK && !retained[1] && !retained[2],"button released without drift");
    receiver_reply();require(receiver.poll(1000600)==CALC_OK && receiver.ready_for_motion() &&
        !mode.poll(1000600,motion,true),"no stored movement after release");
    require(receiver.keyboard(key)==CALC_OK && retained_size==9,"new press immediately submitted after mouse");
    receiver_reply(0,true);receiver.close();drop();
    // A future app describes two signed joystick axes and eight buttons.
    // Drive its SDK handshake through the real GATT client and receiver encoder.
    constexpr calc::receiver::InputField fields[]{
        {3,1,4,1,0x30,0x31,8,2,-127,127,2},
        {3,1,4,9,1,8,1,8,0,1,2}
    };
    calc::receiver::Receiver joystick(&root,fields);
    require(joystick.open(target.token,&session)==CALC_OK,"open profile session");
    connected_client();event(encrypted,true);require(joystick.poll(1)==CALC_OK,"profile link");
    response(service);complete();require(joystick.poll(2)==CALC_OK,"discover profile endpoints");
    characteristic[28]=4;characteristic[10]=15;response(characteristic);
    characteristic[28]=5;characteristic[10]=18;response(characteristic);complete();
    require(joystick.poll(3)==CALC_OK && !joystick.ready() && retained_size==3 && retained[0]==1 && retained[1]==1 && retained[2]==2,"profile version and field count handshake");
    ReceiverInputProfile pending{};
    for(unsigned i=0;i<2;i++){
        receiver_reply();
        require(joystick.poll(4+i)==CALC_OK && pending.append(retained,retained_size),"receiver accepts declared field");
    }
    require(pending.complete() && pending.reportBytes(3)==3,"two axes and eight buttons");
    uint8_t descriptor[ReceiverInputProfile::maxDescriptor]{};
    const auto length=pending.encode(descriptor,sizeof descriptor);
    const uint8_t expected[]{
        6,1,0,9,4,0xa1,1,0x85,3,
        6,1,0,0x1a,0x30,0,0x2a,0x31,0,0x16,0x81,0xff,0x26,127,0,0x75,8,0x95,2,0x81,2,
        6,9,0,0x1a,1,0,0x2a,8,0,0x16,0,0,0x26,1,0,0x75,1,0x95,8,0x81,2,0xc0};
    require(length==sizeof expected && !memcmp(descriptor,expected,length),"host receives the declared HID layout");
    auto saved=pending;
    uint8_t invalid[19];memcpy(invalid,pending.fields[1],19);invalid[11]=17;
    require(!pending.append(invalid,19) && pending.same(saved),"invalid field leaves staged profile intact");
    ReceiverInputProfile repeated{};
    for(unsigned i=0;i<pending.count;i++)require(repeated.append(pending.fields[i],19),"repeat layout");
    require(repeated.same(saved),"identical reconnect layout can skip USB detach");
    memcpy(invalid,pending.fields[1],19);invalid[1]=4;invalid[9]=1;invalid[12]=1;
    require(repeated.append(invalid,19) && !repeated.complete(),"reject unaligned final report at commit");
    require(repeated.encode(descriptor,sizeof descriptor)==0,"partial layout cannot produce a USB descriptor");
    require(saved.encode(descriptor,sizeof descriptor)==length,"previous complete layout remains available");
    memcpy(invalid,pending.fields[0],19);invalid[12]=20;invalid[9]=0x43;
    require(!saved.append(invalid,19),"reject oversized extension report");
    receiver_reply();require(joystick.poll(7)==CALC_OK && retained_size==1 && retained[0]==3,"commit after all fields");
    receiver_reply(0x11);require(joystick.poll(8)==CALC_OK && !joystick.ready() && retained[0]==3,"wait for USB re-enumeration");
    receiver_reply();require(joystick.poll(9)==CALC_OK && joystick.ready(),"ready after receiver confirms layout");
    const uint8_t axes[]{42,192,5};
    require(joystick.send_report(3,{axes,2})==CALC_ERROR_INVALID_ARGUMENT,"reject incorrect report length");
    require(joystick.send_report(3,axes)==CALC_OK && retained_size==4 && retained[0]==3 && !memcmp(retained+1,axes,3),"input payload passes through unchanged");
    receiver_reply();joystick.close();drop();
    require(api->peer(ctx,1,0,&target)==CALC_OK,"restore regular saved target");
    require(api->open(ctx,1,target.token,&session)==CALC_OK,"cancel watchdog setup");client.app_exit();
    auto* cleanup_timer=timer;timer=nullptr;cleanup_timer->process(cleanup_timer);
    require(power_off>0 && !manager.claim_profile(),"stalled cancellation powers off without prematurely releasing ownership");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});require(!manager.profile_owned() && !timer,"OFF releases stalled cancellation");
    std::cout<<"BLE client discovery, copied requests, ATT errors, notification overflow, timeouts and cleanup passed\n";
}
