#include <calc/bluetooth_hid.hpp>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
namespace hid = calc::bluetooth::hid;
using namespace calc::bluetooth;
void require(bool condition, const char* text) {
    if (!condition) { std::cerr << "FAIL: " << text << '\n'; std::exit(1); }
}
constexpr Session session{{7U, 0U}, {3U, 1U}, Profile::hid_device};
constexpr auto token = session.handle;
constexpr SessionHandle stale{6U, 0U};
const hid::Keyboard pressed{2U, {4U, 5U, 0U, 0U, 0U, 0U}};

void connect(hid::Device& device) {
    require(device.start(session) == hid::Result::ok, "start selected session");
    require(device.authenticate(token, session.peer, true) == hid::Result::ok, "authenticated peer");
    for (std::uint8_t id = 1U; id <= hid::report_count; ++id)
        require(device.subscribe(token, id, true) == hid::Result::ok, "subscribe each report");
}
hid::Report consume(hid::Device& device) {
    hid::Report result{};
    require(device.front(token, result), "report available");
    require(device.sent(token) == hid::Result::ok, "transport completion");
    return result;
}
void require_zero(const hid::Report& report) {
    for (const auto byte : report.bytes) require(byte == 0U, "neutral report has no held input");
}
void descriptor_test() {
    // Independent HID short-item traversal: count Input bits per Report ID,
    // reject truncated/long items, and require balanced collections.
    const auto bytes = hid::descriptor();
    std::array<unsigned, hid::report_count+1> bits{};
    unsigned size{}, count{}, id{}, depth{};
    bool pointer_relative{};
    for (std::size_t pos = 0U; pos < bytes.size();) {
        const auto prefix = bytes[pos++];
        require(prefix != 0xfeU, "descriptor uses bounded short items");
        const unsigned length = (prefix & 3U) == 3U ? 4U : prefix & 3U;
        require(length <= bytes.size() - pos, "complete descriptor item");
        std::uint32_t value{};
        for (unsigned i = 0; i < length; ++i) value |= std::uint32_t{bytes[pos++]} << (8U * i);
        switch (prefix & 0xfcU) {
            case 0x74U: size = value; break;
            case 0x94U: count = value; break;
            case 0x84U: id = value; require(id > 0U && id < bits.size(), "bounded report ID"); break;
            case 0xa0U: ++depth; break;
            case 0xc0U: require(depth > 0U, "collection nesting"); --depth; break;
            case 0x80U:
                require(id > 0U && size <= 16U && count <= 16U, "bounded input fields");
                bits[id] += size * count;
                if (id == hid::pointer_id && size == 8U && count == 3U)
                    pointer_relative = (value & 4U) != 0U;
                break;
            default: break;
        }
    }
    require(depth == 0U && bits[1] == 64U && bits[2] == 32U && bits[3] == 16U && bits[4] == 48U,
            "descriptor defines 8/4/2/6-byte reports excluding report IDs");
    require(pointer_relative, "mouse deltas are relative");
    for (std::uint8_t report = 1U; report <= hid::report_count; ++report)
        require(hid::report_size(report) * 8U == bits[report], "wire size agrees with descriptor");
}
}

