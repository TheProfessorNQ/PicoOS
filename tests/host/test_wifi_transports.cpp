#include "app/wifi_print_backend.hpp"
#include "app/wifi_tcp_stream.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
void require(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
tcp_pcb pcb;
udp_pcb udp;
std::array<std::uint8_t,512> udp_buffer{};
pbuf udp_packet{};
std::vector<std::uint8_t> dns_query;
ip_addr_t dns_server{0xC0A80201};
int depth{};
bool ready=true,allocation_fail{},short_write{},sync_fail{};
std::uint64_t micros{};
err_t connect_error{},write_error{},output_error{},close_error{};
u16_t send_space=4'096;
unsigned aborted{},closed{};
unsigned receive_credit{};
std::vector<std::uint8_t> spool;
void locked(){require(depth>0,"raw TCP operation requires lwIP lock");}
void established(){locked();require(pcb.connected(pcb.context,&pcb,ERR_OK)==ERR_OK,"connection callback");}
void ack(u16_t bytes){locked();require(pcb.sent(pcb.context,&pcb,bytes)==ERR_OK,"ack callback");}
}
namespace calc::app {
WallClock::WallClock() = default;
NetworkTime::NetworkTime(WallClock& clock):wall_clock_(clock){permitted_=true;}
bool NetworkTime::acquire(){++leases_;return true;}
void NetworkTime::release(){if(leases_)--leases_;}
NetworkTime::~NetworkTime() = default;
bool NetworkTime::wifi_ready() const{return ready;}
void NetworkTime::poll(){if(reconnect_requested_.exchange(false))++disconnects_;}
}
std::uint64_t time_us_64(){return micros;}
void cyw43_arch_lwip_begin(){++depth;}
void cyw43_arch_lwip_end(){locked();--depth;}
tcp_pcb* tcp_new_ip_type(int){locked();if(allocation_fail)return nullptr;require(!pcb.live,"no leaked PCB");pcb={};pcb.live=true;return &pcb;}
void tcp_arg(tcp_pcb* p,void* c){locked();p->context=c;}
void tcp_err(tcp_pcb* p,error_fn f){locked();p->error=f;}
void tcp_recv(tcp_pcb* p,receive_fn f){locked();p->receive=f;}
void tcp_sent(tcp_pcb* p,sent_fn f){locked();p->sent=f;}
err_t tcp_connect(tcp_pcb* p,const ip4_addr_t*,std::uint16_t,connected_fn f){locked();p->connected=f;return connect_error;}
void tcp_abort(tcp_pcb* p){locked();require(p->context==nullptr && !p->error && !p->receive && !p->sent,"detach callbacks before abort");p->live=false;++aborted;}
err_t tcp_close(tcp_pcb* p){locked();require(!p->context && !p->error && !p->receive && !p->sent,"detach callbacks before close");if(close_error)return close_error;p->live=false;++closed;return ERR_OK;}
u16_t tcp_sndbuf(tcp_pcb*){locked();return send_space;}
err_t tcp_write(tcp_pcb*,const void*,u16_t,int){locked();return write_error;}
err_t tcp_output(tcp_pcb*){locked();return output_error;}
void tcp_recved(tcp_pcb*,u16_t size){locked();receive_credit+=size;}
u16_t pbuf_copy_partial(const pbuf* p,void* d,u16_t n,u16_t off){
    locked(); u16_t copied=0;
    while(p && copied<n){
        if(off>=p->len){off-=p->len;p=p->next;continue;}
        const auto take=static_cast<u16_t>(std::min(n-copied,p->len-off));
        std::memcpy(static_cast<char*>(d)+copied,static_cast<const char*>(p->payload)+off,take);
        copied+=take;off=0;p=p->next;
    }
    return copied;
}
void pbuf_cat(pbuf* head,pbuf* tail){
    locked();
    for(;;head=head->next){head->tot_len+=tail->tot_len;if(!head->next){head->next=tail;return;}}
}
pbuf* pbuf_free_header(pbuf* p,u16_t size){
    locked();
    while(p && size>=p->len){size-=p->len;p=p->next;}
    if(p){p->payload=static_cast<const char*>(p->payload)+size;p->len-=size;p->tot_len-=size;}
    return p;
}
unsigned pbuf_free(pbuf*){locked();return 1;}
udp_pcb* udp_new_ip_type(int){locked();require(!udp.live,"no UDP leak");udp={};udp.live=true;return &udp;}
err_t udp_bind(udp_pcb*,const ip_addr_t*,u16_t port){locked();require(port>=49152,"random ephemeral DNS port");return ERR_OK;}
void udp_recv(udp_pcb* p,udp_receive_fn f,void* c){locked();p->receive=f;p->context=c;}
void udp_remove(udp_pcb* p){locked();require(!p->receive,"detach DNS callback");p->live=false;}
err_t udp_sendto(udp_pcb*,pbuf* p,const ip_addr_t* address,u16_t port){locked();require(address->addr==dns_server.addr&&port==53,"configured DNS only");const auto* bytes=static_cast<const std::uint8_t*>(p->payload);dns_query.assign(bytes,bytes+p->tot_len);return ERR_OK;}
pbuf* pbuf_alloc(int,u16_t size,int){locked();udp_packet={size,udp_buffer.data()};return &udp_packet;}
err_t pbuf_take(pbuf*,const void* bytes,u16_t size){locked();std::copy_n(static_cast<const std::uint8_t*>(bytes),size,udp_buffer.begin());return ERR_OK;}
const ip_addr_t* dns_getserver(unsigned){locked();return &dns_server;}
int ip4addr_aton(const char*,ip4_addr_t*){return 1;}
FRESULT f_open(FIL* f,const char*,unsigned){f->offset=0;spool.clear();return FR_OK;}
FRESULT f_close(FIL*){return FR_OK;}
FSIZE_t f_size(FIL*){return static_cast<FSIZE_t>(spool.size());}
FRESULT f_read(FIL* f,void* d,UINT n,UINT* count){
    *count=static_cast<UINT>(std::min<std::size_t>(n,spool.size()-f->offset));
    std::copy_n(spool.data()+f->offset,*count,static_cast<std::uint8_t*>(d));f->offset+=*count;return FR_OK;
}
FRESULT f_write(FIL*,const void* d,UINT n,UINT* count){*count=short_write?n/2:n;const auto* p=static_cast<const std::uint8_t*>(d);spool.insert(spool.end(),p,p+*count);return FR_OK;}
FRESULT f_mkdir(const char*){return FR_EXIST;}
FRESULT f_unlink(const char*){spool.clear();return FR_OK;}
FRESULT f_sync(FIL*){return sync_fail?FR_DISK_ERR:FR_OK;}
FRESULT f_lseek(FIL* f,FSIZE_t offset){if(offset>spool.size())return FR_DISK_ERR;f->offset=offset;return FR_OK;}

