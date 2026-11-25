#include <calc/cpp.hpp>
#include <calc/buffered_memory_service.hpp>
#include "host_buffered_memory.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <string>
extern "C" CalcResult calc_main(const CalcApi*,const CalcLaunchInfo*);
namespace {
const CalcBufferedMemoryApi* corrupt_source{};
void require(bool ok,const char* message) { if(!ok) { std::cerr<<message<<'\n'; std::exit(1); } }
struct Ui {
    unsigned polls{},cancel_at{},clears{};
    std::uint64_t now_us{};
    std::string logs;
    static CalcResult poll(void* p,CalcInputEvent*) {
        auto& s=*static_cast<Ui*>(p); ++s.polls;
        return s.cancel_at && s.polls>=s.cancel_at ? CALC_ERROR_EXIT_REQUESTED : CALC_ERROR_WOULD_BLOCK;
    }
};
}
int main() {
    calc::sim::HostBufferedMemory host;
    CalcApi api{}; api.struct_size=sizeof(api); api.abi_version=CALC_ABI_VERSION;
    api.capabilities=CALC_CAPABILITY_BUFFERED_MEMORY; api.buffered_memory=host.api();
    require(calc_buffered_memory_is_available(&api),"complete public service");
    api.capabilities=0;
    require(!calc_buffered_memory_is_available(&api) && !calc::sdk::BufferedMemory(&api).valid(),"missing capability has no service");
    api.capabilities=CALC_CAPABILITY_BUFFERED_MEMORY;
    api.struct_size=offsetof(CalcApi,buffered_memory);
    require(!calc_buffered_memory_is_available(&api),"truncated outer table");
    api.struct_size=sizeof(api); api.abi_version=20;
    require(!calc_buffered_memory_is_available(&api),"old ABI rejected"); api.abi_version=CALC_ABI_VERSION;
    CalcBufferedMemoryApi short_api=*host.api(); short_api.struct_size=offsetof(CalcBufferedMemoryApi,release);
    api.buffered_memory=&short_api;
    require(!calc_buffered_memory_is_available(&api),"truncated service"); api.buffered_memory=host.api();
    calc::sdk::BufferedMemory memory(&api);
    CalcBufferedMemoryInfo info{}; CalcBufferedMemoryAllocation allocation{};
    require(memory.query(info)==CALC_ERROR_INVALID_STATE,"inactive service");
    require(host.begin()==CALC_OK && memory.query(info)==CALC_OK && info.capacity_bytes==8U*1024U*1024U &&
        info.state==CALC_BUFFERED_MEMORY_AVAILABLE,"emulated capacity");
    require(memory.acquire(1024,4096,allocation)==CALC_OK && allocation.capacity_bytes==4096,"bounded grant");
    const auto stale=allocation.handle;
    require(memory.query(info)==CALC_OK && info.state==CALC_BUFFERED_MEMORY_IN_USE && info.available_bytes==0,"lease query");
    std::array<std::uint8_t,4097> bytes{}; bytes[0]=42;
    require(memory.write(stale,0,std::span(bytes).first(4096))==CALC_OK,"maximum transfer");
    require(memory.read(stale,0,bytes)==CALC_ERROR_INVALID_ARGUMENT,"oversized call rejected");
    require(memory.read(stale,UINT32_MAX,std::span(bytes).first(1))==CALC_ERROR_INVALID_ARGUMENT,"overflow rejected");
    require(memory.acquire(1,0,allocation)==CALC_ERROR_RESOURCE_BUSY && allocation.handle==0,"one allocation");
    require(host.end()==CALC_OK && host.begin()==CALC_OK,"exit reclaims unreleased lease");
    require(memory.read(stale,0,std::span(bytes).first(1))==CALC_ERROR_NOT_FOUND,"old foreground handle rejected");
    require(memory.acquire(1,0,allocation)==CALC_OK && allocation.handle!=stale,"fresh handle");
    require(memory.release(allocation.handle)==CALC_OK && host.end()==CALC_OK,"release");
    calc::sim::HostBufferedMemory absent(0);
    require(absent.begin()==CALC_OK,"unavailable provider can start");
    info.struct_size=sizeof(info);
    require(absent.api()->query(absent.api()->context,&info)==CALC_OK && info.state==CALC_BUFFERED_MEMORY_UNAVAILABLE,"unavailable query");
    allocation.struct_size=sizeof(allocation);
    require(absent.api()->acquire(absent.api()->context,1,0,&allocation)==CALC_ERROR_UNSUPPORTED && allocation.handle==0,"unavailable acquisition returns no handle");
    // Run the actual app against the production host provider over all 8 MiB.
    Ui ui;
    CalcCoreApi core{sizeof(core),&ui,[](void* p,CalcLogLevel,const char* message,std::size_t length){
        static_cast<Ui*>(p)->logs.append(message,length).push_back('\n');},
        [](void* p)->std::uint64_t{return static_cast<Ui*>(p)->now_us;},
        [](void* p,std::uint32_t ms){static_cast<Ui*>(p)->now_us+=static_cast<std::uint64_t>(ms)*1000U;}};
    CalcDisplayApi display{sizeof(display),&ui,320,320,
        [](void* p,CalcColor) -> CalcResult {++static_cast<Ui*>(p)->clears;return CALC_OK;},
        [](void*,std::int32_t,std::int32_t,std::uint32_t,std::uint32_t,CalcColor) -> CalcResult {return CALC_OK;},
        [](void*,std::int32_t,std::int32_t,const char*,std::size_t,CalcColor,std::uint32_t) -> CalcResult {return CALC_OK;},
        [](void*) -> CalcResult {return CALC_OK;},nullptr};
    CalcInputApi input{sizeof(input),&ui,Ui::poll};
    api.core=&core;api.display=&display;api.input=&input;
    api.capabilities|=CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT;
    CalcLaunchInfo launch{};launch.struct_size=sizeof(launch);launch.flags=CALC_LAUNCH_FLAG_AUTOMATED_TEST;
    require(host.begin()==CALC_OK && calc_main(&api,&launch)==CALC_OK && ui.polls==20192U &&
        ui.now_us==120'000'000U && ui.clears==1,
        "two full-bank patterns and sixty-second idle retention per pattern, bounded polls, single initial clear");
    require(memory.query(info)==CALC_OK && info.state==CALC_BUFFERED_MEMORY_AVAILABLE,"app releases successful allocation");
    ui.cancel_at=ui.polls+3U;
    require(calc_main(&api,&launch)==CALC_ERROR_CANCELLED && memory.query(info)==CALC_OK && info.state==CALC_BUFFERED_MEMORY_AVAILABLE,"F10 cancellation releases allocation without claiming a completed automated test");
    const auto before_idle_cancel=ui.now_us;
    ui.cancel_at=ui.polls+2048U+3U;
    require(calc_main(&api,&launch)==CALC_ERROR_CANCELLED && ui.now_us>before_idle_cancel &&
        ui.now_us-before_idle_cancel<60'000'000U && memory.query(info)==CALC_OK &&
        info.state==CALC_BUFFERED_MEMORY_AVAILABLE,
        "cancellation during idle retention releases allocation without waiting for the retention deadline");
    ui.cancel_at=0;
    corrupt_source=host.api();
    CalcBufferedMemoryApi corrupt=*corrupt_source;
    corrupt.read=[](void* context,CalcBufferedMemoryHandle h,std::uint32_t offset,void* destination,std::uint32_t size) -> CalcResult {
        const auto result=corrupt_source->read(context,h,offset,destination,size);
        if(result==CALC_OK) static_cast<std::uint8_t*>(destination)[0]^=1U;
        return result;
    };
    api.buffered_memory=&corrupt;
    require(calc_main(&api,&launch)==CALC_ERROR_IO && memory.query(info)==CALC_OK && info.state==CALC_BUFFERED_MEMORY_AVAILABLE,"actual app detects corrupted readback and releases bank");
    require(ui.logs.find("memory mismatch pass=1 offset=0 expected=")!=std::string::npos &&
        ui.logs.find(" actual=")!=std::string::npos,"real app reports first corrupt address and byte values for physical diagnosis");
    api.buffered_memory=host.api();
    require(host.end()==CALC_OK,"foreground cleanup");
    // The public adapter must preserve the bank's quarantine and cleanup rules.
    std::mutex mutex;
    calc::expansion::Coordinator bus({&mutex,[](void* p){static_cast<std::mutex*>(p)->lock();},
        [](void* p){static_cast<std::mutex*>(p)->unlock();}});
    calc::memory::BufferedService service(bus);
    struct Failures { bool read{},close{},open{}; } failures;
    calc::memory::BufferedBackend backend{&failures,1024,
        [](void* p,std::uint32_t,void*,std::size_t) -> CalcResult {return static_cast<Failures*>(p)->read ? CALC_ERROR_IO : CALC_OK;},
        [](void*,std::uint32_t,const void*,std::size_t) -> CalcResult {return CALC_OK;},
        [](void* p) -> CalcResult {return static_cast<Failures*>(p)->open ? CALC_ERROR_IO : CALC_OK;},
        [](void* p) -> CalcResult {return static_cast<Failures*>(p)->close ? CALC_ERROR_IO : CALC_OK;}};
    api.buffered_memory=service.api(); calc::sdk::BufferedMemory checked(&api);
    require(service.begin(backend)==CALC_OK && checked.query(info)==CALC_OK &&
        info.state==CALC_BUFFERED_MEMORY_PROFILE_REQUIRED,"no probe/admission implicit in public begin");
    require(checked.acquire(1,0,allocation)==CALC_ERROR_PROFILE_RESTRICTION && allocation.handle==0,"unknown profile blocks public acquire");
    require(bus.configure(calc::expansion::Profile::isolated_memory)==CALC_OK,"admit test backend");
    failures.open=true; failures.close=true;
    require(checked.acquire(1,0,allocation)==CALC_ERROR_IO && allocation.handle==0 && checked.query(info)==CALC_OK &&
        info.state==CALC_BUFFERED_MEMORY_CLEANUP_PENDING,"failed open and close preserve ownership without publishing a handle");
    require(checked.acquire(1,0,allocation)==CALC_ERROR_RESOURCE_BUSY && service.end()==CALC_ERROR_IO,"no new allocation while cleanup pending");
    failures.close=false; failures.open=false;
    require(service.begin(backend)==CALC_OK && checked.acquire(1,0,allocation)==CALC_OK,"begin retries pending cleanup before reusing backend");
    failures.read=true;
    require(checked.read(allocation.handle,0,std::span(bytes).first(1))==CALC_ERROR_IO && checked.query(info)==CALC_OK &&
        info.state==CALC_BUFFERED_MEMORY_UNHEALTHY,"I/O failure quarantines bank");
    require(checked.release(allocation.handle)==CALC_OK,"release quarantined bank");
    failures.read=false;
    require(checked.acquire(1,0,allocation)==CALC_OK,"explicit fresh acquisition retries closed backend");
    require(bus.configure(calc::expansion::Profile::unknown)==CALC_ERROR_RESOURCE_BUSY,"profile cannot revoke app lease");
    require(service.end()==CALC_OK && bus.configure(calc::expansion::Profile::unknown)==CALC_OK,"restore permits profile change");
    std::cout<<"Buffered memory public service and app checks passed\n";
}
