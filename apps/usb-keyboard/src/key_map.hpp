#pragma once
#include <calc/api.h>
#include <array>
#include <cstdint>

namespace keyboard_app {
struct Key { std::uint8_t usage{},modifiers{}; };
inline Key map(const CalcInputEvent& e,bool host_caps){
    Key key{};
    if(e.modifiers&CALC_INPUT_MODIFIER_CONTROL)key.modifiers|=1;
    if(e.modifiers&CALC_INPUT_MODIFIER_ALT)key.modifiers|=4;
    const auto cp=e.codepoint;
    if(e.key==CALC_KEY_NONE){
        if(cp>='a' && cp<='z'){key.usage=static_cast<std::uint8_t>(4+cp-'a');if(host_caps)key.modifiers|=2;}
        else if(cp>='A' && cp<='Z'){key.usage=static_cast<std::uint8_t>(4+cp-'A');if(!host_caps)key.modifiers|=2;}
        else{
            constexpr char plain[]="1234567890-=[]\\;'`,./ ";
            constexpr char shifted[]="!@#$%^&*()_+{}|:\"~<>? ";
            constexpr std::array<std::uint8_t,22> usages{30,31,32,33,34,35,36,37,38,39,45,46,47,48,49,51,52,53,54,55,56,44};
            for(std::size_t i=0;i<usages.size();++i){
                if(cp==static_cast<unsigned char>(plain[i])){key.usage=usages[i];break;}
                if(cp==static_cast<unsigned char>(shifted[i])){key.usage=usages[i];key.modifiers|=2;break;}
            }
        }
        return key;
    }
    switch(e.key){
        case CALC_KEY_CONFIRM:key.usage=40;break;
        case CALC_KEY_BACK:key.usage=41;break;
        case CALC_KEY_BACKSPACE:key.usage=42;break;
        case CALC_KEY_TAB:key.usage=43;break;
        case CALC_KEY_MENU:key.usage=58;break;
        case CALC_KEY_FUNCTION_2:case CALC_KEY_FUNCTION_3:case CALC_KEY_FUNCTION_4:
        case CALC_KEY_FUNCTION_5:case CALC_KEY_FUNCTION_6:case CALC_KEY_FUNCTION_7:
        case CALC_KEY_FUNCTION_8:case CALC_KEY_FUNCTION_9:
            key.usage=static_cast<std::uint8_t>(59+e.key-CALC_KEY_FUNCTION_2);break;
        case CALC_KEY_HOME:key.usage=74;break;
        case CALC_KEY_DELETE:key.usage=76;break;
        case CALC_KEY_END:key.usage=77;break;
        case CALC_KEY_RIGHT:key.usage=79;break;
        case CALC_KEY_LEFT:key.usage=80;break;
        case CALC_KEY_DOWN:key.usage=81;break;
        case CALC_KEY_UP:key.usage=82;break;
        default:break;
    }
    // Shift is consumed by green-label keys; preserve it for arrows/selecting.
    if(e.key>=CALC_KEY_UP && e.key<=CALC_KEY_RIGHT && (e.modifiers&CALC_INPUT_MODIFIER_SHIFT))key.modifiers|=2;
    return key;
}
class HeldKeys {
public:
    void clear(){entries_={};}
    bool event(const CalcInputEvent& e,bool caps){
        if(e.type!=CALC_INPUT_EVENT_KEY_DOWN && e.type!=CALC_INPUT_EVENT_KEY_UP)return false;
        // Remember press-time identity/modifiers; repeated down never adds a key.
        for(auto& entry:entries_)if(entry.used && entry.key==e.key && entry.cp==e.codepoint){
            if(e.type==CALC_INPUT_EVENT_KEY_UP){entry={};return true;}return false;
        }
        if(e.type==CALC_INPUT_EVENT_KEY_UP)return false;
        auto mapped=map(e,caps);if(!mapped.usage)return false;
        for(auto& entry:entries_)if(!entry.used){entry={true,e.key,e.codepoint,mapped};return true;}
        return false; // Six-key rollover: excess keys are ignored until released/repressed.
    }
    CalcKeyboardReport report()const{
        CalcKeyboardReport report{};unsigned i=0;
        for(const auto& e:entries_)if(e.used){
            // Distinct printed identities may map to the same physical usage.
            bool duplicate=false;for(unsigned j=0;j<i;++j)if(report.keys[j]==e.mapped.usage)duplicate=true;
            if(!duplicate)report.keys[i++]=e.mapped.usage;
            report.modifiers|=e.mapped.modifiers;
        }
        return report;
    }
private:
    struct Entry{bool used{};std::uint32_t key{},cp{};Key mapped{};};
    std::array<Entry,6> entries_{};
};
}
