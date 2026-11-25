#include <calc/wifi_ui.hpp>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

namespace calc::wifi {
namespace {constexpr auto background=CALC_COLOR_RGB(9,13,25);}
CalcResult PasswordBox::draw(const sdk::Canvas& canvas) const {
    CalcDisplayApi masked{};masked.struct_size=sizeof(masked);
    masked.context=const_cast<sdk::Canvas*>(&canvas);masked.width=canvas.width();masked.height=canvas.height();
    masked.clear=[](void* c,CalcColor v){return static_cast<sdk::Canvas*>(c)->clear(v);};
    masked.fill_rectangle=[](void* c,std::int32_t x,std::int32_t y,std::uint32_t w,std::uint32_t h,CalcColor v){
        return static_cast<sdk::Canvas*>(c)->rectangle(x,y,w,h,v);};
    masked.draw_text=[](void* c,std::int32_t x,std::int32_t y,const char*,std::size_t n,CalcColor v,std::uint32_t scale){
        std::array<char,64> stars{};std::fill(stars.begin(),stars.end(),'*');
        return static_cast<sdk::Canvas*>(c)->text(x,y,{stars.data(),std::min(n,stars.size())},v,scale);};
    masked.present=[](void*) -> CalcResult {return CALC_OK;};
    return editor_.draw(sdk::Canvas(&masked));
}
void PasswordBox::wipe(){
    std::array<char,63> zeros{};std::fill(zeros.begin(),zeros.end(),' ');
    static_cast<void>(editor_.assign({zeros.data(),zeros.size()}));
    editor_.clear();damage();
}
Settings::Settings(Backend backend):backend_(backend){
    list_form_.add(status_);list_form_.add(enabled_);list_form_.add(networks_);
    list_form_.add(add_);list_form_.add(edit_);list_form_.add(connect_);
    list_form_.add(prefer_);list_form_.add(forget_);list_form_.add(message_);
    editor_form_.add(ssid_label_);editor_form_.add(ssid_);editor_form_.add(password_label_);
    editor_form_.add(password_);editor_form_.add(open_);editor_form_.add(save_);
    editor_form_.add(cancel_);editor_form_.add(message_);
    editor_form_.add(addressing_);
    scan_form_.add(status_);scan_form_.add(networks_);scan_form_.add(rescan_);
    scan_form_.add(manual_);scan_form_.add(back_);scan_form_.add(message_);
    list();static_cast<void>(poll());
}
void Settings::message(std::string_view value){
    const auto n=std::min(value.size(),message_bytes_.size()-1);
    if(std::string_view(message_bytes_.data())==value)return;
    message_bytes_.fill(0);std::copy_n(value.begin(),n,message_bytes_.begin());
    message_.set_text(message_bytes_.data());
}
void Settings::result(CalcResult value,const char* success){
    message(value==CALC_OK?success:value==CALC_ERROR_UNSUPPORTED?"EMULATOR USES WINDOWS NETWORK":value==CALC_ERROR_RESOURCE_BUSY?"PLEASE WAIT, THEN TRY AGAIN":
        value==CALC_ERROR_INVALID_STATE?"TURN WI-FI ON FIRST":"SAVE/CONNECTION FAILED; PROFILE RETAINED");
}
void Settings::list(){
    full_=full_ || page_!=Page::list;page_=Page::list;password_.wipe();
    networks_.set_enabled(true);rescan_.set_enabled(true);
    const auto& c=*backend_.catalog;
    for(std::size_t i=0;i<c.count;++i){
        std::snprintf(rows_[i].data(),rows_[i].size(),"%c %s",i==c.preferred?'*':' ',c.profiles[i].ssid.data());
        items_[i]=rows_[i].data();
    }
    networks_.set_items(std::span(items_).first(c.count));
    enabled_.set_checked(c.enabled);add_.set_enabled(true);
    edit_.set_enabled(c.count!=0);connect_.set_enabled(c.count!=0);
    prefer_.set_enabled(c.count!=0);forget_.set_enabled(c.count!=0);
    static_cast<void>(list_form_.focus(c.count?4:5));
    status_bytes_.fill(0);static_cast<void>(poll());
}
void Settings::edit(std::size_t index){
    editing_=index;
    if(editing_>=maximum_profiles){message(error_text(Error::full));return;}
    page_=Page::edit;full_=true;message("");
    connect_after_save_=false;save_.set_text("Save");
    const bool add=index==backend_.catalog->count;
    const Profile empty{};const auto& p=add?empty:backend_.catalog->profiles[editing_];
    draft_ip_=p.ip;addressing_.set_text(draft_ip_.dhcp?"IP settings: DHCP":"IP settings: STATIC");
    static_cast<void>(ssid_.assign(text(p.ssid)));static_cast<void>(password_.assign(text(p.password)));
    open_.set_checked(!add && p.password[0]=='\0');
    password_.set_enabled(!open_.checked());static_cast<void>(editor_form_.focus(11));
}
bool Settings::poll(){
    if(page_==Page::scan){
        ScanResults next{};
        if(backend_.scan_results)backend_.scan_results(backend_.context,next);
        if(next.phase==found_.phase || next.phase==ScanPhase::idle)return false;
        found_=next;
        if(next.phase==ScanPhase::queued || next.phase==ScanPhase::running)return false;
        rescan_.set_enabled(true);networks_.set_enabled(true);
        for(std::size_t i=0;i<next.count;++i){
            const auto& ap=next.networks[i];
            std::snprintf(rows_[i].data(),rows_[i].size(),"%-32s %ddBm %s",ap.ssid.data(),static_cast<int>(ap.rssi),ap.security?"LOCK":"OPEN");
            items_[i]=rows_[i].data();
        }
        networks_.set_items(std::span(items_).first(next.count));
        status_.set_text(next.phase==ScanPhase::failed?"SCAN FAILED; RESCAN OR ENTER NAME":next.count?"SELECT NETWORK; ENTER TO SET UP":"NO NETWORKS FOUND; RESCAN OR ENTER NAME");
        message(next.truncated?"SHOWING 16 STRONGEST NETWORKS":"");
        static_cast<void>(scan_form_.focus(next.count?4:18));
        return true;
    }
    std::array<char,80> next{};backend_.status(backend_.context,next.data(),next.size());
    if(next==status_bytes_)return false;
    status_bytes_=next;status_.set_text(status_bytes_.data());return page_==Page::list;
}
void Settings::scan(){
    page_=Page::scan;full_=true;found_={};message("");
    const auto result=backend_.scan?backend_.scan(backend_.context):static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    networks_.set_items({});networks_.set_enabled(false);rescan_.set_enabled(result!=CALC_OK);
    status_.set_text(result==CALC_OK?"SCANNING NEARBY WI-FI...":result==CALC_ERROR_INVALID_STATE?"TURN WI-FI ON BEFORE SCANNING":result==CALC_ERROR_UNSUPPORTED?"EMULATOR USES WINDOWS NETWORK":"SCAN BUSY OR UNAVAILABLE; TRY AGAIN");
    static_cast<void>(scan_form_.focus(18));
}
void Settings::choose_network(){
    const auto selected=networks_.selected_index();
    if(found_.phase!=ScanPhase::ready || selected>=found_.count)return;
    const auto ap=found_.networks[selected];
    if(ap.security && !(ap.security&6)){message("WEP NETWORKS ARE NOT SUPPORTED");return;}
    std::size_t index=backend_.catalog->count;
    for(std::size_t i=0;i<backend_.catalog->count;++i)
        if(text(backend_.catalog->profiles[i].ssid)==text(ap.ssid)){index=i;break;}
    edit(index);
    if(page_!=Page::edit)return;
    static_cast<void>(ssid_.assign(text(ap.ssid)));
    open_.set_checked(ap.security==0);password_.set_enabled(ap.security!=0);
    connect_after_save_=true;save_.set_text("Save + connect");
    static_cast<void>(editor_form_.focus(ap.security?13:15));
}
bool Settings::handle(const CalcInputEvent& e){
    if(ip_editor_){
        const auto action=ip_editor_->handle(e);
        if(action!=network::IpEditor::Action::none){
            if(action==network::IpEditor::Action::accept)draft_ip_=ip_editor_->value();
            ip_editor_.reset();full_=true;
            addressing_.set_text(draft_ip_.dhcp?"IP settings: DHCP":"IP settings: STATIC");
            message("SAVE NETWORK TO APPLY ADDRESS OPTIONS");
        }
        return false;
    }
    const bool key=e.type==CALC_INPUT_EVENT_KEY_DOWN;
    if(key && e.key==CALC_KEY_BACK){
        if(page_==Page::list)return true;
        message("");list();return false;
    }
    if(page_==Page::forget){
        if(key && e.key==CALC_KEY_CONFIRM){
            auto next=*backend_.catalog;
            static_cast<void>(wifi::forget(next,networks_.selected_index()));
            const auto r=backend_.save(backend_.context,next);list();result(r,"NETWORK FORGOTTEN");
        }
        return false;
    }
    auto action=page_==Page::list?list_form_.handle(e):page_==Page::scan?scan_form_.handle(e):editor_form_.handle(e);
    if(action.action==ui::Action::changed && action.control_id==3){
        auto next=*backend_.catalog;next.enabled=enabled_.checked();
        const auto r=backend_.save(backend_.context,next);
        enabled_.set_checked(backend_.catalog->enabled);result(r,"WI-FI SETTING SAVED");
    }
    if(action.action==ui::Action::changed && action.control_id==14)password_.set_enabled(!open_.checked());
    if(action.action!=ui::Action::activated)return false;
    switch(action.control_id){
    case 20:ip_editor_.reset(new(std::nothrow) network::IpEditor(draft_ip_,"WI-FI IP SETTINGS"));break;
    case 4:if(page_==Page::scan)choose_network();else edit(networks_.selected_index());break;
    case 6:edit(networks_.selected_index());break;
    case 5:case 17:scan();break;
    case 18:edit(backend_.catalog->count);break;
    case 19:message("");list();break;
    case 7:result(backend_.connect(backend_.context,networks_.selected_index()),"CONNECTION REQUESTED");break;
    case 8:{auto next=*backend_.catalog;next.preferred=static_cast<std::uint8_t>(networks_.selected_index());
        const auto r=backend_.save(backend_.context,next);list();result(r,"PREFERRED NETWORK SAVED");break;}
    case 9:page_=Page::forget;full_=true;message("");break;
    case 15:{
        Profile p{};p.ip=draft_ip_;std::copy(ssid_.text().begin(),ssid_.text().end(),p.ssid.begin());
        if(!open_.checked()){
            if(password_.text().empty()){message("ENTER PASSWORD OR SELECT OPEN NETWORK");break;}
            std::copy(password_.text().begin(),password_.text().end(),p.password.begin());
        }
        auto next=*backend_.catalog;const auto error=put(next,editing_,p);
        if(error!=Error::none){message(error_text(error));break;}
        const auto r=connect_after_save_ && backend_.save_connect?
            backend_.save_connect(backend_.context,next,editing_):backend_.save(backend_.context,next);
        if(r==CALC_OK)list();
        result(r,connect_after_save_?"SAVED; CONNECTION REQUESTED":"NETWORK SAVED");break;
    }
    case 16:message("");list();break;
    default:break;
    }
    return false;
}
CalcResult Settings::draw(const sdk::Canvas& canvas){
    if(ip_editor_)return ip_editor_->draw(canvas);
    CalcResult result=CALC_OK;
    if(full_){
        result=canvas.clear(background);if(result!=CALC_OK)return result;
        result=canvas.text(12,10,page_==Page::list?"WI-FI NETWORKS":page_==Page::edit?"EDIT WI-FI NETWORK":page_==Page::scan?"NEARBY WI-FI":"FORGET NETWORK?",
            CALC_COLOR_RGB(16,108,255),2);if(result!=CALC_OK)return result;
        if(page_==Page::forget){
            result=canvas.text(12,90,text(backend_.catalog->profiles[networks_.selected_index()].ssid),CALC_COLOR_RGB(255,112,8));
            if(result==CALC_OK)result=canvas.text(12,144,"ENTER: FORGET   ESC: CANCEL",CALC_COLOR_RGB(235,239,247));
        }else{
            result=page_==Page::list?list_form_.draw(canvas):page_==Page::scan?scan_form_.draw(canvas):editor_form_.draw(canvas);
            if(result==CALC_OK)result=canvas.text(12,307,"TAB/ALT+TAB: FOCUS   ESC: BACK",CALC_COLOR_RGB(151,163,184));
        }
    }else if(page_!=Page::forget)result=page_==Page::list?list_form_.draw_updates(canvas,background):page_==Page::scan?scan_form_.draw_updates(canvas,background):editor_form_.draw_updates(canvas,background);
    if(result==CALC_OK){full_=false;result=canvas.present();}return result;
}
}
