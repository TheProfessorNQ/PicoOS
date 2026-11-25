#include <calc/expansion_bus.hpp>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <thread>

namespace {
void require(bool condition, const char* text) {
    if (!condition) { std::cerr << text << '\n'; std::exit(1); }
}
struct Lock {
    std::mutex mutex;
    calc::expansion::LockHooks hooks() {
        return {this, [](void* p) { static_cast<Lock*>(p)->mutex.lock(); },
                      [](void* p) { static_cast<Lock*>(p)->mutex.unlock(); }};
    }
};
}

int main() {
    using namespace calc::expansion;
    Lock lock;
    Coordinator bus(lock.hooks());
    Lease memory{}, ethernet{}, other{};
    Ticket turn{}, next{};
    require(bus.acquire(Client::memory, memory) == CALC_ERROR_PROFILE_RESTRICTION,
            "unknown attached hardware cannot be probed");
    require(bus.configure(static_cast<Profile>(255)) == CALC_ERROR_INVALID_ARGUMENT,
            "invalid profile rejected");
    require(bus.configure(Profile::isolated_memory) == CALC_OK, "memory profile");
    require(bus.acquire(Client::memory, memory) == CALC_OK, "exclusive memory lease");
    require(bus.configure(Profile::external_only) == CALC_ERROR_RESOURCE_BUSY,
            "profile change cannot steal live memory");
    require(bus.acquire(Client::generic_spi, other) == CALC_ERROR_PROFILE_RESTRICTION,
            "exclusive profile rejects SPI");
    require(bus.begin(memory, turn) == CALC_OK, "memory turn");
    require(bus.release(memory) == CALC_ERROR_RESOURCE_BUSY, "cannot release active transfer");
    require(bus.end(turn + 1U) == CALC_ERROR_NOT_FOUND, "wrong completion cannot unlock bus");
    require(bus.end(turn) == CALC_OK && bus.begin(memory, next) == CALC_OK,
            "successive transactions");
    require(bus.end(turn) == CALC_ERROR_NOT_FOUND, "old completion cannot end new transaction");
    require(bus.end(next) == CALC_OK && bus.release(memory) == CALC_OK, "cleanup");
    require(bus.begin(memory, turn) == CALC_ERROR_NOT_FOUND, "stale lease rejected");
    require(bus.configure(Profile::external_only) == CALC_OK, "external profile");
    require(bus.acquire(Client::generic_spi, other) == CALC_OK, "SPI lease");
    require(bus.acquire(Client::generic_i2c, memory) == CALC_ERROR_RESOURCE_BUSY,
            "generic buses remain mutually exclusive");
    require(bus.release(other) == CALC_OK, "SPI release");
    require(bus.acquire(Client::generic_i2c, other) == CALC_OK, "I2C after SPI");
    require(bus.acquire(Client::generic_spi, memory) == CALC_ERROR_RESOURCE_BUSY,
            "reverse conflict order");
    require(bus.release(other) == CALC_OK, "I2C release");
    require(bus.configure(Profile::aligned_memory_w5500) == CALC_OK, "reviewed shared profile");
    require(bus.acquire(Client::generic_spi, other) == CALC_ERROR_PROFILE_RESTRICTION,
            "legacy/raw SPI cannot impersonate the aligned W5500");
    require(bus.acquire(Client::generic_i2c, other) == CALC_ERROR_PROFILE_RESTRICTION,
            "I2C cannot bypass shared SPI profile");
    require(bus.acquire(Client::w5500, ethernet) == CALC_OK &&
            bus.acquire(Client::memory, memory) == CALC_OK, "both lifetime leases coexist");
    require(bus.acquire(Client::memory, other) == CALC_ERROR_RESOURCE_BUSY && other == 0U,
            "duplicate device lease rejected with cleared output");
    require(bus.begin(ethernet, turn) == CALC_OK, "Ethernet turn");
    require(bus.begin(memory, next) == CALC_ERROR_RESOURCE_BUSY, "memory waits for bus");
    require(bus.end(turn) == CALC_OK && bus.begin(memory, next) == CALC_OK,
            "memory gets next turn without closing Ethernet");
    require(bus.end(next) == CALC_OK, "end memory turn");

    std::atomic<int> in_transfer{};
    std::atomic<bool> failed{};
    const auto exercise = [&](Lease lease) {
        for (unsigned i = 0U; i < 10000U; ++i) {
            Ticket ticket{};
            CalcResult result{};
            do {
                result = bus.begin(lease, ticket);
                if (result == CALC_ERROR_RESOURCE_BUSY) std::this_thread::yield();
            } while (result == CALC_ERROR_RESOURCE_BUSY);
            if (result != CALC_OK) { failed = true; return; }
            if (in_transfer.fetch_add(1) != 0) failed = true;
            std::this_thread::yield();
            if (in_transfer.fetch_sub(1) != 1) failed = true;
            if (bus.end(ticket) != CALC_OK) failed = true;
        }
    };
    std::thread first(exercise, memory), second(exercise, ethernet);
    first.join(); second.join();
    require(!failed && in_transfer == 0, "concurrent clients never overlap physical turns");
    require(bus.release(memory) == CALC_OK && bus.release(ethernet) == CALC_OK,
            "both clients cleanly release after stress");
    require(bus.configure(Profile::unknown) == CALC_OK, "revoke empty physical profile");
    Coordinator unlocked({});
    require(unlocked.configure(Profile::isolated_memory) == CALC_ERROR_INVALID_STATE,
            "missing synchronization fails closed");
    std::cout << "Expansion profile, lease, transaction and concurrency checks passed\n";
}
