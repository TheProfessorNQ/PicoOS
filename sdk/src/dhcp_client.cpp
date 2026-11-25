#include <calc/dhcp_client.hpp>
#include <algorithm>
#include <limits>

namespace calc::network {
namespace {
std::uint32_t number(std::span<const std::uint8_t> b){
    return (std::uint32_t(b[0])<<24)|(std::uint32_t(b[1])<<16)|(std::uint32_t(b[2])<<8)|b[3];
}
void put_number(std::span<std::uint8_t> b,std::uint32_t n){
    b[0]=static_cast<std::uint8_t>(n>>24);b[1]=static_cast<std::uint8_t>(n>>16);
    b[2]=static_cast<std::uint8_t>(n>>8);b[3]=static_cast<std::uint8_t>(n);
}
struct Reply {
    std::uint8_t type{},overload{};
    IpSettings address{};
    Ipv4 server{};
    std::uint32_t lease{},t1{},t2{};
    unsigned seen{};
};
bool options(std::span<const std::uint8_t> b,Reply& r,bool primary){
    for(std::size_t at=0;at<b.size();){
        const auto code=b[at++];if(code==255)return true;if(code==0)continue;
        if(at==b.size())return false;
        const std::size_t n=b[at++];if(n>b.size()-at)return false;
        const auto v=b.subspan(at,n);at+=n;
        unsigned bit=0;
        switch(code){case 53:bit=1;break;case 54:bit=2;break;case 51:bit=4;break;
            case 1:bit=8;break;case 3:bit=16;break;case 6:bit=32;break;
            case 58:bit=64;break;case 59:bit=128;break;case 52:bit=256;break;default:continue;}
        if(r.seen&bit)return false;
        r.seen|=bit;
        if(code==53){if(n!=1)return false;r.type=v[0];}
        else if(code==52){if(!primary || n!=1 || v[0]>3)return false;r.overload=v[0];}
        else {
            if((code==3 || code==6)? n<4 || n%4!=0:n!=4)return false;
            if(code==54)std::copy_n(v.begin(),4,r.server.begin());
            if(code==1)std::copy_n(v.begin(),4,r.address.mask.begin());
            if(code==3)std::copy_n(v.begin(),4,r.address.gateway.begin());
            if(code==6)std::copy_n(v.begin(),4,r.address.dns.begin());
            if(code==51)r.lease=number(v);
            if(code==58)r.t1=number(v);
            if(code==59)r.t2=number(v);
        }
    }
    return false; // Require the END option, including overloaded sections.
}
}
void DhcpClient::start(const std::array<std::uint8_t,6>& mac,std::uint32_t transaction,std::uint64_t now){
    lease_seconds_=renewals_=0;mac_=mac;transaction_=transaction;discover(now);
}
void DhcpClient::stop(){state_=State::stopped;leased_=false;address_={};lease_seconds_=renewals_=0;}
DhcpClient::Status DhcpClient::status(std::uint64_t now) const {
    const bool active=leased_ && now<expires_;
    const auto seconds=[now](std::uint64_t deadline){
        return deadline>now?static_cast<std::uint32_t>((deadline-now+999)/1000):0U;
    };
    return {state_,active,active?lease_seconds_:0U,active?seconds(expires_):0U,
            active?seconds(renew_):0U,renewals_};
}
void DhcpClient::discover(std::uint64_t now){
    leased_=false;request_sent_=false;address_={};server_={};offer_={};
    ++transaction_;if(!transaction_)++transaction_;
    state_=State::selecting;started_=now;retry_=4000;
    next_send_=now+(transaction_%1000U);phase_deadline_=now+60000;
}
std::size_t DhcpClient::packet(std::span<std::uint8_t> b,std::uint64_t now) const {
    std::fill(b.begin(),b.end(),std::uint8_t{0});b[0]=1;b[1]=1;b[2]=6;
    put_number(b.subspan(4,4),transaction_);
    const auto seconds=std::min<std::uint64_t>((now-started_)/1000,65535);
    b[8]=static_cast<std::uint8_t>(seconds>>8);b[9]=static_cast<std::uint8_t>(seconds);
    const bool renewing=state_==State::renewing || state_==State::rebinding;
    if(state_!=State::renewing)b[10]=0x80;
    if(renewing)std::copy(address_.address.begin(),address_.address.end(),b.begin()+12);
    std::copy(mac_.begin(),mac_.end(),b.begin()+28);
    put_number(b.subspan(236,4),0x63825363U);
    std::size_t at=240;
    b[at++]=53;b[at++]=1;b[at++]=state_==State::selecting?1:3;
    b[at++]=61;b[at++]=7;b[at++]=1;for(auto c:mac_)b[at++]=c;
    if(state_==State::requesting){
        b[at++]=50;b[at++]=4;for(auto c:offer_)b[at++]=c;
        b[at++]=54;b[at++]=4;for(auto c:server_)b[at++]=c;
    }
    b[at++]=55;b[at++]=6;for(auto c:{1,3,6,51,58,59})b[at++]=static_cast<std::uint8_t>(c);
    b[at++]=57;b[at++]=2;b[at++]=2;b[at++]=64; // Maximum DHCP message: 576 bytes.
    b[at++]=255;return std::max<std::size_t>(at,300);
}
bool DhcpClient::consume(std::span<const std::uint8_t> b,std::uint64_t now){
    if(b.size()<240 || b[0]!=2 || b[1]!=1 || b[2]!=6 || number(b.subspan(4,4))!=transaction_ ||
        !std::equal(mac_.begin(),mac_.end(),b.begin()+28) || number(b.subspan(236,4))!=0x63825363U)return false;
    Reply reply{};
    if(!options(b.subspan(240),reply,true) ||
        ((reply.overload&1) && !options(b.subspan(108,128),reply,false)) ||
        ((reply.overload&2) && !options(b.subspan(44,64),reply,false)) || !unicast_ipv4(reply.server))return false;
    if(state_==State::selecting && reply.type==2){
        std::copy_n(b.begin()+16,4,offer_.begin());
        if(!unicast_ipv4(offer_))return false;
        server_=reply.server;state_=State::requesting;retry_=4000;next_send_=now;phase_deadline_=now+60000;return true;
    }
    if(state_!=State::requesting && state_!=State::renewing && state_!=State::rebinding)return false;
    if(state_!=State::rebinding && reply.server!=server_)return false;
    if(reply.type==6){discover(now);return true;}
    if(reply.type!=5 || reply.lease<4 || !(reply.seen&8) || !request_sent_)return false;
    std::copy_n(b.begin()+16,4,reply.address.address.begin());
    if(leased_ && reply.address.address==Ipv4{})reply.address.address=address_.address;
    if(state_==State::requesting && reply.address.address!=offer_)return false;
    reply.address.dhcp=false;
    if(validate_ip(reply.address))return false;
    if(!reply.t1)reply.t1=reply.lease/2;
    if(!reply.t2)reply.t2=static_cast<std::uint32_t>((std::uint64_t(reply.lease)*7)/8);
    if(!(reply.t1<reply.t2 && reply.t2<reply.lease))return false;
    // RFC 2131 4.4.1/4.4.5: the grant starts at our request, not ACK arrival.
    // Retries share an xid, so retain the earliest successful send: a delayed
    // response cannot be attributed safely to a newer retransmission.
    const auto expiration=request_sent_at_+std::uint64_t(reply.lease)*1000;
    if(now>=expiration)return false;
    if((state_==State::renewing || state_==State::rebinding) &&
       renewals_!=std::numeric_limits<std::uint32_t>::max())++renewals_;
    lease_seconds_=reply.lease;
    address_=reply.address;server_=reply.server;leased_=true;state_=State::bound;
    renew_=request_sent_at_+std::uint64_t(reply.t1)*1000;
    rebind_=request_sent_at_+std::uint64_t(reply.t2)*1000;
    expires_=expiration;return true;
}
CalcResult DhcpClient::poll(std::uint64_t now){
    if(state_==State::stopped)return CALC_OK;
    if(!transport_.send || !transport_.receive)return CALC_ERROR_INVALID_STATE;
    if(leased_ && now>=expires_)discover(now);
    if(state_==State::bound && now>=renew_){
        // A late poll may skip T1 entirely; T2 still starts a fresh exchange.
        state_=State::renewing;if(++transaction_==0)++transaction_;
        request_sent_=false;started_=now;next_send_=now;retry_=4000;
    }
    if(leased_ && now>=rebind_ && state_!=State::rebinding){state_=State::rebinding;next_send_=now;retry_=4000;}
    if(!leased_ && now>=phase_deadline_)discover(now);
    std::array<std::uint8_t,576> buffer{};
    std::size_t count{};auto result=transport_.receive(transport_.context,buffer,count);
    if(result==CALC_OK && count<=buffer.size())static_cast<void>(consume(std::span(buffer).first(count),now));
    else if(result!=CALC_ERROR_WOULD_BLOCK && result!=CALC_OK)return result;
    if(state_!=State::bound && now>=next_send_){
        const auto size=packet(buffer,now);
        const Ipv4 broadcast{255,255,255,255};
        result=transport_.send(transport_.context,state_==State::renewing?server_:broadcast,std::span(buffer).first(size));
        if(result==CALC_OK){
            if(state_!=State::selecting && !request_sent_){request_sent_=true;request_sent_at_=now;}
            next_send_=now+retry_+(transaction_%1000U);retry_=std::min<std::uint32_t>(retry_*2U,64000U);
        }
        else if(result!=CALC_ERROR_WOULD_BLOCK)return result;
    }
    return CALC_OK;
}
}
