#pragma once
#include <calc/versioned_settings.hpp>

namespace scanner {
class Labels {
    using Mac = std::array<std::uint8_t,6>;
    static constexpr unsigned width=24, stride=6+width, capacity=64*stride;
public:
    explicit Labels(const CalcFilesApi* files):store_(files,"device-labels.bin") {}
    void load() {
        const auto record=store_.load();
        if(record.state==calc::sdk::SettingsLoadState::missing) {writable_=true;return;}
        if(record.state!=calc::sdk::SettingsLoadState::loaded || record.schema!=1 ||
           record.payload.size()%stride) return;
        std::copy(record.payload.begin(),record.payload.end(),data_.begin());
        size_=record.payload.size();writable_=true;
    }
    std::string_view get(const Mac& mac) const {
        const auto pos=find(mac);
        if(pos==size_) return {};
        const auto* p=reinterpret_cast<const char*>(data_.data()+pos+6);
        return {p,static_cast<std::size_t>(std::find(p,p+width,'\0')-p)};
    }
    CalcResult set(const Mac& mac,std::string_view name) {
        if(!writable_) return CALC_ERROR_IO;
        if(mac==Mac{} || name.size()>width ||
           !std::all_of(name.begin(),name.end(),[](char c){return c>=' ' && c<='~';}))
            return CALC_ERROR_INVALID_ARGUMENT;
        if(get(mac)==name) return CALC_OK;
        const auto pos=find(mac);
        if(pos==capacity) return CALC_ERROR_NO_SPACE;
        auto next=data_;
        auto bytes=size_;
        if(name.empty()) {
            std::move(next.begin()+pos+stride,next.begin()+bytes,next.begin()+pos);
            bytes-=stride;
        } else {
            std::copy(mac.begin(),mac.end(),next.begin()+pos);
            std::fill_n(next.begin()+pos+6,width,std::uint8_t{});
            std::copy(name.begin(),name.end(),next.begin()+pos+6);
            if(pos==size_) bytes+=stride;
        }
        const auto r=store_.save(1,{next.data(),bytes});
        if(r==CALC_OK) {data_=next;size_=bytes;}
        return r;
    }
private:
    std::size_t find(const Mac& mac) const {
        for(std::size_t pos=0;pos<size_;pos+=stride)
            if(std::equal(mac.begin(),mac.end(),data_.begin()+pos)) return pos;
        return size_;
    }
    calc::sdk::VersionedSettings<capacity> store_;
    std::array<std::uint8_t,capacity> data_{};
    std::size_t size_{};
    bool writable_{};
};
}
