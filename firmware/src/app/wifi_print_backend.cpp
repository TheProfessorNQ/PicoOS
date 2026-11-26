#include "app/wifi_print_backend.hpp"

#include <pico/cyw43_arch.h>
#include <pico/stdlib.h>

#include <algorithm>
#include <climits>
#include <limits>

namespace calc::app {
namespace {

constexpr const char* stage_path = "0:/picoos/active-print-job.tmp";
constexpr std::uint32_t connection_timeout_ms = 10'000U;
constexpr std::uint32_t transfer_stall_timeout_ms = 15'000U;
constexpr std::size_t maximum_write_bytes = 1'024U;

std::uint32_t now_ms() {
    return static_cast<std::uint32_t>(time_us_64() / 1'000U);
}

}  // namespace

WifiPrintBackend::WifiPrintBackend(NetworkTime& network, const bool storage_ready)
    : network_(network), storage_ready_(storage_ready) {}

WifiPrintBackend::~WifiPrintBackend() { reset(); }

print::ServiceBackend WifiPrintBackend::callbacks() {
    return {this, stage_begin, stage_write, stage_finish, stage_read, stage_discard,
            transport_open, transport_status, transport_write, transport_finish,
            transport_close};
}

void WifiPrintBackend::reset() {
    static_cast<void>(transport_close(this));
    static_cast<void>(stage_discard(this));
}

CalcResult WifiPrintBackend::stage_begin(void* context) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    if (!self.storage_ready_) return CALC_ERROR_INVALID_STATE;
    static_cast<void>(stage_discard(context));
    const FRESULT directory = f_mkdir("0:/picoos");
    if (directory != FR_OK && directory != FR_EXIST) return CALC_ERROR_IO;
    const FRESULT opened = f_open(&self.stage_file_, stage_path,
                                  FA_READ | FA_WRITE | FA_CREATE_ALWAYS);
    if (opened != FR_OK) return opened == FR_DENIED ? CALC_ERROR_PERMISSION_DENIED
                                                    : CALC_ERROR_IO;
    self.stage_open_ = true;
    self.stage_finished_ = false;
    return CALC_OK;
}

CalcResult WifiPrintBackend::stage_write(void* context, const std::uint8_t* data,
                                         const std::size_t size) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    if (!self.stage_open_ || self.stage_finished_ ||
        (data == nullptr && size != 0U) || size > UINT_MAX)
        return CALC_ERROR_INVALID_STATE;
    if (size == 0U) return CALC_OK;
    UINT written{};
    const FRESULT result = f_write(&self.stage_file_, data, static_cast<UINT>(size), &written);
    if (result == FR_OK && written == size) return CALC_OK;
    return result == FR_DENIED ? CALC_ERROR_NO_SPACE : CALC_ERROR_IO;
}

CalcResult WifiPrintBackend::stage_finish(void* context, std::uint64_t& size) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    size = 0U;
    if (!self.stage_open_ || self.stage_finished_) return CALC_ERROR_INVALID_STATE;
    if (f_sync(&self.stage_file_) != FR_OK) return CALC_ERROR_IO;
    size = static_cast<std::uint64_t>(f_size(&self.stage_file_));
    self.stage_finished_ = true;
    return CALC_OK;
}

CalcResult WifiPrintBackend::stage_read(void* context, const std::uint64_t offset,
                                        void* destination, const std::size_t capacity,
                                        std::size_t& bytes_read) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    bytes_read = 0U;
    if (!self.stage_open_ || !self.stage_finished_ || destination == nullptr ||
        capacity > UINT_MAX || offset > std::numeric_limits<FSIZE_t>::max())
        return CALC_ERROR_INVALID_ARGUMENT;
    if (f_lseek(&self.stage_file_, static_cast<FSIZE_t>(offset)) != FR_OK)
        return CALC_ERROR_IO;
    UINT count{};
    const FRESULT result = f_read(&self.stage_file_, destination,
                                  static_cast<UINT>(capacity), &count);
    bytes_read = count;
    return result == FR_OK ? static_cast<CalcResult>(CALC_OK)
                           : static_cast<CalcResult>(CALC_ERROR_IO);
}

CalcResult WifiPrintBackend::stage_discard(void* context) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    CalcResult result = CALC_OK;
    if (self.stage_open_) {
        if (f_close(&self.stage_file_) != FR_OK) result = CALC_ERROR_IO;
        self.stage_open_ = false;
        self.stage_finished_ = false;
    }
    const FRESULT removed = f_unlink(stage_path);
    if (removed != FR_OK && removed != FR_NO_FILE && removed != FR_NO_PATH)
        result = CALC_ERROR_IO;
    return result;
}

