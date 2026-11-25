#include "app/runner.hpp"
#include "app/trampoline.h"
#include <cstdlib>
#include <iostream>
#include <string>
namespace {
std::string order;bool restored=true,cleared=true;
void require(bool yes,const char* why){if(!yes){std::cerr<<why<<'\n';std::exit(1);}}
bool restore(void*){order+='R';return restored;}
bool zero(void*,std::uint32_t address,std::uint32_t size){
    require(restored && address==CALC_CAPP_APP_RAM_ADDRESS_V0 &&
        size==CALC_CAPP_APP_RAM_LIMIT_V0-CALC_CAPP_APP_RAM_ADDRESS_V0,"zero only fully released app arena");
    order+='Z';return cleared;
}
}
extern "C" CalcResult picoos_call_with_stack(const PicoOsAppCall* call){
    require(call && call->launch_info && call->api,"valid trampoline request");order+='A';return CALC_ERROR_CANCELLED;
}
int main(){
    calc::app::PrepareResult prepared{};prepared.status=calc::app::PrepareStatus::ready;
    prepared.memory_error=calc::capp::ApplicationMemoryError::none;
    prepared.package.abi_minimum=prepared.package.abi_maximum=CALC_ABI_VERSION;
    CalcApi api{};api.struct_size=sizeof(api);api.abi_version=CALC_ABI_VERSION;
    calc::app::Runner runner;
    const calc::capp::ApplicationMemory memory{nullptr,nullptr,zero};
    auto run=[&](){return runner.run(prepared,&api,memory,0,{nullptr,restore});};
    restored=false;
    auto result=run();
    require(result.status==calc::app::RunStatus::cleanup_failed && order=="AR" && result.application_result==CALC_ERROR_CANCELLED,
        "failed restoration preserves app arena and original return status");
    order.clear();restored=true;
    result=run();require(result.status==calc::app::RunStatus::returned && order=="ARZ","successful return clears only after restoration");
    order.clear();cleared=false;
    result=run();require(result.status==calc::app::RunStatus::cleanup_failed && order=="ARZ","zero failure remains explicit");
    order.clear();prepared.status=calc::app::PrepareStatus::memory_error;
    result=run();require(result.status==calc::app::RunStatus::invalid_preparation && order.empty(),"invalid preparation cannot enter or clear");
    std::cout<<"Actual runner cleanup ordering passed\n";
}
