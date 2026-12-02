#include "app/bluetooth.hpp"

#include <ble/le_device_db.h>
#include <btstack_tlv.h>
#include <pico/cyw43_arch.h>
#include <pico/time.h>

#include <algorithm>
#include <cstdio>

namespace calc::app::bluetooth {

bool selected_le_peer(const std::uint8_t* packet, const calc::bluetooth::Address& target) {
    using calc::bluetooth::AddressKind;
    if(target.kind==AddressKind::classic)return false;
    const auto type=gap_subevent_le_connection_complete_get_peer_address_type(packet);
    if(type>3)return false;
    bd_addr_t raw{};
    gap_subevent_le_connection_complete_get_peer_address(packet,raw);
    if((type&1U)==(target.kind==AddressKind::le_random?1U:0U) &&
       std::equal(std::begin(raw),std::end(raw),target.bytes.begin()))return true;
    if(type<2 || target.kind!=AddressKind::le_random)return false;
    gap_subevent_le_connection_complete_get_peer_resolvable_private_address(packet,raw);
    return std::any_of(std::begin(raw),std::end(raw),[](auto byte){return byte!=0;}) &&
        std::equal(std::begin(raw),std::end(raw),target.bytes.begin());
}

namespace {

using calc::bluetooth::Address;
using calc::bluetooth::AddressKind;
constexpr auto name_bytes = calc::bluetooth::maximum_name_bytes;
constexpr std::uint32_t metadata_tag = 0x50424c00U; // PBL + LE database index
constexpr std::uint32_t receiver_tag = 0x50425200U; // PBR + LE database index
constexpr std::uint32_t classic_metadata_tag = 0x50424300U; // PBC + metadata slot
constexpr std::size_t identity_bytes = 7U;
using Metadata = std::array<std::uint8_t, identity_bytes + 2U * (name_bytes + 1U)>;

std::uint32_t now_ms() { return to_ms_since_boot(get_absolute_time()); }

bool timed_out(std::uint32_t deadline) {
    return static_cast<std::int32_t>(now_ms() - deadline) >= 0;
}

Address address_from(const bd_addr_t raw, AddressKind kind) {
    Address address{};
    address.kind = kind;
    std::copy_n(raw, address.bytes.size(), address.bytes.begin());
    return address;
}

bool bond_identity(int index, Address& address, bool require_mitm=true) {
    if (index < 0 || index >= le_device_db_max_count()) return false;
    int kind = BD_ADDR_TYPE_UNKNOWN;
    bd_addr_t raw{};
    le_device_db_info(index, &kind, raw, nullptr);
    if (kind != BD_ADDR_TYPE_LE_PUBLIC && kind != BD_ADDR_TYPE_LE_RANDOM) return false;
    int authenticated{};
    int secure{};
    int key_size{};
    le_device_db_encryption_get(index, nullptr, nullptr, nullptr, &key_size,
                                &authenticated, nullptr, &secure);
    if ((require_mitm && authenticated == 0) || secure == 0 || key_size != 16) return false;
    address = address_from(raw, kind == BD_ADDR_TYPE_LE_PUBLIC ? AddressKind::le_public
                                                             : AddressKind::le_random);
    return true;
}

std::string_view fallback_name(const Address& address, std::array<char, 32>& buffer) {
    std::snprintf(buffer.data(), buffer.size(), "%s %02X:%02X:%02X:%02X:%02X:%02X",
                  address.kind == AddressKind::classic ? "Classic" : "BLE",
                  address.bytes[0], address.bytes[1], address.bytes[2],
                  address.bytes[3], address.bytes[4], address.bytes[5]);
    return buffer.data();
}

std::string_view advertising_name(const std::uint8_t* data, std::size_t length) {
    std::string_view shortened;
    for (std::size_t offset = 0U; offset < length;) {
        const auto field_size = data[offset++];
        if (field_size == 0U || field_size > length - offset) break;
        const auto type = data[offset];
        const std::string_view value(reinterpret_cast<const char*>(data + offset + 1U),
                                     field_size - 1U);
        if (type == BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME) return value;
        if (type == BLUETOOTH_DATA_TYPE_SHORTENED_LOCAL_NAME) shortened = value;
        offset += field_size;
    }
    return shortened;
}

Metadata read_metadata(int index, const Address& address, std::uint32_t base=metadata_tag) {
    Metadata metadata{};
    const btstack_tlv_t* tlv{};
    void* context{};
    btstack_tlv_get_instance(&tlv, &context);
    if (tlv == nullptr ||
        tlv->get_tag(context, base + static_cast<std::uint32_t>(index),
                     nullptr, 0U) != static_cast<int>(metadata.size()) ||
        tlv->get_tag(context, base + static_cast<std::uint32_t>(index),
                     metadata.data(), static_cast<std::uint32_t>(metadata.size())) != static_cast<int>(metadata.size()) ||
        metadata[0] != static_cast<std::uint8_t>(address.kind) ||
        !std::equal(address.bytes.begin(), address.bytes.end(), metadata.begin() + 1U) ||
        metadata[identity_bytes + name_bytes] != 0U || metadata.back() != 0U) {
        metadata.fill(0U);
    }
    return metadata;
}

bool classic_bond(const Address& address){
    bd_addr_t raw{};std::copy(address.bytes.begin(),address.bytes.end(),raw);
    link_key_t key{};link_key_type_t type{};
    return gap_get_link_key_for_bd_addr(raw,key,&type) &&
        (type==AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P192 || type==AUTHENTICATED_COMBINATION_KEY_GENERATED_FROM_P256);
}
int classic_slot(const Address& address,bool create){
    const btstack_tlv_t* tlv{};void* context{};btstack_tlv_get_instance(&tlv,&context);
    if(!tlv)return -1;
    int available=-1;
    for(unsigned i=0;i<calc::bluetooth::maximum_saved_peers;++i){
        Metadata value{};const int size=tlv->get_tag(context,classic_metadata_tag+i,value.data(),static_cast<std::uint32_t>(value.size()));
        if(size!=static_cast<int>(value.size()) || value[0]!=static_cast<std::uint8_t>(AddressKind::classic)){
            if(available<0)available=static_cast<int>(i);
            continue;
        }
        Address stored{};stored.kind=AddressKind::classic;std::copy_n(value.begin()+1,6,stored.bytes.begin());
        if(stored==address)return static_cast<int>(i);
        if(available<0 && !classic_bond(stored))available=static_cast<int>(i);
    }
    return create?available:-1;
}

}  // namespace

Manager* Manager::active_{};

Manager::Lock::Lock(const Manager& manager) : acquired_(manager.activation_enabled()) {
    if (acquired_) cyw43_arch_lwip_begin();
}

Manager::Lock::~Lock() {
    if (acquired_) cyw43_arch_lwip_end();
}

const char* status_text(const Status status) {
    switch (status) {
        case Status::disabled:
            return "disabled";
        case Status::radio_unavailable:
            return "radio-unavailable";
        case Status::initializing:
            return "initializing";
        case Status::ready:
            return "ready";
        case Status::failed:
            return "failed";
        case Status::sleeping:return "idle";
        case Status::stopping:return "stopping";
    }
    return "unknown";
}

bool Manager::initialize(const bool cyw43_ready, const bool activation_enabled) {
    if (registered_ || active_ != nullptr) {
        status_ = Status::failed;
        return false;
    }
    if (!cyw43_ready) {
        status_ = Status::radio_unavailable;
        return false;
    }
    if (!activation_enabled) {
        status_ = Status::disabled;
        return true;
    }

    activation_enabled_ = true;
    const Lock lock(*this);
    l2cap_init();
    sm_init();
    sm_set_io_capabilities(IO_CAPABILITY_DISPLAY_YES_NO);
    sm_set_authentication_requirements(
        SM_AUTHREQ_SECURE_CONNECTION | SM_AUTHREQ_MITM_PROTECTION | SM_AUTHREQ_BONDING);
    sm_set_secure_connections_only_mode(true);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_DISPLAY_YES_NO);
    gap_ssp_set_authentication_requirement(SSP_IO_AUTHREQ_MITM_PROTECTION_REQUIRED_GENERAL_BONDING);
    gap_ssp_set_auto_accept(0);
    gap_set_security_level(LEVEL_3);
    gap_set_bondable_mode(0);
    gap_discoverable_control(0);
    gap_connectable_control(0);

