#include "app/bluetooth_serial.hpp"
#include "bluetooth_stubs/radio_fixture.hpp"
#include <classic/rfcomm.h>
#include <classic/sdp_client_rfcomm.h>
#include <bluetooth_sdp.h>
namespace {
btstack_packet_handler_t serial_callback{},sdp_callback{};
btstack_timer_source_t* timer{};
unsigned credits{},send_requests{};
std::vector<std::uint8_t> output;
std::uint8_t send_error{};
std::uint8_t selected_channel{};
void serial_event(std::vector<std::uint8_t> p){p[1]=static_cast<std::uint8_t>(p.size()-2);serial_callback(HCI_EVENT_PACKET,0,p.data(),static_cast<std::uint16_t>(p.size()));}
void connection_up(){std::vector<std::uint8_t> p(13);p[0]=HCI_EVENT_CONNECTION_COMPLETE;p[3]=42;p[5]=2;event(p);}
void channel_up(std::uint16_t mtu=256){std::vector<std::uint8_t> p(17);p[0]=RFCOMM_EVENT_CHANNEL_OPENED;p[3]=2;p[9]=42;p[11]=selected_channel;p[12]=99;little_endian_store_16(p.data(),14,mtu);serial_event(p);}
void incoming(std::uint8_t value,std::size_t size){std::vector<std::uint8_t> bytes(size,value);serial_callback(RFCOMM_DATA_PACKET,99,bytes.data(),static_cast<std::uint16_t>(bytes.size()));}
}
extern "C" {
void rfcomm_init(){}
void btstack_run_loop_set_timer(btstack_timer_source_t*,std::uint32_t){}
void btstack_run_loop_add_timer(btstack_timer_source_t* p){require(!timer,"single timer");timer=p;}
int btstack_run_loop_remove_timer(btstack_timer_source_t* p){if(timer==p)timer=nullptr;return 1;}
gap_security_level_t gap_security_level(hci_con_handle_t){return LEVEL_3;}
std::uint8_t rfcomm_create_channel_with_initial_credits(btstack_packet_handler_t cb,bd_addr_t address,std::uint8_t channel,std::uint8_t initial,std::uint16_t* cid){require(address[5]==2 && !initial,"selected peer, no data before authentication");serial_callback=cb;selected_channel=channel;*cid=99;return 0;}
std::uint8_t rfcomm_grant_credits(std::uint16_t cid,std::uint8_t count){require(cid==99 && count==1,"bounded one-frame credit");++credits;return 0;}
std::uint8_t rfcomm_request_can_send_now_event(std::uint16_t cid){require(cid==99,"selected channel");++send_requests;return 0;}
std::uint8_t rfcomm_send(std::uint16_t cid,std::uint8_t* bytes,std::uint16_t size){require(cid==99 && size<=256,"MTU bounded send");if(send_error)return send_error;output.insert(output.end(),bytes,bytes+size);return 0;}
std::uint8_t sdp_client_query_rfcomm_channel_and_name_for_service_class_uuid(btstack_packet_handler_t cb,bd_addr_t address,std::uint16_t uuid){require(address[5]==2 && uuid==BLUETOOTH_SERVICE_CLASS_SERIAL_PORT,"SPP lookup on selected device");sdp_callback=cb;return 0;}
}
int main(){
    using namespace calc::app::bluetooth;namespace bt=calc::bluetooth;
    Manager manager;require(manager.initialize(true,true),"initialize");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    bt::PeerHandle peer{};const bt::Address address{{0,0,0,0,0,2},bt::AddressKind::classic};
    require(manager.model().restore_peer(address,"PC","Serial PC",false,peer)==bt::Result::ok,"saved peer");
    SerialTransport serial(manager);const auto* api=serial.api();auto* ctx=api->context;
    CalcBluetoothPeer target{};require(api->peer(ctx,0,&target)==CALC_OK && std::string_view(target.name)=="Serial PC","alias listing");
    std::uint32_t session{};require(api->open(ctx,target.token,1,&session)==CALC_ERROR_PERMISSION_DENIED,"missing real bond rejected");classic_key=true;
    require(api->open(ctx,target.token,0,&session)==CALC_OK && sdp_callback,"discover SPP");require(!manager.claim_profile(),"exclusive profile");connection_up();
    std::uint8_t found[]{SDP_EVENT_QUERY_RFCOMM_SERVICE,1,7};sdp_callback(HCI_EVENT_PACKET,0,found,sizeof(found));
    std::uint8_t done[]{SDP_EVENT_QUERY_COMPLETE,1,0};sdp_callback(HCI_EVENT_PACKET,0,done,sizeof(done));require(selected_channel==7,"discovered channel used");channel_up();
    CalcBluetoothSerialStatus status{};status.struct_size=sizeof(status);
    require(api->status(ctx,session,&status)==CALC_OK && status.state==CALC_BT_SERIAL_CONNECTED && !timer && credits==1,"connected credit and timeout cleanup");
    std::array<std::uint8_t,512> bytes{};for(unsigned i=0;i<bytes.size();++i)bytes[i]=static_cast<std::uint8_t>(i);
    const auto expected=bytes;
    require(api->write(ctx,session,bytes.data(),512)==CALC_OK && send_requests==1,"write queued");bytes.fill(0);
    require(api->write(ctx,session,bytes.data(),1)==CALC_ERROR_WOULD_BLOCK,"busy no overwrite");
    serial_event({RFCOMM_EVENT_CAN_SEND_NOW,0,99,0});serial_event({RFCOMM_EVENT_CAN_SEND_NOW,0,99,0});
    require(output.size()==512 && std::equal(output.begin(),output.end(),expected.begin()),"copied write split by MTU in order");
    for(std::uint8_t i=1;i<=4;++i)incoming(i,256);
    require(credits==4,"sender pauses at full receive capacity");
    std::array<std::uint8_t,257> read{};std::uint32_t size{};
    require(api->read(ctx,session,read.data(),257,&size)==CALC_OK && size==257 && read[0]==1 && read[255]==1 && read[256]==2 && credits==5,"read spans frames and resumes credit");
    incoming(5,256);
    std::vector<std::uint8_t> collected;
    for(;;){const auto r=api->read(ctx,session,read.data(),257,&size);if(r==CALC_ERROR_WOULD_BLOCK)break;require(r==CALC_OK && size,"drain");collected.insert(collected.end(),read.begin(),read.begin()+size);}
    require(collected.size()==1023 && collected[0]==2 && collected[254]==2 && collected[255]==3 && collected.back()==5,"ring wraps without byte loss");
    serial.app_exit();require(api->status(ctx,session,&status)==CALC_ERROR_INVALID_STATE && !manager.claim_profile(),"exit revokes and retains until disconnect");drop();require(manager.claim_profile(),"radio released");manager.release_profile();
    require(api->open(ctx,target.token,3,&session)==CALC_OK,"explicit channel");connection_up();channel_up();
    send_error=ERROR_CODE_COMMAND_DISALLOWED;require(api->write(ctx,session,expected.data(),512)==CALC_OK,"queued before fault");serial_event({RFCOMM_EVENT_CAN_SEND_NOW,0,99,0});
    require(api->status(ctx,session,&status)==CALC_OK && status.state==CALC_BT_SERIAL_FAILED && status.error==CALC_ERROR_IO && output.size()==512,"send failure is terminal, never replayed");drop();api->close(ctx,session);
    require(api->open(ctx,target.token,0,&session)==CALC_OK,"SDP cancel");serial.app_exit();require(manager.status()==Status::stopping && !manager.claim_profile(),"pre-handle cancel stops owned radio");event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});require(!timer && !manager.profile_owned(),"OFF confirms cleanup");
    std::cout<<"RFCOMM explicit peer, SPP discovery, copied MTU writes, receive credits and cleanup passed\n";
}
