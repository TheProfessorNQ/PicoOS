#include <calc/dhcp_client.hpp>
#include "w5500_test_chip.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace calc::network;
namespace {
void require(bool value,const char* message){if(!value){std::cerr<<message<<'\n';std::exit(1);}}
struct Wire {
    std::vector<std::uint8_t> sent,reply;
    Ipv4 destination{};
    unsigned sends{};
    CalcResult send_result{CALC_OK};
    DhcpTransport transport(){return {this,
        [](void* c,const Ipv4& a,std::span<const std::uint8_t> b)->CalcResult{
            auto& self=*static_cast<Wire*>(c);if(self.send_result!=CALC_OK)return self.send_result;
            self.sent.assign(b.begin(),b.end());self.destination=a;++self.sends;return CALC_OK;},
        [](void* c,std::span<std::uint8_t> b,std::size_t& n)->CalcResult{
            auto& self=*static_cast<Wire*>(c);n=self.reply.size();if(!n)return CALC_ERROR_WOULD_BLOCK;
            if(n>b.size())return CALC_ERROR_NO_SPACE;std::copy(self.reply.begin(),self.reply.end(),b.begin());self.reply.clear();return CALC_OK;}};}
    void respond(std::uint8_t type,Ipv4 server={192,168,2,1}){
        reply=sent;reply.resize(240);reply[0]=2;
        const Ipv4 ip{192,168,2,99};std::copy(ip.begin(),ip.end(),reply.begin()+16);
        auto option=[&](std::uint8_t code,std::initializer_list<std::uint8_t> v){reply.push_back(code);reply.push_back(static_cast<std::uint8_t>(v.size()));reply.insert(reply.end(),v.begin(),v.end());};
        option(53,{type});option(54,{server[0],server[1],server[2],server[3]});
        option(1,{255,255,255,0});option(3,{192,168,2,1});option(6,{192,168,2,1});
        option(51,{0,0,0,8});reply.push_back(255);
    }
};
}
int main(){
    const std::array<std::uint8_t,6> mac{2,3,4,5,6,7};
    {
        Wire delayed;DhcpClient lease(delayed.transport());lease.start(mac,7,0);
        require(lease.poll(1000)==CALC_OK,"delayed-ACK discover");
        delayed.respond(2);require(lease.poll(1100)==CALC_OK,"delayed-ACK request");
        delayed.respond(5);require(lease.poll(3100)==CALC_OK && lease.leased(),"delayed ACK accepted");
        auto observed=lease.status(3100);
        require(observed.active && observed.lease_seconds==8 && observed.remaining_seconds==6 &&
            observed.renew_in_seconds==2 && observed.renewals==0,"lease view uses actual deadlines; initial ACK is not renewal");
        require(lease.status(3101).remaining_seconds==6 && lease.status(4100).remaining_seconds==5,
            "remaining seconds round upward without mutating the lease");
        require(lease.poll(5100)==CALC_OK && lease.state()==DhcpClient::State::renewing,
            "T1 starts at request transmission, not delayed ACK arrival");
        delayed.respond(5);require(lease.poll(6100)==CALC_OK && lease.leased(),"delayed renewal ACK accepted");
        require(lease.status(6100).renewals==1 && lease.status(6100).remaining_seconds==7,
            "confirmed renewal increments once and refreshes deadline");
        delayed.respond(5);require(lease.poll(6200)==CALC_OK && lease.status(6200).renewals==1,
            "duplicate ACK does not count a second renewal");
        require(lease.poll(9100)==CALC_OK && lease.state()==DhcpClient::State::renewing,
            "renewal deadline also uses request transmission time");
        require(lease.poll(13100)==CALC_OK && !lease.leased(),
            "delayed replies cannot extend address use past granted lease");
        require(!lease.status(13100).active && lease.status(13100).remaining_seconds==0,
            "expired snapshot has no stale countdown");
        lease.stop();require(lease.status(14000).renewals==0 && !lease.status(14000).active,"stop clears session statistics");
    }
    {
        Wire busy;DhcpClient lease(busy.transport());lease.start(mac,7,0);
        require(lease.poll(1000)==CALC_OK,"backpressured discover");
        busy.respond(2);busy.send_result=CALC_ERROR_WOULD_BLOCK;
        require(lease.poll(1100)==CALC_OK,"request send waits for transport");
        busy.respond(5);require(lease.poll(1200)==CALC_OK && !lease.leased(),"ACK before request submission rejected");
        busy.send_result=CALC_OK;require(lease.poll(3100)==CALC_OK,"request eventually submitted");
        busy.respond(5);require(lease.poll(3200)==CALC_OK && lease.leased(),"ACK after successful submission");
        require(lease.poll(7000)==CALC_OK && lease.state()==DhcpClient::State::bound,"blocked sends do not start lease clock");
        require(lease.poll(10100)==CALC_OK && lease.state()==DhcpClient::State::rebinding,"late poll skips directly to rebinding");
        require(busy.sent[7]==9 && busy.sent[8]==0 && busy.sent[9]==0,
            "skipped T1 still creates new xid and resets elapsed-request seconds");
    }
    {
        Wire retry;DhcpClient lease(retry.transport());lease.start(mac,7,0);
        require(lease.poll(1000)==CALC_OK,"retry discover");
        retry.respond(2);require(lease.poll(1100)==CALC_OK,"first request");
        require(lease.poll(5200)==CALC_OK && retry.sends==3,"request retransmitted");
        retry.respond(5);require(lease.poll(9200)==CALC_OK && !lease.leased(),
            "expired delayed ACK cannot use retransmission time to revive lease");
    }
    Wire wire;DhcpClient client(wire.transport());client.start(mac,1234,0);
    require(client.poll(1000)==CALC_OK && wire.sends==1 && wire.sent[242]==1 && wire.sent.size()>=300,"discover broadcast");
    require(wire.destination==Ipv4{255,255,255,255},"discover destination");
    wire.respond(2);wire.reply[4]^=1;require(client.poll(1050)==CALC_OK && client.state()==DhcpClient::State::selecting,"foreign transaction ignored");
    wire.respond(2);wire.reply.pop_back();require(client.poll(1060)==CALC_OK && client.state()==DhcpClient::State::selecting,"truncated options ignored");
    wire.respond(2);require(client.poll(1100)==CALC_OK && client.state()==DhcpClient::State::requesting && wire.sent[242]==3,"offer selects and requests");
    wire.respond(5,{192,168,2,2});require(client.poll(1150)==CALC_OK && !client.leased(),"ACK from unselected server ignored");
    wire.respond(5);require(client.poll(1200)==CALC_OK && client.leased() && client.address().address==Ipv4{192,168,2,99},"ACK binds requested IP");
    require(client.address().dns==Ipv4{192,168,2,1},"DNS captured from lease");
    require(client.poll(5200)==CALC_OK && client.state()==DhcpClient::State::renewing && wire.destination==Ipv4{192,168,2,1},"T1 renews by unicast");
    require(std::equal(wire.sent.begin()+12,wire.sent.begin()+16,client.address().address.begin()) && wire.sent[10]==0,"renew ciaddr and unicast flag");
    require(client.poll(8200)==CALC_OK && client.state()==DhcpClient::State::rebinding && wire.destination==Ipv4{255,255,255,255},"T2 rebind broadcasts");
    require(client.poll(9200)==CALC_OK && !client.leased() && client.address().address==Ipv4{},"expiry revokes address even without server");
    require(client.poll(10200)==CALC_OK,"new discover after expiry");
    wire.respond(2);require(client.poll(10300)==CALC_OK,"second offer");
    wire.respond(6);require(client.poll(10400)==CALC_OK && !client.leased() && client.state()==DhcpClient::State::selecting,"NAK restarts acquisition");
    // Actual W5500 UDP framing and ring wrap, independently of the DHCP parser.
    calc::test::FakeW5500 chip;w5500::Device device(chip.transport());
    require(device.prepare_dhcp(mac)==CALC_OK,"W5500 opens DHCP socket");
    require(chip.block(1)[0x1e]==8 && chip.block(29)[0x1e]==2,"DHCP has separate socket memory");
    require(device.send_dhcp({255,255,255,255},wire.sent)==CALC_OK,"UDP request submitted");
    chip.supply_dhcp(wire.sent,2044);std::array<std::uint8_t,576> received{};std::size_t n{};
    require(device.receive_dhcp(received,n)==CALC_OK && n==wire.sent.size() &&
        std::equal(wire.sent.begin(),wire.sent.end(),received.begin()),"UDP metadata and payload cross RX wrap intact");
    require(device.receive_dhcp(received,n)==CALC_ERROR_WOULD_BLOCK && n==0,"UDP packet consumed exactly once");
    std::vector<std::uint8_t> oversized(700,42);chip.supply_dhcp(oversized);
    require(device.receive_dhcp(received,n)==CALC_ERROR_WOULD_BLOCK && n==0,"oversize datagram safely discarded");
    require(device.open_udp(6,67)==CALC_OK,"app BOOTP listener can coexist with OS DHCP client");
    const CalcUdpEndpoint broadcast{{255,255,255,255},68,0};
    require(device.send_udp(6,broadcast,wire.sent)==CALC_OK && device.send_dhcp({255,255,255,255},wire.sent)==CALC_OK,"independent app and OS UDP sends");
    chip.supply_udp(wire.sent);chip.supply_dhcp(wire.sent);CalcUdpEndpoint from{};
    require(device.receive_udp(6,from,received,n)==CALC_OK && from.port==68,"app UDP receives its own source port");
    require(device.receive_dhcp(received,n)==CALC_OK && n==wire.sent.size(),"app receive leaves DHCP receive untouched");
    std::cout<<"DHCP acquisition, server validation, renewal, rebinding, expiry, NAK and UDP rings passed\n";
}
