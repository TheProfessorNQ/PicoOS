#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <cstring>
#define SDA 11
#define SCL 10
struct SerialTrap {
    unsigned used{};
    unsigned calls{};
    template<class... T> void printf(const char* format, T... args) {
        ++calls;
        const auto count = std::snprintf(nullptr, 0, format, args...);
        if (count > 0) used += static_cast<unsigned>(count);
        // Model the unopened 64-byte STM32duino TX ring without hanging tests.
        if (used >= 64) throw std::runtime_error("unopened UART TX ring full");
    }
};
inline SerialTrap Serial;
class TwoWire {
public:
    uint8_t registers[256]{};
    bool fail{};
    unsigned writes{};
    void setSDA(int) {}
    void setSCL(int) {}
    void begin() {}
    void end() {}
    void beginTransmission(uint8_t) { count_ = 0; }
    void write(uint8_t byte) { if (!count_++) address_ = byte; else { registers[address_++] = byte; ++writes; } }
    void write(uint8_t* bytes, uint8_t count) { for (uint8_t i=0;i<count;++i) write(bytes[i]); }
    int endTransmission() { return fail ? 4 : 0; }
    void requestFrom(uint8_t, uint8_t) {}
    std::size_t readBytes(uint8_t* bytes, uint8_t count) { std::memcpy(bytes, registers+address_, count); return count; }
private:
    uint8_t address_{};
    unsigned count_{};
};
inline TwoWire Wire;
