#include <calc/ble_data_server.hpp>
#include <algorithm>
#include <limits>
#include <new>
namespace calc::bluetooth::data {
namespace {
bool valid_fields(std::span<const std::uint8_t> bytes) {
    for(std::size_t at=0;at<bytes.size();) {
        const auto length=bytes[at++];
        if(length==0 || length>bytes.size()-at)return false;
        const auto type=bytes[at];
        if(type==0xff && length<3)return false; // Manufacturer company ID is two bytes.
        if((type==6 || type==7) && (length<17 || (length-1)%16!=0))return false;
        if(type==1 && length!=2)return false;
        at+=length;
    }
    return true;
}
Packet packet(std::span<const std::uint8_t> bytes) {
    Packet p{};p.size=static_cast<std::uint8_t>(bytes.size());std::copy(bytes.begin(),bytes.end(),p.bytes.begin());return p;
}
}
bool valid_advertising(const Advertising& a) {
    if(a.data_size>a.data.size() || a.response_size>a.response.size() || a.name_size==0 || a.name_size>=a.name.size() ||
        a.interval_units<32 || a.interval_units>16384 || a.name[a.name_size]!=0)return false;
    // Name is a byte string; reject embedded NUL/control bytes, preserve UTF-8.
    for(std::size_t i=0;i<a.name_size;++i)if(static_cast<unsigned char>(a.name[i])<0x20 || a.name[i]==0x7f)return false;
    return valid_fields(std::span(a.data).first(a.data_size)) && valid_fields(std::span(a.response).first(a.response_size));
}
bool valid_profile(const CalcBleGattProfile& p){
    if(p.struct_size<sizeof(p) || p.reserved || !p.service_count || p.service_count>CALC_BLE_GATT_MAX_SERVICES ||
       !p.characteristic_count || p.characteristic_count>CALC_BLE_GATT_MAX_CHARACTERISTICS || p.descriptor_count>CALC_BLE_GATT_MAX_DESCRIPTORS)return false;
    auto nonzero=[](const auto& uuid){return std::any_of(std::begin(uuid),std::end(uuid),[](auto b){return b!=0;});};
    for(unsigned i=0;i<p.service_count;++i){
        if(!nonzero(p.services[i]))return false;
        bool used=false;for(unsigned j=0;j<p.characteristic_count;++j)used|=p.characteristics[j].service==i;
        if(!used)return false;
    }
    for(unsigned i=0;i<p.characteristic_count;++i){const auto& c=p.characteristics[i];
        if(!nonzero(c.uuid) || c.service>=p.service_count || !c.properties || (c.properties&~30U) || c.value_size>CALC_BLE_GATT_MAX_VALUE)return false;
    }
    for(unsigned i=0;i<p.descriptor_count;++i){const auto& d=p.descriptors[i];
        if(!nonzero(d.uuid) || d.reserved || d.characteristic>=p.characteristic_count || d.value_size>CALC_BLE_GATT_MAX_VALUE)return false;
        // Prevent app-supplied CCCDs and declarations overriding OS ownership.
        constexpr std::uint8_t base[]{0,0,0,0,0,0,0x10,0,0x80,0,0,0x80,0x5f,0x9b,0x34,0xfb};
        if(std::equal(d.uuid+4,d.uuid+16,base+4) && d.uuid[0]==0 && d.uuid[1]==0 &&
           (d.uuid[2]==0x28 || (d.uuid[2]==0x29 && d.uuid[3]==2)))return false;
    }
    return true;
}
std::span<const std::uint8_t> Server::readable(unsigned id) const {
    if(!storage_ || id>=storage_->profile.characteristic_count)return {};
    const auto& c=storage_->profile.characteristics[id];return {c.value,c.value_size};
}
Result Server::check(std::uint32_t session) const {return session!=0 && session==session_ && !close_requested_ ? Result::ok : Result::stale;}
Result Server::check_link(std::uint32_t session,std::uint32_t link) const {
    if(check(session)!=Result::ok || link==0 || link!=link_)return Result::stale;
    if(state_==State::failed)return Result::fault;
    return state_==State::connected ? Result::ok : Result::disconnected;
}
void Server::clear_link_data(){tx_head_=tx_count_=0;subscribed_=false;}
Result Server::open(const Advertising& a,const CalcBleGattProfile& profile,std::uint32_t& session) {
    session=0;
    if(state_!=State::closed)return Result::busy;
    if(!valid_advertising(a) || !valid_profile(profile) || generation_==std::numeric_limits<std::uint32_t>::max())return Result::invalid;
    storage_.reset(new(std::nothrow) Storage{});
    if(storage_)storage_->profile=profile;
    if(!storage_)return Result::no_memory;
    advertising_=a;session_=++generation_;session=session_;state_=State::idle;
    event_head_=event_count_=0;fault_pending_=close_requested_=false;clear_link_data();return Result::ok;
}
Result Server::configure(std::uint32_t session,const Advertising& a) {
    if(check(session)!=Result::ok)return Result::stale;
    if(state_!=State::idle && state_!=State::advertising)return Result::busy;
    if(!valid_advertising(a))return Result::invalid;
    advertising_=a;return Result::ok;
}
Result Server::advertise(std::uint32_t session,bool enabled) {
    if(check(session)!=Result::ok)return Result::stale;
    if(state_!=State::idle && state_!=State::advertising)return Result::busy;
    state_=enabled ? State::advertising : State::idle;return Result::ok;
}
bool Server::push(const Event& e) {
    if(event_count_==event_capacity){fail(Kind::overflow);return false;}
    storage_->events[(event_head_+event_count_++)%event_capacity]=e;return true;
}
void Server::fail(Kind why) {
    if(state_==State::closed || state_==State::failed)return;
    state_=State::failed;fault_=why;fault_pending_=true;
    // The stream is now explicitly invalid, never silently partial. Report the
    // fault outside the full queue before any further command can be consumed.
    event_head_=event_count_=0;clear_link_data();
}
bool Server::connected(std::uint16_t connection) {
    if(state_!=State::advertising || connection==no_connection || connection_!=no_connection ||
        link_generation_==std::numeric_limits<std::uint32_t>::max())return false;
    connection_=connection;link_=++link_generation_;state_=State::connected;clear_link_data();
    return push({Kind::connected,link_,{}});
}
void Server::disconnected(std::uint16_t connection) {
    if(connection==no_connection || connection!=connection_)return;
    connection_=no_connection;clear_link_data();
    if(close_requested_){state_=State::closed;session_=link_=0;storage_.reset();return;}
    if(state_==State::failed)return; // Preserve the terminal fault until close/reopen.
    state_=State::idle;static_cast<void>(push({Kind::disconnected,link_,{}}));
}
Result Server::subscription(std::uint16_t connection,unsigned id,bool enabled) {
    if(connection==no_connection || connection!=connection_ || state_!=State::connected)return Result::disconnected;
    if(!storage_ || id>=storage_->profile.characteristic_count || !(storage_->profile.characteristics[id].properties&CALC_BLE_GATT_NOTIFY))return Result::invalid;
    const auto bit=1U<<id;
    if(enabled==((subscribed_&bit)!=0))return Result::ok;
    if(enabled)subscribed_|=bit;else subscribed_&=~bit;
    if(!enabled){
        std::size_t kept=0;for(std::size_t i=0;i<tx_count_;++i){auto p=storage_->tx[(tx_head_+i)%tx_capacity];
            if(p.characteristic!=id)storage_->tx[(tx_head_+kept++)%tx_capacity]=p;}tx_count_=kept;
    } // Never replay old notifications on resubscribe.
    Event e{Kind::subscription,link_,{}};e.value.size=1;e.value.bytes[0]=enabled;e.value.characteristic=static_cast<std::uint8_t>(id);
    return push(e) ? Result::ok : Result::overflow;
}
Result Server::received(std::uint16_t connection,unsigned id,std::span<const std::uint8_t> bytes) {
    if(connection==no_connection || connection!=connection_ || state_!=State::connected)return Result::disconnected;
    if(bytes.size()>payload_limit){fail(Kind::overflow);return Result::invalid;}
    if(!storage_ || id>=storage_->profile.characteristic_count || !(storage_->profile.characteristics[id].properties&(CALC_BLE_GATT_WRITE|CALC_BLE_GATT_WRITE_COMMAND)))return Result::invalid;
    auto p=packet(bytes);p.characteristic=static_cast<std::uint8_t>(id);
    return push({Kind::received,link_,p}) ? Result::ok : Result::overflow;
}
Result Server::notify(std::uint32_t session,std::uint32_t link,unsigned id,std::span<const std::uint8_t> bytes) {
    const auto result=check_link(session,link);if(result!=Result::ok)return result;
    if(bytes.size()>payload_limit)return Result::invalid;
    if(!storage_ || id>=storage_->profile.characteristic_count || !(storage_->profile.characteristics[id].properties&CALC_BLE_GATT_NOTIFY))return Result::invalid;
    if(!(subscribed_&(1U<<id)))return Result::unsubscribed;
    if(tx_count_==tx_capacity)return Result::busy;
    auto p=packet(bytes);p.characteristic=static_cast<std::uint8_t>(id);
    storage_->tx[(tx_head_+tx_count_++)%tx_capacity]=p;return Result::ok;
}
Result Server::set_value(std::uint32_t session,std::uint32_t link,unsigned id,std::span<const std::uint8_t> bytes) {
    const auto result=check_link(session,link);if(result!=Result::ok)return result;
    if(!storage_ || id>=storage_->profile.characteristic_count || bytes.size()>CALC_BLE_GATT_MAX_VALUE || !(storage_->profile.characteristics[id].properties&CALC_BLE_GATT_READ))return Result::invalid;
    auto& c=storage_->profile.characteristics[id];std::fill(std::begin(c.value),std::end(c.value),std::uint8_t{0});
    std::copy(bytes.begin(),bytes.end(),c.value);c.value_size=static_cast<std::uint16_t>(bytes.size());return Result::ok;
}
Result Server::event(std::uint32_t session,Event& out) {
    out={};if(check(session)!=Result::ok)return Result::stale;
    if(fault_pending_){fault_pending_=false;out={fault_,link_,{}};return Result::ok;}
    if(!event_count_)return Result::busy;
    out=storage_->events[event_head_];event_head_=(event_head_+1)%event_capacity;--event_count_;return Result::ok;
}
bool Server::front(Packet& out) const {out={};if(state_!=State::connected || !subscribed_ || !tx_count_)return false;out=storage_->tx[tx_head_];return true;}
void Server::sent(bool accepted){if(!accepted){transport_error();return;}if(tx_count_){tx_head_=(tx_head_+1)%tx_capacity;--tx_count_;}}
void Server::transport_error(){fail(Kind::transport_error);}
Result Server::disconnect(std::uint32_t session) {
    if(check(session)!=Result::ok)return Result::stale;
    if(connection_==no_connection){if(state_!=State::failed)state_=State::idle;return Result::ok;}
    clear_link_data();if(state_!=State::failed)state_=State::closing;return Result::ok;
}
Result Server::close(std::uint32_t session) {
    if(check(session)!=Result::ok)return Result::stale;
    close_requested_=true;event_head_=event_count_=0;fault_pending_=false;clear_link_data();
    state_=connection_==no_connection ? State::closed : State::closing;
    if(state_==State::closed){session_=link_=0;storage_.reset();}
    return Result::ok;
}
void Server::radio_off(){transport_error();if(connection_!=no_connection)disconnected(connection_);}
static_assert(sizeof(Server)<=256,"fixed resident BLE data-service budget");
}

