#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <memory>
#include <calc/api.h>

namespace calc::bluetooth::data {
inline constexpr std::size_t payload_limit=20, event_capacity=32, tx_capacity=16;
inline constexpr std::uint16_t no_connection=0xffff;
enum class Result : std::uint8_t { ok, invalid, stale, busy, disconnected, unsubscribed, overflow, fault, no_memory, disabled };
enum class State : std::uint8_t { closed, idle, advertising, connected, closing, failed };
enum class Kind : std::uint8_t { connected, disconnected, subscription, received, overflow, transport_error };
struct Packet { std::array<std::uint8_t,payload_limit> bytes{}; std::uint8_t size{}, characteristic{}; };
struct Event { Kind kind{}; std::uint32_t link{}; Packet value{}; };
struct Snapshot { State state{}; std::uint32_t link{}; std::uint32_t subscribed{}; };
struct Advertising {
    std::array<std::uint8_t,31> data{}, response{};
    std::array<char,32> name{};
    std::uint8_t data_size{}, response_size{}, name_size{};
    std::uint16_t interval_units{160}; // 100 ms; controller adds normal advertising delay.
};
bool valid_advertising(const Advertising& value);
bool valid_profile(const CalcBleGattProfile& profile);

// Shared resident/simulator policy behind the public C API. All calls
// are serialized by the radio owner. No allocation and no application callbacks
// from radio context. Each accepted RX write remains a distinct event.
class Server final {
public:
    Result open(const Advertising& config,const CalcBleGattProfile& profile,std::uint32_t& session);
    Result configure(std::uint32_t session,const Advertising& config);
    Result advertise(std::uint32_t session,bool enabled);
    bool connected(std::uint16_t connection);
    void disconnected(std::uint16_t connection);
    Result subscription(std::uint16_t connection,unsigned characteristic,bool enabled);
    Result received(std::uint16_t connection,unsigned characteristic,std::span<const std::uint8_t> bytes);
    Result notify(std::uint32_t session,std::uint32_t link,unsigned characteristic,std::span<const std::uint8_t> bytes);
    Result set_value(std::uint32_t session,std::uint32_t link,unsigned characteristic,std::span<const std::uint8_t> bytes);
    Result event(std::uint32_t session,Event& out);
    Result inspect(std::uint32_t session,Snapshot& out) const {
        out={};const auto result=check(session);if(result==Result::ok)out={state_,link_,subscribed_};return result;
    }
    bool front(Packet& out) const;
    void sent(bool accepted);
    void transport_error();
    Result disconnect(std::uint32_t session);
    Result close(std::uint32_t session);
    void radio_off();
    State state() const {return state_;}
    std::uint32_t session() const {return session_;}
    std::uint32_t link() const {return link_;}
    std::uint16_t connection() const {return connection_;}
    std::uint32_t subscribed() const {return subscribed_;}
    bool needs_disconnect() const {return connection_!=no_connection && (state_==State::closing || state_==State::failed);}
    const Advertising& advertising() const {return advertising_;}
    const CalcBleGattProfile& profile() const {return storage_->profile;}
    std::span<const std::uint8_t> readable(unsigned id) const;
private:
    Result check(std::uint32_t session) const;
    Result check_link(std::uint32_t session,std::uint32_t link) const;
    bool push(const Event& event);
    void fail(Kind why);
    void clear_link_data();
    Advertising advertising_{};
    // Allocate once on open, never in a radio callback. Inactive profiles need
    // no RX/TX queues; retain storage until an outstanding link has closed.
    struct Storage {
        CalcBleGattProfile profile{};
        std::array<Event,event_capacity> events{};
        std::array<Packet,tx_capacity> tx{};
    };
    std::unique_ptr<Storage> storage_;
    std::size_t event_head_{},event_count_{},tx_head_{},tx_count_{};
    std::uint32_t generation_{},link_generation_{},session_{},link_{};
    std::uint16_t connection_{no_connection};
    State state_{State::closed};
    Kind fault_{Kind::transport_error};
    std::uint32_t subscribed_{};
    bool fault_pending_{},close_requested_{};
};
}
