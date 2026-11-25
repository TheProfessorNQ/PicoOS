#include <calc/bluetooth_model.hpp>

#include <algorithm>

namespace calc::bluetooth {

std::uint16_t Model::next_generation(const std::uint16_t current) {
    const auto next = static_cast<std::uint16_t>(current + 1U);
    return next == 0U ? 1U : next;
}

void Model::copy_name(
    const std::string_view source,
    std::array<char, maximum_name_bytes + 1U>& destination,
    std::uint8_t& size) {
    std::size_t count = std::min(source.size(), maximum_name_bytes);
    if (count < source.size()) {
        while (count > 0U &&
               (static_cast<unsigned char>(source[count]) & 0xc0U) == 0x80U) {
            --count;
        }
    }
    std::fill(destination.begin(), destination.end(), '\0');
    std::copy_n(source.begin(), count, destination.begin());
    size = static_cast<std::uint8_t>(count);
}

void Model::set_radio_enabled(const bool enabled) {
    if (radio_enabled_ == enabled) return;
    radio_enabled_ = enabled;
    if (!enabled) app_exit();
}

Result Model::begin_scan() {
    if (!radio_enabled_) return Result::radio_off;
    if (session_count_ != 0U) return Result::busy;
    clear_scan();
    scanning_ = true;
    return Result::ok;
}

void Model::end_scan() { scanning_ = false; }

Model::ScanSlot* Model::find_scan_slot(const Observation& observation) {
    if (observation.identity_token != 0U) {
        for (auto& slot : scan_) {
            if (slot.used && slot.identity_token == observation.identity_token)
                return &slot;
        }
    }
    for (auto& slot : scan_) {
        if (slot.used && slot.address == observation.address) return &slot;
    }
    return nullptr;
}

const Model::ScanSlot* Model::find_scan_slot(const ScanHandle handle) const {
    if (!handle || handle.index >= scan_.size()) return nullptr;
    const auto& slot = scan_[handle.index];
    return slot.used && slot.row.handle == handle ? &slot : nullptr;
}

Result Model::observe(const Observation& observation, ScanHandle& handle) {
    handle = {};
    if (!radio_enabled_) return Result::radio_off;
    if (!scanning_) return Result::not_scanning;
    if (observation.transports == Transport::none) return Result::unsupported_profile;

    ScanSlot* slot = find_scan_slot(observation);
    if (slot == nullptr) {
        for (auto& candidate : scan_) {
            if (!candidate.used) {
                slot = &candidate;
                ++scan_count_;
                break;
            }
        }
    }
    if (slot == nullptr) {
        slot = &*std::min_element(
            scan_.begin(), scan_.end(),
            [](const ScanSlot& left, const ScanSlot& right) {
                return left.age < right.age;
            });
    }

    const auto index = static_cast<std::uint8_t>(slot - scan_.data());
    const bool same_identity = slot->used && observation.identity_token != 0U &&
                               slot->identity_token == observation.identity_token;
    if (!same_identity && (!slot->used || slot->address != observation.address))
        slot->identity_token = 0U;
    if (!slot->used || slot->address != observation.address ||
        (slot->identity_token != 0U && observation.identity_token != 0U &&
         slot->identity_token != observation.identity_token)) {
        slot->row.handle.generation =
            next_generation(slot->row.handle.generation);
    }
    slot->used = true;
    slot->row.handle.index = index;
    slot->address = observation.address;
    if (observation.identity_token != 0U)
        slot->identity_token = observation.identity_token;
    slot->row.transports = observation.transports;
    slot->row.profiles = observation.profiles;
    slot->row.rssi = observation.rssi;
    slot->row.resolved_identity = slot->identity_token != 0U;
    copy_name(observation.name, slot->row.name, slot->row.name_size);
    slot->age = ++age_;
    handle = slot->row.handle;
    return Result::ok;
}

const ScanRow* Model::scan_row(const ScanHandle handle) const {
    const auto* slot = find_scan_slot(handle);
    return slot == nullptr ? nullptr : &slot->row;
}

const ScanRow* Model::scan_row_at(const std::size_t position) const {
    std::size_t found{};
    for (const auto& slot : scan_) {
        if (!slot.used) continue;
        if (found++ == position) return &slot.row;
    }
    return nullptr;
}

bool Model::scan_address(const ScanHandle handle, Address& address) const {
    const auto* slot = find_scan_slot(handle);
    if (slot == nullptr) return false;
    address = slot->address;
    return true;
}

Model::PeerSlot* Model::find_peer_slot(const PeerHandle handle) {
    if (!handle || handle.index >= peers_.size()) return nullptr;
    auto& slot = peers_[handle.index];
    return slot.used && slot.peer.handle == handle ? &slot : nullptr;
}

const Model::PeerSlot* Model::find_peer_slot(const PeerHandle handle) const {
    if (!handle || handle.index >= peers_.size()) return nullptr;
    const auto& slot = peers_[handle.index];
    return slot.used && slot.peer.handle == handle ? &slot : nullptr;
}

Result Model::save_peer(const ScanHandle source, PeerHandle& handle) {
    handle = {};
    const ScanSlot* scan_slot = find_scan_slot(source);
    if (scan_slot == nullptr) return Result::invalid_handle;

    for (auto& peer : peers_) {
        const bool identity_match = scan_slot->identity_token != 0U &&
                                    peer.identity_token == scan_slot->identity_token;
        if (peer.used && (identity_match || peer.address == scan_slot->address)) {
            peer.peer.transports = scan_slot->row.transports;
            peer.peer.profiles = scan_slot->row.profiles;
            peer.peer.name = scan_slot->row.name;
            peer.peer.name_size = scan_slot->row.name_size;
            peer.address = scan_slot->address;
            if (scan_slot->identity_token != 0U)
                peer.identity_token = scan_slot->identity_token;
            handle = peer.peer.handle;
            return Result::ok;
        }
    }

    for (std::size_t index = 0U; index < peers_.size(); ++index) {
        auto& peer = peers_[index];
        if (peer.used) continue;
        peer.used = true;
        peer.peer.handle.generation =
            next_generation(peer.peer.handle.generation);
        peer.peer.handle.index = static_cast<std::uint8_t>(index);
        peer.peer.transports = scan_slot->row.transports;
        peer.peer.profiles = scan_slot->row.profiles;
        peer.peer.name = scan_slot->row.name;
        peer.peer.name_size = scan_slot->row.name_size;
        peer.peer.alias.fill('\0');
        peer.peer.alias_size = 0U;
        peer.identity_token = scan_slot->identity_token;
        peer.address = scan_slot->address;
        ++saved_count_;
        handle = peer.peer.handle;
        pending_alias_prompt_ = handle;
        return Result::ok;
    }
    return Result::capacity;
}

Result Model::forget_peer(const PeerHandle handle) {
    auto* peer = find_peer_slot(handle);
    if (peer == nullptr) return Result::invalid_handle;
    for (const auto& session_slot : sessions_) {
        if (session_slot.used && session_slot.value.peer == handle)
            return Result::busy;
    }
    peer->used = false;
    peer->identity_token = 0U;
    peer->address = {};
    peer->peer.transports = Transport::none;
    peer->peer.profiles = Profile::none;
    peer->peer.name.fill('\0');
    peer->peer.name_size = 0U;
    peer->peer.alias.fill('\0');
    peer->peer.alias_size = 0U;
    if (pending_alias_prompt_ == handle) pending_alias_prompt_ = {};
    --saved_count_;
    return Result::ok;
}

Result Model::restore_peer(const Address& address, const std::string_view name,
                           const std::string_view alias, const bool prompt, PeerHandle& handle) {
    handle = {};
    auto slot = std::find_if(peers_.begin(), peers_.end(), [&](const PeerSlot& peer) {
        return peer.used && peer.address == address;
    });
    const bool added = slot == peers_.end();
    if (added) {
        slot = std::find_if(peers_.begin(), peers_.end(), [](const PeerSlot& peer) {
            return !peer.used;
        });
        if (slot == peers_.end()) return Result::capacity;
        slot->used = true;
        slot->address = address;
        slot->identity_token = 0U;
        slot->peer.handle = {next_generation(slot->peer.handle.generation),
                             static_cast<std::uint8_t>(slot - peers_.begin())};
        slot->peer.transports = address.kind == AddressKind::classic ? Transport::classic
                                                                    : Transport::low_energy;
        slot->peer.profiles = Profile::none;
        ++saved_count_;
    }
    copy_name(name, slot->peer.name, slot->peer.name_size);
    copy_name(alias, slot->peer.alias, slot->peer.alias_size);
    handle = slot->peer.handle;
    if (added && prompt) pending_alias_prompt_ = handle;
    return Result::ok;
}

bool Model::peer_address(const PeerHandle handle, Address& address) const {
    const auto* slot = find_peer_slot(handle);
    if (slot == nullptr) return false;
    address = slot->address;
    return true;
}

const SavedPeer* Model::saved_peer(const PeerHandle handle) const {
    const auto* slot = find_peer_slot(handle);
    return slot == nullptr ? nullptr : &slot->peer;
}

const SavedPeer* Model::saved_peer_at(const std::size_t position) const {
    std::size_t found{};
    for (const auto& slot : peers_) {
        if (!slot.used) continue;
        if (found++ == position) return &slot.peer;
    }
    return nullptr;
}

Result Model::set_peer_alias(const PeerHandle handle,
                             const std::string_view alias) {
    auto* peer = find_peer_slot(handle);
    if (peer == nullptr) return Result::invalid_handle;
    copy_name(alias, peer->peer.alias, peer->peer.alias_size);
    if (pending_alias_prompt_ == handle) pending_alias_prompt_ = {};
    return Result::ok;
}

Result Model::dismiss_alias_prompt(const PeerHandle handle) {
    if (!handle || pending_alias_prompt_ != handle)
        return Result::invalid_handle;
    pending_alias_prompt_ = {};
    return Result::ok;
}

Model::SessionSlot* Model::find_session_slot(const SessionHandle handle) {
    if (!handle || handle.index >= sessions_.size()) return nullptr;
    auto& slot = sessions_[handle.index];
    return slot.used && slot.value.handle == handle ? &slot : nullptr;
}

const Model::SessionSlot* Model::find_session_slot(
    const SessionHandle handle) const {
    if (!handle || handle.index >= sessions_.size()) return nullptr;
    const auto& slot = sessions_[handle.index];
    return slot.used && slot.value.handle == handle ? &slot : nullptr;
}

Result Model::open_session(const PeerHandle peer_handle, const Profile profile,
                           SessionHandle& handle) {
    handle = {};
    if (!radio_enabled_) return Result::radio_off;
    const PeerSlot* peer = find_peer_slot(peer_handle);
    if (peer == nullptr) return Result::invalid_handle;
    // HID-device is our role: a bonded computer need not advertise a remote
    // HID service (that UUID describes a keyboard, not a keyboard's host).
    const bool local_hid = profile == Profile::hid_device &&
        (contains(peer->peer.transports, Transport::low_energy) || contains(peer->peer.transports, Transport::classic));
    if (profile == Profile::none || (!local_hid && !contains(peer->peer.profiles, profile)))
        return Result::unsupported_profile;
    if (session_count_ >= sessions_.size()) return Result::busy;
    if (scanning_) return Result::busy;

    auto& slot = sessions_[0];
    slot.used = true;
    slot.value.handle.generation =
        next_generation(slot.value.handle.generation);
    slot.value.handle.index = 0U;
    slot.value.peer = peer_handle;
    slot.value.profile = profile;
    ++session_count_;
    handle = slot.value.handle;
    return Result::ok;
}

Result Model::close_session(const SessionHandle handle) {
    auto* slot = find_session_slot(handle);
    if (slot == nullptr) return Result::invalid_handle;
    slot->used = false;
    slot->value.peer = {};
    slot->value.profile = Profile::none;
    --session_count_;
    return Result::ok;
}

const Session* Model::session(const SessionHandle handle) const {
    const auto* slot = find_session_slot(handle);
    return slot == nullptr ? nullptr : &slot->value;
}

void Model::clear_scan() {
    for (auto& slot : scan_) {
        slot.used = false;
        slot.identity_token = 0U;
        slot.address = {};
        slot.age = 0U;
        slot.row.transports = Transport::none;
        slot.row.profiles = Profile::none;
        slot.row.name.fill('\0');
        slot.row.name_size = 0U;
        slot.row.rssi = 0;
        slot.row.resolved_identity = false;
    }
    scan_count_ = 0U;
}

void Model::clear_sessions() {
    for (auto& slot : sessions_) {
        slot.used = false;
        slot.value.peer = {};
        slot.value.profile = Profile::none;
    }
    session_count_ = 0U;
}

void Model::app_exit() {
    scanning_ = false;
    clear_scan();
    clear_sessions();
}

void Model::reset_bluetooth() {
    app_exit();
    for (auto& peer : peers_) {
        peer.used = false;
        peer.identity_token = 0U;
        peer.address = {};
        peer.peer.transports = Transport::none;
        peer.peer.profiles = Profile::none;
        peer.peer.name.fill('\0');
        peer.peer.name_size = 0U;
        peer.peer.alias.fill('\0');
        peer.peer.alias_size = 0U;
    }
    pending_alias_prompt_ = {};
    saved_count_ = 0U;
}

}  // namespace calc::bluetooth