    active_ = this;
    hci_events_.callback = packet_handler;
    hci_add_event_handler(&hci_events_);
    security_events_.callback = packet_handler;
    sm_add_event_handler(&security_events_);
    registered_ = true;
    status_=Status::sleeping;
    return true;
}

bool Manager::request_radio(){
    const Lock lock(*this);
    if(standby_ || !enabled() || !registered_)return false;
    idle_deadline_=now_ms()+15'000U;
    if(status_==Status::stopping){wake_pending_=true;return false;}
    if(status_==Status::sleeping){
        status_=Status::initializing;
        if(hci_power_control(HCI_POWER_ON)!=0)status_=Status::failed;
    }
    return status_==Status::ready;
}

void Manager::set_launch_demand(bool active) {
    const Lock lock(*this);
    if (launch_demand_==active) return;
    launch_demand_=active;
    if (!active && status_==Status::ready) idle_deadline_=now_ms()+15'000U;
    // The OFF callback checks this lease again; an aborted launch must not
    // leave an unconditional wake request queued during power-down.
    if (active && status_!=Status::stopping) static_cast<void>(request_radio());
}

bool Manager::set_enabled(bool enabled){
    const Lock lock(*this);
    if(!activation_enabled_ || !registered_)return false;
    if(!enabled && (profile_owned_ || model_.session_count()!=0))return false;
    user_enabled_=enabled;
    if(enabled && launch_demand_ && status_!=Status::stopping) static_cast<void>(request_radio());
    if(!enabled){
        cancel();
        if(status_!=Status::sleeping && status_!=Status::stopping){
            status_=Status::stopping;
            if(hci_power_control(HCI_POWER_OFF)!=0)status_=Status::failed;
        }
    }
    ++revision_;
    return true;
}

void Manager::packet_handler(const std::uint8_t packet_type, std::uint16_t,
                             std::uint8_t* packet, const std::uint16_t size) {
    if (active_ != nullptr)
        active_->handle_packet(packet_type, packet, size);
}

