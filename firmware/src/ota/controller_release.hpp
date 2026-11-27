#pragma once
#include "ota/format.hpp"

namespace picoos::ota::controller {
// Signed channel pointer, scoped to the CPI2.0 PU/1 controller layout.
using Descriptor = std::array<uint8_t,112>;
inline bool valid(const Descriptor& d) {
    auto size=le32(d.data()+12);
    if(std::memcmp(d.data(),"PCCTRL01",8) || (le32(d.data()+8)>>8)!=0x535401 ||
       size<296 || size>40+55*1024 || (size&1))return false;
    const auto hash=calc::capp::sha256(std::span(d).first(48));
    return uECC_verify(public_key.data(),hash.data(),d.data()+48)!=0;
}
inline bool matches_package(const Descriptor& d, const uint8_t* p){
    return le32(p)==0x46554350 && le32(p+4)==1 && le32(p+8)==40 &&
           le32(p+12)==0x410 && le32(p+16)==1 && le32(p+20)==0x08002000 &&
           le32(p+24)==le32(d.data()+12)-40 && le32(p+32)==le32(d.data()+8);
}
}
