#include "app/fault_record.hpp"
#include <cstdlib>
#include <iostream>
namespace {
void require(bool ok,const char* why) { if(!ok) {std::cerr<<why<<'\n';std::exit(1);} }
}
int main() {
    using namespace calc::app;
    using namespace calc::app::fault_record;
    volatile std::uint32_t words[8]{0,0,0,0,11,22,33,44};
    set_activity(words,FaultActivity::printer_mdns);
    require(activity(words)==FaultActivity::printer_mdns,"scan breadcrumb recorded");
    const auto outer=activity(words);
    set_activity(words,FaultActivity::printer_decode);
    record(words,static_cast<unsigned>(FaultReason::bus_fault),0x10012345,0x8200);
    set_activity(words,outer);
    auto decoded=consume(words,true);
    require(decoded.reason==FaultReason::bus_fault && !decoded.application_related &&
        decoded.program_counter==0x10012345 && decoded.status==0x8200 &&
        decoded.activity==FaultActivity::printer_decode,"fault retains callback phase, PC and status; cleanup cannot overwrite");
    require(words[0]==0 && words[1]==0 && words[2]==0 && words[3]==0 && words[4]==11 && words[7]==44,
        "consume clears only resident words, preserves SDK boot words");
    set_activity(words,FaultActivity::printer_ipp);
    decoded=consume(words,true);
    require(decoded.reason==FaultReason::watchdog_timeout && !decoded.application_related &&
        decoded.activity==FaultActivity::printer_ipp,"OS scan timeout retains phase");
    set_activity(words,FaultActivity::printer_snmp);
    require(consume(words,false).reason==FaultReason::none,"ordinary reset is not called watchdog failure");
    words[0]=running_magic;words[1]=0xabcdef01;
    set_activity(words,FaultActivity::printer_raw);
    record(words,1,0x10102031,0);
    decoded=consume(words,true);
    require(decoded.application_related && decoded.application_fingerprint==0xabcdef01 &&
        decoded.program_counter==0x10102031 && decoded.activity==FaultActivity::printer_raw,
        "app identity and PC survive scoped background evidence");
    set_activity(words,FaultActivity::printer_cleanup);set_activity(words,FaultActivity::none);
    require(consume(words,true).reason==FaultReason::none,"completed scan leaves no false failure marker");
    words[0]=running_magic;words[1]=42;words[2]=0;
    decoded=consume(words,true);
    require(decoded.application_related && decoded.application_fingerprint==42 && decoded.activity==FaultActivity::none,
        "ordinary app watchdog recovery unchanged");
    std::cout<<"Fault records preserve scan phase, app identity, PC and SDK scratch ownership\n";
}
