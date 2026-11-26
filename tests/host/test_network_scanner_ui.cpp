#include "app_ui_harness.hpp"
#include <array>

namespace {
struct Lan {
    bool listener{},raw{},bootp{},neighbor{},use_bootp{},refuse{};
    unsigned closed{},interface_id{},wifi_started{},wifi_queries{};
    std::vector<unsigned> ports;
    CalcUdpApi udp{};
    CalcTcpStreamApi tcp{};
    Lan() {
        udp.struct_size=sizeof(udp); udp.context=this;
        udp.query=[](void* c,unsigned id,CalcUdpInterface* out)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);
            *out={sizeof(*out),id,1,1,{192,168,50,1},{255,255,255,252},{},{2,0,0,0,0,1},0};
            if (id==CALC_NETWORK_INTERFACE_WIFI) {
                out->address[2]=72;
                if (++lan.wifi_queries==1) out->configured=0;
            }
            return CALC_OK;
        };
        udp.open=[](void* c,unsigned id,std::uint16_t port,CalcUdpHandle* out)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);
            require(!lan.listener && port==67,"releases previous interface before listening");
            lan.interface_id=id;lan.listener=true;lan.neighbor=false;
            if (id==CALC_NETWORK_INTERFACE_WIFI) ++lan.wifi_started;
            *out=1; return CALC_OK;
        };
        udp.send=[](void*,CalcUdpHandle,const CalcUdpEndpoint*,const void*,unsigned)->CalcResult {
            require(false,"inventory must never assign addresses"); return CALC_ERROR_IO;
        };
        udp.receive=[](void* c,CalcUdpHandle,CalcUdpEndpoint* from,void* dst,unsigned,unsigned* size)->CalcResult {
            auto& lan=*static_cast<Lan*>(c); if (!lan.use_bootp || lan.bootp) return CALC_ERROR_WOULD_BLOCK;
            lan.bootp=true; auto* p=static_cast<unsigned char*>(dst); std::memset(p,0,236);
            p[0]=1;p[1]=1;p[2]=6;p[28]=2;p[33]=9; *size=236;from->port=68;return CALC_OK;
        };
        udp.neighbor=[](void* c,CalcUdpHandle,unsigned op,std::uint8_t* ip,std::uint8_t* mac)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);
            if (op==CALC_NEIGHBOR_START || op==CALC_NEIGHBOR_STOP) { lan.raw=op==CALC_NEIGHBOR_START; return CALC_OK; }
            require(lan.raw,"ARP owns socket");
            if (op==CALC_NEIGHBOR_REQUEST) { require(ip[3]==2,"ARP only eligible host in /30"); return CALC_OK; }
            if (lan.neighbor || lan.use_bootp) return CALC_ERROR_WOULD_BLOCK;
            lan.neighbor=true; const std::array<std::uint8_t,4> peer{192,168,static_cast<std::uint8_t>(lan.interface_id==CALC_NETWORK_INTERFACE_WIFI?72:50),2};
            std::copy(peer.begin(),peer.end(),ip);
            mac[0]=2;mac[5]=2;return CALC_OK;
        };
        udp.close=[](void* c,CalcUdpHandle)->CalcResult { static_cast<Lan*>(c)->listener=false; return CALC_OK; };
        tcp.struct_size=sizeof(tcp);tcp.context=this;
        tcp.open=[](void* c,const CalcTcpStreamOpenRequest* req,CalcTcpStreamHandle* out)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);const bool wifi=lan.interface_id==CALC_NETWORK_INTERFACE_WIFI;
            const std::array<std::uint8_t,4> target{192,168,static_cast<std::uint8_t>(wifi?72:50),2};
            require(!lan.raw && req->flags==(wifi?CALC_TCP_OPEN_WIFI_ONLY:CALC_TCP_OPEN_ETHERNET_ONLY) &&
                std::equal(target.begin(),target.end(),req->ipv4_address),"TCP stays on chosen Ethernet subnet");
            lan.ports.push_back(req->port);*out=1;return CALC_OK;
        };
        tcp.status=[](void* c,CalcTcpStreamHandle,CalcTcpStreamStatus* s)->CalcResult {
            s->state=static_cast<Lan*>(c)->refuse?CALC_TCP_STREAM_FAILED:CALC_TCP_STREAM_CONNECTED;
            return CALC_OK;
        };
        tcp.close=[](void* c,CalcTcpStreamHandle)->CalcResult { ++static_cast<Lan*>(c)->closed;return CALC_OK; };
        tcp.read=[](void*,CalcTcpStreamHandle,void*,size_t,size_t*)->CalcResult { return CALC_ERROR_UNSUPPORTED; };
        tcp.write=[](void*,CalcTcpStreamHandle,const void*,size_t,size_t*)->CalcResult { require(false,"no application payload");return CALC_ERROR_UNSUPPORTED; };
    }
    void attach(Harness& h) { h.configure_api=[this](CalcApi& api){
        api.capabilities|=CALC_CAPABILITY_UDP|CALC_CAPABILITY_TCP_STREAM;api.udp=&udp;api.tcp_stream=&tcp;
    }; }
};
}
int main() {
    {
        Harness h;Lan lan;lan.attach(h);lan.use_bootp=true;
        h.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_2),{},{}};
        h.run();require(lan.bootp && lan.ports.empty() && !lan.raw && !lan.listener,"unaddressed device opens without TCP or assignment");
        require(h.frames[1].clears==1 && h.frames.back().rectangles.empty(),"details page opened and became idle");
    }
    for (bool wifi : {false,true}) {
        Harness h;Lan lan;lan.attach(h);
        if (wifi) {
            h.events={key(CALC_KEY_FUNCTION_3),key(CALC_KEY_DOWN),key(CALC_KEY_CONFIRM)};
            h.events.insert(h.events.end(),44,{});
        }
        h.events.push_back(key(CALC_KEY_FUNCTION_2));h.type("64000");h.events.push_back(key(CALC_KEY_TAB));
        h.events.push_back(key(CALC_KEY_CONFIRM));
        h.events.insert(h.events.end(),5,{});h.events.push_back(key(CALC_KEY_CONFIRM));h.events.insert(h.events.end(),20,{});
        h.events.push_back(key(CALC_KEY_FUNCTION_2));h.events.push_back(key(CALC_KEY_TAB));h.events.push_back(key(CALC_KEY_TAB));
        h.events.push_back(key(CALC_KEY_CONFIRM));h.events.insert(h.events.end(),4,{});h.events.push_back(key(CALC_KEY_BACK));
        h.run();
        require(lan.wifi_started==static_cast<unsigned>(wifi),"only selected Wi-Fi holds radio");
        require(lan.ports==std::vector<unsigned>{64000,22,80,443,445,502,631,9100,64000,1,2,3},"subnet search, service details, port range and cancellation stay scoped");
        require(lan.closed==lan.ports.size() && !lan.raw && !lan.listener,"release all resources on exit");
    }
    {
        Harness h;Lan lan;lan.attach(h);lan.refuse=true;
        h.events={key(CALC_KEY_FUNCTION_2)};h.type("445");
        h.events.push_back(key(CALC_KEY_TAB));h.events.push_back(key(CALC_KEY_CONFIRM));
        h.events.insert(h.events.end(),4,{});h.events.push_back(key(CALC_KEY_CONFIRM));h.events.insert(h.events.end(),4,{});
        h.run();
        require(lan.ports==std::vector<unsigned>{445} && lan.closed==1,"a failed handshake produces no selectable match");
    }
    return 0;
}
