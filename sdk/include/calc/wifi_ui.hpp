#pragma once
#include <calc/wifi_profiles.hpp>
#include <calc/ui.hpp>
#include <calc/ip_settings_ui.hpp>
#include <memory>

namespace calc::wifi {
// Uses the ordinary editor for caret/navigation, but masks at the drawing
// boundary before any password byte reaches a display or screenshot backend.
class PasswordBox final : public ui::Control {
public:
    PasswordBox(std::uint16_t id, ui::Rect bounds):Control(id,bounds),editor_(id,bounds){}
    bool focusable() const{return true;}
    bool advance_focus_on_activation() const{return true;}
    void set_enabled(bool value){Control::set_enabled(value);editor_.set_enabled(value);damage();}
    void set_focused(bool value){focus_frame(value);editor_.set_focused(value);damage();}
    bool assign(std::string_view value){const bool ok=editor_.assign(value);damage();return ok;}
    std::string_view text() const{return editor_.text();}
    ui::Action handle(const CalcInputEvent& event){
        if(event.type==CALC_INPUT_EVENT_TEXT && (event.codepoint<32 || event.codepoint>126))return ui::Action::handled;
        const auto action=editor_.handle(event);damage();return action;
    }
    CalcResult draw(const sdk::Canvas& canvas) const;
    void wipe();
private:
    void damage(){
        if(editor_.full_damage())invalidate();else for(auto r:editor_.damage())invalidate(r);
        editor_.acknowledge_paint();
    }
    ui::TextBox<63> editor_;
};

class Settings final {
public:
    explicit Settings(Backend backend);
    ~Settings(){password_.wipe();}
    // True means close the Wi-Fi page. The owner restores Settings.
    bool handle(const CalcInputEvent& event);
    bool poll();
    CalcResult draw(const sdk::Canvas& canvas);
    void invalidate(){full_=true;if(ip_editor_)ip_editor_->invalidate();}
private:
    enum class Page { list, edit, forget, scan };
    void list();
    void edit(std::size_t index);
    void scan();
    void choose_network();
    void message(std::string_view value);
    void result(CalcResult value,const char* success);
    Backend backend_;
    Page page_{Page::list};
    bool full_{true};
    std::size_t editing_{};
    bool connect_after_save_{};
    network::IpSettings draft_ip_{};
    std::unique_ptr<network::IpEditor> ip_editor_;
    ScanResults found_{};
    std::array<std::array<char,50>,maximum_scan_results> rows_{};
    std::array<std::string_view,maximum_scan_results> items_{};
    std::array<char,80> status_bytes_{};
    std::array<char,80> message_bytes_{};
    ui::Label status_{1,{8,29,304,20},""};
    ui::Label message_{2,{8,280,304,22},""};
    ui::CheckBox enabled_{3,{12,52,292,20},"Wi-Fi enabled",true};
    ui::ListBox networks_{4,{12,78,296,120}};
    ui::Button add_{5,{12,210,90,26},"Add"};
    ui::Button edit_{6,{114,210,90,26},"Edit"};
    ui::Button connect_{7,{216,210,92,26},"Connect"};
    ui::Button prefer_{8,{12,246,142,26},"Make preferred"};
    ui::Button forget_{9,{166,246,142,26},"Forget"};
    ui::Form<9> list_form_;
    ui::Label ssid_label_{10,{12,50,296,18},"Network name (SSID)"};
    ui::TextBox<32> ssid_{11,{12,72,296,28}};
    ui::Label password_label_{12,{12,112,296,18},"Password"};
    PasswordBox password_{13,{12,134,296,28}};
    ui::CheckBox open_{14,{12,176,296,24},"Open network (no password)",false};
    ui::Button save_{15,{12,228,142,28},"Save"};
    ui::Button cancel_{16,{166,228,142,28},"Cancel"};
    ui::Button addressing_{20,{12,202,296,22},"IP settings: DHCP"};
    ui::Form<9> editor_form_;
    ui::Button rescan_{17,{12,210,90,26},"Rescan"};
    ui::Button manual_{18,{114,210,90,26},"Hidden/name"};
    ui::Button back_{19,{216,210,92,26},"Back"};
    ui::Form<6> scan_form_;
};
}
