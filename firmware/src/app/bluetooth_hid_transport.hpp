#pragma once
#include "app/bluetooth.hpp"
#include "app/bluetooth_classic_hid.hpp"
#include <calc/bluetooth_hid_owner.hpp>
#include <ble/gatt-service/hids_device.h>
#include <calc/api.h>

namespace calc::app::bluetooth {
// Resident-lifetime optional owner: initialize once, keep alive after app exit
// until the radio has disconnected. Never allocate this object on an app stack.
// Manager owns radio initialization/bonds; this adapter owns only the HID role.
class HidTransport final {
public:
    explicit HidTransport(Manager& manager, std::uint8_t (*battery)()=nullptr) : manager_(manager), owner_(manager.model()), classic_(manager), battery_(battery) {}
    HidTransport(const HidTransport&) = delete;
    HidTransport& operator=(const HidTransport&) = delete;
    [[nodiscard]] bool initialize();
    const CalcBluetoothHidApi* api();
    bool begin_pairing(){
        const Manager::Lock lock(manager_);
        if(!manager_.enabled() || manager_.profile_owned())return false;
        pair_pending_=true;static_cast<void>(manager_.request_radio());return true;
    }
    void cancel_pairing(){pair_pending_=false;manager_.cancel();}
    [[nodiscard]] calc::bluetooth::Result select(calc::bluetooth::PeerHandle peer, calc::bluetooth::SessionHandle& session);
    [[nodiscard]] calc::bluetooth::hid::Result keyboard(calc::bluetooth::SessionHandle session, const calc::bluetooth::hid::Keyboard& value);
    [[nodiscard]] calc::bluetooth::hid::Result pointer(calc::bluetooth::SessionHandle session, const calc::bluetooth::hid::Pointer& value);
    [[nodiscard]] calc::bluetooth::hid::Result consumer(calc::bluetooth::SessionHandle session, calc::bluetooth::hid::Consumer value);
    [[nodiscard]] calc::bluetooth::hid::Result gamepad(calc::bluetooth::SessionHandle session, const calc::bluetooth::hid::Gamepad& value);
    void close(calc::bluetooth::SessionHandle session);
    void app_exit();
    void suspend_outputs();
    void poll();
    [[nodiscard]] bool active() const { return static_cast<bool>(owner_.handle()) || classic_.owner()!=nullptr; }
private:
    static void packet(std::uint8_t type, std::uint16_t channel, std::uint8_t* data, std::uint16_t size);
    static void profile_packet(std::uint8_t type, std::uint16_t channel, std::uint8_t* data, std::uint16_t size);
    static void get_report(hci_con_handle_t handle, hid_report_type_t type,
                           std::uint16_t id, std::uint16_t size, std::uint8_t* out);
    void event(const std::uint8_t* data, std::uint16_t size);
    void pump();
    bool advertise_selected(bool slow);
    void stop_advertising();
    bool slow_advertising_{};
    std::uint32_t advertising_started_{};
    void authenticate();
    static HidTransport* instance_;
    Manager& manager_;
    calc::bluetooth::hid::Owner owner_;
    ClassicHidTransport classic_;
    CalcBluetoothHidApi api_{};
    std::uint8_t (*battery_)(){};
    std::uint32_t last_battery_{};
    bool sampled_battery_{}, pair_pending_{};
    std::array<hids_device_report_t, calc::bluetooth::hid::report_count> reports_{};
    btstack_packet_callback_registration_t hci_{}, sm_{};
    bool initialized_{}, attempted_{}, claimed_{}, advertising_{}, send_pending_{}, disconnect_pending_{};
};
}
