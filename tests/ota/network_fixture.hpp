#pragma once
#include "../../simulator/src/host_tcp_stream.hpp"
#include "../../simulator/src/host_files.hpp"
#include <bcrypt.h>
#include <chrono>
#include <ctime>
#include <fstream>
#include <thread>
#include <vector>
#include <windows.h>
using picoos::sim::HostTcpStream;

struct ReleaseNetwork {
    HostTcpStream network;
    CalcTcpStreamApi tcp{};
    CalcSecureRandomApi random{};
    CalcCoreApi core{};
    CalcTimeApi time{};
    CalcInputApi input{};
    CalcApi api{};
    ReleaseNetwork() {
        tcp.context = &network;
        tcp.open_hostname = [](void *c, const char *h, uint16_t p, uint32_t timeout,
                               CalcTcpStreamHandle *out) {
            return static_cast<HostTcpStream *>(c)->open_hostname(h, p, timeout, *out);
        };
        tcp.status = [](void *c, CalcTcpStreamHandle h, CalcTcpStreamStatus *s) {
            return static_cast<HostTcpStream *>(c)->status(h, *s);
        };
        tcp.write = [](void *c, CalcTcpStreamHandle h, const void *p, size_t n, size_t *done) {
            return static_cast<HostTcpStream *>(c)->write(h, p, n, *done);
        };
        tcp.read = [](void *c, CalcTcpStreamHandle h, void *p, size_t n, size_t *done) {
            return static_cast<HostTcpStream *>(c)->read(h, p, n, *done);
        };
        tcp.close = [](void *c, CalcTcpStreamHandle h) {
            return static_cast<HostTcpStream *>(c)->close(h);
        };
        random.fill = [](void *, void *p, size_t n) -> CalcResult {
            return BCryptGenRandom(nullptr, static_cast<PUCHAR>(p), ULONG(n),
                                   BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0
                       ? CALC_OK
                       : CALC_ERROR_IO;
        };
        core.monotonic_microseconds = [](void *) -> uint64_t {
            return std::chrono::duration_cast<std::chrono::microseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                .count();
        };
        core.sleep_milliseconds = [](void *, uint32_t ms) {
            std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        };
        time.wall_clock = [](void *, CalcWallClock *clock) -> CalcResult {
            clock->flags = CALC_WALL_CLOCK_KNOWN;
            clock->unix_seconds = std::time(nullptr);
            return CALC_OK;
        };
        input.poll_event = [](void *, CalcInputEvent *) -> CalcResult { return CALC_ERROR_WOULD_BLOCK; };
        api.core = &core;
        api.input = &input;
        api.secure_random = &random;
        api.time = &time;
        api.tcp_stream = &tcp;
    }
};
