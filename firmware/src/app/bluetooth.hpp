#ifndef CALC_FIRMWARE_APP_BLUETOOTH_HPP
#define CALC_FIRMWARE_APP_BLUETOOTH_HPP

#include <calc/bluetooth_model.hpp>

#include <hci.h>
#include <gap.h>
#include <l2cap.h>
#include <ble/sm.h>
#include <btstack_event.h>
#include <bluetooth_data_types.h>

#include <cstdint>
#include <array>
#include <span>

namespace calc::app::bluetooth {

// Match the selected LE identity, or a scanned private address resolved by HCI.
// Call only for a complete, successful GAP connection event (at least 36 bytes).
bool selected_le_peer(const std::uint8_t* packet, const calc::bluetooth::Address& target);

inline constexpr std::uint32_t hid_schema_tag_base=0x50485300U;

enum class Status : std::uint8_t {
    disabled,
    radio_unavailable,
    initializing,
    ready,
    failed, sleeping, stopping,
};

// Resident owner for BTstack and all future profile engines. The initial
// production integration is deliberately activation-gated and exposes no app
// capability; it establishes one CYW43/BTstack lifecycle and its measured
// fixed-memory model before pairing UI and profiles are enabled.
class Manager final {
public:
    enum class Activity : std::uint8_t {
        idle, scanning, connecting, confirm_code, pairing, closing, paired, failed, advertising,
    };
    class Lock final {
    public:
        explicit Lock(const Manager& manager);
        ~Lock();
        Lock(const Lock&) = delete;
        Lock& operator=(const Lock&) = delete;
    private:
        bool acquired_{};
    };

    Manager() = default;
    Manager(const Manager&) = delete;
    Manager& operator=(const Manager&) = delete;

    [[nodiscard]] bool initialize(bool cyw43_ready, bool activation_enabled);
    void poll();
    [[nodiscard]] bool request_radio();
    void set_launch_demand(bool active);
    [[nodiscard]] bool set_enabled(bool enabled);
    [[nodiscard]] bool enabled() const {return activation_enabled_ && user_enabled_;}
    void app_exit();
    void shutdown();
    void standby(bool asleep);
    bool standby_ready() const;
    [[nodiscard]] bool start_scan();
    // Explicit, bounded first-pair window for a computer/TV acting as central.
    // The resident HID ATT profile must already be initialized.
    [[nodiscard]] bool pair_new_host();
    [[nodiscard]] bool owns_pairing_connection(hci_con_handle_t handle) const {
        return incoming_pairing_ && connection_ == handle;
    }
    void cancel();
    [[nodiscard]] bool pair(calc::bluetooth::ScanHandle peer);
    [[nodiscard]] bool pair_receiver(calc::bluetooth::ScanHandle peer);
    bool receiver_at(int slot, calc::bluetooth::Address& address, std::span<char> name = {}) const;
    static void receiver_security(bool enable);
    [[nodiscard]] bool confirm();
    [[nodiscard]] bool persist_alias(calc::bluetooth::PeerHandle peer);
    enum class ForgetResult { removed, waking, unavailable, busy, stale, storage_error };
    [[nodiscard]] ForgetResult forget(calc::bluetooth::PeerHandle peer);
    // Profile ownership outlives app-token revocation until its link is closed.
    // Optional cleanup belongs to a resident transport, never to an app binary.
    [[nodiscard]] bool claim_profile(void* context=nullptr, void (*cleanup)(void*)=nullptr);
    void release_profile();
    // Last-resort cancellation of an owned connection attempt before it has a
    // handle. Ownership is retained until the controller reports OFF.
    void stop_profile_radio(const void* owner);
    [[nodiscard]] bool owns_profile(const void* owner) const {return profile_owned_ && profile_context_==owner;}
    [[nodiscard]] bool profile_owned() const {return profile_owned_;}
    [[nodiscard]] Activity activity() const { return activity_; }
    [[nodiscard]] bool host_window_expired() const { return host_window_expired_; }
    struct KeyboardLinkStatus {
        const char* stage{};
        std::uint8_t disconnect_reason{};
    };
    [[nodiscard]] KeyboardLinkStatus keyboard_link_status() const { return keyboard_link_; }
    [[nodiscard]] std::uint32_t passkey() const { return passkey_; }
    [[nodiscard]] bool enter_passkey_on_peer() const {return passkey_entry_;}
    [[nodiscard]] std::uint32_t revision() const { return revision_; }

    [[nodiscard]] Status status() const { return status_; }
    [[nodiscard]] bool activation_enabled() const { return activation_enabled_; }
    [[nodiscard]] calc::bluetooth::Model& model() { return model_; }
    [[nodiscard]] const calc::bluetooth::Model& model() const { return model_; }

private:
    friend class HidTransport;
    static constexpr std::uint16_t keyboard_appearance = 0x03c1;
    static void set_keyboard_advertising_data();
    static void packet_handler(std::uint8_t packet_type, std::uint16_t channel,
                               std::uint8_t* packet, std::uint16_t size);
    void handle_packet(std::uint8_t packet_type, const std::uint8_t* packet,
                       std::uint16_t size);
    void finish_scan();
    void stop_pairing();
    void finish_le_bond();
    hci_con_handle_t paired_host_connection(calc::bluetooth::PeerHandle peer) const;
    bool claim_profile_link(void* context, void (*cleanup)(void*), hci_con_handle_t connection);
    void publish_bond(int index);
    void restore_bonds();
    void publish_classic_bond();
    void set_activity(Activity activity);

    static Manager* active_;
    btstack_packet_callback_registration_t hci_events_{};
    btstack_packet_callback_registration_t security_events_{};
    calc::bluetooth::Model model_{};
    std::array<char, calc::bluetooth::maximum_name_bytes + 1U> pending_name_{};
    bd_addr_t pending_address_{};
    bd_addr_type_t pending_type_{BD_ADDR_TYPE_UNKNOWN};
    hci_con_handle_t connection_{HCI_CON_HANDLE_INVALID};
    std::uint32_t deadline_{};
    std::uint32_t idle_deadline_{};
    unsigned pending_action_{};
    bool wake_pending_{};
    bool launch_demand_{};
    bool standby_{};
    std::uint32_t passkey_{};
    std::uint32_t revision_{};
    Activity activity_{Activity::idle};
    Status status_{Status::disabled};
    bool classic_inquiry_{};
    bool confirmed_{};
    bool activation_enabled_{};
    bool user_enabled_{true};
    bool registered_{};
    bool profile_owned_{};
    void* profile_context_{};
    void (*profile_cleanup_)(void*){};
    bool host_profile_ready_{}, incoming_pairing_{};
    bool host_window_expired_{};
    KeyboardLinkStatus keyboard_link_{};
    bool classic_pairing_{};
    bool passkey_entry_{};
    bool enrolling_receiver_{};
    void (*prepare_host_profile_)(){};
};

[[nodiscard]] const char* status_text(Status status);

}  // namespace calc::app::bluetooth

#endif
