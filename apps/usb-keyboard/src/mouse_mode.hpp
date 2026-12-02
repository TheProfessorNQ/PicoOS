#pragma once
#include <calc/api.h>
#include <cstdint>

namespace keyboard_app {
struct Motion { std::uint32_t buttons{};std::int32_t x{},y{}; };
class MouseMode {
public:
    bool active()const{return active_;}
    void set_active(bool active){active_=active;blocked_=held_;dirty_=initial_step_=false;next_=started_=0;}
    void start(){set_active(true);}
    void reset(){active_=toggle_held_=dirty_=initial_step_=false;held_=blocked_=0;next_=started_=0;}
    // Process before keyboard mapping: consume Ctrl+] and its TEXT/UP/repeat.
    bool toggle(const CalcInputEvent& e){
        if(e.key!=CALC_KEY_NONE || e.codepoint!=']')return false;
        if(e.type==CALC_INPUT_EVENT_KEY_UP){const bool consumed=toggle_held_;toggle_held_=false;return consumed;}
        if(toggle_held_)return true;
        if(e.type!=CALC_INPUT_EVENT_KEY_DOWN || !(e.modifiers&CALC_INPUT_MODIFIER_CONTROL))return false;
        toggle_held_=true;set_active(!active_);
        return true;
    }
    // Track physical mouse keys in either mode; blocked keys need a fresh press
    // after switching, so typematic cannot turn an old hold into a new action.
    bool event(const CalcInputEvent& e,std::uint64_t now){
        const auto bit=mask(e.key);
        if(!bit || (e.type!=CALC_INPUT_EVENT_KEY_DOWN && e.type!=CALC_INPUT_EVENT_KEY_UP))return false;
        const bool was_blocked=(blocked_&bit)!=0;
        const auto previous=held_;
        if(e.type==CALC_INPUT_EVENT_KEY_UP){held_&=~bit;blocked_&=~bit;}
        else held_|=bit;
        if(active_ && !was_blocked && held_!=previous){
            if(bit&15U){
                if(e.type==CALC_INPUT_EVENT_KEY_DOWN)initial_step_=true;
            }else dirty_=true;
            if(!(previous&15) && (held_&15)){started_=now;next_=now;}
        }
        return was_blocked;
    }
    bool poll(std::uint64_t now,Motion& out,bool allow_repeat=true){
        if(!active_)return false;
        const auto held=held_&~blocked_;
        const bool moving=(held&15)!=0 && (initial_step_ || (allow_repeat && now>=next_));
        initial_step_=false;
        if(!dirty_ && !moving)return false;
        out={};out.buttons=((held&16)?1u:0u)|((held&32)?2u:0u);
        if(moving){
            const int speed=now-started_>=1'500'000U?10:now-started_>=600'000U?6:3;
            out.x=((held&8)?speed:0)-((held&4)?speed:0);
            out.y=((held&2)?speed:0)-((held&1)?speed:0);
            next_=now+20'000U;
        }
        dirty_=false;return true;
    }
private:
    static std::uint32_t mask(std::uint32_t key){
        switch(key){case CALC_KEY_UP:return 1;case CALC_KEY_DOWN:return 2;
            case CALC_KEY_LEFT:return 4;case CALC_KEY_RIGHT:return 8;
            case CALC_KEY_CONFIRM:return 16;case CALC_KEY_ALT:return 32;default:return 0;}
    }
    bool active_{},toggle_held_{},dirty_{},initial_step_{};
    std::uint32_t held_{},blocked_{};
    std::uint64_t next_{},started_{};
};
}
