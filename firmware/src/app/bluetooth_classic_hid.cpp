#include "app/bluetooth_classic_hid.hpp"
#include "app/bluetooth_hid_events.hpp"
#include <classic/hid_device.h>
#include <classic/sdp_server.h>
#include <classic/sdp_util.h>
#include <pico/time.h>
#include <algorithm>
#include <new>

namespace calc::app::bluetooth {
namespace {
namespace bt=calc::bluetooth;
namespace hid=bt::hid;
constexpr std::uint32_t record_handle=0x10002;
std::uint32_t now(){return to_ms_since_boot(get_absolute_time());}
bool sdp_initialized{};
}
ClassicHidTransport* ClassicHidTransport::instance_{};
bt::Result ClassicHidTransport::open(bt::PeerHandle peer,bt::SessionHandle& session){
    const Manager::Lock lock(manager_);session={};
    if(storage_ || manager_.profile_owned())return bt::Result::busy;
    if(!manager_.enabled() || !manager_.request_radio())return bt::Result::radio_off;
    bt::Address address{};
    if(!manager_.model().peer_address(peer,address) || address.kind!=bt::AddressKind::classic)return bt::Result::invalid_handle;
    bd_addr_t raw{};std::copy(address.bytes.begin(),address.bytes.end(),raw);link_key_t key{};link_key_type_t type{};
    if(!gap_get_link_key_for_bd_addr(raw,key,&type) ||
       (type!=AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P192 && type!=AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P256))return bt::Result::invalid_handle;
    if(!manager_.claim_profile(this,[](void* p){static_cast<ClassicHidTransport*>(p)->app_exit();}))return bt::Result::busy;
    claimed_=true;storage_.reset(new(std::nothrow) Storage(manager_.model()));
    if(!storage_){manager_.release_profile();claimed_=false;return bt::Result::busy;}
    if(instance_ && instance_!=this){storage_.reset();manager_.release_profile();claimed_=false;return bt::Result::busy;}
    instance_=this;auto& d=*storage_;
    const auto selected=d.owner.select(peer,now(),session);
    if(selected!=bt::Result::ok){storage_.reset();manager_.release_profile();claimed_=false;return selected;}
    d.target=address;
    if(!registered_){hci_.callback=packet;hci_add_event_handler(&hci_);timer_.process=timeout;timer_.context=this;registered_=true;}
    if(!sdp_initialized){sdp_init();sdp_initialized=true;}
    // Host and device roles use the same PSMs. Exclusive profile ownership and
    // disconnect-before-release make it safe to replace the inactive listeners.
    l2cap_unregister_service(PSM_HID_CONTROL);l2cap_unregister_service(PSM_HID_INTERRUPT);
    if(l2cap_register_service(packet,PSM_HID_CONTROL,100,LEVEL_3) ||
       l2cap_register_service(packet,PSM_HID_INTERRUPT,100,LEVEL_3)){finish();session={};return bt::Result::busy;}
    const auto descriptor=hid::descriptor();
    if(descriptor.size()>256){finish();session={};return bt::Result::unsupported_profile;}
    // Pinned serializer overhead plus this fixed descriptor/name fits 768 bytes.
    // The record and buffers remain resident until channels and HCI are retired.
    hid_sdp_record_t record{};record.hid_device_subclass=0xc0;record.hid_virtual_cable=1;
    record.hid_reconnect_initiate=1;record.hid_normally_connectable=false;
    record.hid_descriptor=descriptor.data();record.hid_descriptor_size=static_cast<std::uint16_t>(descriptor.size());
    record.device_name="PicoOS Keyboard";record.hid_supervision_timeout=3200;
    hid_create_sdp_record(d.sdp.data(),record_handle,&record);
    if(de_get_len(d.sdp.data())>d.sdp.size() || sdp_register_service(d.sdp.data())!=ERROR_CODE_SUCCESS){finish();session={};return bt::Result::busy;}
    sdp_registered_=true;gap_set_bondable_mode(0);arm(20'000);
    if(l2cap_create_channel(packet,raw,PSM_HID_CONTROL,100,&d.control)!=ERROR_CODE_SUCCESS){finish();session={};return bt::Result::busy;}
    return bt::Result::ok;
}
void ClassicHidTransport::arm(std::uint32_t ms){disarm();btstack_run_loop_set_timer(&timer_,ms);btstack_run_loop_add_timer(&timer_);timer_active_=true;}
void ClassicHidTransport::disarm(){if(timer_active_){btstack_run_loop_remove_timer(&timer_);timer_active_=false;}}
void ClassicHidTransport::timeout(btstack_timer_source_t* timer){
    auto& s=*static_cast<ClassicHidTransport*>(timer->context);s.timer_active_=false;
    if(!s.storage_)return;
    if(s.storage_->disconnecting)s.manager_.stop_profile_radio(&s);
    else s.disconnect();
}
void ClassicHidTransport::finish(){
    if(!storage_)return;
    disarm();auto& d=*storage_;
    d.owner.disconnected(d.owner.connection());d.owner.close(d.owner.handle(),now());
    l2cap_unregister_service(PSM_HID_CONTROL);l2cap_unregister_service(PSM_HID_INTERRUPT);
    if(sdp_registered_){sdp_unregister_service(record_handle);sdp_registered_=false;}
    storage_.reset();if(claimed_){manager_.release_profile();claimed_=false;}
}
void ClassicHidTransport::disconnect(){
    if(!storage_)return;
    auto& d=*storage_;if(d.disconnecting)return;
    d.closing=d.disconnecting=true;d.owner.close(d.owner.handle(),now());
    if(d.connection!=HCI_CON_HANDLE_INVALID){static_cast<void>(gap_disconnect(d.connection));arm(5'000);}
    else manager_.stop_profile_radio(this);
}
void ClassicHidTransport::close(){
    const Manager::Lock lock(manager_);if(!storage_)return;
    auto& d=*storage_;if(d.closing)return;
    d.owner.close(d.owner.handle(),now());
    if(!d.control_open || !d.interrupt_open){disconnect();return;}
    d.closing=true;arm(250);poll(); // Bounded neutral-state delivery before disconnect.
}
void ClassicHidTransport::poll(){
    const Manager::Lock lock(manager_);if(!storage_ || pumping_)return;
    pumping_=true;
    // BTstack may deliver can-send synchronously. Drain iteratively instead of
    // recursively growing the radio worker's stack with every queued report.
    for(unsigned count=0;storage_ && count<=hid::queue_capacity;++count){
        auto& d=*storage_;d.owner.poll(now());
        if(d.owner.disconnect_required(now())){disconnect();break;}
        hid::Report report{};
        if(!d.interrupt_open || d.send_pending || !d.owner.front(d.connection,report))break;
        d.send_pending=true;
        if(l2cap_request_can_send_now_event(d.interrupt)!=ERROR_CODE_SUCCESS){disconnect();break;}
        if(!storage_ || storage_->send_pending)break;
    }
    pumping_=false;
}
void ClassicHidTransport::command(std::span<const std::uint8_t> bytes){
    auto& d=*storage_;
    if(bytes.empty() || d.reply_size){disconnect();return;} // Never overwrite an unanswered control request.
    const auto type=bytes[0]>>4U;
    d.reply[0]=3;d.reply_size=1; // Unsupported request, unless handled below.
    if(type==4){ // GET_REPORT, report-mode Input only.
        hid::Report report{};
        if(bytes.size()<2 || (bytes[0]&3)!=1 || !d.owner.current(d.connection,bytes[1],report))d.reply[0]=2;
        else if(bytes.size()!=((bytes[0]&8)?4U:2U))d.reply[0]=4;
        else{
            d.reply[0]=0xa1;d.reply[1]=report.id;std::copy_n(report.bytes.begin(),report.size,d.reply.begin()+2);
            d.reply_size=static_cast<std::uint8_t>(report.size+2);
            if(bytes[0]&8)d.reply_size=static_cast<std::uint8_t>(std::min<unsigned>(d.reply_size,1U+little_endian_read_16(bytes.data(),2)));
        }
    }else if(type==6 && bytes.size()==1){d.reply[0]=0xa0;d.reply[1]=1;d.reply_size=2;}
    else if(type==7 && bytes.size()==1)d.reply[0]=bytes[0]==0x71?0:4; // No boot protocol.
    else if(type==1 && bytes.size()==1 && ((bytes[0]&15)==3 || (bytes[0]&15)==5)){d.reply_size=0;close();return;}
    else if(type==1 && bytes.size()==1 && (bytes[0]&15)==4){d.reply_size=0;return;}
    if(l2cap_request_can_send_now_event(d.control)!=ERROR_CODE_SUCCESS)disconnect();
}
void ClassicHidTransport::packet(std::uint8_t type,std::uint16_t channel,std::uint8_t* p,std::uint16_t size){if(instance_)instance_->event(type,channel,p,size);}
void ClassicHidTransport::event(std::uint8_t type,std::uint16_t channel,std::uint8_t* p,std::uint16_t size){
    if(!storage_ || !claimed_)return;
    auto& d=*storage_;
    if(type==L2CAP_DATA_PACKET){
        if(channel==d.control && d.control_open && d.interrupt_open && !d.closing)command({p,size});
        return;
    }
    if(type!=HCI_EVENT_PACKET || size<2 || size!=2U+p[1])return;
    if(p[0]==BTSTACK_EVENT_STATE && size>=3 && p[2]==HCI_STATE_OFF){finish();return;}
    if(p[0]==HCI_EVENT_DISCONNECTION_COMPLETE && size>=6 && hci_event_disconnection_complete_get_connection_handle(p)==d.connection){finish();return;}
    if(p[0]==HCI_EVENT_CONNECTION_COMPLETE && size>=13 && !hci_event_connection_complete_get_status(p)){
        bd_addr_t raw{};hci_event_connection_complete_get_bd_addr(p,raw);
        if(std::equal(std::begin(raw),std::end(raw),d.target.bytes.begin())){d.connection=hci_event_connection_complete_get_connection_handle(p);if(d.closing)disconnect();}
        return;
    }
    if(p[0]==L2CAP_EVENT_INCOMING_CONNECTION && size>=16){
        // Outgoing-only profile: do not let another host seize either channel.
        l2cap_decline_connection(l2cap_event_incoming_connection_get_local_cid(p));return;
    }
    if(p[0]==L2CAP_EVENT_CHANNEL_OPENED && size>=26){
        const auto cid=l2cap_event_channel_opened_get_local_cid(p);
        if(cid!=d.control && cid!=d.interrupt)return;
        bd_addr_t raw{};l2cap_event_channel_opened_get_address(p,raw);
        d.connection=l2cap_event_channel_opened_get_handle(p);
        if(l2cap_event_channel_opened_get_status(p) || d.closing || !std::equal(std::begin(raw),std::end(raw),d.target.bytes.begin()) ||
           gap_security_level(d.connection)<LEVEL_3 || gap_encryption_key_size(d.connection)!=16 || l2cap_event_channel_opened_get_remote_mtu(p)<10){disconnect();return;}
        if(cid==d.control){
            d.control_open=true;
            if(!d.owner.accept(d.owner.handle(),d.connection,now()) || !d.owner.secure(d.connection,d.target,true,false,16)){disconnect();return;}
            if(l2cap_create_channel(packet,raw,PSM_HID_INTERRUPT,100,&d.interrupt)!=ERROR_CODE_SUCCESS)disconnect();
        }else{
            d.interrupt_open=true;disarm();
            for(std::uint8_t id=1;id<=hid::report_count;++id)static_cast<void>(d.owner.subscribe(d.connection,id,true));
        }return;
    }
    if(p[0]==L2CAP_EVENT_CHANNEL_CLOSED && size>=4){const auto cid=l2cap_event_channel_closed_get_local_cid(p);if(cid==d.control || cid==d.interrupt)disconnect();return;}
    if(hid_encryption_lost({p,size},d.connection)){d.owner.security_lost(d.connection);disconnect();return;}
    if(p[0]==L2CAP_EVENT_CAN_SEND_NOW && size>=4){
        const auto cid=l2cap_event_can_send_now_get_local_cid(p);
        if(cid==d.control && d.reply_size){
            if(l2cap_send(cid,d.reply.data(),d.reply_size)!=ERROR_CODE_SUCCESS){disconnect();return;}
            d.reply_size=0;
        }else if(cid==d.interrupt){
            d.send_pending=false;hid::Report report{};
            if(d.owner.front(d.connection,report)){
                std::array<std::uint8_t,10> bytes{};bytes[0]=0xa1;bytes[1]=report.id;std::copy_n(report.bytes.begin(),report.size,bytes.begin()+2);
                const bool sent=l2cap_send(cid,bytes.data(),static_cast<std::uint16_t>(report.size+2))==ERROR_CODE_SUCCESS;
                d.owner.sent(d.connection,sent);if(!sent){disconnect();return;}
            }
        }poll();
    }
}
static_assert(sizeof(ClassicHidTransport)<128,"idle Classic HID callback owner budget");
}
