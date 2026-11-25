#pragma once
#include <cstdint>

namespace calc::hal {
// Shell-owned startup recovery. Failed device probes and worker allocation are
// retried at a bounded cadence; an already running worker is never recreated.
class KeyboardStartup final {
public:
    KeyboardStartup(bool ready, bool worker, std::uint64_t now_ms)
        : ready_(ready), worker_(worker), next_attempt_ms_(now_ms + 1000U) {}
    template<class Keyboard>
    bool poll(std::uint64_t now_ms, Keyboard& keyboard) {
        if ((ready_ && worker_) || now_ms < next_attempt_ms_) return false;
        next_attempt_ms_ = now_ms + 1000U;
        const bool was_ready = ready_;
        const bool had_worker = worker_;
        if (!ready_) ready_ = keyboard.probe();
        if (ready_ && !worker_) worker_ = keyboard.start_polling();
        return was_ready != ready_ || had_worker != worker_;
    }
    bool ready() const { return ready_; }
    bool worker_started() const { return worker_; }
private:
    bool ready_{};
    bool worker_{};
    std::uint64_t next_attempt_ms_{};
};
}
