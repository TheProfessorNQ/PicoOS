#include <calc/expansion_bus.hpp>
#include <algorithm>
#include <limits>

namespace calc::expansion {
namespace {
class Guard final {
public:
    explicit Guard(const LockHooks& hooks) : hooks_(hooks) {
        if (valid()) hooks_.enter(hooks_.context);
    }
    ~Guard() { if (valid()) hooks_.leave(hooks_.context); }
    bool valid() const { return hooks_.enter != nullptr && hooks_.leave != nullptr; }
private:
    const LockHooks& hooks_;
};
bool valid_client(const Client client) {
    return static_cast<unsigned>(client) <= static_cast<unsigned>(Client::generic_gpio);
}
}

CalcResult Coordinator::configure(const Profile profile) {
    Guard guard(hooks_);
    if (!guard.valid()) return CALC_ERROR_INVALID_STATE;
    if (static_cast<unsigned>(profile) > static_cast<unsigned>(Profile::aligned_memory_w5500))
        return CALC_ERROR_INVALID_ARGUMENT;
    if (std::any_of(leases_.begin(), leases_.end(), [](Lease lease) { return lease != 0U; }))
        return CALC_ERROR_RESOURCE_BUSY;
    profile_ = profile;
    return CALC_OK;
}

CalcResult Coordinator::admission(const Client client) const {
    if (!valid_client(client)) return CALC_ERROR_INVALID_ARGUMENT;
    const bool allowed =
        (profile_ == Profile::isolated_memory && client == Client::memory) ||
        (profile_ == Profile::external_only &&
         (client == Client::generic_spi || client == Client::generic_i2c || client == Client::generic_gpio)) ||
        (profile_ == Profile::aligned_memory_w5500 &&
         (client == Client::memory || client == Client::w5500));
    if (!allowed) return CALC_ERROR_PROFILE_RESTRICTION;
    if (leases_[static_cast<std::size_t>(client)] != 0U) return CALC_ERROR_RESOURCE_BUSY;
    if (profile_ == Profile::external_only &&
        std::any_of(leases_.begin(), leases_.end(), [](Lease lease) { return lease != 0U; }))
        return CALC_ERROR_RESOURCE_BUSY;
    return CALC_OK;
}

CalcResult Coordinator::can_acquire(const Client client) {
    Guard guard(hooks_);
    if (!guard.valid()) return CALC_ERROR_INVALID_STATE;
    return admission(client);
}

std::uint64_t Coordinator::next_id() {
    // Never wrap into an old lease or transaction identity.
    if (sequence_ == std::numeric_limits<std::uint64_t>::max()) return 0U;
    return ++sequence_;
}

bool Coordinator::selected(const Client client, const Profile profile) {
    Guard guard(hooks_);
    return guard.valid() && valid_client(client) && profile_ == profile &&
           selected_ != 0U && ticket_ != 0U &&
           selected_ == leases_[static_cast<std::size_t>(client)];
}

CalcResult Coordinator::acquire(const Client client, Lease& lease) {
    lease = 0U;
    Guard guard(hooks_);
    if (!guard.valid()) return CALC_ERROR_INVALID_STATE;
    const CalcResult result = admission(client);
    if (result != CALC_OK) return result;
    const Lease next = next_id();
    if (next == 0U) return CALC_ERROR_NO_SPACE;
    leases_[static_cast<std::size_t>(client)] = next;
    lease = next;
    return CALC_OK;
}

bool Coordinator::contains(const Lease lease) const {
    return lease != 0U && std::find(leases_.begin(), leases_.end(), lease) != leases_.end();
}

CalcResult Coordinator::release(const Lease lease) {
    Guard guard(hooks_);
    if (!guard.valid()) return CALC_ERROR_INVALID_STATE;
    if (!contains(lease)) return CALC_ERROR_NOT_FOUND;
    if (selected_ == lease) return CALC_ERROR_RESOURCE_BUSY;
    *std::find(leases_.begin(), leases_.end(), lease) = 0U;
    return CALC_OK;
}

CalcResult Coordinator::begin(const Lease lease, Ticket& ticket) {
    ticket = 0U;
    Guard guard(hooks_);
    if (!guard.valid()) return CALC_ERROR_INVALID_STATE;
    if (!contains(lease)) return CALC_ERROR_NOT_FOUND;
    if (selected_ != 0U) return CALC_ERROR_RESOURCE_BUSY;
    const Ticket next = next_id();
    if (next == 0U) return CALC_ERROR_NO_SPACE;
    selected_ = lease;
    ticket_ = next;
    ticket = next;
    return CALC_OK;
}

CalcResult Coordinator::end(const Ticket ticket) {
    Guard guard(hooks_);
    if (!guard.valid()) return CALC_ERROR_INVALID_STATE;
    if (ticket == 0U || ticket != ticket_) return CALC_ERROR_NOT_FOUND;
    // The hardware caller must have deselected/quiesced before ending a turn.
    ticket_ = 0U;
    selected_ = 0U;
    return CALC_OK;
}
} // namespace calc::expansion
