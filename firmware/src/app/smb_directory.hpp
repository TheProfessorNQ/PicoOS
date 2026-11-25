#pragma once

#include <calc/api.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::app::smb_directory {
inline constexpr std::uint32_t batch_bytes=4096;
struct Entry {
    std::array<char,161> name{};
    std::size_t length{};
    std::uint64_t size{};
    bool directory{};
    std::string_view view()const{return {name.data(),length};}
};
inline std::uint32_t u32(std::span<const std::uint8_t> b,std::size_t p){
    return std::uint32_t(b[p])|(std::uint32_t(b[p+1])<<8)|
        (std::uint32_t(b[p+2])<<16)|(std::uint32_t(b[p+3])<<24);
}
// Decode FILE_ID_FULL_DIRECTORY_INFORMATION directly from the borrowed reply.
// No per-name allocations and no retained directory cache. Oversize names are
// skipped, malformed records/UTF-16 fail the complete page rather than truncate.
template<class Visit>
CalcResult decode(std::span<const std::uint8_t> bytes,Visit visit){
    if(bytes.empty() || bytes.size()>batch_bytes)return CALC_ERROR_IO;
    for(;;){
        if(bytes.size()<80)return CALC_ERROR_IO;
        const auto next=u32(bytes,0), length=u32(bytes,60), attributes=u32(bytes,56);
        const std::size_t record=next?next:bytes.size();
        if(record<80 || record>bytes.size() || (next && next%8) ||
            length%2 || length>record-80)return CALC_ERROR_IO;
        Entry entry{};entry.directory=(attributes&0x10)!=0;
        entry.size=u32(bytes,40)|(std::uint64_t(u32(bytes,44))<<32);
        bool fits=true, safe=(attributes&0x400)==0; // Never expose reparse targets.
        for(std::size_t p=80;p<80+length;p+=2){
            std::uint32_t cp=bytes[p]|(std::uint32_t(bytes[p+1])<<8);
            if(cp>=0xd800 && cp<=0xdbff){
                if(p+3>=80+length)return CALC_ERROR_IO;
                const auto low=bytes[p+2]|(std::uint32_t(bytes[p+3])<<8);
                if(low<0xdc00 || low>0xdfff)return CALC_ERROR_IO;
                cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);p+=2;
            }else if(cp>=0xdc00 && cp<=0xdfff)return CALC_ERROR_IO;
            if(cp==0 || cp=='/' || cp=='\\')safe=false;
            const std::size_t n=cp<0x80?1:cp<0x800?2:cp<0x10000?3:4;
            if(entry.length+n>=entry.name.size()){fits=false;continue;}
            if(!fits)continue;
            auto* out=entry.name.data()+entry.length;
            if(n==1)out[0]=static_cast<char>(cp);
            else {
                out[0]=static_cast<char>((n==2?0xc0:n==3?0xe0:0xf0)|(cp>>(6*(n-1))));
                for(std::size_t j=1;j<n;++j)out[j]=static_cast<char>(0x80|((cp>>(6*(n-j-1)))&0x3f));
            }
            entry.length+=n;
        }
        if(fits && safe && entry.length && entry.view()!="." && entry.view()!="..")visit(entry);
        if(!next)return CALC_OK;
        bytes=bytes.subspan(next);
    }
}
}
