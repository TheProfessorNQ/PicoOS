#ifndef CALC_BLUETOOTH_HID_HPP
#define CALC_BLUETOOTH_HID_HPP

#include <calc/bluetooth_model.hpp>
#include <span>

namespace calc::bluetooth::hid {

constexpr std::uint8_t keyboard_id = 1U;
constexpr std::uint8_t pointer_id = 2U;
constexpr std::uint8_t consumer_id = 3U;
constexpr std::uint8_t gamepad_id = 4U;
constexpr std::size_t report_count = 4U;
constexpr std::size_t queue_capacity = 16U;
constexpr std::uint32_t release_timeout_ms = 250U;

// OS-owned report-mode descriptor. BLE sends the ID separately from the payload.
[[nodiscard]] std::span<const std::uint8_t> descriptor();
[[nodiscard]] std::uint8_t report_size(std::uint8_t id);

struct Keyboard final {
    std::uint8_t modifiers{};
    std::array<std::uint8_t, 6U> keys{}; // 0 = empty; usages 4..0x73, no duplicates.
};
struct Pointer final {
    std::uint8_t buttons{}; // Left/right/middle/back/forward, bits 0..4.
    std::int16_t x{}, y{}, wheel{}; // Each -127..127; reject, never silently clamp.
};
struct Gamepad final {
    std::uint16_t buttons{}; // Sixteen independent buttons.
    std::int16_t x{}, y{}, rx{}, ry{}; // Absolute centered axes, -127..127.
};
enum class Consumer : std::uint16_t {
    released = 0U, play = 0xb0U, pause = 0xb1U, next = 0xb5U,
    previous = 0xb6U, stop = 0xb7U, play_pause = 0xcdU,
    mute = 0xe2U, volume_up = 0xe9U, volume_down = 0xeaU, home = 0x223U, back = 0x224U,
};
struct Report final {
    std::array<std::uint8_t, 8U> bytes{};
    std::uint8_t id{};
    std::uint8_t size{};
};
enum class Result : std::uint8_t {
    ok, invalid_handle, invalid_input, busy, not_ready, wrong_peer, queue_full,
};
enum class State : std::uint8_t { idle, waiting, connected, closing, failed };

// Private resident engine, not a public application ABI. The owner supplies a
// live Model-issued HID session and validates bond identity/security in its
// transport before calling authenticate. Serialize all calls under its radio
// lock. Sending front()+sent() must occur in one transport callback/lock scope.
class Device final {
public:
    [[nodiscard]] Result start(const Session& session);
    [[nodiscard]] Result authenticate(SessionHandle session, PeerHandle peer,
                                      bool authenticated);
    [[nodiscard]] Result subscribe(SessionHandle session, std::uint8_t id, bool enabled);
    [[nodiscard]] Result keyboard(SessionHandle session, const Keyboard& state);
    [[nodiscard]] Result pointer(SessionHandle session, const Pointer& state);
    [[nodiscard]] Result consumer(SessionHandle session, Consumer state);
    [[nodiscard]] Result gamepad(SessionHandle session, const Gamepad& state);
    [[nodiscard]] bool front(SessionHandle session, Report& report) const;
    [[nodiscard]] Result sent(SessionHandle session);
    // Local completion means the transport accepted the report, not that the
    // remote application consumed it. Failure requires disconnect, never retry
    // a relative movement whose delivery is uncertain.
    void transport_failed(SessionHandle session);
    void suspend(SessionHandle session);
    [[nodiscard]] Result close(SessionHandle session, std::uint32_t now_ms);
    [[nodiscard]] bool disconnect_required(std::uint32_t now_ms) const;
    void link_lost();
    [[nodiscard]] bool current(SessionHandle session, std::uint8_t id, Report& report) const;
    [[nodiscard]] bool subscribed(std::uint8_t id) const;
    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] std::size_t queued() const { return count_; }

private:
    [[nodiscard]] bool valid(SessionHandle session) const;
    [[nodiscard]] Result enqueue(SessionHandle session, const Report& report);
    void push(const Report& report);
    Session session_{};
    std::array<Report, queue_capacity> queue_{};
    std::array<Report, report_count> current_{};
    std::size_t head_{}, count_{};
    std::uint32_t closing_started_{};
    std::uint8_t subscriptions_{};
    State state_{State::idle};
};

} // namespace calc::bluetooth::hid
#endif
