#ifndef CALC_FIRMWARE_APP_WIFI_PRINT_BACKEND_HPP
#define CALC_FIRMWARE_APP_WIFI_PRINT_BACKEND_HPP

#include "app/network_time.hpp"

#include <calc/print_service.hpp>

#include <ff.h>
#include <lwip/tcp.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace calc::app {

// SD-backed spool plus Wi-Fi-only raw TCP transport for the resident print
// service. The W5500 accessory path is deliberately not consulted here.
class WifiPrintBackend final {
public:
    WifiPrintBackend(NetworkTime& network, bool storage_ready);
    ~WifiPrintBackend();

    WifiPrintBackend(const WifiPrintBackend&) = delete;
    WifiPrintBackend& operator=(const WifiPrintBackend&) = delete;

    [[nodiscard]] bool available() const { return storage_ready_; }
    void enable_after_storage_recovery() { storage_ready_ = true; }
    [[nodiscard]] print::ServiceBackend callbacks();
    void reset();

private:
    static CalcResult stage_begin(void* context);
    static CalcResult stage_write(void* context, const std::uint8_t* data,
                                  std::size_t size);
    static CalcResult stage_finish(void* context, std::uint64_t& size);
    static CalcResult stage_read(void* context, std::uint64_t offset, void* destination,
                                 std::size_t capacity, std::size_t& bytes_read);
    static CalcResult stage_discard(void* context);
    static CalcResult transport_open(void* context, const print::Profile& profile);
    static CalcResult transport_status(void* context);
    static CalcResult transport_write(void* context, const void* data, std::size_t size,
                                      std::size_t& bytes_written);
    static CalcResult transport_finish(void* context);
    static CalcResult transport_close(void* context);

    static err_t connected_callback(void* context, tcp_pcb* pcb, err_t error);
    static err_t sent_callback(void* context, tcp_pcb* pcb, u16_t length);
    static err_t receive_callback(void* context, tcp_pcb* pcb, pbuf* packet,
                                  err_t error);
    static void error_callback(void* context, err_t error);

    void abort_transport();
    CalcResult start_transport();
    void clear_transport_state();
    [[nodiscard]] bool transport_timed_out() const;
    [[nodiscard]] bool transport_link_lost();

    NetworkTime& network_;
    NetworkTime::Lease radio_;
    ip4_addr_t pending_address_{};
    std::uint16_t pending_port_{};
    ipp::JobReply reply_{};
    bool ipp_job_{};
    bool waiting_wifi_{};
    bool storage_ready_{};
    FIL stage_file_{};
    bool stage_open_{};
    bool stage_finished_{};
    std::uint32_t connection_generation_{};
    std::atomic<tcp_pcb*> pcb_{};
    std::atomic<bool> connected_{};
    std::atomic<bool> failed_{};
    std::atomic<bool> peer_closed_{};
    std::atomic<std::uint32_t> queued_{};
    std::atomic<std::uint32_t> acknowledged_{};
    std::atomic<std::uint32_t> last_progress_ms_{};
};

}  // namespace calc::app

#endif
