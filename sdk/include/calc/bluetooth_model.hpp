#ifndef CALC_BLUETOOTH_MODEL_HPP
#define CALC_BLUETOOTH_MODEL_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace calc::bluetooth {

constexpr std::size_t maximum_saved_peers = 8U;
constexpr std::size_t maximum_scan_rows = 8U;
constexpr std::size_t maximum_sessions = 1U;
constexpr std::size_t maximum_name_bytes = 48U;

enum class Transport : std::uint8_t {
    none = 0U,
    classic = 1U << 0U,
    low_energy = 1U << 1U,
};

enum class Profile : std::uint16_t {
    none = 0U,
    hid_device = 1U << 0U,
    hid_host = 1U << 1U,
    gatt_client = 1U << 2U,
    rfcomm = 1U << 3U,
};

[[nodiscard]] constexpr Transport operator|(const Transport left,
                                             const Transport right) {
    return static_cast<Transport>(static_cast<std::uint8_t>(left) |
                                  static_cast<std::uint8_t>(right));
}

[[nodiscard]] constexpr Profile operator|(const Profile left,
                                           const Profile right) {
    return static_cast<Profile>(static_cast<std::uint16_t>(left) |
                                static_cast<std::uint16_t>(right));
}

[[nodiscard]] constexpr bool contains(const Transport set,
                                      const Transport value) {
    return (static_cast<std::uint8_t>(set) & static_cast<std::uint8_t>(value)) ==
           static_cast<std::uint8_t>(value);
}

[[nodiscard]] constexpr bool contains(const Profile set, const Profile value) {
    return (static_cast<std::uint16_t>(set) & static_cast<std::uint16_t>(value)) ==
           static_cast<std::uint16_t>(value);
}

enum class AddressKind : std::uint8_t {
    classic,
    le_public,
    le_random,
};

struct Address final {
    std::array<std::uint8_t, 6U> bytes{};
    AddressKind kind{AddressKind::classic};

    [[nodiscard]] friend constexpr bool operator==(const Address&,
                                                    const Address&) = default;
};

// identity_token is a private, run-local value supplied by the radio backend
// after Classic bond lookup or BLE identity resolution. Zero means unresolved.
// Applications never receive this token or an Address.
struct Observation final {
    Address address{};
    std::uint32_t identity_token{};
    Transport transports{Transport::none};
    Profile profiles{Profile::none};
    std::string_view name{};
    std::int8_t rssi{};
};

template <typename Tag>
struct BasicHandle final {
    std::uint16_t generation{};
    std::uint8_t index{};

    [[nodiscard]] constexpr explicit operator bool() const {
        return generation != 0U;
    }
    [[nodiscard]] friend constexpr bool operator==(const BasicHandle&,
                                                    const BasicHandle&) = default;
};

struct ScanHandleTag;
struct PeerHandleTag;
struct SessionHandleTag;
using ScanHandle = BasicHandle<ScanHandleTag>;
using PeerHandle = BasicHandle<PeerHandleTag>;
using SessionHandle = BasicHandle<SessionHandleTag>;

struct ScanRow final {
    ScanHandle handle{};
    Transport transports{Transport::none};
    Profile profiles{Profile::none};
    std::array<char, maximum_name_bytes + 1U> name{};
    std::uint8_t name_size{};
    std::int8_t rssi{};
    bool resolved_identity{};
};

struct SavedPeer final {
    PeerHandle handle{};
    Transport transports{Transport::none};
    Profile profiles{Profile::none};
    std::array<char, maximum_name_bytes + 1U> name{};
    std::uint8_t name_size{};
    std::array<char, maximum_name_bytes + 1U> alias{};
    std::uint8_t alias_size{};

    [[nodiscard]] std::string_view display_name() const {
        if (alias_size != 0U) return {alias.data(), alias_size};
        return {name.data(), name_size};
    }
};

struct Session final {
    SessionHandle handle{};
    PeerHandle peer{};
    Profile profile{Profile::none};
};

