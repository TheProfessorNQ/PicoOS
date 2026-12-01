#include <calc/input_policy.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void require(const bool condition, const std::string_view message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }
}

calc::input::Event take(calc::input::Policy& policy, const std::uint64_t now) {
    calc::input::Event event{};
    require(policy.poll(now, event), "expected input event");
    return event;
}

void require_empty(calc::input::Policy& policy, const std::uint64_t now,
                   const std::string_view message) {
    calc::input::Event event{};
    require(!policy.poll(now, event), message);
}

void test_repeat_and_release() {
    calc::input::Policy policy;
    policy.feed({calc::input::raw_right, calc::input::PhysicalState::pressed}, 1'000U);
    auto event = take(policy, 1'000U);
    require(event.code == calc::input::raw_right &&
                event.state == calc::input::PhysicalState::pressed,
            "arrow press is immediate");
    require_empty(policy, 350'999U, "repeat waits for the initial delay");
    event = take(policy, 351'000U);
    require(event.code == calc::input::raw_right &&
                event.state == calc::input::PhysicalState::pressed,
            "arrow repeats after the initial delay");
    require_empty(policy, 410'999U, "ordinary repeat cadence is bounded");
    static_cast<void>(take(policy, 411'000U));
    event = take(policy, 1'251'000U);
    require(event.state == calc::input::PhysicalState::pressed,
            "held arrow reaches accelerated repeat");
    require_empty(policy, 1'280'999U, "accelerated cadence remains bounded");
    static_cast<void>(take(policy, 1'281'000U));

    policy.feed({calc::input::raw_right, calc::input::PhysicalState::released},
                1'290'000U);
    event = take(policy, 1'290'000U);
    require(event.state == calc::input::PhysicalState::released,
            "release remains visible for game key-state tracking");
    require_empty(policy, 2'000'000U, "release stops typematic repeat");
}

void test_controller_hold_is_not_a_second_action() {
    calc::input::Policy policy;
    policy.feed({'x', calc::input::PhysicalState::pressed}, 0U);
    static_cast<void>(take(policy, 0U));
    policy.feed({'x', calc::input::PhysicalState::held}, 300'000U);
    require_empty(policy, 300'000U, "controller HOLD transition is not duplicated");
    auto event = take(policy, 350'000U);
    require(event.code == 'x' && event.state == calc::input::PhysicalState::pressed,
            "OS typematic owns the repeat cadence");
}

void test_sticky_shift_and_alt() {
    calc::input::Policy policy;
    policy.feed({calc::input::raw_shift_left, calc::input::PhysicalState::pressed}, 0U);
    auto event = take(policy, 0U);
    require((event.modifiers & CALC_INPUT_MODIFIER_SHIFT) != 0U,
            "shift press activates modifier");
    policy.feed({calc::input::raw_shift_left, calc::input::PhysicalState::released}, 10U);
    event = take(policy, 10U);
    require((event.modifiers & CALC_INPUT_MODIFIER_SHIFT) != 0U,
            "shift remains latched after release");
    policy.feed({'a', calc::input::PhysicalState::pressed}, 20U);
    event = take(policy, 20U);
    require(event.code == 'A' &&
                (event.modifiers & CALC_INPUT_MODIFIER_SHIFT) != 0U,
            "latched shift applies to the next printable key");
    policy.feed({'a', calc::input::PhysicalState::released}, 30U);
    static_cast<void>(take(policy, 30U));
    policy.feed({'b', calc::input::PhysicalState::pressed}, 40U);
    event = take(policy, 40U);
    require(event.code == 'b' && event.modifiers == CALC_INPUT_MODIFIER_NONE,
            "sticky shift clears after one ordinary key");

    policy.reset();
    policy.feed({calc::input::raw_alt, calc::input::PhysicalState::held}, 100U);
    static_cast<void>(take(policy, 100U));
    policy.feed({calc::input::raw_alt, calc::input::PhysicalState::released}, 110U);
    static_cast<void>(take(policy, 110U));
    policy.feed({calc::input::raw_left, calc::input::PhysicalState::pressed}, 120U);
    event = take(policy, 120U);
    require((event.modifiers & CALC_INPUT_MODIFIER_ALT) != 0U,
            "Alt also latches when the controller reports modifier-down as HOLD");
    policy.feed({calc::input::raw_left, calc::input::PhysicalState::released}, 130U);
    static_cast<void>(take(policy, 130U));
    policy.feed({calc::input::raw_right, calc::input::PhysicalState::pressed}, 140U);
    event = take(policy, 140U);
    require(event.modifiers == CALC_INPUT_MODIFIER_NONE,
            "sticky Alt clears after the next ordinary key");
}

void test_physical_modifier_hold_and_cancel() {
    calc::input::Policy policy;
    policy.feed({calc::input::raw_shift_left, calc::input::PhysicalState::pressed}, 0U);
    static_cast<void>(take(policy, 0U));
    policy.feed({'a', calc::input::PhysicalState::pressed}, 10U);
    auto event = take(policy, 10U);
    require(event.code == 'A', "physically held Shift affects first key");
    policy.feed({'b', calc::input::PhysicalState::pressed}, 20U);
    event = take(policy, 20U);
    require(event.code == 'B', "physically held Shift affects later keys");
    policy.feed({calc::input::raw_shift_left, calc::input::PhysicalState::released}, 30U);
    static_cast<void>(take(policy, 30U));
    policy.feed({'c', calc::input::PhysicalState::pressed}, 40U);
    event = take(policy, 40U);
    require(event.code == 'c', "releasing held Shift does not leave a stale latch");

    policy.reset();
    policy.feed({calc::input::raw_alt, calc::input::PhysicalState::pressed}, 50U);
    static_cast<void>(take(policy, 50U));
    policy.feed({calc::input::raw_alt, calc::input::PhysicalState::released}, 60U);
    static_cast<void>(take(policy, 60U));
    policy.feed({calc::input::raw_alt, calc::input::PhysicalState::pressed}, 70U);
    event = take(policy, 70U);
    require((event.modifiers & CALC_INPUT_MODIFIER_ALT) != 0U,
            "second Alt press remains a real physical modifier press");
    policy.feed({calc::input::raw_alt, calc::input::PhysicalState::released}, 80U);
    event = take(policy, 80U);
    require((event.modifiers & CALC_INPUT_MODIFIER_ALT) == 0U,
            "releasing a second Alt tap leaves the latch cancelled");
    policy.feed({calc::input::raw_right, calc::input::PhysicalState::pressed}, 90U);
    event = take(policy, 90U);
    require((event.modifiers & CALC_INPUT_MODIFIER_ALT) == 0U,
            "cancelled Alt does not affect the next ordinary key");
}

void test_nonrepeatable_keys() {
    calc::input::Policy policy;
    policy.feed({calc::input::raw_enter, calc::input::PhysicalState::pressed}, 0U);
    static_cast<void>(take(policy, 0U));
    require_empty(policy, 2'000'000U, "Confirm never repeats");
    policy.feed({calc::input::raw_f2, calc::input::PhysicalState::pressed}, 2'000'010U);
    static_cast<void>(take(policy, 2'000'010U));
    require_empty(policy, 4'000'000U, "function keys never repeat");
}

void test_escape_and_backspace_are_distinct() {
    require(calc::input::mapped_key(calc::input::raw_escape) == CALC_KEY_BACK,
            "Escape maps to the ABI's navigation key");
    require(calc::input::mapped_key(calc::input::raw_backspace) == CALC_KEY_BACKSPACE,
            "physical Backspace has a distinct editing key");
    calc::input::Policy policy;
    policy.feed({calc::input::raw_backspace, calc::input::PhysicalState::pressed}, 0U);
    auto event = take(policy, 0U);
    require(event.code == calc::input::raw_backspace,
            "Backspace press is delivered immediately");
    event = take(policy, 350'000U);
    require(event.code == calc::input::raw_backspace,
            "Backspace retains editing typematic repeat");
}

void test_unknown_state_is_preserved() {
    calc::input::Policy policy;
    constexpr auto unknown = static_cast<calc::input::PhysicalState>(4U);
    policy.feed({'q', unknown}, 123U);
    const auto event = take(policy, 123U);
    require(event.code == 'q' && event.state == unknown,
            "unknown controller states are preserved rather than guessed");
    require_empty(policy, 2'000'000U, "unknown state does not arm repeat");
}

void test_physical_f10_and_sticky_function_keys() {
    using namespace calc::input;
    require(mapped_key(0x90U) == CALC_KEY_FUNCTION_10,
            "actual stock-controller F10 reaches global exit mapping");
    require(mapped_key(0x8aU) == CALC_KEY_NONE, "do not retain the invented old F10 code");
    constexpr std::array expected{raw_f6, raw_f7, raw_f8, raw_f9, raw_f10};
    for (std::size_t index = 0; index < expected.size(); ++index) {
        Policy policy;
        policy.feed({raw_shift_left, PhysicalState::pressed}, 0);
        static_cast<void>(take(policy, 0));
        policy.feed({raw_shift_left, PhysicalState::released}, 1);
        static_cast<void>(take(policy, 1));
        const auto raw = static_cast<std::uint8_t>(raw_f1 + index);
        policy.feed({raw, PhysicalState::pressed}, 2);
        require(take(policy, 2).code == expected[index], "sticky Shift selects green function label");
        require_empty(policy, 1'000'000, "shifted function key never repeats");
        policy.feed({raw, PhysicalState::released}, 1'000'001);
        require(take(policy, 1'000'001).code == expected[index], "release retains transformed function code");
        policy.feed({raw_f1, PhysicalState::pressed}, 1'000'002);
        require(take(policy, 1'000'002).code == raw_f1, "function key consumes one-shot Shift");

        policy.reset();
        policy.feed({raw_shift_left, PhysicalState::pressed}, 0);
        static_cast<void>(take(policy, 0));
        policy.feed({expected[index], PhysicalState::pressed}, 1);
        require(take(policy, 1).code == expected[index], "stock-translated held-Shift function is not shifted twice");
    }
}

}  // namespace

int main() {
    {
        using namespace calc::input;
        for (const auto labels : {std::string_view("]}"), std::string_view("1!"), std::string_view("aA")}) {
            Policy policy;
            const auto base=static_cast<std::uint8_t>(labels[0]);
            const auto shifted=static_cast<std::uint8_t>(labels[1]);
            policy.feed({raw_shift_left,PhysicalState::pressed},1); take(policy,1);
            policy.feed({shifted,PhysicalState::pressed},2);
            require(take(policy,2).code==shifted,"shifted press");
            policy.feed({raw_shift_left,PhysicalState::released},3); take(policy,3);
            policy.feed({base,PhysicalState::held},4);
            require_empty(policy,4,"modifier change while held keeps a single printable press");
            policy.feed({base,PhysicalState::released},5);
            const auto released=take(policy,5);
            require(released.code==shifted && released.state==PhysicalState::released,"release retains the pressed glyph");
            require_empty(policy,2000000,"released printable key cannot repeat");
        }
    }
    {
        using namespace calc::input;
        constexpr std::array base{raw_tab, raw_delete, raw_escape, raw_f1};
        constexpr std::array shifted{raw_home, raw_end, raw_break, raw_f6};
        for (std::size_t i = 0; i < base.size(); ++i) {
            Policy policy;
            policy.feed({raw_shift_left, PhysicalState::pressed}, 0);
            static_cast<void>(take(policy, 0));
            policy.feed({raw_shift_left, PhysicalState::released}, 1);
            static_cast<void>(take(policy, 1));
            policy.feed({base[i], PhysicalState::pressed}, 2);
            require(take(policy, 2).code == shifted[i], "sticky Shift emits the green label");
            require_empty(policy, 1'000'000, "green editing/action keys do not repeat");
            policy.feed({base[i], PhysicalState::released}, 1'000'001);
            require(take(policy, 1'000'001).code == shifted[i], "sticky release retains identity");
            policy.feed({base[i], PhysicalState::pressed}, 1'000'002);
            require(take(policy, 1'000'002).code == base[i], "sticky modifier consumed once");

            policy.reset();
            policy.feed({raw_shift_left, PhysicalState::pressed}, 0);
            static_cast<void>(take(policy, 0));
            policy.feed({shifted[i], PhysicalState::pressed}, 1);
            require(take(policy, 1).code == shifted[i], "held Shift is not applied twice");
            policy.feed({raw_shift_left, PhysicalState::released}, 2);
            static_cast<void>(take(policy, 2));
            policy.feed({base[i], PhysicalState::held}, 3);
            require_empty(policy, 3, "changed-code HOLD does not invent a second press");
            policy.feed({base[i], PhysicalState::released}, 4);
            require(take(policy, 4).code == shifted[i], "base-code release matches green press");
            policy.feed({shifted[i], PhysicalState::pressed}, 5);
            require(take(policy, 5).code == shifted[i], "next green press is not stuck");
        }
        require(mapped_key(raw_home) == CALC_KEY_HOME && mapped_key(raw_end) == CALC_KEY_END &&
                mapped_key(raw_delete) == CALC_KEY_DELETE && mapped_key(raw_break) == CALC_KEY_BREAK,
                "stock editing codes reach distinct ABI identities");
        require(is_repeatable(raw_delete) && !is_repeatable(raw_home) && !is_repeatable(raw_end) &&
                !is_repeatable(raw_break), "only forward Delete repeats among added keys");
    }
    test_repeat_and_release();
    test_controller_hold_is_not_a_second_action();
    test_sticky_shift_and_alt();
    test_physical_modifier_hold_and_cancel();
    test_nonrepeatable_keys();
    test_escape_and_backspace_are_distinct();
    test_unknown_state_is_preserved();
    test_physical_f10_and_sticky_function_keys();
    std::cout << "input policy tests passed\n";
    return 0;
}
