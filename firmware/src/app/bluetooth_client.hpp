#pragma once
#include "app/bluetooth.hpp"
#include <calc/api.h>
#include <ble/gatt_client.h>
#include <btstack_run_loop.h>
#include <memory>

namespace calc::app::bluetooth {
void initialize_gatt_client();
// One radio-owned client, serviced by BTstack even during a slow display call.
class ClientTransport final {
public:
    explicit ClientTransport(Manager& manager):manager_(manager){}
    const CalcBleClientApi* api();
    void app_exit();
private:
    struct Listener {gatt_client_notification_t registration{};gatt_client_characteristic_t characteristic{};bool used{};};
    struct Storage {
        std::array<CalcBleClientEvent,32> events{};
        std::array<Listener,4> listeners{};
        CalcBleClientRequest request{};
        gatt_client_service_t service{};
        gatt_client_characteristic_t characteristic{};
        calc::bluetooth::Address target{};
        std::size_t head{},count{};
        int changing_listener{-1};
        unsigned logged_reports{};
        std::uint8_t last_write_status{};
        bool listener_was_used{};
    };
    CalcResult open(unsigned saved,std::uint32_t peer,std::uint32_t& session);
    CalcResult request(std::uint32_t session,const CalcBleClientRequest&);
    bool valid(std::uint32_t session) const {return storage_ && session && session==session_ && !revoked_;}
    void push(CalcBleClientEvent event);
    void fail(CalcResult error);
    void complete(std::uint8_t status);
    void close();
    void disconnect();
    void finish_disconnect();
    void arm(std::uint32_t milliseconds);
    void disarm();
    static void packet(std::uint8_t,std::uint16_t,std::uint8_t*,std::uint16_t);
    static void timeout(btstack_timer_source_t*);
    static void can_write(void*);
    static ClientTransport* instance_;
    Manager& manager_;
    std::unique_ptr<Storage> storage_;
    CalcBleClientApi api_{};
    btstack_packet_callback_registration_t hci_{};
    btstack_context_callback_registration_t send_{};
    btstack_timer_source_t timer_{};
    hci_con_handle_t connection_{HCI_CON_HANDLE_INVALID};
    std::uint32_t generation_{},session_{},state_{CALC_BLE_CLIENT_DISCONNECTED};
    CalcResult fault_{CALC_OK};
    bool registered_{},revoked_{},connecting_{},pending_{},timer_active_{},send_pending_{},claimed_{},secure_{};
    btstack_packet_callback_registration_t security_events_{};
};
}
