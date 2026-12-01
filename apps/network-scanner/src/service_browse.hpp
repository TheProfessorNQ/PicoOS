#pragma once
#include <calc/mdns.hpp>
#include <calc/network_discovery.hpp>
#include <algorithm>

namespace scanner {
using calc::network_discovery::ServiceKind;
struct BrowseType { std::string_view suffix; ServiceKind kind; };
inline constexpr BrowseType browse_types[]{
    {"_ipp._tcp.local",ServiceKind::ipp},{"_ipps._tcp.local",ServiceKind::ipps},
    {"_canon-chmp._tcp.local",ServiceKind::canon_management},{"_pdl-datastream._tcp.local",ServiceKind::raw_print},
    {"_smb._tcp.local",ServiceKind::smb},{"_workstation._tcp.local",ServiceKind::workstation},
    {"_airplay._tcp.local",ServiceKind::media_receiver},{"_googlecast._tcp.local",ServiceKind::media_receiver},
    {"_apple-mobdev2._tcp.local",ServiceKind::mobile_sync},{"_hap._tcp.local",ServiceKind::home_accessory},
    {"_ssh._tcp.local",ServiceKind::ssh},{"_http._tcp.local",ServiceKind::http}
};

class ServiceBrowser {
    using Record = calc::mdns::Record;
    using RecordType = calc::mdns::RecordType;
    using Name = decltype(Record::owner);
    using Address = calc::network_discovery::Ipv4Address;
    struct Instance {
        Name owner{},host{};
        decltype(calc::network_discovery::Service::instance) friendly{};
        std::uint16_t port{};
        unsigned type{},attempts{};
        bool light{};
        Address emitted{};
    };
    struct Host { Name name{}; Address address{}; };
    std::array<Instance,24> instances_{};
    std::array<Host,32> hosts_{};
    unsigned instance_count_{},host_count_{},question_{};
    std::uint16_t id_{};
    std::uint64_t next_{};
    bool full_{};

