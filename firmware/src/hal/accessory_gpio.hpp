#pragma once
#include <calc/accessory_api.hpp>
#include <calc/expansion_bus.hpp>

namespace calc::hal {
// Construct only in the explicitly selected GPIO header boot mode. All calls
// run on the foreground owner. Six pins share one exclusive expansion lease.
class AccessoryGpio final {
public:
    AccessoryGpio();
    const CalcAccessoryIoApi* api() const { return ready_ ? api_.get() : nullptr; }
    CalcResult reclaim() { return broker_.reset(); }
private:
    struct Pin { AccessoryGpio* owner{}; unsigned number{}; CalcAccessoryOperation mode{}; };
    static CalcResult acquire(void*, CalcAccessoryOperation);
    static CalcResult release(void*);
    static CalcResult configure(void*, const CalcGpioConfiguration&);
    static CalcResult read(void*, std::uint32_t&);
    static CalcResult write(void*, std::uint32_t);
    accessory::Broker broker_;
    accessory::Api api_{broker_};
    std::array<Pin,6> pins_{};
    expansion::Lease lease_{};
    expansion::Ticket ticket_{};
    unsigned users_{};
    bool ready_{};
};
}
