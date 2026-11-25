#include "hal/controller_keys.hpp"
#include <algorithm>
#include <cstdio>

namespace calc::hal {
namespace {
bool bit(const std::array<std::uint8_t, 16>& bits, std::uint8_t id) {
    return (bits[id / 8U] & (1U << (id % 8U))) != 0;
}
void set(std::array<std::uint8_t, 16>& bits, std::uint8_t id, bool value) {
    const auto mask = static_cast<std::uint8_t>(1U << (id % 8U));
    if (value) bits[id / 8U] |= mask;
    else bits[id / 8U] &= static_cast<std::uint8_t>(~mask);
}
bool before(std::uint32_t a, std::uint32_t b) { return (a - b) > 0x80000000U; }
}

ControllerKeys::ControllerKeys(picoos::stm32::ClientIo io) : client_(io) {}

std::uint8_t ControllerKeys::key_code(std::uint8_t id) {
    using namespace input;
    // Pinned ClockworkPi matrix rows, then twelve direct buttons. Slot 55 empty.
    static constexpr std::array<std::uint8_t, 68> codes{
        raw_f5,raw_f4,raw_f3,raw_f2,raw_f1,'`','3','2',
        raw_backspace,raw_delete,0xc1,raw_tab,raw_escape,'4','e','w',
        'p','=','-','\\','/','r','s','1',
        raw_enter,'8','7','6','5','f','x','q',
        '.','i','u','y','t','v',';','a',
        'l','k','j','h','g','c','\'','z',
        'o',',','m','n','b','d',' ',0,
        raw_alt,raw_control,raw_shift_left,raw_shift_right,
        '0','9',']','[',raw_right,raw_up,raw_down,raw_left
    };
    return id < codes.size() ? codes[id] : 0;
}

void ControllerKeys::configure(std::uint32_t build) { build_ = build; restart(); }
void ControllerKeys::restart() {
    ready_ = false;
    capabilities_ = 0;
    reset_pending_ = true;
    pending_index_ = pending_count_ = modifiers_ = 0;
    retry_at_ = status_at_ = 0;
    pressed_codes_ = {};
}
void ControllerKeys::fail(std::uint64_t now_us) {
    restart();
    retry_at_ = now_us + 100'000U;
    ++recoveries_;
}
bool ControllerKeys::command(std::uint8_t cmd, PicoOsStm32Frame& response,
                             const std::uint8_t* payload, std::uint8_t size) {
    PicoOsStm32Status remote{};
    const auto result = client_.transact(cmd, payload, size, response, remote);
    if (result != picoos::stm32::ClientResult::ok && (recoveries_ < 3 || recoveries_ % 64 == 0))
        std::printf("controller_keys command=%u result=%u remote=%u recoveries=%lu\n", cmd,
            static_cast<unsigned>(result), static_cast<unsigned>(remote), static_cast<unsigned long>(recoveries_));
    return result == picoos::stm32::ClientResult::ok;
}
bool ControllerKeys::synchronize() {
    if (++nonce_ == 0) ++nonce_;
    const auto synced = client_.synchronize(nonce_);
    if (synced != picoos::stm32::ClientResult::ok) {
        if (recoveries_ < 3 || recoveries_ % 64 == 0)
            std::printf("controller_keys sync=%u recoveries=%lu\n", static_cast<unsigned>(synced), static_cast<unsigned long>(recoveries_));
        return false;
    }
    if (!refresh_capabilities() || !read_power_request(true)) {
        if (recoveries_ < 3 || recoveries_ % 64 == 0) std::printf("controller_keys capabilities-failed build=%08lx\n", static_cast<unsigned long>(build_));
        return false;
    }
    PicoOsStm32Frame r{};
    // Caps and held state must describe one debounced controller generation.
    if (!snapshot() || !command(PICOOS_STM32_COMMAND_STATUS, r) ||
        r.payload_size != 16 || r.payload[1] != 16 ||
        picoos_stm32_read_u32_le(r.payload + 8) != sequence_ ||
        picoos_stm32_read_u32_le(r.payload + 12) != overflow_) {
        if (recoveries_ < 3 || recoveries_ % 64 == 0) std::printf("controller_keys snapshot-failed\n");
        return false;
    }
    caps_ = (r.payload[4] & 32U) != 0;
    suppressed_ = held_;
    discarding_ = true;
    ready_ = true;
    std::printf("controller_keys synchronized build=%08lx\n", static_cast<unsigned long>(build_));
    return true;
}
bool ControllerKeys::refresh_capabilities() {
    capabilities_ = 0;
    PicoOsStm32Frame r{};
    if (!command(PICOOS_STM32_COMMAND_IDENTIFY, r) || r.payload_size != 14 ||
        r.payload[1] != PICOOS_STM32_PROTOCOL_MINOR || r.payload[5] != 14 ||
        picoos_stm32_read_u32_le(r.payload + 10) != build_ ||
        (picoos_stm32_read_u32_le(r.payload + 6) & required_capabilities) != required_capabilities)
        return false;
    capabilities_ = picoos_stm32_read_u32_le(r.payload + 6);
    return true;
}
bool ControllerKeys::read_rtc(picoos::stm32::HardwareRtcSnapshot& value) {
    value = {};
    if (!ready_ || (capabilities_ & PICOOS_STM32_CAPABILITY_RTC) == 0) return false;
    PicoOsStm32Frame r{};
    if (!command(PICOOS_STM32_COMMAND_RTC_READ, r) || r.payload_size != 12 ||
        r.payload[1] > 1 || r.payload[2] > 2 || r.payload[3] > 1) return false;
    const auto seconds = picoos_stm32_read_u64_le(r.payload + 4);
    if (r.payload[1] && (r.payload[2] != 1 || r.payload[3] ||
        seconds < picoos::stm32::F103Rtc::first_second || seconds > picoos::stm32::F103Rtc::last_second)) return false;
    if (!r.payload[1] && seconds != 0) return false;
    value = {static_cast<std::uint32_t>(seconds), r.payload[1] != 0, r.payload[3] != 0, r.payload[2]};
    return true;
}
bool ControllerKeys::set_rtc(std::uint32_t seconds) {
    if (!ready_ || (capabilities_ & PICOOS_STM32_CAPABILITY_RTC) == 0 ||
        seconds < picoos::stm32::F103Rtc::first_second || seconds > picoos::stm32::F103Rtc::last_second) return false;
    std::uint8_t payload[8]{}; picoos_stm32_write_u64_le(payload, seconds);
    PicoOsStm32Frame r{};
    return command(PICOOS_STM32_COMMAND_RTC_SET, r, payload, 8) && r.payload_size == 1;
}
bool ControllerKeys::prepare_soft_off(std::uint32_t& token, std::uint16_t& expires_ms) {
    token = 0; expires_ms = 0;
    if (!soft_off_available()) return false;
    PicoOsStm32Frame r{};
    if (!command(PICOOS_STM32_COMMAND_POWER_PREPARE, r) || r.payload_size != 7) return false;
    const auto value = picoos_stm32_read_u32_le(r.payload + 1);
    const auto ttl = picoos_stm32_read_u16_le(r.payload + 5);
    if (value == 0 || ttl == 0 || ttl > 5000U) return false;
    token = value; expires_ms = ttl;
    return true;
}
bool ControllerKeys::commit_soft_off(std::uint32_t token) {
    if (!soft_off_available() || token == 0) return false;
    std::uint8_t payload[4]{}; picoos_stm32_write_u32_le(payload, token);
    PicoOsStm32Frame r{};
    return command(PICOOS_STM32_COMMAND_POWER_COMMIT, r, payload, 4) && r.payload_size == 1;
}
bool ControllerKeys::cancel_soft_off() {
    if (!soft_off_available()) return false;
    PicoOsStm32Frame r{};
    return command(PICOOS_STM32_COMMAND_POWER_CANCEL, r) && r.payload_size == 1;
}
bool ControllerKeys::power_running() {
    if (!soft_off_available()) return false;
    PicoOsStm32Frame r{};
    return command(PICOOS_STM32_COMMAND_STATUS, r) && r.payload_size == 16 &&
        r.payload[1] == 16 && r.payload[2] == 0 && (r.payload[4] & 0xc1U) == 1;
}
bool ControllerKeys::snapshot() {
    std::array<std::uint8_t, 16> held{};
    std::uint32_t sequence{}, overflow{};
    for (std::uint8_t page = 0; page < 2; ++page) {
        PicoOsStm32Frame r{};
        const std::uint8_t amount = page == 0 ? 10U : 6U;
        if (!command(PICOOS_STM32_COMMAND_KEY_SNAPSHOT, r, &page, 1) ||
            r.payload_size != 12U + amount || r.payload[1] != page ||
            r.payload[2] != 2 || r.payload[3] != amount) return false;
        const auto next_sequence = picoos_stm32_read_u32_le(r.payload + 4);
        const auto lost = picoos_stm32_read_u32_le(r.payload + 8);
        if (next_sequence == 0 || (page != 0 && (sequence != next_sequence || overflow != lost)))
            return false;
        sequence = next_sequence; overflow = lost;
        std::copy_n(r.payload + 12, amount, held.begin() + page * 10U);
    }
    // Reject phantom/unassigned keys rather than reinterpreting another layout.
    for (std::uint8_t id = 0; id < 128; ++id)
        if (bit(held, id) && key_code(id) == 0) return false;
    held_ = held; sequence_ = sequence; overflow_ = overflow;
    return true;
}
bool ControllerKeys::read_power_request(bool baseline) {
    PicoOsStm32Frame r{};
    if (!command(PICOOS_STM32_COMMAND_POWER_REQUEST,r) || r.payload_size!=5) return false;
    const auto value=picoos_stm32_read_u32_le(r.payload+1);
    if (!baseline && value!=power_sequence_) power_pending_=true;
    power_sequence_=value;
    return true;
}
bool ControllerKeys::status() {
    PicoOsStm32Frame r{};
    if (!command(PICOOS_STM32_COMMAND_STATUS, r) || r.payload_size != 16 ||
        r.payload[1] != 16 || r.payload[5] > 16) return false;
    const auto sequence = picoos_stm32_read_u32_le(r.payload + 8);
    return sequence != 0 && picoos_stm32_read_u32_le(r.payload + 12) == overflow_ &&
        !before(sequence, sequence_) && (r.payload[5] != 0 || sequence == sequence_);
}
void ControllerKeys::append(std::uint8_t code, input::PhysicalState state) {
    if (code != 0 && pending_count_ < pending_.size()) pending_[pending_count_++] = {code, state};
}
void ControllerKeys::modifiers(std::uint8_t physical) {
    // A modifier held at startup/loss is quarantined until physically released.
    for (std::uint8_t n = 0; n < 4; ++n) {
        const auto id = static_cast<std::uint8_t>(56U + n);
        if ((physical & (1U << n)) == 0) set(suppressed_, id, false);
        if (bit(suppressed_, id)) physical &= static_cast<std::uint8_t>(~(1U << n));
    }
    const auto normalized = static_cast<std::uint8_t>((physical & 3U) | ((physical & 12U) ? 4U : 0U));
    constexpr std::array<std::uint8_t, 3> codes{input::raw_alt, input::raw_control, input::raw_shift_left};
    // Aggregate both Shift keys; releasing one cannot release the other.
    for (std::uint8_t n = 0; n < 3; ++n) {
        const auto mask = 1U << n;
        if ((normalized & mask) != (modifiers_ & mask))
            append(codes[n], (normalized & mask) ? input::PhysicalState::pressed : input::PhysicalState::released);
    }
    modifiers_ = normalized;
}
bool ControllerKeys::next() {
    PicoOsStm32Frame r{};
    if (!command(PICOOS_STM32_COMMAND_KEY_NEXT, r) || r.payload_size < 2) return false;
    if (r.payload[1] == 0) {
        discarding_ = false;
        return r.payload_size == 2;
    }
    if (r.payload[1] != 1 || r.payload_size != 13) return false;
    const auto sequence = picoos_stm32_read_u32_le(r.payload + 2);
    const auto id = r.payload[10], transition = r.payload[11], physical_mods = r.payload[12];
    if (sequence == 0 || key_code(id) == 0 || (transition != 1 && transition != 2) ||
        (physical_mods & 0xe0U) != 0) return false;
    if (discarding_ && before(sequence, sequence_)) return true;
    discarding_ = false;
    if (sequence != sequence_) return false;
    if (++sequence_ == 0) ++sequence_;
    const bool down = transition == 1;
    if (bit(held_, id) == down) return false;
    set(held_, id, down);
    caps_ = (physical_mods & 16U) != 0;
    modifiers(physical_mods); // Before letters/F-keys even for simultaneous scans.
    if (bit(suppressed_, id)) {
        if (!down) set(suppressed_, id, false);
        return true;
    }
    if (id >= 56 && id < 60) return true; // Already emitted using the snapshot.
    auto code = key_code(id);
    if (down) {
        if (caps_ && code >= 'a' && code <= 'z') code = static_cast<std::uint8_t>(code - 'a' + 'A');
        pressed_codes_[id] = code;
    } else {
        code = pressed_codes_[id]; // Caps may have changed while the key was held.
        pressed_codes_[id] = 0;
    }
    append(code, down ? input::PhysicalState::pressed : input::PhysicalState::released);
    return true;
}
bool ControllerKeys::poll(std::uint64_t now_us, ControllerKeySample& sample) {
    sample = {};
    if (reset_pending_) { reset_pending_ = false; sample.reset = true; return true; }
    if (pending_index_ < pending_count_) { sample.raw = pending_[pending_index_++]; return true; }
    pending_index_ = pending_count_ = 0;
    if (!ready_) {
        if (now_us < retry_at_) return false;
        if (!synchronize()) { fail(now_us); return false; }
        status_at_ = now_us;
    }
    if (now_us >= status_at_) {
        if (!status() || !read_power_request(false)) { fail(now_us); sample.reset = true; reset_pending_ = false; return true; }
        status_at_ = now_us + 250'000U;
    }
    if (!next()) { fail(now_us); sample.reset = true; reset_pending_ = false; return true; }
    if (pending_index_ < pending_count_) { sample.raw = pending_[pending_index_++]; return true; }
    return false;
}
} // namespace calc::hal
