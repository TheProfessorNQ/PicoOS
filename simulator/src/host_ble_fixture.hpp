#pragma once
#include "host_ble_data.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
namespace calc::sim {
// Explicit virtual-peer script, timed from first advertising. No real radio.
class HostBleFixture final {
public:
    explicit HostBleFixture(HostBleData& host):host_(host){}
    bool load(const std::filesystem::path& path,const std::filesystem::path& trace){
        std::error_code error;
        const auto source=std::filesystem::weakly_canonical(path,error);if(error)return false;
        const auto destination=std::filesystem::weakly_canonical(trace,error);
        if(error || trace.empty() || source==destination)return false;
        std::ifstream in(path);if(!in)return false;
        std::vector<Step> steps;std::string line;
        while(std::getline(in,line)){
            if(line.empty() || line[0]=='#')continue;
            if(line.size()>128 || steps.size()==256)return false;
            std::istringstream fields(line);Step step{};std::string hex,extra;
            if(!(fields>>step.ms>>step.command) || step.ms>600000 || (!steps.empty() && step.ms<steps.back().ms))return false;
            if(step.command=="WRITE"){
                if(!(fields>>hex) || hex.size()>40 || hex.size()%2)return false;
                const auto digit=[](char c)->int {if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;};
                for(std::size_t i=0;i<hex.size();i+=2){const auto a=digit(hex[i]),b=digit(hex[i+1]);if(a<0||b<0)return false;step.bytes.push_back(static_cast<std::uint8_t>(a*16+b));}
            }else if(step.command!="CONNECT" && step.command!="SUBSCRIBE" && step.command!="UNSUBSCRIBE" &&
                     step.command!="READ" && step.command!="DRAIN" && step.command!="DISCONNECT" && step.command!="RADIO_OFF")return false;
            if(fields>>extra)return false;
            steps.push_back(std::move(step));
        }
        if(!in.eof() || steps.empty() || trace.empty())return false;
        trace_.open(trace,std::ios::trunc);if(!trace_)return false;
        steps_=std::move(steps);next_=0;started_=false;return true;
    }
    void poll(std::uint64_t now){
        host_.poll();if(steps_.empty())return;
        if(!started_){if(!host_.advertising())return;start_=now;session_=host_.session();started_=true;}
        if(host_.session()!=session_){steps_.clear();return;} // Never leak scripted bytes into another app.
        while(next_<steps_.size() && now-start_>=steps_[next_].ms){
            const auto& step=steps_[next_++];trace_<<step.ms<<' '<<step.command<<' ';
            if(step.command=="CONNECT")trace_<<(host_.connect()?"OK":"REFUSED");
            else if(step.command=="SUBSCRIBE" || step.command=="UNSUBSCRIBE")trace_<<static_cast<unsigned>(host_.subscribe(step.command=="SUBSCRIBE"));
            else if(step.command=="WRITE")trace_<<static_cast<unsigned>(host_.write(step.bytes));
            else if(step.command=="READ")bytes(host_.read());
            else if(step.command=="DRAIN"){
                calc::bluetooth::data::Packet p{};unsigned count{};
                while(host_.take_notification(p)){if(count++)trace_<<',';bytes(p);}if(!count)trace_<<"EMPTY";
            }else if(step.command=="DISCONNECT"){host_.disconnect();trace_<<"OK";}
            else {host_.radio_off();trace_<<"OK";}
            trace_<<'\n';trace_.flush();
        }
    }
private:
    void bytes(const calc::bluetooth::data::Packet& p){
        static constexpr char hex[]="0123456789ABCDEF";
        trace_<<static_cast<unsigned>(p.size)<<':';for(unsigned i=0;i<p.size;++i)trace_<<hex[p.bytes[i]>>4]<<hex[p.bytes[i]&15];
    }
    struct Step {std::uint64_t ms{};std::string command;std::vector<std::uint8_t> bytes;};
    HostBleData& host_;std::vector<Step> steps_;std::ofstream trace_;std::size_t next_{};
    std::uint64_t start_{};std::uint32_t session_{};bool started_{};
};
}
