#include "app/bluetooth_input.hpp"
#include "app/bluetooth_client.hpp"
#include <ble/gatt-service/hids_host.h>
#include <classic/hid_host.h>
#include <algorithm>
#include <limits>
#include <new>
namespace calc::app::bluetooth {
namespace {
namespace bt=calc::bluetooth;
std::uint32_t token(bt::PeerHandle h){return (static_cast<std::uint32_t>(h.generation)<<8U)|h.index;}
bt::PeerHandle handle(std::uint32_t v){return v>0xffffffU?bt::PeerHandle{}:bt::PeerHandle{static_cast<std::uint16_t>(v>>8U),static_cast<std::uint8_t>(v)};}
CalcBluetoothInputEvent event(std::uint32_t kind,std::uint32_t state,CalcResult error=CALC_OK){CalcBluetoothInputEvent e{};e.struct_size=sizeof(e);e.kind=kind;e.state=state;e.error=error;return e;}
}
InputTransport* InputTransport::instance_{};
const CalcBluetoothInputApi* InputTransport::api(){
    api_={sizeof(api_),this,
        [](void* p,std::uint32_t index,CalcBluetoothPeer* out)->CalcResult{
            if(!out)return CALC_ERROR_INVALID_ARGUMENT;
            *out={};auto& s=*static_cast<InputTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
            const auto* row=s.manager_.model().saved_peer_at(index);if(!row)return CALC_ERROR_NOT_FOUND;
            out->token=token(row->handle);const auto name=row->display_name();std::copy(name.begin(),name.end(),out->name);return CALC_OK;
        },
        [](void* p,std::uint32_t peer,std::uint32_t* session)->CalcResult{
            if(!session)return CALC_ERROR_INVALID_ARGUMENT;
            *session=0;return static_cast<InputTransport*>(p)->open(peer,*session);
        },
        [](void* p,std::uint32_t session,CalcBluetoothInputEvent* out)->CalcResult{
            if(!out || out->struct_size<sizeof(*out))return CALC_ERROR_INVALID_ARGUMENT;
            auto& s=*static_cast<InputTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session))return CALC_ERROR_INVALID_STATE;
            if(s.fault_!=CALC_OK){*out=event(CALC_BT_INPUT_FAULT,s.state_,s.fault_);s.fault_=CALC_OK;return CALC_OK;}
            auto& d=*s.storage_;if(!d.count)return CALC_ERROR_WOULD_BLOCK;
            *out=d.events[d.head];d.head=(d.head+1)%d.events.size();--d.count;return CALC_OK;
        },
        [](void* p,std::uint32_t session,std::uint32_t service,std::uint32_t offset,void* data,std::uint32_t capacity,std::uint32_t* bytes,std::uint32_t* total)->CalcResult{
            if(!bytes || !total || (!data && capacity))return CALC_ERROR_INVALID_ARGUMENT;
            *bytes=*total=0;auto& s=*static_cast<InputTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session) || s.state_!=CALC_BT_INPUT_CONNECTED)return CALC_ERROR_INVALID_STATE;
            if(service>=s.storage_->services)return CALC_ERROR_INVALID_ARGUMENT;
            const auto source=s.descriptor(service);*total=static_cast<std::uint32_t>(source.size());
            if(offset>source.size())return CALC_ERROR_INVALID_ARGUMENT;
            const auto count=std::min<std::size_t>(capacity,source.size()-offset);
            if(count)std::copy_n(source.data()+offset,count,static_cast<std::uint8_t*>(data));
            *bytes=static_cast<std::uint32_t>(count);return CALC_OK;
        },
        [](void* p,std::uint32_t session)->CalcResult{
            auto& s=*static_cast<InputTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session))return CALC_ERROR_INVALID_STATE;
            s.revoked_=true;s.close();return CALC_OK;
        }};return &api_;
}
CalcResult InputTransport::open(std::uint32_t peer,std::uint32_t& session){
    const Manager::Lock lock(manager_);session=0;
    if(storage_ || claimed_)return CALC_ERROR_RESOURCE_BUSY;
    if(!manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
    if(!manager_.request_radio())return CALC_ERROR_WOULD_BLOCK;
    bt::Address address{};
    if(!manager_.model().peer_address(handle(peer),address) || generation_==std::numeric_limits<std::uint32_t>::max())return CALC_ERROR_INVALID_ARGUMENT;
    if(address.kind==bt::AddressKind::classic){
        bd_addr_t raw{};std::copy(address.bytes.begin(),address.bytes.end(),raw);link_key_t key{};link_key_type_t type{};
        if(!gap_get_link_key_for_bd_addr(raw,key,&type) || (type!=AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P192 && type!=AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P256))return CALC_ERROR_PERMISSION_DENIED;
    }
    if(!manager_.claim_profile(this,[](void* p){static_cast<InputTransport*>(p)->app_exit();}))return CALC_ERROR_RESOURCE_BUSY;
    claimed_=true;storage_.reset(new(std::nothrow) Storage{});
    if(!storage_){manager_.release_profile();claimed_=false;return CALC_ERROR_OUT_OF_MEMORY;}
    if(instance_ && instance_!=this){storage_.reset();manager_.release_profile();claimed_=false;return CALC_ERROR_RESOURCE_BUSY;}
    instance_=this;initialize_gatt_client();storage_->target=address;classic_=address.kind==bt::AddressKind::classic;
    // Pinned BTstack registration deduplicates the same callback node. Reset
    // descriptor storage only after the previous link's clients were destroyed.
    if(classic_){hid_host_init(storage_->descriptor.data(),static_cast<std::uint16_t>(storage_->descriptor.size()));hid_host_register_packet_handler(packet);}
    else hids_host_init(storage_->descriptor.data(),static_cast<std::uint16_t>(storage_->descriptor.size()));
    if(registered_)hci_remove_event_handler(&hci_);
    hci_.callback=packet;hci_add_event_handler(&hci_); // After upstream's cleanup callback, including role switches.
    if(!registered_){security_.callback=packet;sm_add_event_handler(&security_);registered_=true;timer_.process=timeout;timer_.context=this;}
    session_=++generation_;session=session_;state_=CALC_BT_INPUT_CONNECTING;fault_=CALC_OK;revoked_=secured_=false;connecting_=true;arm(30'000);
    bd_addr_t raw{};std::copy(address.bytes.begin(),address.bytes.end(),raw);
    const auto result=classic_?hid_host_connect(raw,HID_PROTOCOL_MODE_REPORT,&hid_cid_):gap_connect(raw,address.kind==bt::AddressKind::le_random?BD_ADDR_TYPE_LE_RANDOM:BD_ADDR_TYPE_LE_PUBLIC);
    if(result!=ERROR_CODE_SUCCESS){connecting_=false;fail(CALC_ERROR_IO);}
    return CALC_OK;
}
std::span<const std::uint8_t> InputTransport::descriptor(unsigned service) const {
    const auto* data=classic_?hid_descriptor_storage_get_descriptor_data(hid_cid_):hids_host_descriptor_storage_get_descriptor_data(hid_cid_,static_cast<std::uint8_t>(service));
    const auto size=classic_?hid_descriptor_storage_get_descriptor_len(hid_cid_):hids_host_descriptor_storage_get_descriptor_len(hid_cid_,static_cast<std::uint8_t>(service));
    return data?std::span<const std::uint8_t>{data,size}:std::span<const std::uint8_t>{};
}
void InputTransport::ready(std::uint8_t services){
    if(!services || services>3){fail(CALC_ERROR_UNSUPPORTED);return;}
    std::size_t total{};
    for(unsigned i=0;i<services;++i){const auto bytes=descriptor(i);if(bytes.empty()){fail(CALC_ERROR_UNSUPPORTED);return;}total+=bytes.size();}
    // Upstream records a full descriptor buffer but does not expose its overflow
    // flag through the getter. Reject full storage, including exact-boundary maps.
    if(total>=storage_->descriptor.size()){fail(CALC_ERROR_OUT_OF_MEMORY);return;}
    storage_->services=services;state_=CALC_BT_INPUT_CONNECTED;disarm();push(event(CALC_BT_INPUT_LINK,state_));
}
void InputTransport::push(CalcBluetoothInputEvent e){
    if(!storage_ || revoked_ || state_==CALC_BT_INPUT_FAILED)return;
    auto& d=*storage_;if(d.count==d.events.size()){fail(CALC_ERROR_OUT_OF_MEMORY);return;}
    d.events[(d.head+d.count++)%d.events.size()]=e;
}
void InputTransport::report(std::uint8_t service,std::span<const std::uint8_t> bytes){
    if(state_!=CALC_BT_INPUT_CONNECTED || revoked_)return; // Input admission begins at LINK/CONNECTED.
    if(service>=storage_->services || bytes.size()>64){fail(CALC_ERROR_OUT_OF_MEMORY);return;}
    auto e=event(CALC_BT_INPUT_REPORT,state_);e.service=service;e.size=static_cast<std::uint16_t>(bytes.size());std::copy(bytes.begin(),bytes.end(),e.data);push(e);
}
void InputTransport::arm(std::uint32_t ms){disarm();btstack_run_loop_set_timer(&timer_,ms);btstack_run_loop_add_timer(&timer_);timer_active_=true;}
void InputTransport::disarm(){if(timer_active_){btstack_run_loop_remove_timer(&timer_);timer_active_=false;}}
void InputTransport::timeout(btstack_timer_source_t* timer){auto& s=*static_cast<InputTransport*>(timer->context);s.timer_active_=false;if(s.revoked_ || s.state_==CALC_BT_INPUT_FAILED)s.manager_.stop_profile_radio(&s);else s.fail(CALC_ERROR_TIMEOUT);}
void InputTransport::fail(CalcResult error){state_=CALC_BT_INPUT_FAILED;fault_=error;if(storage_)storage_->head=storage_->count=0;close();}
void InputTransport::close(){
    if(!storage_)return;
    if(state_!=CALC_BT_INPUT_FAILED)state_=CALC_BT_INPUT_CLOSING;
    if(!claimed_){finish();return;}
    if(connection_!=HCI_CON_HANDLE_INVALID){static_cast<void>(gap_disconnect(connection_));arm(5'000);}
    else manager_.stop_profile_radio(this);
}
void InputTransport::finish(){
    disarm();connection_=HCI_CON_HANDLE_INVALID;connecting_=secured_=false;
    // Upstream HCI disconnect callbacks run before this transport's callback and
    // retire profile clients. Clear dangling descriptor storage while inactive.
    if(classic_)hid_host_init(nullptr,0);else hids_host_init(nullptr,0);
    hid_cid_=0;
    if(claimed_){manager_.release_profile();claimed_=false;}
    if(revoked_){storage_.reset();session_=0;state_=CALC_BT_INPUT_DISCONNECTED;}
    else if(state_!=CALC_BT_INPUT_FAILED){state_=CALC_BT_INPUT_DISCONNECTED;push(event(CALC_BT_INPUT_LINK,state_));}
}
void InputTransport::app_exit(){const Manager::Lock lock(manager_);if(storage_){revoked_=true;close();}}
void InputTransport::packet(std::uint8_t type,std::uint16_t,std::uint8_t* p,std::uint16_t size){
    auto* self=instance_;
    // Unselected Classic devices must never acquire an inbound HID channel.
    if(type==HCI_EVENT_PACKET && size>=5 && p[0]==HCI_EVENT_HID_META && p[2]==HID_SUBEVENT_INCOMING_CONNECTION){hid_host_decline_connection(little_endian_read_16(p,3));return;}
    if(!self || !self->storage_ || !self->claimed_ || type!=HCI_EVENT_PACKET || size<2)return;
    auto& s=*self;auto& d=*s.storage_;
    if(p[0]==BTSTACK_EVENT_STATE && size>=3 && p[2]==HCI_STATE_OFF){s.finish();return;}
    if(p[0]==HCI_EVENT_DISCONNECTION_COMPLETE && size>=6 && hci_event_disconnection_complete_get_connection_handle(p)==s.connection_){s.finish();return;}
    if(s.classic_ && p[0]==HCI_EVENT_CONNECTION_COMPLETE && size>=13 && !hci_event_connection_complete_get_status(p)){
        bd_addr_t raw{};hci_event_connection_complete_get_bd_addr(p,raw);
        if(std::equal(std::begin(raw),std::end(raw),d.target.bytes.begin())){
            s.connection_=hci_event_connection_complete_get_connection_handle(p);
            if(s.revoked_ || s.state_==CALC_BT_INPUT_FAILED)s.close();
        }return;
    }
    if(!s.classic_ && p[0]==HCI_EVENT_META_GAP && size>=36 && p[2]==GAP_SUBEVENT_LE_CONNECTION_COMPLETE && s.connecting_){
        if(gap_subevent_le_connection_complete_get_status(p)){s.connecting_=false;s.fail(CALC_ERROR_IO);return;}
        const auto link=gap_subevent_le_connection_complete_get_connection_handle(p);
        if(gap_subevent_le_connection_complete_get_role(p)!=0 || !selected_le_peer(p,d.target)){gap_disconnect(link);return;}
        s.connection_=link;s.connecting_=false;
        if(s.revoked_ || s.state_==CALC_BT_INPUT_FAILED){s.close();return;}
        sm_request_pairing(link);return; // Saved-bond re-encryption, never accept fresh pairing here.
    }
    if(!s.classic_ && p[0]==SM_EVENT_REENCRYPTION_COMPLETE && size>=12 && little_endian_read_16(p,2)==s.connection_){
        if(s.revoked_ || s.secured_ || s.state_!=CALC_BT_INPUT_CONNECTING)return;
        if(sm_event_reencryption_complete_get_status(p) || !gap_authenticated(s.connection_) || !gap_secure_connection(s.connection_) || gap_encryption_key_size(s.connection_)!=16){s.fail(CALC_ERROR_PERMISSION_DENIED);return;}
        s.secured_=true;
        if(hids_host_connect(s.connection_,packet,HID_PROTOCOL_MODE_REPORT,&s.hid_cid_)!=ERROR_CODE_SUCCESS)s.fail(CALC_ERROR_IO);
        return;
    }
    if(!s.classic_ && (p[0]==SM_EVENT_JUST_WORKS_REQUEST || p[0]==SM_EVENT_NUMERIC_COMPARISON_REQUEST || p[0]==SM_EVENT_PASSKEY_INPUT_NUMBER || p[0]==SM_EVENT_PASSKEY_DISPLAY_NUMBER || p[0]==SM_EVENT_PAIRING_COMPLETE) && size>=4 && little_endian_read_16(p,2)==s.connection_){sm_bonding_decline(s.connection_);s.fail(CALC_ERROR_PERMISSION_DENIED);return;}
    if(s.revoked_ || s.state_==CALC_BT_INPUT_FAILED || s.state_==CALC_BT_INPUT_CLOSING)return;
    if(p[0]==HCI_EVENT_GATTSERVICE_META && !s.classic_ && size>=5 && little_endian_read_16(p,3)==s.hid_cid_){
        if(p[2]==GATTSERVICE_SUBEVENT_HID_SERVICE_CONNECTED && size>=8){
            if(gattservice_subevent_hid_service_connected_get_status(p)){s.fail(CALC_ERROR_UNSUPPORTED);return;}
            s.ready(gattservice_subevent_hid_service_connected_get_num_instances(p));
        }else if(p[2]==GATTSERVICE_SUBEVENT_HID_REPORT && size>=9){
            const auto length=gattservice_subevent_hid_report_get_report_len(p);
            if(size<9U+length || !length){s.fail(CALC_ERROR_IO);return;}
            auto bytes=std::span<const std::uint8_t>(p+9,length);
            if(p[6]==0)bytes=bytes.subspan(1); // Library prepends even the absent ID 0.
            s.report(p[5],bytes);
        }else if(p[2]==GATTSERVICE_SUBEVENT_HID_SERVICE_DISCONNECTED)s.close();
    }else if(p[0]==HCI_EVENT_HID_META && s.classic_ && size>=5 && little_endian_read_16(p,3)==s.hid_cid_){
        if(p[2]==HID_SUBEVENT_CONNECTION_OPENED && size>=15){
            if(hid_subevent_connection_opened_get_status(p)){s.fail(CALC_ERROR_IO);return;}
            bd_addr_t raw{};hid_subevent_connection_opened_get_bd_addr(p,raw);s.connection_=hid_subevent_connection_opened_get_con_handle(p);s.connecting_=false;
            if(hid_subevent_connection_opened_get_incoming(p) || !std::equal(std::begin(raw),std::end(raw),d.target.bytes.begin()) || gap_security_level(s.connection_)<LEVEL_3){s.fail(CALC_ERROR_PERMISSION_DENIED);return;}
        }else if(p[2]==HID_SUBEVENT_DESCRIPTOR_AVAILABLE && size>=6){
            if(hid_subevent_descriptor_available_get_status(p)){s.fail(CALC_ERROR_UNSUPPORTED);return;}s.ready(1);
        }else if(p[2]==HID_SUBEVENT_REPORT && size>=7){
            const auto length=hid_subevent_report_get_report_len(p);
            if(!length || size<7U+length || p[7]!=0xa1){s.fail(CALC_ERROR_IO);return;}
            s.report(0,std::span<const std::uint8_t>(p+8,length-1));
        }else if(p[2]==HID_SUBEVENT_CONNECTION_CLOSED)s.close();
    }
}
static_assert(sizeof(InputTransport)<256,"idle HID input profile budget");
}
