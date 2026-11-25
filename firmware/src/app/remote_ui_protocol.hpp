#pragma once
#include <calc/input_policy.hpp>
#include <array>
#include <cstdint>
#include <string_view>

namespace calc::remote_ui {
// Capture service with optional test input, single foreground consumer. No
// filesystem, arbitrary launch or held-key commands. Input is disabled by default.
class Protocol {
public:
    using Reply=void(*)(void*,std::uint32_t,std::uint32_t,const char*);
    using Capture=bool(*)(void*,std::uint32_t,std::uint32_t);
    Protocol(Reply reply,Capture capture,void* context,bool input_enabled=false)
        :reply_(reply),capture_(capture),context_(context),input_enabled_(input_enabled){}
    void cancel() {
        active_=false;
        // Once a press was delivered, preserve its release even if USB vanishes.
        // Discard only taps whose press has not reached the application.
        if(pending_!=1) pending_=0;
        length_=0; discard_=false;
    }
    [[nodiscard]] bool active() const {return active_;}
    void tick(std::uint64_t now,bool connected) {
        if(!connected || (active_ && now-last_>=30000)) cancel();
    }
    void feed(char c,std::uint64_t now,bool available=true) {
        if(c=='\r') return;
        if(c!='\n') {
            if(length_<line_.size() && !discard_) line_[length_++]=c;
            else discard_=true;
            return;
        }
        if(!discard_) dispatch({line_.data(),length_},now,available);
        length_=0; discard_=false;
    }
    bool take(input::Event& event,std::uint64_t now) {
        if(pending_==0) return false;
        event={}; event.code=code_; event.modifiers=modifiers_;
        event.timestamp_microseconds=now;
        event.state=pending_==2 ? input::PhysicalState::pressed : input::PhysicalState::released;
        if(--pending_==0 && active_) reply_(context_,token_,key_sequence_,"KEY_DONE");
        return true;
    }
private:
    static bool hex(std::string_view text,std::uint32_t& value) {
        if(text.empty() || text.size()>8) return false;
        value=0;
        for(char c:text) {
            unsigned n=c>='0' && c<='9' ? c-'0' : c>='a' && c<='f' ? c-'a'+10 :
                c>='A' && c<='F' ? c-'A'+10 : 16;
            if(n==16) return false;
            value=(value<<4)|n;
        }
        return true;
    }
    void dispatch(std::string_view line,std::uint64_t now,bool available) {
        std::array<std::string_view,6> words{}; unsigned count=0;
        while(!line.empty()) {
            if(count==words.size()) return;
            const auto end=line.find(' '); words[count++]=line.substr(0,end);
            if(end==std::string_view::npos) break;
            line.remove_prefix(end+1);
        }
        std::uint32_t token{},sequence{};
        if(count<4 || words[0]!="PUI1" || words[1].size()!=8 || !hex(words[1],token) ||
            token==0 || !hex(words[2],sequence)) return;
        auto reply=[&](const char* message){reply_(context_,token,sequence,message);};
        if(words[3]=="OPEN" && count==4 && sequence==0) {
            if(active_ || pending_!=0 || !available) {reply("ERR BUSY");return;}
            active_=true; token_=token; next_=1; last_=now; reply("OK OPEN");return;
        }
        if(!active_ || token!=token_) {reply("ERR SESSION");return;}
        if(sequence!=next_ || sequence==0xffffffffU) {reply("ERR SEQUENCE");return;}
        ++next_; last_=now;
        if(words[3]=="CLOSE" && count==4) {cancel();reply("OK CLOSED");return;}
        if(pending_!=0) {reply("ERR KEY_PENDING");return;}
        if(words[3]=="CAPS" && count==4) {
            reply(input_enabled_ ? "OK CAPS SNAP KEY" : "OK CAPS SNAP");return;
        }
        if(words[3]=="SNAP" && count==4) {
            reply(capture_(context_,token,sequence) ? "OK SNAP" : "ERR CAPTURE");return;
        }
        std::uint32_t code{},mods{};
        if(words[3]=="KEY" && !input_enabled_) {reply("ERR DISABLED");return;}
        if(words[3]=="KEY" && count==6 && hex(words[4],code) && hex(words[5],mods) &&
            code<=255 && mods<=7 && input::modifier_for_code(static_cast<std::uint8_t>(code))==0 &&
            (input::is_printable(static_cast<std::uint8_t>(code)) ||
                input::mapped_key(static_cast<std::uint8_t>(code))!=CALC_KEY_NONE)) {
            code_=static_cast<std::uint8_t>(code); modifiers_=mods;
            key_sequence_=sequence; pending_=2;reply("OK KEY");return;
        }
        reply("ERR COMMAND");
    }
    Reply reply_; Capture capture_; void* context_;
    std::array<char,96> line_{}; std::size_t length_{};
    std::uint32_t token_{},next_{},key_sequence_{},modifiers_{};
    std::uint64_t last_{}; std::uint8_t code_{},pending_{};
    bool active_{},discard_{};
    const bool input_enabled_;
};
}
