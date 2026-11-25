#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <string_view>

namespace calc::network {
inline bool valid_hostname(std::string_view name) {
    if(!name.empty()&&name.back()=='.')name.remove_suffix(1);
    if(name.empty()||name.size()>253)return false;
    const auto alpha=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');};
    std::size_t start=0;
    for(std::size_t end=0;end<=name.size();++end){
        if(end!=name.size()&&name[end]!='.')continue;
        if(end==start||end-start>63||!alpha(name[start])||!alpha(name[end-1]))return false;
        for(std::size_t i=start;i<end;++i)if(!alpha(name[i])&&name[i]!='-')return false;
        start=end+1;
    }
    return true;
}
inline bool host_ipv4(std::string_view text,std::array<std::uint8_t,4>& out) {
    std::array<std::uint8_t,4> parsed{};std::size_t field=0,digits=0;unsigned value=0;
    for(std::size_t i=0;i<=text.size();++i){
        const char c=i<text.size()?text[i]:'.';
        if(c>='0'&&c<='9'){value=value*10U+static_cast<unsigned>(c-'0');if(++digits>3||value>255)return false;}
        else if(c=='.'&&digits&&field<4){parsed[field++]=static_cast<std::uint8_t>(value);digits=value=0;}
        else return false;
    }
    if(field!=4||parsed==std::array<std::uint8_t,4>{})return false;
    out=parsed;return true;
}
// App profile storage uses a bounded, canonical name, also used as the SSH
// trust identity. DNS addresses may change; the stored identity must not.
template<std::size_t N> bool assign_host(std::array<char,N>& out,std::string_view text) {
    if(text.empty()||text.size()>=N)return false;
    const bool numeric=std::all_of(text.begin(),text.end(),[](char c){return (c>='0'&&c<='9')||c=='.';});
    std::array<std::uint8_t,4> ip{};
    if(numeric?!host_ipv4(text,ip):!valid_hostname(text))return false;
    if(!numeric&&text.back()=='.')text.remove_suffix(1);
    out={};
    std::transform(text.begin(),text.end(),out.begin(),[](char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;});
    return true;
}
}
