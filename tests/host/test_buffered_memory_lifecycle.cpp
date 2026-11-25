#include <calc/buffered_memory.hpp>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <string>
namespace {
void require(bool ok, const char* message) { if (!ok) { std::cerr << message << '\n'; std::exit(1); } }
struct Fixture {
    std::mutex mutex;
    calc::expansion::Coordinator bus{{this, lock, unlock}};
    calc::memory::BufferedBank bank{bus};
    std::string order;
    CalcResult open_result{CALC_OK}, close_result{CALC_OK};
    unsigned closed{};
    static void lock(void* p) { static_cast<Fixture*>(p)->mutex.lock(); }
    static void unlock(void* p) { static_cast<Fixture*>(p)->mutex.unlock(); }
    void check() {
        require(bus.selected(calc::expansion::Client::memory, calc::expansion::Profile::isolated_memory),
                "provider operation holds selected memory ownership");
        require(mutex.try_lock(), "provider callbacks outside metadata critical section"); mutex.unlock();
        require(bank.reset() == CALC_ERROR_RESOURCE_BUSY, "reentrant cleanup cannot revoke callback");
    }
    static CalcResult open(void* p) { auto& f = *static_cast<Fixture*>(p); f.check(); f.order += 'O'; return f.open_result; }
    static CalcResult close(void* p) { auto& f = *static_cast<Fixture*>(p); f.check(); f.order += 'C'; ++f.closed; return f.close_result; }
    static CalcResult read(void* p, std::uint32_t, void* data, std::size_t) {
        auto& f = *static_cast<Fixture*>(p); f.check(); f.order += 'R'; *static_cast<std::uint8_t*>(data) = 42; return CALC_OK;
    }
    static CalcResult write(void* p, std::uint32_t, const void*, std::size_t) {
        auto& f = *static_cast<Fixture*>(p); f.check(); f.order += 'W'; return CALC_OK;
    }
    calc::memory::BufferedBackend backend() { return {this, 128, read, write, open, close}; }
};
}
int main() {
    using namespace calc;
    Fixture f;
    auto bad = f.backend(); bad.close = nullptr;
    require(f.bank.set_backend(bad) == CALC_ERROR_INVALID_ARGUMENT, "lifecycle hooks must be paired");
    require(f.bank.set_backend(f.backend()) == CALC_OK, "bind provider without IO");
    expansion::Lease handle{}, stale{}; std::uint32_t granted{}; std::uint8_t byte{};
    require(f.bank.acquire(1, 128, handle, granted) == CALC_ERROR_PROFILE_RESTRICTION && f.order.empty(), "no open for unknown wiring");
    require(f.bus.configure(expansion::Profile::isolated_memory) == CALC_OK, "admit isolated fixture");
    require(f.bank.acquire(1, 128, handle, granted) == CALC_OK && handle != 0U && granted == 128U && f.order == "O", "open before publishing allocation");
    stale = handle;
    require(f.bank.read(handle, 0, &byte, 1) == CALC_OK && byte == 42U, "read under transaction");
    require(f.bank.write(handle, 0, &byte, 1) == CALC_OK, "write under transaction");
    f.close_result = CALC_ERROR_IO;
    require(f.bank.release(handle) == CALC_ERROR_IO && f.order == "ORWC", "close failure visible");
    require(f.bus.selected(expansion::Client::memory, expansion::Profile::isolated_memory), "failed close retains transaction");
    require(f.bus.configure(expansion::Profile::external_only) == CALC_ERROR_RESOURCE_BUSY, "failed close blocks alternate pins");
    require(f.bank.read(handle, 0, &byte, 1) == CALC_ERROR_INVALID_STATE, "closing bank never serves data again");
    require(f.bank.set_backend(f.backend()) == CALC_ERROR_RESOURCE_BUSY, "cannot discard stuck owner");
    f.close_result = CALC_OK;
    require(f.bank.reset() == CALC_OK && f.closed == 2U && f.bank.reset() == CALC_OK && f.closed == 2U, "retry closure and idempotence");
    require(f.bank.acquire(1, 0, handle, granted) == CALC_ERROR_IO, "failed provider still needs explicit recovery");
    require(f.bank.set_backend(f.backend()) == CALC_OK, "recover closed provider");
    f.order.clear(); f.open_result = CALC_ERROR_IO;
    require(f.bank.acquire(1, 0, handle, granted) == CALC_ERROR_IO && handle == 0U && granted == 0U && f.order == "OC", "partial open closes before returning failure");
    require(f.bus.configure(expansion::Profile::external_only) == CALC_OK, "rolled-back initialization frees expansion");
    require(f.bus.configure(expansion::Profile::isolated_memory) == CALC_OK && f.bank.set_backend(f.backend()) == CALC_OK, "prepare failed open plus failed close");
    f.close_result = CALC_ERROR_IO;
    require(f.bank.acquire(1, 0, handle, granted) == CALC_ERROR_IO && handle == 0U && granted == 0U, "never publish partially initialized allocation");
    require(f.bus.configure(expansion::Profile::external_only) == CALC_ERROR_RESOURCE_BUSY, "unpublished failed owner still blocks reuse");
    f.close_result = CALC_OK;
    require(f.bank.reset() == CALC_OK, "unpublished cleanup can retry");
    f.open_result = CALC_OK;
    require(f.bank.set_backend(f.backend()) == CALC_OK && f.bank.acquire(1, 0, handle, granted) == CALC_OK && handle != stale, "new foreground allocation has fresh identity");
    require(f.bank.release(stale) == CALC_ERROR_NOT_FOUND && f.bank.reset() == CALC_OK, "old exit cannot release new lease");
    std::cout << "Buffered provider initialization, failure rollback and retained cleanup ownership passed\n";
}
