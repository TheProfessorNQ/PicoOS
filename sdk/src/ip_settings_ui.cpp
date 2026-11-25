#include <calc/ip_settings_ui.hpp>
#include <cstdio>
namespace calc::network {
namespace {constexpr auto bg=CALC_COLOR_RGB(9,13,25);}
IpLeaseView::IpLeaseView(IpBackend backend,bool diagnostics):backend_(backend){
    for(std::size_t i=0;i<names_.size();++i){form_.add(names_[i]);form_.add(values_[i]);}
    form_.add(back_);
    if(backend_.diagnostics){back_.set_size(142,28);back_.set_text("Back");form_.add(switch_);}
    if(backend_.test_link_mode)form_.add(mode_button_);
    form_.add(hint_);
    set_mode(diagnostics);poll();
}
void IpLeaseView::set_mode(bool diagnostics){
    diagnostics_=diagnostics && backend_.diagnostics;full_=true;
    mode_pending_=false;mode_failed_=false;
    constexpr const char* lease_names[]{"Connection","Lease length","Lease left","Renew in","Renewals","DHCP state"};
    constexpr const char* link_names[]{"Physical link","Chip / PHY / MR","Registers","Link changes","Read errors","OS resets"};
    for(std::size_t i=0;i<names_.size();++i)names_[i].set_text(diagnostics_?link_names[i]:lease_names[i]);
    switch_.set_text(diagnostics_?"Lease status":"Link details");
    mode_button_.set_visible(diagnostics_ && backend_.test_link_mode);
    mode_controls();
}
void IpLeaseView::mode_controls(){
    if(!diagnostics_ || !backend_.test_link_mode){hint_.set_text("F2: SWITCH VIEW   ESC: BACK");return;}
    const auto mode=mode_pending_?candidate_:backend_.diagnostics(backend_.context).test_mode;
    const char* text=mode_pending_?
        (mode==EthernetLinkMode::fixed100_half?"Apply 100 Mbps HALF? Enter":mode==EthernetLinkMode::fixed10_half?"Apply 10 Mbps HALF? Enter":"Restore AUTO? Enter"):
        (mode==EthernetLinkMode::fixed100_half?"Test mode: 100 Mbps HALF":mode==EthernetLinkMode::fixed10_half?"Default: 10 Mbps HALF":"Test mode: AUTO");
    mode_button_.set_text(text);
    hint_.set_text(mode_failed_?"MODE FAILED; REBOOT TO RESTORE":mode_pending_?
        "ENTER: RECONNECT  F3: NEXT  ESC: CANCEL":"F3: MODE   BOOT/SAVE: 10 Mbps HALF");
}
void IpLeaseView::choose_link_mode(){
    const auto previous=mode_pending_?candidate_:backend_.diagnostics(backend_.context).test_mode;
    candidate_=previous==EthernetLinkMode::automatic?EthernetLinkMode::fixed100_half:
        previous==EthernetLinkMode::fixed100_half?EthernetLinkMode::fixed10_half:EthernetLinkMode::automatic;
    mode_pending_=true;mode_failed_=false;mode_controls();
}
bool IpLeaseView::poll(){
    std::array<std::array<char,32>,6> next{};
    if(diagnostics_){
        const auto d=backend_.diagnostics(backend_.context);
        const bool read_ok=d.sampled && d.result==CALC_OK && d.version==4;
        const char* link=!d.sampled?"WAITING FOR SAMPLE":d.result==CALC_ERROR_WOULD_BLOCK?"BUS BUSY":
            d.result!=CALC_OK?"CHIP READ ERROR":d.version!=4?"CHIP ID ERROR":
            !(d.phy&0x80U)?"PHY HELD IN RESET":!(d.phy&1U)?"DOWN":
            (d.phy&2U)?((d.phy&4U)?"100 Mbps FULL":"100 Mbps HALF"):
                        ((d.phy&4U)?"10 Mbps FULL":"10 Mbps HALF");
        std::snprintf(next[0].data(),32,"%s",link);
        if(d.sampled && d.result==CALC_OK)
            std::snprintf(next[1].data(),32,"%02X / %02X / %02X",unsigned(d.version),unsigned(d.phy),unsigned(d.mode));
        else std::snprintf(next[1].data(),32,"ERR %ld",static_cast<long>(d.result));
        std::snprintf(next[2].data(),32,"%s (bad %lu)",!read_ok?"UNKNOWN":d.registers_match?"MATCH":"MISMATCH",
            static_cast<unsigned long>(d.register_mismatches));
        std::snprintf(next[3].data(),32,"%lu",static_cast<unsigned long>(d.link_changes));
        std::snprintf(next[4].data(),32,"%lu",static_cast<unsigned long>(d.read_errors));
        std::snprintf(next[5].data(),32,"H:%lu S:%lu P:%lu",static_cast<unsigned long>(d.hard_resets),static_cast<unsigned long>(d.soft_resets),static_cast<unsigned long>(d.phy_resets));
    }else{
    if(backend_.status)backend_.status(backend_.context,next[0].data(),next[0].size());
    const auto lease=backend_.lease?backend_.lease(backend_.context):DhcpClient::Status{};
    const bool automatic=backend_.settings && backend_.settings->dhcp;
    auto duration=[&](std::size_t row,std::uint32_t seconds){
        if(!automatic || !lease.active){std::snprintf(next[row].data(),32,"--");return;}
        std::snprintf(next[row].data(),32,"%lud %02lu:%02lu:%02lu",
            static_cast<unsigned long>(seconds/86400),static_cast<unsigned long>((seconds/3600)%24),
            static_cast<unsigned long>((seconds/60)%60),static_cast<unsigned long>(seconds%60));
    };
    duration(1,lease.lease_seconds);duration(2,lease.remaining_seconds);duration(3,lease.renew_in_seconds);
    const char* state="STOPPED";
    switch(lease.state){
        case DhcpClient::State::stopped:break;
        case DhcpClient::State::selecting:state="FINDING SERVER";break;
        case DhcpClient::State::requesting:state="REQUESTING ADDRESS";break;
        case DhcpClient::State::bound:state=lease.active?"BOUND":"LEASE EXPIRED";break;
        case DhcpClient::State::renewing:state="RENEWING";break;
        case DhcpClient::State::rebinding:state="REBINDING";break;
    }
    if(automatic && lease.active && (lease.state==DhcpClient::State::renewing || lease.state==DhcpClient::State::rebinding))
        std::snprintf(next[3].data(),32,"IN PROGRESS");
    if(automatic)std::snprintf(next[4].data(),32,"%lu",static_cast<unsigned long>(lease.renewals));
    else std::snprintf(next[4].data(),32,"--");
    std::snprintf(next[5].data(),32,"%s",automatic?state:"STATIC ADDRESS");
    }
    bool changed=false;
    for(std::size_t i=0;i<next.size();++i)if(next[i]!=text_[i]){
        text_[i]=next[i];values_[i].set_text(text_[i].data());changed=true;
    }
    return changed;
}
bool IpLeaseView::handle(const CalcInputEvent& event){
    if(diagnostics_ && backend_.test_link_mode){
        if(event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_FUNCTION_3){choose_link_mode();return false;}
        if(mode_pending_){
            if(event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_BACK){mode_pending_=false;mode_controls();}
            else if(event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_CONFIRM){
                const auto result=backend_.test_link_mode(backend_.context,candidate_);
                mode_pending_=false;mode_failed_=result!=CALC_OK;mode_controls();poll();
            }
            // Confirmation owns Enter/Escape; Backspace never cancels.
            return false;
        }
    }
    if(event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_FUNCTION_2 && backend_.diagnostics){
        set_mode(!diagnostics_);poll();return false;
    }
    const auto result=form_.handle(event);
    if(result.action==ui::Action::activated && result.control_id==42){choose_link_mode();return false;}
    if(result.action==ui::Action::activated && result.control_id==41){set_mode(!diagnostics_);poll();return false;}
    return result.action==ui::Action::cancelled || (result.action==ui::Action::activated && result.control_id==40);
}
CalcResult IpLeaseView::draw(const sdk::Canvas& canvas){
    CalcResult result=CALC_OK;
    if(full_){
        result=canvas.clear(bg);
        if(result==CALC_OK)result=canvas.text(12,10,diagnostics_?"ETHERNET LINK":"ETHERNET LEASE",CALC_COLOR_RGB(16,108,255),2);
        if(result==CALC_OK)result=form_.draw(canvas);
        if(!diagnostics_ || !backend_.test_link_mode){
            if(result==CALC_OK)result=canvas.text(12,236,diagnostics_?"Read-only; sampled once per second.":"Confirmed server replies only.",CALC_COLOR_RGB(151,163,184));
            if(result==CALC_OK)result=canvas.text(12,250,diagnostics_?"Counts since boot; H=pin S=software.":"Count resets on reconnect/restart.",CALC_COLOR_RGB(151,163,184));
        }
    }else result=form_.draw_updates(canvas,bg);
    if(result==CALC_OK){full_=false;result=canvas.present();}
    return result;
}
IpEditor::IpEditor(const IpSettings& value,std::string_view title,IpBackend backend):value_(value),title_(title),backend_(backend){
    form_.add(automatic_);form_.add(ip_label_);form_.add(ip_);form_.add(mask_label_);form_.add(mask_);
    form_.add(gateway_label_);form_.add(gateway_);form_.add(dns_label_);form_.add(dns_);
    form_.add(save_);form_.add(cancel_);form_.add(message_);
    if(backend_.lease){save_.set_size(90,28);cancel_.set_bounds({114,238,90,28});form_.add(lease_button_);}
    automatic_.set_checked(value.dhcp);
    static_cast<void>(ip_.assign(ipv4_text(value.address).data()));
    static_cast<void>(mask_.assign(ipv4_text(value.mask).data()));
    static_cast<void>(gateway_.assign(ipv4_text(value.gateway).data()));
    static_cast<void>(dns_.assign(ipv4_text(value.dns).data()));
    enable_fields();
}
void IpEditor::open_lease(bool diagnostics){
    if(!backend_.lease)return;
    lease_view_.reset(new(std::nothrow) IpLeaseView(backend_,diagnostics));
    if(!lease_view_)message("NOT ENOUGH MEMORY FOR LEASE STATUS");
}
void IpEditor::enable_fields(){
    const bool enabled=!automatic_.checked();
    ip_.set_enabled(enabled);mask_.set_enabled(enabled);gateway_.set_enabled(enabled);dns_.set_enabled(enabled);
}
IpEditor::Action IpEditor::handle(const CalcInputEvent& event){
    if(lease_view_){
        if(lease_view_->handle(event)){lease_view_.reset();full_=true;}
        return Action::none;
    }
    if(event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_MENU && backend_.lease){open_lease();return Action::none;}
    if(event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_FUNCTION_2 && backend_.diagnostics){open_lease(true);return Action::none;}
    const auto result=form_.handle(event);
    if(result.action==ui::Action::cancelled)return Action::cancel;
    if(result.action==ui::Action::changed && result.control_id==1)enable_fields();
    if(result.action!=ui::Action::activated)return Action::none;
    if(result.control_id==13){open_lease();return Action::none;}
    if(result.control_id==11)return Action::cancel;
    if(result.control_id==10){
        auto next=value_;next.dhcp=automatic_.checked();
        if(!next.dhcp){
            if(!parse_ipv4(ip_.text(),next.address) || !parse_ipv4(mask_.text(),next.mask) ||
                !parse_ipv4(gateway_.text(),next.gateway) || !parse_ipv4(dns_.text(),next.dns)){
                message("USE FOUR NUMBERS, E.G. 192.168.2.10");return Action::none;
            }
            if(const char* error=validate_ip(next)){message(error);return Action::none;}
        }
        value_=next;return Action::accept;
    }
    return Action::none;
}
CalcResult IpEditor::draw(const sdk::Canvas& canvas){
    if(lease_view_)return lease_view_->draw(canvas);
    CalcResult result=CALC_OK;
    if(full_){
        result=canvas.clear(bg);
        if(result==CALC_OK)result=canvas.text(12,10,title_,CALC_COLOR_RGB(16,108,255),2);
        if(result==CALC_OK)result=form_.draw(canvas);
        if(result==CALC_OK)result=canvas.text(12,307,backend_.diagnostics?"F1: LEASE  F2: LINK  ESC: CANCEL":backend_.lease?"F1: LEASE   TAB: FOCUS   ESC: CANCEL":"TAB/ALT+TAB: FOCUS   ESC: CANCEL",CALC_COLOR_RGB(151,163,184));
    }else result=form_.draw_updates(canvas,bg);
    if(result==CALC_OK){full_=false;result=canvas.present();}return result;
}
}
