#pragma once

#include <atomic>
#include <cstdint>

namespace calc::hal {

// Single owner and one persistent worker. A canceled request remains occupied
// until the worker acknowledges it; a subsequent request cannot overtake it.
class FlashLockoutState {
public:
    bool request() {
        auto expected = State::done;
        return state_.compare_exchange_strong(expected, State::requested,
                                             std::memory_order_acq_rel);
    }
    bool park() {
        auto expected = State::requested;
        return state_.compare_exchange_strong(expected, State::ready,
                                             std::memory_order_acq_rel);
    }
    bool ready() const { return state_.load(std::memory_order_acquire) == State::ready; }
    bool done() const { return state_.load(std::memory_order_acquire) == State::done; }
    void release() { state_.store(State::released, std::memory_order_release); }
    void finish() { state_.store(State::done, std::memory_order_release); }

private:
    enum class State : std::uint32_t { done, requested, ready, released };
    static_assert(std::atomic<State>::is_always_lock_free);
    std::atomic<State> state_{State::done};
};

}  // namespace calc::hal
