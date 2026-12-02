#include "app/bluetooth.hpp"
#include <btstack_tlv.h>
#include <ble/le_device_db.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>
using calc::app::bluetooth::Manager;
namespace calc::app::bluetooth {
// This target exercises Manager itself, with radio I/O replaced. The real
// transport sets the same flag only after registering its complete ATT table.
class HidTransport { public: static void ready(Manager& m){m.host_profile_ready_=true;} };
}
#include "bluetooth_stubs/radio_fixture.hpp"
int main(){
    {
        using namespace calc::bluetooth;
        std::vector<std::uint8_t> p(36);p[7]=2;p[8]=1;p[20]=3;
        require(calc::app::bluetooth::selected_le_peer(p.data(),Address{{0,0,0,0,0,1},AddressKind::le_public}),"resolved identity accepted");
        require(calc::app::bluetooth::selected_le_peer(p.data(),Address{{0,0,0,0,0,3},AddressKind::le_random}),"selected private address accepted");
        require(!calc::app::bluetooth::selected_le_peer(p.data(),Address{{0,0,0,0,0,1},AddressKind::le_random}),"address type mismatch rejected");
        require(!calc::app::bluetooth::selected_le_peer(p.data(),Address{{},AddressKind::le_random}),"zero private address rejected");
    }
    Manager m;require(m.initialize(true,true),"initialize");
    require(power_on==0 && m.status()==calc::app::bluetooth::Status::sleeping,"enabled Bluetooth starts asleep");
    require(m.set_enabled(false) && !m.enabled() && !m.request_radio() && power_on==0,"saved disabled preference suppresses demand");
    m.set_launch_demand(true);
    require(power_on==0,"launch cannot enable disabled Bluetooth");
    m.set_launch_demand(false);
    require(m.set_enabled(true) && m.enabled() && power_on==0,"enabling remains demand driven");
    m.set_launch_demand(true);
    require(power_on==1,"launch starts asynchronous controller");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    clock_ms+=20000; m.poll();
    require(power_off==0 && !advertising && !pairing,"launch retains idle radio without advertising or pairing");
    m.standby(true); event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});
    require(m.standby_ready() && power_on==1,"standby overrides launch demand");
    m.standby(false);
    require(power_on==2,"wake restores active launch demand");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    m.set_launch_demand(false);
    clock_ms+=15001; m.poll();
    m.set_launch_demand(true); m.set_launch_demand(false);
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});
    require(power_on==2 && m.status()==calc::app::bluetooth::Status::sleeping,"failed launch during shutdown leaves no delayed wake");
    static_cast<void>(m.request_radio());event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    require(!m.pair_new_host(),"advertised without HID profile");
    calc::app::bluetooth::HidTransport::ready(m);
    require(m.claim_profile() && !m.pair_new_host(),"pairing stole profile");m.release_profile();
    clock_ms=0xFFFFFF00U;require(m.pair_new_host() && advertising && bondable,"explicit pairing window");
    const std::vector<std::uint8_t> expected_keyboard_ad{
        2,0x01,0x06, 3,0x03,0x12,0x18, 3,0x19,0xc1,0x03,
        16,0x09,'P','i','c','o','O','S',' ','K','e','y','b','o','a','r','d'};
    require(adv==expected_keyboard_ad,"primary advertisement identifies a keyboard before connection");
    require(interval==48 && interval_max==80 && filter==0,"fast HID discovery during enrollment");
    clock_ms+=60000;m.poll();require(!advertising && !bondable && m.activity()==Manager::Activity::idle,"pair window timeout/wrap");
    require(m.host_window_expired(),"unanswered window reports no host connection");
    require(m.pair_new_host() && !m.host_window_expired(),"restart clears timeout");m.cancel();require(!advertising && !bondable && !m.host_window_expired(),"cancel advertising");
    require(m.pair_new_host(),"connect setup");
    clock_ms+=59000;connect();require(m.owns_pairing_connection(42) && pairing==1 && !advertising,"incoming connection owner");
    clock_ms+=2000;m.poll();
    require(m.activity()==Manager::Activity::pairing && !disconnected,"late host gets a fresh pairing deadline");
    compare();require(m.activity()==Manager::Activity::confirm_code && m.passkey()==123456,"numeric comparison");
    require(m.confirm() && confirmed==1,"confirmation");paired();
    require(m.activity()==Manager::Activity::paired && m.model().saved_count()==1 &&
        static_cast<bool>(m.model().pending_alias_prompt()) && !metadata.empty() && disconnected==0 && !bondable,
        "save authenticated host, close admission and allow encrypted service discovery");
    clock_ms+=59000;m.poll();
    require(disconnected==0 && !m.claim_profile() && m.owns_pairing_connection(42),"host retains link without app output");
    clock_ms+=1000;m.poll();m.poll();
    require(disconnected==1,"unclaimed setup link released once at deadline");
    drop();require(!m.owns_pairing_connection(42) && !bondable,"pair owner released");
    require(!m.pair_new_host(),"alias prompt bypassed");
    auto peer=m.model().pending_alias_prompt();require(m.model().dismiss_alias_prompt(peer)==calc::bluetooth::Result::ok,"alias dismiss");
    require(m.pair_new_host(),"unconfirmed case setup");connect();paired();
    require(m.activity()==Manager::Activity::failed,"unconfirmed pairing saved");drop();
    require(m.pair_new_host(),"weak security setup");connect();compare();require(m.confirm(),"weak confirmation setup");
    valid_security=false;paired();require(m.activity()==Manager::Activity::failed,"weak bond accepted");drop();
    require(m.pair_new_host(),"power-off while pairing setup");connect();
    m.shutdown();require(!advertising && !bondable && !m.owns_pairing_connection(42),"shutdown clears pairing connection");
    valid_security=true;
    require(m.initialize(true,true),"restart manager after shutdown rollback");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    require(m.pair_new_host(),"stale connection blocked pairing after shutdown");
    m.cancel();
    clock_ms+=15'001;m.poll();require(m.status()==calc::app::bluetooth::Status::stopping,"idle manager requests power off");
    require(!m.request_radio(),"new demand during power-off waits for OFF event");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});require(m.status()==calc::app::bluetooth::Status::initializing,"demand during stop is not lost");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    require(m.claim_profile(),"active profile demand");clock_ms+=60'000;m.poll();
    require(m.status()==calc::app::bluetooth::Status::ready,"owned profile prevents radio shutdown");m.release_profile();
    m.cancel();
    auto begin_classic=[&](){
        require(m.start_scan(),"Classic discovery starts");
        calc::bluetooth::ScanHandle row{};
        const calc::bluetooth::Address address{{0,0,0,0,0,2},calc::bluetooth::AddressKind::classic};
        require(m.model().observe({address,0,calc::bluetooth::Transport::classic,calc::bluetooth::Profile::none,"Serial peer",-30},row)==calc::bluetooth::Result::ok,"Classic scan row");
        require(m.pair(row),"Classic selected peer starts dedicated bonding");
        std::vector<std::uint8_t> connected(13);connected[0]=HCI_EVENT_CONNECTION_COMPLETE;connected[3]=43;connected[5]=2;event(connected);
        require(m.activity()==Manager::Activity::pairing,"Classic link");
    };
    std::vector<std::uint8_t> classic_compare(12);classic_compare[0]=HCI_EVENT_USER_CONFIRMATION_REQUEST;classic_compare[2]=2;little_endian_store_32(classic_compare.data(),8,654321);
    const std::vector<std::uint8_t> classic_done{GAP_EVENT_DEDICATED_BONDING_COMPLETED,0,0,2,0,0,0,0,0};
    event(classic_compare);require(classic_rejection==1,"unsolicited comparison rejected");
    begin_classic();event(classic_compare);require(m.activity()==Manager::Activity::confirm_code && m.passkey()==654321,"Classic numeric comparison visible");
    require(m.confirm() && classic_confirmation==1,"Classic explicit confirmation");classic_key=true;event(classic_done);
    require(m.activity()==Manager::Activity::paired && m.model().pending_alias_prompt(),"authenticated Classic peer saved");
    const auto classic_peer=m.model().pending_alias_prompt();
    require(m.model().set_peer_alias(classic_peer,"Workbench serial")==calc::bluetooth::Result::ok && m.persist_alias(classic_peer),"Classic alias persisted");
    m.shutdown();m.model().reset_bluetooth();require(m.initialize(true,true),"restart Classic metadata owner");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    calc::bluetooth::PeerHandle restored{};
    for(std::size_t i=0;i<m.model().saved_count();++i){const auto* row=m.model().saved_peer_at(i);if(row->display_name()=="Workbench serial")restored=row->handle;}
    using Forget=Manager::ForgetResult;
    require(restored && m.claim_profile(),"active profile before Forget");
    require(m.forget(restored)==Forget::busy && classic_key,"busy Forget preserves the bond");
    m.release_profile();
    const auto other_bond=stored_bond;
    clock_ms+=15'001;m.poll();event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});
    require(m.status()==calc::app::bluetooth::Status::sleeping,"radio idles while saved devices remain listed");
    require(m.forget(restored)==Forget::waking && classic_key,"confirmed Forget requests wake without deleting early");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    require(m.forget(restored)==Forget::removed && !classic_key && stored_bond==other_bond,
            "same selection removes only its Classic key after wake");
    require(m.forget(restored)==Forget::stale,"removed handle cannot target another entry");
    begin_classic();classic_key=true;event(classic_done);
    require(m.activity()==Manager::Activity::failed && !classic_key,"unconfirmed Classic bond discarded");
    begin_classic();event(classic_compare);require(m.confirm(),"weak Classic setup");classic_key=true;classic_key_type=UNAUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P192;event(classic_done);
    require(m.activity()==Manager::Activity::failed && !classic_key,"unauthenticated Classic key discarded");
    classic_key_type=AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P256;
    begin_classic();auto classic_passkey=classic_compare;classic_passkey[0]=HCI_EVENT_USER_PASSKEY_NOTIFICATION;event(classic_passkey);
    require(m.enter_passkey_on_peer() && m.passkey()==654321 && m.confirm(),"Classic keyboard passkey displayed without numeric acceptance");
    classic_key=true;event(classic_done);require(m.activity()==Manager::Activity::paired,"Classic keyboard passkey completion saved");
    peer=m.model().pending_alias_prompt();if(peer)require(m.model().dismiss_alias_prompt(peer)==calc::bluetooth::Result::ok,"keyboard alias dismissed");
    m.shutdown();require(m.initialize(true,true),"LE keyboard passkey setup");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    require(m.pair_new_host(),"LE keyboard pairing start");connect();
    std::vector<std::uint8_t> displayed(16);displayed[0]=SM_EVENT_PASSKEY_DISPLAY_NUMBER;displayed[2]=42;displayed[11]=1;little_endian_store_32(displayed.data(),12,234567);event(displayed,true);
    require(m.enter_passkey_on_peer() && m.passkey()==234567,"LE keyboard displays passkey");
    paired();require(m.activity()==Manager::Activity::paired,"LE passkey completion accepted with authenticated bond");drop();
    const calc::bluetooth::Address le_identity{{0,0,0,0,0,1},calc::bluetooth::AddressKind::le_public};
    calc::bluetooth::PeerHandle le_peer{};
    for(std::size_t i=0;i<m.model().saved_count();++i){
        const auto handle=m.model().saved_peer_at(i)->handle;calc::bluetooth::Address address{};
        if(m.model().peer_address(handle,address) && address==le_identity)le_peer=handle;
    }
    require(le_peer && m.forget(le_peer)==Forget::removed && !stored_bond,
            "Forget removes the exact LE bond after the remote has disconnected");
    m.shutdown();
    require(m.initialize(true,true),"standby setup");
    require(!m.request_radio(),"asynchronous radio start");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    m.standby(true);
    require(!m.request_radio() && !m.standby_ready(),"standby blocks demand until actual OFF acknowledgement");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_OFF});
    require(m.standby_ready() && m.enabled(),"standby preserves user permission but powers off radio");
    m.standby(false);
    require(m.status()==calc::app::bluetooth::Status::sleeping,"wake does not automatically reconnect");
    require(!m.request_radio(),"new explicit demand starts radio");
    event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    require(m.request_radio(),"radio usable after standby");
    peer=m.model().pending_alias_prompt();
    if(peer)require(m.model().dismiss_alias_prompt(peer)==calc::bluetooth::Result::ok,"clear previous prompt");
    require(m.start_scan(),"receiver discovery starts");
    calc::bluetooth::ScanHandle receiver{};
    const calc::bluetooth::Address receiver_address{{0,0,0,0,0,1},calc::bluetooth::AddressKind::le_public};
    require(m.model().observe({receiver_address,0,calc::bluetooth::Transport::low_energy,
        calc::bluetooth::Profile::none,"PicoKey-11223344",-20},receiver)==calc::bluetooth::Result::ok,"receiver sighting");
    require(m.pair_receiver(receiver),"start in-app passkey pairing");
    std::vector<std::uint8_t> link(36);link[0]=HCI_EVENT_META_GAP;link[2]=GAP_SUBEVENT_LE_CONNECTION_COMPLETE;link[4]=42;link[8]=1;event(link);
    std::vector<std::uint8_t> input(12);input[0]=SM_EVENT_JUST_WORKS_REQUEST;input[2]=42;input[11]=1;event(input,true);
    require(button_pair_confirmations==1,"only explicit receiver selection confirms Just Works");mitm=false;
    paired();require(m.activity()==Manager::Activity::paired && !m.model().pending_alias_prompt(),"in-app bond saved without Settings prompt");
    drop();m.shutdown();
    require(m.initialize(true,true),"restart receiver manager");event({BTSTACK_EVENT_STATE,0,HCI_STATE_WORKING});
    calc::bluetooth::Address restored_address{};require(m.receiver_at(0,restored_address) && restored_address==receiver_address,"receiver bond survives restart");
    m.shutdown();
    std::cout<<"actual Bluetooth Manager host-pairing tests passed\n";
}
