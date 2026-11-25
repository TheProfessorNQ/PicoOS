#include "check.hpp"
#include <deque>
#include <vector>
#include <cstdlib>
#include <iostream>
namespace {
void require(bool yes,const char* why){if(!yes){std::cerr<<why<<'\n';std::exit(1);}}
struct Memory {
    std::vector<std::uint8_t> data=std::vector<std::uint8_t>(shared_check::length);
    bool live{},fail_acquire{},fail_write{};unsigned releases{};
    CalcResult acquire(std::uint32_t minimum,std::uint32_t preferred,CalcBufferedMemoryAllocation& a){
        require(minimum==shared_check::length && preferred==minimum,"bounded explicit lease");
        if(fail_acquire)return CALC_ERROR_UNSUPPORTED;
        live=true;a={sizeof(a),0,1,shared_check::length,0};return CALC_OK;
    }
    CalcResult write(CalcBufferedMemoryHandle,std::uint32_t offset,std::span<const std::uint8_t> bytes){
        require(live && offset+bytes.size()<=data.size(),"memory write bounds");
        if(fail_write)return CALC_ERROR_IO;
        std::copy(bytes.begin(),bytes.end(),data.begin()+offset);return CALC_OK;
    }
    CalcResult read(CalcBufferedMemoryHandle,std::uint32_t offset,std::span<std::uint8_t> bytes){
        require(live && offset+bytes.size()<=data.size(),"memory read bounds");
        std::copy_n(data.begin()+offset,bytes.size(),bytes.begin());return CALC_OK;
    }
    CalcResult release(CalcBufferedMemoryHandle){require(live,"single release");live=false;++releases;return CALC_OK;}
};
struct Tcp {
    Memory& memory;std::deque<std::uint8_t> reply;std::uint32_t sent{},read{};
    unsigned opens{},closes{},writes{};bool live{},stall{},corrupt_wire{},corrupt_ram{},fail_close{},drop{};
    explicit Tcp(Memory& m):memory(m){}
    CalcResult open(const CalcTcpStreamOpenRequest& r,CalcTcpStreamHandle& h){
        require(r.ipv4_address[0]==192 && r.ipv4_address[1]==168 && r.ipv4_address[2]==50 &&
            r.ipv4_address[3]==1 && r.port==19000,"only explicit isolated listener");
        live=true;h=1;++opens;return CALC_OK;
    }
    CalcResult status(CalcTcpStreamHandle,CalcTcpStreamStatus& state){state.state=CALC_TCP_STREAM_CONNECTED;return CALC_OK;}
    CalcResult write(CalcTcpStreamHandle,std::span<const std::uint8_t> bytes,std::size_t& written){
        written=0;require(live && memory.live,"network and memory simultaneously owned");
        if(stall || (++writes%3)==0)return CALC_ERROR_WOULD_BLOCK;
        written=std::min<std::size_t>(73,bytes.size());
        for(std::size_t i=0;i<written;++i){require(bytes[i]==shared_check::pattern(sent++),"peer verifies actual RAM payload");reply.push_back(static_cast<std::uint8_t>(bytes[i]^0xa5U));}
        return CALC_OK;
    }
    CalcResult read_stream(std::span<std::uint8_t> bytes,std::size_t& got){
        got=0;if(drop)return CALC_ERROR_IO;
        if(reply.empty())return CALC_ERROR_WOULD_BLOCK;
        got=std::min({std::size_t{29},bytes.size(),reply.size()});
        for(std::size_t i=0;i<got;++i){bytes[i]=reply.front();reply.pop_front();}
        if(corrupt_wire && read==0)bytes[0]^=1;
        read+=static_cast<std::uint32_t>(got);
        if(corrupt_ram && read==shared_check::length)memory.data[0]^=1;
        return CALC_OK;
    }
    CalcResult read_bytes(CalcTcpStreamHandle,std::span<std::uint8_t> bytes,std::size_t& got){return read_stream(bytes,got);}
    CalcResult close(CalcTcpStreamHandle){require(live,"stream closed once");live=false;++closes;return fail_close?CALC_ERROR_IO:CALC_OK;}
};
// Separate name avoids a data-member/function collision in the fake transport.
struct Stream : Tcp {
    using Tcp::Tcp;
    CalcResult read(CalcTcpStreamHandle h,std::span<std::uint8_t> b,std::size_t& n){return read_bytes(h,b,n);}
};
struct Observer {
    std::uint64_t time{};bool cancel{},fast{};unsigned polls{};
    std::uint64_t milliseconds()const{return time;}
    CalcResult poll(shared_check::Phase phase,std::uint32_t offset){++time;++polls;return cancel && phase==shared_check::Phase::exchange && offset>=512?CALC_ERROR_EXIT_REQUESTED:CALC_OK;}
    void wait(){time+=fast?10'000:1;}
};
}
int main(){
    for(unsigned case_number=0;case_number<8;++case_number){
        Memory memory;Stream tcp(memory);Observer observer;
        memory.fail_acquire=case_number==1;memory.fail_write=case_number==2;
        tcp.corrupt_wire=case_number==3;tcp.corrupt_ram=case_number==4;
        observer.cancel=case_number==5;tcp.stall=observer.fast=case_number==6;
        tcp.fail_close=case_number==7;
        const auto report=shared_check::run(memory,tcp,observer);
        if(case_number==0)require(report.result==CALC_OK && report.phase==shared_check::Phase::complete &&
            tcp.sent==shared_check::length && tcp.Tcp::read==shared_check::length && observer.polls>100,
            "complete partial/backpressured exchange and post-network RAM verification");
        else if(case_number==1)require(report.result==CALC_ERROR_UNSUPPORTED && tcp.opens==0 && memory.releases==0,
            "absent memory never opens network");
        else if(case_number==5)require(report.result==CALC_ERROR_EXIT_REQUESTED,"cancel propagates while transfer active");
        else if(case_number==6)require(report.result==CALC_ERROR_TIMEOUT,"stalled socket deadline is bounded");
        else require(report.result==CALC_ERROR_IO,"memory/network corruption and cleanup failure cannot pass");
        if(case_number==4)require(report.phase==shared_check::Phase::verify,"late RAM corruption caught after final network response");
        if(case_number==7)require(report.cleanup==CALC_ERROR_IO,"cleanup failure separately reported");
        require(!memory.live && !tcp.live && tcp.closes==tcp.opens &&
            memory.releases==(case_number==1?0U:1U),"every exit attempts both owned cleanups");
    }
    std::cout<<"Shared memory/network fixture partial I/O, integrity, timeout, cancel and cleanup passed\n";
}
