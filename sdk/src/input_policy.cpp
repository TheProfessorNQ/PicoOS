#include <calc/input_policy.hpp>

#include <algorithm>
#include <string_view>

namespace calc::input {
namespace {

constexpr std::uint32_t sticky_mask =
    CALC_INPUT_MODIFIER_SHIFT | CALC_INPUT_MODIFIER_ALT;

constexpr std::string_view base_symbols = "1234567890-=[]\\;',./`";
constexpr std::string_view shifted_symbols = "!@#$%^&*()_+{}|:\"<>?~";
static_assert(base_symbols.size() == shifted_symbols.size());

// The stock controller can change the emitted code when Shift is released
// before the ordinary key. Track the shared physical key for both labels.
std::uint8_t physical_key(const std::uint8_t code) {
    if (code >= 'A' && code <= 'Z') return static_cast<std::uint8_t>(code - 'A' + 'a');
    const auto symbol = shifted_symbols.find(static_cast<char>(code));
    if (symbol != shifted_symbols.npos) return static_cast<std::uint8_t>(base_symbols[symbol]);
    switch (code) {
        case raw_home: return raw_tab;
        case raw_end: return raw_delete;
        case raw_break: return raw_escape;
        case raw_f6: return raw_f1;
        case raw_f7: return raw_f2;
        case raw_f8: return raw_f3;
        case raw_f9: return raw_f4;
        case raw_f10: return raw_f5;
        default: return code;
    }
}

}  // namespace

bool is_printable(const std::uint8_t code) {
    return code >= 0x20U && code <= 0x7eU;
}

bool is_repeatable(const std::uint8_t code) {
    return is_printable(code) || code == raw_backspace || code == raw_delete || code == raw_left ||
           code == raw_right || code == raw_up || code == raw_down;
}

std::uint32_t modifier_for_code(const std::uint8_t code) {
    if (code == raw_alt) return CALC_INPUT_MODIFIER_ALT;
    if (code == raw_control) return CALC_INPUT_MODIFIER_CONTROL;
    if (code == raw_shift_left || code == raw_shift_right) {
        return CALC_INPUT_MODIFIER_SHIFT;
    }
    return CALC_INPUT_MODIFIER_NONE;
}

std::uint32_t mapped_key(const std::uint8_t code) {
    switch (code) {
        case raw_up: return CALC_KEY_UP;
        case raw_down: return CALC_KEY_DOWN;
        case raw_left: return CALC_KEY_LEFT;
        case raw_right: return CALC_KEY_RIGHT;
        case raw_enter: return CALC_KEY_CONFIRM;
        case raw_escape: return CALC_KEY_BACK;
        case raw_backspace: return CALC_KEY_BACKSPACE;
        case raw_f1: return CALC_KEY_MENU;
        case raw_f2: return CALC_KEY_FUNCTION_2;
        case raw_f3: return CALC_KEY_FUNCTION_3;
        case raw_f4: return CALC_KEY_FUNCTION_4;
        case raw_f5: return CALC_KEY_FUNCTION_5;
        case raw_f6: return CALC_KEY_FUNCTION_6;
        case raw_f7: return CALC_KEY_FUNCTION_7;
        case raw_f8: return CALC_KEY_FUNCTION_8;
        case raw_f9: return CALC_KEY_FUNCTION_9;
        case raw_f10: return CALC_KEY_FUNCTION_10;
        case raw_tab: return CALC_KEY_TAB;
        case raw_home: return CALC_KEY_HOME;
        case raw_end: return CALC_KEY_END;
        case raw_delete: return CALC_KEY_DELETE;
        case raw_break: return CALC_KEY_BREAK;
        case raw_shift_left:
        case raw_shift_right: return CALC_KEY_SHIFT;
        case raw_control: return CALC_KEY_CONTROL;
        case raw_alt: return CALC_KEY_ALT;
        default: return CALC_KEY_NONE;
    }
}

void Policy::reset() {
    queue_ = {};
    queue_head_ = 0U;
    queue_count_ = 0U;
    active_keys_ = {};
    repeat_physical_code_ = 0U;
    repeat_started_microseconds_ = 0U;
    next_repeat_microseconds_ = 0U;
    physical_modifiers_ = 0U;
    sticky_modifiers_ = 0U;
}

void Policy::feed(const RawEvent event, const std::uint64_t timestamp_microseconds) {
    if (event.state == PhysicalState::none) return;
    if (event.state != PhysicalState::pressed && event.state != PhysicalState::held &&
        event.state != PhysicalState::released) {
        push({event.code, event.state, modifiers(), timestamp_microseconds});
        return;
    }
    if (modifier_for_code(event.code) != CALC_INPUT_MODIFIER_NONE) {
        feed_modifier(event, timestamp_microseconds);
    } else {
        feed_key(event, timestamp_microseconds);
    }
}

void Policy::recover(const std::uint64_t timestamp_microseconds) {
    const auto active = active_keys_;
    const auto modifiers = physical_modifiers_;
    reset();
    for (const auto& key : active)
        if (key.active) push({key.emitted_code, PhysicalState::released,
                              key.modifiers, timestamp_microseconds});
    for (const auto code : {raw_alt, raw_control, raw_shift_left})
        if ((modifiers & modifier_for_code(code)) != 0U)
            push({code, PhysicalState::released, 0U, timestamp_microseconds});
}

bool Policy::poll(const std::uint64_t now_microseconds, Event& event) {
    if (pop(event)) return true;
    const ActiveKey* repeat = find_active(repeat_physical_code_);
    if (repeat == nullptr || next_repeat_microseconds_ == 0U ||
        now_microseconds < next_repeat_microseconds_) {
        return false;
    }

    event = {repeat->emitted_code, PhysicalState::pressed, repeat->modifiers,
             now_microseconds};
    const std::uint64_t elapsed = now_microseconds - repeat_started_microseconds_;
    const std::uint64_t interval = elapsed >= timing_.accelerated_after_microseconds
        ? timing_.accelerated_interval_microseconds : timing_.interval_microseconds;
    next_repeat_microseconds_ = now_microseconds + std::max<std::uint64_t>(1U, interval);
    return true;
}

std::uint32_t Policy::modifiers() const {
    return physical_modifiers_ | sticky_modifiers_;
}

void Policy::feed_modifier(const RawEvent event,
                           const std::uint64_t timestamp_microseconds) {
    const std::uint32_t modifier = modifier_for_code(event.code);
    const bool was_physical = (physical_modifiers_ & modifier) != 0U;
    if (event.state == PhysicalState::released) {
        physical_modifiers_ &= ~modifier;
        push({event.code, PhysicalState::released, modifiers(), timestamp_microseconds});
        return;
    }
    if (was_physical) return;

    physical_modifiers_ |= modifier;
    if ((modifier & sticky_mask) != 0U) {
        if ((sticky_modifiers_ & modifier) != 0U) sticky_modifiers_ &= ~modifier;
        else sticky_modifiers_ |= modifier;
    }
    push({event.code, PhysicalState::pressed, modifiers(), timestamp_microseconds});
}

void Policy::feed_key(const RawEvent event, const std::uint64_t timestamp_microseconds) {
    const auto physical = physical_key(event.code);
    ActiveKey* active = find_active(physical);
    if (event.state == PhysicalState::released) {
        const std::uint8_t emitted = active == nullptr ? event.code : active->emitted_code;
        const std::uint32_t event_modifiers = active == nullptr ? modifiers() : active->modifiers;
        push({emitted, PhysicalState::released, event_modifiers, timestamp_microseconds});
        if (active != nullptr) *active = {};
        if (repeat_physical_code_ == physical) {
            repeat_physical_code_ = 0U;
            next_repeat_microseconds_ = 0U;
        }
        return;
    }
    if (active != nullptr) return;

    active = allocate_active();
    if (active == nullptr) return;
    const std::uint32_t event_modifiers = modifiers();
    const std::uint8_t emitted = apply_shift(event.code, event_modifiers);
    *active = {physical, emitted, event_modifiers, true};
    push({emitted, PhysicalState::pressed, event_modifiers, timestamp_microseconds});

    if (is_repeatable(emitted)) {
        repeat_physical_code_ = physical;
        repeat_started_microseconds_ = timestamp_microseconds;
        next_repeat_microseconds_ = timestamp_microseconds +
                                    timing_.initial_delay_microseconds;
    }
    clear_consumed_sticky();
}

void Policy::push(const Event event) {
    if (queue_count_ == queue_capacity) {
        queue_head_ = (queue_head_ + 1U) % queue_capacity;
        --queue_count_;
    }
    const std::size_t tail = (queue_head_ + queue_count_) % queue_capacity;
    queue_[tail] = event;
    ++queue_count_;
}

bool Policy::pop(Event& event) {
    if (queue_count_ == 0U) return false;
    event = queue_[queue_head_];
    queue_[queue_head_] = {};
    queue_head_ = (queue_head_ + 1U) % queue_capacity;
    --queue_count_;
    return true;
}

Policy::ActiveKey* Policy::find_active(const std::uint8_t physical_code) {
    const auto found = std::find_if(active_keys_.begin(), active_keys_.end(),
        [physical_code](const ActiveKey& key) {
            return key.active && key.physical_code == physical_code;
        });
    return found == active_keys_.end() ? nullptr : &*found;
}

const Policy::ActiveKey* Policy::find_active(const std::uint8_t physical_code) const {
    const auto found = std::find_if(active_keys_.begin(), active_keys_.end(),
        [physical_code](const ActiveKey& key) {
            return key.active && key.physical_code == physical_code;
        });
    return found == active_keys_.end() ? nullptr : &*found;
}

Policy::ActiveKey* Policy::allocate_active() {
    const auto found = std::find_if(active_keys_.begin(), active_keys_.end(),
                                    [](const ActiveKey& key) { return !key.active; });
    return found == active_keys_.end() ? nullptr : &*found;
}

std::uint8_t Policy::apply_shift(const std::uint8_t code,
                                 const std::uint32_t event_modifiers) const {
    if ((event_modifiers & CALC_INPUT_MODIFIER_SHIFT) == 0U) return code;
    // A released one-shot Shift cannot be translated by the stock controller.
    // Already-translated F6-F10 from a physically held Shift pass through.
    constexpr std::array shifted_functions{raw_f6, raw_f7, raw_f8, raw_f9, raw_f10};
    if (code >= raw_f1 && code <= raw_f5) return shifted_functions[code - raw_f1];
    if (code >= 'a' && code <= 'z') return static_cast<std::uint8_t>(code - 'a' + 'A');
    const auto symbol = base_symbols.find(static_cast<char>(code));
    if (symbol != base_symbols.npos) return static_cast<std::uint8_t>(shifted_symbols[symbol]);
    switch (code) {
        case raw_tab: return raw_home;
        case raw_delete: return raw_end;
        case raw_escape: return raw_break;
        default: return code;
    }
}

void Policy::clear_consumed_sticky() {
    sticky_modifiers_ = 0U;
}

}  // namespace calc::input
