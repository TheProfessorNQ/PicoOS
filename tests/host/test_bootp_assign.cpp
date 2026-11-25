#include "../../apps/bootp-assign/src/protocol.hpp"
#include <cstdlib>
#include <iostream>
void check(bool ok,const char* what){if(!ok){std::cerr<<what<<'\n';std::exit(1);}}
int main(){
    std::array<std::uint8_t,576> packet{},reply{};packet[0]=1;packet[1]=1;packet[2]=6;packet[4]=0x12;packet[7]=0x34;packet[28]=2;packet[33]=7;
    bootp::Request request{};check(bootp::parse({packet.data(),236},request),"legacy BOOTP request");
    const bootp::Ip server{192,168,50,1};const bootp::Assignment assignment{{192,168,50,42},{255,255,255,0},{},{}};
    auto n=bootp::reply(request,assignment,server,reply);
    check(n==300 && reply[0]==2 && reply[4]==0x12 && reply[7]==0x34 && reply[19]==42 && reply[33]==7,"BOOTP reply keeps transaction/MAC");
    packet[236]=99;packet[237]=130;packet[238]=83;packet[239]=99;
    packet[240]=53;packet[241]=1;packet[242]=1;packet[243]=255;
    check(bootp::parse({packet.data(),244},request),"DHCP discover");
    check(bootp::reply(request,assignment,server,reply)==300 && reply[242]==2,"selected discover offers");
    packet[242]=3;packet[243]=50;packet[244]=4;std::copy(assignment.ip.begin(),assignment.ip.end(),packet.begin()+245);packet[249]=255;
    check(bootp::parse({packet.data(),250},request) && bootp::reply(request,assignment,server,reply)==300 && reply[242]==5,"matching request ACK");
    request.requested[3]=43;check(!bootp::reply(request,assignment,server,reply),"wrong requested IP ignored");
    request.requested=assignment.ip;request.has_server=true;request.server={192,168,50,2};
    check(!bootp::reply(request,assignment,server,reply),"other server selection ignored");
    check(!bootp::parse({packet.data(),248},request),"truncated option rejected");
    packet[249]=53;packet[250]=1;packet[251]=1;packet[252]=255;
    check(!bootp::parse({packet.data(),253},request),"duplicate message type rejected");
    packet[249]=255;packet[24]=1;check(!bootp::parse(packet,request),"relay deliberately unsupported");
    packet[24]=0;packet[28]=3;check(!bootp::parse(packet,request),"multicast MAC rejected");
    bootp::Ip parsed{};check(bootp::parse_ip("192.168.50.42",parsed) && parsed==assignment.ip,"IPv4 parser");
    check(!bootp::parse_ip("192.168.50.999",parsed) && !bootp::parse_ip("192.168.50.42garbage",parsed),"invalid IPv4 rejected");
    auto bad=assignment;bad.ip=server;check(!bootp::valid(bad,server),"do not assign own server address");
    bad=assignment;bad.ip[3]=255;check(!bootp::valid(bad,server),"broadcast address rejected");
    bad=assignment;bad.mask={255,0,255,0};check(!bootp::valid(bad,server),"noncontiguous mask rejected");
    std::cout<<"BOOTP/DHCP bounded parser, reply selection and address validation passed\n";
}
