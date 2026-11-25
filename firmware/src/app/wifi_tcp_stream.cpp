#include "app/wifi_tcp_stream.hpp"

#include <pico/cyw43_arch.h>
#include <pico/stdlib.h>

#include <algorithm>
#include <cstring>
#include <new>
#include <cstdio>

namespace calc::app {

WifiTcpStreamBackend::WifiTcpStreamBackend(NetworkTime& network,
                                           const bool configured)
    : WifiTcpStreamBackend(configured, &network, [](void* context) {
          return static_cast<NetworkTime*>(context)->wifi_ready();
      }) { network_ = &network; }

WifiTcpStreamBackend::WifiTcpStreamBackend(const bool configured,
                                           void* ready_context,
                                           const ReadyCallback ready_callback)
    : ready_context_(ready_context), ready_callback_(ready_callback),
      configured_(configured),
      api_{sizeof(CalcTcpStreamApi), this, open_callback, status_callback,
           write_callback, read_callback, close_callback,nullptr} {}

CalcResult WifiTcpStreamBackend::resolve_begin(const char* name,std::uint32_t timeout,std::uint32_t seed){
    if(!network_||!configured_)return CALC_ERROR_UNSUPPORTED;
    if(dns_)return CALC_ERROR_RESOURCE_BUSY;
    dns_.reset(new(std::nothrow) WifiDns(*network_,name,timeout,seed));
    return dns_?CALC_OK:CALC_ERROR_OUT_OF_MEMORY;
}
CalcResult WifiTcpStreamBackend::resolve_poll(std::uint8_t address[4]){return dns_?dns_->poll(address):static_cast<CalcResult>(CALC_ERROR_INVALID_STATE);}
CalcResult WifiTcpStreamBackend::resolve_cancel(){
    if(!dns_)return CALC_OK;
    const auto r=dns_->cancel();if(r==CALC_OK)dns_.reset();return r;
}

WifiTcpStreamBackend::~WifiTcpStreamBackend() { static_cast<void>(restore_after_application()); }

void WifiTcpStreamBackend::abort_for_standby() {
    cyw43_arch_lwip_begin();
    if(handle_)fail_locked(CALC_ERROR_CANCELLED);
    cyw43_arch_lwip_end();
}

bool WifiTcpStreamBackend::valid_handle(const CalcTcpStreamHandle handle) const {
    return handle != CALC_INVALID_TCP_STREAM_HANDLE && handle == handle_;
}

std::size_t WifiTcpStreamBackend::receive_free_locked() const {
    return receive_.size() - receive_size_;
}

void WifiTcpStreamBackend::close_pcb_locked(const bool abort) {
    tcp_pcb* pcb = pcb_;
    pcb_ = nullptr;
    if (pcb == nullptr) return;
    tcp_arg(pcb, nullptr);
    tcp_err(pcb, nullptr);
    tcp_recv(pcb, nullptr);
    if (abort || tcp_close(pcb) != ERR_OK) tcp_abort(pcb);
}

void WifiTcpStreamBackend::fail_locked(const CalcResult result) {
    close_pcb_locked(true);waiting_wifi_=false;radio_.reset();
    state_ = CALC_TCP_STREAM_FAILED;
    result_ = result;
}

void WifiTcpStreamBackend::reset_locked() {
    close_pcb_locked(false);waiting_wifi_=false;radio_.reset();
    handle_ = CALC_INVALID_TCP_STREAM_HANDLE;
    state_ = 0U;
    result_ = CALC_OK;
    opened_us_ = 0U;
    timeout_ms_ = 0U;
    bytes_sent_ = 0U;
    bytes_received_ = 0U;
    receive_head_ = 0U;
    receive_size_ = 0U;
    receive_.fill(0U);
}

void WifiTcpStreamBackend::update_timeout_locked() {
    if(waiting_wifi_){
        if(time_us_64()-opened_us_>=static_cast<std::uint64_t>(timeout_ms_)*1000U)fail_locked(CALC_ERROR_TIMEOUT);
        else if(ready_callback_(ready_context_))start_socket_locked();
        return;
    }
    if ((state_ == CALC_TCP_STREAM_CONNECTING || state_ == CALC_TCP_STREAM_CONNECTED) &&
        ((!ready_callback_(ready_context_)) ||
         (network_ != nullptr && network_->disconnect_count() != connection_generation_))) {
        fail_locked(CALC_ERROR_IO);
        return;
    }
    if (state_ == CALC_TCP_STREAM_CONNECTING &&
        time_us_64() - opened_us_ >= static_cast<std::uint64_t>(timeout_ms_) * 1'000U)
        fail_locked(CALC_ERROR_TIMEOUT);
}

CalcResult WifiTcpStreamBackend::open(const CalcTcpStreamOpenRequest& request,
                                      CalcTcpStreamHandle& handle) {
    handle = CALC_INVALID_TCP_STREAM_HANDLE;
    if (!configured_) return CALC_ERROR_UNSUPPORTED;
    if (request.struct_size < sizeof(request) || request.flags != 0U ||
        request.port == 0U || request.reserved != 0U ||
        request.timeout_milliseconds < 100U ||
        request.timeout_milliseconds > 30'000U ||
        (request.ipv4_address[0] == 0U && request.ipv4_address[1] == 0U &&
         request.ipv4_address[2] == 0U && request.ipv4_address[3] == 0U))
        return CALC_ERROR_INVALID_ARGUMENT;
    if (ready_callback_ == nullptr || (!network_ && !ready_callback_(ready_context_)))
        return CALC_ERROR_INVALID_STATE;

    cyw43_arch_lwip_begin();
    if (handle_ != CALC_INVALID_TCP_STREAM_HANDLE) {
        cyw43_arch_lwip_end();
        return CALC_ERROR_RESOURCE_BUSY;
    }
    if(network_ && !radio_.acquire(*network_)){cyw43_arch_lwip_end();return CALC_ERROR_INVALID_STATE;}
    ++next_handle_;
    if (next_handle_ == CALC_INVALID_TCP_STREAM_HANDLE) ++next_handle_;
    handle_ = next_handle_;
    state_ = CALC_TCP_STREAM_CONNECTING;
    result_ = CALC_OK;
    opened_us_ = time_us_64();
    connection_generation_ = network_ == nullptr ? 0U : network_->disconnect_count();
    timeout_ms_ = request.timeout_milliseconds;
    bytes_sent_ = 0U;
    bytes_received_ = 0U;
    receive_head_ = 0U;
    receive_size_ = 0U;
    pending_request_=request;waiting_wifi_=true;
    if(ready_callback_(ready_context_))start_socket_locked();
    handle = handle_;
    cyw43_arch_lwip_end();
    return CALC_OK;
}

void WifiTcpStreamBackend::start_socket_locked(){
    waiting_wifi_=false;
    connection_generation_=network_?network_->disconnect_count():0;
    tcp_pcb* pcb=tcp_new_ip_type(IPADDR_TYPE_V4);
    if(!pcb){fail_locked(CALC_ERROR_OUT_OF_MEMORY);return;}
    pcb_ = pcb;
    tcp_arg(pcb, this);
    tcp_err(pcb, error_callback);
    tcp_recv(pcb, receive_callback);
    ip4_addr_t address{};
    IP4_ADDR(&address, pending_request_.ipv4_address[0], pending_request_.ipv4_address[1],
             pending_request_.ipv4_address[2], pending_request_.ipv4_address[3]);
    const err_t result = tcp_connect(pcb, &address, pending_request_.port,
                                     connected_callback);
    if (result != ERR_OK) fail_locked(result == ERR_MEM ? CALC_ERROR_OUT_OF_MEMORY
                                                        : CALC_ERROR_IO);
 }

CalcResult WifiTcpStreamBackend::status(const CalcTcpStreamHandle handle,
                                        CalcTcpStreamStatus& status) {
    cyw43_arch_lwip_begin();
    if (!valid_handle(handle)) {
        cyw43_arch_lwip_end();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const bool was_waiting = waiting_wifi_;
    update_timeout_locked();
    status = {sizeof(CalcTcpStreamStatus), state_, result_, 0U,
              bytes_sent_, bytes_received_};
    cyw43_arch_lwip_end();
    // Foreground diagnostic only: never print from a radio callback or while
    // holding the network lock. Record the wake boundary once, not each poll.
    if (was_waiting && !waiting_wifi_)
        std::printf("tcp_wifi wake=%s elapsed_ms=%llu\n",
            status.state == CALC_TCP_STREAM_FAILED ? "failed" : "ready",
            static_cast<unsigned long long>((time_us_64() - opened_us_) / 1000U));
    return CALC_OK;
}

CalcResult WifiTcpStreamBackend::write(const CalcTcpStreamHandle handle,
                                       const void* data, const std::size_t size,
                                       std::size_t& written) {
    written = 0U;
    if (data == nullptr || size == 0U || size > CALC_TCP_STREAM_MAXIMUM_IO_BYTES)
        return CALC_ERROR_INVALID_ARGUMENT;
    cyw43_arch_lwip_begin();
    if (!valid_handle(handle)) {
        cyw43_arch_lwip_end();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    update_timeout_locked();
    if (state_ == CALC_TCP_STREAM_CONNECTING) {
        cyw43_arch_lwip_end();
        return CALC_ERROR_WOULD_BLOCK;
    }
    if (state_ != CALC_TCP_STREAM_CONNECTED || pcb_ == nullptr) {
        const CalcResult result = result_ == CALC_OK
                                      ? static_cast<CalcResult>(CALC_ERROR_INVALID_STATE)
                                      : result_;
        cyw43_arch_lwip_end();
        return result;
    }
    const std::size_t accepted =
        std::min(size, static_cast<std::size_t>(tcp_sndbuf(pcb_)));
    if (accepted == 0U) {
        cyw43_arch_lwip_end();
        return CALC_ERROR_WOULD_BLOCK;
    }
    const err_t result = tcp_write(pcb_, data, static_cast<u16_t>(accepted),
                                   TCP_WRITE_FLAG_COPY);
    if (result == ERR_OK) {
        written = accepted;
        bytes_sent_ += accepted;
        const err_t output = tcp_output(pcb_);
        if (output != ERR_OK && output != ERR_MEM) fail_locked(CALC_ERROR_IO);
    } else if (result != ERR_MEM) {
        fail_locked(CALC_ERROR_IO);
    }
    const CalcResult final_result = state_ == CALC_TCP_STREAM_FAILED
                                        ? result_ : written != 0U
                                                       ? static_cast<CalcResult>(CALC_OK)
                                                       : static_cast<CalcResult>(CALC_ERROR_WOULD_BLOCK);
    cyw43_arch_lwip_end();
    return final_result;
}

CalcResult WifiTcpStreamBackend::read(const CalcTcpStreamHandle handle,
                                      void* destination, const std::size_t capacity,
                                      std::size_t& received) {
    received = 0U;
    if (destination == nullptr || capacity == 0U ||
        capacity > CALC_TCP_STREAM_MAXIMUM_IO_BYTES)
        return CALC_ERROR_INVALID_ARGUMENT;
    cyw43_arch_lwip_begin();
    if (!valid_handle(handle)) {
        cyw43_arch_lwip_end();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    update_timeout_locked();
    if (receive_size_ != 0U) {
        auto* output = static_cast<std::uint8_t*>(destination);
        received = std::min(capacity, receive_size_);
        const std::size_t first = std::min(received, receive_.size() - receive_head_);
        std::copy_n(receive_.begin() + receive_head_, first, output);
        if (first < received)
            std::copy_n(receive_.begin(), received - first, output + first);
        receive_head_ = (receive_head_ + received) % receive_.size();
        receive_size_ -= received;
        bytes_received_ += received;
        cyw43_arch_lwip_end();
        return CALC_OK;
    }
    CalcResult result = CALC_ERROR_WOULD_BLOCK;
    if (state_ == CALC_TCP_STREAM_PEER_CLOSED) result = CALC_ERROR_IO;
    else if (state_ == CALC_TCP_STREAM_FAILED) result = result_;
    else if (state_ != CALC_TCP_STREAM_CONNECTING &&
             state_ != CALC_TCP_STREAM_CONNECTED)
        result = CALC_ERROR_INVALID_STATE;
    cyw43_arch_lwip_end();
    return result;
}

CalcResult WifiTcpStreamBackend::close(const CalcTcpStreamHandle handle) {
    cyw43_arch_lwip_begin();
    if (!valid_handle(handle)) {
        cyw43_arch_lwip_end();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    reset_locked();
    cyw43_arch_lwip_end();
    return CALC_OK;
}

CalcResult WifiTcpStreamBackend::restore_after_application() {
    const auto dns=resolve_cancel();if(dns!=CALC_OK)return dns;
    cyw43_arch_lwip_begin();
    reset_locked();
    cyw43_arch_lwip_end();
    return CALC_OK;
}

CalcResult WifiTcpStreamBackend::open_callback(
    void* context, const CalcTcpStreamOpenRequest* request,
    CalcTcpStreamHandle* handle) {
    if (context == nullptr || request == nullptr || handle == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<WifiTcpStreamBackend*>(context)->open(*request, *handle);
}

CalcResult WifiTcpStreamBackend::status_callback(
    void* context, const CalcTcpStreamHandle handle, CalcTcpStreamStatus* status) {
    if (context == nullptr || status == nullptr || status->struct_size < sizeof(*status))
        return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<WifiTcpStreamBackend*>(context)->status(handle, *status);
}

CalcResult WifiTcpStreamBackend::write_callback(
    void* context, const CalcTcpStreamHandle handle, const void* data,
    const std::size_t size, std::size_t* written) {
    if (context == nullptr || written == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<WifiTcpStreamBackend*>(context)->write(handle, data, size,
                                                              *written);
}

CalcResult WifiTcpStreamBackend::read_callback(
    void* context, const CalcTcpStreamHandle handle, void* destination,
    const std::size_t capacity, std::size_t* received) {
    if (context == nullptr || received == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<WifiTcpStreamBackend*>(context)->read(handle, destination,
                                                             capacity, *received);
}

CalcResult WifiTcpStreamBackend::close_callback(void* context,
                                                const CalcTcpStreamHandle handle) {
    if (context == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<WifiTcpStreamBackend*>(context)->close(handle);
}

err_t WifiTcpStreamBackend::connected_callback(void* context, tcp_pcb*,
                                               const err_t error) {
    auto& self = *static_cast<WifiTcpStreamBackend*>(context);
    if (error == ERR_OK) {
        self.state_ = CALC_TCP_STREAM_CONNECTED;
        self.result_ = CALC_OK;
    } else {
        self.fail_locked(CALC_ERROR_IO);
        return ERR_ABRT;
    }
    return ERR_OK;
}

err_t WifiTcpStreamBackend::receive_callback(void* context, tcp_pcb* pcb,
                                             pbuf* packet, const err_t error) {
    auto& self = *static_cast<WifiTcpStreamBackend*>(context);
    if (packet == nullptr) {
        self.state_ = CALC_TCP_STREAM_PEER_CLOSED;
        return ERR_OK;
    }
    if (error != ERR_OK) return error;
    if (packet->tot_len > self.receive_free_locked()) return ERR_MEM;
    const std::size_t tail = (self.receive_head_ + self.receive_size_) % self.receive_.size();
    const std::size_t first = std::min<std::size_t>(packet->tot_len,
                                                    self.receive_.size() - tail);
    static_cast<void>(pbuf_copy_partial(packet, self.receive_.data() + tail,
                                        static_cast<u16_t>(first), 0U));
    if (first < packet->tot_len) {
        static_cast<void>(pbuf_copy_partial(
            packet, self.receive_.data(),
            static_cast<u16_t>(packet->tot_len - first), static_cast<u16_t>(first)));
    }
    self.receive_size_ += packet->tot_len;
    tcp_recved(pcb, packet->tot_len);
    pbuf_free(packet);
    return ERR_OK;
}

void WifiTcpStreamBackend::error_callback(void* context, err_t) {
    auto& self = *static_cast<WifiTcpStreamBackend*>(context);
    self.pcb_ = nullptr;
    self.state_ = CALC_TCP_STREAM_FAILED;
    self.result_ = CALC_ERROR_IO;
}

}  // namespace calc::app
