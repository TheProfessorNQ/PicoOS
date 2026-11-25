#include <calc/dns_client.hpp>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace calc::network::dns;
namespace {
void check(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
struct Fixture {
    unsigned opens{},sends{},closes{};
    CalcResult closing{CALC_OK};
    Address server{192,168,2,1},source{server};
    std::uint16_t port{53};
    std::vector<std::uint8_t> sent,reply;
    Client client{{this,
        [](void* p,std::uint16_t local)->CalcResult{check(local==50000,"ephemeral port");++static_cast<Fixture*>(p)->opens;return CALC_OK;},
        [](void* p,const Address& to,std::span<const std::uint8_t> bytes)->CalcResult{auto& f=*static_cast<Fixture*>(p);check(to==f.server,"selected DNS");++f.sends;f.sent.assign(bytes.begin(),bytes.end());return CALC_OK;},
        [](void* p,Address& from,std::uint16_t& port,std::span<std::uint8_t> bytes,std::size_t& size)->CalcResult{auto& f=*static_cast<Fixture*>(p);size=f.reply.size();if(!size)return CALC_ERROR_WOULD_BLOCK;from=f.source;port=f.port;std::copy(f.reply.begin(),f.reply.end(),bytes.begin());f.reply.clear();return CALC_OK;},
        [](void* p)->CalcResult{auto& f=*static_cast<Fixture*>(p);++f.closes;return f.closing;}}};
    void start(){check(client.start("host.example",server,0x1234,50000,0,5000)==CALC_OK,"start");Address out{};check(client.poll(0,out)==CALC_ERROR_WOULD_BLOCK,"send");}
    void answer(){reply=sent;reply[2]=0x81;reply[3]=0x80;reply[7]=1;const std::uint8_t a[]{0xc0,12,0,1,0,1,0,0,0,60,0,4,10,0,0,5};reply.insert(reply.end(),std::begin(a),std::end(a));}
};
}
int main(){
    Address out{};
    {Fixture f;f.start();f.answer();f.source[3]=2;check(f.client.poll(1,out)==CALC_ERROR_WOULD_BLOCK&&out==Address{},"wrong source rejected");f.source=f.server;f.answer();f.port=54;check(f.client.poll(2,out)==CALC_ERROR_WOULD_BLOCK,"wrong port rejected");f.port=53;f.answer();f.reply[0]^=1;check(f.client.poll(3,out)==CALC_ERROR_WOULD_BLOCK,"wrong transaction rejected");f.answer();check(f.client.poll(4,out)==CALC_OK&&out==Address{10,0,0,5}&&f.closes==1,"valid answer closes socket");}
    {Fixture f;f.start();for(auto t:{1000U,2000U,3000U})check(f.client.poll(t,out)==CALC_ERROR_WOULD_BLOCK,"bounded retries wait");check(f.sends==3&&f.opens==1,"three attempts one socket");check(f.client.poll(5000,out)==CALC_ERROR_TIMEOUT&&f.closes==1,"absolute deadline");}
    {Fixture f;f.start();f.closing=CALC_ERROR_IO;check(f.client.cancel()==CALC_ERROR_IO&&f.client.owns_transport(),"failed cleanup retains ownership");check(f.client.start("next.example",f.server,1,50000,1,5000)==CALC_ERROR_RESOURCE_BUSY,"no replacement over leaked socket");f.closing=CALC_OK;check(f.client.cancel()==CALC_OK&&!f.client.owns_transport(),"retry cleanup");}
    {Fixture f;f.start();f.reply=f.sent;f.reply[2]=0x81;f.reply[3]=0x80;f.reply[7]=1;const std::uint8_t a[]{0xc0,12,0,5,0,1,0,0,0,60,0,8,5,'o','t','h','e','r',0xc0,17};f.reply.insert(f.reply.end(),std::begin(a),std::end(a));check(f.client.poll(500,out)==CALC_ERROR_WOULD_BLOCK,"alias followed");check(f.client.poll(501,out)==CALC_ERROR_WOULD_BLOCK&&f.sends==2&&f.sent[1]==0x35,"alias gets new transaction");check(f.client.poll(5000,out)==CALC_ERROR_TIMEOUT,"alias cannot extend deadline");}
    std::cout<<"DNS transport retries, source validation, deadlines and cancellation passed\n";
}
