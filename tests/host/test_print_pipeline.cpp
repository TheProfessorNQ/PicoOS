#include "host_tcp_stream.hpp"

#include <calc/print_job.hpp>
#include <calc/print_renderer.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <thread>
#include <vector>

#include <ws2tcpip.h>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

template <std::size_t Size>
void assign(std::array<char, Size>& destination, const std::string_view source) {
    std::copy(source.begin(), source.end(), destination.begin());
    destination[source.size()] = '\0';
}

struct Bytes {
    std::vector<std::uint8_t> value;

    static CalcResult append(void* context, const std::uint8_t* data,
                             const std::size_t size) {
        auto& self = *static_cast<Bytes*>(context);
        self.value.insert(self.value.end(), data, data + size);
        return CALC_OK;
    }

    static CalcResult read(void* context, const std::uint64_t offset, void* destination,
                           const std::size_t capacity, std::size_t* bytes_read) {
        auto& self = *static_cast<Bytes*>(context);
        if (bytes_read == nullptr || destination == nullptr || offset > self.value.size())
            return CALC_ERROR_INVALID_ARGUMENT;
        const std::size_t count = std::min<std::size_t>(
            {capacity, 1024U, self.value.size() - static_cast<std::size_t>(offset)});
        std::copy_n(self.value.data() + offset, count,
                    static_cast<std::uint8_t*>(destination));
        *bytes_read = count;
        return CALC_OK;
    }
};

struct SocketTransport {
    picoos::sim::HostTcpStream* stream{};
    CalcTcpStreamHandle handle{};

    static CalcResult write(void* context, const void* data, const std::size_t size,
                            std::size_t* bytes_written) {
        auto& self = *static_cast<SocketTransport*>(context);
        if (bytes_written == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
        return self.stream->write(self.handle, data, size, *bytes_written);
    }
};

calc::print::Profile printer() {
    calc::print::Profile value{};
    assign(value.id, "printer.loopback");
    assign(value.display_name, "Loopback PDF Printer");
    assign(value.host, "127.0.0.1");
    value.evidence = calc::print::evidence_raw_port;
    value.languages = calc::print::language_bit(calc::print::Language::pdf) |
                      calc::print::language_bit(calc::print::Language::pcl5e);
    value.paper_sizes = calc::print::paper_letter;
    value.default_paper = calc::print::paper_letter;
    return value;
}

}  // namespace

int main() {
    Bytes rendered;
    calc::print::Renderer renderer;
    require(renderer.begin(printer(), {&rendered, Bytes::append}) == CALC_OK &&
                renderer.language() == calc::print::Language::pdf,
            "printer capabilities automatically select PDF");
    require(renderer.begin_page(calc::pdf::letter) == CALC_OK &&
                renderer.text(36, 36, "PicoOS calibration report", 2U,
                              CALC_COLOR_RGB(0, 0, 0)) == CALC_OK &&
                renderer.end_page() == CALC_OK && renderer.finish() == CALC_OK,
            "semantic report is staged in the selected printer language");

    picoos::sim::HostTcpStream stream;
    require(stream.available(), "simulator TCP transport is available");
    const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    require(listener != INVALID_SOCKET, "fake raw printer socket opens");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0U;
    require(bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0 &&
                listen(listener, 1) == 0,
            "fake raw printer listens on loopback");
    int address_size = sizeof(address);
    require(getsockname(listener, reinterpret_cast<sockaddr*>(&address), &address_size) == 0,
            "fake printer reports its test port");

    std::vector<std::uint8_t> received;
    std::thread server([&]() {
        const SOCKET peer = accept(listener, nullptr, nullptr);
        std::array<std::uint8_t, 2048U> buffer{};
        while (peer != INVALID_SOCKET) {
            const int count = recv(peer, reinterpret_cast<char*>(buffer.data()),
                                   static_cast<int>(buffer.size()), 0);
            if (count <= 0) break;
            received.insert(received.end(), buffer.begin(),
                            buffer.begin() + static_cast<std::ptrdiff_t>(count));
        }
        if (peer != INVALID_SOCKET) closesocket(peer);
    });

    CalcTcpStreamOpenRequest request{};
    request.struct_size = sizeof(request);
    request.ipv4_address[0] = 127U;
    request.ipv4_address[3] = 1U;
    request.port = ntohs(address.sin_port);  // Product profiles always use 9100; tests use ephemeral.
    request.timeout_milliseconds = 2'000U;
    CalcTcpStreamHandle handle{};
    require(stream.open(request, handle) == CALC_OK, "raw print connection begins");
    bool connected{};
    for (std::size_t attempt = 0U; attempt < 2'000U; ++attempt) {
        CalcTcpStreamStatus status{};
        status.struct_size = sizeof(status);
        require(stream.status(handle, status) == CALC_OK, "raw print connection is polled");
        if (status.state == CALC_TCP_STREAM_CONNECTED) {
            connected = true;
            break;
        }
        if (status.state == CALC_TCP_STREAM_FAILED) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(connected, "raw print connection reaches connected state");

    SocketTransport transport{&stream, handle};
    calc::print::Job job;
    require(job.begin(rendered.value.size(), {&rendered, Bytes::read},
                      {&transport, SocketTransport::write}) == CALC_OK,
            "bounded spool job accepts the staged document");
    for (std::size_t attempt = 0U; attempt < 10'000U && job.active(); ++attempt) {
        const CalcResult result = job.pump();
        require(result == CALC_OK || result == CALC_ERROR_WOULD_BLOCK,
                "spool pump either progresses or yields");
        if (result == CALC_ERROR_WOULD_BLOCK)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(job.status().state == calc::print::JobState::completed &&
                job.status().bytes_sent == rendered.value.size(),
            "bounded spool job sends the complete document");
    require(stream.close(handle) == CALC_OK, "completed print connection closes");
    server.join();
    closesocket(listener);
    require(received == rendered.value,
            "fake raw printer receives the exact selected PDF bytes without conversion");

    std::cout << "print pipeline tests passed\n";
    return 0;
}
