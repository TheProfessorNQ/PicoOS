// Exercise the app's actual TLS client and update parser with the simulator's
// sockets and Windows entropy. This opt-in check contacts the public channel.
#include "../../apps/system-updater/src/main.cpp"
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
int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Specify the expected, locally signed .pup file.\n");
        return 1;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<uint8_t> expected((std::istreambuf_iterator<char>(in)), {});
    if (expected.size() < header_bytes)
        return 1;
    HostTcpStream network;
    CalcTcpStreamApi tcp{};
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
    tcp.close = [](void *c, CalcTcpStreamHandle h) { return static_cast<HostTcpStream *>(c)->close(h); };
    CalcSecureRandomApi random{};
    random.fill = [](void *, void *p, size_t n) -> CalcResult {
        return BCryptGenRandom(nullptr, static_cast<PUCHAR>(p), ULONG(n),
                               BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0
                   ? CALC_OK
                   : CALC_ERROR_IO;
    };
    CalcCoreApi core{};
    core.monotonic_microseconds = [](void *) -> uint64_t {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    core.sleep_milliseconds = [](void *, uint32_t ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    };
    CalcTimeApi time{};
    time.wall_clock = [](void *, CalcWallClock *clock) -> CalcResult {
        clock->flags = CALC_WALL_CLOCK_KNOWN;
        clock->unix_seconds = std::time(nullptr);
        return CALC_OK;
    };
    CalcInputApi input{};
    input.poll_event = [](void *, CalcInputEvent *) -> CalcResult { return CALC_ERROR_WOULD_BLOCK; };
    CalcApi api{};
    api.core = &core;
    api.input = &input;
    api.secure_random = &random;
    api.time = &time;
    api.tcp_stream = &tcp;
    Header header{};
    Image image{};
    bool quit = false;
    if (const char *error = fetch(api, header, image, false, true, quit)) {
        puts(error);
        return 1;
    }
    if (memcmp(header.data(), expected.data(), header.size())) {
        puts("Wrong signed preview");
        return 1;
    }
    picoos::sim::HostFiles storage;
    const auto directory=std::filesystem::path(argv[1]).parent_path()/"download-check"/"app";
    if(storage.begin(directory)!=CALC_OK)return 1;
    api.files=storage.api();
    if(const auto error=fetch(api,header,image,true,true,quit)){puts(error);return 1;}
    storage.end();
    std::ifstream staged(directory/ready,std::ios::binary);
    std::vector<uint8_t> actual((std::istreambuf_iterator<char>(staged)),{});
    if(actual!=expected || std::filesystem::exists(directory/part)){puts("Staging mismatch");return 1;}
    printf("GitHub TLS and signed preview %lu staged and read back byte-for-byte (%zu bytes).\n",
           (unsigned long)image.sequence,actual.size());
    return 0;
}
