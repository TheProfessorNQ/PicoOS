#pragma once
#include <calc/ble_data_server.hpp>
#include <algorithm>
namespace calc::bluetooth::data {
// BTstack v1 ATT database encoder. Only bounded app declarations are accepted;
// applications never provide raw ATT records, handles, callbacks or permissions.
// Lifetime extends through the final disconnect. Handles >=256 belong to this
// single registered resident dispatcher, not to app code.
struct Database final {
    std::array<std::uint8_t,3072> bytes{};
    std::array<std::uint16_t,CALC_BLE_GATT_MAX_CHARACTERISTICS> values{},cccds{};
    std::size_t size{};
    bool build(const CalcBleGattProfile& p,std::span<const std::uint8_t> base){
        if(!valid_profile(p) || base.empty() || base[0]!=1)return false;
        bytes.fill(0);values.fill(0);cccds.fill(0);size=1;bytes[0]=1;
        // Preserve only GAP from the default resident database. No app-specific
        // service (nor unrelated HID service) leaks into this app's discovery.
        for(std::size_t at=1;at+8<=base.size();){
            const auto n=static_cast<unsigned>(base[at]|(base[at+1]<<8));
            if(n<8 || n>base.size()-at)return false;
            if(at>1 && base[at+6]==0 && base[at+7]==0x28)break;
            if(size+n+2>bytes.size())return false;
            std::copy_n(base.data()+at,n,bytes.data()+size);size+=n;at+=n;
        }
        std::uint16_t handle=256;
        auto record=[&](std::uint16_t flags,std::span<const std::uint8_t> uuid,std::span<const std::uint8_t> value){
            const auto n=6+uuid.size()+value.size();if(size+n+2>bytes.size())return false;
            auto word=[&](unsigned v){bytes[size++]=static_cast<std::uint8_t>(v);bytes[size++]=static_cast<std::uint8_t>(v>>8);};
            word(static_cast<unsigned>(n));word(flags);word(handle++);
            for(auto b:uuid)bytes[size++]=b;
            for(auto b:value)bytes[size++]=b;
            return true;
        };
        constexpr std::uint8_t primary[]{0,0x28},declaration[]{3,0x28},cccd[]{2,0x29};
        for(unsigned s=0;s<p.service_count;++s){
            std::array<std::uint8_t,16> uuid{};std::reverse_copy(p.services[s],p.services[s]+16,uuid.begin());
            if(!record(2,primary,uuid))return false;
            for(unsigned i=0;i<p.characteristic_count;++i){const auto& c=p.characteristics[i];if(c.service!=s)continue;
                std::reverse_copy(c.uuid,c.uuid+16,uuid.begin());
                std::array<std::uint8_t,19> decl{};decl[0]=c.properties;decl[1]=static_cast<std::uint8_t>(handle+1);decl[2]=static_cast<std::uint8_t>((handle+1)>>8);
                std::copy(uuid.begin(),uuid.end(),decl.begin()+3);
                if(!record(2,declaration,decl))return false;
                values[i]=handle;
                // 0x100 dynamic / 0x200 UUID128; wire read/write properties only.
                if(!record(static_cast<std::uint16_t>(0x300|(c.properties&14)),uuid,{}))return false;
                if(c.properties&CALC_BLE_GATT_NOTIFY){cccds[i]=handle;const std::uint8_t zero[]{0,0};if(!record(0x10e,cccd,zero))return false;}
                for(unsigned j=0;j<p.descriptor_count;++j){const auto& d=p.descriptors[j];if(d.characteristic!=i)continue;
                    std::reverse_copy(d.uuid,d.uuid+16,uuid.begin());
                    if(!record(0x202,uuid,{d.value,d.value_size}))return false;
                }
            }
        }
        size+=2;return true;
    }
};
}
