#include <calc/dns.hpp>
#include <calc/network_host.hpp>
#include <algorithm>

namespace calc::network::dns {
namespace {
using Name=std::array<char,maximum_name+1>;
char lower(char c){return c>='A' && c<='Z'?static_cast<char>(c-'A'+'a'):c;}
bool alpha(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');}
std::string_view trim(std::string_view s){if(!s.empty()&&s.back()=='.')s.remove_suffix(1);return s;}
bool equal(std::string_view a,std::string_view b){
    a=trim(a);b=trim(b);return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),
        [](char x,char y){return lower(x)==lower(y);});
}
std::uint16_t u16(std::span<const std::uint8_t> p,std::size_t n){return static_cast<std::uint16_t>((p[n]<<8U)|p[n+1]);}
std::uint32_t u32(std::span<const std::uint8_t> p,std::size_t n){return (std::uint32_t{u16(p,n)}<<16U)|u16(p,n+2);}
void put(std::span<std::uint8_t> p,std::size_t n,std::uint16_t v){p[n]=static_cast<std::uint8_t>(v>>8U);p[n+1]=static_cast<std::uint8_t>(v);}
// Bound pointer traversal independently of packet size; reject forward/self
// pointers. The output is canonical lowercase text, never untrusted C strings.
bool name_at(std::span<const std::uint8_t> p,std::size_t& cursor,Name& out){
    out={};std::size_t pos=cursor,used=0;bool jumped=false;
    for(unsigned hop=0;hop<128;++hop){
        if(pos>=p.size())return false;
        const auto count=p[pos++];
        if((count&0xc0U)==0xc0U){
            if(pos>=p.size())return false;
            const auto target=static_cast<std::size_t>(((count&0x3fU)<<8U)|p[pos++]);
            if(target<12 || target>=pos-2)return false;
            if(!jumped)cursor=pos;
            jumped=true;pos=target;continue;
        }
        if(count&0xc0U)return false;
        if(!count){if(!jumped)cursor=pos;return true;}
        if(count>p.size()-pos || used+(used?1U:0U)+count>maximum_name)return false;
        if(used)out[used++]='.';
        for(unsigned i=0;i<count;++i){
            const char c=static_cast<char>(p[pos++]);
            if(!alpha(c)&&c!='-'&&c!='_')return false;
            out[used++]=lower(c);
        }
    }
    return false;
}
}
bool valid_name(std::string_view name){
    return network::valid_hostname(name);
}
std::size_t query(std::string_view name,std::uint16_t id,std::span<std::uint8_t> out){
    if(!valid_name(name))return 0;
    name=trim(name);if(out.size()<name.size()+18)return 0;
    std::fill_n(out.begin(),12,std::uint8_t{0});put(out,0,id);put(out,2,0x0100);put(out,4,1);
    std::size_t cursor=12,start=0;
    for(std::size_t end=0;end<=name.size();++end){
        if(end!=name.size()&&name[end]!='.')continue;
        out[cursor++]=static_cast<std::uint8_t>(end-start);
        for(std::size_t i=start;i<end;++i)out[cursor++]=static_cast<std::uint8_t>(lower(name[i]));
        start=end+1;
    }
    out[cursor++]=0;put(out,cursor,1);put(out,cursor+2,1);return cursor+4;
}
Result response(std::span<const std::uint8_t> p,std::uint16_t id,std::string_view name,Answer& out){
    out={};
    if(p.size()<12||p.size()>maximum_packet||!valid_name(name))return Result::malformed;
    if(u16(p,0)!=id)return Result::unrelated;
    const auto flags=u16(p,2);
    if(!(flags&0x8000U)||(flags&0x7800U)||u16(p,4)!=1)return Result::malformed;
    std::size_t cursor=12;Name question{};
    if(!name_at(p,cursor,question)||cursor+4>p.size())return Result::malformed;
    if(!equal(question.data(),name)||u16(p,cursor)!=1||u16(p,cursor+2)!=1)return Result::unrelated;
    cursor+=4;
    if(flags&0x0200U)return Result::truncated;
    if((flags&15U)==3)return Result::not_found;
    if(flags&15U)return Result::server_error;
    // Scan records without an allocation or recursion. Only answer records may
    // supply addresses; unrelated additional-section glue is never accepted.
    const auto answers=u16(p,6);
    const auto records=std::uint32_t{answers}+u16(p,8)+u16(p,10);
    if(records>64)return Result::malformed;
    const auto first=cursor;
    Name owner{},target{};auto canonical=question;std::uint32_t ttl=0xffffffffU;
    bool followed=false;
    for(unsigned chain=0;chain<9;++chain){
        cursor=first;bool changed=false,found=false;Address address{};std::uint32_t answer_ttl{};
        for(std::uint32_t i=0;i<records;++i){
            if(!name_at(p,cursor,owner)||cursor+10>p.size())return Result::malformed;
            const auto type=u16(p,cursor),cls=u16(p,cursor+2),length=u16(p,cursor+8);
            const auto record_ttl=u32(p,cursor+4);cursor+=10;
            if(length>p.size()-cursor)return Result::malformed;
            if(i<answers&&cls==1&&equal(owner.data(),canonical.data())){
                if(type==1){
                    if(length!=4)return Result::malformed;
                    std::copy_n(p.begin()+cursor,4,address.begin());found=true;answer_ttl=record_ttl;
                }else if(type==5){
                    std::size_t end=cursor;
                    const auto previous=target;
                    if(!name_at(p,end,target)||end!=cursor+length||!valid_name(target.data()))return Result::malformed;
                    if(changed&&!equal(previous.data(),target.data()))return Result::malformed;
                    if(equal(target.data(),canonical.data()))return Result::malformed;
                    changed=true;ttl=std::min(ttl,record_ttl);
                }
            }
            cursor+=length;
        }
        if(cursor!=p.size())return Result::malformed;
        if(changed&&found)return Result::malformed;
        if(found){out.address=address;out.canonical=canonical;out.ttl=std::min(ttl,answer_ttl);return Result::answer;}
        if(!changed){
            if(followed){out.canonical=canonical;out.ttl=ttl;return Result::alias;}
            return Result::not_found;
        }
        canonical=target;followed=true;
    }
    return Result::malformed;
}
}