CalcResult WifiPrintBackend::transport_open(void* context,
                                            const print::Profile& profile) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    if (self.pcb_.load(std::memory_order_acquire) != nullptr || self.waiting_wifi_)
        return CALC_ERROR_RESOURCE_BUSY;
    ip4_addr_t address{};
    const auto host = profile.host_text();
    if (host.empty() || host.size() >= profile.host.size()) return CALC_ERROR_INVALID_ARGUMENT;
    if (ip4addr_aton(profile.host.data(), &address) == 0 || profile.port == 0U)
        return CALC_ERROR_NOT_FOUND;

    self.clear_transport_state();
    if(!self.radio_.acquire(self.network_))return CALC_ERROR_INVALID_STATE;
    self.ipp_job_ = print::effective_language(profile) == print::Language::pwg_raster;
    self.reply_ = {};
    self.pending_address_=address;self.pending_port_=self.ipp_job_ ? profile.ipp_port : profile.port;self.waiting_wifi_=true;
    self.last_progress_ms_.store(now_ms(),std::memory_order_release);
    if(self.network_.wifi_ready())return self.start_transport();
    return CALC_OK;
}

CalcResult WifiPrintBackend::start_transport(){
    waiting_wifi_=false;
    connection_generation_ = network_.disconnect_count();
    cyw43_arch_lwip_begin();
    tcp_pcb* pcb = tcp_new_ip_type(IPADDR_TYPE_V4);
    pcb_.store(pcb, std::memory_order_release);
    err_t connection = ERR_MEM;
    if (pcb != nullptr) {
        tcp_arg(pcb, this);
        tcp_err(pcb, error_callback);
        tcp_recv(pcb, receive_callback);
        tcp_sent(pcb, sent_callback);
        connection = tcp_connect(pcb, &pending_address_, pending_port_, connected_callback);
    }
    cyw43_arch_lwip_end();
    if (pcb == nullptr){radio_.reset();return CALC_ERROR_OUT_OF_MEMORY;}
    if (connection != ERR_OK) {
        abort_transport();
        return CALC_ERROR_IO;
    }
    last_progress_ms_.store(now_ms(), std::memory_order_release);
    return CALC_OK;
}

CalcResult WifiPrintBackend::transport_status(void* context) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    if(self.waiting_wifi_){
        if(self.transport_timed_out()){self.abort_transport();return CALC_ERROR_TIMEOUT;}
        if(!self.network_.available()){self.abort_transport();return CALC_ERROR_INVALID_STATE;}
        if(!self.network_.wifi_ready())return CALC_ERROR_WOULD_BLOCK;
        const auto result=self.start_transport();if(result!=CALC_OK)return result;
    }
    if (self.failed_.load(std::memory_order_acquire)) return CALC_ERROR_IO;
    if (self.transport_link_lost()) return CALC_ERROR_IO;
    if (self.connected_.load(std::memory_order_acquire)) return CALC_OK;
    if (self.pcb_.load(std::memory_order_acquire) == nullptr)
        return CALC_ERROR_INVALID_STATE;
    if (self.transport_timed_out()) {
        self.abort_transport();
        return CALC_ERROR_TIMEOUT;
    }
    return CALC_ERROR_WOULD_BLOCK;
}

CalcResult WifiPrintBackend::transport_write(void* context, const void* data,
                                             const std::size_t size,
                                             std::size_t& bytes_written) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    bytes_written = 0U;
    if (data == nullptr || size == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    if (self.transport_link_lost()) return CALC_ERROR_IO;
    if (!self.connected_.load(std::memory_order_acquire))
        return self.failed_.load(std::memory_order_acquire) ? CALC_ERROR_IO
                                                           : CALC_ERROR_WOULD_BLOCK;
    if (self.failed_.load(std::memory_order_acquire) ||
        self.peer_closed_.load(std::memory_order_acquire))
        return CALC_ERROR_IO;

    cyw43_arch_lwip_begin();
    tcp_pcb* pcb = self.pcb_.load(std::memory_order_acquire);
    if (pcb != nullptr) {
        const std::size_t accepted = std::min<std::size_t>(
            {size, maximum_write_bytes, static_cast<std::size_t>(tcp_sndbuf(pcb))});
        if (accepted != 0U) {
            const err_t result = tcp_write(pcb, data, static_cast<u16_t>(accepted),
                                           TCP_WRITE_FLAG_COPY);
            if (result == ERR_OK) {
                bytes_written = accepted;
                self.queued_.fetch_add(static_cast<std::uint32_t>(accepted),
                                       std::memory_order_release);
                self.last_progress_ms_.store(now_ms(), std::memory_order_release);
                const err_t output = tcp_output(pcb);
                if (output != ERR_OK && output != ERR_MEM)
                    self.failed_.store(true, std::memory_order_release);
            } else if (result != ERR_MEM) {
                self.failed_.store(true, std::memory_order_release);
            }
        }
    }
    cyw43_arch_lwip_end();
    if (self.failed_.load(std::memory_order_acquire)) return CALC_ERROR_IO;
    if (bytes_written != 0U) return CALC_OK;
    if (self.transport_timed_out()) return CALC_ERROR_TIMEOUT;
    return CALC_ERROR_WOULD_BLOCK;
}

