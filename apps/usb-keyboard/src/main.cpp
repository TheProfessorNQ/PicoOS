#include "key_map.hpp"
#include "mouse_mode.hpp"
#include "../../common/text_line.hpp"
#include <calc/cpp.hpp>
#include <calc/ui.hpp>

namespace {
// Exercise the package's initialized RAM segment on every launch.
volatile std::uint32_t initialized_marker = 0x554b4244U;
constexpr auto background=CALC_COLOR_RGB(9,13,25);
class App {
public:
    explicit App(const CalcApi* api):api_(api),canvas_(api->display),output_(calc_keyboard_output_is_available(api)?api->keyboard_output:nullptr){}
    ~App(){pause();}
    CalcResult run(const CalcLaunchInfo& launch){
        status_.set_text("PAUSED - NO KEYS SENT");
        form_.add(route_);form_.add(target_);form_.add(enable_);form_.add(status_);form_.add(leds_);form_.add(mode_);form_.add(hint_);
        route_.set_items(routes_);target_.set_items(empty_);target_.set_enabled(false);
        static_cast<void>(form_.focus(1));
        canvas_.clear(background);canvas_.text(12,16,"KEYBOARD",CALC_COLOR_RGB(34,211,238));
        canvas_.text(12,44,"Connection",0xffffff);canvas_.text(12,100,"Saved Bluetooth host",0xffffff);
        mode_hint();
        canvas_.text(12,270,"Ctrl+]: mode  Shift+Esc: pause  F10: exit",0xffffff);
        refresh();auto r=form_.draw(canvas_);if(r!=CALC_OK)return r;canvas_.present();
        if(launch.flags&CALC_LAUNCH_FLAG_AUTOMATED_TEST)return CALC_OK;
        for(;;){
            refresh();
            if(enabling_){
                if(api_->core->monotonic_microseconds(api_->core->context)>=enable_deadline_){
                    enabling_=false;status_.set_text("HOST NOT READY - WAKE COMPUTER");
                }else enable_usb();
            }
            // Retain a backpressured report. Keep polling input for F10; if a
            // second change arrives before acceptance, pause safely rather than
            // collapse a quick down/up and lose a release.
            if(pending_ && handle_){
                r=pointer_pending_?(bluetooth_?hid_->pointer(hid_->context,handle_,motion_.buttons,motion_.x,motion_.y,0):output_->pointer(output_->context,handle_,motion_.buttons,motion_.x,motion_.y,0)):
                    (bluetooth_?hid_->keyboard(hid_->context,handle_,&report_):output_->send(output_->context,handle_,&report_));
                if(r==CALC_OK)pending_=false;
                else if(r!=CALC_ERROR_WOULD_BLOCK){pause();status_.set_text(
                    r==CALC_ERROR_PERMISSION_DENIED && !bluetooth_ ? "USB ASLEEP - WAKE COMPUTER" : "OUTPUT STOPPED - ENABLE AGAIN");}
            }
            CalcInputEvent event{};event.struct_size=sizeof(event);
            // Always poll: resident F10/watchdog must remain responsive.
            r=api_->input->poll_event(api_->input->context,&event);
            if(r==CALC_ERROR_EXIT_REQUESTED)return CALC_OK;
            if(r!=CALC_OK && r!=CALC_ERROR_WOULD_BLOCK)return r;
            if(r==CALC_OK){
                if(handle_){
                    if(event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_BREAK){pause();status_.set_text("PAUSED - NO KEYS SENT");}
                    else if(connected_){
                        const bool was_mouse=mouse_.active();
                        const bool blocked=mouse_.event(event,api_->core->monotonic_microseconds(api_->core->context));
                        if(mouse_.toggle(event)){
                            if(was_mouse!=mouse_.active()){
                                if(pending_){pause();status_.set_text("OUTPUT BUSY - PAUSED TO RELEASE KEYS");}
                                else if(mouse_.active() && !pointer_ready_){pause();status_.set_text("HOST MOUSE NOT AVAILABLE");}
                                else if(release_outputs()!=CALC_OK){pause();status_.set_text("OUTPUT BUSY - PAUSED TO RELEASE KEYS");}
                                else {keys_.clear();mode_hint();}
                            }
                        }else if(mouse_.active()){
                            // If transport is blocked, do not silently collapse a
                            // quick click/release into the same pending report.
                            if(pending_ && (event.key==CALC_KEY_ALT || event.key==CALC_KEY_CONFIRM) && event.type!=CALC_INPUT_EVENT_TEXT){
                                pause();status_.set_text("OUTPUT BUSY - PAUSED TO RELEASE BUTTONS");
                            }
                        }else if(!blocked && keys_.event(event,(host_leds_&2)!=0)){
                            if(pending_){pause();status_.set_text("OUTPUT BUSY - PAUSED TO RELEASE KEYS");}
                            else {report_=keys_.report();pointer_pending_=false;pending_=true;}
                        }
                    }
                }else{
                    const auto e=form_.handle(event);
                    if(e.action==calc::ui::Action::cancelled)return CALC_OK;
                    if(e.control_id==4 && e.action==calc::ui::Action::changed){
                        bluetooth_=route_.selected_index()==1;loaded_=false;target_.set_enabled(bluetooth_);status_.set_text("PAUSED - NO KEYS SENT");
                    }
                    if(e.control_id==1 && e.action==calc::ui::Action::activated){
                        if(!bluetooth_){
                            enable_deadline_=api_->core->monotonic_microseconds(api_->core->context)+5'000'000U;
                            enable_usb();
                        }else{
                            r=hid_ && target_.selected_index()<peer_count_?hid_->open(hid_->context,peers_[target_.selected_index()].token,&handle_):static_cast<CalcResult>(CALC_ERROR_NOT_FOUND);
                            status_.set_text(r==CALC_OK?"WAITING FOR SELECTED HOST...":
                                r==CALC_ERROR_WOULD_BLOCK?"INITIALIZING - TRY ENABLE AGAIN":"CHECK CONNECTION / BLUETOOTH SETTINGS");
                        }
                    }
                }
            }
            if(handle_ && connected_ && !pending_ &&
               mouse_.poll(api_->core->monotonic_microseconds(api_->core->context),motion_))pointer_pending_=pending_=true;
            r=form_.draw_updates(canvas_,background);if(r!=CALC_OK)return r;canvas_.present();
            api_->core->sleep_milliseconds(api_->core->context,5);
        }
    }
private:
    CalcResult release_outputs(){
        const CalcKeyboardReport up{};
        const auto r=bluetooth_?hid_->keyboard(hid_->context,handle_,&up):output_->send(output_->context,handle_,&up);
        if(r!=CALC_OK)return r;
        return bluetooth_?hid_->pointer(hid_->context,handle_,0,0,0,0):output_->pointer(output_->context,handle_,0,0,0,0);
    }
    void mode_hint(){
        mode_.set_text(mouse_.active()?"MOUSE MODE - ARROWS MOVE":"KEYBOARD MODE");
        hint_.set_text(mouse_.active()?"Enter: left click   Alt: right click":"USB / selected Bluetooth host");
        if(handle_)status_.set_text(mouse_.active()?"ENABLED - MOUSE CONTROL":"ENABLED - TYPING ON COMPUTER");
    }
    void enable_usb(){
        const auto r=output_?output_->open(output_->context,&handle_):static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
        enabling_=r==CALC_ERROR_WOULD_BLOCK;
        status_.set_text(r==CALC_OK?"ENABLED - TYPING ON COMPUTER":
            enabling_?"USB WAKING / INITIALIZING...":
            r==CALC_ERROR_PERMISSION_DENIED?"USB ASLEEP - WAKE COMPUTER":"CHECK USB DATA CONNECTION");
    }
    void pause(){
        if(handle_){if(bluetooth_)static_cast<void>(hid_->close(hid_->context,handle_));else static_cast<void>(output_->close(output_->context,handle_));}
        handle_=0;pending_=pointer_pending_=false;enabling_=false;connected_=false;keys_.clear();mouse_.reset();mode_hint();
    }
    void refresh(){
        if(bluetooth_){
            if(!loaded_ && hid_){
                CalcBluetoothPeer peer{};const auto ready=hid_->peer(hid_->context,0,&peer);
                if(ready!=CALC_ERROR_WOULD_BLOCK){
                    peer_count_=0;
                    if(ready==CALC_OK){
                        peers_[0]=peer;peer_count_=1;
                        for(unsigned i=1;i<peers_.size();++i){if(hid_->peer(hid_->context,i,&peers_[i])!=CALC_OK)break;++peer_count_;}
                    }
                    for(std::size_t i=0;i<peer_count_;++i)names_[i]=peers_[i].name;
                    target_.set_items(peer_count_?std::span<const std::string_view>(names_.data(),peer_count_):std::span<const std::string_view>(empty_));loaded_=true;
                }
            }
            if(handle_){
                CalcBluetoothHidStatus state{};state.struct_size=sizeof(state);
                if(!hid_ || hid_->status(hid_->context,handle_,&state)!=CALC_OK || state.state==CALC_BT_HID_FAILED || state.state==CALC_BT_HID_CLOSING){
                    pause();status_.set_text("BLUETOOTH DISCONNECTED - OUTPUT DISABLED");
                }else{
                    connected_=state.state==CALC_BT_HID_CONNECTED && (state.subscriptions&1)!=0;
                    pointer_ready_=state.state==CALC_BT_HID_CONNECTED && (state.subscriptions&2)!=0;
                    if(connected_)status_.set_text(mouse_.active()?"ENABLED - MOUSE CONTROL":"ENABLED - TYPING ON SELECTED HOST");
                }
            }
            enable_.set_enabled(!handle_ && peer_count_!=0);host_leds_=0;
            leds_.set_text(!hid_?"BLUETOOTH SERVICE UNAVAILABLE":!peer_count_?"ENABLE / PAIR BLUETOOTH IN SETTINGS":"ONLY THE SELECTED HOST MAY CONNECT");
        }else{
            CalcKeyboardOutputStatus status{};status.struct_size=sizeof(status);
            connected_=output_ && output_->status(output_->context,&status)==CALC_OK && status.connected;
            pointer_ready_=connected_;
            if(handle_ && (!connected_ || !status.armed)){pause();status_.set_text("USB DISCONNECTED - OUTPUT DISABLED");}
            if(!connected_ && enabling_){enabling_=false;status_.set_text("USB DISCONNECTED - OUTPUT DISABLED");}
            enable_.set_enabled(connected_ && !handle_ && !enabling_);host_leds_=status.host_leds;
            leds_.set_text(!output_?"KEYBOARD SERVICE UNAVAILABLE":!connected_?"USB HOST NOT CONNECTED":(host_leds_&2)?"HOST CAPS LOCK ON":"HOST CAPS LOCK OFF");
        }
        route_.set_enabled(!handle_ && !enabling_);target_.set_enabled(bluetooth_ && !handle_);
    }
    const CalcApi* api_;calc::sdk::Canvas canvas_;const CalcKeyboardOutputApi* output_;
    const CalcBluetoothHidApi* hid_{calc_bluetooth_hid_is_available(api_)?api_->bluetooth_hid:nullptr};
    std::array<CalcBluetoothPeer,8> peers_{};std::array<std::string_view,8> names_{};
    static constexpr std::array<std::string_view,2> routes_{"USB cable","Bluetooth"};
    static constexpr std::array<std::string_view,1> empty_{"No saved hosts"};
    std::size_t peer_count_{};bool bluetooth_{},loaded_{},connected_{};
    calc::ui::ComboBox route_{4,{12,62,296,28}},target_{5,{12,118,296,28}};
    CalcKeyboardOutputHandle handle_{};std::uint32_t host_leds_{};bool pending_{};CalcKeyboardReport report_{};keyboard_app::HeldKeys keys_;
    keyboard_app::MouseMode mouse_;keyboard_app::Motion motion_{};
    bool pointer_pending_{},pointer_ready_{};
    bool enabling_{};std::uint64_t enable_deadline_{};
    calc::ui::Button enable_{1,{12,158,296,32},"Enable keyboard / mouse output"};
    picoos::terminal_ui::TextLine<> status_{2,{12,198,296,20},0xffffff,background},leds_{3,{12,298,296,20},0xffffff,background};
    picoos::terminal_ui::TextLine<> mode_{6,{12,230,296,18},0x22d3ee,background},hint_{7,{12,250,296,18},0xffffff,background};
    calc::ui::Form<7> form_;
};
}
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,const CalcLaunchInfo* launch){
    if(!calc::sdk::compatible(api,CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT,28) || !launch)return CALC_ERROR_INCOMPATIBLE_ABI;
    if(initialized_marker != 0x554b4244U)return CALC_ERROR_IO;
    App app(api);return app.run(*launch);
}
