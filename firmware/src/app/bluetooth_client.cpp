#include "app/bluetooth_client.hpp"
#include <algorithm>
#include <cstdio>
#include <ble/le_device_db.h>
#include <limits>
#include <new>

namespace calc::app::bluetooth {
namespace {
namespace bt=calc::bluetooth;
template<class T> std::uint32_t token(T h){return (static_cast<std::uint32_t>(h.generation)<<8U)|h.index;}
template<class T> T handle(std::uint32_t v){return v>0xffffffU ? T{} : T{static_cast<std::uint16_t>(v>>8U),static_cast<std::uint8_t>(v)};}
CalcBleClientEvent event(std::uint32_t kind,std::uint32_t status=0){CalcBleClientEvent e{};e.struct_size=sizeof(e);e.kind=kind;e.status=status;return e;}
}
ClientTransport* ClientTransport::instance_{};
void initialize_gatt_client(){
    static bool initialized{};
    if(initialized)return;
    gatt_client_init();gatt_client_mtu_enable_auto_negotiation(0);initialized=true;
}
const CalcBleClientApi* ClientTransport::api(){
    api_={sizeof(api_),this,
        [](void* p,std::uint32_t enabled)->CalcResult{
            auto& s=*static_cast<ClientTransport*>(p);const Manager::Lock lock(s.manager_);
            if(enabled>1)return CALC_ERROR_INVALID_ARGUMENT;
            if(s.manager_.profile_owned())return CALC_ERROR_RESOURCE_BUSY;
            if(!s.manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
            if(!enabled){s.manager_.cancel();return CALC_OK;}
            return s.manager_.start_scan()?CALC_OK:CALC_ERROR_WOULD_BLOCK;
        },
        [](void* p,std::uint32_t saved,std::uint32_t index,CalcBluetoothPeer* out)->CalcResult{
            if(!out || saved>2)return CALC_ERROR_INVALID_ARGUMENT;
            *out={};auto& s=*static_cast<ClientTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
            const auto& m=s.manager_.model();
            if(saved && !s.manager_.request_radio())return CALC_ERROR_WOULD_BLOCK;
            if(saved==2){
                bt::Address address{};
                for(int slot=0;slot<le_device_db_max_count();++slot){
                    if(!s.manager_.receiver_at(slot,address,out->name))continue;
                    if(index--)continue;
                    out->token=static_cast<uint32_t>(slot)+1;return CALC_OK;
                }
                return CALC_ERROR_NOT_FOUND;
            }
            for(std::size_t i=0;i<(saved?m.saved_count():m.scan_count());++i){
                if(saved){const auto* row=m.saved_peer_at(i);if(!row || !bt::contains(row->transports,bt::Transport::low_energy))continue;
                    if(index--)continue;
                    out->token=token(row->handle);const auto name=row->display_name();std::copy(name.begin(),name.end(),out->name);return CALC_OK;
                }else{const auto* row=m.scan_row_at(i);if(!row || !bt::contains(row->transports,bt::Transport::low_energy))continue;
                    if(index--)continue;
                    out->token=token(row->handle);std::copy_n(row->name.begin(),row->name_size,out->name);return CALC_OK;}
            }return CALC_ERROR_NOT_FOUND;
        },
        [](void* p,std::uint32_t saved,std::uint32_t peer,std::uint32_t* out)->CalcResult{
            if(!out || saved>2)return CALC_ERROR_INVALID_ARGUMENT;
            *out=0;return static_cast<ClientTransport*>(p)->open(saved,peer,*out);
        },
        [](void* p,std::uint32_t session,std::uint32_t* state)->CalcResult{
            if(!state)return CALC_ERROR_INVALID_ARGUMENT;
            auto& s=*static_cast<ClientTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session))return CALC_ERROR_INVALID_STATE;
            *state=s.state_;return CALC_OK;
        },
        [](void* p,std::uint32_t session,const CalcBleClientRequest* r)->CalcResult{
            if(!r || r->struct_size<sizeof(*r))return CALC_ERROR_INVALID_ARGUMENT;
            return static_cast<ClientTransport*>(p)->request(session,*r);
        },
        [](void* p,std::uint32_t session,CalcBleClientEvent* out)->CalcResult{
            if(!out || out->struct_size<sizeof(*out))return CALC_ERROR_INVALID_ARGUMENT;
            auto& s=*static_cast<ClientTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session))return CALC_ERROR_INVALID_STATE;
            if(s.fault_!=CALC_OK){*out=event(CALC_BLE_CLIENT_FAULT,static_cast<std::uint32_t>(s.fault_));s.fault_=CALC_OK;return CALC_OK;}
            auto& d=*s.storage_;if(!d.count)return CALC_ERROR_WOULD_BLOCK;
            *out=d.events[d.head];d.head=(d.head+1)%d.events.size();--d.count;return CALC_OK;
        },
        [](void* p,std::uint32_t session)->CalcResult{
            auto& s=*static_cast<ClientTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session))return CALC_ERROR_INVALID_STATE;
            s.close();return CALC_OK;
        },
        [](void* p,std::uint32_t peer)->CalcResult{
            return static_cast<ClientTransport*>(p)->manager_.pair_receiver(handle<bt::ScanHandle>(peer))?CALC_OK:CALC_ERROR_INVALID_STATE;
        },
        [](void* p,std::uint32_t* state)->CalcResult{
            if(!state)return CALC_ERROR_INVALID_ARGUMENT;
            auto& m=static_cast<ClientTransport*>(p)->manager_;const Manager::Lock lock(m);
            const auto a=m.activity();
            *state=a==Manager::Activity::paired?CALC_BLE_PAIR_SAVED:
                a==Manager::Activity::pairing || a==Manager::Activity::connecting?CALC_BLE_PAIR_WAIT:CALC_BLE_PAIR_FAILED;
            return CALC_OK;
        },
        CALC_BLE_RECEIVER_BUTTON_PAIRING};
    return &api_;
}
CalcResult ClientTransport::open(unsigned saved,std::uint32_t peer,std::uint32_t& session){
    const Manager::Lock lock(manager_);session=0;
    if(storage_ || claimed_)return CALC_ERROR_RESOURCE_BUSY;
    if(!manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
    if(!manager_.request_radio())return CALC_ERROR_WOULD_BLOCK;
    bt::Address address{};
    const auto found=saved==2?(peer && peer<=static_cast<unsigned>(le_device_db_max_count()) &&
        manager_.receiver_at(static_cast<int>(peer-1),address)):saved?manager_.model().peer_address(handle<bt::PeerHandle>(peer),address):manager_.model().scan_address(handle<bt::ScanHandle>(peer),address);
    if(!found || address.kind==bt::AddressKind::classic || generation_==std::numeric_limits<std::uint32_t>::max())return CALC_ERROR_INVALID_ARGUMENT;
    if(manager_.activity()==Manager::Activity::scanning)manager_.cancel();
    if(!manager_.claim_profile(this,[](void* p){static_cast<ClientTransport*>(p)->app_exit();}))return CALC_ERROR_RESOURCE_BUSY;
    claimed_=true;storage_.reset(new(std::nothrow) Storage{});
    if(!storage_){manager_.release_profile();claimed_=false;return CALC_ERROR_OUT_OF_MEMORY;}
    if(!registered_){
        if(instance_ && instance_!=this){storage_.reset();manager_.release_profile();claimed_=false;return CALC_ERROR_RESOURCE_BUSY;}
        instance_=this;initialize_gatt_client();
        hci_.callback=packet;hci_add_event_handler(&hci_);registered_=true;
        security_events_.callback=packet;sm_add_event_handler(&security_events_);
        timer_.process=timeout;timer_.context=this;send_.callback=can_write;send_.context=this;
    }
    storage_->target=address;secure_=saved==2;session_=++generation_;revoked_=pending_=send_pending_=false;fault_=CALC_OK;
    state_=CALC_BLE_CLIENT_CONNECTING;connecting_=true;
    const auto result=gap_connect(address.bytes.data(),address.kind==bt::AddressKind::le_random?BD_ADDR_TYPE_LE_RANDOM:BD_ADDR_TYPE_LE_PUBLIC);
    if(result!=ERROR_CODE_SUCCESS){connecting_=false;revoked_=true;finish_disconnect();return CALC_ERROR_IO;}
    session=session_;arm(20'000);return CALC_OK;
}
void ClientTransport::arm(std::uint32_t ms){disarm();btstack_run_loop_set_timer(&timer_,ms);btstack_run_loop_add_timer(&timer_);timer_active_=true;}
void ClientTransport::disarm(){if(timer_active_){btstack_run_loop_remove_timer(&timer_);timer_active_=false;}}
void ClientTransport::timeout(btstack_timer_source_t* timer){
    auto& s=*static_cast<ClientTransport*>(timer->context);s.timer_active_=false;
    if(s.revoked_ || s.state_==CALC_BLE_CLIENT_FAILED || s.state_==CALC_BLE_CLIENT_CLOSING)s.manager_.stop_profile_radio(&s);
    else s.fail(CALC_ERROR_TIMEOUT);
}
void ClientTransport::push(CalcBleClientEvent e){
    if(!storage_ || revoked_ || state_==CALC_BLE_CLIENT_FAILED)return;
    auto& d=*storage_;if(d.count==d.events.size()){fail(CALC_ERROR_OUT_OF_MEMORY);return;}
    d.events[(d.head+d.count++)%d.events.size()]=e;
}
void ClientTransport::fail(CalcResult error){
    if(!storage_)return;
    if(secure_)std::printf("receiver link failure=%d state=%u operation=%u\n",
        static_cast<int>(error),static_cast<unsigned>(state_),static_cast<unsigned>(storage_->request.operation));
    state_=CALC_BLE_CLIENT_FAILED;fault_=error;storage_->head=storage_->count=0;disconnect();
}
void ClientTransport::disconnect(){
    if(connection_!=HCI_CON_HANDLE_INVALID){static_cast<void>(gap_disconnect(connection_));arm(5'000);}
    else if(connecting_){static_cast<void>(gap_connect_cancel());arm(5'000);}
    else finish_disconnect();
}
void ClientTransport::finish_disconnect(){
    disarm();connection_=HCI_CON_HANDLE_INVALID;connecting_=pending_=send_pending_=false;
    if(storage_)for(auto& l:storage_->listeners)if(l.used){gatt_client_stop_listening_for_characteristic_value_updates(&l.registration);l.used=false;}
    if(claimed_){if(secure_)Manager::receiver_security(false);manager_.release_profile();claimed_=false;}
    if(revoked_){storage_.reset();session_=0;state_=CALC_BLE_CLIENT_DISCONNECTED;return;}
    if(state_!=CALC_BLE_CLIENT_FAILED){state_=CALC_BLE_CLIENT_DISCONNECTED;push(event(CALC_BLE_CLIENT_LINK,state_));}
}
void ClientTransport::close(){revoked_=true;state_=CALC_BLE_CLIENT_CLOSING;disconnect();}
void ClientTransport::app_exit(){const Manager::Lock lock(manager_);if(storage_)close();}
CalcResult ClientTransport::request(std::uint32_t session,const CalcBleClientRequest& r){
    const Manager::Lock lock(manager_);
    if(!valid(session) || state_!=CALC_BLE_CLIENT_CONNECTED)return CALC_ERROR_INVALID_STATE;
    if(secure_ && (!gap_secure_connection(connection_) ||
       gap_encryption_key_size(connection_)!=16))return CALC_ERROR_PERMISSION_DENIED;
    if(pending_)return CALC_ERROR_WOULD_BLOCK;
    if(r.operation<CALC_BLE_CLIENT_SERVICES || r.operation>CALC_BLE_CLIENT_SUBSCRIBE || r.size>20)return CALC_ERROR_INVALID_ARGUMENT;
    if(r.operation==CALC_BLE_CLIENT_CHARACTERISTICS && (!r.start_handle || r.end_handle<r.start_handle))return CALC_ERROR_INVALID_ARGUMENT;
    if(r.operation>=CALC_BLE_CLIENT_READ && !r.value_handle)return CALC_ERROR_INVALID_ARGUMENT;
    if(r.operation==CALC_BLE_CLIENT_SUBSCRIBE && (r.subscription>2 || r.end_handle<=r.value_handle ||
        (r.subscription==1 && !(r.properties&0x10)) || (r.subscription==2 && !(r.properties&0x20))))return CALC_ERROR_INVALID_ARGUMENT;
    auto& d=*storage_;d.request=r;d.changing_listener=-1;d.listener_was_used=false;
    d.service={};d.service.start_group_handle=r.start_handle;d.service.end_group_handle=r.end_handle;
    d.characteristic={};d.characteristic.start_handle=r.start_handle;d.characteristic.value_handle=r.value_handle;
    d.characteristic.end_handle=r.end_handle;d.characteristic.properties=r.properties;
    if(r.operation==CALC_BLE_CLIENT_SUBSCRIBE){
        for(unsigned i=0;i<d.listeners.size();++i)if(d.listeners[i].used && d.listeners[i].characteristic.value_handle==r.value_handle){d.changing_listener=static_cast<int>(i);break;}
        if(d.changing_listener<0){
            if(!r.subscription)return CALC_ERROR_NOT_FOUND;
            for(unsigned i=0;i<d.listeners.size();++i)if(!d.listeners[i].used){d.changing_listener=static_cast<int>(i);break;}
            if(d.changing_listener<0)return CALC_ERROR_RESOURCE_BUSY;
        }
        auto& l=d.listeners[static_cast<std::size_t>(d.changing_listener)];d.listener_was_used=l.used;
        if(!l.used){l.characteristic=d.characteristic;l.used=true;gatt_client_listen_for_characteristic_value_updates(&l.registration,packet,connection_,&l.characteristic);}
    }
    pending_=true;arm(10'000);std::uint8_t result{};
    switch(r.operation){
    case CALC_BLE_CLIENT_SERVICES:result=gatt_client_discover_primary_services(packet,connection_);break;
    case CALC_BLE_CLIENT_CHARACTERISTICS:result=gatt_client_discover_characteristics_for_service(packet,connection_,&d.service);break;
    case CALC_BLE_CLIENT_READ:result=gatt_client_read_value_of_characteristic_using_value_handle(packet,connection_,r.value_handle);break;
    case CALC_BLE_CLIENT_WRITE:result=gatt_client_write_value_of_characteristic(packet,connection_,r.value_handle,r.size,d.request.data);break;
    case CALC_BLE_CLIENT_WRITE_COMMAND:send_pending_=true;result=gatt_client_request_to_write_without_response(&send_,connection_);break;
    case CALC_BLE_CLIENT_SUBSCRIBE:result=gatt_client_write_client_characteristic_configuration(packet,connection_,&d.characteristic,r.subscription);break;
    default:break;
    }
    if(result){
        pending_=send_pending_=false;disarm();
        if(d.changing_listener>=0 && !d.listener_was_used){auto& l=d.listeners[static_cast<std::size_t>(d.changing_listener)];gatt_client_stop_listening_for_characteristic_value_updates(&l.registration);l.used=false;}
        return result==GATT_CLIENT_IN_WRONG_STATE?CALC_ERROR_WOULD_BLOCK:CALC_ERROR_IO;
    }
    return CALC_OK;
}
void ClientTransport::complete(std::uint8_t status){
    if(!pending_ || !storage_)return;
    auto& d=*storage_;
    if(secure_ && d.request.operation==CALC_BLE_CLIENT_WRITE){
        // Log report length and transport status, never keyboard content. Only
        // the first success of each size and changes in error status matter.
        const auto bytes=d.request.size;
        const auto flag=bytes==5?1U:bytes==9?2U:0U;
        if((!status && flag && !(d.logged_reports&flag)) || status!=d.last_write_status)
            std::printf("receiver write bytes=%u att=%u\n",static_cast<unsigned>(bytes),static_cast<unsigned>(status));
        if(!status)d.logged_reports|=flag;
        d.last_write_status=status;
    }
    if(d.changing_listener>=0 && ((status && !d.listener_was_used) || (!status && !d.request.subscription))){
        auto& l=d.listeners[static_cast<std::size_t>(d.changing_listener)];gatt_client_stop_listening_for_characteristic_value_updates(&l.registration);l.used=false;
    }
    pending_=false;disarm();auto e=event(CALC_BLE_CLIENT_COMPLETE,status);e.operation=d.request.operation;push(e);
}
void ClientTransport::can_write(void* p){
    auto& s=*static_cast<ClientTransport*>(p);s.send_pending_=false;
    if(!s.storage_ || s.revoked_ || s.state_!=CALC_BLE_CLIENT_CONNECTED || !s.pending_)return;
    auto& r=s.storage_->request;
    s.complete(gatt_client_write_value_of_characteristic_without_response(s.connection_,r.value_handle,r.size,r.data));
}
void ClientTransport::packet(std::uint8_t type,std::uint16_t,std::uint8_t* p,std::uint16_t size){
    auto* self=instance_;if(!self || !self->storage_ || type!=HCI_EVENT_PACKET || size<2 || size<2U+p[1])return;
    auto& s=*self;auto& d=*s.storage_;
    if(p[0]==BTSTACK_EVENT_STATE && size>=3 && p[2]==HCI_STATE_OFF){s.finish_disconnect();return;}
    if(!s.claimed_)return;
    if(p[0]==HCI_EVENT_META_GAP && size>=36 && p[2]==GAP_SUBEVENT_LE_CONNECTION_COMPLETE && s.connecting_){
        const auto status=gap_subevent_le_connection_complete_get_status(p);
        if(status){s.connecting_=false;if(!s.revoked_)s.fail(CALC_ERROR_IO);else s.finish_disconnect();return;}
        const auto link=gap_subevent_le_connection_complete_get_connection_handle(p);
        if(gap_subevent_le_connection_complete_get_role(p)!=0 || !selected_le_peer(p,d.target)){
            static_cast<void>(gap_disconnect(link));return;
        }
        s.connection_=link;s.connecting_=false;s.disarm();
        if(s.revoked_ || s.state_==CALC_BLE_CLIENT_FAILED){s.disconnect();return;}
        if(s.secure_){Manager::receiver_security(true);s.arm(15'000);sm_request_pairing(link);return;}
        s.state_=CALC_BLE_CLIENT_CONNECTED;s.push(event(CALC_BLE_CLIENT_LINK,s.state_));return;
    }
    if(s.secure_ && !s.revoked_ && s.state_==CALC_BLE_CLIENT_CONNECTING && !s.connecting_ &&
       s.connection_!=HCI_CON_HANDLE_INVALID && p[0]==SM_EVENT_REENCRYPTION_COMPLETE &&
       size>=12 && sm_event_reencryption_complete_get_handle(p)==s.connection_){
        bt::Address identity{};
        if(!s.manager_.receiver_at(sm_le_device_index(s.connection_),identity) || identity!=d.target ||
           sm_event_reencryption_complete_get_status(p) ||
           !gap_secure_connection(s.connection_) || gap_encryption_key_size(s.connection_)!=16){s.fail(CALC_ERROR_PERMISSION_DENIED);return;}
        s.disarm();s.state_=CALC_BLE_CLIENT_CONNECTED;s.push(event(CALC_BLE_CLIENT_LINK,s.state_));
    }
    if(p[0]==HCI_EVENT_DISCONNECTION_COMPLETE && size>=6 && hci_event_disconnection_complete_get_connection_handle(p)==s.connection_){
        if(s.secure_)std::printf("receiver disconnected reason=%u state=%u local_close=%u\n",
            static_cast<unsigned>(p[5]),static_cast<unsigned>(s.state_),static_cast<unsigned>(s.revoked_));
        s.finish_disconnect();return;
    }
    if(s.revoked_ || s.state_!=CALC_BLE_CLIENT_CONNECTED || size<4 || little_endian_read_16(p,2)!=s.connection_)return;
    if(p[0]==GATT_EVENT_QUERY_COMPLETE && size>=9){s.complete(gatt_event_query_complete_get_att_status(p));return;}
    if(p[0]==GATT_EVENT_SERVICE_QUERY_RESULT && size>=28 && s.pending_ && d.request.operation==CALC_BLE_CLIENT_SERVICES){
        gatt_client_service_t v{};gatt_event_service_query_result_get_service(p,&v);auto e=event(CALC_BLE_CLIENT_SERVICE);
        e.start_handle=v.start_group_handle;e.end_handle=v.end_group_handle;std::copy_n(v.uuid128,16,e.uuid);s.push(e);return;
    }
    if(p[0]==GATT_EVENT_CHARACTERISTIC_QUERY_RESULT && size>=32 && s.pending_ && d.request.operation==CALC_BLE_CLIENT_CHARACTERISTICS){
        gatt_client_characteristic_t v{};gatt_event_characteristic_query_result_get_characteristic(p,&v);auto e=event(CALC_BLE_CLIENT_CHARACTERISTIC);
        e.start_handle=v.start_handle;e.value_handle=v.value_handle;e.end_handle=v.end_handle;e.properties=v.properties;std::copy_n(v.uuid128,16,e.uuid);s.push(e);return;
    }
    const bool notification=p[0]==GATT_EVENT_NOTIFICATION || p[0]==GATT_EVENT_INDICATION;
    if(size>=12 && (notification || (p[0]==GATT_EVENT_CHARACTERISTIC_VALUE_QUERY_RESULT && s.pending_ && d.request.operation==CALC_BLE_CLIENT_READ))){
        const auto value_handle=little_endian_read_16(p,8);const auto length=little_endian_read_16(p,10);
        if(size<12U+length){s.fail(CALC_ERROR_IO);return;}
        if(length>CALC_BLE_CLIENT_VALUE_BYTES){s.fail(CALC_ERROR_OUT_OF_MEMORY);return;}
        if(notification && !std::any_of(d.listeners.begin(),d.listeners.end(),[&](const auto& l){return l.used && l.characteristic.value_handle==value_handle;}))return;
        auto e=event(notification?CALC_BLE_CLIENT_NOTIFICATION:CALC_BLE_CLIENT_VALUE);e.value_handle=value_handle;e.size=length;
        std::copy_n(p+12,length,e.data);s.push(e);
    }
}
static_assert(sizeof(ClientTransport)<256,"idle BLE client resident budget");
}
