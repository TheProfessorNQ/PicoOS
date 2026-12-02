#include "key_map.hpp"
#include "mouse_mode.hpp"
#include <calc/bluetooth_hid.hpp>
#include "receiver_pair.hpp"
#include "../../common/text_line.hpp"
#include <calc/cpp.hpp>
#include <calc/ui.hpp>
#include <calc/versioned_settings.hpp>

namespace {
// Exercise the package's initialized RAM segment on every launch.
volatile std::uint32_t initialized_marker = 0x554b4244U;
constexpr auto background=CALC_COLOR_RGB(9,13,25);
class App {
public:
    explicit App(const CalcApi* api):api_(api),canvas_(api->display),output_(calc_keyboard_output_is_available(api)?api->keyboard_output:nullptr){}
    ~App(){pause();}
    CalcResult run(const CalcLaunchInfo& launch){
        form_.add(route_);form_.add(status_);form_.add(leds_);
        form_.add(section_);form_.add(destination_);form_.add(hint_);
        form_.add(movement_);form_.add(clicks_);form_.add(volume_);form_.add(footer_);
        route_.set_items(routes_);
        const auto saved=settings_.load();
        if(saved.state==calc::sdk::SettingsLoadState::loaded && saved.schema==1 &&
           saved.payload.size()==1 && saved.payload.front()<routes_.size())
            route_.set_selected(saved.payload.front());
        select_route();
        refresh();
        paint_page();
        layout();auto r=form_.draw(canvas_);if(r!=CALC_OK)return r;canvas_.present();
        if(launch.flags&CALC_LAUNCH_FLAG_AUTOMATED_TEST)return CALC_OK;
        for(;;){
            refresh();
            if(enabling_){
                if(api_->core->monotonic_microseconds(api_->core->context)>=enable_deadline_){
                    enabling_=false;status_.set_text(dongle_?"RECEIVER UNAVAILABLE":"HOST NOT READY - WAKE COMPUTER");
                }else if(dongle_)enable_receiver();
                else enable_usb();
            }
            if(handle_ && connected_ && want_mouse_ && (!restored_mouse_ || pointer_ready_)){
                want_mouse_=false;
                if(pointer_ready_){mouse_.start();if(!restored_mouse_)save_mode();}
                else {pause();status_.set_text("Mouse unavailable on this host.");}
            }
            // Retain a backpressured report. Keep polling input for F10; if a
            // second change arrives before acceptance, pause safely rather than
            // collapse a quick down/up and lose a release.
            if(pending_ && handle_){
                r=media_pending_?send_consumer(media_usage_):pointer_pending_?send_pointer(motion_.buttons,motion_.x,motion_.y):send_keys(report_);
                if(r==CALC_OK){pending_=false;media_pending_=false;}
                else if(r!=CALC_ERROR_WOULD_BLOCK){pause();status_.set_text(
                    r==CALC_ERROR_PERMISSION_DENIED && !bluetooth_ ? "USB ASLEEP - WAKE COMPUTER" : "Output stopped. Press Enter to reconnect.");}
            }
            CalcInputEvent event{};event.struct_size=sizeof(event);
            // Always poll: resident F10/watchdog must remain responsive.
            r=api_->input->poll_event(api_->input->context,&event);
            if(r==CALC_ERROR_EXIT_REQUESTED)return CALC_OK;
            if(r!=CALC_OK && r!=CALC_ERROR_WOULD_BLOCK)return r;
            if(r==CALC_OK){
                if(start_key_!=CALC_KEY_NONE && event.key==start_key_){
                    if(event.type==CALC_INPUT_EVENT_KEY_UP)start_key_=CALC_KEY_NONE;
                }else if((enabling_ || (handle_ && !connected_)) && event.type==CALC_INPUT_EVENT_KEY_DOWN &&
                         event.key==CALC_KEY_BACK){
                    pause();status_.set_text("Connection cancelled.");
                }else if(handle_){
                    if(event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_BREAK){pause();status_.set_text("");}
                    else if(connected_){
                        const bool was_mouse=mouse_.active();
                        const bool blocked=mouse_.event(event,api_->core->monotonic_microseconds(api_->core->context));
                        if(media_shortcut(event)){
                            if(media_switch_){
                                media_switch_=false;
                                if(!media_ && !media_ready_){pause();status_.set_text(dongle_?"Update receiver firmware for media keys.":"Media unavailable. Check host or firmware.");}
                                else if(pending_ || release_outputs()!=CALC_OK){pause();status_.set_text("Output busy. Press Enter to reconnect.");}
                                else {want_mouse_=restored_mouse_=false;mouse_.set_active(false);media_=!media_;keys_.clear();save_mode();}
                            }
                        }else if(mouse_.toggle(event)){
                            if(was_mouse!=mouse_.active()){
                                want_mouse_=restored_mouse_=false;
                                if(pending_){pause();status_.set_text("OUTPUT BUSY - PAUSED TO RELEASE KEYS");}
                                else if(mouse_.active() && !pointer_ready_){pause();status_.set_text("HOST MOUSE NOT AVAILABLE");}
                                else if(release_outputs()!=CALC_OK){pause();status_.set_text("OUTPUT BUSY - PAUSED TO RELEASE KEYS");}
                                else {media_=false;keys_.clear();save_mode();}
                            }
                        }else if(mouse_.active()){
                            // If transport is blocked, do not silently collapse a
                            // quick click/release into the same pending report.
                            if(pending_ && (event.key==CALC_KEY_ALT || event.key==CALC_KEY_CONFIRM) && event.type!=CALC_INPUT_EVENT_TEXT){
                                pause();status_.set_text("OUTPUT BUSY - PAUSED TO RELEASE BUTTONS");
                            }
                        }else if(media_ && media_key(event.key)){
                            const auto usage=media_key(event.key);
                            if((event.type==CALC_INPUT_EVENT_KEY_DOWN && !media_usage_ && media_ready_) ||
                               (event.type==CALC_INPUT_EVENT_KEY_UP && media_usage_==usage)){
                                if(pending_){pause();status_.set_text("Output busy. Press Enter to reconnect.");}
                                else {media_usage_=event.type==CALC_INPUT_EVENT_KEY_DOWN?usage:0;media_pending_=pending_=true;}
                            }
                        }else if(!blocked && keys_.event(event,(host_leds_&2)!=0)){
                            if(pending_){pause();status_.set_text("OUTPUT BUSY - PAUSED TO RELEASE KEYS");}
                            else {report_=keys_.report();pointer_pending_=false;pending_=true;}
                        }
                    }
                }else{
                    if(!enabling_ && dongle_ && event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_MENU){
                        r=keyboard_app::pair_receiver(api_,receiver_.pairing(),canvas_);
                        if(r==CALC_ERROR_EXIT_REQUESTED)return CALC_OK;
                        loaded_=false;peer_count_=0;paint_page();refresh();layout();
                        status_.set_text(r==CALC_OK?"Receiver paired. Press Enter to type.":
                            r==CALC_ERROR_CANCELLED?"PAIRING CANCELLED":r==CALC_ERROR_NOT_FOUND?"NO RECEIVER FOUND - F1 RETRIES":
                            r==CALC_ERROR_UNSUPPORTED?"UPDATE PICOOS FOR RECEIVER PAIRING":
                            r==CALC_ERROR_PERMISSION_DENIED?"BLUETOOTH OFF - ENABLE IN SETTINGS":
                            r==CALC_ERROR_RESOURCE_BUSY?"BLUETOOTH BUSY - TRY AGAIN":
                            r==CALC_ERROR_INVALID_STATE?"RECEIVER UNAVAILABLE - SEARCH AGAIN":
                            "PAIRING FAILED - TRIPLE CLICK AND PRESS F1");
                        form_.draw(canvas_);canvas_.present();continue;
                    }
                    if(!enabling_ && event.type==CALC_INPUT_EVENT_KEY_DOWN && peer_count_>1 &&
                       (event.key==CALC_KEY_LEFT || event.key==CALC_KEY_RIGHT)){
                        selected_peer_=(selected_peer_+(event.key==CALC_KEY_LEFT?peer_count_-1:1))%peer_count_;
                    }
                    const auto e=form_.handle(event);
                    if(e.action==calc::ui::Action::cancelled)return CALC_OK;
                    if(e.control_id==4 && e.action==calc::ui::Action::changed){
                        select_route();
                        const std::array choice{static_cast<std::uint8_t>(route_.selected_index())};
                        if(settings_.save(1,choice)!=CALC_OK)
                            status_.set_text("Could not save connection preference.");
                    }
                    const bool start_mouse=event.type==CALC_INPUT_EVENT_KEY_DOWN && event.key==CALC_KEY_FUNCTION_2;
                    if(can_start_ && (start_mouse || (e.control_id==4 && e.action==calc::ui::Action::activated))){
                        start_key_=event.key;
                        want_mouse_=start_mouse;
                        start_output();
                    }
                }
            }
            if(handle_ && connected_ && !pending_ &&
               mouse_.poll(api_->core->monotonic_microseconds(api_->core->context),motion_,
                           !dongle_ || receiver_.ready_for_motion()))pointer_pending_=pending_=true;
            layout();
            r=form_.draw_updates(canvas_,background);if(r!=CALC_OK)return r;canvas_.present();
            api_->core->sleep_milliseconds(api_->core->context,5);
        }
    }
private:
    void paint_page(){
        canvas_.clear(background);
        canvas_.text(14,14,"Keyboard & Mouse",0xff9840,2);
        canvas_.rectangle(14,40,292,1,0x39465a);
    }
    void select_route(){
        bluetooth_=route_.selected_index()!=0;
        dongle_=route_.selected_index()==2;
        loaded_=false;peer_count_=0;
        selected_peer_=0;
        status_.set_text("");
    }
    void layout(){
        const bool live=handle_ && connected_;
        const bool pointer=live && mouse_.active();
        const auto view=!live?View::setup:pointer?View::mouse:media_?View::media:View::keyboard;
        if(live || bluetooth_){
            destination_.set_text(peer_count_?names_[selected_peer_]:!bluetooth_?"USB cable":
                !loaded_?"Looking for saved devices...":dongle_?"No paired receivers":"No paired computers");
        }
        if(view==view_ && drawn_route_==route_.selected_index() && drawn_peers_==peer_count_ &&
           drawn_ready_==can_start_ && drawn_busy_==(enabling_ || handle_))return;
        drawn_peers_=peer_count_;drawn_ready_=can_start_;drawn_busy_=enabling_ || handle_;
        view_=view;drawn_route_=route_.selected_index();
        const std::string_view heading=!live?"Send to":pointer?"Mouse mode":media_?"Media mode":"Keyboard mode";
        if(section_.text()!=heading)section_.set_text(heading);
        route_.set_visible(!live);
        status_.set_visible(!live);leds_.set_visible(!live || !bluetooth_ || preference_failed_);
        destination_.set_visible(live || bluetooth_);
        destination_.set_position(14,live?87:166);
        hint_.set_text(live?(media_?"Ctrl+[  Keyboard       Ctrl+]  Mouse":pointer?"Ctrl+]  Keyboard       Ctrl+[  Media":"Ctrl+]  Mouse          Ctrl+[  Media"):
            peer_count_>1?(dongle_?"Left/Right  Receiver      F1  Pair receiver":"Left/Right  Choose computer"):
            dongle_?"F1   Pair receiver":"");
        hint_.set_position(14,live?132:267);
        movement_.set_visible(pointer || (live && media_));clicks_.set_visible(pointer || (live && media_));
        volume_.set_visible(live && media_);volume_.set_text("F4 Volume down        F5 Volume up");
        movement_.set_text(media_?"Esc  Back              Shift+Tab  Home":"Arrows      Move pointer");
        clicks_.set_text(media_?"F1 Play/Pause   F2 Previous   F3 Next":"Enter       Left click     Alt   Right click");
        footer_.set_text(live?"Shift+Esc  Pause                   F10  Exit":
            drawn_busy_?"Esc  Cancel connection               F10  Exit":
            can_start_?"Enter  Connect        F2  Mouse       F10  Exit":"Up/Down  Choose connection           F10  Exit");
    }
    static std::uint16_t media_key(std::uint32_t key){
        using C=calc::bluetooth::hid::Consumer;
        switch(key){
        case CALC_KEY_BACK:return static_cast<uint16_t>(C::back);
        case CALC_KEY_HOME:return static_cast<uint16_t>(C::home);
        case CALC_KEY_MENU:return static_cast<uint16_t>(C::play_pause);
        case CALC_KEY_FUNCTION_2:return static_cast<uint16_t>(C::previous);
        case CALC_KEY_FUNCTION_3:return static_cast<uint16_t>(C::next);
        case CALC_KEY_FUNCTION_4:return static_cast<uint16_t>(C::volume_down);
        case CALC_KEY_FUNCTION_5:return static_cast<uint16_t>(C::volume_up);
        default:return 0;
        }
    }
    bool media_shortcut(const CalcInputEvent& event){
        if(event.key!=CALC_KEY_NONE || event.codepoint!='[')return false;
        if(event.type==CALC_INPUT_EVENT_KEY_UP){const bool held=media_toggle_held_;media_toggle_held_=false;return held;}
        if(media_toggle_held_)return true;
        if(event.type!=CALC_INPUT_EVENT_KEY_DOWN || !(event.modifiers&CALC_INPUT_MODIFIER_CONTROL))return false;
        media_switch_=media_toggle_held_=true;
        return true;
    }
    CalcResult send_consumer(std::uint16_t usage){
        if(dongle_)return receiver_.consumer(usage);
        return bluetooth_?hid_->consumer(hid_->context,handle_,usage):output_->consumer(output_->context,handle_,usage);
    }
    void load_mode(){
        std::uint64_t key{};
        if(hid_->struct_size<sizeof(*hid_) || !hid_->preference_key ||
           hid_->preference_key(hid_->context,peers_[selected_peer_].token,&key)!=CALC_OK)return;
        // Use the OS bond identity across sessions, even if the display alias changes.
        constexpr char digits[]="0123456789abcdef";
        for(unsigned i=0;i<16;++i)mode_path_[1+i]=digits[(key>>(60-4*i))&15];
        preference_active_=true;
        if(want_mouse_)return;
        calc::sdk::VersionedSettings<1> pref(api_->files,mode_path_);
        const auto saved=pref.load();
        if(saved.state==calc::sdk::SettingsLoadState::loaded && saved.schema==1 && saved.payload.size()==1){
            restored_mouse_=want_mouse_=saved.payload.front()==1;
            media_=saved.payload.front()==2;
        }
    }
    void save_mode(){
        if(!preference_active_)return;
        const std::array value{static_cast<std::uint8_t>(mouse_.active()?1:media_?2:0)};
        calc::sdk::VersionedSettings<1> pref(api_->files,mode_path_);
        preference_failed_=pref.save(1,value)!=CALC_OK;
        if(preference_failed_)leds_.set_text("Could not save this device's mode.");
    }
    CalcResult send_keys(const CalcKeyboardReport& keys){
        if(dongle_)return receiver_.keyboard(keys);
        return bluetooth_?hid_->keyboard(hid_->context,handle_,&keys):output_->send(output_->context,handle_,&keys);
    }
    CalcResult send_pointer(uint32_t buttons,int32_t x,int32_t y){
        if(dongle_)return receiver_.mouse(static_cast<uint8_t>(buttons),
            static_cast<int8_t>(std::clamp<int32_t>(x,-127,127)),static_cast<int8_t>(std::clamp<int32_t>(y,-127,127)));
        return bluetooth_?hid_->pointer(hid_->context,handle_,buttons,x,y,0):output_->pointer(output_->context,handle_,buttons,x,y,0);
    }
    CalcResult release_outputs(){
        const CalcKeyboardReport up{};
        const auto r=send_keys(up);
        if(r!=CALC_OK)return r;
        if(media_usage_){const auto released=send_consumer(0);if(released!=CALC_OK)return released;media_usage_=0;}
        return pointer_ready_?send_pointer(0,0,0):static_cast<CalcResult>(CALC_OK);
    }
    void start_output(){
        if(!bluetooth_){
            enable_deadline_=api_->core->monotonic_microseconds(api_->core->context)+5'000'000U;
            enable_usb();
        }else if(dongle_ && selected_peer_<peer_count_){
            enable_deadline_=api_->core->monotonic_microseconds(api_->core->context)+5'000'000U;
            enable_receiver();
        }else{
            const auto r=hid_ && selected_peer_<peer_count_?hid_->open(hid_->context,peers_[selected_peer_].token,&handle_):static_cast<CalcResult>(CALC_ERROR_NOT_FOUND);
            if(r==CALC_OK)load_mode();
            status_.set_text(r==CALC_OK?"WAITING FOR SELECTED HOST...":
                r==CALC_ERROR_WOULD_BLOCK?"Initializing. Try again in a moment.":"CHECK CONNECTION / BLUETOOTH SETTINGS");
        }
    }
    void enable_usb(){
        const auto r=output_?output_->open(output_->context,&handle_):static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
        enabling_=r==CALC_ERROR_WOULD_BLOCK;
        status_.set_text(r==CALC_OK?"ENABLED - TYPING ON COMPUTER":
            enabling_?"USB WAKING / INITIALIZING...":
            r==CALC_ERROR_PERMISSION_DENIED?"USB ASLEEP - WAKE COMPUTER":"CHECK USB DATA CONNECTION");
    }
    void enable_receiver(){
        const auto result=receiver_.open(peers_[selected_peer_].token,&handle_);
        enabling_=result==CALC_ERROR_WOULD_BLOCK || result==CALC_ERROR_RESOURCE_BUSY;
        status_.set_text(result==CALC_OK?"CONNECTING TO RECEIVER":
            enabling_?"INITIALIZING RECEIVER LINK...":"RECEIVER UNAVAILABLE");
    }
    void pause(){
        if(handle_){if(dongle_)receiver_.close();else if(bluetooth_)static_cast<void>(hid_->close(hid_->context,handle_));else static_cast<void>(output_->close(output_->context,handle_));}
        preference_failed_=restored_mouse_=media_=media_ready_=media_switch_=media_toggle_held_=media_pending_=preference_active_=false;media_usage_=0;
        handle_=0;pending_=pointer_pending_=false;enabling_=false;want_mouse_=false;connected_=false;keys_.clear();mouse_.reset();
    }
    void refresh(){
        if(dongle_){
            const auto* client=receiver_.pairing();
            if(client && !loaded_){
                unsigned count=0;
                for(unsigned i=0;i<32;++i){
                    CalcBluetoothPeer p{};
                    const auto r=client->peer(client->context,2,i,&p);
                    if(r==CALC_ERROR_WOULD_BLOCK)break;
                    if(r==CALC_ERROR_PERMISSION_DENIED)status_.set_text("BLUETOOTH OFF - ENABLE IN SETTINGS");
                    if(r!=CALC_OK){loaded_=true;break;}
                    if(calc::receiver::receiver_name(p.name) && count<peers_.size()){peers_[count]=p;names_[count]=peers_[count].name;++count;}
                }
                if(loaded_){peer_count_=count;if(selected_peer_>=count)selected_peer_=0;}
            }
            if(!client)loaded_=true;
            if(handle_ && receiver_.poll(api_->core->monotonic_microseconds(api_->core->context))!=CALC_OK){
                pause();status_.set_text("Receiver disconnected. Press Enter to retry.");
            }
            media_ready_=receiver_.supports_media();connected_=pointer_ready_=receiver_.ready();host_leds_=0;
            can_start_=!handle_ && peer_count_;leds_.set_text(!client?"Update PicoOS for receiver support.":"");
        }else if(bluetooth_){
            if(!hid_)loaded_=true;
            if(!loaded_ && hid_){
                CalcBluetoothPeer peer{};const auto ready=hid_->peer(hid_->context,0,&peer);
                if(ready!=CALC_ERROR_WOULD_BLOCK){
                    peer_count_=0;
                    if(ready==CALC_ERROR_PERMISSION_DENIED)status_.set_text("BLUETOOTH OFF - ENABLE IN SETTINGS");
                    if(ready==CALC_OK){
                        for(unsigned i=0;peer_count_<peers_.size();++i){
                            if(i && hid_->peer(hid_->context,i,&peer)!=CALC_OK)break;
                            if(!calc::receiver::receiver_name(peer.name))peers_[peer_count_++]=peer;
                        }
                    }
                    for(std::size_t i=0;i<peer_count_;++i)names_[i]=peers_[i].name;
                    if(selected_peer_>=peer_count_)selected_peer_=0;
                    loaded_=true;
                }
            }
            if(handle_){
                CalcBluetoothHidStatus state{};state.struct_size=sizeof(state);
                if(!hid_ || hid_->status(hid_->context,handle_,&state)!=CALC_OK || state.state==CALC_BT_HID_FAILED || state.state==CALC_BT_HID_CLOSING){
                    pause();status_.set_text("BLUETOOTH DISCONNECTED - OUTPUT DISABLED");
                }else{
                    const bool ready=state.state==CALC_BT_HID_CONNECTED && (state.subscriptions&1)!=0;
                    if(connected_ && !ready){
                        keys_.clear();pending_=media_pending_=pointer_pending_=false;media_usage_=0;
                        want_mouse_=mouse_.active();mouse_.reset();restored_mouse_=want_mouse_;
                    }
                    connected_=ready;
                    if(!ready){
                        const char* message=state.state==CALC_BT_HID_SUSPENDED?"Host suspended. Waiting for resume.":
                            state.state==CALC_BT_HID_CONNECTED?"Encrypted. Waiting for keyboard input.":"Waiting for host to connect...";
                        status_.set_text(message);
                    }
                    media_ready_=(state.subscriptions&4)!=0;
                    pointer_ready_=state.state==CALC_BT_HID_CONNECTED && (state.subscriptions&2)!=0;
                }
            }
            can_start_=!handle_ && peer_count_!=0;host_leds_=0;
            if(!preference_failed_)leds_.set_text(!hid_?"Bluetooth service unavailable.":loaded_ && !peer_count_?"Pair a computer in Bluetooth Settings.":"");
        }else{
            CalcKeyboardOutputStatus status{};status.struct_size=sizeof(status);
            connected_=output_ && output_->status(output_->context,&status)==CALC_OK && status.connected;
            media_ready_=output_ && output_->struct_size>=sizeof(*output_) && output_->consumer;
            pointer_ready_=connected_;
            if(handle_ && (!connected_ || !status.armed)){pause();status_.set_text("USB DISCONNECTED - OUTPUT DISABLED");}
            if(!connected_ && enabling_){enabling_=false;status_.set_text("USB DISCONNECTED - OUTPUT DISABLED");}
            can_start_=connected_ && !handle_ && !enabling_;host_leds_=status.host_leds;
            leds_.set_text(!output_?"Keyboard service unavailable.":!connected_?"Connect the Pico USB cable to a computer.":(host_leds_&2)?"Host Caps Lock is on.":"");
        }
        route_.set_enabled(!handle_ && !enabling_);
        if(enabling_)can_start_=false;
    }
    const CalcApi* api_;calc::sdk::Canvas canvas_;const CalcKeyboardOutputApi* output_;
    const CalcBluetoothHidApi* hid_{calc_bluetooth_hid_is_available(api_)?api_->bluetooth_hid:nullptr};
    std::array<CalcBluetoothPeer,8> peers_{};std::array<std::string_view,8> names_{};
    static constexpr std::array<std::string_view,3> routes_{"USB cable","Bluetooth","USB receiver"};
    calc::receiver::Receiver receiver_{api_};
    bool dongle_{},can_start_{},want_mouse_{},drawn_ready_{},drawn_busy_{};
    std::size_t peer_count_{};bool bluetooth_{},loaded_{},connected_{};
    calc::sdk::VersionedSettings<1> settings_{api_->files,"connection.pset"};
    enum class View { initial,setup,keyboard,mouse,media };
    View view_{View::initial};
    std::size_t drawn_route_{},drawn_peers_{},selected_peer_{};
    std::uint32_t start_key_{};
    calc::ui::ListBox route_{4,{14,78,292,78},[]{auto s=calc::ui::default_style;s.text_scale=2;s.padding=7;return s;}()};
    CalcKeyboardOutputHandle handle_{};std::uint32_t host_leds_{};bool pending_{};CalcKeyboardReport report_{};keyboard_app::HeldKeys keys_;
    keyboard_app::MouseMode mouse_;keyboard_app::Motion motion_{};
    bool pointer_pending_{},pointer_ready_{};
    bool enabling_{};std::uint64_t enable_deadline_{};
    picoos::terminal_ui::TextLine<> status_{2,{14,223,292,15},0xffbd80,background},leds_{3,{14,244,292,15},0xc9d4e4,background};
    calc::ui::Label section_{6,{12,51,294,24},"Connection",[]{auto s=calc::ui::default_style;s.text_scale=2;s.padding=2;return s;}()};
    picoos::terminal_ui::TextLine<> destination_{9,{14,87,292,14},0x5cdbdc,background};
    picoos::terminal_ui::TextLine<> hint_{7,{14,267,292,14},0xffffff,background},footer_{10,{14,298,292,15},0xc9d4e4,background};
    picoos::terminal_ui::TextLine<> movement_{11,{14,159,292,14},0xffffff,background},clicks_{12,{14,185,292,14},0xffffff,background};
    picoos::terminal_ui::TextLine<> volume_{13,{14,211,292,14},0xffffff,background};
    bool preference_failed_{},restored_mouse_{},media_{},media_ready_{},media_switch_{},media_toggle_held_{},media_pending_{},preference_active_{};
    std::uint16_t media_usage_{};
    char mode_path_[24]{"m0000000000000000.pset"};
    calc::ui::Form<10> form_;
};
}
extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api,const CalcLaunchInfo* launch){
    if(!calc::sdk::compatible(api,CALC_CAPABILITY_CORE|CALC_CAPABILITY_DISPLAY|CALC_CAPABILITY_INPUT,28) || !launch)return CALC_ERROR_INCOMPATIBLE_ABI;
    if(initialized_marker != 0x554b4244U)return CALC_ERROR_IO;
    App app(api);return app.run(*launch);
}
