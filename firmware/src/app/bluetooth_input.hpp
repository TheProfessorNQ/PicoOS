#pragma once
#include "app/bluetooth.hpp"
#include <calc/api.h>
#include <btstack_run_loop.h>
#include <memory>
#include <span>
namespace calc::app::bluetooth {
class InputTransport final {
public:
    explicit InputTransport(Manager& manager):manager_(manager){}
    const CalcBluetoothInputApi* api();
    void app_exit();
private:
    struct Storage {
        std::array<std::uint8_t,1024> descriptor{};
        std::array<CalcBluetoothInputEvent,32> events{};
        calc::bluetooth::Address target{};
        std::size_t head{},count{};
        std::uint8_t services{};
    };
    CalcResult open(std::uint32_t peer,std::uint32_t& session);
    bool valid(std::uint32_t session) const {return storage_ && session && session==session_ && !revoked_;}
    void push(CalcBluetoothInputEvent);
    void report(std::uint8_t service,std::span<const std::uint8_t> bytes);
    void ready(std::uint8_t services);
    void fail(CalcResult);
    void close();
    void finish();
    void arm(std::uint32_t ms);
    void disarm();
    std::span<const std::uint8_t> descriptor(unsigned service) const;
    static void packet(std::uint8_t,std::uint16_t,std::uint8_t*,std::uint16_t);
    static void timeout(btstack_timer_source_t*);
    static InputTransport* instance_;
    Manager& manager_;
    std::unique_ptr<Storage> storage_;
    CalcBluetoothInputApi api_{};
    btstack_packet_callback_registration_t hci_{};
    btstack_packet_callback_registration_t security_{};
    btstack_timer_source_t timer_{};
    hci_con_handle_t connection_{HCI_CON_HANDLE_INVALID};
    std::uint16_t hid_cid_{};
    std::uint32_t generation_{},session_{},state_{CALC_BT_INPUT_DISCONNECTED};
    CalcResult fault_{CALC_OK};
    bool registered_{},claimed_{},revoked_{},classic_{},timer_active_{},connecting_{};
    bool secured_{};
};
}
