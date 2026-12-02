#include "app/bluetooth_hid_transport.hpp"
#include "app/bluetooth_hid_events.hpp"
#include "app/bluetooth_attributes.hpp"
#include <ble/le_device_db.h>
#include <ble/att_server.h>
#include <btstack_hid_parser.h>
#include <pico/time.h>
#include <algorithm>
#include <cstring>

namespace calc::app::bluetooth {
static_assert(HCI_EVENT_ENCRYPTION_CHANGE==encryption_change_event);
namespace {
namespace bt = calc::bluetooth;
namespace hid = bt::hid;
std::uint32_t now() { return to_ms_since_boot(get_absolute_time()); }
}
HidTransport* HidTransport::instance_{};

namespace {
template<class T> std::uint32_t token(T h){return (static_cast<std::uint32_t>(h.generation)<<8U)|h.index;}
template<class T> T handle(std::uint32_t v){return v>0xffffffU ? T{} : T{static_cast<std::uint16_t>(v>>8U),static_cast<std::uint8_t>(v)};}
CalcResult result(hid::Result r){
    switch(r){
        case hid::Result::ok:return CALC_OK;
        case hid::Result::busy:case hid::Result::queue_full:case hid::Result::not_ready:return CALC_ERROR_WOULD_BLOCK;
        case hid::Result::invalid_input:return CALC_ERROR_INVALID_ARGUMENT;
        default:return CALC_ERROR_INVALID_STATE;
    }
}
}
const CalcBluetoothHidApi* HidTransport::api(){
    api_={sizeof(api_),this,
        [](void* p,std::uint32_t index,CalcBluetoothPeer* out)->CalcResult{
            if(!out)return CALC_ERROR_INVALID_ARGUMENT;
            *out={};auto& s=*static_cast<HidTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
            if(!s.manager_.request_radio())return CALC_ERROR_WOULD_BLOCK;
            for(std::size_t i=0;i<s.manager_.model().saved_count();++i){
                const auto* peer=s.manager_.model().saved_peer_at(i);
                if(!peer)continue;
                if(index-- != 0)continue;
                out->token=token(peer->handle);const auto name=peer->display_name();
                std::copy(name.begin(),name.end(),out->name);return CALC_OK;
            }
            return CALC_ERROR_NOT_FOUND;
        },
        [](void* p,std::uint32_t peer,std::uint32_t* out)->CalcResult{
            if(!out || !peer)return CALC_ERROR_INVALID_ARGUMENT;
            *out=0;auto& s=*static_cast<HidTransport*>(p);const Manager::Lock lock(s.manager_);
            if(!s.manager_.enabled())return CALC_ERROR_PERMISSION_DENIED;
            if(!s.initialize())return s.manager_.profile_owned()?CALC_ERROR_RESOURCE_BUSY:CALC_ERROR_WOULD_BLOCK;
            bt::SessionHandle session{};const auto r=s.select(handle<bt::PeerHandle>(peer),session);
            if(r==bt::Result::ok){*out=token(session);return CALC_OK;}
            return r==bt::Result::radio_off?CALC_ERROR_WOULD_BLOCK:r==bt::Result::busy?CALC_ERROR_RESOURCE_BUSY:CALC_ERROR_INVALID_ARGUMENT;
        },
        [](void* p,std::uint32_t session,CalcBluetoothHidStatus* out)->CalcResult{
            if(!out || out->struct_size<sizeof(*out))return CALC_ERROR_INVALID_ARGUMENT;
            auto& s=*static_cast<HidTransport*>(p);const Manager::Lock lock(s.manager_);s.pump();
            auto* owner=s.classic_.owner();if(!owner)owner=&s.owner_;
            if(!session || token(owner->handle())!=session)return CALC_ERROR_INVALID_STATE;
            *out={sizeof(*out),owner->host_suspended()?static_cast<std::uint32_t>(CALC_BT_HID_SUSPENDED):static_cast<std::uint32_t>(owner->state()),owner->subscriptions(),static_cast<std::uint32_t>(owner->queued())};return CALC_OK;
        },
        [](void* p,std::uint32_t session,const CalcKeyboardReport* value)->CalcResult{
            if(!value || value->reserved)return CALC_ERROR_INVALID_ARGUMENT;
            hid::Keyboard report{};report.modifiers=value->modifiers;std::copy_n(value->keys,6,report.keys.begin());
            return result(static_cast<HidTransport*>(p)->keyboard(handle<bt::SessionHandle>(session),report));
        },
        [](void* p,std::uint32_t session,std::uint32_t buttons,std::int32_t x,std::int32_t y,std::int32_t wheel)->CalcResult{
            if(buttons>31 || x < -127 || x>127 || y < -127 || y>127 || wheel < -127 || wheel>127)return CALC_ERROR_INVALID_ARGUMENT;
            return result(static_cast<HidTransport*>(p)->pointer(handle<bt::SessionHandle>(session),
                {static_cast<std::uint8_t>(buttons),static_cast<std::int16_t>(x),static_cast<std::int16_t>(y),static_cast<std::int16_t>(wheel)}));
        },
        [](void* p,std::uint32_t session,std::uint32_t usage)->CalcResult{
            if(usage>65535)return CALC_ERROR_INVALID_ARGUMENT;
            return result(static_cast<HidTransport*>(p)->consumer(handle<bt::SessionHandle>(session),static_cast<hid::Consumer>(usage)));
        },
        [](void* p,std::uint32_t session,const CalcGamepadReport* value)->CalcResult{
            if(!value || value->reserved)return CALC_ERROR_INVALID_ARGUMENT;
            return result(static_cast<HidTransport*>(p)->gamepad(handle<bt::SessionHandle>(session),
                {value->buttons,value->x,value->y,value->rx,value->ry}));
        },
        [](void* p,std::uint32_t session)->CalcResult{
            auto& s=*static_cast<HidTransport*>(p);const Manager::Lock lock(s.manager_);
            auto* owner=s.classic_.owner();if(!owner)owner=&s.owner_;
            if(!session || token(owner->handle())!=session)return CALC_ERROR_INVALID_STATE;
            s.close(handle<bt::SessionHandle>(session));return CALC_OK;
        },
        [](void* p,std::uint32_t peer,std::uint64_t* out)->CalcResult{
            if(!out)return CALC_ERROR_INVALID_ARGUMENT;
            auto& s=*static_cast<HidTransport*>(p);const Manager::Lock lock(s.manager_);
            bt::Address address{};
            if(!s.manager_.model().peer_address(handle<bt::PeerHandle>(peer),address))return CALC_ERROR_NOT_FOUND;
            // FNV-1a over the bonded identity, independent of enumeration order and alias.
            std::uint64_t hash=(14695981039346656037ULL^static_cast<std::uint8_t>(address.kind))*1099511628211ULL;
            for(auto byte:address.bytes)hash=(hash^byte)*1099511628211ULL;
            *out=hash;return CALC_OK;
        }};
    return &api_;
}

bool HidTransport::initialize() {
    const Manager::Lock lock(manager_);
    if(initialized_) return true;
    if(manager_.profile_owned() || !manager_.request_radio() || instance_ || attempted_ || !initialize_attributes(manager_)) return false;
    const auto descriptor=hid::descriptor();
    for(std::uint8_t id=1;id<=hid::report_count;++id)
        if(btstack_hid_get_report_size_for_id(id,HID_REPORT_TYPE_INPUT,descriptor.data(),
            static_cast<std::uint16_t>(descriptor.size()))!=hid::report_size(id)) return false;
    attempted_=true;
    hids_device_init_with_storage(0,descriptor.data(),static_cast<std::uint16_t>(descriptor.size()),
        static_cast<std::uint16_t>(reports_.size()),reports_.data());
    for(std::size_t i=0;i<reports_.size();++i) {
        const auto& report=reports_[i];
        if(report.id!=i+1 || report.size!=hid::report_size(report.id) || report.type!=HID_REPORT_TYPE_INPUT ||
            report.value_handle==0 || report.client_configuration_handle==0) return false;
    }
    instance_=this;
    hids_device_register_packet_handler(profile_packet);
    hids_device_register_get_report_callback(get_report);
    hci_.callback=packet;sm_.callback=packet;
    hci_add_event_handler(&hci_);sm_add_event_handler(&sm_);
    initialized_=true;
    manager_.host_profile_ready_=true;
    manager_.prepare_host_profile_=[](){
        // Generic GATT profiles use their own static addresses. A bonded HID
        // host reconnects to the keyboard at the board's public address.
        gap_random_address_set_mode(GAP_RANDOM_ADDRESS_TYPE_OFF);
        attribute_identity("PicoOS Keyboard",Manager::keyboard_appearance);
        gap_scan_response_set_data(0,nullptr);
        for(auto& report:instance_->reports_)report.client_configuration_value=0;
    };
    return true;
}

bt::Result HidTransport::select(bt::PeerHandle peer, bt::SessionHandle& result) {
    const Manager::Lock lock(manager_);
    result={};
    bt::Address selected_address{};
    if(manager_.model().peer_address(peer,selected_address) && selected_address.kind==bt::AddressKind::classic)
        return classic_.open(peer,result);
    if(!initialized_ || !manager_.request_radio()) return bt::Result::radio_off;
    const auto activity=manager_.activity();
    if(activity!=Manager::Activity::idle && activity!=Manager::Activity::paired &&
        activity!=Manager::Activity::failed) return bt::Result::busy;
    const auto existing = manager_.paired_host_connection(peer);
    if(claimed_ || !manager_.claim_profile_link(this,[](void* p){static_cast<HidTransport*>(p)->app_exit();},existing)) return bt::Result::busy;
    claimed_=true;
    bt::SessionHandle session{};
    const auto selected=owner_.select(peer,now(),session);
    if(selected!=bt::Result::ok) {
        if(existing!=HCI_CON_HANDLE_INVALID)gap_disconnect(existing);
        manager_.release_profile();claimed_=false;return selected;
    }
    if(existing!=HCI_CON_HANDLE_INVALID) {
        if(!owner_.accept(session,existing,now())) {
            gap_disconnect(existing);owner_.close(session,now());pump();return bt::Result::busy;
        }
        manager_.keyboard_link_={"LINK UP",0};
        authenticate();
        for(const auto& report:reports_)if(report.client_configuration_value & 1U)
            static_cast<void>(owner_.subscribe(existing,report.id,true));
        result=session;pump();return bt::Result::ok;
    }
    if(!advertise_selected(false)){owner_.close(session,now());pump();return bt::Result::busy;}
    result=session;
    return bt::Result::ok;
}
bool HidTransport::advertise_selected(bool slow) {
    if(!slow)manager_.prepare_host_profile_();
    bt::Address address{};
    if(!owner_.selected_address(address))return false;
    bd_addr_t raw{};std::copy(address.bytes.begin(),address.bytes.end(),raw);
    gap_set_bondable_mode(0); // Reconnect only; never re-pair or overwrite a bond here.
    if(!slow && (gap_whitelist_clear()!=ERROR_CODE_SUCCESS ||
        gap_whitelist_add(address.kind==bt::AddressKind::le_public ? BD_ADDR_TYPE_LE_PUBLIC : BD_ADDR_TYPE_LE_RANDOM,
                          raw)!=ERROR_CODE_SUCCESS)) {
        return false;
    }
    bd_addr_t unused{};
    // A host may actively scan with a different address before connecting.
    // Allow scan requests; connections still require the selected allowlist entry.
    // HID over GATT, table 5.2: undirected fast reconnect for up to 30 s.
    stop_advertising();
    gap_advertisements_set_params(slow?1600:32,slow?2400:48,0,0,unused,7,2);
    Manager::set_keyboard_advertising_data();
    manager_.keyboard_link_.stage=slow?"WAITING (LOW DUTY)":"WAITING FOR HOST";
    slow_advertising_=slow;
    advertising_started_=now();
    advertising_=true;gap_advertisements_enable(1);
    return true;
}
void HidTransport::stop_advertising() {
    if(advertising_) {gap_advertisements_enable(0);advertising_=false;}
}
void HidTransport::pump() {
    classic_.poll();
    owner_.poll(now());
    if(advertising_ && owner_.advertising_allowed() && !slow_advertising_ &&
       now()-advertising_started_>=hid::Owner::connection_timeout_ms)advertise_selected(true);
    if(owner_.host_suspended())manager_.keyboard_link_.stage="HOST SUSPENDED";
    else if(owner_.state()==hid::State::connected && (owner_.subscriptions()&1U))
        manager_.keyboard_link_.stage="KEYBOARD READY";
    if(!owner_.advertising_allowed()) stop_advertising();
    if(claimed_ && !owner_.handle()) {manager_.release_profile();claimed_=false;}
    const auto connection=owner_.connection();
    if(connection==hid::Owner::no_connection || disconnect_pending_) return;
    if(owner_.disconnect_required(now())) {
        if(gap_disconnect(connection)==ERROR_CODE_SUCCESS) disconnect_pending_=true;
        return;
    }
    hid::Report report{};
    if(!send_pending_ && owner_.front(connection,report)) {
        send_pending_=true;
        if(hids_device_request_can_send_now_event(connection)!=ERROR_CODE_SUCCESS) {
            send_pending_=false;owner_.security_lost(connection);
        }
    }
}
void HidTransport::poll() {
    // Sample on the foreground thread; ATT callbacks never touch the controller bus.
    if(battery_ && manager_.status()==Status::ready && (!sampled_battery_ || now()-last_battery_>=30'000U)){
        const auto level=battery_();
        const Manager::Lock lock(manager_);
        attribute_battery_level(level);last_battery_=now();sampled_battery_=true;
    }
    manager_.poll(); // Foreground yields also service idle deadlines while an app is open.
    const Manager::Lock lock(manager_);
    if(pair_pending_ && manager_.status()==Status::ready){
        pair_pending_=false;
        if(initialize())static_cast<void>(manager_.pair_new_host());
    }
    if(!manager_.enabled())pair_pending_=false;
    if(initialized_){poll_attribute_changes();pump();}
}
void HidTransport::close(bt::SessionHandle session) {
    const Manager::Lock lock(manager_);
    if(auto* owner=classic_.owner();owner && owner->handle()==session)classic_.close();
    else owner_.close(session,now());
    pump();
}
void HidTransport::app_exit() {
    const Manager::Lock lock(manager_);classic_.app_exit();owner_.app_exit(now());pump();
}
void HidTransport::suspend_outputs() {
    const Manager::Lock lock(manager_);
    if (auto* owner=classic_.owner()) owner->suspend();
    else owner_.suspend();
    pump();
}
hid::Result HidTransport::keyboard(bt::SessionHandle session,const hid::Keyboard& value) {
    const Manager::Lock lock(manager_);auto* owner=classic_.owner();if(!owner)owner=&owner_;
    const auto result=owner->keyboard(session,value);pump();return result;
}
hid::Result HidTransport::pointer(bt::SessionHandle session,const hid::Pointer& value) {
    const Manager::Lock lock(manager_);auto* owner=classic_.owner();if(!owner)owner=&owner_;
    const auto result=owner->pointer(session,value);pump();return result;
}
hid::Result HidTransport::consumer(bt::SessionHandle session,hid::Consumer value) {
    const Manager::Lock lock(manager_);auto* owner=classic_.owner();if(!owner)owner=&owner_;
    const auto result=owner->consumer(session,value);pump();return result;
}
hid::Result HidTransport::gamepad(bt::SessionHandle session,const hid::Gamepad& value) {
    const Manager::Lock lock(manager_);auto* owner=classic_.owner();if(!owner)owner=&owner_;
    const auto result=owner->gamepad(session,value);pump();return result;
}
void HidTransport::authenticate() {
    const auto connection=owner_.connection();
    const auto index=sm_le_device_index(connection);
    bt::Address identity{};
    bool valid=index>=0 && index<le_device_db_max_count();
    int type=BD_ADDR_TYPE_UNKNOWN, authenticated{}, secure{}, bytes{};bd_addr_t raw{};
    if(valid) {
        le_device_db_info(index,&type,raw,nullptr);
        le_device_db_encryption_get(index,nullptr,nullptr,nullptr,&bytes,&authenticated,nullptr,&secure);
        valid=(type==BD_ADDR_TYPE_LE_PUBLIC || type==BD_ADDR_TYPE_LE_RANDOM) &&
              authenticated && secure && bytes==16;
        identity.kind=type==BD_ADDR_TYPE_LE_PUBLIC ? bt::AddressKind::le_public : bt::AddressKind::le_random;
        std::copy_n(raw,identity.bytes.size(),identity.bytes.begin());
    }
    const bool secured=owner_.secure(connection,identity,valid && gap_authenticated(connection),
        gap_secure_connection(connection),gap_encryption_key_size(connection));
    manager_.keyboard_link_.stage=secured?"ENCRYPTED":"BOND CHECK FAILED";
}
void HidTransport::packet(std::uint8_t type,std::uint16_t,std::uint8_t* data,std::uint16_t size) {
    if(instance_ && type==HCI_EVENT_PACKET && size>=2 && static_cast<unsigned>(data[1])+2U==size)
        instance_->event(data,size);
}
void HidTransport::profile_packet(std::uint8_t type,std::uint16_t,std::uint8_t* data,std::uint16_t size) {
    // Pinned hids_device.c writes length=4 for its 5- and 7-byte internal
    // events. This callback is private to that helper, not raw radio input.
    // Validate the exact subtype shape; leave HCI/SM packet checks strict.
    if(!instance_ || type!=HCI_EVENT_PACKET || size<3 || data[0]!=HCI_EVENT_HIDS_META)return;
    const auto sub=hci_event_hids_meta_get_subevent_code(data);
    if((sub==HIDS_SUBEVENT_INPUT_REPORT_ENABLE && size==7) ||
       ((sub==HIDS_SUBEVENT_CAN_SEND_NOW || sub==HIDS_SUBEVENT_SUSPEND || sub==HIDS_SUBEVENT_EXIT_SUSPEND) && size==5))instance_->event(data,size);
}
void HidTransport::get_report(hci_con_handle_t handle,hid_report_type_t type,
                              std::uint16_t id,std::uint16_t size,std::uint8_t* out) {
    std::memset(out,0,size);hid::Report report{};
    if(instance_ && type==HID_REPORT_TYPE_INPUT && id<=255 &&
        instance_->owner_.current(handle,static_cast<std::uint8_t>(id),report))
        std::memcpy(out,report.bytes.data(),std::min<std::size_t>(size,report.size));
}
void HidTransport::event(const std::uint8_t* data,std::uint16_t size) {
    const auto event=hci_event_packet_get_type(data);
    // Ignore another profile's link and helper events. Inactive report reads
    // already return zeros through get_report; no app input can escape here.
    if(!claimed_ && event!=BTSTACK_EVENT_STATE)return;
    if(event==BTSTACK_EVENT_STATE && size>=3 && btstack_event_state_get_state(data)==HCI_STATE_OFF) {
        advertising_=send_pending_=disconnect_pending_=false;
        owner_.disconnected(owner_.connection());owner_.close(owner_.handle(),now());
        if(claimed_) {manager_.release_profile();claimed_=false;}return;
    }
    if(event==HCI_EVENT_META_GAP && size>=14 &&
        hci_event_gap_meta_get_subevent_code(data)==GAP_SUBEVENT_LE_CONNECTION_COMPLETE &&
        gap_subevent_le_connection_complete_get_status(data)==ERROR_CODE_SUCCESS &&
        gap_subevent_le_connection_complete_get_role(data)==1) {
        const auto connection=gap_subevent_le_connection_complete_get_connection_handle(data);
        // Manager owns new-host pairing. Callback ordering is not assumed: a
        // connection arriving in its open window is for that owner. It never sends
        // HID input while the central discovers services. App output requires
        // a separate, explicit selection of that saved identity.
        if(manager_.owns_pairing_connection(connection) ||
           (manager_.incoming_pairing_ && manager_.activity()==Manager::Activity::advertising)) return;
        if(!advertising_ || !owner_.accept(owner_.handle(),connection,now())) {
            gap_disconnect(connection);return;
        }
        stop_advertising();send_pending_=disconnect_pending_=false;
        manager_.keyboard_link_.stage="LINK UP";
        sm_request_pairing(connection); // Existing bond re-encryption with bondable mode disabled.
    }
    const auto connection=owner_.connection();
    if(connection==hid::Owner::no_connection) {pump();return;}
    if(event==HCI_EVENT_DISCONNECTION_COMPLETE && size>=6 &&
        hci_event_disconnection_complete_get_connection_handle(data)==connection) {
        manager_.keyboard_link_.disconnect_reason=hci_event_disconnection_complete_get_reason(data);
        send_pending_=disconnect_pending_=false;
        if(owner_.reconnect(connection,now())) {
            if(!advertise_selected(false))owner_.close(owner_.handle(),now());
        } else owner_.disconnected(connection);
    } else if(event==HCI_EVENT_HIDS_META && size>=5) {
        const auto sub=hci_event_hids_meta_get_subevent_code(data);
        if(sub==HIDS_SUBEVENT_INPUT_REPORT_ENABLE && size>=7 &&
            hids_subevent_input_report_enable_get_con_handle(data)==connection)
            static_cast<void>(owner_.subscribe(connection,hids_subevent_input_report_enable_get_report_id(data),
                hids_subevent_input_report_enable_get_enable(data)!=0));
        else if(sub==HIDS_SUBEVENT_CAN_SEND_NOW && hids_subevent_can_send_now_get_con_handle(data)==connection) {
            send_pending_=false;hid::Report report{};
            if(!disconnect_pending_ && owner_.front(connection,report))
                owner_.sent(connection,hids_device_send_input_report_for_id(connection,report.id,
                    report.bytes.data(),report.size)==ERROR_CODE_SUCCESS);
        } else if(sub==HIDS_SUBEVENT_SUSPEND && hids_subevent_suspend_get_con_handle(data)==connection)
            owner_.host_suspend(true);
        else if(sub==HIDS_SUBEVENT_EXIT_SUSPEND && hids_subevent_exit_suspend_get_con_handle(data)==connection)
            owner_.host_suspend(false);
    } else if(hid_encryption_lost({data,size},connection)) {
        manager_.keyboard_link_.stage="ENCRYPTION LOST";
        owner_.security_lost(connection);
    } else if(size>=4 && little_endian_read_16(data,2)==connection) {
        if(event==SM_EVENT_REENCRYPTION_COMPLETE && size>=12) {
            if(sm_event_reencryption_complete_get_status(data)==ERROR_CODE_SUCCESS)authenticate();
            else {manager_.keyboard_link_.stage="ENCRYPTION FAILED";owner_.security_lost(connection);}
        } else if(event==SM_EVENT_JUST_WORKS_REQUEST || event==SM_EVENT_NUMERIC_COMPARISON_REQUEST ||
                  event==SM_EVENT_PASSKEY_INPUT_NUMBER || event==SM_EVENT_PASSKEY_DISPLAY_NUMBER ||
                  event==SM_EVENT_PAIRING_COMPLETE) {
            manager_.keyboard_link_.stage="UNEXPECTED PAIRING";
            sm_bonding_decline(connection);owner_.security_lost(connection);
        }
    }
    pump();
}
}
