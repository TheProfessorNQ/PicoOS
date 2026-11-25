#include <winsock2.h>
#include <ws2tcpip.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <chrono>

namespace {

constexpr std::uint16_t listen_port = 19'000U;
constexpr std::string_view expected = "PICOOS-W5500-PING\n";
constexpr std::string_view response = "PICOOS-W5500-PONG\n";

void report_socket_error(const char* operation) {
    std::fprintf(stderr, "%s failed with WinSock error %d.\n",
                 operation, WSAGetLastError());
}

bool send_all(const SOCKET socket, const std::string_view bytes) {
    std::size_t sent{};
    while (sent < bytes.size()) {
        const int result = send(socket, bytes.data() + sent,
                                static_cast<int>(bytes.size() - sent), 0);
        if (result == SOCKET_ERROR || result == 0) return false;
        sent += static_cast<std::size_t>(result);
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    const bool pattern_mode=argc==2 && std::string_view(argv[1])=="--pattern";
    if(argc>1 && !pattern_mode) {std::fprintf(stderr,"Usage: picoos-w5500-listener [--pattern]\n");return 2;}
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        report_socket_error("WSAStartup");
        return 1;
    }

    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) {
        report_socket_error("socket");
        WSACleanup();
        return 1;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(listen_port);
    if (InetPtonA(AF_INET, "192.168.50.1", &address.sin_addr) != 1 ||
        bind(server, reinterpret_cast<const sockaddr*>(&address),
             sizeof(address)) == SOCKET_ERROR ||
        listen(server, 1) == SOCKET_ERROR) {
        report_socket_error("bind/listen");
        closesocket(server);
        WSACleanup();
        return 1;
    }

    std::printf("PicoOS native listener ready at 192.168.50.1:%u\n",
                static_cast<unsigned>(listen_port));
    std::fflush(stdout);
    fd_set readable{};
    FD_ZERO(&readable);
    FD_SET(server, &readable);
    // The paired memory test is started by the operator on the Calc. Allow
    // time to navigate there; the connected transfer retains its short bounds.
    timeval timeout{pattern_mode ? 300L : 60L, 0};
    const int selected = select(0, &readable, nullptr, nullptr, &timeout);
    if (selected != 1) {
        if (selected == SOCKET_ERROR) report_socket_error("select");
        else std::fprintf(stderr, "Timed out waiting for the W5500 connection.\n");
        closesocket(server);
        WSACleanup();
        return 1;
    }

    sockaddr_in peer{};
    int peer_size=sizeof(peer);
    SOCKET client = accept(server, reinterpret_cast<sockaddr*>(&peer), &peer_size);
    if (client == INVALID_SOCKET) {
        report_socket_error("accept");
        closesocket(server);
        WSACleanup();
        return 1;
    }
    if(pattern_mode) {
        const DWORD timeout_ms=5000;
        setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeout_ms),sizeof(timeout_ms));
        setsockopt(client,SOL_SOCKET,SO_SNDTIMEO,reinterpret_cast<const char*>(&timeout_ms),sizeof(timeout_ms));
        const BOOL no_delay=TRUE;
        setsockopt(client,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&no_delay),sizeof(no_delay));
        in_addr expected_peer{};
        InetPtonA(AF_INET,"192.168.50.2",&expected_peer);
        bool valid=peer.sin_addr.s_addr==expected_peer.s_addr;
        std::printf("W5500 PATTERN peer_ok=%u source_port=%u\n",valid?1U:0U,static_cast<unsigned>(ntohs(peer.sin_port)));
        std::fflush(stdout);
        std::size_t count{};
        std::array<unsigned char,127> bytes{};
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        while(valid && count<65537 && std::chrono::steady_clock::now()<deadline) {
            const int got=recv(client,reinterpret_cast<char*>(bytes.data()),static_cast<int>(bytes.size()),0);
            if(got<=0 || count+static_cast<std::size_t>(got)>65537) {valid=false;break;}
            for(int i=0;i<got;++i) {
                const auto index=static_cast<std::size_t>(i);
                if(bytes[index]!=static_cast<unsigned char>((count+index)*73+19)) valid=false;
                bytes[index]^=0xa5;
            }
            if(!valid || !send_all(client,{reinterpret_cast<char*>(bytes.data()),static_cast<std::size_t>(got)})) {valid=false;break;}
            count+=static_cast<std::size_t>(got);
        }
        valid=valid && count==65537;
        std::printf("W5500 PATTERN %s host_verified=%zu expected=65537\n",valid?"PASS":"FAIL",count);
        std::fflush(stdout);
        shutdown(client,SD_BOTH);closesocket(client);closesocket(server);WSACleanup();
        return valid?0:1;
    }
    std::array<char, 128U> buffer{};
    std::size_t received{};
    while (received < expected.size()) {
        const int result = recv(client, buffer.data() + received,
                                static_cast<int>(buffer.size() - received), 0);
        if (result == SOCKET_ERROR || result == 0) break;
        received += static_cast<std::size_t>(result);
    }
    const bool request_ok = received == expected.size() &&
        std::memcmp(buffer.data(), expected.data(), expected.size()) == 0;
    bool passed{};
    if (!request_ok) {
        std::fprintf(stderr, "Unexpected W5500 request (%zu bytes).\n", received);
    } else if (!send_all(client, response)) {
        report_socket_error("send");
    } else {
        std::printf("PicoOS native W5500 PING/PONG: PASS\n");
        std::fflush(stdout);
        passed = true;
    }

    shutdown(client, SD_BOTH);
    closesocket(client);
    closesocket(server);
    WSACleanup();
    return passed ? 0 : 1;
}
