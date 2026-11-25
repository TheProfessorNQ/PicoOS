#pragma once
#include "app/bluetooth.hpp"
#include <calc/api.h>
#include <btstack_run_loop.h>
#include <memory>
namespace calc::app::bluetooth {
class SerialTransport final {
public:
    explicit SerialTransport(Manager& manager):manager_(manager){}
    const CalcBluetoothSerialApi* api();
    void app_exit();
private:
    struct Storage {
        std::array<std::uint8_t,1024> rx{};
        std::array<std::uint8_t,512> tx{};
        calc::bluetooth::Address target{};
        std::size_t head{},count{},tx_size{},tx_offset{};
        std::uint8_t channel{};
    };
    CalcResult open(std::uint32_t peer,std::uint32_t channel,std::uint32_t& session);
    bool valid(std::uint32_t session) const {return storage_ && session && session==session_ && !revoked_;}
    void connect();
    void replenish();
    void fail(CalcResult error);
    void close();
    void finish();
    void arm(std::uint32_t ms);
    void disarm();
    static void packet(std::uint8_t,std::uint16_t,std::uint8_t*,std::uint16_t);
    static void timeout(btstack_timer_source_t*);
    static SerialTransport* instance_;
    Manager& manager_;
    std::unique_ptr<Storage> storage_;
    CalcBluetoothSerialApi api_{};
    btstack_packet_callback_registration_t hci_{};
    btstack_timer_source_t timer_{};
    std::uint32_t generation_{},session_{},state_{CALC_BT_SERIAL_DISCONNECTED};
    CalcResult error_{CALC_OK};
    hci_con_handle_t connection_{HCI_CON_HANDLE_INVALID};
    std::uint16_t cid_{},mtu_{};
    bool registered_{},claimed_{},revoked_{},discovering_{},timer_active_{},credit_{},send_pending_{};
};
}
