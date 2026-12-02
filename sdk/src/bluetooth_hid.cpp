#include <calc/bluetooth_hid.hpp>

namespace calc::bluetooth::hid {
namespace {
// USB-IF HID 1.11 / HID Usage Tables: keyboard array, five-button relative
// pointer, and one Consumer-page usage. Independent collections/report IDs.
constexpr std::uint8_t report_descriptor[]{
    0x05,0x01, 0x09,0x06, 0xa1,0x01, 0x85,keyboard_id,
    0x05,0x07, 0x19,0xe0, 0x29,0xe7, 0x15,0x00, 0x25,0x01,
    0x75,0x01, 0x95,0x08, 0x81,0x02,
    0x75,0x08, 0x95,0x01, 0x81,0x01,
    0x19,0x00, 0x29,0x73, 0x15,0x00, 0x25,0x73,
    0x75,0x08, 0x95,0x06, 0x81,0x00, 0xc0,

    0x05,0x01, 0x09,0x02, 0xa1,0x01, 0x85,pointer_id,
    0x09,0x01, 0xa1,0x00,
    0x05,0x09, 0x19,0x01, 0x29,0x05, 0x15,0x00, 0x25,0x01,
    0x75,0x01, 0x95,0x05, 0x81,0x02,
    0x75,0x03, 0x95,0x01, 0x81,0x01,
    0x05,0x01, 0x09,0x30, 0x09,0x31, 0x09,0x38,
    0x15,0x81, 0x25,0x7f, 0x75,0x08, 0x95,0x03, 0x81,0x06,
    0xc0, 0xc0,

    0x05,0x0c, 0x09,0x01, 0xa1,0x01, 0x85,consumer_id,
    0x15,0x00, 0x26,0xff,0x03, 0x19,0x00, 0x2a,0xff,0x03,
    0x75,0x10, 0x95,0x01, 0x81,0x00, 0xc0,

    0x05,0x01, 0x09,0x05, 0xa1,0x01, 0x85,gamepad_id,
    0x05,0x09, 0x19,0x01, 0x29,0x10, 0x15,0x00, 0x25,0x01,
    0x75,0x01, 0x95,0x10, 0x81,0x02,
    0x05,0x01, 0x09,0x30, 0x09,0x31, 0x09,0x33, 0x09,0x34,
    0x15,0x81, 0x25,0x7f, 0x75,0x08, 0x95,0x04, 0x81,0x02, 0xc0,
};
Report neutral(const std::uint8_t id) {
    Report result{};
    result.id = id;
    result.size = report_size(id);
    return result;
}
bool valid_consumer(const Consumer key) {
    switch (key) {
        case Consumer::released: case Consumer::play: case Consumer::pause:
        case Consumer::next: case Consumer::previous: case Consumer::stop:
        case Consumer::play_pause: case Consumer::mute:
        case Consumer::home: case Consumer::back:
        case Consumer::volume_up: case Consumer::volume_down: return true;
    }
    return false;
}
}

std::span<const std::uint8_t> descriptor() { return report_descriptor; }
std::uint8_t report_size(const std::uint8_t id) {
    switch (id) {
        case keyboard_id: return 8U;
        case pointer_id: return 4U;
        case consumer_id: return 2U;
        case gamepad_id: return 6U;
        default: return 0U;
    }
}
bool Device::valid(const SessionHandle session) const {
    return state_ != State::idle && session && session == session_.handle;
}
Result Device::start(const Session& session) {
    if (state_ != State::idle) return Result::busy;
    if (!session.handle || session.handle.index >= maximum_sessions ||
        !session.peer || session.peer.index >= maximum_saved_peers ||
        session.profile != Profile::hid_device) return Result::invalid_handle;
    session_ = session;
    state_ = State::waiting;
    return Result::ok;
}
Result Device::authenticate(const SessionHandle session, const PeerHandle peer,
                            const bool authenticated) {
    if (!valid(session)) return Result::invalid_handle;
    if (peer != session_.peer) return Result::wrong_peer;
    if (state_ != State::waiting || !authenticated) return Result::not_ready;
    state_ = State::connected;
    return Result::ok;
}
bool Device::subscribed(const std::uint8_t id) const {
    return report_size(id) != 0U && (subscriptions_ & (1U << (id - 1U))) != 0U;
}
Result Device::subscribe(const SessionHandle session, const std::uint8_t id,
                         const bool enabled) {
    if (!valid(session)) return Result::invalid_handle;
    if (report_size(id) == 0U) return Result::invalid_input;
    if (state_ != State::connected) return Result::not_ready;
    if (!enabled && subscribed(id)) {
        // We can no longer deliver a release for this collection. Disconnect.
        transport_failed(session);
        return Result::ok;
    }
    if (enabled) subscriptions_ |= static_cast<std::uint8_t>(1U << (id - 1U));
    return Result::ok;
}
void Device::push(const Report& report) {
    queue_[(head_ + count_) % queue_capacity] = report;
    ++count_;
}
Result Device::enqueue(const SessionHandle session, const Report& report) {
    if (!valid(session)) return Result::invalid_handle;
    if (state_ != State::connected || !subscribed(report.id)) return Result::not_ready;
    if (count_ == queue_capacity) return Result::queue_full;
    push(report);
    return Result::ok;
}
Result Device::keyboard(const SessionHandle session, const Keyboard& state) {
    Report report = neutral(keyboard_id);
    report.bytes[0] = state.modifiers;
    for (std::size_t i = 0; i < state.keys.size(); ++i) {
        const auto key = state.keys[i];
        if (key != 0U && (key < 4U || key > 0x73U)) return Result::invalid_input;
        for (std::size_t j = 0; key != 0U && j < i; ++j)
            if (state.keys[j] == key) return Result::invalid_input;
        report.bytes[i + 2U] = key;
    }
    return enqueue(session, report);
}
Result Device::pointer(const SessionHandle session, const Pointer& state) {
    if (state.buttons > 0x1fU || state.x < -127 || state.x > 127 ||
        state.y < -127 || state.y > 127 || state.wheel < -127 || state.wheel > 127)
        return Result::invalid_input;
    Report report = neutral(pointer_id);
    report.bytes[0] = state.buttons;
    report.bytes[1] = static_cast<std::uint8_t>(state.x);
    report.bytes[2] = static_cast<std::uint8_t>(state.y);
    report.bytes[3] = static_cast<std::uint8_t>(state.wheel);
    return enqueue(session, report);
}
Result Device::consumer(const SessionHandle session, const Consumer state) {
    if (!valid_consumer(state)) return Result::invalid_input;
    Report report = neutral(consumer_id);
    const auto usage = static_cast<std::uint16_t>(state);
    report.bytes[0] = static_cast<std::uint8_t>(usage);
    report.bytes[1] = static_cast<std::uint8_t>(usage >> 8U);
    return enqueue(session, report);
}
Result Device::gamepad(const SessionHandle session, const Gamepad& state) {
    const std::array<std::int16_t,4> axes{state.x,state.y,state.rx,state.ry};
    Report report = neutral(gamepad_id);
    report.bytes[0] = static_cast<std::uint8_t>(state.buttons);
    report.bytes[1] = static_cast<std::uint8_t>(state.buttons >> 8U);
    for(std::size_t i=0;i<axes.size();++i) {
        if(axes[i] < -127 || axes[i] > 127) return Result::invalid_input;
        report.bytes[i+2] = static_cast<std::uint8_t>(axes[i]);
    }
    return enqueue(session,report);
}
bool Device::front(const SessionHandle session, Report& report) const {
    if (!valid(session) || count_ == 0U ||
        (state_ != State::connected && state_ != State::closing)) return false;
    report = queue_[head_];
    return true;
}
Result Device::sent(const SessionHandle session) {
    Report report{};
    if (!valid(session)) return Result::invalid_handle;
    if (!front(session, report)) return Result::not_ready;
    // Relative movement is an event; GET_REPORT must never replay that delta.
    if (report.id == pointer_id) report.bytes[1] = report.bytes[2] = report.bytes[3] = 0U;
    current_[report.id - 1U] = report;
    head_ = (head_ + 1U) % queue_capacity;
    --count_;
    return Result::ok;
}
void Device::transport_failed(const SessionHandle session) {
    if (!valid(session)) return;
    state_ = State::failed;
    count_ = head_ = 0U;
    current_ = {};
}
Result Device::close(const SessionHandle session, const std::uint32_t now_ms) {
    if (!valid(session)) return Result::invalid_handle;
    if (state_ == State::closing || state_ == State::failed) return Result::ok;
    count_ = head_ = 0U;
    current_ = {};
    closing_started_ = now_ms;
    state_ = State::closing;
    for (std::uint8_t id = 1U; id <= report_count; ++id)
        if (subscribed(id)) push(neutral(id));
    return Result::ok;
}
void Device::suspend(const SessionHandle session) {
    if (!valid(session) || state_ != State::connected) return;
    count_ = head_ = 0U;
    current_ = {};
    for (std::uint8_t id = 1U; id <= report_count; ++id)
        if (subscribed(id)) push(neutral(id));
}
bool Device::disconnect_required(const std::uint32_t now_ms) const {
    return state_ == State::failed || (state_ == State::closing &&
        (count_ == 0U || now_ms - closing_started_ >= release_timeout_ms));
}
void Device::link_lost() {
    session_ = {};
    count_ = head_ = 0U;
    subscriptions_ = 0U;
    current_ = {};
    state_ = State::idle;
}
bool Device::current(const SessionHandle session, const std::uint8_t id, Report& report) const {
    if (!valid(session) || report_size(id) == 0U ||
        (state_ != State::connected && state_ != State::closing)) return false;
    report = current_[id - 1U].id == id ? current_[id - 1U] : neutral(id);
    return true;
}
static_assert(sizeof(Device) <= 512U, "HID engine must remain bounded resident state");
} // namespace calc::bluetooth::hid
