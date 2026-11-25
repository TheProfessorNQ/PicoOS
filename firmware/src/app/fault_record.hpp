#pragma once
#include "app/faults.hpp"
namespace calc::app::fault_record {
inline constexpr std::uint32_t running_magic=0x52554e30U;
inline constexpr std::uint32_t activity_magic=0x4f535048U;
inline constexpr std::uint32_t fault_magic=0x464c5430U;
inline constexpr std::uint32_t application_flag=0x80000000U;
inline FaultActivity activity(const volatile std::uint32_t* words) {
    return (words[0]==running_magic || words[0]==activity_magic) &&
        words[2]<=static_cast<unsigned>(FaultActivity::printer_cleanup) ?
        static_cast<FaultActivity>(words[2]):FaultActivity::none;
}
inline void set_activity(volatile std::uint32_t* words,FaultActivity value) {
    const auto marker=words[0];
    if(marker!=0 && marker!=running_magic && marker!=activity_magic)return;
    words[2]=static_cast<unsigned>(value);
    if(marker!=running_magic)words[0]=value==FaultActivity::none?0U:activity_magic;
}
inline void record(volatile std::uint32_t* words,std::uint32_t reason,std::uint32_t pc,std::uint32_t status) {
    const bool app=words[0]==running_magic;
    const auto fingerprint=app?words[1]:0U;
    const auto phase=activity(words);
    words[1]=(reason&0xffU)|(static_cast<unsigned>(phase)<<8U)|(app?application_flag:0U);
    words[2]=app?fingerprint:pc;
    words[3]=app?pc:status;
    words[0]=fault_magic;
}
inline BootFaultRecord consume(volatile std::uint32_t* words,bool watchdog) {
    BootFaultRecord result{};
    const auto marker=words[0];
    if(marker==fault_magic) {
        const auto encoded=words[1];
        result.reason=static_cast<FaultReason>(encoded&0xffU);
        result.activity=static_cast<FaultActivity>((encoded>>8U)&0xffU);
        result.application_related=(encoded&application_flag)!=0;
        if(result.application_related) { result.application_fingerprint=words[2];result.program_counter=words[3]; }
        else { result.program_counter=words[2];result.status=words[3]; }
    } else if(watchdog && (marker==running_magic || marker==activity_magic)) {
        result.reason=FaultReason::watchdog_timeout;
        result.application_related=marker==running_magic;
        result.application_fingerprint=result.application_related?words[1]:0U;
        result.activity=activity(words);
    }
    for(unsigned i=0;i<4;++i)words[i]=0;
    return result;
}
}
