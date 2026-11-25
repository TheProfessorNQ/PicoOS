#include <calc/ip_settings.hpp>
#include <cstdio>

namespace calc::network {
bool parse_ipv4(std::string_view text, Ipv4& output) {
    Ipv4 next{};std::size_t at=0;
    for(std::size_t part=0;part<4;++part){
        const auto begin=at;unsigned n=0;
        while(at<text.size() && text[at]>='0' && text[at]<='9'){
            n=n*10U+static_cast<unsigned>(text[at++]-'0');
            if(n>255 || at-begin>3)return false;
        }
        if(at==begin || (at-begin>1 && text[begin]=='0'))return false;
        next[part]=static_cast<std::uint8_t>(n);
        if(part<3){if(at>=text.size() || text[at++]!='.')return false;}
        else if(at!=text.size())return false;
    }
    output=next;return true;
}
std::array<char,16> ipv4_text(const Ipv4& a){
    std::array<char,16> out{};
    std::snprintf(out.data(),out.size(),"%u.%u.%u.%u",a[0],a[1],a[2],a[3]);return out;
}
bool unicast_ipv4(const Ipv4& a){return a[0]!=0 && a[0]!=127 && a[0]<224;}
const char* validate_ip(const IpSettings& s){
    if(s.dhcp)return nullptr;
    if(!unicast_ipv4(s.address))return "ENTER A UNICAST IP ADDRESS";
    std::uint32_t mask=0,ip=0,gw=0;
    for(std::size_t i=0;i<4;++i){mask=(mask<<8)|s.mask[i];ip=(ip<<8)|s.address[i];gw=(gw<<8)|s.gateway[i];}
    const auto inverse=~mask;
    if(mask==0 || inverse<3 || (inverse&(inverse+1U))!=0)return "SUBNET MASK MUST BE /1 THROUGH /30";
    if((ip&inverse)==0 || (ip&inverse)==inverse)return "IP IS A NETWORK/BROADCAST ADDRESS";
    if(gw && (!unicast_ipv4(s.gateway) || (gw&mask)!=(ip&mask) ||
        (gw&inverse)==0 || (gw&inverse)==inverse || gw==ip))return "GATEWAY MUST BE ANOTHER HOST ON SUBNET";
    if(s.dns!=Ipv4{} && !unicast_ipv4(s.dns))return "ENTER A VALID DNS SERVER OR 0.0.0.0";
    return nullptr;
}
}
