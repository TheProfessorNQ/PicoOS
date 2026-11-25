#include <calc/buffered_memory.hpp>
#include <array>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <vector>

namespace {
void require(bool condition, const char* text) {
    if (!condition) { std::cerr << text << '\n'; std::exit(1); }
}
struct Fixture {
    std::mutex mutex;
    calc::expansion::Coordinator bus{{this, lock, unlock}};
    calc::memory::BufferedBank bank{bus};
    std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(calc::memory::serial_bank_capacity);
    std::size_t calls{};
    bool fail{};
    bool check_cleanup{};
    calc::expansion::Lease ethernet{};
    static void lock(void* p) { static_cast<Fixture*>(p)->mutex.lock(); }
    static void unlock(void* p) { static_cast<Fixture*>(p)->mutex.unlock(); }
    void during_transfer() {
        ++calls;
        require(mutex.try_lock(), "metadata lock is never held across device I/O");
        mutex.unlock();
        if (check_cleanup) {
            require(bank.reset() == CALC_ERROR_RESOURCE_BUSY, "cleanup cannot revoke active buffer");
            calc::expansion::Ticket ticket{};
            require(bus.begin(ethernet, ticket) == CALC_ERROR_RESOURCE_BUSY,
                    "Ethernet cannot transfer inside a memory transfer");
        }
    }
    static CalcResult read(void* p, std::uint32_t offset, void* destination, std::size_t size) {
        auto& f = *static_cast<Fixture*>(p);
        f.during_transfer();
        if (f.fail) return CALC_ERROR_IO;
        std::memcpy(destination, f.bytes.data() + offset, size);
        return CALC_OK;
    }
    static CalcResult write(void* p, std::uint32_t offset, const void* source, std::size_t size) {
        auto& f = *static_cast<Fixture*>(p);
        f.during_transfer();
        std::memcpy(f.bytes.data() + offset, source, f.fail ? 1U : size);
        return f.fail ? CALC_ERROR_IO : CALC_OK;
    }
    calc::memory::BufferedBackend backend() {
        return {this, calc::memory::serial_bank_capacity, read, write};
    }
};
}

int main() {
    using namespace calc;
    Fixture f;
    expansion::Lease handle{}, next{};
    std::uint32_t capacity{};
    require(f.bank.acquire(1, 0, handle, capacity) == CALC_ERROR_UNSUPPORTED, "no fake availability");
    require(f.bank.set_backend(f.backend()) == CALC_OK, "simulated memory provider");
    require(f.bank.acquire(1, 0, handle, capacity) == CALC_ERROR_PROFILE_RESTRICTION,
            "provider presence alone cannot authorize pin activity");
    require(f.calls == 0U, "failed admission does no I/O");
    require(f.bus.configure(expansion::Profile::aligned_memory_w5500) == CALC_OK, "shared test profile");
    require(f.bus.acquire(expansion::Client::w5500, f.ethernet) == CALC_OK, "live Ethernet session");
    require(f.bank.acquire(1, 0, handle, capacity) == CALC_OK && capacity == f.bytes.size(), "full bank");
    require(f.bank.set_backend(f.backend()) == CALC_ERROR_RESOURCE_BUSY, "cannot replace live bank");
    std::array<std::uint8_t, 4096> block{}, actual{};
    for (std::size_t i = 0; i < block.size(); ++i) block[i] = static_cast<std::uint8_t>((i * 37U) & 255U);
    f.check_cleanup = true;
    for (std::uint32_t offset = 0; offset < capacity; offset += static_cast<std::uint32_t>(block.size())) {
        block[0] = static_cast<std::uint8_t>(offset >> 12U);
        block[1] = static_cast<std::uint8_t>(offset >> 20U);
        require(f.bank.write(handle, offset, block.data(), block.size()) == CALC_OK, "whole-bank write");
    }
    for (std::uint32_t offset = 0; offset < capacity; offset += static_cast<std::uint32_t>(block.size())) {
        block[0] = static_cast<std::uint8_t>(offset >> 12U);
        block[1] = static_cast<std::uint8_t>(offset >> 20U);
        expansion::Ticket turn{};
        require(f.bus.begin(f.ethernet, turn) == CALC_OK, "Ethernet session survives memory storage");
        require(f.bank.read(handle, offset, actual.data(), actual.size()) == CALC_ERROR_RESOURCE_BUSY,
                "busy read does not poison the memory allocation");
        require(f.bus.end(turn) == CALC_OK, "Ethernet releases bus");
        require(f.bank.read(handle, offset, actual.data(), actual.size()) == CALC_OK && actual == block,
                "all eight MiB retain exact bytes across Ethernet turns");
    }
    const auto calls = f.calls;
    require(f.bank.read(handle, UINT32_MAX, actual.data(), 1) == CALC_ERROR_INVALID_ARGUMENT, "offset overflow");
    require(f.bank.write(handle, capacity - 1U, block.data(), 2) == CALC_ERROR_INVALID_ARGUMENT, "end overflow");
    require(f.bank.read(handle, 0, actual.data(), SIZE_MAX) == CALC_ERROR_INVALID_ARGUMENT, "length overflow");
    require(f.bank.read(handle, 0, nullptr, 1) == CALC_ERROR_INVALID_ARGUMENT, "null buffer");
    require(f.bank.read(handle, 0, actual.data(), 0) == CALC_ERROR_INVALID_ARGUMENT, "empty transfer");
    require(f.bank.read(handle, 0, actual.data(), 4097) == CALC_ERROR_INVALID_ARGUMENT, "bounded calls");
    require(f.bank.read(handle + 1U, 0, actual.data(), 1) == CALC_ERROR_NOT_FOUND, "wrong owner handle");
    require(f.calls == calls, "invalid transfers cannot reach hardware");
    require(f.bank.write(handle, capacity - 1U, block.data(), 1) == CALC_OK, "last byte accepted");
    f.fail = true;
    require(f.bank.write(handle, 0, block.data(), 8) == CALC_ERROR_IO, "partial hardware write reports failure");
    const auto failed_calls = f.calls;
    require(f.bank.read(handle, 0, actual.data(), 8) == CALC_ERROR_IO && f.calls == failed_calls,
            "uncertain bank is quarantined without another I/O");
    require(f.bus.configure(expansion::Profile::external_only) == CALC_ERROR_RESOURCE_BUSY,
            "failed allocation still reserved until cleanup");
    require(f.bank.reset() == CALC_OK && f.bank.reset() == CALC_OK, "idempotent exit cleanup");
    require(f.bank.read(handle, 0, actual.data(), 1) == CALC_ERROR_NOT_FOUND, "released handle invalid");
    require(f.bank.acquire(1, 0, next, capacity) == CALC_ERROR_IO, "failure needs explicit provider recovery");
    f.fail = false;
    require(f.bank.set_backend(f.backend()) == CALC_OK, "provider recovery after release");
    require(f.bank.acquire(1, 17, next, capacity) == CALC_OK && capacity == 17U && next != handle,
            "new allocation bounded and identity not reused");
    require(f.bank.read(next, 16, actual.data(), 2) == CALC_ERROR_INVALID_ARGUMENT, "grant bounds not physical bounds");
    require(f.bank.release(handle) == CALC_ERROR_NOT_FOUND && f.bank.release(next) == CALC_OK,
            "old cleanup cannot release new bank");
    require(f.bus.release(f.ethernet) == CALC_OK, "Ethernet remains independently releasable");
    std::cout << "Buffered memory integrity, sharing, bounds, failure and cleanup checks passed\n";
}
