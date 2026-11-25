#include "aligned_w5500_test_wire.hpp"
#include "app/w5500_backend.hpp"
#include <pico/stdlib.h>
#include "app/ethernet_settings.hpp"
#include "../../apps/bootp-assign/src/protocol.hpp"

using calc::test::Wire;
using calc::test::require;
using calc::network::Ipv4;
namespace calc::app {
CalcResult save_wired_configuration(const network::IpSettings&, const char*) { return CALC_ERROR_UNSUPPORTED; }
WiredSettingsLoadResult load_wired_configuration(network::w5500::NetworkConfiguration&, const char*, network::IpSettings*) {
    return {WiredSettingsLoadStatus::missing,{}};
}
}
namespace {
// The real backend, DHCP parser, UDP ring and PIO SPI HAL run together. Only
// the clock and chip wires are replaced; no live network/device is touched.
struct Server {
    Wire& wire;
    calc::app::W5500Backend& backend;
    std::uint16_t tx_pointer{};
    std::vector<std::uint8_t> request;
    void poll(std::uint64_t ms) { expansion_stub::now_us=ms*1000;backend.poll(); }
    void capture() {
        const auto& regs=wire.chip.block(29);
        const auto end=static_cast<std::uint16_t>((unsigned(regs[0x24])<<8)|regs[0x25]);
        const auto size=static_cast<std::uint16_t>(end-tx_pointer);
        require(size>=300 && size<=576,"exactly one DHCP transmission per server step");
        request.resize(size);
        for(std::size_t i=0;i<size;++i)request[i]=wire.chip.block(30)[(tx_pointer+i)&2047];
        tx_pointer=end;
    }
    void reply(std::uint8_t type,Ipv4 ip={192,168,2,99},Ipv4 server={192,168,2,1},Ipv4 dns={192,168,2,1}) {
        auto bytes=request;bytes.resize(240);bytes[0]=2;
        std::copy(ip.begin(),ip.end(),bytes.begin()+16);
        auto option=[&](std::uint8_t code,std::initializer_list<std::uint8_t> v){
            bytes.push_back(code);bytes.push_back(static_cast<std::uint8_t>(v.size()));
            bytes.insert(bytes.end(),v.begin(),v.end());
        };
        option(53,{type});option(54,{server[0],server[1],server[2],server[3]});
        option(1,{255,255,255,0});option(3,{192,168,2,1});
        option(6,{dns[0],dns[1],dns[2],dns[3]});option(51,{0,0,0,8});bytes.push_back(255);
        wire.chip.supply_dhcp(bytes);
    }
    void acquire(std::uint64_t now,Ipv4 ip={192,168,2,99}) {
        poll(now);poll(now+1000);capture();require(request[242]==1,"DHCP discover after startup/loss");
        reply(2,ip);poll(now+1100);capture();require(request[242]==3,"DHCP offer produces request");
        reply(5,ip);poll(now+1200);
        require(backend.available() && backend.address().address==ip,"ACK applies address and admits foreground network");
        require(std::equal(ip.begin(),ip.end(),wire.chip.block(0).begin()+15),"chip source IP agrees with published address");
    }
};
}
int main() {
    using namespace calc;
    Wire wire;Wire::instance=&wire;
    expansion_stub::gpio_written=Wire::select;expansion_stub::spi_byte=Wire::byte;
    expansion_stub::allow_pio=true;expansion_stub::complete_burst=true;expansion_stub::stream_loopback=true;
    auto& bus=hal::expansion_bus();
    require(bus.configure(expansion::Profile::aligned_memory_w5500)==CALC_OK &&
        bus.acquire(expansion::Client::memory,wire.memory)==CALC_OK,"host-only aligned profile");
    wire.check_operation=true;
    hal::AlignedW5500Spi spi;app::W5500Backend backend(spi);
    require(backend.initialize_dhcp({2,0x50,0xc2,0,0,1})==CALC_OK && !backend.available(),"DHCP starts unconfigured");
    Server server{wire,backend};server.acquire(1000);
    require(backend.lease_status().active && backend.lease_status().renewals==0,"backend exposes initial lease without a renewal");
    const auto* tcp=backend.api();const auto* udp=backend.udp_api();
    CalcTcpStreamOpenRequest open{sizeof(open),0,{192,168,2,58},22,0,1000};
    CalcTcpStreamHandle stream{};CalcUdpHandle datagram{};
    auto connect=[&]{
        require(tcp->open(tcp->context,&open,&stream)==CALC_OK,"foreground TCP open");wire.chip.establish();
        require(udp->open(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,67,&datagram)==CALC_OK,"BOOTP UDP alongside DHCP");
    };
    auto connected=[&]{
        CalcTcpStreamStatus status{sizeof(status)};
        require(tcp->status(tcp->context,stream,&status)==CALC_OK && status.state==CALC_TCP_STREAM_CONNECTED,
            "unchanged lease preserves established foreground stream");
        const std::array<std::uint8_t,4> payload{1,2,3,4};
        const CalcUdpEndpoint peer{{255,255,255,255},68,0};
        require(udp->send(udp->context,datagram,&peer,payload.data(),static_cast<std::uint32_t>(payload.size()))==CALC_OK,
            "unchanged lease preserves foreground UDP handle");
    };
    auto revoked=[&]{
        CalcTcpStreamStatus status{sizeof(status)};
        require(tcp->status(tcp->context,stream,&status)==CALC_ERROR_INVALID_ARGUMENT,"old TCP handle revoked");
        require(udp->close(udp->context,datagram)==CALC_ERROR_INVALID_ARGUMENT,"old UDP handle revoked");
        require(wire.chip.block(1)[3]==0 && wire.chip.block(25)[3]==0,"TCP and app UDP sockets closed");
    };
    auto no_address=[&]{
        require(!backend.available() && backend.address().address==Ipv4{},"no endpoint with expired/lost lease");
        require(std::all_of(wire.chip.block(0).begin()+15,wire.chip.block(0).begin()+19,[](auto b){return b==0;}),
            "chip source IP cleared before further traffic");
        require(wire.chip.block(29)[3]==0x22,"DHCP socket survives foreground revocation");
        revoked();
    };
    connect();connected();
    server.poll(6100);server.capture();
    server.reply(5);server.poll(6200);connected(); // ordinary renewal
    require(backend.lease_status().renewals==1,"backend exposes confirmed renewal");
    server.poll(10100);server.capture();
    server.reply(5,{192,168,2,99},{192,168,2,1},{192,168,2,2});server.poll(10200);connected();
    require(backend.address().dns==Ipv4{192,168,2,2},"DNS-only renewal updates without resetting apps");
    server.poll(14100);server.capture(); // unanswered renewal
    server.poll(17100);server.capture(); // rebinding
    server.reply(5,{192,168,2,99},{192,168,2,3});server.poll(17200);connected();
    require(backend.lease_status().renewals==3,"rebind ACK also counts as successful lease extension");
    server.poll(18100);server.capture(); // next T1, based on first renewal request
    server.reply(5,{192,168,2,100},{192,168,2,3});server.poll(18200);
    require(backend.available() && backend.address().address==Ipv4{192,168,2,100},"new lease address applied");revoked();
    connect();connected();
    server.poll(22100);server.capture();server.reply(6,{},{192,168,2,3});server.poll(22200);no_address();
    server.acquire(23000);connect();connected();
    // Poll skips both renewal points: expiry must clear sockets before Discover.
    server.poll(32100);no_address();
    server.acquire(33000);connect();connected();
    wire.chip.set_link(false);server.poll(34300);no_address();
    require(!backend.lease_status().active && backend.lease_status().renewals==0,"link loss clears live lease display");
    wire.chip.set_link(true);server.acquire(35000);connect();connected();
    require(backend.restore_after_application()==CALC_OK && backend.available(),"app exit keeps DHCP lease");revoked();

    // Exact reported commissioning configuration, applied after a live DHCP
    // session. Run the actual resident backend and PIO transport against chip
    // wires; a router, gateway and DNS server must not be needed to listen.
    constexpr std::string_view isolated_file="mode=static\nipv4=192.168.1.237\nsubnet=255.255.255.0\ngateway=0.0.0.0\ndns=0.0.0.0\n";
    network::w5500::WiredSettings settings{};
    require(network::w5500::parse_wired_settings({isolated_file.data(),isolated_file.size()},settings)==
        network::w5500::WiredSettingsError::none,"saved zero-gateway/DNS static settings parse");
    network::w5500::NetworkConfiguration isolated{};
    const std::array<std::uint8_t,8> identity{0xd3,0x86,0xa3,0x72,0x15,0x4f,0xb6,0xfe};
    require(network::w5500::make_network_configuration(settings,identity,isolated)==CALC_OK,
        "zero gateway admitted into chip configuration");
    require(backend.initialize(isolated,1'000'000U,true)==CALC_OK && backend.available() && !backend.uses_dhcp(),
        "DHCP to static clears DHCP owner and admits isolated Ethernet");
    require(wire.chip.phy_writes==std::vector<std::uint8_t>{0xc0,0x40,0xc0} &&
        backend.diagnostics().test_mode==network::EthernetLinkMode::fixed10_half,
        "static initialization explicitly defaults to10-half");
    require(backend.address().address==Ipv4{192,168,1,237} && backend.address().gateway==Ipv4{} &&
        backend.address().dns==Ipv4{},"published address retains zero optional services");
    const auto registers=wire.chip.block(0);
    require(std::equal(isolated.ipv4_address.begin(),isolated.ipv4_address.end(),registers.begin()+15) &&
        std::equal(isolated.subnet_mask.begin(),isolated.subnet_mask.end(),registers.begin()+5) &&
        std::all_of(registers.begin()+1,registers.begin()+5,[](auto b){return b==0;}),
        "chip source IP/subnet/zero gateway programmed exactly");
    require(wire.chip.block(29)[3]==0 && !backend.lease_status().active,"old DHCP socket and lease stopped");
    const auto writes=wire.common_write_frames, resets=expansion_stub::reset_low_waits;
    CalcUdpInterface info{};info.struct_size=sizeof(info);
    require(udp->query(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,&info)==CALC_OK && info.linked && info.configured,
        "BOOTP admission query succeeds without router or DNS");
    require(udp->open(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,67,&datagram)==CALC_OK,"isolated BOOTP listen opens");
    for(unsigned second=0;second<600;++second){
        expansion_stub::now_us=std::uint64_t(40000+second*1000)*1000;
        backend.poll();
        require(udp->query(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,&info)==CALC_OK && info.linked && info.configured,
            "static query remains configured across old DHCP expiry times");
    }
    std::array<std::uint8_t,300> boot_request{};
    boot_request[0]=1;boot_request[1]=1;boot_request[2]=6;boot_request[28]=2;boot_request[33]=9;
    wire.chip.supply_udp(boot_request);
    std::array<std::uint8_t,576> received{},response{};CalcUdpEndpoint source{};std::uint32_t count{};
    require(udp->receive(udp->context,datagram,&source,received.data(),static_cast<std::uint32_t>(received.size()),&count)==CALC_OK,
        "isolated BOOTP packet reaches the application");
    bootp::Request parsed{};
    require(source.port==68 && bootp::parse(std::span(received).first(count),parsed),"real app parser accepts received BOOTP request");
    const bootp::Assignment assigned{{192,168,1,10},{255,255,255,0},{},{}};
    const auto length=bootp::reply(parsed,assigned,isolated.ipv4_address,response);
    const CalcUdpEndpoint broadcast{{255,255,255,255},68,0};
    require(length>=300 && udp->send(udp->context,datagram,&broadcast,response.data(),static_cast<std::uint32_t>(length))==CALC_OK,
        "BOOTP broadcast reply needs no gateway/DNS");
    require(backend.restore_after_application()==CALC_OK && backend.available(),"BOOTP exit retains isolated configuration");
    require(wire.common_write_frames==writes && expansion_stub::reset_low_waits==resets && wire.chip.block(0)==registers,
        "static polls/BOOTP/exit do not reset chip, change PHY or rewrite network registers");
    wire.chip.set_link(false);
    require(udp->query(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,&info)==CALC_OK && !info.linked && info.configured,
        "actual link loss is separate from retained static address");
    wire.chip.set_link(true);
    require(udp->query(udp->context,CALC_NETWORK_INTERFACE_ETHERNET,&info)==CALC_OK && info.linked && info.configured &&
        wire.common_write_frames==writes && expansion_stub::reset_low_waits==resets,"static link recovery requires no reset or router");
    // Observer must distinguish real carrier loss, read corruption and config
    // loss without repairing or resetting the evidence it is examining.
    wire.chip.inject_common_register(0x2e,0xbf); // hardware-selected mode, 100M full, up
    auto saved_ip=backend.address();bool storage=true;CalcResult initialized=CALC_OK;
    app::WiredSettingsLoadResult loaded{app::WiredSettingsLoadStatus::ready,{}};
    app::EthernetSettings observer(backend,saved_ip,isolated,loaded,initialized,storage,true,nullptr);
    auto status_api=observer.interface();
    auto status=[&]{
        expansion_stub::now_us+=1'000'000;observer.poll();
        std::array<char,32> text{};status_api.status(status_api.context,text.data(),text.size());return std::string(text.data());
    };
    require(status()=="FIX 192.168.1.237","observer reads configured chip");
    auto diagnostic=backend.diagnostics();
    require(diagnostic.sampled && diagnostic.result==CALC_OK && diagnostic.version==4 && diagnostic.phy==0xbf &&
        diagnostic.registers_match && diagnostic.read_errors==0,"read-only chip snapshot decodes registers");
    const auto hard=diagnostic.hard_resets, soft=diagnostic.soft_resets, phy=diagnostic.phy_resets;
    require(hard==2 && soft==2,"both DHCP and static initialization reset requests accounted");
    wire.chip.inject_common_register(0x2e,0xb8);
    require(status()=="NO LINK" && backend.diagnostics().link_changes==1,"carrier loss counted with configuration retained");
    wire.chip.inject_common_register(0x2e,0xbf);
    require(status()=="FIX 192.168.1.237" && backend.diagnostics().link_changes==2,"carrier recovery counted without reset");
    wire.chip.inject_common_register(0x39,0xff);
    require(status()=="CHIP ID ERROR" && backend.diagnostics().read_errors==1,"invalid identity is not a carrier-loss report");
    wire.chip.inject_common_register(0x39,4);wire.chip.inject_common_register(15,0);
    require(status()=="CHIP CONFIG LOST" && backend.diagnostics().register_mismatches==1,"changed chip address detected without rewriting it");
    wire.chip.inject_common_register(15,192);
    require(status()=="FIX 192.168.1.237","valid state becomes visible after external restoration");
    expansion::Ticket occupied{};
    require(bus.begin(wire.memory,occupied)==CALC_OK,"another owner can temporarily occupy the bus");
    require(status()=="BUS BUSY" && backend.diagnostics().read_errors==1,"contention does not count as a failed wire read");
    require(bus.end(occupied)==CALC_OK,"release other owner");
    for(unsigned sample=0;sample<60;++sample)require(status()=="FIX 192.168.1.237","repeated read-only samples stable");
    diagnostic=backend.diagnostics();
    require(diagnostic.hard_resets==hard && diagnostic.soft_resets==soft &&
        wire.common_write_frames==writes && expansion_stub::reset_low_waits==resets,
        "diagnostics never write registers, change PHY or reset chip");
    const auto saved_before=saved_ip;
    require(status_api.test_link_mode(status_api.context,network::EthernetLinkMode::fixed100_half)==CALC_OK,
        "explicit settings action applies fixed100 half");
    require(wire.chip.phy_writes==std::vector<std::uint8_t>{0xd0,0x50,0xd0},
        "100-half selects PHY mode, asserts and releases PHY reset");
    require(saved_ip==saved_before && backend.address()==saved_before && backend.diagnostics().registers_match &&
        backend.diagnostics().test_mode==network::EthernetLinkMode::fixed100_half && backend.diagnostics().phy_resets==phy+1,
        "fixed mode keeps zero-gateway IP and records intentional PHY reset");
    require(status_api.test_link_mode(status_api.context,network::EthernetLinkMode::fixed10_half)==CALC_OK &&
        wire.chip.phy_writes==std::vector<std::uint8_t>{0xc0,0x40,0xc0},"10-half mode has correct PHY reset sequence");
    const auto before_invalid=expansion_stub::reset_low_waits;
    require(status_api.test_link_mode(status_api.context,static_cast<network::EthernetLinkMode>(99))==CALC_ERROR_INVALID_ARGUMENT &&
        expansion_stub::reset_low_waits==before_invalid,"invalid mode never resets module");
    require(status_api.test_link_mode(status_api.context,network::EthernetLinkMode::automatic)==CALC_OK &&
        wire.chip.phy_writes==std::vector<std::uint8_t>{0xf8,0x78,0xf8} && backend.diagnostics().test_mode==network::EthernetLinkMode::automatic &&
        saved_ip==saved_before,"explicit AUTO negotiates all capabilities without saving or changing IP");
    wire.chip.phy_writes.clear();
    require(backend.initialize(isolated)==CALC_OK && backend.diagnostics().test_mode==network::EthernetLinkMode::fixed10_half &&
        wire.chip.phy_writes==std::vector<std::uint8_t>{0xc0,0x40,0xc0},"normal static reinitialization restores10-half after AUTO");
    require(backend.initialize_dhcp(isolated.mac_address)==CALC_OK,"DHCP owner initialized for mode test");
    require(backend.diagnostics().test_mode==network::EthernetLinkMode::fixed10_half &&
        wire.chip.phy_writes==std::vector<std::uint8_t>{0xc0,0x40,0xc0},"DHCP initialization also defaults to10-half");
    require(backend.test_link_mode(network::EthernetLinkMode::fixed100_half)==CALC_OK && backend.uses_dhcp() &&
        !backend.lease_status().active && !backend.available(),"mode change retains DHCP policy but never an old lease");
    require(backend.shutdown()==CALC_OK && !spi.initialized() && bus.release(wire.memory)==CALC_OK,
        "DHCP backend shutdown releases resources");
    std::cout<<"Resident DHCP renewal/DNS/rebind/address change/NAK/expiry/link loss and app cleanup passed\n";
}
