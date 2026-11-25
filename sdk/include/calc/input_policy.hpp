#ifndef CALC_INPUT_POLICY_HPP
#define CALC_INPUT_POLICY_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::input {

enum class PhysicalState : std::uint8_t {
    none = 0,
    pressed = 1,
    held = 2,
    released = 3,
};

struct RawEvent {
    std::uint8_t code{};
    PhysicalState state{PhysicalState::none};
};

struct Event {
    std::uint8_t code{};
    PhysicalState state{PhysicalState::none};
    std::uint32_t modifiers{CALC_INPUT_MODIFIER_NONE};
    std::uint64_t timestamp_microseconds{};
};

struct RepeatTiming {
    std::uint64_t initial_delay_microseconds{350'000U};
    std::uint64_t interval_microseconds{60'000U};
    std::uint64_t accelerated_after_microseconds{1'200'000U};
    std::uint64_t accelerated_interval_microseconds{30'000U};
};

/*
 * Normalizes the stock PicoCalc controller's press/hold/release stream.
 *
 * - Shift and Alt are one-shot sticky modifiers. A tap applies to the next
 *   ordinary key; holding the modifier continues to work conventionally.
 * - The controller's single HOLD transition is not exposed as a duplicate
 *   action. Repeatable keys instead receive deterministic OS typematic presses.
 * - Release events remain available, allowing games to keep a true held-key
 *   state and move once per frame rather than depending on typematic cadence.
 */
class Policy final {
public:
    static constexpr std::size_t queue_capacity = 32U;

    explicit constexpr Policy(RepeatTiming timing = {}) : timing_(timing) {}

    void reset();
    // Drop uncertain queued actions/repeats/latches, but tell consumers that
    // previously held keys have been released. Never synthesize fresh presses.
    void recover(std::uint64_t timestamp_microseconds);
    void feed(RawEvent event, std::uint64_t timestamp_microseconds);
    [[nodiscard]] bool poll(std::uint64_t now_microseconds, Event& event);
    [[nodiscard]] std::uint32_t modifiers() const;
    [[nodiscard]] bool key_down() const {
        if (physical_modifiers_) return true;
        for (const auto& key : active_keys_) if (key.active) return true;
        return false;
    }

private:
    struct ActiveKey {
        std::uint8_t physical_code{};
        std::uint8_t emitted_code{};
        std::uint32_t modifiers{};
        bool active{};
    };

    void feed_modifier(RawEvent event, std::uint64_t timestamp_microseconds);
    void feed_key(RawEvent event, std::uint64_t timestamp_microseconds);
    void push(Event event);
    [[nodiscard]] bool pop(Event& event);
    [[nodiscard]] ActiveKey* find_active(std::uint8_t physical_code);
    [[nodiscard]] const ActiveKey* find_active(std::uint8_t physical_code) const;
    [[nodiscard]] ActiveKey* allocate_active();
    [[nodiscard]] std::uint8_t apply_shift(std::uint8_t code,
                                           std::uint32_t modifiers) const;
    void clear_consumed_sticky();

    RepeatTiming timing_{};
    std::array<Event, queue_capacity> queue_{};
    std::size_t queue_head_{};
    std::size_t queue_count_{};
    std::array<ActiveKey, 8U> active_keys_{};
    std::uint8_t repeat_physical_code_{};
    std::uint64_t repeat_started_microseconds_{};
    std::uint64_t next_repeat_microseconds_{};
    std::uint32_t physical_modifiers_{};
    std::uint32_t sticky_modifiers_{};
};

[[nodiscard]] bool is_printable(std::uint8_t code);
[[nodiscard]] bool is_repeatable(std::uint8_t code);
[[nodiscard]] std::uint32_t modifier_for_code(std::uint8_t code);
[[nodiscard]] std::uint32_t mapped_key(std::uint8_t code);

inline constexpr std::uint8_t raw_backspace = 0x08U;
inline constexpr std::uint8_t raw_tab = 0x09U;
inline constexpr std::uint8_t raw_enter = 0x0aU;
inline constexpr std::uint8_t raw_f1 = 0x81U;
inline constexpr std::uint8_t raw_f2 = 0x82U;
inline constexpr std::uint8_t raw_f3 = 0x83U;
inline constexpr std::uint8_t raw_f4 = 0x84U;
inline constexpr std::uint8_t raw_f5 = 0x85U;
inline constexpr std::uint8_t raw_f6 = 0x86U;
inline constexpr std::uint8_t raw_f7 = 0x87U;
inline constexpr std::uint8_t raw_f8 = 0x88U;
inline constexpr std::uint8_t raw_f9 = 0x89U;
// Stock controller F10 is 0x90 (not the next sequential value after F9).
inline constexpr std::uint8_t raw_f10 = 0x90U;
inline constexpr std::uint8_t raw_alt = 0xa1U;
inline constexpr std::uint8_t raw_shift_left = 0xa2U;
inline constexpr std::uint8_t raw_shift_right = 0xa3U;
inline constexpr std::uint8_t raw_control = 0xa5U;
inline constexpr std::uint8_t raw_escape = 0xb1U;
inline constexpr std::uint8_t raw_left = 0xb4U;
inline constexpr std::uint8_t raw_up = 0xb5U;
inline constexpr std::uint8_t raw_down = 0xb6U;
inline constexpr std::uint8_t raw_right = 0xb7U;
inline constexpr std::uint8_t raw_break = 0xd0U;
inline constexpr std::uint8_t raw_home = 0xd2U;
inline constexpr std::uint8_t raw_delete = 0xd4U;
inline constexpr std::uint8_t raw_end = 0xd5U;

}  // namespace calc::input

#endif
