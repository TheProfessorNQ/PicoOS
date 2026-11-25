#pragma once
#include "app/bluetooth.hpp"
#include <calc/ble_data_server.hpp>
#include <calc/ble_data_api.hpp>
#include <ble/att_server.h>
#include <calc/ble_gatt_database.hpp>
namespace calc::app::bluetooth {
// Resident lifetime. All public calls serialize with the shared radio context.
// This adapter never invokes app code or touches display/files from callbacks.
class DataTransport final {
public:
    explicit DataTransport(Manager& manager):manager_(manager){}
    DataTransport(const DataTransport&)=delete;
    DataTransport& operator=(const DataTransport&)=delete;
    calc::bluetooth::data::Result open(const calc::bluetooth::data::Advertising&,const CalcBleGattProfile&,std::uint32_t& session);
    calc::bluetooth::data::Result configure(std::uint32_t session,const calc::bluetooth::data::Advertising&);
    calc::bluetooth::data::Result advertise(std::uint32_t session,bool enabled);
    calc::bluetooth::data::Result notify(std::uint32_t session,std::uint32_t link,unsigned characteristic,std::span<const std::uint8_t>);
    calc::bluetooth::data::Result set_value(std::uint32_t session,std::uint32_t link,unsigned characteristic,std::span<const std::uint8_t>);
    calc::bluetooth::data::Result event(std::uint32_t session,calc::bluetooth::data::Event&);
    calc::bluetooth::data::Result inspect(std::uint32_t session,calc::bluetooth::data::Snapshot&);
    calc::bluetooth::data::Result disconnect(std::uint32_t session);
    calc::bluetooth::data::Result close(std::uint32_t session);
    const CalcBleDataApi* api() const {return api_.api();}
    void app_exit();
    void poll();
    // Internal inspection only, caller holds Manager::Lock.
    const calc::bluetooth::data::Server& state() const {return server_;}
private:
    bool initialize();
    void pump();
    void apply_advertising();
    static void packet(std::uint8_t,std::uint16_t,std::uint8_t*,std::uint16_t);
    static void can_send(void*);
    static std::uint16_t read(hci_con_handle_t,std::uint16_t,std::uint16_t,std::uint8_t*,std::uint16_t);
    static int write(hci_con_handle_t,std::uint16_t,std::uint16_t,std::uint16_t,std::uint8_t*,std::uint16_t);
    static DataTransport* instance_;
    Manager& manager_;
    calc::bluetooth::data::Server server_{};
    calc::bluetooth::data::Api<DataTransport> api_{*this};
    btstack_packet_callback_registration_t hci_{};
    btstack_context_callback_registration_t send_{};
    att_service_handler_t service_{};
    std::uint32_t send_link_{};
    std::unique_ptr<calc::bluetooth::data::Database> database_;
    std::array<std::uint8_t,6> address_{};
    bool initialized_{},attempted_{},claimed_{},advertising_{},send_pending_{},disconnect_pending_{},pumping_{};
};
}
