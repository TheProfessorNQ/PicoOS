#include "app_ui_harness.hpp"
#include "../../apps/network-scanner/src/profile.hpp"
#include "../../apps/network-scanner/src/service_browse.hpp"
#include <array>
#include <fstream>
#include <iterator>

namespace {
struct Lan {
    bool listener{},raw{},bootp{},neighbor{},use_bootp{},refuse{};
    unsigned closed{},interface_id{},wifi_started{},wifi_queries{};
    bool unordered{};
    unsigned reads{},emitted{},opened_address{};
    std::vector<unsigned> ports;
    bool advertise{};
    unsigned sent{},replies{};
    std::vector<std::uint8_t> question;
    CalcUdpApi udp{};
    CalcTcpStreamApi tcp{};
    Lan() {
        udp.struct_size=sizeof(udp); udp.context=this;
        udp.query=[](void* c,unsigned id,CalcUdpInterface* out)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);
            *out={sizeof(*out),id,1,1,{192,168,50,1},{255,255,255,252},{},{2,0,0,0,0,1},0};
            if(lan.unordered) out->mask[3]=0;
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
        udp.send=[](void* c,CalcUdpHandle,const CalcUdpEndpoint* dst,const void* data,unsigned size)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);
            constexpr std::array<unsigned char,4> group{224,0,0,251};
            require(lan.advertise && dst->port==5353 && std::equal(group.begin(),group.end(),dst->address),
                    "only sends local DNS-SD questions");
            if(lan.sent++==0) {
                const auto* p=static_cast<const std::uint8_t*>(data);
                lan.question.assign(p,p+size);
                require(size==33 && p[12]==4 && std::memcmp(p+13,"_ipp",4)==0 && p[size-3]==12,
                        "first question browses IPP PTR records");
            }
            return CALC_OK;
        };
        udp.receive=[](void* c,CalcUdpHandle,CalcUdpEndpoint* from,void* dst,unsigned,unsigned* size)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);
            if(lan.advertise && lan.sent && lan.replies<3) {
                // PTR/SRV name compression, then an A in a separate datagram.
                // The responder is a proxy. Its address must never get the printer role.
                auto pkt=lan.question;pkt[2]=0x84;pkt[7]=1;
                const auto subnet=static_cast<std::uint8_t>(lan.interface_id==CALC_NETWORK_INTERFACE_WIFI?72:50);
                if(lan.replies++==0) {
                    pkt.insert(pkt.end(),{0xc0,12,0,12,0,1,0,0,0,120,0,12,9,'S','h','o','p',' ','P','r','t','r',0xc0,12});
                    pkt[11]=1;
                    pkt.insert(pkt.end(),{0xc0,45,0,33,0,1,0,0,0,120,0,17,0,0,0,0,2,119,
                                         3,'p','r','n',5,'l','o','c','a','l',0});
                } else pkt.insert(pkt.end(),{3,'p','r','n',5,'l','o','c','a','l',0,
                                             0,1,0,1,0,0,0,120,0,4,192,168,subnet,2});
                std::memcpy(dst,pkt.data(),pkt.size());*size=static_cast<unsigned>(pkt.size());
                *from={{192,168,subnet,3},5353,0};return CALC_OK;
            }
            if (!lan.use_bootp || lan.bootp) return CALC_ERROR_WOULD_BLOCK;
            lan.bootp=true; auto* p=static_cast<unsigned char*>(dst); std::memset(p,0,236);
            p[0]=1;p[1]=1;p[2]=6;p[28]=2;p[33]=9; *size=236;from->port=68;return CALC_OK;
        };
        udp.neighbor=[](void* c,CalcUdpHandle,unsigned op,std::uint8_t* ip,std::uint8_t* mac)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);
            if(op==CALC_NEIGHBOR_ENABLE_MDNS) return lan.advertise?CALC_OK:CALC_ERROR_UNSUPPORTED;
            if (op==CALC_NEIGHBOR_START || op==CALC_NEIGHBOR_STOP) { lan.raw=op==CALC_NEIGHBOR_START; return CALC_OK; }
            require(lan.raw,"ARP owns socket");
            if (op==CALC_NEIGHBOR_REQUEST) { require(lan.unordered || ip[3]==2,"ARP only eligible host in /30"); return CALC_OK; }
            if(lan.unordered) {
                constexpr std::array<std::uint8_t,4> order{91,56,65,3};
                if(lan.emitted==order.size() || (++lan.reads%2)==0) return CALC_ERROR_WOULD_BLOCK;
                ip[0]=192;ip[1]=168;ip[2]=50;ip[3]=order[lan.emitted++];mac[0]=2;mac[5]=ip[3];return CALC_OK;
            }
            if (lan.neighbor || lan.use_bootp) return CALC_ERROR_WOULD_BLOCK;
            lan.neighbor=true; const std::array<std::uint8_t,4> peer{192,168,static_cast<std::uint8_t>(lan.interface_id==CALC_NETWORK_INTERFACE_WIFI?72:50),2};
            std::copy(peer.begin(),peer.end(),ip);
            mac[0]=2;mac[5]=2;return CALC_OK;
        };
        udp.close=[](void* c,CalcUdpHandle)->CalcResult { static_cast<Lan*>(c)->listener=false; return CALC_OK; };
        tcp.struct_size=sizeof(tcp);tcp.context=this;
        tcp.open=[](void* c,const CalcTcpStreamOpenRequest* req,CalcTcpStreamHandle* out)->CalcResult {
            auto& lan=*static_cast<Lan*>(c);const bool wifi=lan.interface_id==CALC_NETWORK_INTERFACE_WIFI;
            lan.opened_address=req->ipv4_address[3];
            const std::array<std::uint8_t,4> target{192,168,static_cast<std::uint8_t>(wifi?72:50),2};
            require(!lan.raw && req->flags==(wifi?CALC_TCP_OPEN_WIFI_ONLY:CALC_TCP_OPEN_ETHERNET_ONLY) &&
                (lan.unordered || std::equal(target.begin(),target.end(),req->ipv4_address)),"TCP stays on chosen Ethernet subnet");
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
int main(int argc,char** argv) {
    if(argc>1) {
        // Replay saved RFC 6762 legacy replies with transaction ID 1.
        scanner::ServiceBrowser browse;browse.reset(1);
        calc::network_discovery::Inventory seen{};
        for(int i=1;i<argc;++i) {
            std::ifstream input(argv[i],std::ios::binary);
            require(input.good(),"open captured DNS reply");
            std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>{input},{});
            browse.receive(bytes,[&](const calc::network_discovery::Observation& o) {
                std::size_t device{},service{};require(seen.observe(o,device,service)==CALC_OK,"retain observed service");
            });
        }
        for(std::size_t i=0;i<seen.count();++i) {
            const auto& device=*seen.device(i);
            std::cout<<scanner::display_name(device)<<" | "<<scanner::classify(device,false,{}).role<<'\n';
        }
        require(seen.count()!=0,"resolve at least one captured advertisement");
        return 0;
    }
    for(bool wifi:{false,true}) {
        Harness h;Lan lan;lan.advertise=true;lan.unordered=true;lan.attach(h);
        bool rendered=false;
        h.observe_drawn_text=[&](std::string_view line) {
            if(line.find(wifi?"192.168.72.2  Printer  Shop Prtr":"192.168.50.2  Printer  Shop Prtr")!=line.npos) rendered=true;
        };
        if(wifi) h.events.push_back(key(CALC_KEY_DOWN));
        h.events.push_back(key(CALC_KEY_CONFIRM));h.events.insert(h.events.end(),60,{});
        h.run();
        require(lan.replies==3 && rendered && lan.ports.empty(),"advertised printer named and typed on the list before TCP checks");
    }
    for(const bool navigation:{false,true}) {
        Harness h;Lan lan;lan.attach(h);lan.unordered=true;
        // Replies arrive one per poll: .91, .56, .65, then .3.
        h.events={key(CALC_KEY_CONFIRM),{},{},navigation?key(CALC_KEY_DOWN):CalcInputEvent{},key(CALC_KEY_CONFIRM),{}};
        h.run();
        require(lan.opened_address==(navigation?65U:3U),"numeric first row and stable selected device after late .3 reply");
    }
    {
        Harness h;Lan lan;lan.attach(h);
        h.events={{},key(CALC_KEY_DOWN),key(CALC_KEY_BACK)};
        h.run();
        require(!lan.interface_id && !lan.listener && !lan.wifi_started,"startup picker can exit without opening either interface");
    }
    {
        namespace ns=calc::network_discovery;
        ns::Device device{};
        auto check=[&](std::string_view hostname,scanner::Icon icon) {
            device.hostname={};std::copy(hostname.begin(),hostname.end(),device.hostname.begin());
            require(scanner::classify(device,false,{}).icon==icon,"hostname role");
        };
        check("SHOP-LAPTOP",scanner::Icon::computer);check("PHIL-iPhone",scanner::Icon::phone);
        check("Desk-bulb",scanner::Icon::light);check("flights",scanner::Icon::unknown);
        check("nas.local",scanner::Icon::storage);check("printer",scanner::Icon::printer);
        require(scanner::classify(device,true,{}).icon==scanner::Icon::gateway,"configured gateway precedence");
        check("",scanner::Icon::unknown);device.boot_request_seen=true;
        require(scanner::classify(device,false,{}).icon==scanner::Icon::client,"unaddressed BOOTP evidence");
    }
    {
        Harness h;Lan lan;lan.attach(h);lan.use_bootp=true;
        h.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_4)};
        h.type("Grinder Keyence");h.events.push_back(key(CALC_KEY_CONFIRM));
        h.run();
        require(h.files.contains("device-labels.bin") &&
                h.files.at("device-labels.bin").find("Grinder Keyence")!=std::string::npos,"save a label without IPv4");
        const auto& pixels=h.frames.back().pixels;
        require(pixels[(5+6)*320+286+8]==CALC_COLOR_RGB(255,147,48) &&
                pixels[(5+2)*320+286+4]==CALC_COLOR_RGB(118,209,229),
                "expanded BOOTP profile draws the equipment icon at its screen coordinates");
        Harness reopened;Lan same;same.attach(reopened);same.use_bootp=true;reopened.files=h.files;
        reopened.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_4)};
        reopened.events.push_back(key(CALC_KEY_BACKSPACE));reopened.events.push_back(key(CALC_KEY_CONFIRM));
        reopened.run();
        require(reopened.files.at("device-labels.bin").find("Grinder Keyenc")!=std::string::npos &&
                reopened.files.at("device-labels.bin").find("Grinder Keyence")==std::string::npos,"label survives relaunch and edits");
    }
    {
        Harness h;Lan lan;lan.attach(h);lan.use_bootp=true;
        h.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_2),{},{}};
        h.run();require(lan.bootp && lan.ports.empty() && !lan.raw && !lan.listener,"unaddressed device opens without TCP or assignment");
        require(h.frames[2].clears==1 && h.frames.back().rectangles.empty(),"details page opened and became idle");
    }
    for (bool wifi : {false,true}) {
        Harness h;Lan lan;lan.attach(h);
        if (wifi) {
            h.events={key(CALC_KEY_DOWN),key(CALC_KEY_CONFIRM)};
            h.events.insert(h.events.end(),44,{});
        } else h.events={key(CALC_KEY_CONFIRM)};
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
        h.events={key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_2)};h.type("445");
        h.events.push_back(key(CALC_KEY_TAB));h.events.push_back(key(CALC_KEY_CONFIRM));
        h.events.insert(h.events.end(),4,{});h.events.push_back(key(CALC_KEY_CONFIRM));h.events.insert(h.events.end(),4,{});
        h.run();
        require(lan.ports==std::vector<unsigned>{445} && lan.closed==1,"a failed handshake produces no selectable match");
    }
    return 0;
}
