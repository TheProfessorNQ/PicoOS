#include "host_tcp_stream.hpp"

#include <ws2tcpip.h>

#include <limits>
#include <array>
#include <calc/network_host.hpp>
#include <new>
#include <string_view>

namespace picoos::sim {

struct HostTcpStream::Resolver {
    OVERLAPPED operation{};
    HANDLE cancellation{};
    PADDRINFOEXW answers{};
    std::array<wchar_t,254> name{};
    std::uint16_t port{};
    int result{WSA_IO_PENDING};
    bool retiring{};
    ~Resolver() {
        if(result==WSA_IO_PENDING) {
            if(cancellation)GetAddrInfoExCancel(&cancellation);
            WaitForSingleObject(operation.hEvent,INFINITE);
        }
        if(answers)FreeAddrInfoExW(answers);
        if(operation.hEvent)CloseHandle(operation.hEvent);
    }
    bool finished() {
        if(result==WSA_IO_PENDING && WaitForSingleObject(operation.hEvent,0)==WAIT_OBJECT_0)
            result=GetAddrInfoExOverlappedResult(&operation);
        return result!=WSA_IO_PENDING;
    }
};

bool HostTcpStream::retire_resolver() {
    if(!resolver_)return true;
    if(!resolver_->retiring){resolver_->retiring=true;if(resolver_->cancellation)GetAddrInfoExCancel(&resolver_->cancellation);}
    if(!resolver_->finished())return false;
    resolver_.reset();return true;
}

CalcResult HostTcpStream::open_hostname(const char* name,std::uint16_t port,std::uint32_t timeout,CalcTcpStreamHandle& handle) {
    handle=0;
    if(!winsock_ready_)return CALC_ERROR_UNSUPPORTED;
    if(!name||!port||timeout<100||timeout>30000)return CALC_ERROR_INVALID_ARGUMENT;
    std::size_t size=0;while(size<254&&name[size])++size;
    if(size==0||size==254)return CALC_ERROR_INVALID_ARGUMENT;
    if(!calc::network::valid_hostname({name,size}))return CALC_ERROR_INVALID_ARGUMENT;
    if(handle_||!retire_resolver())return CALC_ERROR_RESOURCE_BUSY;
    resolver_.reset(new(std::nothrow) Resolver);if(!resolver_)return CALC_ERROR_OUT_OF_MEMORY;
    auto& r=*resolver_;r.port=port;
    for(std::size_t i=0;i<size;++i)r.name[i]=static_cast<wchar_t>(name[i]);
    r.operation.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!r.operation.hEvent){r.result=WSA_NOT_ENOUGH_MEMORY;resolver_.reset();return CALC_ERROR_OUT_OF_MEMORY;}
    ADDRINFOEXW hints{};hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;hints.ai_protocol=IPPROTO_TCP;
    timeval limit{static_cast<long>(timeout/1000),static_cast<long>((timeout%1000)*1000)};
    r.result=GetAddrInfoExW(r.name.data(),nullptr,NS_DNS,nullptr,&hints,&r.answers,&limit,&r.operation,nullptr,&r.cancellation);
    if(++next_handle_==0)++next_handle_;handle_=next_handle_;handle=handle_;
    state_=CALC_TCP_STREAM_CONNECTING;result_=CALC_OK;timeout_milliseconds_=timeout;
    bytes_sent_=bytes_received_=0;opened_at_=Clock::now();return CALC_OK;
}

HostTcpStream::HostTcpStream() {
    WSADATA data{};
    winsock_ready_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
}

HostTcpStream::~HostTcpStream() {
    reset();
    resolver_.reset(); // Cancellation completes before Winsock is released.
    if (winsock_ready_) WSACleanup();
}

bool HostTcpStream::valid_handle(const CalcTcpStreamHandle handle) const {
    return handle != CALC_INVALID_TCP_STREAM_HANDLE && handle == handle_;
}

void HostTcpStream::close_socket() {
    if (socket_ != INVALID_SOCKET) {
        closesocket(socket_);
        socket_ = INVALID_SOCKET;
    }
}

void HostTcpStream::fail(const CalcResult result) {
    close_socket();
    state_ = CALC_TCP_STREAM_FAILED;
    result_ = result;
}

