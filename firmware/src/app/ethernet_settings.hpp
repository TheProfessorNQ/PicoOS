#pragma once
#include "app/w5500_backend.hpp"
#include <calc/ip_settings_ui.hpp>
#include <cstdio>

namespace calc::app {
// Shell-owned SD/settings adapter. Polling also runs on the foreground task
// through Services; it never races the separate Wi-Fi maintenance owner.
class EthernetSettings final {
public:
    EthernetSettings(W5500Backend& backend,network::IpSettings& ip,
        network::w5500::NetworkConfiguration& configuration,WiredSettingsLoadResult& loaded,
        CalcResult& result,bool& storage,bool enabled,const char* path)
        :backend_(backend),ip_(ip),configuration_(configuration),loaded_(loaded),result_(result),
         storage_(storage),enabled_(enabled),path_(path){}
    network::IpBackend interface(){return {this,&ip_,
        [](void* c,const network::IpSettings& ip){return static_cast<EthernetSettings*>(c)->save(ip);},
        [](void* c,char* text,std::size_t size){static_cast<EthernetSettings*>(c)->status(text,size);},
        [](void* c){return static_cast<EthernetSettings*>(c)->backend_.lease_status();},
        [](void* c){return static_cast<EthernetSettings*>(c)->backend_.diagnostics();},
        [](void* c,network::EthernetLinkMode mode){return static_cast<EthernetSettings*>(c)->test_link_mode(mode);}};}
    void poll(){
        backend_.poll();
        if(ip_.dhcp){
            configuration_.ipv4_address=backend_.address().address;
            configuration_.subnet_mask=backend_.address().mask;configuration_.gateway=backend_.address().gateway;
        }
        const auto now=time_us_64()/1000U;
        if(now-last_status_>=1000){last_status_=now;refresh_status(cached_.data(),cached_.size());}
    }
private:
    CalcResult test_link_mode(network::EthernetLinkMode mode){
        if(!enabled_ || loaded_.status!=WiredSettingsLoadStatus::ready)return CALC_ERROR_INVALID_STATE;
        const auto tested=backend_.test_link_mode(mode);
        // Invalid requests do not erase a previously valid module status.
        if(tested!=CALC_ERROR_INVALID_ARGUMENT)result_=tested;
        refresh_status(cached_.data(),cached_.size());
        return tested;
    }
    CalcResult save(const network::IpSettings& ip){
        if(!storage_ || !enabled_)return CALC_ERROR_INVALID_STATE;
        const auto saved=save_wired_configuration(ip,path_);if(saved!=CALC_OK)return saved;
        ip_=ip;loaded_=load_wired_configuration(configuration_,path_,&ip_);
        if(loaded_.status!=WiredSettingsLoadStatus::ready)return CALC_ERROR_IO;
        result_=ip_.dhcp?backend_.initialize_dhcp(configuration_.mac_address):backend_.initialize(configuration_,1'000'000U,true,network::EthernetLinkMode::fixed10_half,ip_.dns);
        // Settings are saved even when an optional module is absent. Status
        // identifies the failed initialization; next boot or Save retries it.
        return CALC_OK;
    }
    void status(char* text,std::size_t size){
        std::snprintf(text,size,"%s",cached_.data());
    }
    void refresh_status(char* text,std::size_t size){
        if(!enabled_){std::snprintf(text,size,"LOCKED");return;}
        if(!storage_){std::snprintf(text,size,"SD UNAVAILABLE");return;}
        if(loaded_.status==WiredSettingsLoadStatus::missing){std::snprintf(text,size,"NOT CONFIGURED");return;}
        if(loaded_.status!=WiredSettingsLoadStatus::ready){std::snprintf(text,size,"CONFIG ERROR");return;}
        backend_.observe_link();
        if(result_!=CALC_OK || !backend_.module_ready() || backend_.addressing_result()!=CALC_OK){std::snprintf(text,size,"MODULE ERROR");return;}
        const auto link=backend_.diagnostics();
        if(link.result==CALC_ERROR_WOULD_BLOCK){std::snprintf(text,size,"BUS BUSY");return;}
        if(link.result!=CALC_OK){std::snprintf(text,size,"CHIP READ ERROR");return;}
        if(link.version!=network::w5500::chip_version){std::snprintf(text,size,"CHIP ID ERROR");return;}
        if(!link.registers_match){std::snprintf(text,size,"CHIP CONFIG LOST");return;}
        if((link.phy&1U)==0){std::snprintf(text,size,"NO LINK");return;}
        if(!backend_.available()){std::snprintf(text,size,"DHCP WAITING");return;}
        const auto address=network::ipv4_text(backend_.address().address);
        std::snprintf(text,size,"%s %s",ip_.dhcp?"AUTO":"FIX",address.data());
    }
    W5500Backend& backend_;
    network::IpSettings& ip_;
    network::w5500::NetworkConfiguration& configuration_;
    WiredSettingsLoadResult& loaded_;
    CalcResult& result_;
    bool& storage_;
    bool enabled_;
    const char* path_;
    std::uint64_t last_status_{};
    std::array<char,32> cached_{};
};
}
