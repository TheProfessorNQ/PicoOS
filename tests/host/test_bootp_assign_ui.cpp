#include "app_ui_harness.hpp"
#include "../../apps/bootp-assign/src/protocol.hpp"
int main(){
    Harness h;
    struct Service {
        bool live{};unsigned delivered{},sent{},closed{};std::uint64_t clock{};
        CalcUdpApi api{sizeof(api),this,
            [](void*,std::uint32_t id,CalcUdpInterface* info)->CalcResult{
                require(id==CALC_NETWORK_INTERFACE_ETHERNET,"explicit wired interface");
                *info={sizeof(*info),id,1,1,{192,168,50,1},{255,255,255,0},{},{2,0,0,0,0,1},0};return CALC_OK;
            },
            [](void* c,std::uint32_t,std::uint16_t port,CalcUdpHandle* handle)->CalcResult{
                require(port==67,"BOOTP server port");static_cast<Service*>(c)->live=true;*handle=1;return CALC_OK;
            },
            [](void* c,CalcUdpHandle,const CalcUdpEndpoint* peer,const void* bytes,std::uint32_t n)->CalcResult{
                auto& s=*static_cast<Service*>(c);++s.sent;
                const auto* data=static_cast<const std::uint8_t*>(bytes);
                require(n==300 && data[0]==2 && data[19]==42 && data[33]==7 && peer->port==68 && peer->address[0]==255,"only selected MAC receives chosen IP");return CALC_OK;
            },
            [](void* c,CalcUdpHandle,CalcUdpEndpoint* peer,void* bytes,std::uint32_t cap,std::uint32_t* n)->CalcResult{
                auto& s=*static_cast<Service*>(c);
                if(s.delivered && (s.sent<s.delivered || s.delivered>=4))return CALC_ERROR_WOULD_BLOCK;
                require(cap>=236,"packet capacity");++s.delivered;
                std::memset(bytes,0,236);auto* data=static_cast<std::uint8_t*>(bytes);data[0]=1;data[1]=1;data[2]=6;data[28]=2;data[33]=7;
                *peer={{0,0,0,0},68,0};*n=236;return CALC_OK;
            },
            [](void* c,CalcUdpHandle)->CalcResult{auto& s=*static_cast<Service*>(c);s.live=false;++s.closed;return CALC_OK;}};
    } service;
    CalcCoreApi clock_api{};
    h.configure_api=[&](CalcApi& api){
        clock_api=*api.core;clock_api.context=&service;
        clock_api.monotonic_microseconds=[](void* c)->std::uint64_t{return ++static_cast<Service*>(c)->clock;};
        api.core=&clock_api;api.udp=&service.api;api.capabilities|=CALC_CAPABILITY_UDP;
    };
    h.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_TAB),key(CALC_KEY_CONFIRM)};
    h.type("192.168.50.42");
    for(unsigned i=0;i<4;++i)h.events.push_back(key(CALC_KEY_TAB));
    h.events.push_back(key(CALC_KEY_CONFIRM));
    for(unsigned i=0;i<8;++i)h.events.push_back({});
    h.run();
    require(service.sent==4 && service.closed==1 && !service.live,"explicit assignment and three retransmissions, exit closes listener");
    unsigned clears=0;for(const auto& f:h.frames)clears+=f.clears;
    require(clears==3,"only list/form/list page transitions clear");
    require(h.frames.back().rectangles.empty(),"unchanged receive polls paint nothing");
    for(std::size_t i=h.frames.size()-6;i<h.frames.size();++i){
        require(h.frames[i].rectangles.empty(),"successful retransmissions do not repaint status");
        require(h.frames[i].pixels==h.frames.back().pixels,"retransmission status remains visually steady");
    }
    Harness absent;absent.events={{},{}};absent.run();
    std::cout<<"BOOTP GUI assignment, unavailable provider, partial redraw and cleanup passed\n";
}