CalcResult HostTcpStream::open(const CalcTcpStreamOpenRequest& request,
                               CalcTcpStreamHandle& handle) {
    handle = CALC_INVALID_TCP_STREAM_HANDLE;
    if (!winsock_ready_) return CALC_ERROR_UNSUPPORTED;
    if (request.struct_size < sizeof(CalcTcpStreamOpenRequest) || request.flags != 0U ||
        request.port == 0U || request.reserved != 0U ||
        request.timeout_milliseconds < 100U || request.timeout_milliseconds > 30'000U ||
        (request.ipv4_address[0] == 0U && request.ipv4_address[1] == 0U &&
         request.ipv4_address[2] == 0U && request.ipv4_address[3] == 0U)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    if (handle_ != CALC_INVALID_TCP_STREAM_HANDLE) return CALC_ERROR_RESOURCE_BUSY;
    if (!retire_resolver()) return CALC_ERROR_RESOURCE_BUSY;

    socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket_ == INVALID_SOCKET) return CALC_ERROR_IO;
    u_long nonblocking = 1U;
    if (ioctlsocket(socket_, FIONBIO, &nonblocking) != 0) {
        close_socket();
        return CALC_ERROR_IO;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(request.port);
    const std::uint32_t network_address =
        (static_cast<std::uint32_t>(request.ipv4_address[0]) << 24U) |
        (static_cast<std::uint32_t>(request.ipv4_address[1]) << 16U) |
        (static_cast<std::uint32_t>(request.ipv4_address[2]) << 8U) |
        static_cast<std::uint32_t>(request.ipv4_address[3]);
    address.sin_addr.s_addr = htonl(network_address);

    ++next_handle_;
    if (next_handle_ == CALC_INVALID_TCP_STREAM_HANDLE) ++next_handle_;
    handle_ = next_handle_;
    state_ = CALC_TCP_STREAM_CONNECTING;
    result_ = CALC_OK;
    timeout_milliseconds_ = request.timeout_milliseconds;
    bytes_sent_ = 0U;
    bytes_received_ = 0U;
    opened_at_ = Clock::now();

    const int connect_result = connect(socket_, reinterpret_cast<const sockaddr*>(&address),
                                       static_cast<int>(sizeof(address)));
    if (connect_result == 0) {
        state_ = CALC_TCP_STREAM_CONNECTED;
    } else {
        const int error = WSAGetLastError();
        if (error != WSAEWOULDBLOCK && error != WSAEINPROGRESS &&
            error != WSAEINVAL) {
            fail(CALC_ERROR_IO);
        }
    }
    handle = handle_;
    return CALC_OK;
}

void HostTcpStream::poll_connection() {
    if (state_ != CALC_TCP_STREAM_CONNECTING) return;
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        Clock::now() - opened_at_);
    if (elapsed.count() >= timeout_milliseconds_) {
        fail(CALC_ERROR_TIMEOUT);
        static_cast<void>(retire_resolver());
        return;
    }

    if(resolver_){
        if(!resolver_->finished())return;
        if(resolver_->result!=0||!resolver_->answers){resolver_.reset();fail(CALC_ERROR_NOT_FOUND);return;}
        const auto* address=reinterpret_cast<const sockaddr_in*>(resolver_->answers->ai_addr);
        const auto ip=ntohl(address->sin_addr.s_addr);
        CalcTcpStreamOpenRequest request{sizeof(request),0,
            {static_cast<std::uint8_t>(ip>>24),static_cast<std::uint8_t>(ip>>16),static_cast<std::uint8_t>(ip>>8),static_cast<std::uint8_t>(ip)},
            resolver_->port,0,timeout_milliseconds_};
        resolver_.reset();const auto old=handle_;const auto started=opened_at_;handle_=0;
        CalcTcpStreamHandle temporary{};const auto r=open(request,temporary);handle_=old;opened_at_=started;
        if(r!=CALC_OK)fail(r);
        return;
    }
    if(socket_==INVALID_SOCKET)return;

    fd_set writable{};
    fd_set errors{};
    FD_ZERO(&writable);
    FD_ZERO(&errors);
    FD_SET(socket_, &writable);
    FD_SET(socket_, &errors);
    timeval timeout{};
    const int selected = select(0, nullptr, &writable, &errors, &timeout);
    if (selected == SOCKET_ERROR) {
        fail(CALC_ERROR_IO);
        return;
    }
    if (selected == 0) return;

    int socket_error{};
    int length = sizeof(socket_error);
    if (getsockopt(socket_, SOL_SOCKET, SO_ERROR,
                   reinterpret_cast<char*>(&socket_error), &length) != 0 ||
        socket_error != 0 || FD_ISSET(socket_, &errors)) {
        fail(CALC_ERROR_IO);
        return;
    }
    state_ = CALC_TCP_STREAM_CONNECTED;
}

