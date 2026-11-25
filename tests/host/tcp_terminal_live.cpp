// Explicit, manually invoked equipment test. Never registered with CTest.
#include "host_tcp_stream.hpp"
#include "terminal_model.hpp"
#include "terminal_raster.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

namespace {
using Clock=std::chrono::steady_clock;
struct Fixture {
    picoos::sim::HostTcpStream stream;
    TerminalRaster screen;
    std::vector<CalcInputEvent> keys;
    std::size_t next{};
    std::string sent,received;
    Clock::time_point started=Clock::now(),last_read=started;
    bool queued{},failed{};
    unsigned opens{},closes{};
    void key(CalcKey value) { keys.push_back({sizeof(CalcInputEvent),CALC_INPUT_EVENT_KEY_DOWN,
        static_cast<std::uint32_t>(value),0,0,0}); }
    void type(std::string_view value) { for(unsigned char c:value)
        keys.push_back({sizeof(CalcInputEvent),CALC_INPUT_EVENT_TEXT,0,0,c,0}); }
    CalcResult run(std::string_view address,std::string_view port) {
        // Focus-first Setup, explicit Save, explicit Connect. The app itself
        // parses the address, frames M0, sends it and paints the received data.
        key(CALC_KEY_MENU); type(address); key(CALC_KEY_CONFIRM);
        type(port); key(CALC_KEY_MENU); key(CALC_KEY_FUNCTION_2);
        const CalcCoreApi core{sizeof(CalcCoreApi),this,nullptr,nullptr,
            [](void*,std::uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }};
        const CalcInputApi input{sizeof(CalcInputApi),this,
            [](void* ctx,CalcInputEvent* event) -> CalcResult {
                auto& f=*static_cast<Fixture*>(ctx);
                if(f.failed || Clock::now()-f.started>std::chrono::seconds(20) ||
                   (!f.received.empty() && Clock::now()-f.last_read>std::chrono::seconds(2)))
                    return CALC_ERROR_EXIT_REQUESTED;
                if(f.next==f.keys.size()) return CALC_ERROR_WOULD_BLOCK;
                *event=f.keys[f.next++]; return CALC_OK;
            }};
        CalcFilesApi files{};
        files.struct_size=sizeof(files);
        files.stat=[](void*,const char*,std::size_t,CalcFileInfo*) -> CalcResult { return CALC_ERROR_NOT_FOUND; };
        files.open=[](void*,const char*,std::size_t,std::uint32_t,CalcFileHandle*) -> CalcResult { return CALC_ERROR_NOT_FOUND; };
        files.close=[](void*,CalcFileHandle) -> CalcResult { return CALC_OK; };
        files.read=[](void*,CalcFileHandle,void*,std::size_t,std::size_t*) -> CalcResult { return CALC_ERROR_IO; };
        files.replace=[](void*,const char*,std::size_t,const void*,std::size_t) -> CalcResult { return CALC_OK; };
        const CalcTcpStreamApi tcp{sizeof(CalcTcpStreamApi),this,
            [](void* ctx,const CalcTcpStreamOpenRequest* request,CalcTcpStreamHandle* handle) {
                auto& f=*static_cast<Fixture*>(ctx); ++f.opens;
                return f.stream.open(*request,*handle);
            },
            [](void* ctx,CalcTcpStreamHandle handle,CalcTcpStreamStatus* status) {
                auto& f=*static_cast<Fixture*>(ctx);
                const auto result=f.stream.status(handle,*status);
                if(result==CALC_OK && status->state==CALC_TCP_STREAM_CONNECTED && !f.queued) {
                    f.queued=true; f.type("M0"); f.key(CALC_KEY_CONFIRM);
                }
                if(result==CALC_OK && status->state==CALC_TCP_STREAM_FAILED) f.failed=true;
                return result;
            },
            [](void* ctx,CalcTcpStreamHandle handle,const void* data,std::size_t size,std::size_t* written) {
                auto& f=*static_cast<Fixture*>(ctx);
                const auto result=f.stream.write(handle,data,size,*written);
                if(result==CALC_OK) f.sent.append(static_cast<const char*>(data),*written);
                return result;
            },
            [](void* ctx,CalcTcpStreamHandle handle,void* data,std::size_t size,std::size_t* count) {
                auto& f=*static_cast<Fixture*>(ctx);
                const auto result=f.stream.read(handle,data,size,*count);
                if(result==CALC_OK && *count!=0) {
                    f.received.append(static_cast<const char*>(data),*count); f.last_read=Clock::now();
                    if(f.received.size()>8192) f.failed=true;
                }
                return result;
            },
            [](void* ctx,CalcTcpStreamHandle handle) {
                auto& f=*static_cast<Fixture*>(ctx); ++f.closes; return f.stream.close(handle);
            },
            [](void* ctx,const char* host,std::uint16_t port,std::uint32_t timeout,CalcTcpStreamHandle* handle) {
                auto& f=*static_cast<Fixture*>(ctx); ++f.opens;
                return f.stream.open_hostname(host,port,timeout,*handle);
            }};
        CalcApi api{}; api.struct_size=sizeof(api); api.abi_version=CALC_ABI_VERSION;
        api.core=&core; api.input=&input; api.display=&screen.api; api.files=&files; api.tcp_stream=&tcp;
        api.capabilities=CALC_CAPABILITY_CORE|CALC_CAPABILITY_INPUT|CALC_CAPABILITY_DISPLAY|
            CALC_CAPABILITY_FILES|CALC_CAPABILITY_TCP_STREAM;
        CalcLaunchInfo launch{}; launch.struct_size=sizeof(launch);
        return calc_main(&api,&launch);
    }
};
void escaped(std::string_view bytes) {
    for(unsigned char c:bytes) {
        if(c=='\r') std::cout<<"<CR>";
        else if(c=='\n') std::cout<<"<LF>\n";
        else if(c>=32 && c<=126) std::cout<<c;
        else std::cout<<"<"<<static_cast<unsigned>(c)<<">";
    }
    std::cout<<'\n';
}
}
int main(int argc,char** argv) {
    picoos::tcp_terminal::Configuration config;
    if(argc!=5 || std::string_view(argv[3])!="--send-M0" ||
       !calc::network::assign_host(config.host,argv[1]) ||
       !picoos::tcp_terminal::parse_port(argv[2],config.port)) {
        std::cerr<<"Usage: calc_tcp_terminal_live HOST PORT --send-M0 screenshot.ppm\n"; return 2;
    }
    Fixture fixture;
    const auto result=fixture.run(argv[1],argv[2]);
    std::cout<<"Result="<<result<<" opens="<<fixture.opens<<" closes="<<fixture.closes
             <<" full_screen_clears="<<fixture.screen.clears<<"\nTX: "; escaped(fixture.sent);
    std::cout<<"RX: "; escaped(fixture.received);
    std::ofstream ppm(argv[4],std::ios::binary);
    ppm<<"P6\n320 320\n255\n";
    for(auto color:fixture.screen.pixels) { ppm.put(static_cast<char>(color>>16)); ppm.put(static_cast<char>(color>>8)); ppm.put(static_cast<char>(color)); }
    return result==CALC_OK && fixture.opens==1 && fixture.closes==1 && !fixture.failed &&
        fixture.sent=="M0\r\n" && !fixture.received.empty() ? 0 : 1;
}
