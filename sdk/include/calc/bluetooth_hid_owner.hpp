#pragma once
#include <calc/bluetooth_hid.hpp>
namespace calc::bluetooth::hid {
// Private shared resident/simulator policy. The radio adapter must serialize
// calls, advertise only the selected identity, and disconnect rejected links.
// No pairing, automatic target selection, or application-visible addresses.
class Owner final {
public:
    static constexpr std::uint16_t no_connection=0xffffU;
    static constexpr std::uint32_t connection_timeout_ms=30'000U;
    explicit Owner(Model& model):model_(model) {}
    [[nodiscard]] bluetooth::Result select(PeerHandle peer,std::uint32_t now,SessionHandle& handle);
    [[nodiscard]] bool accept(SessionHandle handle,std::uint16_t connection,std::uint32_t now);
    [[nodiscard]] bool secure(std::uint16_t connection,const Address& resolved_bond,
                              bool authenticated,bool secure_connections,std::uint8_t key_bytes);
    [[nodiscard]] bool subscribe(std::uint16_t connection,std::uint8_t report,bool enabled);
    [[nodiscard]] Result keyboard(SessionHandle handle,const Keyboard& value);
    [[nodiscard]] Result pointer(SessionHandle handle,const Pointer& value);
    [[nodiscard]] Result consumer(SessionHandle handle,Consumer value);
    [[nodiscard]] Result gamepad(SessionHandle handle,const Gamepad& value);
    [[nodiscard]] bool front(std::uint16_t connection,Report& report) const;
    [[nodiscard]] bool current(std::uint16_t connection,std::uint8_t id,Report& report) const;
    void sent(std::uint16_t connection,bool accepted);
    void security_lost(std::uint16_t connection);
    void close(SessionHandle handle,std::uint32_t now);
    void app_exit(std::uint32_t now);
    void suspend() { if (live() && !closing_) device_.suspend(session_.handle); }
    void poll(std::uint32_t now);
    void disconnected(std::uint16_t connection);
    bool reconnect(std::uint16_t connection, std::uint32_t now);
    void host_suspend(bool suspended);
    bool host_suspended() const { return host_suspended_; }
    [[nodiscard]] bool disconnect_required(std::uint32_t now) const;
    [[nodiscard]] bool advertising_allowed() const;
    [[nodiscard]] bool selected_address(Address& address) const;
    [[nodiscard]] std::uint16_t connection() const { return connection_; }
    [[nodiscard]] SessionHandle handle() const { return session_.handle; }
    [[nodiscard]] State state() const { return device_.state(); }
    [[nodiscard]] std::size_t queued() const { return device_.queued(); }
    [[nodiscard]] std::uint8_t subscriptions() const { return subscriptions_; }
private:
    [[nodiscard]] bool live() const;
    void retire();
    Model& model_;
    Device device_;
    Session session_{};
    Address target_{};
    std::uint32_t started_{};
    std::uint16_t connection_{no_connection};
    std::uint8_t subscriptions_{};
    bool secured_{};
    bool closing_{};
    bool host_suspended_{};
};
}
