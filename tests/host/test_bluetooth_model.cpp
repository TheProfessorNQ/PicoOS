#include <calc/bluetooth_model.hpp>

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

using calc::bluetooth::Address;
using calc::bluetooth::AddressKind;
using calc::bluetooth::Model;
using calc::bluetooth::Observation;
using calc::bluetooth::PeerHandle;
using calc::bluetooth::Profile;
using calc::bluetooth::Result;
using calc::bluetooth::ScanHandle;
using calc::bluetooth::SessionHandle;
using calc::bluetooth::Transport;

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

Address address(const std::uint8_t tail,
                const AddressKind kind = AddressKind::le_random) {
    return Address{{0x02U, 0x00U, 0x00U, 0x00U, 0x00U, tail}, kind};
}

Observation device(const std::uint8_t tail, const std::uint32_t identity,
                   const std::string_view name, const std::int8_t rssi = -40) {
    return Observation{address(tail), identity,
                       Transport::classic | Transport::low_energy,
                       Profile::hid_device | Profile::gatt_client, name, rssi};
}

}  // namespace

int main() {
    static_assert(sizeof(Model) < 4'096U,
                  "Bluetooth model must remain a small fixed-memory object");

    Model model;
    require(model.begin_scan() == Result::radio_off,
            "scan requires enabled radio");
    model.set_radio_enabled(true);
    require(model.begin_scan() == Result::ok && model.scanning(),
            "scan begins");

    ScanHandle first{};
    require(model.observe(device(1U, 0U, "Unresolved", -60), first) == Result::ok,
            "unresolved peer observed");
    require(model.scan_count() == 1U && model.scan_row(first) != nullptr,
            "first scan row exists");

    ScanHandle resolved{};
    require(model.observe(device(1U, 42U, "Resolved", -50), resolved) == Result::ok,
            "identity resolution updates peer");
    require(resolved == first && model.scan_count() == 1U &&
                model.scan_row(resolved)->resolved_identity,
            "resolution does not duplicate same address");

    ScanHandle rotated{};
    require(model.observe(device(2U, 42U, "Google TV", -45), rotated) == Result::ok,
            "rotated private address observed");
    require(rotated != first && model.scan_count() == 1U &&
                model.scan_row(first) == nullptr,
            "address rotation preserves one row and invalidates stale handle");

    PeerHandle saved{};
    require(model.save_peer(rotated, saved) == Result::ok && saved,
            "resolved peer saved");
    require(model.saved_count() == 1U && model.saved_peer(saved) != nullptr,
            "saved peer is queryable");
    require(model.pending_alias_prompt() == saved &&
                model.saved_peer(saved)->display_name() == "Google TV",
            "new peer requests an alias and initially displays its radio name");
    require(model.set_peer_alias(saved, "Home TV") == Result::ok &&
                !model.pending_alias_prompt() &&
                model.saved_peer(saved)->display_name() == "Home TV",
            "accepted alias replaces ambiguous display name");

    ScanHandle work_scan{};
    PeerHandle work_tv{};
    require(model.observe(device(3U, 43U, "Google TV"), work_scan) == Result::ok &&
                model.save_peer(work_scan, work_tv) == Result::ok &&
                model.set_peer_alias(work_tv, "Work TV") == Result::ok,
            "second identically named host receives an independent alias");
    require(model.saved_peer(saved)->display_name() == "Home TV" &&
                model.saved_peer(work_tv)->display_name() == "Work TV",
            "host aliases remove same-name ambiguity");

    model.end_scan();
    SessionHandle session{};
    require(model.open_session(saved, Profile::rfcomm, session) ==
                Result::unsupported_profile,
            "unsupported profile rejected");
    require(model.open_session(saved, Profile::hid_device, session) == Result::ok,
            "supported profile session opens");
    require(model.forget_peer(saved) == Result::busy,
            "connected peer cannot be forgotten");
    SessionHandle second{};
    require(model.open_session(saved, Profile::hid_device, second) == Result::busy,
            "only one app session opens");
    require(model.begin_scan() == Result::busy,
            "scan and app session are mutually exclusive");
    require(model.close_session(session) == Result::ok &&
                model.close_session(session) == Result::invalid_handle,
            "session close rejects stale handle");

    model.app_exit();
    require(model.saved_count() == 2U && model.scan_count() == 0U &&
                model.session_count() == 0U,
            "app exit preserves saved peer and clears transient state");

    require(model.begin_scan() == Result::ok, "second scan begins");
    ScanHandle oldest{};
    for (std::size_t index = 0U; index < calc::bluetooth::maximum_scan_rows;
         ++index) {
        ScanHandle current{};
        require(model.observe(device(static_cast<std::uint8_t>(20U + index),
                                     static_cast<std::uint32_t>(100U + index),
                                     "Peer"),
                              current) == Result::ok,
                "scan table fills");
        if (index == 0U) oldest = current;
    }
    ScanHandle replacement{};
    require(model.observe(device(99U, 999U, "Replacement"), replacement) ==
                Result::ok,
            "full scan table replaces oldest row");
    require(model.scan_count() == calc::bluetooth::maximum_scan_rows &&
                model.scan_row(oldest) == nullptr,
            "replacement invalidates evicted handle");

    model.reset_bluetooth();
    require(model.saved_count() == 0U && model.scan_count() == 0U &&
                model.session_count() == 0U,
            "Bluetooth reset clears bonds and transient state");
    require(model.saved_peer(saved) == nullptr,
            "Bluetooth reset rejects old peer handle");

    require(model.begin_scan() == Result::ok, "capacity scan begins");
    for (std::size_t index = 0U; index < calc::bluetooth::maximum_saved_peers;
         ++index) {
        ScanHandle scan{};
        PeerHandle peer{};
        const std::string long_name(80U, static_cast<char>('A' + index));
        require(model.observe(device(static_cast<std::uint8_t>(index + 1U),
                                     static_cast<std::uint32_t>(index + 1U),
                                     long_name),
                              scan) == Result::ok &&
                    model.save_peer(scan, peer) == Result::ok,
                "saved peer capacity fills");
        require(model.saved_peer(peer)->name_size ==
                    calc::bluetooth::maximum_name_bytes,
                "peer names are bounded");
    }
    ScanHandle ninth_scan{};
    PeerHandle ninth_peer{};
    require(model.observe(device(200U, 200U, "Ninth"), ninth_scan) == Result::ok &&
                model.save_peer(ninth_scan, ninth_peer) == Result::capacity,
            "ninth saved peer is rejected explicitly");

    model.reset_bluetooth();
    require(model.begin_scan() == Result::ok, "UTF-8 scan begins");
    ScanHandle unicode_scan{};
    PeerHandle unicode_peer{};
    const std::string split_candidate = std::string(47U, 'x') + "\xE2\x98\x85";
    require(model.observe(device(201U, 201U, split_candidate), unicode_scan) ==
                    Result::ok &&
                model.save_peer(unicode_scan, unicode_peer) == Result::ok,
            "UTF-8 peer saves");
    require(model.saved_peer(unicode_peer)->name_size == 47U,
            "bounded name does not retain a partial UTF-8 code point");
    require(model.pending_alias_prompt() == unicode_peer &&
                model.dismiss_alias_prompt(unicode_peer) == Result::ok &&
                !model.pending_alias_prompt(),
            "declining the post-pair alias prompt preserves the device name");

    std::cout << "bluetooth model tests passed\n";
    return 0;
}