void Manager::handle_packet(const std::uint8_t packet_type,
                            const std::uint8_t* packet,
                            const std::uint16_t size) {
    if (packet_type != HCI_EVENT_PACKET || size < 2U || static_cast<unsigned>(packet[1])+2U!=size) return;
    const auto event = hci_event_packet_get_type(packet);
    if (event == BTSTACK_EVENT_STATE && size >= 3U) {
        const auto state = btstack_event_state_get_state(packet);
        if (state == HCI_STATE_WORKING) {
            if(!user_enabled_ || standby_){
                status_=Status::stopping;
                if(hci_power_control(HCI_POWER_OFF)!=0)status_=Status::failed;
                return;
            }
            status_ = Status::ready;idle_deadline_=now_ms()+15'000U;
            model_.set_radio_enabled(true);
            restore_bonds();
            ++revision_;
        } else if(state==HCI_STATE_OFF && status_==Status::stopping){
            status_=Status::sleeping;model_.set_radio_enabled(false);++revision_;
            connection_=HCI_CON_HANDLE_INVALID;incoming_pairing_=confirmed_=classic_pairing_=false;
            set_activity(Activity::idle);
            if(wake_pending_ || launch_demand_){wake_pending_=false;static_cast<void>(request_radio());}
        } else if (state == HCI_STATE_OFF && status_ != Status::disabled && status_ != Status::sleeping) {
            status_ = Status::failed;
            connection_ = HCI_CON_HANDLE_INVALID;
            incoming_pairing_ = false;
            confirmed_ = false;
            classic_pairing_ = false;
            model_.set_radio_enabled(false);
            set_activity(Activity::failed);
        }
        return;
    }
    if (event == GAP_EVENT_INQUIRY_COMPLETE) {
        classic_inquiry_ = false;
        return;
    }
    if(event==HCI_EVENT_PIN_CODE_REQUEST && size>=8){
        bd_addr_t address{};hci_event_pin_code_request_get_bd_addr(packet,address);
        gap_pin_code_negative(address);return; // No guessed legacy PIN.
    }
    if(event==HCI_EVENT_USER_CONFIRMATION_REQUEST && size>=12){
        bd_addr_t address{};hci_event_user_confirmation_request_get_bd_addr(packet,address);
        if(classic_pairing_ && !timed_out(deadline_) && activity_==Activity::pairing &&
           std::equal(std::begin(address),std::end(address),std::begin(pending_address_))){
            passkey_entry_=false;passkey_=hci_event_user_confirmation_request_get_numeric_value(packet);
            if(passkey_<=999999){set_activity(Activity::confirm_code);return;}
        }
        gap_ssp_confirmation_negative(address);return;
    }
    if(event==HCI_EVENT_USER_PASSKEY_NOTIFICATION && size>=12 && classic_pairing_ && activity_==Activity::pairing){
        bd_addr_t address{};hci_event_user_passkey_notification_get_bd_addr(packet,address);
        if(!std::equal(std::begin(address),std::end(address),std::begin(pending_address_)))return;
        passkey_=hci_event_user_passkey_notification_get_numeric_value(packet);
        if(passkey_>999999){stop_pairing();return;}
        passkey_entry_=confirmed_=true;set_activity(Activity::confirm_code);return;
    }
    if(classic_pairing_){
        if(event==HCI_EVENT_CONNECTION_COMPLETE && size>=13){
            bd_addr_t address{};hci_event_connection_complete_get_bd_addr(packet,address);
            if(!std::equal(std::begin(address),std::end(address),std::begin(pending_address_)))return;
            if(hci_event_connection_complete_get_status(packet)==ERROR_CODE_SUCCESS){
                connection_=hci_event_connection_complete_get_connection_handle(packet);
                if(activity_==Activity::closing)gap_disconnect(connection_);
                else set_activity(Activity::pairing);
            }
            return;
        }
        if(event==HCI_EVENT_DISCONNECTION_COMPLETE && size>=6 &&
           hci_event_disconnection_complete_get_connection_handle(packet)==connection_){connection_=HCI_CON_HANDLE_INVALID;return;}
        if(event==GAP_EVENT_DEDICATED_BONDING_COMPLETED && size>=9){
            bd_addr_t address{};gap_event_dedicated_bonding_completed_get_address(packet,address);
            if(!std::equal(std::begin(address),std::end(address),std::begin(pending_address_)))return;
            const bool accepted=activity_!=Activity::closing && confirmed_ && gap_event_dedicated_bonding_completed_get_status(packet)==ERROR_CODE_SUCCESS;
            classic_pairing_=false;connection_=HCI_CON_HANDLE_INVALID;gap_set_bondable_mode(0);
            if(accepted)publish_classic_bond();
            else{gap_drop_link_key_for_bd_addr(address);set_activity(Activity::failed);}
            return;
        }
    }
    if (activity_ == Activity::scanning) {
        bd_addr_t raw{};
        AddressKind kind{};
        std::string_view name;
        std::int8_t rssi{};
        if (event == GAP_EVENT_ADVERTISING_REPORT && size >= 12U) {
            const auto type = gap_event_advertising_report_get_address_type(packet);
            const auto length = gap_event_advertising_report_get_data_length(packet);
            if (length > size - 12U ||
                (type != BD_ADDR_TYPE_LE_PUBLIC && type != BD_ADDR_TYPE_LE_RANDOM)) return;
            kind = type == BD_ADDR_TYPE_LE_PUBLIC ? AddressKind::le_public : AddressKind::le_random;
            gap_event_advertising_report_get_address(packet, raw);
            rssi = gap_event_advertising_report_get_rssi(packet);
            name = advertising_name(gap_event_advertising_report_get_data(packet), length);
        } else if (event == GAP_EVENT_INQUIRY_RESULT && size >= 27U) {
            kind = AddressKind::classic;
            gap_event_inquiry_result_get_bd_addr(packet, raw);
            rssi = gap_event_inquiry_result_get_rssi(packet);
            const auto length = gap_event_inquiry_result_get_name_len(packet);
            if (gap_event_inquiry_result_get_name_available(packet) && length <= size - 27U)
                name = {reinterpret_cast<const char*>(gap_event_inquiry_result_get_name(packet)), length};
        } else {
            return;
        }
        const auto address = address_from(raw, kind);
        std::array<char, name_bytes> safe_name{};
        auto length = std::min(name.size(), safe_name.size());
        if (length < name.size()) {
            while (length > 0U && (static_cast<unsigned char>(name[length]) & 0xc0U) == 0x80U)
                --length;
        }
        for (std::size_t index = 0U; index < length; ++index) {
            const auto byte = static_cast<unsigned char>(name[index]);
            safe_name[index] = byte < 0x20U || byte == 0x7fU ? ' ' : name[index];
        }
        name = {safe_name.data(), length};
        calc::bluetooth::ScanHandle handle{};
        const auto transport = kind == AddressKind::classic ? calc::bluetooth::Transport::classic
                                                            : calc::bluetooth::Transport::low_energy;
        for (std::size_t index = 0U; index < model_.scan_count(); ++index) {
            const auto* row = model_.scan_row_at(index);
            Address known{};
            if (model_.scan_address(row->handle, known) && known == address &&
                (name.empty() || name == std::string_view(row->name.data(), row->name_size))) return;
        }
        std::array<char, 32U> fallback{};
        if (name.empty()) name = fallback_name(address, fallback);
        if (model_.observe({address, 0U, transport, calc::bluetooth::Profile::none, name, rssi},
                           handle) == calc::bluetooth::Result::ok) ++revision_;
        return;
    }
    if (event == HCI_EVENT_META_GAP && size >= 14U &&
        hci_event_gap_meta_get_subevent_code(packet) == GAP_SUBEVENT_LE_CONNECTION_COMPLETE) {
        if (activity_ == Activity::advertising && incoming_pairing_ &&
            gap_subevent_le_connection_complete_get_role(packet)==1U) {
            gap_advertisements_enable(0);
            if(gap_subevent_le_connection_complete_get_status(packet)!=ERROR_CODE_SUCCESS) {
                incoming_pairing_=false;gap_set_bondable_mode(0);set_activity(Activity::failed);return;
            }
            connection_=gap_subevent_le_connection_complete_get_connection_handle(packet);
            // Names are optional and not an identity. Resolve the authenticated
            // bond before saving it; the existing alias prompt follows pairing.
            bd_addr_t raw{};gap_subevent_le_connection_complete_get_peer_address(packet,raw);
            const auto kind=gap_subevent_le_connection_complete_get_peer_address_type(packet)&1U;
            std::array<char,32> fallback{};
            const auto name=fallback_name(address_from(raw,kind==0 ? AddressKind::le_public : AddressKind::le_random),fallback);
            pending_name_.fill(0);std::copy(name.begin(),name.end(),pending_name_.begin());
            // A host can connect near the end of discovery. Give the security
            // exchange its own deadline once the incoming link exists.
            deadline_ = now_ms() + 60'000U;
            set_activity(Activity::pairing);sm_request_pairing(connection_);return;
        }
        if (activity_ != Activity::connecting && activity_ != Activity::closing) return;
        if (gap_subevent_le_connection_complete_get_status(packet) != ERROR_CODE_SUCCESS) {
            gap_set_bondable_mode(0);
            set_activity(activity_ == Activity::closing ? Activity::idle : Activity::failed);
            return;
        }
        bd_addr_t raw{};
        gap_subevent_le_connection_complete_get_peer_address(packet, raw);
        const auto peer_type = gap_subevent_le_connection_complete_get_peer_address_type(packet);
        const auto matches = std::equal(std::begin(raw), std::end(raw), std::begin(pending_address_)) &&
                             (peer_type & 1U) == static_cast<std::uint8_t>(pending_type_);
        bd_addr_t resolved_from{};
        if (size >= 26U && pending_type_ == BD_ADDR_TYPE_LE_RANDOM && peer_type >= 2U)
            gap_subevent_le_connection_complete_get_peer_resolvable_private_address(packet,
                                                                                     resolved_from);
        const auto resolved_match = size >= 26U && pending_type_ == BD_ADDR_TYPE_LE_RANDOM &&
            peer_type >= 2U &&
            std::any_of(std::begin(resolved_from), std::end(resolved_from),
                        [](std::uint8_t byte) { return byte != 0U; }) &&
            std::equal(std::begin(resolved_from), std::end(resolved_from),
                       std::begin(pending_address_));
        if (gap_subevent_le_connection_complete_get_role(packet) != 0U) return;
        connection_ = gap_subevent_le_connection_complete_get_connection_handle(packet);
        if (activity_ == Activity::closing || (!matches && !resolved_match)) {
            stop_pairing();
            return;
        }
        set_activity(Activity::pairing);
        sm_request_pairing(connection_);
        return;
    }
    if (event == HCI_EVENT_DISCONNECTION_COMPLETE && size >= 6U &&
        hci_event_disconnection_complete_get_connection_handle(packet) == connection_) {
        connection_ = HCI_CON_HANDLE_INVALID;
        incoming_pairing_ = false;
        gap_set_bondable_mode(0);
        if (activity_ == Activity::closing) set_activity(Activity::idle);
        else if (activity_ != Activity::paired && activity_ != Activity::failed)
            set_activity(Activity::failed);
        return;
    }
    if (connection_ == HCI_CON_HANDLE_INVALID || size < 4U ||
        little_endian_read_16(packet, 2U) != connection_ ||
        (activity_ != Activity::pairing && !(activity_==Activity::confirm_code && passkey_entry_)))
        return;
    if(enrolling_receiver_ && (event==SM_EVENT_NUMERIC_COMPARISON_REQUEST || event==SM_EVENT_PASSKEY_DISPLAY_NUMBER)){
        stop_pairing();return;
    }
    if (event == SM_EVENT_NUMERIC_COMPARISON_REQUEST && size >= 16U) {
        passkey_ = sm_event_numeric_comparison_request_get_passkey(packet);
        if (passkey_ <= 999'999U && sm_event_numeric_comparison_request_get_secure_connection(packet))
            set_activity(Activity::confirm_code);
        else
            stop_pairing();
    } else if(event==SM_EVENT_PASSKEY_DISPLAY_NUMBER && size>=16){
        passkey_=sm_event_passkey_display_number_get_passkey(packet);
        if(!sm_event_passkey_display_number_get_secure_connection(packet) || passkey_>999999){stop_pairing();return;}
        passkey_entry_=confirmed_=true;set_activity(Activity::confirm_code);
    } else if(event==SM_EVENT_JUST_WORKS_REQUEST && enrolling_receiver_ && size>=12 &&
              sm_event_just_works_request_get_secure_connection(packet)){
        confirmed_=true;
        sm_just_works_confirm(connection_);
    } else if (event == SM_EVENT_JUST_WORKS_REQUEST || event == SM_EVENT_PASSKEY_INPUT_NUMBER) {
        sm_bonding_decline(connection_);
        set_activity(Activity::failed);
        gap_disconnect(connection_);
    } else if (event == SM_EVENT_PAIRING_COMPLETE && size >= 14U) {
        if (sm_event_pairing_complete_get_status(packet) == ERROR_CODE_SUCCESS && confirmed_)
            publish_bond(sm_le_device_index(connection_));
        else set_activity(Activity::failed);
        finish_le_bond();
    } else if (event == SM_EVENT_REENCRYPTION_COMPLETE && size >= 12U) {
        const int index = sm_le_device_index(connection_);
        Address identity{};
        bool known = false;
        if (enrolling_receiver_ ? receiver_at(index,identity) : bond_identity(index, identity)) {
            known=enrolling_receiver_;
            for (std::size_t row = 0U; row < model_.saved_count(); ++row) {
                Address saved{};
                const auto* peer = model_.saved_peer_at(row);
                if (model_.peer_address(peer->handle, saved) && saved == identity) {
                    known = true;
                    break;
                }
            }
        }
        if (known && sm_event_reencryption_complete_get_status(packet) == ERROR_CODE_SUCCESS)
            set_activity(Activity::paired);
        else
            set_activity(Activity::failed);
        finish_le_bond();
    }
}

void Manager::finish_le_bond() {
    gap_set_bondable_mode(0);
    if (incoming_pairing_ && activity_ == Activity::paired) {
        // The central can read the HID report map and subscribe after SMP completes.
        deadline_ = now_ms() + 60'000U;
    } else {
        gap_disconnect(connection_);
    }
}

hci_con_handle_t Manager::paired_host_connection(calc::bluetooth::PeerHandle peer) const {
    Address selected{}, bonded{};
    if (incoming_pairing_ && activity_ == Activity::paired && !timed_out(deadline_) &&
        connection_ != HCI_CON_HANDLE_INVALID && !model_.pending_alias_prompt() &&
        model_.peer_address(peer, selected) && bond_identity(sm_le_device_index(connection_), bonded) &&
        selected == bonded) return connection_;
    return HCI_CON_HANDLE_INVALID;
}

void Manager::poll() {
    const Lock lock(*this);
    if(pending_action_ && status_==Status::ready){
        const auto action=pending_action_;pending_action_=0;
        if(action==1)static_cast<void>(start_scan());else static_cast<void>(pair_new_host());
    }
    const bool busy=(launch_demand_ && enabled() && !standby_) ||
        profile_owned_ || classic_inquiry_ || connection_!=HCI_CON_HANDLE_INVALID || pending_action_ ||
        (activity_!=Activity::idle && activity_!=Activity::paired && activity_!=Activity::failed);
    if(busy)idle_deadline_=now_ms()+15'000U;
    else if(status_==Status::ready && timed_out(idle_deadline_)){
        status_=Status::stopping;
        if(hci_power_control(HCI_POWER_OFF)!=0)status_=Status::failed;
    }
    if (activity_ == Activity::scanning && timed_out(deadline_)) finish_scan();
    if (activity_ == Activity::advertising && timed_out(deadline_)) {
        stop_pairing();
        host_window_expired_ = true;
    }
    if ((activity_ == Activity::connecting || activity_ == Activity::pairing ||
         activity_ == Activity::confirm_code) && timed_out(deadline_)) stop_pairing();
    if (incoming_pairing_ && activity_ == Activity::paired && timed_out(deadline_)) stop_pairing();
}

void Manager::set_activity(Activity activity) {
    if (activity != Activity::idle) host_window_expired_ = false;
    if(enrolling_receiver_ && (activity==Activity::idle || activity==Activity::failed ||
       activity==Activity::paired || activity==Activity::closing)){
        enrolling_receiver_=false;receiver_security(false);
    }
    activity_ = activity;
    if (activity != Activity::confirm_code){passkey_ = 0U;passkey_entry_=false;}
    ++revision_;
}

bool Manager::start_scan() {
    const Lock lock(*this);
    if(!request_radio()){
        if(status_==Status::initializing || status_==Status::stopping){pending_action_=1;return true;}
        return false;
    }
    if (status_ != Status::ready || profile_owned_ || classic_inquiry_ ||
        connection_ != HCI_CON_HANDLE_INVALID ||
        (activity_ != Activity::idle && activity_ != Activity::paired &&
         activity_ != Activity::failed) ||
        model_.begin_scan() != calc::bluetooth::Result::ok) return false;
    gap_set_scan_parameters(1U, 0x0060U, 0x0030U);
    gap_start_scan();
    classic_inquiry_ = gap_inquiry_start(4U) == ERROR_CODE_SUCCESS;
    deadline_ = now_ms() + 6'000U;
    set_activity(Activity::scanning);
    return true;
}

void Manager::set_keyboard_advertising_data() {
    static std::uint8_t data[]{
        2, BLUETOOTH_DATA_TYPE_FLAGS, 6,
        3, BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS, 0x12, 0x18,
        3, BLUETOOTH_DATA_TYPE_APPEARANCE, static_cast<std::uint8_t>(keyboard_appearance & 0xff),
        static_cast<std::uint8_t>(keyboard_appearance >> 8),
        16, BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME, 'P','i','c','o','O','S',' ','K','e','y','b','o','a','r','d'
    };
    static_assert(sizeof(data) <= 31, "Keyboard identity must fit one legacy advertisement");
    gap_advertisements_set_data(sizeof(data),data);
}

bool Manager::pair_new_host() {
    const Lock lock(*this);
    if(!request_radio()){
        if(status_==Status::initializing || status_==Status::stopping){pending_action_=2;return true;}
        return false;
    }
    if(!host_profile_ready_ || status_!=Status::ready || profile_owned_ || classic_inquiry_ ||
       connection_!=HCI_CON_HANDLE_INVALID || model_.pending_alias_prompt() ||
       model_.saved_count()>=calc::bluetooth::maximum_saved_peers ||
       (activity_!=Activity::idle && activity_!=Activity::paired && activity_!=Activity::failed)) return false;
    if(prepare_host_profile_)prepare_host_profile_();
    bd_addr_t unused{};
    // Open admission exists only in this user-requested pairing window.
    // Normal profile selection keeps its identity whitelist.
    gap_advertisements_set_params(48,80,0,0,unused,7,0); // HID discovery: 30-50 ms
    set_keyboard_advertising_data();
    gap_set_bondable_mode(1);confirmed_=false;incoming_pairing_=true;
    deadline_=now_ms()+60'000U;
    set_activity(Activity::advertising);gap_advertisements_enable(1);return true;
}

void Manager::finish_scan() {
    gap_stop_scan();
    if (classic_inquiry_) static_cast<void>(gap_inquiry_stop());
    model_.end_scan();
    set_activity(Activity::idle);
}

bool Manager::pair(calc::bluetooth::ScanHandle peer) {
    const Lock lock(*this);
    Address address{};
    const auto* row = model_.scan_row(peer);
    if (status_ != Status::ready || profile_owned_ || row == nullptr || model_.pending_alias_prompt() ||
        model_.saved_count() >= calc::bluetooth::maximum_saved_peers ||
        connection_ != HCI_CON_HANDLE_INVALID ||
        (activity_ != Activity::idle && activity_ != Activity::scanning &&
         activity_ != Activity::failed && activity_ != Activity::paired) ||
        !model_.scan_address(peer, address)) return false;
    if (activity_ == Activity::scanning) finish_scan();
    gap_set_bondable_mode(1);
    pending_name_ = row->name;
    if (pending_name_[0] == '\0') {
        std::array<char, 32> fallback{};
        const auto name = fallback_name(address, fallback);
        std::copy(name.begin(), name.end(), pending_name_.begin());
    }
    std::copy(address.bytes.begin(), address.bytes.end(), pending_address_);
    classic_pairing_=address.kind==AddressKind::classic;
    pending_type_ = address.kind == AddressKind::le_public ? BD_ADDR_TYPE_LE_PUBLIC
                                                         : BD_ADDR_TYPE_LE_RANDOM;
    deadline_ = now_ms() + 40'000U;
    confirmed_ = false;
    set_activity(Activity::connecting);
    if(classic_pairing_){
        if(gap_dedicated_bonding(pending_address_,1)==ERROR_CODE_SUCCESS)return true;
        classic_pairing_=false;gap_set_bondable_mode(0);set_activity(Activity::failed);return false;
    }
    if (gap_connect(pending_address_, pending_type_) == ERROR_CODE_SUCCESS) return true;
    gap_set_bondable_mode(0);
    set_activity(Activity::failed);
    return false;
}

void Manager::receiver_security(bool enable) {
    sm_set_io_capabilities(enable?IO_CAPABILITY_NO_INPUT_NO_OUTPUT:IO_CAPABILITY_DISPLAY_YES_NO);
    const auto auth=SM_AUTHREQ_SECURE_CONNECTION | SM_AUTHREQ_BONDING;
    sm_set_authentication_requirements(enable?auth:auth|SM_AUTHREQ_MITM_PROTECTION);
}

bool Manager::pair_receiver(calc::bluetooth::ScanHandle peer) {
    const Lock lock(*this);
    Address address{};
    if(!model_.scan_address(peer,address) || address.kind==AddressKind::classic || !pair(peer))return false;
    enrolling_receiver_=true;
    receiver_security(true);
    return true;
}

bool Manager::receiver_at(int slot, Address& address, std::span<char> name) const {
    if(!bond_identity(slot,address,false))return false;
    const auto record=read_metadata(slot,address,receiver_tag);
    if(!record[identity_bytes])return false;
    if(!name.empty()){
        const auto* stored=reinterpret_cast<const char*>(record.data()+identity_bytes);
        const auto length=std::min(name.size()-1,std::char_traits<char>::length(stored));
        std::copy_n(stored,length,name.begin());name[length]=0;
    }
    return true;
}

bool Manager::confirm() {
    const Lock lock(*this);
    if (activity_ != Activity::confirm_code || timed_out(deadline_)) return false;
    if(passkey_entry_)return true; // Completing entry on the other keyboard proves possession.
    confirmed_ = true;
    set_activity(Activity::pairing);
    if(classic_pairing_)gap_ssp_confirmation_response(pending_address_);
    else sm_numeric_comparison_confirm(connection_);
    return true;
}

void Manager::stop_pairing() {
    const auto previous = activity_;
    set_activity(Activity::closing);
    gap_set_bondable_mode(0);
    if(classic_pairing_){
        if(previous==Activity::confirm_code)gap_ssp_confirmation_negative(pending_address_);
        if(connection_!=HCI_CON_HANDLE_INVALID){gap_disconnect(connection_);return;}
        // No other profile can own the radio during a dedicated-bond attempt.
        // Power-down cancels the pre-handle Classic page safely, without raw HCI.
        classic_pairing_=false;status_=Status::stopping;
        if(hci_power_control(HCI_POWER_OFF)!=0)status_=Status::failed;
        return;
    }
    if(incoming_pairing_) gap_advertisements_enable(0);
    if (connection_ != HCI_CON_HANDLE_INVALID) {
        if (previous == Activity::confirm_code) sm_bonding_decline(connection_);
        gap_disconnect(connection_);
    } else if (incoming_pairing_ || gap_connect_cancel() != ERROR_CODE_SUCCESS) {
        incoming_pairing_=false;
        set_activity(Activity::idle);
    }
}

void Manager::cancel() {
    const Lock lock(*this);pending_action_=0;wake_pending_=false;
    if (activity_ == Activity::scanning) finish_scan();
    else if (activity_ == Activity::advertising || activity_ == Activity::connecting || activity_ == Activity::pairing ||
             activity_ == Activity::confirm_code) stop_pairing();
}

void Manager::restore_bonds() {
    for (int index = 0; index < le_device_db_max_count(); ++index) {
        Address address{};
        if (!bond_identity(index, address)) continue;
        const auto metadata = read_metadata(index, address);
        const auto* name = reinterpret_cast<const char*>(metadata.data() + identity_bytes);
        const auto* alias = name + name_bytes + 1U;
        std::array<char, 32U> fallback{};
        const auto display_name = *name == '\0' ? fallback_name(address, fallback)
                                                : std::string_view(name);
        calc::bluetooth::PeerHandle peer{};
        static_cast<void>(model_.restore_peer(address, display_name, alias, false, peer));
    }
    btstack_link_key_iterator_t iterator{};
    if(gap_link_key_iterator_init(&iterator)){
        bd_addr_t raw{};link_key_t key{};link_key_type_t type{};
        while(gap_link_key_iterator_get_next(&iterator,raw,key,&type)){
            const auto address=address_from(raw,AddressKind::classic);if(!classic_bond(address))continue;
            const auto slot=classic_slot(address,false);const auto metadata=slot<0?Metadata{}:read_metadata(slot,address,classic_metadata_tag);
            const auto* name=reinterpret_cast<const char*>(metadata.data()+identity_bytes);const auto* alias=name+name_bytes+1;
            std::array<char,32> fallback{};calc::bluetooth::PeerHandle peer{};
            static_cast<void>(model_.restore_peer(address,*name?std::string_view(name):fallback_name(address,fallback),alias,false,peer));
        }
        gap_link_key_iterator_done(&iterator);
    }
}

void Manager::publish_classic_bond(){
    const auto address=address_from(pending_address_,AddressKind::classic);
    if(!classic_bond(address)){gap_drop_link_key_for_bd_addr(pending_address_);set_activity(Activity::failed);return;}
    const auto slot=classic_slot(address,false);const auto metadata=slot<0?Metadata{}:read_metadata(slot,address,classic_metadata_tag);
    const auto* alias=reinterpret_cast<const char*>(metadata.data()+identity_bytes+name_bytes+1);
    calc::bluetooth::PeerHandle peer{};
    if(model_.restore_peer(address,pending_name_.data(),alias,true,peer)!=calc::bluetooth::Result::ok){set_activity(Activity::failed);return;}
    set_activity(persist_alias(peer)?Activity::paired:Activity::failed);
}

void Manager::publish_bond(int index) {
    Address address{};
    if (enrolling_receiver_) {
        if (!bond_identity(index,address,false)) {set_activity(Activity::failed);return;}
        const btstack_tlv_t* tlv{};void* context{};
        btstack_tlv_get_instance(&tlv,&context);
        Metadata record{};
        record[0]=static_cast<uint8_t>(address.kind);
        std::copy(address.bytes.begin(),address.bytes.end(),record.begin()+1);
        std::copy_n(pending_name_.begin(),name_bytes,record.begin()+identity_bytes);
        const bool saved=tlv && tlv->store_tag(context,receiver_tag+static_cast<unsigned>(index),
                                                 record.data(),static_cast<uint32_t>(record.size()))==0;
        set_activity(saved?Activity::paired:Activity::failed);
        return;
    }
    if (!bond_identity(index, address)) {
        set_activity(Activity::failed);
        return;
    }
    const auto metadata = read_metadata(index, address);
    const auto* alias = reinterpret_cast<const char*>(metadata.data() +
                                                      identity_bytes + name_bytes + 1U);
    calc::bluetooth::PeerHandle peer{};
    if (model_.restore_peer(address, pending_name_.data(), alias, true, peer) !=
        calc::bluetooth::Result::ok) {
        set_activity(Activity::failed);
        return;
    }
    set_activity(persist_alias(peer) ? Activity::paired : Activity::failed);
}

bool Manager::persist_alias(calc::bluetooth::PeerHandle peer) {
    const Lock lock(*this);
    Address address{};
    const auto* saved = model_.saved_peer(peer);
    if (saved == nullptr || !model_.peer_address(peer, address)) return false;
    const btstack_tlv_t* tlv{};
    void* context{};
    btstack_tlv_get_instance(&tlv, &context);
    if (tlv == nullptr) return false;
    if(address.kind==AddressKind::classic){
        const auto slot=classic_slot(address,true);if(slot<0 || !classic_bond(address))return false;
        Metadata metadata{};metadata[0]=static_cast<std::uint8_t>(address.kind);
        std::copy(address.bytes.begin(),address.bytes.end(),metadata.begin()+1);
        std::copy_n(saved->name.begin(),saved->name_size,metadata.begin()+identity_bytes);
        std::copy_n(saved->alias.begin(),saved->alias_size,metadata.begin()+identity_bytes+name_bytes+1);
        return tlv->store_tag(context,classic_metadata_tag+static_cast<std::uint32_t>(slot),metadata.data(),static_cast<std::uint32_t>(metadata.size()))==0;
    }
    for (int index = 0; index < le_device_db_max_count(); ++index) {
        Address identity{};
        if (!bond_identity(index, identity) || identity != address) continue;
        Metadata metadata{};
        metadata[0] = static_cast<std::uint8_t>(address.kind);
        std::copy(address.bytes.begin(), address.bytes.end(), metadata.begin() + 1U);
        std::copy_n(saved->name.begin(), saved->name_size, metadata.begin() + identity_bytes);
        std::copy_n(saved->alias.begin(), saved->alias_size,
                    metadata.begin() + identity_bytes + name_bytes + 1U);
        return tlv->store_tag(context, metadata_tag + static_cast<std::uint32_t>(index),
                              metadata.data(), static_cast<std::uint32_t>(metadata.size())) == 0;
    }
    return false;
}

Manager::ForgetResult Manager::forget(calc::bluetooth::PeerHandle peer) {
    const Lock lock(*this);
    Address address{};
    if (!model_.peer_address(peer, address)) return ForgetResult::stale;
    if (standby_ || !enabled()) return ForgetResult::unavailable;
    if (profile_owned_ || connection_ != HCI_CON_HANDLE_INVALID || model_.session_count() ||
        (activity_!=Activity::idle && activity_!=Activity::paired && activity_!=Activity::failed))
        return ForgetResult::busy;
    if (!request_radio()) return status_==Status::initializing || status_==Status::stopping
        ? ForgetResult::waking : ForgetResult::unavailable;
    const btstack_tlv_t* tlv{};
    void* context{};
    btstack_tlv_get_instance(&tlv, &context);
    if (tlv == nullptr) return ForgetResult::storage_error;
    bd_addr_t raw{};std::copy(address.bytes.begin(),address.bytes.end(),raw);
    if(address.kind==AddressKind::classic){
        const auto slot=classic_slot(address,false);
        gap_drop_link_key_for_bd_addr(raw);
        link_key_t key{};link_key_type_t type{};
        if(gap_get_link_key_for_bd_addr(raw,key,&type))return ForgetResult::storage_error;
        if(slot>=0)tlv->delete_tag(context,classic_metadata_tag+static_cast<std::uint32_t>(slot));
    }else{
        const auto type=address.kind==AddressKind::le_public?BD_ADDR_TYPE_LE_PUBLIC:BD_ADDR_TYPE_LE_RANDOM;
        for(int index=0;index<le_device_db_max_count();++index){
            int kind{};bd_addr_t stored{};
            le_device_db_info(index,&kind,stored,nullptr);
            if(kind!=type || !std::equal(address.bytes.begin(),address.bytes.end(),stored))continue;
            gap_delete_bonding(type,raw);
            le_device_db_info(index,&kind,stored,nullptr);
            if(kind!=BD_ADDR_TYPE_UNKNOWN)return ForgetResult::storage_error;
            tlv->delete_tag(context,metadata_tag+static_cast<std::uint32_t>(index));
            tlv->delete_tag(context,receiver_tag+static_cast<std::uint32_t>(index));
            tlv->delete_tag(context,hid_schema_tag_base+static_cast<unsigned>(index));
        }
    }
    if(model_.forget_peer(peer)!=calc::bluetooth::Result::ok)return ForgetResult::stale;
    ++revision_;
    return ForgetResult::removed;
}

bool Manager::claim_profile(void* context, void (*cleanup)(void*)) {
    return claim_profile_link(context, cleanup, HCI_CON_HANDLE_INVALID);
}
bool Manager::claim_profile_link(void* context, void (*cleanup)(void*), hci_con_handle_t connection) {
    const Lock lock(*this);
    if(!request_radio())return false;
    if (profile_owned_ || status_ != Status::ready || classic_inquiry_ ||
        connection_ != connection || model_.session_count() != 0 ||
        (activity_ != Activity::idle && activity_ != Activity::paired && activity_ != Activity::failed))
        return false;
    profile_owned_ = true;
    profile_context_=context;profile_cleanup_=cleanup;
    if (connection != HCI_CON_HANDLE_INVALID) {
        incoming_pairing_ = false;
        connection_ = HCI_CON_HANDLE_INVALID;
    }
    return true;
}
void Manager::release_profile() {
    const Lock lock(*this);idle_deadline_=now_ms()+15'000U;
    profile_owned_ = false;
    profile_context_=nullptr;profile_cleanup_=nullptr;
}
void Manager::stop_profile_radio(const void* owner){
    const Lock lock(*this);
    if(!owns_profile(owner) || status_==Status::stopping)return;
    status_=Status::stopping;
    if(hci_power_control(HCI_POWER_OFF)!=0)status_=Status::failed;
}

void Manager::app_exit() {
    const Lock lock(*this);
    if(profile_cleanup_)profile_cleanup_(profile_context_);
    cancel();
    model_.app_exit();
}

void Manager::shutdown() {
    const Lock lock(*this);
    if(profile_cleanup_)profile_cleanup_(profile_context_);
    cancel();
    model_.set_radio_enabled(false);
    if (registered_) {
        sm_remove_event_handler(&security_events_);
        hci_remove_event_handler(&hci_events_);
        registered_ = false;
    }
    if (activation_enabled_ && status_ != Status::disabled)
        hci_power_control(HCI_POWER_OFF);
    status_ = Status::disabled;
    activation_enabled_ = false;
    connection_ = HCI_CON_HANDLE_INVALID;
    incoming_pairing_ = confirmed_ = classic_inquiry_ = classic_pairing_ = false;
    set_activity(Activity::idle);
    if (active_ == this) active_ = nullptr;
}

void Manager::standby(bool asleep) {
    const Lock lock(*this);
    if(standby_==asleep)return;
    standby_=asleep;wake_pending_=false;pending_action_=0;
    if(!asleep){
        if(launch_demand_ && status_!=Status::stopping)static_cast<void>(request_radio());
        return;
    }
    if(profile_cleanup_)profile_cleanup_(profile_context_);
    cancel();
    if(registered_ && status_!=Status::sleeping && status_!=Status::disabled && status_!=Status::stopping) {
        status_=Status::stopping;
        if(hci_power_control(HCI_POWER_OFF)!=0)status_=Status::failed;
    }
}
bool Manager::standby_ready() const {
    const Lock lock(*this);
    return status_==Status::disabled || status_==Status::sleeping || status_==Status::radio_unavailable;
}

}  // namespace calc::app::bluetooth
