#ifndef CALC_APP_SHUTDOWN_TRANSACTION_HPP
#define CALC_APP_SHUTDOWN_TRANSACTION_HPP

#include <cstdint>

namespace calc::app {

enum class ShutdownDrain : std::uint8_t { pending, complete, failed };
enum class ShutdownStage : std::uint8_t {
    idle, draining, saving, closing, unmounting, preparing, committing,
    cancelling, remounting, committed, cancelled, failed, recovery_required
};

// Private resident transaction, not an app API or an enabled power capability.
// The foreground owner must supply ALL hooks before admitting this operation.
// block() atomically excludes new app/USB/file/network work and requests an
// orderly foreground exit. drain() joins existing work; it never kills a task.
// close() releases dependent services before files. unmount() must include
// CTRL_SYNC and leave the volume mounted on failure. Callbacks are bounded.
struct ShutdownHooks {
    void* context{};
    bool (*block)(void*){};
    ShutdownDrain (*drain)(void*){};
    bool (*save)(void*){};
    bool (*close)(void*){};
    bool (*unmount)(void*){};
    bool (*remount)(void*){};
    void (*resume)(void*){};
};

template<class Controller>
class ShutdownTransaction final {
public:
    ShutdownTransaction(Controller& controller, ShutdownHooks hooks)
        : controller_(controller), hooks_(hooks) {}

    bool start(bool hardware_admitted, std::uint64_t now_ms) {
        if (stage_ != ShutdownStage::idle || !hardware_admitted ||
            !hooks_.block || !hooks_.drain || !hooks_.save || !hooks_.close ||
            !hooks_.unmount || !hooks_.remount || !hooks_.resume ||
            !controller_.soft_off_available() || !hooks_.block(hooks_.context)) return false;
        started_ = now_ms;
        stage_ = ShutdownStage::draining;
        return true;
    }
    void cancel() {
        if (stage_ >= ShutdownStage::draining && stage_ <= ShutdownStage::committing)
            cancelled_ = true;
    }
    [[nodiscard]] ShutdownStage stage() const { return stage_; }

    void poll(std::uint64_t now_ms) {
        using S = ShutdownStage;
        // Once COMMIT may have reached the controller, never remount or reopen
        // writers on a missing acknowledgement. The rail may still fall.
        if (stage_ < S::draining || stage_ > S::remounting) return;
        if (stage_ == S::draining) {
            const auto result = hooks_.drain(hooks_.context);
            if (result == ShutdownDrain::failed || elapsed(now_ms, started_) >= 30000U) {
                stage_ = S::recovery_required; return; // Still-owned buffers stay alive.
            }
            if (result == ShutdownDrain::complete) {
                if (cancelled_) finish(S::cancelled);
                else stage_ = S::saving;
            }
            return;
        }
        if (stage_ >= S::saving && stage_ <= S::committing &&
            (cancelled_ || elapsed(now_ms, started_) >= 30000U)) {
            rollback_ = cancelled_ ? S::cancelled : S::failed;
            stage_ = prepared_attempted_ ? S::cancelling : S::remounting;
            return;
        }
        switch (stage_) {
        case S::saving:
            if (hooks_.save(hooks_.context)) stage_ = S::closing;
            else finish(S::failed); // Work was drained; volume has not been detached.
            break;
        case S::closing:
            stage_ = hooks_.close(hooks_.context) ? S::unmounting : S::recovery_required;
            break;
        case S::unmounting:
            if (hooks_.unmount(hooks_.context)) { unmounted_ = true; stage_ = S::preparing; }
            else stage_ = S::recovery_required; // Never acknowledge failed SD sync.
            break;
        case S::preparing:
            prepared_attempted_ = true;
            prepared_at_ = now_ms;
            stage_ = controller_.prepare_soft_off(token_, expires_) ? S::committing : S::cancelling;
            break;
        case S::committing:
            if (elapsed(now_ms, prepared_at_) >= expires_) stage_ = S::cancelling;
            else stage_ = controller_.commit_soft_off(token_) ? S::committed : S::recovery_required;
            break;
        case S::cancelling:
            static_cast<void>(controller_.cancel_soft_off());
            // CANCEL may time out, or preparation may already have expired.
            // Only a positive powered/running status permits local recovery.
            stage_ = controller_.power_running() ? S::remounting : S::recovery_required;
            break;
        case S::remounting:
            if (!unmounted_ || hooks_.remount(hooks_.context)) finish(rollback_);
            else stage_ = S::recovery_required;
            break;
        default: break;
        }
    }
private:
    static std::uint64_t elapsed(std::uint64_t now, std::uint64_t then) {
        return now >= then ? now - then : UINT64_MAX;
    }
    void finish(ShutdownStage result) {
        stage_ = result;
        hooks_.resume(hooks_.context);
    }
    Controller& controller_;
    ShutdownHooks hooks_;
    std::uint64_t started_{}, prepared_at_{};
    std::uint32_t token_{};
    std::uint16_t expires_{};
    ShutdownStage stage_{ShutdownStage::idle}, rollback_{ShutdownStage::failed};
    bool cancelled_{}, unmounted_{}, prepared_attempted_{};
};

} // namespace calc::app
#endif
