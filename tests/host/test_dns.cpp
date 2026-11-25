#include <calc/dns.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace calc::network::dns;
namespace {
void check(bool ok,const char* message){if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
std::vector<std::uint8_t> base(){
    std::array<std::uint8_t,512> q{};const auto n=query("host.example",0x1234,q);
    std::vector<std::uint8_t> p(q.begin(),q.begin()+n);p[2]=0x81;p[3]=0x80;return p;
}
void append(std::vector<std::uint8_t>& p,std::initializer_list<std::uint8_t> bytes){p.insert(p.end(),bytes);}
}
int main(){
    for(auto name:{"host","A-B.example.","192.168.1.1"})check(valid_name(name),"valid hostname");
    for(auto name:{"","-a","a-","a..b","http://a","a/b","a b",".a","a.."})check(!valid_name(name),"invalid hostname");
    const std::string label(64,'a');check(!valid_name(label),"label maximum enforced");
    std::array<std::uint8_t,512> q{};const auto n=query("HOST.Example.",0x1234,q);
    check(n==30 && q[0]==0x12 && q[1]==0x34 && q[12]==4 && q[13]=='h' && q[17]==7,"query encoding");
    check(query("a",1,std::span(q).first(18))==0,"short destination rejected");
    auto p=base();p[7]=1;append(p,{0xc0,0x0c,0,1,0,1,0,0,0,60,0,4,192,168,2,58});
    Answer a;check(response(p,0x1234,"HOST.example.",a)==Result::answer && a.address==Address{192,168,2,58} && a.ttl==60,"compressed matching A reply");
    check(response(p,0x1235,"host.example",a)==Result::unrelated,"wrong ID ignored");
    check(response(p,0x1234,"other.example",a)==Result::unrelated,"wrong question ignored");
    for(std::size_t length=0;length<p.size();++length)check(response(std::span(p).first(length),0x1234,"host.example",a)!=Result::answer,"every truncated prefix rejected");
    auto bad=p;bad[2]|=2;check(response(bad,0x1234,"host.example",a)==Result::truncated,"TC cannot return partial answer");
    bad=p;bad[3]=0x83;check(response(bad,0x1234,"host.example",a)==Result::not_found,"NXDOMAIN");
    bad=p;bad[3]=0x82;check(response(bad,0x1234,"host.example",a)==Result::server_error,"SERVFAIL");
    bad=p;bad[31]=30;check(response(bad,0x1234,"host.example",a)==Result::malformed,"self pointer rejected");
    bad=p;bad[41]=5;check(response(bad,0x1234,"host.example",a)==Result::malformed,"RDATA overflow");
    bad=p;bad.push_back(0);check(response(bad,0x1234,"host.example",a)==Result::malformed,"unaccounted trailing bytes");
    bad=p;bad[7]=0;bad[11]=1;check(response(bad,0x1234,"host.example",a)==Result::not_found,"additional glue cannot answer query");
    auto alias=base();alias[7]=2;
    // host.example CNAME other.example, followed by the actual A record.
    append(alias,{0xc0,12,0,5,0,1,0,0,0,30,0,8,5,'o','t','h','e','r',0xc0,17});
    append(alias,{0xc0,42,0,1,0,1,0,0,0,60,0,4,10,0,0,5});
    check(response(alias,0x1234,"host.example",a)==Result::answer && a.address==Address{10,0,0,5} && a.ttl==30 && std::string_view(a.canonical.data())=="other.example","CNAME chain and minimum TTL");
    alias.resize(50);alias[7]=1;
    check(response(alias,0x1234,"host.example",a)==Result::alias,"CNAME-only reply requests next bounded query");
    // Random malformed traffic must always terminate and never return data
    // without a matching header/question (bounded decompression, no recursion).
    std::uint32_t seed=0x672234;
    for(unsigned trial=0;trial<20000;++trial){
        for(auto& byte:q){seed=seed*1664525U+1013904223U;byte=static_cast<std::uint8_t>(seed>>24U);}
        const auto size=seed%513;
        check(response(std::span(q).first(size),0x1234,"host.example",a)!=Result::answer,"random packet cannot inject answer");
    }
    std::cout<<"DNS query, compressed answers, aliases, truncation, bounds and spoof rejection passed\n";
}