int main(){
    calc::app::WallClock clock;
    calc::app::NetworkTime network(clock);
    {
        calc::app::WifiDns resolver(network,"host.example",5000,0x1a2b1234);
        std::uint8_t address[4]{};
        ready=false;
        require(resolver.poll(address)==CALC_ERROR_WOULD_BLOCK&&!udp.live,"DNS waits for radio");
        ready=true;
        require(resolver.poll(address)==CALC_ERROR_WOULD_BLOCK&&udp.live,"DNS starts asynchronously");
        auto reply=dns_query;reply[2]=0x81;reply[3]=0x80;reply[7]=1;
        const std::uint8_t answer[]{0xc0,12,0,1,0,1,0,0,0,60,0,4,192,168,2,58};
        reply.insert(reply.end(),std::begin(answer),std::end(answer));
        pbuf packet{static_cast<u16_t>(reply.size()),reply.data()};
        cyw43_arch_lwip_begin();udp.receive(udp.context,&udp,&packet,&dns_server,53);cyw43_arch_lwip_end();
        require(resolver.poll(address)==CALC_OK&&address[3]==58&&!udp.live,"DNS response copied and callback detached");
        require(resolver.cancel()==CALC_OK,"DNS releases radio lease");
    }
    {
        calc::app::WifiDns resolver(network,"host.example",5000,1234);
        std::uint8_t address[4]{};
        require(resolver.poll(address)==CALC_ERROR_WOULD_BLOCK,"second DNS start");
        ready=false;
        require(resolver.poll(address)==CALC_ERROR_IO,"link loss invalidates lookup");
        require(resolver.cancel()==CALC_OK&&!udp.live,"cancel detaches pending raw callback");
        ready=true;
    }
    calc::print::Profile profile{};
    std::copy_n("192.0.2.1",10,profile.host.data());profile.port=9100;
    const std::array<std::uint8_t,8> bytes{1,2,3,4,5,6,7,8};
    {
        calc::app::WifiPrintBackend backend(network,true);const auto b=backend.callbacks();
        std::size_t count{};std::uint64_t size{};
        require(b.stage_begin(b.context)==CALC_OK,"stage begin");
        short_write=true;require(b.stage_write(b.context,bytes.data(),bytes.size())==CALC_ERROR_IO,"short SD write rejected");short_write=false;
        require(b.stage_discard(b.context)==CALC_OK && spool.empty(),"discard failed spool");
        require(b.stage_begin(b.context)==CALC_OK && b.stage_write(b.context,bytes.data(),bytes.size())==CALC_OK,"restage");
        sync_fail=true;require(b.stage_finish(b.context,size)==CALC_ERROR_IO,"failed sync rejected");sync_fail=false;
        require(b.stage_finish(b.context,size)==CALC_OK && size==8,"durable spool size");
        std::array<std::uint8_t,8> out{};
        require(b.stage_read(b.context,0,out.data(),out.size(),count)==CALC_OK && out==bytes,"spool read exact");
        ready=false;require(b.transport_open(b.context,profile)==CALC_OK && !pcb.live,"idle print requests Wi-Fi without premature socket");
        require(b.transport_status(b.context)==CALC_ERROR_WOULD_BLOCK,"association remains asynchronous");
        ready=true;require(b.transport_status(b.context)==CALC_ERROR_WOULD_BLOCK && pcb.live,"association starts printer socket");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();
        require(b.transport_status(b.context)==CALC_OK && b.transport_close(b.context)==CALC_OK,"on-demand print completes connection and closes");
        allocation_fail=true;require(b.transport_open(b.context,profile)==CALC_ERROR_OUT_OF_MEMORY,"PCB exhaustion");allocation_fail=false;
        require(b.transport_open(b.context,profile)==CALC_OK,"connect starts");
        micros+=10'001'000;require(b.transport_status(b.context)==CALC_ERROR_TIMEOUT && !pcb.live,"unreachable printer bounded and released");
        require(b.transport_open(b.context,profile)==CALC_OK,"retry after timeout");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();
        require(b.transport_write(b.context,bytes.data(),bytes.size(),count)==CALC_OK && count==8,"queue bytes");
        require(b.transport_finish(b.context)==CALC_ERROR_WOULD_BLOCK,"queue acceptance is not printer acknowledgement");
        cyw43_arch_lwip_begin();ack(4);cyw43_arch_lwip_end();
        require(b.transport_finish(b.context)==CALC_ERROR_WOULD_BLOCK,"partial ACK not complete");
        cyw43_arch_lwip_begin();ack(4);cyw43_arch_lwip_end();
        require(b.transport_finish(b.context)==CALC_OK && b.transport_close(b.context)==CALC_OK,"all ACKs complete and close");
        require(b.transport_open(b.context,profile)==CALC_OK,"new stalled job");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();send_space=0;
        require(b.transport_write(b.context,bytes.data(),bytes.size(),count)==CALC_ERROR_WOULD_BLOCK,"zero window waits");
        micros+=15'001'000;require(b.transport_write(b.context,bytes.data(),bytes.size(),count)==CALC_ERROR_TIMEOUT,"zero window times out");
        require(b.transport_close(b.context)==CALC_OK,"stalled connection cleanup");send_space=4096;
        require(b.transport_open(b.context,profile)==CALC_OK,"peer failure retry");
        cyw43_arch_lwip_begin();established();pcb.receive(pcb.context,&pcb,nullptr,ERR_OK);cyw43_arch_lwip_end();
        require(b.transport_write(b.context,bytes.data(),bytes.size(),count)==CALC_ERROR_IO,"peer FIN rejects new bytes");
        require(b.transport_close(b.context)==CALC_OK,"FIN cleanup");
        require(b.transport_open(b.context,profile)==CALC_OK,"link loss job");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();
        ready=false;
        require(b.transport_status(b.context)==CALC_ERROR_IO && !pcb.live,"lost Wi-Fi fails and frees printer socket");
        ready=true;require(b.transport_open(b.context,profile)==CALC_OK,"retry after Wi-Fi recovery");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();
        network.request_reconnect();network.poll();
        require(b.transport_write(b.context,bytes.data(),bytes.size(),count)==CALC_ERROR_IO && count==0 && !pcb.live,"brief loss cannot silently reuse old print stream");
        require(b.transport_open(b.context,profile)==CALC_OK,"output-error retry");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();output_error=ERR_RTE;
        require(b.transport_write(b.context,bytes.data(),bytes.size(),count)==CALC_ERROR_IO,"route error propagated");output_error=ERR_OK;
        require(b.transport_close(b.context)==CALC_OK,"route-error cleanup");
    }
    {
        calc::app::WifiTcpStreamBackend backend(network,true);const auto* api=backend.api();
        CalcTcpStreamOpenRequest request{sizeof(CalcTcpStreamOpenRequest),0,{192,0,2,1},22,0,1000};
        CalcTcpStreamHandle handle{};CalcTcpStreamStatus status{sizeof(CalcTcpStreamStatus)};
        ready=false;
        require(api->open(api->context,&request,&handle)==CALC_OK && handle && !pcb.live,"TCP waits for on-demand station without blocking caller");
        require(api->status(api->context,handle,&status)==CALC_OK && status.state==CALC_TCP_STREAM_CONNECTING,"pending Wi-Fi exposes CONNECTING");
        require(api->close(api->context,handle)==CALC_OK && !pcb.live,"cancel join releases handle before socket exists");
        require(api->open(api->context,&request,&handle)==CALC_OK,"fresh join attempt");
        ready=true;require(api->status(api->context,handle,&status)==CALC_OK && pcb.live,"ready Wi-Fi starts TCP socket");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();
        require(api->close(api->context,handle)==CALC_OK,"close newly woken stream");
        require(api->open(api->context,&request,&handle)==CALC_OK,"stream connect");
        micros+=1'000'000;
        require(api->status(api->context,handle,&status)==CALC_OK && status.state==CALC_TCP_STREAM_FAILED && status.result==CALC_ERROR_TIMEOUT,"stream deadline");
        require(api->close(api->context,handle)==CALC_OK,"close timeout handle");
        const auto old=handle;
        require(api->open(api->context,&request,&handle)==CALC_OK && handle!=old,"new handle after recovery");
        cyw43_arch_lwip_begin();established();
        pbuf packet{8,bytes.data()};require(pcb.receive(pcb.context,&pcb,&packet,ERR_OK)==ERR_OK,"receive bytes");
        pcb.receive(pcb.context,&pcb,nullptr,ERR_OK);cyw43_arch_lwip_end();
        std::array<std::uint8_t,8> out{};std::size_t count{};
        require(api->read(api->context,handle,out.data(),out.size(),&count)==CALC_OK && count==8 && out==bytes,"buffer survives orderly FIN");
        require(api->read(api->context,handle,out.data(),out.size(),&count)==CALC_ERROR_IO && count==0,"EOF after buffer drained");
        require(api->close(api->context,handle)==CALC_OK,"close EOF");
        require(api->open(api->context,&request,&handle)==CALC_OK,"open bulk download");
        std::array<std::uint8_t,TCP_WND> window{};
        for (std::size_t i=0; i<window.size(); ++i) window[i]=static_cast<std::uint8_t>(i);
        constexpr u16_t prefix=5000;
        pbuf burst{prefix,window.data()};
        pbuf tail{static_cast<u16_t>(window.size()-prefix),window.data()+prefix};
        receive_credit=0;
        cyw43_arch_lwip_begin();established();
        require(pcb.receive(pcb.context,&pcb,&burst,ERR_OK)==ERR_OK,"accept coalesced burst exceeding 4 KiB");
        require(pcb.receive(pcb.context,&pcb,&tail,ERR_OK)==ERR_OK,"accept remaining receive window");
        require(pcb.receive(pcb.context,&pcb,&packet,ERR_OK)==ERR_MEM,"unread data bounds the advertised window");
        cyw43_arch_lwip_end();
        require(receive_credit==0,"keep receive window closed until application drains data");
        for (std::size_t offset=0; offset<window.size();) {
            std::array<std::uint8_t,512> part{};
            require(api->read(api->context,handle,part.data(),part.size(),&count)==CALC_OK &&
                count==std::min(part.size(),window.size()-offset) &&
                std::equal(part.begin(),part.begin()+count,window.begin()+offset),"drain window in order");
            offset+=count;
            require(receive_credit==offset,"advertise only consumed bytes");
        }
        require(api->close(api->context,handle)==CALC_OK,"close bulk download");
        require(api->status(api->context,old,&status)==CALC_ERROR_INVALID_ARGUMENT,"stale handle rejected");
        require(api->open(api->context,&request,&handle)==CALC_OK,"link-loss stream");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();ready=false;
        require(api->read(api->context,handle,out.data(),out.size(),&count)==CALC_ERROR_IO && !pcb.live,"read fails promptly on radio loss");
        ready=true;require(api->close(api->context,handle)==CALC_OK,"release failed handle");
        require(api->open(api->context,&request,&handle)==CALC_OK,"reopened stream");
        cyw43_arch_lwip_begin();established();cyw43_arch_lwip_end();
        network.request_reconnect();network.poll();
        require(api->status(api->context,handle,&status)==CALC_OK && status.state==CALC_TCP_STREAM_FAILED && status.result==CALC_ERROR_IO,"brief radio outage invalidates old stream even after link returns");
        require(api->close(api->context,handle)==CALC_OK,"cleanup generation-invalidated stream");
        require(api->open(api->context,&request,&handle)==CALC_OK,"open before standby abort");
        const auto prior_aborts=aborted;
        backend.abort_for_standby();
        require(aborted==prior_aborts+1 && !pcb.live &&
            api->status(api->context,handle,&status)==CALC_OK && status.state==CALC_TCP_STREAM_FAILED,
            "standby aborts PCB instead of leaving queued packets to retransmit later");
        require(api->close(api->context,handle)==CALC_OK,"close failed retained handle");
        require(api->open(api->context,&request,&handle)==CALC_OK && backend.restore_after_application()==CALC_OK &&
            !pcb.live && api->status(api->context,handle,&status)==CALC_ERROR_INVALID_ARGUMENT,
            "explicit successful foreground cleanup releases PCB and invalidates handle");
    }
    require(!pcb.live && depth==0 && aborted>0 && closed>0,"all transports cleaned up");
    std::cout<<"Real device printer/TCP backend fault checks passed\n";
}
