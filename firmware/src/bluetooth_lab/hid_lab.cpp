#include "hid_lab.hpp"
#include "lab_keyboard.h"
#include <calc/bluetooth_hid.hpp>
#include <btstack.h>
#include <ble/gatt-service/hids_device.h>
#include <pico/cyw43_arch.h>
#include <pico/stdlib.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>

namespace picoos::hid_lab {
namespace {
namespace hid = calc::bluetooth::hid;
hid::Device device;
calc::bluetooth::Session session{};
std::uint16_t generation{};
std::array<hids_device_report_t, hid::report_count> reports{};
btstack_packet_callback_registration_t hci_events{}, security_events{};
hci_con_handle_t host = HCI_CON_HANDLE_INVALID;
bool ready{}, secured{}, advertising{}, send_requested{}, disconnect_requested{};
std::uint8_t subscriptions{};
absolute_time_t advertising_deadline{}, pairing_deadline{};
std::uint8_t advertisement[]{
    0x02, BLUETOOTH_DATA_TYPE_FLAGS, 0x06,
    0x03, BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS, 0x12,0x18,
    0x0f, BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME,
    'P','i','c','o','O','S',' ','H','I','D',' ','L','a','b'
};
std::uint32_t now() { return to_ms_since_boot(get_absolute_time()); }
void pump() {
    if (host == HCI_CON_HANDLE_INVALID || disconnect_requested) return;
    if (!secured && time_reached(pairing_deadline)) device.transport_failed(session.handle);
    if (device.disconnect_required(now())) {
        if (gap_disconnect(host) == ERROR_CODE_SUCCESS) disconnect_requested = true;
        return;
    }
    hid::Report report{};
    if (secured && !send_requested && device.front(session.handle, report)) {
        send_requested = true;
        if (hids_device_request_can_send_now_event(host) != ERROR_CODE_SUCCESS) {
            send_requested = false;
            device.transport_failed(session.handle);
        }
    }
}
void close() {
    advertising = false;
    gap_advertisements_enable(0);
    if (host != HCI_CON_HANDLE_INVALID) static_cast<void>(device.close(session.handle, now()));
    pump();
}
void get_report(const hci_con_handle_t connection, const hid_report_type_t type,
                const std::uint16_t id, const std::uint16_t size, std::uint8_t* out) {
    std::memset(out, 0, size);
    hid::Report report{};
    if (connection == host && secured && type == HID_REPORT_TYPE_INPUT && id <= 255U &&
        device.current(session.handle, static_cast<std::uint8_t>(id), report))
        std::memcpy(out, report.bytes.data(), std::min<std::size_t>(report.size, size));
}
void packet_handler(std::uint8_t packet_type, std::uint16_t, std::uint8_t* packet,
                    std::uint16_t size) {
    if (packet_type != HCI_EVENT_PACKET || size < 3U) return;
    const auto event = hci_event_packet_get_type(packet);
    if (event == BTSTACK_EVENT_STATE) {
        ready = btstack_event_state_get_state(packet) == HCI_STATE_WORKING;
        if (ready) std::printf("BTLAB|HID|READY\n");
    } else if (event == HCI_EVENT_META_GAP && size >= 14U &&
               hci_event_gap_meta_get_subevent_code(packet) == GAP_SUBEVENT_LE_CONNECTION_COMPLETE &&
               gap_subevent_le_connection_complete_get_status(packet) == ERROR_CODE_SUCCESS) {
        const auto connection = gap_subevent_le_connection_complete_get_connection_handle(packet);
        if (!advertising || time_reached(advertising_deadline) || host != HCI_CON_HANDLE_INVALID ||
            generation == std::numeric_limits<std::uint16_t>::max()) {
            gap_disconnect(connection);
            return;
        }
        advertising = false;
        gap_advertisements_enable(0);
        host = connection;
        secured = send_requested = disconnect_requested = false;
        subscriptions = 0U;
        ++generation;
        // This lab accepts one host only in an operator-opened pairing window.
        // These tokens are run-local; production must supply Model/bond-resolved
        // tokens from the OS target picker, not use this lab's open admission.
        session = {{generation, 0U}, {generation, 0U}, calc::bluetooth::Profile::hid_device};
        if (device.start(session) != hid::Result::ok) { gap_disconnect(host); return; }
        pairing_deadline = make_timeout_time_ms(30'000U);
        sm_request_pairing(host);
    } else if (event == HCI_EVENT_DISCONNECTION_COMPLETE && size >= 6U &&
               hci_event_disconnection_complete_get_connection_handle(packet) == host) {
        host = HCI_CON_HANDLE_INVALID;
        secured = send_requested = disconnect_requested = false;
        subscriptions = 0U;
        device.link_lost();
        session = {};
        std::printf("BTLAB|HID|DISCONNECTED\n");
    } else if (event == SM_EVENT_PASSKEY_DISPLAY_NUMBER && size >= 16U &&
               sm_event_passkey_display_number_get_handle(packet) == host) {
        std::printf("BTLAB|HID|PASSKEY|%06u\n",
                    static_cast<unsigned>(sm_event_passkey_display_number_get_passkey(packet)));
    } else if (event == SM_EVENT_JUST_WORKS_REQUEST && size >= 4U &&
               sm_event_just_works_request_get_handle(packet) == host) {
        sm_bonding_decline(host);
        device.transport_failed(session.handle);
    } else if ((event == SM_EVENT_PAIRING_COMPLETE || event == SM_EVENT_REENCRYPTION_COMPLETE) &&
               size >= 12U && little_endian_read_16(packet, 2U) == host && host != HCI_CON_HANDLE_INVALID) {
        secured = packet[11] == ERROR_CODE_SUCCESS && gap_authenticated(host) &&
                  gap_secure_connection(host) && gap_encryption_key_size(host) == 16U;
        if (secured && device.state() == hid::State::waiting) {
            secured = device.authenticate(session.handle, session.peer, true) == hid::Result::ok;
            for (std::uint8_t id = 1U; secured && id <= hid::report_count; ++id)
                if ((subscriptions & (1U << (id - 1U))) != 0U)
                    static_cast<void>(device.subscribe(session.handle, id, true));
        }
        if (!secured) device.transport_failed(session.handle);
        std::printf("BTLAB|HID|SECURITY|%s\n", secured ? "PASS" : "FAIL");
    } else if (event == HCI_EVENT_ENCRYPTION_CHANGE && size >= 6U &&
               hci_event_encryption_change_get_connection_handle(packet) == host &&
               (hci_event_encryption_change_get_encryption_enabled(packet) == 0U ||
                hci_event_encryption_change_get_status(packet) != ERROR_CODE_SUCCESS)) {
        secured = false;
        device.transport_failed(session.handle);
    } else if (event == HCI_EVENT_HIDS_META && size >= 5U && host != HCI_CON_HANDLE_INVALID) {
        const auto subevent = hci_event_hids_meta_get_subevent_code(packet);
        if (subevent == HIDS_SUBEVENT_INPUT_REPORT_ENABLE && size >= 7U &&
            hids_subevent_input_report_enable_get_con_handle(packet) == host) {
            const auto id = hids_subevent_input_report_enable_get_report_id(packet);
            const bool enabled = hids_subevent_input_report_enable_get_enable(packet) != 0U;
            if (hid::report_size(id) != 0U) {
                const auto bit = static_cast<std::uint8_t>(1U << (id - 1U));
                if (enabled) subscriptions |= bit;
                else subscriptions &= static_cast<std::uint8_t>(~bit);
                if (secured) static_cast<void>(device.subscribe(session.handle, id, enabled));
                std::printf("BTLAB|HID|SUBSCRIBE|id=%u enabled=%u\n", id, enabled ? 1U : 0U);
            }
        } else if (subevent == HIDS_SUBEVENT_CAN_SEND_NOW &&
                   hids_subevent_can_send_now_get_con_handle(packet) == host) {
            send_requested = false;
            hid::Report report{};
            if (secured && !disconnect_requested && device.front(session.handle, report)) {
                const auto result = hids_device_send_input_report_for_id(host, report.id,
                                                                        report.bytes.data(), report.size);
                if (result == ERROR_CODE_SUCCESS) static_cast<void>(device.sent(session.handle));
                else device.transport_failed(session.handle);
                std::printf("BTLAB|HID|REPORT|id=%u %s\n", report.id,
                            result == ERROR_CODE_SUCCESS ? "QUEUED_TO_RADIO" : "FAIL");
            }
        } else if (subevent == HIDS_SUBEVENT_SUSPEND &&
                   hids_subevent_suspend_get_con_handle(packet) == host) {
            close();
        }
    }
    pump();
}
}

void initialize() {
    const auto map = hid::descriptor();
    for (std::uint8_t id = 1U; id <= hid::report_count; ++id) {
        if (btstack_hid_get_report_size_for_id(id, HID_REPORT_TYPE_INPUT, map.data(),
                static_cast<std::uint16_t>(map.size())) != hid::report_size(id)) {
            std::printf("BTLAB|HID|DESCRIPTOR|FAIL\n");
            return;
        }
    }
    l2cap_init();
    sm_init();
    sm_set_io_capabilities(IO_CAPABILITY_DISPLAY_ONLY);
    sm_set_authentication_requirements(
        SM_AUTHREQ_SECURE_CONNECTION | SM_AUTHREQ_MITM_PROTECTION | SM_AUTHREQ_BONDING);
    sm_set_secure_connections_only_mode(true);
    gap_discoverable_control(0);
    gap_connectable_control(0);
    att_server_init(profile_data, nullptr, nullptr);
    hids_device_init_with_storage(0U, map.data(), static_cast<std::uint16_t>(map.size()),
                                  static_cast<std::uint16_t>(reports.size()), reports.data());
    for (std::size_t i = 0U; i < reports.size(); ++i) {
        if (reports[i].id != i + 1U || reports[i].size != hid::report_size(reports[i].id) ||
            reports[i].type != HID_REPORT_TYPE_INPUT || reports[i].value_handle == 0U ||
            reports[i].client_configuration_handle == 0U) {
            std::printf("BTLAB|HID|GATT|FAIL\n");
            return;
        }
    }
    std::printf("BTLAB|HID|DESCRIPTOR|PASS|reports=3 engine_bytes=%u\n",
                static_cast<unsigned>(sizeof(device)));
    hids_device_register_packet_handler(packet_handler);
    hids_device_register_get_report_callback(get_report);
    hci_events.callback = packet_handler;
    hci_add_event_handler(&hci_events);
    security_events.callback = packet_handler;
    sm_add_event_handler(&security_events);
    hci_power_control(HCI_POWER_ON);
}
void command(const std::string_view text) {
    cyw43_arch_lwip_begin();
    if (text == "KEYBOARD" || text == "STATUS") {
        std::printf("BTLAB|HID|STATUS|ready=%u secured=%u subscriptions=%u queue=%u state=%u\n",
                    ready ? 1U : 0U, secured ? 1U : 0U, subscriptions,
                    static_cast<unsigned>(device.queued()), static_cast<unsigned>(device.state()));
    } else if (text == "ADVERTISE" && ready && host == HCI_CON_HANDLE_INVALID &&
               generation != std::numeric_limits<std::uint16_t>::max()) {
        bd_addr_t unused{};
        gap_advertisements_set_params(0x0060U, 0x00a0U, 0U, 0U, unused, 0x07U, 0U);
        gap_advertisements_set_data(sizeof(advertisement), advertisement);
        advertising_deadline = make_timeout_time_ms(30'000U);
        advertising = true;
        gap_advertisements_enable(1);
        std::printf("BTLAB|HID|ADVERTISE|PASS\n");
    } else if (text == "CANCEL") {
        close();
        std::printf("BTLAB|HID|CANCEL|REQUESTED\n");
    } else if (secured && device.state() == hid::State::connected &&
               device.queued() <= hid::queue_capacity - 2U) {
        auto result = hid::Result::invalid_input;
        if (text == "KEY" || text == "HOLD") {
            result = device.keyboard(session.handle, {0U, {0x73U}}); // F24, explicit operator action.
            if (result == hid::Result::ok && text == "KEY") result = device.keyboard(session.handle, {});
        } else if (text == "MOVE") {
            result = device.pointer(session.handle, {0U, 8, 0, 0});
        } else if (text == "CLICK" || text == "MOUSEDOWN") {
            result = device.pointer(session.handle, {1U, 0, 0, 0});
            if (result == hid::Result::ok && text == "CLICK") result = device.pointer(session.handle, {});
        } else if (text == "MEDIA") {
            result = device.consumer(session.handle, hid::Consumer::play_pause);
            if (result == hid::Result::ok) result = device.consumer(session.handle, hid::Consumer::released);
        }
        std::printf("BTLAB|HID|COMMAND|%s result=%u\n", result == hid::Result::ok ? "QUEUED" : "FAIL",
                    static_cast<unsigned>(result));
        pump();
    } else {
        std::printf("BTLAB|HID|COMMAND|FAIL|not-ready-or-full\n");
    }
    cyw43_arch_lwip_end();
}
void poll() {
    cyw43_arch_lwip_begin();
    if (advertising && time_reached(advertising_deadline)) {
        advertising = false;
        gap_advertisements_enable(0);
        std::printf("BTLAB|HID|ADVERTISE|EXPIRED\n");
    }
    pump();
    cyw43_arch_lwip_end();
}
} // namespace picoos::hid_lab