CalcResult WifiPrintBackend::transport_finish(void* context) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    const std::uint32_t queued = self.queued_.load(std::memory_order_acquire);
    if (self.acknowledged_.load(std::memory_order_acquire) == queued) {
        if (!self.ipp_job_) return CALC_OK;
        cyw43_arch_lwip_begin();
        const auto result = self.reply_.result();
        cyw43_arch_lwip_end();
        if (result != CALC_ERROR_WOULD_BLOCK) return result;
    }
    if (self.transport_link_lost()) return CALC_ERROR_IO;
    if (self.failed_.load(std::memory_order_acquire) ||
        self.peer_closed_.load(std::memory_order_acquire))
        return CALC_ERROR_IO;
    if (self.transport_timed_out()) return CALC_ERROR_TIMEOUT;
    return CALC_ERROR_WOULD_BLOCK;
}

CalcResult WifiPrintBackend::transport_close(void* context) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    cyw43_arch_lwip_begin();
    tcp_pcb* pcb = self.pcb_.exchange(nullptr, std::memory_order_acq_rel);
    CalcResult result = CALC_OK;
    if (pcb != nullptr) {
        tcp_arg(pcb, nullptr);
        tcp_err(pcb, nullptr);
        tcp_recv(pcb, nullptr);
        tcp_sent(pcb, nullptr);
        const bool drained = self.acknowledged_.load(std::memory_order_acquire) ==
                             self.queued_.load(std::memory_order_acquire);
        if (!drained || tcp_close(pcb) != ERR_OK) {
            tcp_abort(pcb);
            if (drained) result = CALC_ERROR_IO;
        }
    }
    cyw43_arch_lwip_end();
    self.connected_.store(false, std::memory_order_release);self.waiting_wifi_=false;self.radio_.reset();
    return result;
}

err_t WifiPrintBackend::connected_callback(void* context, tcp_pcb*, const err_t error) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    if (error == ERR_OK) {
        self.connected_.store(true, std::memory_order_release);
        self.last_progress_ms_.store(now_ms(), std::memory_order_release);
    } else {
        self.failed_.store(true, std::memory_order_release);
    }
    return ERR_OK;
}

err_t WifiPrintBackend::sent_callback(void* context, tcp_pcb*, const u16_t length) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    self.acknowledged_.fetch_add(length, std::memory_order_release);
    self.last_progress_ms_.store(now_ms(), std::memory_order_release);
    return ERR_OK;
}

err_t WifiPrintBackend::receive_callback(void* context, tcp_pcb* pcb, pbuf* packet,
                                         const err_t error) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    if (packet == nullptr) {
        self.peer_closed_.store(true, std::memory_order_release);
        return ERR_OK;
    }
    if (error == ERR_OK) {
        if (self.ipp_job_) {
            for (auto* part = packet; part; part = part->next)
                self.reply_.feed({static_cast<const uint8_t*>(part->payload), part->len});
        }
        tcp_recved(pcb, packet->tot_len);
    }
    pbuf_free(packet);
    return ERR_OK;
}

void WifiPrintBackend::error_callback(void* context, err_t) {
    auto& self = *static_cast<WifiPrintBackend*>(context);
    self.pcb_.store(nullptr, std::memory_order_release);
    self.failed_.store(true, std::memory_order_release);
    self.connected_.store(false, std::memory_order_release);
}

void WifiPrintBackend::abort_transport() {
    waiting_wifi_=false;
    cyw43_arch_lwip_begin();
    tcp_pcb* pcb = pcb_.exchange(nullptr, std::memory_order_acq_rel);
    if (pcb != nullptr) {
        tcp_arg(pcb, nullptr);
        tcp_err(pcb, nullptr);
        tcp_recv(pcb, nullptr);
        tcp_sent(pcb, nullptr);
        tcp_abort(pcb);
    }
    cyw43_arch_lwip_end();
    connected_.store(false, std::memory_order_release);radio_.reset();
}

void WifiPrintBackend::clear_transport_state() {
    connected_.store(false, std::memory_order_release);
    failed_.store(false, std::memory_order_release);
    peer_closed_.store(false, std::memory_order_release);
    queued_.store(0U, std::memory_order_release);
    acknowledged_.store(0U, std::memory_order_release);
    last_progress_ms_.store(now_ms(), std::memory_order_release);
}

bool WifiPrintBackend::transport_timed_out() const {
    const std::uint32_t elapsed = now_ms() - last_progress_ms_.load(std::memory_order_acquire);
    return elapsed > (connected_.load(std::memory_order_acquire)
                          ? transfer_stall_timeout_ms : connection_timeout_ms);
}

bool WifiPrintBackend::transport_link_lost() {
    if (pcb_.load(std::memory_order_acquire) == nullptr) return false;
    if (network_.wifi_ready() && network_.disconnect_count() == connection_generation_)
        return false;
    abort_transport();
    failed_.store(true, std::memory_order_release);
    return true;
}

}  // namespace calc::app
