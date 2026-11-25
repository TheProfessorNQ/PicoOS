#pragma once
#include <atomic>
namespace calc::app {
// One worker and one owner. A pause acknowledgement cannot race a new entry.
class Quiescence final {
public:
    bool enter() { auto expected=State::open; return state_.compare_exchange_strong(expected,State::active); }
    void leave() {
        auto state=state_.load();
        while(state==State::active || state==State::requested) {
            const auto next=state==State::active ? State::open : State::paused;
            if(state_.compare_exchange_weak(state,next))return;
        }
    }
    void request() {
        auto state=state_.load();
        while(state==State::open || state==State::active) {
            const auto next=state==State::open ? State::paused : State::requested;
            if(state_.compare_exchange_weak(state,next)) return;
        }
    }
    bool paused() const { return state_.load()==State::paused; }
    void resume() { auto expected=State::paused; state_.compare_exchange_strong(expected,State::open); }
    void cancel_pause() {
        auto state=state_.load();
        while(state==State::paused || state==State::requested) {
            // Wake can race the last in-flight poll. Cancel its pause request
            // without allowing a second owner to enter while it is still active.
            const auto next=state==State::requested ? State::active : State::open;
            if(state_.compare_exchange_weak(state,next))return;
        }
    }
private:
    enum class State { open, active, requested, paused };
    std::atomic<State> state_{State::open};
};
}
