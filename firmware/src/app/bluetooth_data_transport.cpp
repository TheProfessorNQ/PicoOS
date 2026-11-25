#include "app/bluetooth_data_transport.hpp"
#include "app/bluetooth_attributes.hpp"
#include <ble/att_db.h>
#include <bluetooth_gatt.h>
#include <algorithm>
#include <new>
#include <hci.h>
namespace calc::app::bluetooth {
namespace d=calc::bluetooth::data;
DataTransport* DataTransport::instance_{};
bool DataTransport::initialize(){
    if(initialized_)return true;
    if(attempted_ || instance_ || !initialize_attributes(manager_))return false;
    attempted_=true;
    service_.start_handle=256;service_.end_handle=0xffff;service_.read_callback=read;service_.write_callback=write;
    att_server_register_service_handler(&service_);
    instance_=this;hci_.callback=packet;hci_add_event_handler(&hci_);
    send_.callback=can_send;send_.context=this;initialized_=true;return true;
}
d::Result DataTransport::open(const d::Advertising& a,const CalcBleGattProfile& profile,std::uint32_t& session){
    const Manager::Lock lock(manager_);session=0;
    if(!d::valid_advertising(a) || !d::valid_profile(profile))return d::Result::invalid;
    if(!manager_.enabled())return d::Result::disabled;
    if(claimed_ || !manager_.claim_profile(this,[](void* p){static_cast<DataTransport*>(p)->app_exit();}))return d::Result::busy;
    claimed_=true;
    if(!initialize()){manager_.release_profile();claimed_=false;return d::Result::fault;}
    database_.reset(new(std::nothrow) d::Database{});
    if(!database_){manager_.release_profile();claimed_=false;return d::Result::no_memory;}
    if(!database_->build(profile,default_attributes())){
        database_.reset();manager_.release_profile();claimed_=false;return d::Result::invalid;
    }
    const auto result=server_.open(a,profile,session);
    if(result==d::Result::ok){
        // Unbonded generic profiles use schema-derived static-random identities.
        // A changed schema must not reuse another profile's cached GATT handles.
        // Include the physical controller address so two Calcs remain distinct.
        std::uint64_t hash=14695981039346656037ULL;
        auto add=[&](std::uint8_t b){hash=(hash^b)*1099511628211ULL;};
        for(std::size_t i=0;i<database_->size;++i)add(database_->bytes[i]);
        bd_addr_t physical{};gap_local_bd_addr(physical);for(unsigned i=0;i<6;++i)add(physical[i]);
        for(unsigned i=0;i<6;++i)address_[i]=static_cast<std::uint8_t>(hash>>(8*i));
        address_[0]|=0xc0;address_[5]=static_cast<std::uint8_t>((address_[5]&0xfc)|1);
        att_set_db(database_->bytes.data());
    }else database_.reset();
    if(result!=d::Result::ok){manager_.release_profile();claimed_=false;}return result;
}
void DataTransport::apply_advertising(){
    // BTstack retains these pointers; server storage has resident lifetime.
    const auto& a=server_.advertising();bd_addr_t unused{};
    attribute_identity({a.name.data(),a.name_size},0);
    gap_random_address_set(address_.data());
    gap_advertisements_set_params(a.interval_units,a.interval_units,0,1,unused,7,0);
    gap_advertisements_set_data(a.data_size,const_cast<std::uint8_t*>(a.data.data()));
    gap_scan_response_set_data(a.response_size,const_cast<std::uint8_t*>(a.response.data()));
    gap_set_bondable_mode(0); // Open data service, never initiate pairing.
}
d::Result DataTransport::configure(std::uint32_t session,const d::Advertising& a){
    const Manager::Lock lock(manager_);
    // Validate before disabling a working advertisement.
    if(!d::valid_advertising(a))return d::Result::invalid;
    const auto result=server_.configure(session,a);
    if(result==d::Result::ok){if(advertising_)gap_advertisements_enable(0);apply_advertising();if(advertising_)gap_advertisements_enable(1);}return result;
}
d::Result DataTransport::advertise(std::uint32_t session,bool enabled){
    const Manager::Lock lock(manager_);const auto result=server_.advertise(session,enabled);
    if(result==d::Result::ok){if(enabled)apply_advertising();advertising_=enabled;gap_advertisements_enable(enabled);}return result;
}
d::Result DataTransport::notify(std::uint32_t session,std::uint32_t link,unsigned id,std::span<const std::uint8_t> bytes){
    const Manager::Lock lock(manager_);const auto result=server_.notify(session,link,id,bytes);pump();return result;
}
d::Result DataTransport::set_value(std::uint32_t session,std::uint32_t link,unsigned id,std::span<const std::uint8_t> bytes){
    const Manager::Lock lock(manager_);return server_.set_value(session,link,id,bytes);
}
d::Result DataTransport::event(std::uint32_t session,d::Event& out){const Manager::Lock lock(manager_);return server_.event(session,out);}
d::Result DataTransport::inspect(std::uint32_t session,d::Snapshot& out){const Manager::Lock lock(manager_);return server_.inspect(session,out);}
d::Result DataTransport::disconnect(std::uint32_t session){const Manager::Lock lock(manager_);const auto r=server_.disconnect(session);pump();return r;}
d::Result DataTransport::close(std::uint32_t session){const Manager::Lock lock(manager_);const auto r=server_.close(session);pump();return r;}
void DataTransport::app_exit(){const Manager::Lock lock(manager_);static_cast<void>(server_.close(server_.session()));pump();}
void DataTransport::poll(){const Manager::Lock lock(manager_);if(initialized_)pump();}
void DataTransport::pump(){
    if(pumping_)return;
    pumping_=true;
    if(advertising_ && server_.state()!=d::State::advertising){gap_advertisements_enable(0);advertising_=false;}
    if(server_.needs_disconnect() && !disconnect_pending_)
        disconnect_pending_=gap_disconnect(server_.connection())==ERROR_CODE_SUCCESS;
    if(claimed_ && server_.state()==d::State::closed){att_set_db(default_attributes().data());database_.reset();claimed_=false;manager_.release_profile();}
    d::Packet p{};
    // A can-send callback may run inline. Drain bounded queued work in that
    // case too, without recursion or waiting for a foreground/display poll.
    for(std::size_t count=0;count<d::tx_capacity && !send_pending_ && !disconnect_pending_ && server_.front(p);++count){
        send_pending_=true;send_link_=server_.link();
        if(att_server_request_to_send_notification(&send_,server_.connection())!=ERROR_CODE_SUCCESS){send_pending_=false;server_.transport_error();}
    }
    if(server_.needs_disconnect() && !disconnect_pending_)
        disconnect_pending_=gap_disconnect(server_.connection())==ERROR_CODE_SUCCESS;
    pumping_=false;
}
void DataTransport::can_send(void* context){
    auto& s=*static_cast<DataTransport*>(context);s.send_pending_=false;
    if(s.send_link_!=s.server_.link())return;
    d::Packet p{};
    if(s.server_.front(p)){
        const auto mtu=att_server_get_mtu(s.server_.connection());
        // att_server_notify can truncate. Never submit a value beyond the MTU.
        const bool fits=mtu>=23 && p.size<=mtu-3;
        s.server_.sent(fits && att_server_notify(s.server_.connection(),s.database_->values[p.characteristic],p.bytes.data(),p.size)==ERROR_CODE_SUCCESS);
    }
    s.pump();
}
std::uint16_t DataTransport::read(hci_con_handle_t connection,std::uint16_t attribute,std::uint16_t offset,std::uint8_t* out,std::uint16_t capacity){
    if(!instance_)return 0;
    const auto& s=*instance_;
    if(connection!=s.server_.connection() || s.server_.state()!=d::State::connected)return 0;
    if(!s.database_)return 0;
    for(unsigned i=0;i<s.server_.profile().characteristic_count;++i){
        if(attribute==s.database_->values[i]){const auto p=s.server_.readable(i);return att_read_callback_handle_blob(p.data(),static_cast<std::uint16_t>(p.size()),offset,out,capacity);}
        if(attribute==s.database_->cccds[i])return att_read_callback_handle_little_endian_16((s.server_.subscribed()&(1U<<i))?1:0,offset,out,capacity);
    }
    return 0;
}
int DataTransport::write(hci_con_handle_t connection,std::uint16_t attribute,std::uint16_t mode,std::uint16_t offset,std::uint8_t* bytes,std::uint16_t size){
    if(!instance_)return ATT_ERROR_UNLIKELY_ERROR;
    auto& s=*instance_;
    if(connection!=s.server_.connection() || s.server_.state()!=d::State::connected)return ATT_ERROR_UNLIKELY_ERROR;
    if(mode!=ATT_TRANSACTION_MODE_NONE)return ATT_ERROR_REQUEST_NOT_SUPPORTED;
    if(offset!=0)return ATT_ERROR_INVALID_OFFSET;
    if(size && !bytes)return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
    d::Result result=d::Result::invalid;
    if(!s.database_)return ATT_ERROR_WRITE_NOT_PERMITTED;
    bool found=false;
    for(unsigned i=0;i<s.server_.profile().characteristic_count;++i){
        if(attribute==s.database_->values[i]){result=s.server_.received(connection,i,{bytes,size});found=true;break;}
        if(attribute==s.database_->cccds[i]){
            if(size!=2 || !bytes || bytes[1]!=0 || bytes[0]>1)return ATT_ERROR_VALUE_NOT_ALLOWED;
            result=s.server_.subscription(connection,i,bytes[0]!=0);found=true;break;
        }
    }
    if(!found)return ATT_ERROR_WRITE_NOT_PERMITTED;
    s.pump();
    if(result==d::Result::ok)return 0;
    if(result==d::Result::invalid)return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
    return ATT_ERROR_INSUFFICIENT_RESOURCES;
}
void DataTransport::packet(std::uint8_t type,std::uint16_t,std::uint8_t* p,std::uint16_t size){
    if(!instance_ || type!=HCI_EVENT_PACKET || size<2 || static_cast<unsigned>(p[1])+2U!=size)return;
    auto& s=*instance_;const auto event=hci_event_packet_get_type(p);
    if(s.claimed_ && event==HCI_EVENT_META_GAP && size>=14 && hci_event_gap_meta_get_subevent_code(p)==GAP_SUBEVENT_LE_CONNECTION_COMPLETE &&
       gap_subevent_le_connection_complete_get_status(p)==0 && gap_subevent_le_connection_complete_get_role(p)==1){
        const auto connection=gap_subevent_le_connection_complete_get_connection_handle(p);
        if(!s.server_.connected(connection)){gap_disconnect(connection);return;}
        s.advertising_=false;gap_advertisements_enable(0);s.disconnect_pending_=s.send_pending_=false;
    }else if(event==HCI_EVENT_DISCONNECTION_COMPLETE && size>=6 &&
             hci_event_disconnection_complete_get_connection_handle(p)==s.server_.connection()){
        s.server_.disconnected(s.server_.connection());s.disconnect_pending_=s.send_pending_=false;
        // Pinned ATT server drops this connection's pending send callbacks on
        // disconnect before connection storage is reused. Never replay them.
    }else if(event==BTSTACK_EVENT_STATE && size>=3 && btstack_event_state_get_state(p)==HCI_STATE_OFF){
        s.server_.radio_off();s.advertising_=s.disconnect_pending_=s.send_pending_=false;
    }
    s.pump();
}
}
