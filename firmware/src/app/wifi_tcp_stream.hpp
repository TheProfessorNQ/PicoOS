#ifndef CALC_FIRMWARE_APP_WIFI_TCP_STREAM_HPP
#define CALC_FIRMWARE_APP_WIFI_TCP_STREAM_HPP

#include "app/network_time.hpp"
#include "app/tcp_stream_provider.hpp"
#include "app/wifi_dns.hpp"
#include <memory>

#include <lwip/pbuf.h>
#include <lwip/tcp.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::app {

class WifiTcpStreamBackend final : public TcpStreamProvider {
public:
    using ReadyCallback = bool (*)(void* context);

    WifiTcpStreamBackend(NetworkTime& network, bool configured);
    WifiTcpStreamBackend(bool configured, void* ready_context,
                         ReadyCallback ready_callback);
    ~WifiTcpStreamBackend() override;

    WifiTcpStreamBackend(const WifiTcpStreamBackend&) = delete;
    WifiTcpStreamBackend& operator=(const WifiTcpStreamBackend&) = delete;

    [[nodiscard]] bool available() const override { return configured_; }
    // Startup recovery only, before any stream is exposed/opened.
    void enable_after_storage_recovery(bool configured) { configured_ = configured; }
    [[nodiscard]] const CalcTcpStreamApi* api() const override {
        return available() ? &api_ : nullptr;
    }
    [[nodiscard]] CalcResult restore_after_application() override;
    void abort_for_standby() override;
    CalcResult resolve_begin(const char*,std::uint32_t,std::uint32_t) override;
    CalcResult resolve_poll(std::uint8_t[4]) override;
    CalcResult resolve_cancel() override;

private:
    static constexpr std::size_t receive_capacity = 4'096U;

    static CalcResult open_callback(void* context,
                                    const CalcTcpStreamOpenRequest* request,
                                    CalcTcpStreamHandle* handle);
    static CalcResult status_callback(void* context, CalcTcpStreamHandle handle,
                                      CalcTcpStreamStatus* status);
    static CalcResult write_callback(void* context, CalcTcpStreamHandle handle,
                                     const void* data, std::size_t size,
                                     std::size_t* written);
    static CalcResult read_callback(void* context, CalcTcpStreamHandle handle,
                                    void* destination, std::size_t capacity,
                                    std::size_t* received);
    static CalcResult close_callback(void* context, CalcTcpStreamHandle handle);

    static err_t connected_callback(void* context, tcp_pcb* pcb, err_t error);
    static err_t receive_callback(void* context, tcp_pcb* pcb, pbuf* packet,
                                  err_t error);
    static void error_callback(void* context, err_t error);

    [[nodiscard]] CalcResult open(const CalcTcpStreamOpenRequest& request,
                                  CalcTcpStreamHandle& handle);
    [[nodiscard]] CalcResult status(CalcTcpStreamHandle handle,
                                    CalcTcpStreamStatus& status);
    [[nodiscard]] CalcResult write(CalcTcpStreamHandle handle, const void* data,
                                   std::size_t size, std::size_t& written);
    [[nodiscard]] CalcResult read(CalcTcpStreamHandle handle, void* destination,
                                  std::size_t capacity, std::size_t& received);
    [[nodiscard]] CalcResult close(CalcTcpStreamHandle handle);
    [[nodiscard]] bool valid_handle(CalcTcpStreamHandle handle) const;
    void update_timeout_locked();
    void start_socket_locked();
    void fail_locked(CalcResult result);
    void close_pcb_locked(bool abort);
    void reset_locked();
    [[nodiscard]] std::size_t receive_free_locked() const;

    void* ready_context_{};
    std::unique_ptr<WifiDns> dns_;
    ReadyCallback ready_callback_{};
    NetworkTime* network_{};
    NetworkTime::Lease radio_;
    CalcTcpStreamOpenRequest pending_request_{};
    bool waiting_wifi_{};
    std::uint32_t connection_generation_{};
    bool configured_{};
    tcp_pcb* pcb_{};
    CalcTcpStreamHandle handle_{};
    CalcTcpStreamHandle next_handle_{};
    std::uint32_t state_{};
    CalcResult result_{CALC_OK};
    std::uint64_t opened_us_{};
    std::uint32_t timeout_ms_{};
    std::uint64_t bytes_sent_{};
    std::uint64_t bytes_received_{};
    std::array<std::uint8_t, receive_capacity> receive_{};
    std::size_t receive_head_{};
    std::size_t receive_size_{};
    CalcTcpStreamApi api_{};
};

}  // namespace calc::app

#endif
