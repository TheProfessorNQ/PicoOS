#pragma once
#include <cstddef>

namespace calc::hal::libc_memory {
struct Snapshot {
    std::size_t arena{},used{},free{},unclaimed{},observed_min_available{};
};
// Task context only. Sampled availability is not a largest-allocation guarantee
// or a continuous allocation high-water measurement.
Snapshot snapshot();
}