int main() {
    descriptor_test();
    hid::Device device;
    require(device.start({}) == hid::Result::invalid_handle, "invalid owner rejected");
    require(device.start({token, session.peer, Profile::gatt_client}) == hid::Result::invalid_handle,
            "non-HID owner rejected");
    require(device.start(session) == hid::Result::ok, "selected peer accepted");
    require(device.start(session) == hid::Result::busy, "second session rejected");
    require(device.keyboard(token, pressed) == hid::Result::not_ready, "no input before authentication");
    require(device.authenticate(stale, session.peer, true) == hid::Result::invalid_handle,
            "stale authentication callback rejected");
    require(device.authenticate(token, {4U, 1U}, true) == hid::Result::wrong_peer,
            "another generation of selected peer is not the selected host");
    require(device.authenticate(token, {3U, 2U}, true) == hid::Result::wrong_peer,
            "another saved host cannot take session");
    require(device.authenticate(token, session.peer, false) == hid::Result::not_ready,
            "unencrypted/unauthenticated peer rejected");
    require(device.authenticate(token, session.peer, true) == hid::Result::ok, "security established");
    require(device.keyboard(token, pressed) == hid::Result::not_ready, "subscription required");
    require(device.subscribe(token, 0U, true) == hid::Result::invalid_input, "invalid report ID");
    for (std::uint8_t id = 1U; id <= hid::report_count; ++id)
        require(device.subscribe(token, id, true) == hid::Result::ok, "report subscription");
    require(device.keyboard(token, {0U, {4U, 4U}}) == hid::Result::invalid_input,
            "duplicate key rejected");
    require(device.keyboard(token, {0U, {1U}}) == hid::Result::invalid_input,
            "rollover/error usage not a key");
    require(device.keyboard(token, {0U, {0xe0U}}) == hid::Result::invalid_input,
            "modifiers belong in modifier bits");
    require(device.pointer(token, {0U, -128, 0, 0}) == hid::Result::invalid_input,
            "out-of-descriptor delta rejected");
    require(device.pointer(token, {32U, 0, 0, 0}) == hid::Result::invalid_input, "button mask bounded");
    require(device.consumer(token, static_cast<hid::Consumer>(0xffffU)) == hid::Result::invalid_input,
            "unsupported consumer usage rejected");
    require(device.queued() == 0U, "invalid reports cannot mutate queue");

    require(device.keyboard(token, pressed) == hid::Result::ok, "press queued");
    require(device.keyboard(token, {}) == hid::Result::ok, "release queued");
    require(device.pointer(token, {5U, -127, 127, -1}) == hid::Result::ok, "pointer queued");
    require(device.consumer(token, hid::Consumer::volume_up) == hid::Result::ok, "consumer queued");
    auto report = consume(device);
    require(report.id == 1U && report.size == 8U && report.bytes[0] == 2U &&
            report.bytes[1] == 0U && report.bytes[2] == 4U && report.bytes[3] == 5U,
            "keyboard exact bytes");
    require_zero(consume(device));
    report = consume(device);
    require(report.id == 2U && report.size == 4U && report.bytes[0] == 5U &&
            report.bytes[1] == 129U && report.bytes[2] == 127U && report.bytes[3] == 255U,
            "signed pointer deltas encoded without host layout dependence");
    require(device.current(token, 2U, report) && report.bytes[0] == 5U &&
            report.bytes[1] == 0U && report.bytes[2] == 0U && report.bytes[3] == 0U,
            "readback retains buttons but does not replay relative movement");
    report = consume(device);
    require(report.id == 3U && report.size == 2U && report.bytes[0] == 0xe9U && report.bytes[1] == 0U,
            "consumer usage is explicit little-endian");

    require(device.gamepad(token,{0x8001,-127,127,0,-1}) == hid::Result::ok,"gamepad queued");
    report=consume(device);
    require(report.id==4 && report.size==6 && report.bytes[0]==1 && report.bytes[1]==128 &&
        report.bytes[2]==129 && report.bytes[3]==127 && report.bytes[4]==0 && report.bytes[5]==255,
        "gamepad buttons and absolute signed axes encoded");
    require(device.current(token,4,report) && report.bytes[2]==129,"gamepad readback retains position");
    require(device.gamepad(token,{0,-128,0,0,0}) == hid::Result::invalid_input &&
        device.gamepad(token,{0,0,0,0,128}) == hid::Result::invalid_input,"out of range rejected without clipping");
    for (std::size_t i = 0U; i < hid::queue_capacity; ++i)
        require(device.keyboard(token, pressed) == hid::Result::ok, "fill fixed queue");
    require(device.keyboard(token, {}) == hid::Result::queue_full && device.queued() == hid::queue_capacity,
            "backpressure is explicit, never silently lose a release");
    static_cast<void>(consume(device));
    require(device.keyboard(token, {}) == hid::Result::ok, "caller retries after space available");
    require(device.close(token, 1000U) == hid::Result::ok && device.queued() == hid::report_count,
            "cleanup replaces even a full queue with neutral states");
    require(device.keyboard(token, pressed) == hid::Result::not_ready, "closing rejects new input");
    require(device.current(token, 3U, report), "closing readback"); require_zero(report);
    for (std::uint8_t id = 1U; id <= hid::report_count; ++id) {
        report = consume(device);
        require(report.id == id, "all subscribed collections released"); require_zero(report);
    }
    require(device.disconnect_required(1001U), "disconnect follows releases");
    device.link_lost();
    require(!device.front(token, report) && !device.current(token, 1U, report) &&
            device.sent(token) == hid::Result::invalid_handle, "disconnect revokes old work and callbacks");

    connect(device);
    constexpr auto near_wrap = std::numeric_limits<std::uint32_t>::max() - 100U;
    require(device.close(token, near_wrap) == hid::Result::ok, "begin bounded release");
    require(device.close(token, 100U) == hid::Result::ok, "repeated cancel is idempotent");
    require(!device.disconnect_required(148U) && device.disconnect_required(149U),
            "release deadline wraps correctly and cannot be extended by repeated cancel");
    device.link_lost(); connect(device);
    require(device.keyboard(token, pressed) == hid::Result::ok, "pending press");
    require(device.subscribe(token, 1U, false) == hid::Result::ok && device.disconnect_required(0U) &&
            !device.front(token, report), "subscription loss fails closed without replay");
    device.link_lost(); connect(device);
    device.transport_failed(stale);
    require(!device.disconnect_required(0U), "stale error cannot terminate current session");
    device.transport_failed(token);
    require(device.disconnect_required(0U), "uncertain send failure disconnects");
    device.link_lost();
    require(device.start(session) == hid::Result::ok && device.close(token, 0U) == hid::Result::ok &&
            device.disconnect_required(0U), "close before connection needs no reports");

    device.link_lost(); connect(device);
    require(device.keyboard(token, pressed)==hid::Result::ok,"suspend held report");
    static_cast<void>(consume(device));
    require(device.keyboard(token, pressed)==hid::Result::ok,"suspend queued report");
    device.suspend(token);
    for(std::uint8_t id=1;id<=hid::report_count;++id) {
        report=consume(device);require(report.id==id,"suspend release collection");require_zero(report);
    }
    require(!device.front(token,report) && !device.disconnect_required(1000),"suspend discards presses without disconnecting");
    require(device.keyboard(token,pressed)==hid::Result::ok,"resume retains session");
    require(consume(device).bytes[2]==4,"resumed input delivered");

    // Long deterministic fake-transport run: preserve press/release ordering
    // through thousands of queue wraparounds, then prove no state leaks to a new owner.
    device.link_lost(); connect(device);
    for (unsigned cycle = 0U; cycle < 4096U; ++cycle) {
        require(device.keyboard(token, pressed) == hid::Result::ok &&
                device.keyboard(token, {}) == hid::Result::ok, "soak enqueue");
        require(consume(device).bytes[2] == 4U, "soak press order");
        require_zero(consume(device));
    }
    device.link_lost();
    Session next = session; ++next.handle.generation; ++next.peer.generation;
    require(device.start(next) == hid::Result::ok &&
            device.keyboard(token, pressed) == hid::Result::invalid_handle,
            "previous app handle cannot write to subsequent owner");
    std::cout << "Bluetooth HID descriptor, selected-peer, report, queue and cleanup tests passed\n";
}
