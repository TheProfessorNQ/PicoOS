#ifndef CALC_FIRMWARE_APP_NETWORK_WORKER_HPP
#define CALC_FIRMWARE_APP_NETWORK_WORKER_HPP

#include <calc/api.h>

#include <atomic>
#include <cstddef>

namespace calc::app {

// One outstanding job submitted and collected by the foreground task.
// Callers keep the request and result memory alive until take_result succeeds.
class NetworkWorker final {
public:
    using Operation = CalcResult (*)(void*, const std::atomic_bool&);

    [[nodiscard]] CalcResult start(Operation operation, void* context);
    [[nodiscard]] bool busy() const {
        return state_.load(std::memory_order_acquire) != State::idle;
    }
    [[nodiscard]] bool running() const {
        return state_.load(std::memory_order_acquire)==State::running;
    }
    void cancel() { cancelled_.store(true, std::memory_order_release); }
    [[nodiscard]] bool take_result(CalcResult& result);
    [[nodiscard]] std::size_t stack_free_bytes() const;

private:
    enum class State { idle, running, ready };
    static void run(void* context);

    std::atomic<State> state_{State::idle};
    std::atomic_bool cancelled_{};
    void* task_{};
    Operation operation_{};
    void* context_{};
    CalcResult result_{CALC_OK};
};

}  // namespace calc::app

#endif
