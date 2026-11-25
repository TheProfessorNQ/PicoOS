#include <calc/wifi_profiles.hpp>
#include <calc/sha256.hpp>
#include <algorithm>
#include <cstring>

namespace calc::wifi {
void observe(ScanResults& results, std::string_view ssid, std::int16_t rssi, std::uint8_t security) {
    if(ssid.empty() || ssid.size()>32 || std::any_of(ssid.begin(),ssid.end(),
        [](char c){return static_cast<unsigned char>(c)<32 || c==127;}))return;
    std::size_t at=results.count;
    for(std::size_t i=0;i<results.count;++i)if(text(results.networks[i].ssid)==ssid){
        if(results.networks[i].rssi>=rssi)return;
        at=i;break;
    }
    if(at==maximum_scan_results){
        results.truncated=true;
        if(rssi<=results.networks.back().rssi)return;
        at=maximum_scan_results-1;
    }else if(at==results.count)++results.count;
    auto& ap=results.networks[at];ap={};
    std::copy(ssid.begin(),ssid.end(),ap.ssid.begin());ap.rssi=rssi;ap.security=security;
    std::sort(results.networks.begin(),results.networks.begin()+results.count,
        [](const AccessPoint& a,const AccessPoint& b){return a.rssi!=b.rssi ? a.rssi>b.rssi : text(a.ssid)<text(b.ssid);});
}
std::string_view text(std::span<const char> bytes) {
    const auto end=std::find(bytes.begin(),bytes.end(),'\0');
    return {bytes.data(),static_cast<std::size_t>(end-bytes.begin())};
}
Error validate(const Profile& p) {
    if(network::validate_ip(p.ip))return Error::address;
    const auto ssid=text(p.ssid), password=text(p.password);
    if(ssid.empty() || ssid.size()>32 || std::any_of(ssid.begin(),ssid.end(),
        [](char c){return static_cast<unsigned char>(c)<32 || c==127;})) return Error::ssid;
    if(!password.empty() && (password.size()<8 || password.size()>63 ||
        std::any_of(password.begin(),password.end(),[](char c){return static_cast<unsigned char>(c)<32 || static_cast<unsigned char>(c)>126;})))
        return Error::password;
    return Error::none;
}
Error validate(const Catalog& c) {
    if(c.count>maximum_profiles || (c.count ? c.preferred>=c.count : c.preferred!=0)) return Error::corrupt;
    for(std::size_t i=0;i<c.count;++i){
        const auto result=validate(c.profiles[i]); if(result!=Error::none)return result;
        for(std::size_t j=0;j<i;++j)if(text(c.profiles[i].ssid)==text(c.profiles[j].ssid))return Error::duplicate;
    }
    return Error::none;
}
Error put(Catalog& c,std::size_t index,const Profile& p) {
    if(index>c.count)return Error::index;
    if(index==c.count && c.count==maximum_profiles)return Error::full;
    const auto error=validate(p); if(error!=Error::none)return error;
    for(std::size_t i=0;i<c.count;++i)if(i!=index && text(c.profiles[i].ssid)==text(p.ssid))return Error::duplicate;
    c.profiles[index]={};
    c.profiles[index].ip=p.ip;
    std::copy(text(p.ssid).begin(),text(p.ssid).end(),c.profiles[index].ssid.begin());
    std::copy(text(p.password).begin(),text(p.password).end(),c.profiles[index].password.begin());
    if(index==c.count)++c.count;
    return Error::none;
}
bool forget(Catalog& c,std::size_t index) {
    if(index>=c.count)return false;
    for(std::size_t i=index;i+1<c.count;++i)c.profiles[i]=c.profiles[i+1];
    c.profiles[--c.count]={};
    if(index==c.preferred)c.preferred=0;
    else if(index<c.preferred)--c.preferred;
    return true;
}
bool encode(const Catalog& c,std::span<std::uint8_t> b) {
    if(b.size()!=encoded_size || validate(c)!=Error::none)return false;
    std::fill(b.begin(),b.end(),std::uint8_t{0});
    constexpr std::array<std::uint8_t,8> magic{'P','W','I','F','I',2,0,0};
    std::copy(magic.begin(),magic.end(),b.begin());b[8]=c.count;b[9]=c.preferred;b[10]=c.enabled?1:0;
    for(std::size_t i=0;i<c.count;++i){
        const auto at=16+i*120;
        const auto ssid=text(c.profiles[i].ssid),pass=text(c.profiles[i].password);
        std::memcpy(b.data()+at,ssid.data(),ssid.size());
        std::memcpy(b.data()+at+33,pass.data(),pass.size());
        const auto& ip=c.profiles[i].ip;b[at+100]=ip.dhcp?1:0;
        std::copy(ip.address.begin(),ip.address.end(),b.begin()+at+101);
        std::copy(ip.mask.begin(),ip.mask.end(),b.begin()+at+105);
        std::copy(ip.gateway.begin(),ip.gateway.end(),b.begin()+at+109);
        std::copy(ip.dns.begin(),ip.dns.end(),b.begin()+at+113);
    }
    const auto hash=capp::sha256(b.first(encoded_size-32));
    std::copy(hash.begin(),hash.end(),b.end()-32);return true;
}
bool decode(std::span<const std::uint8_t> b,Catalog& c) {
    c={};
    // Explicit one-time migration of saved credentials; old profiles used DHCP.
    if(b.size()==legacy_encoded_size){
        constexpr std::array<std::uint8_t,8> old_magic{'P','W','I','F','I',1,0,0};
        if(!std::equal(old_magic.begin(),old_magic.end(),b.begin()) || b[10]>1 ||
            b[8]>maximum_profiles || b[11] || b[12] || b[13] || b[14] || b[15])return false;
        const auto hash=capp::sha256(b.first(b.size()-32));
        if(!std::equal(hash.begin(),hash.end(),b.end()-32))return false;
        Catalog next{};next.count=b[8];next.preferred=b[9];next.enabled=b[10]!=0;
        for(std::size_t i=0;i<maximum_profiles;++i){
            const auto row=b.subspan(16+i*100,100);
            if(i>=next.count){if(std::any_of(row.begin(),row.end(),[](auto v){return v!=0;}))return false;continue;}
            auto& p=next.profiles[i];std::memcpy(p.ssid.data(),row.data(),33);std::memcpy(p.password.data(),row.data()+33,64);
            if(validate(p)!=Error::none)return false;
            for(std::size_t n=text(p.ssid).size();n<33;++n)if(row[n])return false;
            for(std::size_t n=33+text(p.password).size();n<100;++n)if(row[n])return false;
        }
        if(validate(next)!=Error::none)return false;
        c=next;return true;
    }
    constexpr std::array<std::uint8_t,8> magic{'P','W','I','F','I',2,0,0};
    if(b.size()!=encoded_size || !std::equal(magic.begin(),magic.end(),b.begin()) || b[10]>1)return false;
    const auto hash=capp::sha256(b.first(encoded_size-32));
    if(!std::equal(hash.begin(),hash.end(),b.end()-32))return false;
    Catalog next{};next.count=b[8];next.preferred=b[9];next.enabled=b[10]!=0;
    for(std::size_t i=0;i<maximum_profiles;++i){
        std::memcpy(next.profiles[i].ssid.data(),b.data()+16+i*120,33);
        std::memcpy(next.profiles[i].password.data(),b.data()+49+i*120,64);
        auto& ip=next.profiles[i].ip;const auto at=16+i*120;
        if(i<next.count){
            if(b[at+100]>1)return false;
            ip.dhcp=b[at+100]!=0;
            std::copy_n(b.begin()+at+101,4,ip.address.begin());
            std::copy_n(b.begin()+at+105,4,ip.mask.begin());
            std::copy_n(b.begin()+at+109,4,ip.gateway.begin());
            std::copy_n(b.begin()+at+113,4,ip.dns.begin());
        }
    }
    // Canonical encoding also rejects reserved bits, hidden trailing bytes and
    // nonempty unused slots. No casts of external bytes to native structures.
    std::array<std::uint8_t,encoded_size> canonical{};
    if(!encode(next,canonical) || !std::equal(b.begin(),b.end(),canonical.begin()))return false;
    c=next;return true;
}
const char* error_text(Error e) {
    switch(e){
    case Error::none:return "SAVED";
    case Error::ssid:return "SSID MUST BE 1-32 BYTES";
    case Error::password:return "PASSWORD MUST BE 8-63 ASCII CHARACTERS";
    case Error::duplicate:return "THAT SSID IS ALREADY SAVED";
    case Error::full:return "ALL 8 NETWORK SLOTS ARE USED";
    case Error::index:return "SELECT A SAVED NETWORK";
    case Error::address:return "INVALID STATIC IP SETTINGS";
    default:return "WI-FI PROFILE FILE IS INVALID";
    }
}
}
