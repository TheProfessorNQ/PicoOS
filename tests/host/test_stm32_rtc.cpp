#include <picoos/stm32/f103_rtc.hpp>
#include <picoos/stm32/stock_extension.hpp>
#include "picoos_rtc.h"
#include <Arduino.h>
#include <array>
#include <cstdlib>
#include <iostream>
using namespace picoos::stm32;
namespace {
void require(bool ok, const char* text) { if (!ok) { std::cerr << text << '\n'; std::exit(1); } }
struct Registers {
    std::array<std::uint32_t, 11> values{};
    unsigned writes{}, high_reads{};
    bool roll{}, unstable{};
    static std::uint32_t read(void* c, RtcRegister r) {
        auto& self = *static_cast<Registers*>(c);
        if (r == RtcRegister::cnth) {
            if (self.unstable) return ++self.high_reads;
            if (self.roll && ++self.high_reads == 2) {
                ++self.at(RtcRegister::cnth); self.at(RtcRegister::cntl) = 0;
            }
        }
        return self.at(r);
    }
    static void write(void* c, RtcRegister r, std::uint32_t v) {
        auto& self = *static_cast<Registers*>(c); ++self.writes; self.at(r) = v;
        if (r == RtcRegister::crl && (v & 16U) == 0) self.at(r) &= ~32U;
    }
    std::uint32_t& at(RtcRegister r) { return values[static_cast<unsigned>(r)]; }
    RtcRegisterIo io() { return {this, read, write}; }
    void tick(F103Rtc& rtc, std::uint32_t now) {
        at(RtcRegister::crl) |= 40U; rtc.poll(now);
    }
    void boot(F103Rtc& rtc) {
        rtc.poll(0); at(RtcRegister::bdcr) |= 2U;
        for (std::uint32_t n = 10; n <= 60; n += 10) tick(rtc, n);
    }
    void finish(F103Rtc& rtc, std::uint32_t now) {
        for (std::uint32_t n = 0; n < 4; ++n) tick(rtc, now + n * 10U);
    }
};
PicoOsStm32Frame command(StockExtension& ext, std::uint16_t id, std::uint8_t cmd,
                       std::uint64_t epoch = 0) {
    PicoOsStm32Frame in{}, out{}; in.command = cmd; in.transaction = id;
    if (cmd == PICOOS_STM32_COMMAND_RTC_SET) { in.payload_size = 8; picoos_stm32_write_u64_le(in.payload, epoch); }
    std::array<std::uint8_t, 32> bytes{}; std::size_t size{};
    require(picoos_stm32_frame_encode(&in, bytes.data(), bytes.size(), &size) == PICOOS_STM32_CODEC_OK, "encode");
    ext.receive(bytes.data(), size, 100);
    require(picoos_stm32_frame_decode(ext.response_data(), ext.response_size(), &out) == PICOOS_STM32_CODEC_OK, "decode");
    return out;
}
}
int main() {
    Registers regs; F103Rtc rtc(regs.io()); regs.boot(rtc);
    require(rtc.snapshot().oscillator == 1 && !rtc.snapshot().valid, "fresh clock ready but invalid");
    require(regs.at(RtcRegister::prll) == 32767 && regs.at(RtcRegister::crh) == 0, "1 Hz no interrupt");
    constexpr std::uint32_t epoch = 1795300000U;
    require(rtc.request(true, epoch) == PICOOS_STM32_STATUS_OK, "set accepted");
    require(rtc.request(true, epoch) == PICOOS_STM32_STATUS_BUSY, "one pending operation");
    require(rtc.snapshot().pending && !rtc.snapshot().valid, "pending is not durable");
    regs.finish(rtc, 100);
    require(rtc.snapshot().valid && !rtc.snapshot().pending && rtc.snapshot().seconds == epoch, "write verified");
    const auto counter_high = regs.at(RtcRegister::cnth);
    F103Rtc reset(regs.io()); regs.boot(reset);
    require(reset.snapshot().valid && reset.snapshot().seconds == epoch && regs.at(RtcRegister::cnth) == counter_high, "core reset preserves time");
    require(reset.request(true, 0x100000000ULL) == PICOOS_STM32_STATUS_INVALID_ARGUMENT, "reject overflow");
    require(reset.request(true, 0) == PICOOS_STM32_STATUS_INVALID_ARGUMENT, "reject unseeded epoch");
    regs.at(RtcRegister::cntl) = 65535; regs.roll = true; regs.high_reads = 0;
    regs.tick(reset, 200);
    require(reset.snapshot().seconds == ((counter_high + 1) << 16U), "coherent rollover read");
    require(reset.request(false) == PICOOS_STM32_STATUS_OK, "invalidate accepted");
    regs.tick(reset, 210); require(!reset.snapshot().valid && regs.at(RtcRegister::marker) == 0, "invalidate persisted");

    Registers timeout; F103Rtc missing(timeout.io()); missing.poll(0xffffff00U);
    missing.poll(0xffffff00U + 5000U);
    require(missing.snapshot().oscillator == 2, "LSE timeout and millis wrap");
    Registers foreign; foreign.at(RtcRegister::bdcr) = 0x8200;
    foreign.at(RtcRegister::marker) = 0x1234;
    F103Rtc reject(foreign.io()); reject.poll(0);
    require(reject.snapshot().oscillator == 2 && foreign.at(RtcRegister::bdcr) == 0x8200 &&
        foreign.at(RtcRegister::marker) == 0x1234, "foreign clock is never reset");
    Registers stuck; F103Rtc busy(stuck.io()); stuck.boot(busy);
    require(busy.request(true, epoch) == PICOOS_STM32_STATUS_OK, "prepare interrupted write");
    stuck.tick(busy, 100); stuck.at(RtcRegister::crl) = 8;
    busy.poll(101); busy.poll(201);
    require(busy.snapshot().oscillator == 2 && stuck.at(RtcRegister::marker) == 0, "write timeout invalidates retained marker");
    Registers source; F103Rtc driver(source.io()); source.boot(driver); StockExtension stock(&driver);
    auto response = command(stock, 1, PICOOS_STM32_COMMAND_IDENTIFY);
    require((picoos_stm32_read_u32_le(response.payload + 6) & PICOOS_STM32_CAPABILITY_RTC) != 0, "hardware capability");
    response = command(stock, 2, PICOOS_STM32_COMMAND_RTC_SET, epoch);
    require(response.payload[0] == 0, "protocol accepts set"); const auto writes = source.writes;
    response = command(stock, 2, PICOOS_STM32_COMMAND_RTC_SET, epoch);
    require(response.payload[0] == 0 && source.writes == writes, "replay neither duplicates nor performs hardware writes in ISR");
    response = command(stock, 3, PICOOS_STM32_COMMAND_RTC_READ);
    require(response.payload[1] == 0 && response.payload[3] == 1, "wire pending");
    source.finish(driver, 100);
    response = command(stock, 4, PICOOS_STM32_COMMAND_RTC_READ);
    require(response.payload[1] == 1 && picoos_stm32_read_u64_le(response.payload + 4) == epoch, "wire actual counter");
    require(command(stock, 5, PICOOS_STM32_COMMAND_POWER_PREPARE).payload[0] == PICOOS_STM32_STATUS_UNSUPPORTED, "RTC does not enable power outputs");
    source.at(RtcRegister::bdcr) &= ~2U; source.tick(driver, 200);
    require(!driver.snapshot().valid && driver.snapshot().oscillator == 2, "oscillator loss invalidates clock");
    // Compile and exercise the actual board register mapping, not only a model.
    const auto board = picoos_rtc_registers();
    board.write(nullptr, RtcRegister::marker, 0x4321);
    board.write(nullptr, RtcRegister::cnth, 0x1234);
    require(BKP->DR1 == 0x4321 && RTC->CNTH == 0x1234 && board.read(nullptr, RtcRegister::cnth) == 0x1234, "board map");
    std::cout << "STM32 hardware RTC checks passed\n";
}