CalcResult HostTcpStream::status(const CalcTcpStreamHandle handle,
                                 CalcTcpStreamStatus& status) {
    if (!valid_handle(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    poll_connection();
    status = {sizeof(CalcTcpStreamStatus), state_, result_, 0U,
              bytes_sent_, bytes_received_};
    return CALC_OK;
}

CalcResult HostTcpStream::write(const CalcTcpStreamHandle handle, const void* data,
                                const std::size_t size, std::size_t& written) {
    written = 0U;
    if (!valid_handle(handle) || data == nullptr || size == 0U ||
        size > CALC_TCP_STREAM_MAXIMUM_IO_BYTES) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    poll_connection();
    if (state_ == CALC_TCP_STREAM_CONNECTING) return CALC_ERROR_WOULD_BLOCK;
    if (state_ != CALC_TCP_STREAM_CONNECTED || socket_ == INVALID_SOCKET)
        return result_ == CALC_OK ? CALC_ERROR_INVALID_STATE : result_;
    if (size > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return CALC_ERROR_INVALID_ARGUMENT;
    const int sent = send(socket_, static_cast<const char*>(data),
                          static_cast<int>(size), 0);
    if (sent == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        if (error == WSAEWOULDBLOCK) return CALC_ERROR_WOULD_BLOCK;
        fail(CALC_ERROR_IO);
        return CALC_ERROR_IO;
    }
    if (sent == 0) {
        close_socket();
        state_ = CALC_TCP_STREAM_PEER_CLOSED;
        return CALC_ERROR_IO;
    }
    written = static_cast<std::size_t>(sent);
    bytes_sent_ += written;
    return CALC_OK;
}

CalcResult HostTcpStream::read(const CalcTcpStreamHandle handle, void* destination,
                               const std::size_t capacity, std::size_t& received) {
    received = 0U;
    if (!valid_handle(handle) || destination == nullptr || capacity == 0U ||
        capacity > CALC_TCP_STREAM_MAXIMUM_IO_BYTES) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    poll_connection();
    if (state_ == CALC_TCP_STREAM_CONNECTING) return CALC_ERROR_WOULD_BLOCK;
    if (state_ != CALC_TCP_STREAM_CONNECTED || socket_ == INVALID_SOCKET)
        return result_ == CALC_OK ? CALC_ERROR_INVALID_STATE : result_;
    if (capacity > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return CALC_ERROR_INVALID_ARGUMENT;
    const int count = recv(socket_, static_cast<char*>(destination),
                           static_cast<int>(capacity), 0);
    if (count == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        if (error == WSAEWOULDBLOCK) return CALC_ERROR_WOULD_BLOCK;
        fail(CALC_ERROR_IO);
        return CALC_ERROR_IO;
    }
    if (count == 0) {
        close_socket();
        state_ = CALC_TCP_STREAM_PEER_CLOSED;
        return CALC_ERROR_IO;
    }
    received = static_cast<std::size_t>(count);
    bytes_received_ += received;
    return CALC_OK;
}

CalcResult HostTcpStream::close(const CalcTcpStreamHandle handle) {
    if (!valid_handle(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    if(!retire_resolver())return CALC_ERROR_WOULD_BLOCK;
    reset();
    return CALC_OK;
}

void HostTcpStream::reset() {
    static_cast<void>(retire_resolver());
    close_socket();
    handle_ = CALC_INVALID_TCP_STREAM_HANDLE;
    state_ = 0U;
    result_ = CALC_OK;
    timeout_milliseconds_ = 0U;
    bytes_sent_ = 0U;
    bytes_received_ = 0U;
}

}  // namespace picoos::sim
