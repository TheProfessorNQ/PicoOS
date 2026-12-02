#include <calc/bluetooth_hid_owner.hpp>
namespace calc::bluetooth::hid {
bool Owner::live() const {
    const auto* active=model_.session(session_.handle);
    return active && model_.radio_enabled() && active->peer==session_.peer && active->profile==Profile::hid_device;
}
bluetooth::Result Owner::select(PeerHandle peer,std::uint32_t now,SessionHandle& handle) {
    handle={};
    if(session_.handle || connection_!=no_connection)return bluetooth::Result::busy;
    if(model_.pending_alias_prompt())return bluetooth::Result::busy;
    Address target{};
    if(!model_.peer_address(peer,target))return bluetooth::Result::invalid_handle;
    SessionHandle selected{};
    const auto opened=model_.open_session(peer,Profile::hid_device,selected);
    if(opened!=bluetooth::Result::ok)return opened;
    session_=*model_.session(selected);
    if(device_.start(session_)!=Result::ok) {retire();return bluetooth::Result::busy;}
    target_=target;started_=now;closing_=secured_=false;subscriptions_=0;
    handle=selected;
    return bluetooth::Result::ok;
}
bool Owner::advertising_allowed() const {
    return live() && !closing_ && connection_==no_connection;
}
bool Owner::selected_address(Address& address) const {
    if(!live())return false;
    address=target_;return true;
}
bool Owner::accept(SessionHandle handle,std::uint16_t connection,std::uint32_t now) {
    poll(now);
    if(handle!=session_.handle || !advertising_allowed() || connection==no_connection)return false;
    connection_=connection;
    started_=now;
    return true;
}
bool Owner::secure(std::uint16_t connection,const Address& identity,bool authenticated,bool sc,std::uint8_t bytes) {
    if(connection==no_connection || connection!=connection_ || closing_)return false;
    if(!live() || identity!=target_ || !authenticated ||
       (target_.kind!=AddressKind::classic && !sc) || bytes!=16) {
        security_lost(connection);return false;
    }
    if(secured_)return true;
    if(device_.authenticate(session_.handle,session_.peer,true)!=Result::ok) {
        security_lost(connection);return false;
    }
    secured_=true;
    for(std::uint8_t id=1;id<=report_count;++id)
        if((subscriptions_&(1U<<(id-1)))!=0)static_cast<void>(device_.subscribe(session_.handle,id,true));
    return true;
}
bool Owner::subscribe(std::uint16_t connection,std::uint8_t id,bool enabled) {
    if(connection==no_connection || connection!=connection_ || report_size(id)==0 || !live() || closing_)return false;
    const auto mask=static_cast<std::uint8_t>(1U<<(id-1));
    if(enabled)subscriptions_|=mask;else subscriptions_&=static_cast<std::uint8_t>(~mask);
    return !secured_ || device_.subscribe(session_.handle,id,enabled)==Result::ok;
}
Result Owner::keyboard(SessionHandle h,const Keyboard& value) {
    if(h!=session_.handle || !live())return Result::invalid_handle;
    if(closing_ || !secured_ || host_suspended_)return Result::not_ready;
    return device_.keyboard(h,value);
}
Result Owner::pointer(SessionHandle h,const Pointer& value) {
    if(h!=session_.handle || !live())return Result::invalid_handle;
    if(closing_ || !secured_ || host_suspended_)return Result::not_ready;
    return device_.pointer(h,value);
}
Result Owner::consumer(SessionHandle h,Consumer value) {
    if(h!=session_.handle || !live())return Result::invalid_handle;
    if(closing_ || !secured_ || host_suspended_)return Result::not_ready;
    return device_.consumer(h,value);
}
Result Owner::gamepad(SessionHandle h,const Gamepad& value) {
    if(h!=session_.handle || !live())return Result::invalid_handle;
    if(closing_ || !secured_ || host_suspended_)return Result::not_ready;
    return device_.gamepad(h,value);
}
bool Owner::front(std::uint16_t connection,Report& report) const {
    return !host_suspended_ && connection!=no_connection && connection==connection_ && secured_ &&
        (live() || closing_) && device_.front(session_.handle,report);
}
bool Owner::current(std::uint16_t connection,std::uint8_t id,Report& report) const {
    return connection!=no_connection && connection==connection_ && secured_ &&
        (live() || closing_) && device_.current(session_.handle,id,report);
}
void Owner::sent(std::uint16_t connection,bool accepted) {
    if(connection==no_connection || connection!=connection_)return;
    if(!accepted)security_lost(connection);
    else if(secured_)static_cast<void>(device_.sent(session_.handle));
}
void Owner::security_lost(std::uint16_t connection) {
    if(connection==no_connection || connection!=connection_)return;
    secured_=false;closing_=true;device_.transport_failed(session_.handle);
}
void Owner::close(SessionHandle handle,std::uint32_t now) {
    if(!handle || handle!=session_.handle || closing_)return;
    closing_=true;
    if(connection_==no_connection)retire();
    else static_cast<void>(device_.close(handle,now));
}
void Owner::app_exit(std::uint32_t now) { close(session_.handle,now); }
void Owner::poll(std::uint32_t now) {
    if(!session_.handle)return;
    if(!live())close(session_.handle,now);
    if(!closing_ && !secured_ && now-started_>=connection_timeout_ms) {
        if(connection_!=no_connection)security_lost(connection_);
        else if(target_.kind==AddressKind::classic)retire();
    }
}
bool Owner::disconnect_required(std::uint32_t now) const {
    return connection_!=no_connection && device_.disconnect_required(now);
}
void Owner::host_suspend(bool suspended) {
    if(closing_ || !live() || host_suspended_==suspended)return;
    if(suspended)device_.suspend(session_.handle); // Drop pending input; send neutral state on resume.
    host_suspended_=suspended;
}
bool Owner::reconnect(std::uint16_t connection,std::uint32_t now) {
    if(connection!=connection_ || connection==no_connection || closing_ || !live())return false;
    device_.link_lost();
    if(device_.start(session_)!=Result::ok){retire();return false;}
    connection_=no_connection;
    host_suspended_=secured_=false;
    subscriptions_=0;
    started_=now;
    return true;
}
void Owner::disconnected(std::uint16_t connection) {
    if(connection!=no_connection && connection==connection_)retire();
}
void Owner::retire() {
    if(model_.session(session_.handle))static_cast<void>(model_.close_session(session_.handle));
    device_.link_lost();session_={};target_={};connection_=no_connection;
    subscriptions_=0;secured_=closing_=host_suspended_=false;
}
static_assert(sizeof(Owner)<=640,"bounded selected-host ownership, allocate only while used");
}
