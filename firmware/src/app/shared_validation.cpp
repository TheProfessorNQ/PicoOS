#include "app/shared_validation.hpp"
#include "app/trampoline.h"
#include <calc/capp_format.h>
#include <calc/sha256.hpp>
#include <hardware/watchdog.h>
#include <pico/stdlib.h>
#include <FreeRTOS.h>
#include <task.h>
#include <cstdio>
#include <cstring>

namespace calc::app {
namespace {
struct Context {Files* files;SdExchangeProvider* shared;DeviceExchange* exchange;NetworkWorker* worker;};
Context current{};
constexpr std::string_view source="usb-transfer-test/roundtrip.bin";
constexpr std::array<std::uint8_t,16> owner{
    0x9b,0xa3,0x91,0x5b,0x16,0xa9,0x48,0xea,0x89,0xef,0xb9,0x6e,0x60,0x5d,0x16,0x03};

CalcResult copy_on_worker() {
    auto& worker=*current.worker;
    const auto started=worker.start([](void* context,const std::atomic_bool& cancelled){
        return static_cast<DeviceExchange*>(context)->run_copy(cancelled);
    },current.exchange);
    if(started!=CALC_OK)return started;
    const auto start=time_us_64();
    CalcResult result{};
    while(!worker.take_result(result)) {
        const auto elapsed=time_us_64()-start;
        if(elapsed>=30'000'000U)worker.cancel();
        // Keep ownership until the worker returns. If cancellation itself
        // wedges, allow the watchdog to recover instead of reclaiming live I/O.
        if(elapsed<35'000'000U)watchdog_update();
        sleep_ms(10);
    }
    return result;
}
bool digest(const network_transfer::Endpoint& endpoint,std::string_view path,capp::Sha256Digest& out) {
    network_transfer::FileHandle file{};
    if(endpoint.open_read(endpoint.context,path,file)!=CALC_OK)return false;
    capp::Sha256 hash;
    std::array<std::byte,512> bytes{};
    bool good=true;
    std::size_t total{};
    for(;;){
        std::size_t count{};
        if(endpoint.read(endpoint.context,file,bytes,count)!=CALC_OK){good=false;break;}
        if(!count)break;
        total+=count;
        if(total>65'537U){good=false;break;}
        hash.update({reinterpret_cast<const std::uint8_t*>(bytes.data()),count});
        watchdog_update();
    }
    if(endpoint.close(endpoint.context,file)!=CALC_OK)good=false;
    out=hash.finish();return good && total==65'537U;
}
CalcResult shared_entry(const CalcApi*,const CalcLaunchInfo*) {
    auto& exchange=*current.exchange;
    const auto shared=current.shared->endpoint();
    const auto local=current.files->exchange_endpoint();
    const auto* files=current.files->api();
    const std::atomic_bool cancelled{};
    if(current.files->begin(owner.data())!=CALC_OK)return CALC_ERROR_IO;
    std::array<char,48> directory{};
    std::snprintf(directory.data(),directory.size(),"unattended-%016llx",
        static_cast<unsigned long long>(time_us_64()));
    if(files->make_directory(files->context,directory.data(),std::strlen(directory.data()))!=CALC_OK)
        return CALC_ERROR_ALREADY_EXISTS;
    if(exchange.activate({},cancelled)!=CALC_OK)return CALC_ERROR_IO;
    std::array<network_import::Entry,1> entries{};
    bool found{},more{};std::size_t count{};
    // Start at the same empty relative path as the human location picker.
    // Subfolder-only tests previously missed rejection of the Shared root.
    for(std::size_t offset=0;offset<128;++offset){
        if(exchange.list("",offset,entries,count,more,true,cancelled)!=CALC_OK)return CALC_ERROR_IO;
        if(count && std::string_view(entries[0].name.data(),entries[0].length)=="usb-transfer-test")found=true;
        if(!more)break;
    }
    if(!found)return CALC_ERROR_NOT_FOUND;
    found=false;
    for(std::size_t offset=0;offset<128;++offset){
        if(exchange.list("usb-transfer-test",offset,entries,count,more,false,cancelled)!=CALC_OK)return CALC_ERROR_IO;
        if(count && std::string_view(entries[0].name.data(),entries[0].length)=="roundtrip.bin")found=true;
        if(!more)break;
    }
    if(!found || exchange.list("../picoos",0,entries,count,more,false,cancelled)!=CALC_ERROR_INVALID_ARGUMENT)
        return CALC_ERROR_IO;
    capp::Sha256Digest original{},imported{},exported{};
    if(!digest(shared,source,original))return CALC_ERROR_IO;
    if(exchange.start_import(source,directory.data())!=CALC_OK || copy_on_worker()!=CALC_OK)
        return CALC_ERROR_IO;
    std::array<char,80> private_path{};
    std::snprintf(private_path.data(),private_path.size(),"%s/roundtrip.bin",directory.data());
    if(exchange.imported_path()!=private_path.data() || !digest(local,private_path.data(),imported) || original!=imported)
        return CALC_ERROR_IO;
    if(exchange.release()!=CALC_OK || exchange.activate({},cancelled)!=CALC_OK)return CALC_ERROR_IO;
    std::array<char,64> filename{};
    std::snprintf(filename.data(),filename.size(),"%s.bin",directory.data());
    std::array<char,100> exported_path{};
    std::snprintf(exported_path.data(),exported_path.size(),"usb-transfer-test/%s",filename.data());
    if(exchange.start_export(private_path.data(),"usb-transfer-test",filename.data())!=CALC_OK ||
        copy_on_worker()!=CALC_OK || !digest(shared,exported_path.data(),exported) || exported!=original)
        return CALC_ERROR_IO;
    if(exchange.release()!=CALC_OK || exchange.activate({},cancelled)!=CALC_OK)return CALC_ERROR_IO;
    if(exchange.start_export(private_path.data(),"usb-transfer-test",filename.data())!=CALC_ERROR_ALREADY_EXISTS ||
        !digest(shared,exported_path.data(),exported) || exported!=original)return CALC_ERROR_IO;
    std::array<char,80> cancel_name{};
    std::snprintf(cancel_name.data(),cancel_name.size(),"cancel-%s",filename.data());
    if(exchange.start_export(private_path.data(),"usb-transfer-test",cancel_name.data())!=CALC_OK ||
        exchange.poll()!=CALC_OK || exchange.poll()!=CALC_OK ||
        exchange.status().bytes_transferred==0 || exchange.cancel()!=CALC_OK)return CALC_ERROR_IO;
    std::array<char,128> cancelled_path{},temporary_path{};
    std::snprintf(cancelled_path.data(),cancelled_path.size(),"usb-transfer-test/%s",cancel_name.data());
    std::snprintf(temporary_path.data(),temporary_path.size(),"usb-transfer-test/.picoos-%s.part",cancel_name.data());
    network_transfer::FileInfo info{};
    if(shared.stat(shared.context,cancelled_path.data(),info)!=CALC_OK || info.exists ||
        shared.stat(shared.context,temporary_path.data(),info)!=CALC_OK || info.exists)return CALC_ERROR_IO;
    std::printf("shared_test import=/data/9ba3915b16a948ea89efb96e605d1603/%s export=/shared/%s bytes=65537 hashes=equal conflict=preserved partial_cancel=clean worker=yes app_stack_free=%u\n",
        private_path.data(),exported_path.data(),
        static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)*sizeof(StackType_t)));
    return CALC_OK;
}
}
CalcResult run_shared_validation(Files& files,SdExchangeProvider& shared,DeviceExchange& exchange,
                                NetworkWorker& worker,const CalcApi* api) {
    if(worker.busy())return CALC_ERROR_RESOURCE_BUSY;
    current={&files,&shared,&exchange,&worker};
    const PicoOsAppCall call{
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&shared_entry)),
        CALC_CAPP_APP_RAM_LIMIT_V0-16'384U,CALC_CAPP_APP_RAM_LIMIT_V0,api,nullptr};
    const auto result=picoos_call_with_stack(&call);
    const auto reclaimed=exchange.reclaim();
    const auto closed=reclaimed==CALC_OK ? files.end() : reclaimed;current={};
    if(closed!=CALC_OK)return closed;
    return result;
}
}
