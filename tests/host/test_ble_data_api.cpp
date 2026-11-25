#include <calc/ble_example_profile.hpp>
#include "../../simulator/src/host_ble_data.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
namespace d=calc::bluetooth::data;
void check(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
int main(){
    calc::sim::HostBleData host;const auto* api=host.api();auto* c=api->context;
    const auto identity=d::example_advertising();CalcBleDataConfig cfg{};cfg.struct_size=sizeof(cfg);
    std::copy(identity.data.begin(),identity.data.end(),cfg.advertising);
    std::copy(identity.response.begin(),identity.response.end(),cfg.scan_response);
    std::copy(identity.name.begin(),identity.name.end(),cfg.name);
    cfg.advertising_size=identity.data_size;cfg.scan_response_size=identity.response_size;
    cfg.name_size=identity.name_size;cfg.interval_units=160;
    CalcApi root{};root.struct_size=sizeof(root);root.abi_version=CALC_ABI_VERSION;
    root.capabilities=CALC_CAPABILITY_BLE_DATA;root.ble_data=api;
    check(calc_ble_data_is_available(&root),"capability/table admission");
    root.struct_size=offsetof(CalcApi,ble_data);check(!calc_ble_data_is_available(&root),"short root refused");
    auto profile=d::example_profile();CalcBleDataSession session=99;cfg.reserved=1;
    check(api->open(c,&cfg,&profile,&session)==CALC_ERROR_INVALID_ARGUMENT && session==0,"reserved config rejected");
    cfg.reserved=0;check(api->open(c,&cfg,&profile,&session)==CALC_OK,"open via C API");
    check(api->advertise(c,session,2)==CALC_ERROR_INVALID_ARGUMENT,"boolean validation");
    check(api->advertise(c,session,1)==CALC_OK && host.connect(),"virtual central connects");
    CalcBleDataEvent e{};e.struct_size=sizeof(e);
    check(api->poll_event(c,session,&e)==CALC_OK && e.kind==CALC_BLE_DATA_CONNECTED_EVENT,"connection event");
    const auto link=e.link_token;std::uint8_t value=7;
    check(api->notify(c,session,link,1,&value,1)==CALC_ERROR_PERMISSION_DENIED,"CCCD required");
    check(host.subscribe(true)==d::Result::ok,"subscribe");
    check(api->poll_event(c,session,&e)==CALC_OK && e.kind==CALC_BLE_DATA_SUBSCRIPTION_EVENT && e.data[0]==1,"CCCD event");
    CalcBleDataStatus status{};status.struct_size=sizeof(status);
    check(api->status(c,session,&status)==CALC_OK && status.subscribed && status.link_token==link,"status snapshot");
    check(api->notify(c,session,link,1,nullptr,1)==CALC_ERROR_INVALID_ARGUMENT,"null source rejected");
    check(api->notify(c,session,link,1,&value,21)==CALC_ERROR_INVALID_ARGUMENT,"no oversize read/truncation");
    for(unsigned i=0;i<d::tx_capacity;++i){value=static_cast<std::uint8_t>(i);check(api->notify(c,session,link,1,&value,1)==CALC_OK,"queue copied chunk");}
    check(api->notify(c,session,link,1,&value,1)==CALC_ERROR_WOULD_BLOCK,"TX backpressure");
    for(unsigned i=0;i<d::tx_capacity;++i){d::Packet p{};check(host.take_notification(p) && p.size==1 && p.bytes[0]==i,"ordered copied notifications");}
    value=42;check(api->set_read_value(c,session,link,1,&value,1)==CALC_OK && host.read().bytes[0]==42,"explicit readable snapshot");
    check(host.write({&value,1})==d::Result::ok,"RX write");value=99;
    check(api->poll_event(c,session,&e)==CALC_OK && e.kind==CALC_BLE_DATA_RECEIVED_EVENT && e.size==1 && e.data[0]==42,"RX length/copy");
    check(api->disconnect(c,session)==CALC_OK,"explicit disconnect");host.poll();
    check(api->poll_event(c,session,&e)==CALC_OK && e.kind==CALC_BLE_DATA_DISCONNECTED_EVENT,"disconnect event");
    check(api->advertise(c,session,1)==CALC_OK && host.connect(),"reconnect");
    check(api->notify(c,session,link,1,&value,1)==CALC_ERROR_NOT_FOUND,"stale link rejected");
    host.reclaim();check(api->status(c,session,&status)==CALC_ERROR_NOT_FOUND,"app exit revokes session");
    const auto old=session;check(api->open(c,&cfg,&profile,&session)==CALC_OK && old!=session,"new owner");
    check(api->advertise(c,session,1)==CALC_OK && host.connect(),"overflow fixture connect");
    check(api->poll_event(c,session,&e)==CALC_OK,"consume connect");
    for(unsigned i=0;i<d::event_capacity;++i)check(host.write({&value,1})==d::Result::ok,"queue RX");
    check(host.write({&value,1})==d::Result::overflow,"RX overflow explicit");host.poll();
    check(api->poll_event(c,session,&e)==CALC_OK && e.kind==CALC_BLE_DATA_OVERFLOW_EVENT,"overflow survives full queue");
    host.reclaim();std::cout<<"BLE C ABI and virtual central lifecycle passed\n";
}
