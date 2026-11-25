#include "app/bluetooth_serial.hpp"
#include <classic/rfcomm.h>
#include <classic/sdp_client_rfcomm.h>
#include <bluetooth_sdp.h>
#include <algorithm>
#include <limits>
#include <new>
namespace calc::app::bluetooth {
namespace {
namespace bt=calc::bluetooth;
std::uint32_t token(bt::PeerHandle h){return (static_cast<std::uint32_t>(h.generation)<<8U)|h.index;}
bt::PeerHandle handle(std::uint32_t v){return v>0xffffffU?bt::PeerHandle{}:bt::PeerHandle{static_cast<std::uint16_t>(v>>8U),static_cast<std::uint8_t>(v)};}
}
SerialTransport* SerialTransport::instance_{};
const CalcBluetoothSerialApi* SerialTransport::api(){
    api_={sizeof(api_),this,
        [](void* p,std::uint32_t index,CalcBluetoothPeer* out)->CalcResult{
            if(!out)return CALC_ERROR_INVALID_ARGUMENT;
            *out={};auto& s=*static_cast<SerialTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
            const auto& m=s.manager_.model();
            for(std::size_t i=0;i<m.saved_count();++i){const auto* row=m.saved_peer_at(i);
                if(!row || !bt::contains(row->transports,bt::Transport::classic))continue;
                if(index--)continue;
                out->token=token(row->handle);const auto name=row->display_name();std::copy(name.begin(),name.end(),out->name);return CALC_OK;
            }return CALC_ERROR_NOT_FOUND;
        },
        [](void* p,std::uint32_t peer,std::uint32_t channel,std::uint32_t* session)->CalcResult{
            if(!session)return CALC_ERROR_INVALID_ARGUMENT;
            *session=0;return static_cast<SerialTransport*>(p)->open(peer,channel,*session);
        },
        [](void* p,std::uint32_t session,CalcBluetoothSerialStatus* out)->CalcResult{
            if(!out || out->struct_size<sizeof(*out))return CALC_ERROR_INVALID_ARGUMENT;
            auto& s=*static_cast<SerialTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session))return CALC_ERROR_INVALID_STATE;
            const auto& d=*s.storage_;*out={sizeof(*out),s.state_,static_cast<std::uint32_t>(d.tx_size-d.tx_offset),static_cast<std::uint32_t>(d.count),s.error_};return CALC_OK;
        },
        [](void* p,std::uint32_t session,const void* data,std::uint32_t size)->CalcResult{
            if((!data && size) || size>512)return CALC_ERROR_INVALID_ARGUMENT;
            auto& s=*static_cast<SerialTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session) || s.state_!=CALC_BT_SERIAL_CONNECTED)return CALC_ERROR_INVALID_STATE;
            auto& d=*s.storage_;if(d.tx_size)return CALC_ERROR_WOULD_BLOCK;
            if(!size)return CALC_OK;
            std::copy_n(static_cast<const std::uint8_t*>(data),size,d.tx.begin());d.tx_size=size;d.tx_offset=0;
            s.send_pending_=true;
            if(rfcomm_request_can_send_now_event(s.cid_)!=ERROR_CODE_SUCCESS){s.send_pending_=false;d.tx_size=0;s.fail(CALC_ERROR_IO);return CALC_ERROR_IO;}
            return CALC_OK;
        },
        [](void* p,std::uint32_t session,void* data,std::uint32_t capacity,std::uint32_t* size)->CalcResult{
            if(!size || (!data && capacity))return CALC_ERROR_INVALID_ARGUMENT;
            *size=0;auto& s=*static_cast<SerialTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session))return CALC_ERROR_INVALID_STATE;
            if(s.error_!=CALC_OK)return s.error_;
            auto& d=*s.storage_;const auto count=std::min<std::size_t>(d.count,capacity);
            for(std::size_t i=0;i<count;++i)static_cast<std::uint8_t*>(data)[i]=d.rx[(d.head+i)%d.rx.size()];
            d.head=(d.head+count)%d.rx.size();d.count-=count;*size=static_cast<std::uint32_t>(count);s.replenish();
            if(count || !capacity)return CALC_OK;
            return s.state_==CALC_BT_SERIAL_CONNECTED?CALC_ERROR_WOULD_BLOCK:CALC_ERROR_INVALID_STATE;
        },
        [](void* p,std::uint32_t session)->CalcResult{
            auto& s=*static_cast<SerialTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.valid(session))return CALC_ERROR_INVALID_STATE;
            s.revoked_=true;s.close();return CALC_OK;
        }};return &api_;
}
CalcResult SerialTransport::open(std::uint32_t peer,std::uint32_t channel,std::uint32_t& session){
    const Manager::Lock lock(manager_);session=0;
    if(storage_ || claimed_)return CALC_ERROR_RESOURCE_BUSY;
    if(channel>30 || generation_==std::numeric_limits<std::uint32_t>::max())return CALC_ERROR_INVALID_ARGUMENT;
    if(!manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
    if(!manager_.request_radio())return CALC_ERROR_WOULD_BLOCK;
    bt::Address address{};
    if(!manager_.model().peer_address(handle(peer),address) || address.kind!=bt::AddressKind::classic)return CALC_ERROR_INVALID_ARGUMENT;
    bd_addr_t raw{};std::copy(address.bytes.begin(),address.bytes.end(),raw);link_key_t key{};link_key_type_t type{};
    if(!gap_get_link_key_for_bd_addr(raw,key,&type) || (type!=AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P192 && type!=AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P256))return CALC_ERROR_PERMISSION_DENIED;
    if(!manager_.claim_profile(this,[](void* p){static_cast<SerialTransport*>(p)->app_exit();}))return CALC_ERROR_RESOURCE_BUSY;
    claimed_=true;storage_.reset(new(std::nothrow) Storage{});
    if(!storage_){manager_.release_profile();claimed_=false;return CALC_ERROR_OUT_OF_MEMORY;}
    if(!registered_){
        if(instance_ && instance_!=this){storage_.reset();manager_.release_profile();claimed_=false;return CALC_ERROR_RESOURCE_BUSY;}
        instance_=this;rfcomm_init();hci_.callback=packet;hci_add_event_handler(&hci_);registered_=true;timer_.process=timeout;timer_.context=this;
    }
    storage_->target=address;storage_->channel=static_cast<std::uint8_t>(channel);session_=++generation_;session=session_;
    state_=CALC_BT_SERIAL_CONNECTING;error_=CALC_OK;revoked_=credit_=send_pending_=false;
    arm(20'000);
    if(channel)connect();
    else{discovering_=true;if(sdp_client_query_rfcomm_channel_and_name_for_service_class_uuid(packet,raw,BLUETOOTH_SERVICE_CLASS_SERIAL_PORT)!=ERROR_CODE_SUCCESS){discovering_=false;fail(CALC_ERROR_IO);}}
    return CALC_OK;
}
void SerialTransport::connect(){
    if(!storage_)return;
    bd_addr_t raw{};std::copy(storage_->target.bytes.begin(),storage_->target.bytes.end(),raw);
    if(rfcomm_create_channel_with_initial_credits(packet,raw,storage_->channel,0,&cid_)!=ERROR_CODE_SUCCESS)fail(CALC_ERROR_IO);
}
void SerialTransport::arm(std::uint32_t ms){disarm();btstack_run_loop_set_timer(&timer_,ms);btstack_run_loop_add_timer(&timer_);timer_active_=true;}
void SerialTransport::disarm(){if(timer_active_){btstack_run_loop_remove_timer(&timer_);timer_active_=false;}}
void SerialTransport::timeout(btstack_timer_source_t* timer){
    auto& s=*static_cast<SerialTransport*>(timer->context);s.timer_active_=false;
    if(s.state_==CALC_BT_SERIAL_CLOSING || s.state_==CALC_BT_SERIAL_FAILED)s.manager_.stop_profile_radio(&s);
    else s.fail(CALC_ERROR_TIMEOUT);
}
void SerialTransport::replenish(){
    if(!storage_ || state_!=CALC_BT_SERIAL_CONNECTED || credit_ || storage_->rx.size()-storage_->count<mtu_)return;
    credit_=true;if(rfcomm_grant_credits(cid_,1)!=ERROR_CODE_SUCCESS){credit_=false;fail(CALC_ERROR_IO);}
}
void SerialTransport::fail(CalcResult error){error_=error;state_=CALC_BT_SERIAL_FAILED;close();}
void SerialTransport::close(){
    if(!storage_)return;
    storage_->tx_size=storage_->tx_offset=0;
    if(state_!=CALC_BT_SERIAL_FAILED)state_=CALC_BT_SERIAL_CLOSING;
    if(!claimed_){finish();return;}
    if(connection_!=HCI_CON_HANDLE_INVALID){static_cast<void>(gap_disconnect(connection_));arm(5'000);}
    else manager_.stop_profile_radio(this); // Also cancels SDP/page before a handle exists.
}
void SerialTransport::finish(){
    disarm();cid_=mtu_=0;connection_=HCI_CON_HANDLE_INVALID;discovering_=credit_=send_pending_=false;
    if(storage_)storage_->tx_size=storage_->tx_offset=0;
    if(claimed_){manager_.release_profile();claimed_=false;}
    if(revoked_){storage_.reset();session_=0;}
    if(state_!=CALC_BT_SERIAL_FAILED)state_=CALC_BT_SERIAL_DISCONNECTED;
}
void SerialTransport::app_exit(){const Manager::Lock lock(manager_);if(storage_){revoked_=true;close();}}
void SerialTransport::packet(std::uint8_t type,std::uint16_t channel,std::uint8_t* p,std::uint16_t size){
    auto* self=instance_;if(!self || !self->storage_ || !self->claimed_)return;
    auto& s=*self;auto& d=*s.storage_;
    if(type==RFCOMM_DATA_PACKET){
        if(channel!=s.cid_ || s.state_!=CALC_BT_SERIAL_CONNECTED || s.revoked_)return;
        if(!s.credit_ || size>s.mtu_ || size>d.rx.size()-d.count){s.fail(CALC_ERROR_OUT_OF_MEMORY);return;}
        s.credit_=false;for(std::size_t i=0;i<size;++i)d.rx[(d.head+d.count+i)%d.rx.size()]=p[i];d.count+=size;s.replenish();return;
    }
    if(type!=HCI_EVENT_PACKET || size<2 || size<2U+p[1])return;
    if(p[0]==BTSTACK_EVENT_STATE && size>=3 && p[2]==HCI_STATE_OFF){s.finish();return;}
    if(p[0]==HCI_EVENT_CONNECTION_COMPLETE && size>=13 && !hci_event_connection_complete_get_status(p)){
        bd_addr_t address{};hci_event_connection_complete_get_bd_addr(p,address);
        if(std::equal(std::begin(address),std::end(address),d.target.bytes.begin())){
            s.connection_=hci_event_connection_complete_get_connection_handle(p);
            if(s.revoked_ || s.state_==CALC_BT_SERIAL_FAILED)s.close();
        }return;
    }
    if(p[0]==HCI_EVENT_DISCONNECTION_COMPLETE && size>=6 && hci_event_disconnection_complete_get_connection_handle(p)==s.connection_){s.finish();return;}
    if(s.revoked_ || s.state_==CALC_BT_SERIAL_FAILED || s.state_==CALC_BT_SERIAL_CLOSING)return;
    if(p[0]==SDP_EVENT_QUERY_RFCOMM_SERVICE && size>=3 && s.discovering_){
        const auto found=sdp_event_query_rfcomm_service_get_rfcomm_channel(p);
        if(!found || found>30 || (d.channel && d.channel!=found)){s.fail(CALC_ERROR_INVALID_STATE);return;}
        d.channel=found;return;
    }
    if(p[0]==SDP_EVENT_QUERY_COMPLETE && size>=3 && s.discovering_){
        s.discovering_=false;
        if(sdp_event_query_complete_get_status(p)!=ERROR_CODE_SUCCESS || !d.channel){s.fail(CALC_ERROR_NOT_FOUND);return;}
        s.connect();return;
    }
    if(p[0]==RFCOMM_EVENT_CHANNEL_OPENED && size>=17 && rfcomm_event_channel_opened_get_rfcomm_cid(p)==s.cid_){
        if(rfcomm_event_channel_opened_get_status(p)){s.fail(CALC_ERROR_IO);return;}
        bd_addr_t address{};rfcomm_event_channel_opened_get_bd_addr(p,address);
        s.connection_=rfcomm_event_channel_opened_get_con_handle(p);s.mtu_=rfcomm_event_channel_opened_get_max_frame_size(p);
        if(!std::equal(std::begin(address),std::end(address),d.target.bytes.begin()) ||
           rfcomm_event_channel_opened_get_incoming(p) || !s.mtu_ || s.mtu_>d.rx.size() || gap_security_level(s.connection_)<LEVEL_3){s.fail(CALC_ERROR_PERMISSION_DENIED);return;}
        s.state_=CALC_BT_SERIAL_CONNECTED;s.disarm();s.replenish();return;
    }
    if(p[0]==RFCOMM_EVENT_CAN_SEND_NOW && size>=4 && rfcomm_event_can_send_now_get_rfcomm_cid(p)==s.cid_ && s.send_pending_ && s.state_==CALC_BT_SERIAL_CONNECTED){
        s.send_pending_=false;const auto count=std::min<std::size_t>(s.mtu_,d.tx_size-d.tx_offset);
        if(!count)return;
        if(rfcomm_send(s.cid_,d.tx.data()+d.tx_offset,static_cast<std::uint16_t>(count))!=ERROR_CODE_SUCCESS){s.fail(CALC_ERROR_IO);return;}
        d.tx_offset+=count;
        if(d.tx_offset==d.tx_size){d.tx_offset=d.tx_size=0;return;}
        s.send_pending_=true;if(rfcomm_request_can_send_now_event(s.cid_)!=ERROR_CODE_SUCCESS)s.fail(CALC_ERROR_IO);
        return;
    }
    if(p[0]==RFCOMM_EVENT_CHANNEL_CLOSED && size>=4 && rfcomm_event_channel_closed_get_rfcomm_cid(p)==s.cid_){s.cid_=0;s.close();}
}
static_assert(sizeof(SerialTransport)<256,"idle serial profile budget");
}
