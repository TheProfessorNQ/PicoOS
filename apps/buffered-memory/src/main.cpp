#include <calc/cpp.hpp>
#include <array>
#include <algorithm>

namespace {
constexpr CalcColor background = CALC_COLOR_RGB(8,12,22);
constexpr CalcColor white = CALC_COLOR_RGB(245,247,250);
constexpr CalcColor blue = CALC_COLOR_RGB(16,108,255);
std::array<std::uint8_t, CALC_BUFFERED_MEMORY_MAXIMUM_TRANSFER> buffer;
// Native packages require an initialized RW segment in addition to BSS.
volatile std::uint32_t initialized_marker = 0x4255464dU;
struct Text {
    std::array<char,64> bytes{};
    std::size_t size{};
    void append(std::string_view value) {
        for (const char c:value) if (size+1U<bytes.size()) bytes[size++]=c;
        bytes[size]='\0';
    }
    void number(std::uint32_t value) {
        std::array<char,10> digits{}; std::size_t count{};
        do { digits[count++]=static_cast<char>('0'+value%10U); value/=10U; } while(value);
        while(count) { const char c=digits[--count]; append({&c,1}); }
    }
};
// Address-dependent data across the entire bank catches mirrored/address-bit
// faults that a write/read of just one scratch block would miss.
std::uint8_t pattern(std::uint32_t address, unsigned pass) {
    std::uint32_t x = address + 0x9e3779b9U;
    x ^= x >> 16U; x *= 0x7feb352dU; x ^= x >> 15U;
    x *= 0x846ca68bU; x ^= x >> 16U;
    return static_cast<std::uint8_t>(x ^ (pass == 0U ? 0U : 0xffU));
}
CalcResult poll(const CalcApi* api, bool& start) {
    CalcInputEvent event{}; event.struct_size = sizeof(event);
    const auto result = api->input->poll_event(api->input->context, &event);
    if (result == CALC_ERROR_EXIT_REQUESTED) return result;
    if (result != CALC_OK && result != CALC_ERROR_WOULD_BLOCK) return result;
    if (result == CALC_OK && event.type == CALC_INPUT_EVENT_KEY_DOWN) {
        if (event.key == CALC_KEY_BACK) return CALC_ERROR_EXIT_REQUESTED;
        if (event.key == CALC_KEY_CONFIRM) start = true;
    }
    return CALC_OK;
}
CalcResult status(calc::sdk::Canvas& canvas, const char* text) {
    auto result = canvas.rectangle(12,90,296,40,background);
    if (result == CALC_OK) result = canvas.text(12,100,text,white);
    return result == CALC_OK ? canvas.present() : result;
}
CalcResult retain(const CalcApi* api, calc::sdk::Canvas& canvas, unsigned pass) {
    constexpr std::uint64_t duration_us = 60'000'000U;
    Text started; started.append("memory retention pass="); started.number(pass+1U);
    started.append(" seconds=60");
    api->core->log(api->core->context,CALC_LOG_INFO,started.bytes.data(),started.size);
    const auto begin=api->core->monotonic_microseconds(api->core->context);
    unsigned last_seconds=61U;
    for (;;) {
        const auto elapsed=api->core->monotonic_microseconds(api->core->context)-begin;
        if(elapsed>=duration_us) return CALC_OK;
        bool ignored{};
        auto result=poll(api,ignored);
        if(result!=CALC_OK) return result;
        const auto seconds=static_cast<unsigned>((duration_us-elapsed+999'999U)/1'000'000U);
        if(seconds!=last_seconds) {
            last_seconds=seconds;
            Text text; text.append("PASS "); text.number(pass+1U);
            text.append(" RETAIN "); text.number(seconds); text.append("s");
            result=status(canvas,text.bytes.data());
            if(result!=CALC_OK) return result;
        }
        // No memory calls during this interval. Keep the live allocation while
        // CE is inactive and let normal input/radio tasks continue to run.
        api->core->sleep_milliseconds(api->core->context,10);
    }
}
CalcResult run(const CalcApi* api, calc::sdk::Canvas& canvas) {
    calc::sdk::BufferedMemory memory(api);
    CalcBufferedMemoryAllocation allocation{};
    auto result = memory.acquire(1,0,allocation);
    if (result != CALC_OK) return result;
    for (unsigned pass=0; pass<2U && result==CALC_OK; ++pass) {
        for (unsigned reading=0; reading<2U && result==CALC_OK; ++reading) {
            if(reading!=0U) {
                result=retain(api,canvas,pass);
                if(result!=CALC_OK) break;
            }
            unsigned last_percent = 101U;
            for (std::uint32_t offset=0; offset<allocation.capacity_bytes && result==CALC_OK;) {
                bool ignored{};
                result = poll(api,ignored);
                if (result != CALC_OK) break;
                const auto count = std::min<std::uint32_t>(static_cast<std::uint32_t>(buffer.size()), allocation.capacity_bytes-offset);
                const auto bytes = std::span(buffer).first(count);
                if (reading == 0U) {
                    for (std::uint32_t i=0; i<count; ++i) buffer[i]=pattern(offset+i,pass);
                    result = memory.write(allocation.handle,offset,bytes);
                } else {
                    result = memory.read(allocation.handle,offset,bytes);
                    if (result == CALC_OK) {
                        for (std::uint32_t i=0; i<count; ++i) {
                            const auto expected=pattern(offset+i,pass);
                            if (buffer[i] != expected) {
                                Text detail; detail.append("memory mismatch pass="); detail.number(pass+1U);
                                detail.append(" offset="); detail.number(offset+i);
                                detail.append(" expected="); detail.number(expected);
                                detail.append(" actual="); detail.number(buffer[i]);
                                api->core->log(api->core->context,CALC_LOG_ERROR,detail.bytes.data(),detail.size);
                                result=CALC_ERROR_IO; break;
                            }
                        }
                    }
                }
                if (result != CALC_OK) {
                    Text detail; detail.append(reading ? "memory read failure pass=" : "memory write failure pass=");
                    detail.number(pass+1U); detail.append(" offset="); detail.number(offset);
                    api->core->log(api->core->context,CALC_LOG_ERROR,detail.bytes.data(),detail.size);
                    break;
                }
                offset += count;
                const auto percent = static_cast<unsigned>((static_cast<std::uint64_t>(offset)*100U)/allocation.capacity_bytes);
                if (percent != last_percent) {
                    last_percent=percent;
                    Text text; text.append("PASS "); text.number(pass+1U);
                    text.append(reading ? " READ " : " WRITE "); text.number(percent); text.append("%");
                    result=status(canvas,text.bytes.data());
                }
            }
        }
    }
    const auto released=memory.release(allocation.handle);
    return result == CALC_OK ? released : result;
}
}
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,const CalcLaunchInfo* launch) {
    constexpr auto required=CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT;
    if (launch==nullptr || !calc::sdk::compatible(api,required) || !api->core || !api->input || !api->display ||
        !api->core->monotonic_microseconds || !api->core->sleep_milliseconds || !api->core->log)
        return CALC_ERROR_INCOMPATIBLE_ABI;
    if (initialized_marker != 0x4255464dU) return CALC_ERROR_IO;
    calc::sdk::Canvas canvas(api->display);
    auto result=canvas.clear(background);
    if(result==CALC_OK) result=canvas.text(12,22,"BUFFERED MEMORY",blue,2);
    if(result==CALC_OK) result=canvas.text(12,190,"Destructive test of leased RAM only",white);
    if(result==CALC_OK) result=canvas.text(12,220,"ENTER: TEST   ESC/F10: EXIT",white);
    if(result!=CALC_OK) return result;
    calc::sdk::BufferedMemory memory(api);
    CalcBufferedMemoryInfo info{};
    const auto queried=memory.query(info);
    const bool ready=queried==CALC_OK && info.state==CALC_BUFFERED_MEMORY_AVAILABLE;
    result=status(canvas,ready ? "READY - PATTERNS + 60s RETENTION" :
        queried==CALC_OK && info.state==CALC_BUFFERED_MEMORY_PROFILE_REQUIRED ? "ISOLATED TEST PROFILE REQUIRED" : "BUFFERED MEMORY UNAVAILABLE");
    if(result!=CALC_OK) return result;
    bool start=(launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST)!=0U;
    if(start && !ready) return CALC_ERROR_UNSUPPORTED;
    for(;;) {
        if(start && ready) {
            start=false;
            result=run(api,canvas);
            if(result==CALC_ERROR_EXIT_REQUESTED) {
                constexpr std::string_view cancelled="buffered_memory cancelled";
                api->core->log(api->core->context,CALC_LOG_INFO,cancelled.data(),cancelled.size());
                return (launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST)!=0U ? CALC_ERROR_CANCELLED : CALC_OK;
            }
            Text text; text.append("buffered_memory result=");
            if(result<0) text.append("-");
            text.number(result<0 ? 0U-static_cast<std::uint32_t>(result) : static_cast<std::uint32_t>(result));
            text.append(" bytes="); text.number(info.capacity_bytes);
            api->core->log(api->core->context,result==CALC_OK ? CALC_LOG_INFO : CALC_LOG_ERROR,text.bytes.data(),text.size);
            if((launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST)!=0U) return result;
            const auto drawn=status(canvas,result==CALC_OK ? "PASS - ENTER TO REPEAT" : "TEST FAILED - ESC TO EXIT");
            if(drawn!=CALC_OK) return drawn;
        }
        result=poll(api,start);
        if(result==CALC_ERROR_EXIT_REQUESTED) return CALC_OK;
        if(result!=CALC_OK) return result;
        api->core->sleep_milliseconds(api->core->context,10);
    }
}
