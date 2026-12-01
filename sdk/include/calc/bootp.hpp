#pragma once
#include <calc/api.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace bootp {
using Ip=std::array<std::uint8_t,4>;
using Mac=std::array<std::uint8_t,6>;
struct Request {
    std::array<std::uint8_t,44> header{};
    Mac mac{};Ip requested{},server{};
    std::array<std::uint8_t,64> client_id{};
    std::uint8_t type{},client_id_size{};
    bool has_requested{},has_server{};
};
struct Assignment { Ip ip{},mask{},gateway{},dns{}; };
inline bool parse_ip(std::string_view s,Ip& ip){
    Ip value{};std::size_t p=0;
    for(unsigned i=0;i<4;++i){
        unsigned v=0,digits=0;
        while(p<s.size() && s[p]>='0' && s[p]<='9'){
            v=v*10+static_cast<unsigned>(s[p++]-'0');if(++digits>3 || v>255)return false;
        }
        if(!digits)return false;
        value[i]=static_cast<std::uint8_t>(v);
        if(i<3 && (p==s.size() || s[p++]!='.'))return false;
    }
    if(p!=s.size())return false;
    ip=value;return true;
}
inline std::uint32_t number(const Ip& ip){return (std::uint32_t(ip[0])<<24)|(std::uint32_t(ip[1])<<16)|(std::uint32_t(ip[2])<<8)|ip[3];}
inline bool unicast(const Ip& ip){return ip[0]>0 && ip[0]<224 && ip[0]!=127 && number(ip)!=0xffffffffu;}
inline bool valid(const Assignment& a,const Ip& server){
    const auto mask=number(a.mask),host=~mask,ip=number(a.ip);
    if(!unicast(a.ip) || a.ip==server || !mask || host<3 || (host&(host+1)) || !(ip&host) || (ip&host)==host)return false;
    if((ip&mask)!=(number(server)&mask))return false;
    if(a.gateway!=Ip{} && (!unicast(a.gateway) || (number(a.gateway)&mask)!=(ip&mask) ||
       !(number(a.gateway)&host) || (number(a.gateway)&host)==host || a.gateway==a.ip))return false;
    return a.dns==Ip{} || unicast(a.dns);
}
inline bool parse(std::span<const std::uint8_t> b,Request& out,
                  std::span<char> hostname={}){
    if(!hostname.empty()) hostname.front()=0;
    if(b.size()<236 || b.size()>CALC_UDP_MAX_DATAGRAM || b[0]!=1 || b[1]!=1 || b[2]!=6 || b[3]!=0)return false;
    // Direct local commissioning only, never serve a relay or multicast MAC.
    if((b[28]&1) || std::all_of(b.begin()+28,b.begin()+34,[](auto v){return v==0;}) ||
        std::any_of(b.begin()+24,b.begin()+28,[](auto v){return v!=0;}))return false;
    Request r{};std::copy_n(b.begin(),44,r.header.begin());std::copy_n(b.begin()+28,6,r.mac.begin());
    constexpr std::array<std::uint8_t,4> cookie{99,130,83,99};
    if(b.size()==236 || (b.size()>=240 && !std::equal(cookie.begin(),cookie.end(),b.begin()+236))){out=r;return true;}
    if(b.size()<240)return false;
    bool type_seen=false,ended=false;
    for(std::size_t p=240;p<b.size();){
        const auto code=b[p++];if(code==255){ended=true;break;}if(code==0)continue;
        if(p>=b.size())return false;
        const auto n=b[p++];if(n>b.size()-p)return false;
        if(code==12 && n && n<hostname.size() &&
           std::all_of(b.begin()+p,b.begin()+p+n,[](auto c){return c>=33 && c<=126;})){
            std::copy_n(b.begin()+p,n,hostname.begin());hostname[n]=0;
        }
        if(code==53){if(type_seen || n!=1)return false;type_seen=true;r.type=b[p];}
        if(code==50){if(r.has_requested || n!=4)return false;r.has_requested=true;std::copy_n(b.begin()+p,4,r.requested.begin());}
        if(code==54){if(r.has_server || n!=4)return false;r.has_server=true;std::copy_n(b.begin()+p,4,r.server.begin());}
        if(code==61){if(r.client_id_size || n<2 || n>64)return false;r.client_id_size=n;std::copy_n(b.begin()+p,n,r.client_id.begin());}
        if(code==52)return false; // Do not silently overlook overloaded routing/options.
        p+=n;
    }
    if(!ended || (type_seen && r.type!=1 && r.type!=3 && r.type!=4 && r.type!=7))return false;
    out=r;return true;
}
inline std::size_t reply(const Request& r,const Assignment& a,const Ip& server,std::span<std::uint8_t> out){
    if(out.size()<576 || !valid(a,server) || r.type==4 || r.type==7)return 0;
    if(r.has_server && r.server!=server)return 0;
    if(r.type==3){
        Ip client{};std::copy_n(r.header.begin()+12,4,client.begin());
        if((r.has_requested?r.requested:client)!=a.ip)return 0;
    }
    std::fill(out.begin(),out.end(),std::uint8_t{0});std::copy(r.header.begin(),r.header.end(),out.begin());out[0]=2;
    std::copy(a.ip.begin(),a.ip.end(),out.begin()+16);std::copy(server.begin(),server.end(),out.begin()+20);
    out[236]=99;out[237]=130;out[238]=83;out[239]=99;std::size_t p=240;
    const auto option=[&](std::uint8_t code,std::span<const std::uint8_t> bytes){out[p++]=code;out[p++]=static_cast<std::uint8_t>(bytes.size());for(auto v:bytes)out[p++]=v;};
    if(r.type){
        const std::array<std::uint8_t,1> type{static_cast<std::uint8_t>(r.type==1?2:5)};
        option(53,type);option(54,server);
        constexpr Ip lease{0,0,14,16};option(51,lease); // One-hour session lease, not a durable reservation.
        if(r.client_id_size)option(61,{r.client_id.data(),r.client_id_size});
    }
    option(1,a.mask);if(a.gateway!=Ip{})option(3,a.gateway);if(a.dns!=Ip{})option(6,a.dns);
    out[p++]=255;return std::max<std::size_t>(300,p);
}
}
