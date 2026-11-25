#pragma once
#include <calc/cpp.hpp>
#include <algorithm>
#include <array>

namespace shared_check {
inline constexpr std::uint32_t length=65'537;
inline std::uint8_t pattern(std::uint32_t offset) { return static_cast<std::uint8_t>(offset*73U+19U); }
enum class Phase { fill, connecting, exchange, verify, complete };
struct Report { CalcResult result{CALC_OK}, cleanup{CALC_OK}; Phase phase{}; std::uint32_t offset{}; };

// Same bounded algorithm on native device and injected host endpoints. Observer
// polls real input/watchdog yields and supplies monotonic time; no busy spins.
template<class Memory,class Tcp,class Observer>
Report run(Memory& memory,Tcp& tcp,Observer& observer) {
    Report report{};
    CalcBufferedMemoryAllocation allocation{};
    CalcTcpStreamHandle stream{};
    std::array<std::uint8_t,512> bytes{}, received{};
    const auto started=observer.milliseconds();
    auto poll=[&]() {
        const auto result=observer.poll(report.phase,report.offset);
        if(result!=CALC_OK) return result;
        return observer.milliseconds()-started>=120'000U ? static_cast<CalcResult>(CALC_ERROR_TIMEOUT) : static_cast<CalcResult>(CALC_OK);
    };
    auto finish=[&](CalcResult result) {
        report.result=result;
        // Both closes are attempted; the OS retains failed cleanup ownership.
        if(stream) report.cleanup=tcp.close(stream);
        if(allocation.handle) {
            const auto closed=memory.release(allocation.handle);
            if(report.cleanup==CALC_OK) report.cleanup=closed;
        }
        if(report.result==CALC_OK) report.result=report.cleanup;
        return report;
    };
    auto result=memory.acquire(length,length,allocation);
    if(result!=CALC_OK) return finish(result);
    if(allocation.capacity_bytes<length) return finish(CALC_ERROR_NO_SPACE);
    for(report.offset=0;report.offset<length;) {
        result=poll();if(result!=CALC_OK)return finish(result);
        const auto count=std::min<std::uint32_t>(static_cast<std::uint32_t>(bytes.size()),length-report.offset);
        for(std::uint32_t i=0;i<count;++i)bytes[i]=pattern(report.offset+i);
        result=memory.write(allocation.handle,report.offset,std::span(bytes).first(count));
        if(result!=CALC_OK)return finish(result);
        report.offset+=count;
    }
    report.phase=Phase::connecting;report.offset=0;
    // Deliberate lab endpoint, never a discovered printer or production target.
    const CalcTcpStreamOpenRequest request{sizeof(request),0,{192,168,50,1},19000,0,10'000};
    result=tcp.open(request,stream);
    if(result!=CALC_OK)return finish(result);
    for(;;) {
        result=poll();if(result!=CALC_OK)return finish(result);
        CalcTcpStreamStatus state{};
        result=tcp.status(stream,state);
        if(result!=CALC_OK && result!=CALC_ERROR_WOULD_BLOCK)return finish(result);
        if(result==CALC_OK && state.state==CALC_TCP_STREAM_CONNECTED)break;
        if(result==CALC_OK && state.state!=CALC_TCP_STREAM_CONNECTING)return finish(CALC_ERROR_IO);
        observer.wait();
    }
    report.phase=Phase::exchange;
    for(report.offset=0;report.offset<length;) {
        result=poll();if(result!=CALC_OK)return finish(result);
        const auto count=std::min<std::uint32_t>(static_cast<std::uint32_t>(bytes.size()),length-report.offset);
        result=memory.read(allocation.handle,report.offset,std::span(bytes).first(count));
        if(result!=CALC_OK)return finish(result);
        for(std::uint32_t i=0;i<count;++i)if(bytes[i]!=pattern(report.offset+i))return finish(CALC_ERROR_IO);
        std::size_t sent{},read{};
        while(sent<count || read<count) {
            result=poll();if(result!=CALC_OK)return finish(result);
            if(sent<count) {
                std::size_t wrote{};
                result=tcp.write(stream,std::span(bytes).first(count).subspan(sent),wrote);
                if(wrote>count-sent || (result!=CALC_OK && wrote!=0))return finish(CALC_ERROR_IO);
                if(result!=CALC_OK && result!=CALC_ERROR_WOULD_BLOCK)return finish(result);
                sent+=wrote;
            }
            if(read<count) {
                std::size_t got{};
                result=tcp.read(stream,std::span(received).first(count).subspan(read),got);
                if(got>count-read || (result!=CALC_OK && got!=0))return finish(CALC_ERROR_IO);
                if(result!=CALC_OK && result!=CALC_ERROR_WOULD_BLOCK)return finish(result);
                for(std::size_t i=0;i<got;++i)
                    if(received[read+i]!=static_cast<std::uint8_t>(pattern(report.offset+static_cast<std::uint32_t>(read+i))^0xa5U))
                        return finish(CALC_ERROR_IO);
                read+=got;
            }
            if(sent<count || read<count)observer.wait();
        }
        report.offset+=count;
    }
    // After all Ethernet traffic, verify the entire retained bank again. A
    // handoff that silently overwrites a previously sent block must be caught.
    report.phase=Phase::verify;
    for(report.offset=0;report.offset<length;) {
        result=poll();if(result!=CALC_OK)return finish(result);
        const auto count=std::min<std::uint32_t>(static_cast<std::uint32_t>(bytes.size()),length-report.offset);
        result=memory.read(allocation.handle,report.offset,std::span(bytes).first(count));
        if(result!=CALC_OK)return finish(result);
        for(std::uint32_t i=0;i<count;++i)if(bytes[i]!=pattern(report.offset+i))return finish(CALC_ERROR_IO);
        report.offset+=count;
    }
    report.phase=Phase::complete;
    return finish(CALC_OK);
}
}
