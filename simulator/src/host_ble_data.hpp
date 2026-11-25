#pragma once
#include <calc/ble_data_api.hpp>
namespace calc::sim {
// Deterministic virtual central. Never uses the PC's Bluetooth radio. A harness
// explicitly connects/subscribes/writes/drains; no guessed MODUS command echo.
class HostBleData final {
public:
    const CalcBleDataApi* api() const {return api_.api();}
    bool advertising() const {return server_.state()==calc::bluetooth::data::State::advertising;}
    std::uint32_t session() const {return server_.session();}
    bool connect(){return server_.connected(connection);}
    calc::bluetooth::data::Result subscribe(bool value){return server_.subscription(connection,1,value);}
    calc::bluetooth::data::Result write(std::span<const std::uint8_t> bytes){return server_.received(connection,0,bytes);}
    calc::bluetooth::data::Packet read() const {calc::bluetooth::data::Packet p{};auto bytes=server_.readable(1);
        p.size=static_cast<std::uint8_t>(std::min(bytes.size(),p.bytes.size()));std::copy_n(bytes.begin(),p.size,p.bytes.begin());return p;}
    void disconnect(){server_.disconnected(connection);}
    void radio_off(){server_.radio_off();}
    bool take_notification(calc::bluetooth::data::Packet& out){
        if(!server_.front(out))return false;
        server_.sent(true);return true;
    }
    void transport_failure(){server_.transport_error();}
    void reclaim(){static_cast<void>(server_.close(server_.session()));server_.disconnected(connection);}
    void poll(){if(server_.needs_disconnect())disconnect();}
private:
    static constexpr std::uint16_t connection=1;
    calc::bluetooth::data::Server server_;
    calc::bluetooth::data::Api<calc::bluetooth::data::Server> api_{server_};
};
}
