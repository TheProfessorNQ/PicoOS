#pragma once
#include "app/bluetooth.hpp"
#include <calc/bluetooth_hid_owner.hpp>
#include <memory>

namespace calc::app::bluetooth {
// Report-mode HID device with explicit peer admission and checked L2CAP sends.
// Keep this small callback owner resident; allocate profile state only on open.
class ClassicHidTransport final {
public:
    explicit ClassicHidTransport(Manager& manager):manager_(manager){}
    calc::bluetooth::Result open(calc::bluetooth::PeerHandle,calc::bluetooth::SessionHandle&);
    calc::bluetooth::hid::Owner* owner(){return storage_?&storage_->owner:nullptr;}
    const calc::bluetooth::hid::Owner* owner() const {return storage_?&storage_->owner:nullptr;}
    void poll();
    void close();
    void app_exit(){close();}
private:
    struct Storage {
        explicit Storage(calc::bluetooth::Model& model):owner(model){}
        calc::bluetooth::hid::Owner owner;
        calc::bluetooth::Address target{};
        std::array<std::uint8_t,768> sdp{};
        std::array<std::uint8_t,10> reply{};
        std::uint16_t control{},interrupt{},connection{HCI_CON_HANDLE_INVALID};
        std::uint8_t reply_size{};
        bool control_open{},interrupt_open{},send_pending{},closing{},disconnecting{};
    };
    static void packet(std::uint8_t,std::uint16_t,std::uint8_t*,std::uint16_t);
    static void timeout(btstack_timer_source_t*);
    void event(std::uint8_t,std::uint16_t,std::uint8_t*,std::uint16_t);
    void command(std::span<const std::uint8_t>);
    void disconnect();
    void finish();
    void arm(std::uint32_t);
    void disarm();
    static ClassicHidTransport* instance_;
    Manager& manager_;
    std::unique_ptr<Storage> storage_;
    btstack_packet_callback_registration_t hci_{};
    btstack_timer_source_t timer_{};
    bool registered_{},claimed_{},timer_active_{},sdp_registered_{},pumping_{};
};
}
