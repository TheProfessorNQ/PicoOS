#pragma once
#include <calc/ip_settings.hpp>
#include <calc/dhcp_client.hpp>
#include <calc/ethernet_diagnostics.hpp>
#include <calc/ui.hpp>
#include <memory>

namespace calc::network {
struct IpBackend {
    void* context{};
    const IpSettings* settings{};
    CalcResult (*save)(void*,const IpSettings&){};
    void (*status)(void*,char*,std::size_t){};
    DhcpClient::Status (*lease)(void*){};
    EthernetDiagnostics (*diagnostics)(void*){};
    CalcResult (*test_link_mode)(void*,EthernetLinkMode){};
};
// Observation is read-only; the optional link-mode test requires explicit
// selection and confirmation. It reconnects without persisting settings.
class IpLeaseView final {
public:
    explicit IpLeaseView(IpBackend backend,bool diagnostics=false);
    bool poll();
    bool handle(const CalcInputEvent& event);
    CalcResult draw(const sdk::Canvas& canvas);
    void invalidate(){full_=true;}
private:
    void set_mode(bool diagnostics);
    void choose_link_mode();
    void mode_controls();
    IpBackend backend_;
    bool full_{true};
    bool diagnostics_{};
    bool mode_pending_{},mode_failed_{};
    EthernetLinkMode candidate_{EthernetLinkMode::automatic};
    std::array<std::array<char,32>,6> text_{};
    std::array<ui::Label,6> names_{{
        {20,{12,52,114,20},"Connection"},{21,{12,82,114,20},"Lease length"},
        {22,{12,112,114,20},"Lease left"},{23,{12,142,114,20},"Renew in"},
        {24,{12,172,114,20},"Renewals"},{25,{12,202,114,20},"DHCP state"}}};
    std::array<ui::Label,6> values_{{
        {30,{130,52,178,20},""},{31,{130,82,178,20},""},
        {32,{130,112,178,20},""},{33,{130,142,178,20},""},
        {34,{130,172,178,20},""},{35,{130,202,178,20},""}}};
    ui::Button back_{40,{12,270,296,28},"Back to IP settings"};
    ui::Button switch_{41,{166,270,142,28},"Link details"};
    ui::Button mode_button_{42,{12,232,296,28},"Test mode: AUTO"};
    ui::Label hint_{43,{12,304,296,16},"F2: SWITCH VIEW   ESC: BACK"};
    ui::Form<16> form_;
};
// Shared draft editor. No writes or network changes before the owner accepts.
class IpEditor final {
public:
    enum class Action { none, accept, cancel };
    explicit IpEditor(const IpSettings& settings, std::string_view title="IP ADDRESS SETTINGS",IpBackend backend={});
    Action handle(const CalcInputEvent& event);
    CalcResult draw(const sdk::Canvas& canvas);
    bool poll(){return lease_view_ && lease_view_->poll();}
    const IpSettings& value() const {return value_;}
    void message(std::string_view text){message_.set_text(text);}
    void invalidate(){full_=true;if(lease_view_)lease_view_->invalidate();}
private:
    void open_lease(bool diagnostics=false);
    void enable_fields();
    IpSettings value_;
    std::string_view title_;
    bool full_{true};
    IpBackend backend_{};
    std::unique_ptr<IpLeaseView> lease_view_;
    ui::CheckBox automatic_{1,{12,42,296,24},"Automatic (DHCP)",true};
    ui::Label ip_label_{2,{12,83,94,20},"IP address"};
    ui::TextBox<15> ip_{3,{112,78,196,28}};
    ui::Label mask_label_{4,{12,121,94,20},"Subnet mask"};
    ui::TextBox<15> mask_{5,{112,116,196,28}};
    ui::Label gateway_label_{6,{12,159,94,20},"Gateway"};
    ui::TextBox<15> gateway_{7,{112,154,196,28}};
    ui::Label dns_label_{8,{12,197,94,20},"DNS server"};
    ui::TextBox<15> dns_{9,{112,192,196,28}};
    ui::Button save_{10,{12,238,142,28},"Save"};
    ui::Button cancel_{11,{166,238,142,28},"Cancel"};
    ui::Label message_{12,{12,278,296,24},""};
    ui::Button lease_button_{13,{216,238,92,28},"Lease status"};
    ui::Form<13> form_;
};
}