    static void printable(std::span<char> out,std::string_view value) {
        const auto size=std::min(out.size()-1,value.size());
        for(std::size_t i=0;i<size;++i) out[i]=value[i]>=' ' && value[i]<127?value[i]:'?';
    }
    void retain(const Record& r) {
        using calc::mdns::equal_name;
        if(r.type==RecordType::address_v4) {
            auto i=0U;
            while(i<host_count_ && !equal_name(hosts_[i].name.data(),r.owner_text())) ++i;
            if(i==hosts_.size()) {full_=true;return;}
            if(i==host_count_) ++host_count_;
            hosts_[i]={r.owner,{r.address}};return;
        }
        const auto& owner=r.type==RecordType::pointer?r.target:r.owner;
        const std::string_view name(owner.data());
        for(unsigned t=0;t<std::size(browse_types);++t) {
            const auto suffix=browse_types[t].suffix;
            if(name.size()<=suffix.size()+1 || name[name.size()-suffix.size()-1]!='.' ||
               !equal_name(name.substr(name.size()-suffix.size()),suffix)) continue;
            if(r.type==RecordType::pointer && !equal_name(r.owner_text(),suffix)) return;
            unsigned i=0;
            while(i<instance_count_ && !equal_name(instances_[i].owner.data(),name)) ++i;
            if(i==instances_.size()) {full_=true;return;}
            auto& s=instances_[i];
            if(i==instance_count_) {++instance_count_;s={};s.owner=owner;s.type=t;}
            if(r.type==RecordType::service && (s.port!=r.port || !equal_name(s.host.data(),r.target_text()))) {
                s.port=r.port;s.host=r.target;s.emitted={};s.attempts=0;
            }
            if(r.type==RecordType::text && browse_types[t].kind==ServiceKind::home_accessory &&
               calc::mdns::text_value(r,"ci")=="5" && !s.light) {s.light=true;s.emitted={};}
            if(r.type==RecordType::text && suffix=="_googlecast._tcp.local") {
                const auto friendly=calc::mdns::text_value(r,"fn");
                if(!friendly.empty()) {
                    decltype(s.friendly) normalized{};printable(normalized,friendly);
                    if(normalized!=s.friendly) {s.friendly=normalized;s.emitted={};}
                }
            }
            return;
        }
    }
public:
    void reset(std::uint64_t now) {
        instance_count_=host_count_=question_=0;next_=now;full_=false;
        id_=static_cast<std::uint16_t>(now^(now>>16));if(!id_) id_=1;
    }
    bool full() const {return full_;}
    template<class Send> void tick(std::uint64_t now,Send send) {
        if(now<next_) return;
        std::string_view name;
        std::size_t instance_label{};
        RecordType type=RecordType::pointer;
        constexpr unsigned rounds=2*std::size(browse_types);
        Instance* pending=nullptr;
        if(question_<rounds) name=browse_types[question_%std::size(browse_types)].suffix;
        else for(unsigned i=0;i<instance_count_;++i) {
            auto& s=instances_[i];
            if(s.emitted.valid_unicast() || s.attempts>=2) continue;
            pending=&s;
            if(s.port) {name=s.host.data();type=RecordType::address_v4;}
            else {name=s.owner.data();type=RecordType::service;instance_label=name.size()-browse_types[s.type].suffix.size()-1;}
            break;
        }
        if(name.empty()) return;
        std::array<std::uint8_t,160> q{};
        q[0]=static_cast<std::uint8_t>(id_>>8);q[1]=static_cast<std::uint8_t>(id_);q[5]=1;
        std::size_t pos=12;
        while(!name.empty()) {
            auto length=instance_label?instance_label:std::min(name.size(),name.find('.'));
            instance_label=0;
            if(!length || length>63 || pos+length+6>q.size()) {if(pending) pending->attempts=2;return;}
            q[pos++]=static_cast<std::uint8_t>(length);
            std::copy_n(name.begin(),length,q.begin()+pos);pos+=length;
            name.remove_prefix(std::min(length+1,name.size()));
        }
        pos+=2;q[pos++]=static_cast<std::uint8_t>(type);++pos;q[pos++]=1;
        const auto result=send(std::span<const std::uint8_t>(q.data(),pos));
        next_=now+150000;
        if(result==CALC_ERROR_WOULD_BLOCK) return;
        if(pending) ++pending->attempts;else ++question_;
    }
    template<class Emit> void receive(std::span<const std::uint8_t> packet,Emit emit) {
        using namespace calc::mdns;
        if(packet.size()<12 || (packet[0]*256U+packet[1])!=id_ || (packet[2]&0x78) ||
           (packet[3]&15) || visit_response(packet,nullptr,nullptr)!=DecodeError::none) return;
        static_cast<void>(visit_response(packet,this,[](void* ctx,const Record& r) {
            static_cast<ServiceBrowser*>(ctx)->retain(r);return DecodeError::none;
        }));
        for(unsigned i=0;i<instance_count_;++i) {
            auto& s=instances_[i];
            if(!s.port) continue;
            for(unsigned j=0;j<host_count_;++j) {
                const auto& host=hosts_[j];
                if(!equal_name(s.host.data(),host.name.data()) || !host.address.valid_unicast() ||
                   host.address==s.emitted) continue;
                calc::network_discovery::Observation o{};
                o.address=host.address;o.service.port=s.port;
                const auto& type=browse_types[s.type];
                o.service.kind=s.light?ServiceKind::light:type.kind;
                o.service.flags=calc::network_discovery::observation_mdns;
                const std::string_view owner(s.owner.data()),hostname(s.host.data());
                if(s.friendly.front()) o.service.instance=s.friendly;
                else printable(o.service.instance,owner.substr(0,owner.size()-type.suffix.size()-1));
                printable(o.hostname,hostname.size()>6 && equal_name(hostname.substr(hostname.size()-6),".local")?
                    hostname.substr(0,hostname.size()-6):hostname);
                emit(o);s.emitted=host.address;
            }
        }
    }
};
}
