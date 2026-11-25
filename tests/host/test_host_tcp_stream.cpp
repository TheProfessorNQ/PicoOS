#include "host_tcp_stream.hpp"

#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

#include <ws2tcpip.h>

namespace {

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    picoos::sim::HostTcpStream stream;
    require(stream.available(), "Winsock-backed TCP stream is available");

    for(const bool hostname : {false,true}) {
    const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    require(listener != INVALID_SOCKET, "loopback listener socket opens");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0U;
    require(bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0 &&
                listen(listener, 1) == 0,
            "loopback listener binds and listens");
    int address_size = sizeof(address);
    require(getsockname(listener, reinterpret_cast<sockaddr*>(&address), &address_size) == 0,
            "loopback listener reports its assigned port");

    bool server_ok{};
    std::thread server([&]() {
        const SOCKET peer = accept(listener, nullptr, nullptr);
        std::array<char, 8U> input{};
        const int received = peer == INVALID_SOCKET
                                 ? SOCKET_ERROR
                                 : recv(peer, input.data(), static_cast<int>(input.size()), 0);
        constexpr std::array<char, 4U> reply{'O', 'K', '\r', '\n'};
        const int sent = received == 4 ? send(peer, reply.data(),
                                               static_cast<int>(reply.size()), 0)
                                       : SOCKET_ERROR;
        server_ok = received == 4 && input[0] == 'S' && input[1] == 'R' &&
                    input[2] == '\r' && input[3] == '\n' && sent == 4;
        if (peer != INVALID_SOCKET) closesocket(peer);
    });

    CalcTcpStreamOpenRequest request{};
    request.struct_size = sizeof(request);
    request.ipv4_address[0] = 127U;
    request.ipv4_address[3] = 1U;
    request.port = ntohs(address.sin_port);
    request.timeout_milliseconds = 2'000U;
    CalcTcpStreamHandle handle{};
    const CalcResult open_result = hostname ? stream.open_hostname("localhost",request.port,2000,handle) : stream.open(request, handle);

    CalcTcpStreamStatus status{};
    bool connected{};
    for (std::size_t attempt = 0U; attempt < 2'000U && open_result == CALC_OK; ++attempt) {
        status.struct_size = sizeof(status);
        if (stream.status(handle, status) != CALC_OK) break;
        if (status.state == CALC_TCP_STREAM_CONNECTED) {
            connected = true;
            break;
        }
        if (status.state == CALC_TCP_STREAM_FAILED) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    constexpr std::array<std::uint8_t, 4U> command{'S', 'R', '\r', '\n'};
    std::size_t written{};
    CalcResult write_result = CALC_ERROR_INVALID_STATE;
    if (connected) write_result = stream.write(handle, command.data(), command.size(), written);
    std::array<std::uint8_t, 8U> reply{};
    std::size_t reply_size{};
    CalcResult read_result = CALC_ERROR_WOULD_BLOCK;
    for (std::size_t attempt = 0U; attempt < 2'000U && write_result == CALC_OK; ++attempt) {
        read_result = stream.read(handle, reply.data(), reply.size(), reply_size);
        if (read_result == CALC_OK) break;
        if (read_result != CALC_ERROR_WOULD_BLOCK) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const CalcResult close_result = handle == CALC_INVALID_TCP_STREAM_HANDLE
                                        ? CALC_ERROR_INVALID_ARGUMENT : stream.close(handle);
    server.join();
    closesocket(listener);

    require(open_result == CALC_OK && connected,
            "nonblocking host TCP stream reaches connected state");
    require(write_result == CALC_OK && written == command.size() && server_ok,
            "host TCP stream sends the exact raw bytes");
    require(read_result == CALC_OK && reply_size == 4U && reply[0] == 'O' &&
                reply[1] == 'K' && reply[2] == '\r' && reply[3] == '\n',
            "host TCP stream receives the exact raw bytes");
    require(close_result == CALC_OK, "host TCP stream closes and releases its handle");
    }
    std::cout << "Host TCP stream tests passed\n";
    return 0;
}
