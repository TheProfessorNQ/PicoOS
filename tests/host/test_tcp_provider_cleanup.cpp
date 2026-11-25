#include "app/tcp_stream_provider.hpp"
#include <cstdlib>
#include <iostream>
namespace {
void require(bool ok,const char* message) { if(!ok) {std::cerr<<message<<'\n';std::exit(1);} }
class Provider final : public calc::app::TcpStreamProvider {
public:
    bool ready{true},expose{true};
    unsigned calls{};
    CalcResult result{CALC_OK};
    CalcTcpStreamApi table{};
    bool available() const override {return ready;}
    const CalcTcpStreamApi* api() const override {return expose?&table:nullptr;}
    CalcResult restore_after_application() override {++calls;return result;}
};
}
int main() {
    Provider provider;
    CalcApi api{};api.struct_size=sizeof(api);api.abi_version=CALC_ABI_VERSION;
    api.capabilities=CALC_CAPABILITY_CORE|CALC_CAPABILITY_NETWORK|CALC_CAPABILITY_TCP_STREAM;
    api.tcp_stream=&provider.table;
    provider.result=CALC_ERROR_RESOURCE_BUSY;
    require(calc::app::restore_tcp_stream(&provider,api)==CALC_ERROR_RESOURCE_BUSY &&
        api.tcp_stream==nullptr && (api.capabilities&CALC_CAPABILITY_TCP_STREAM)==0 && provider.calls==1,
        "busy cleanup revokes foreground TCP table and preserves result");
    provider.result=CALC_ERROR_IO;
    require(calc::app::restore_tcp_stream(&provider,api)==CALC_ERROR_IO && provider.calls==2 &&
        api.capabilities==(CALC_CAPABILITY_CORE|CALC_CAPABILITY_NETWORK),
        "retry preserves failure without affecting unrelated capabilities");
    provider.result=CALC_OK;
    require(calc::app::restore_tcp_stream(&provider,api)==CALC_OK && provider.calls==3 &&
        api.tcp_stream==&provider.table && (api.capabilities&CALC_CAPABILITY_TCP_STREAM)!=0,
        "successful cleanup restores fresh foreground table");
    provider.ready=false;
    require(calc::app::restore_tcp_stream(&provider,api)==CALC_OK && api.tcp_stream==nullptr &&
        (api.capabilities&CALC_CAPABILITY_TCP_STREAM)==0,"unavailable provider stays unadvertised");
    provider.ready=true;provider.expose=false;
    require(calc::app::restore_tcp_stream(&provider,api)==CALC_OK && api.tcp_stream==nullptr &&
        (api.capabilities&CALC_CAPABILITY_TCP_STREAM)==0,"missing table cannot advertise capability");
    require(calc::app::restore_tcp_stream(nullptr,api)==CALC_OK && api.tcp_stream==nullptr,
        "absent provider is valid configuration");
    Provider wired, wifi;
    calc::app::TcpStreamProvider* selected=&wired;
    wired.result=CALC_ERROR_RESOURCE_BUSY;
    require(calc::app::select_tcp_stream(selected,&wifi,api)==CALC_ERROR_RESOURCE_BUSY &&
        selected==&wired && api.tcp_stream==nullptr && wifi.calls==0,
        "failed cleanup retains old owner without exposing the next route");
    wired.result=CALC_OK;
    require(calc::app::select_tcp_stream(selected,&wifi,api)==CALC_OK &&
        selected==&wifi && api.tcp_stream==&wifi.table,
        "successful route change exposes Wi-Fi after wired cleanup");
    require(calc::app::select_tcp_stream(selected,&wired,api)==CALC_OK &&
        selected==&wired && api.tcp_stream==&wired.table,
        "next app can select wired again");
    require(calc::app::select_tcp_stream(selected,nullptr,api)==CALC_OK &&
        selected==nullptr && api.tcp_stream==nullptr,
        "no available route clears the capability");
    std::cout<<"Resident TCP cleanup propagation and capability refresh checks passed\n";
}