enum class Result : std::uint8_t {
    ok,
    radio_off,
    not_scanning,
    invalid_handle,
    capacity,
    busy,
    unsupported_profile,
    invalid_name,
};

class Model final {
public:
    void set_radio_enabled(bool enabled);
    [[nodiscard]] bool radio_enabled() const { return radio_enabled_; }

    [[nodiscard]] Result begin_scan();
    void end_scan();
    [[nodiscard]] bool scanning() const { return scanning_; }
    [[nodiscard]] Result observe(const Observation& observation,
                                 ScanHandle& handle);
    [[nodiscard]] std::size_t scan_count() const { return scan_count_; }
    [[nodiscard]] const ScanRow* scan_row(ScanHandle handle) const;
    [[nodiscard]] const ScanRow* scan_row_at(std::size_t position) const;
    [[nodiscard]] bool scan_address(ScanHandle handle, Address& address) const;

    [[nodiscard]] Result save_peer(ScanHandle source, PeerHandle& handle);
    [[nodiscard]] Result restore_peer(const Address& address, std::string_view name,
                                      std::string_view alias, bool prompt, PeerHandle& handle);
    [[nodiscard]] bool peer_address(PeerHandle handle, Address& address) const;
    [[nodiscard]] Result forget_peer(PeerHandle handle);
    [[nodiscard]] std::size_t saved_count() const { return saved_count_; }
    [[nodiscard]] const SavedPeer* saved_peer(PeerHandle handle) const;
    [[nodiscard]] const SavedPeer* saved_peer_at(std::size_t position) const;
    [[nodiscard]] Result set_peer_alias(PeerHandle handle,
                                        std::string_view alias);
    [[nodiscard]] PeerHandle pending_alias_prompt() const {
        return pending_alias_prompt_;
    }
    [[nodiscard]] Result dismiss_alias_prompt(PeerHandle handle);

    [[nodiscard]] Result open_session(PeerHandle peer, Profile profile,
                                      SessionHandle& handle);
    [[nodiscard]] Result close_session(SessionHandle handle);
    [[nodiscard]] const Session* session(SessionHandle handle) const;
    [[nodiscard]] std::size_t session_count() const { return session_count_; }

    // Foreground-app cleanup preserves paired devices but revokes all transient
    // discovery and connection state. Radio disable additionally stops scanning.
    void app_exit();
    void reset_bluetooth();

private:
    struct ScanSlot final {
        ScanRow row{};
        Address address{};
        std::uint32_t identity_token{};
        std::uint32_t age{};
        bool used{};
    };

    struct PeerSlot final {
        SavedPeer peer{};
        std::uint32_t identity_token{};
        Address address{};
        bool used{};
    };

    struct SessionSlot final {
        Session value{};
        bool used{};
    };

    [[nodiscard]] static std::uint16_t next_generation(std::uint16_t current);
    static void copy_name(std::string_view source,
                          std::array<char, maximum_name_bytes + 1U>& destination,
                          std::uint8_t& size);
    void clear_scan();
    void clear_sessions();
    [[nodiscard]] ScanSlot* find_scan_slot(const Observation& observation);
    [[nodiscard]] const ScanSlot* find_scan_slot(ScanHandle handle) const;
    [[nodiscard]] PeerSlot* find_peer_slot(PeerHandle handle);
    [[nodiscard]] const PeerSlot* find_peer_slot(PeerHandle handle) const;
    [[nodiscard]] SessionSlot* find_session_slot(SessionHandle handle);
    [[nodiscard]] const SessionSlot* find_session_slot(SessionHandle handle) const;

    std::array<ScanSlot, maximum_scan_rows> scan_{};
    std::array<PeerSlot, maximum_saved_peers> peers_{};
    std::array<SessionSlot, maximum_sessions> sessions_{};
    std::size_t scan_count_{};
    std::size_t saved_count_{};
    std::size_t session_count_{};
    std::uint32_t age_{};
    PeerHandle pending_alias_prompt_{};
    bool radio_enabled_{};
    bool scanning_{};
};

}  // namespace calc::bluetooth

#endif
