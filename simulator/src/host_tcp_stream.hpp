#ifndef PICOOS_SIM_HOST_TCP_STREAM_HPP
#define PICOOS_SIM_HOST_TCP_STREAM_HPP

#include <calc/api.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>

#include <winsock2.h>

namespace picoos::sim {

class HostTcpStream final {
public:
    HostTcpStream();
    ~HostTcpStream();

    HostTcpStream(const HostTcpStream&) = delete;
    HostTcpStream& operator=(const HostTcpStream&) = delete;

    [[nodiscard]] bool available() const { return winsock_ready_; }
    CalcResult open(const CalcTcpStreamOpenRequest& request, CalcTcpStreamHandle& handle);
    CalcResult open_hostname(const char*, std::uint16_t, std::uint32_t, CalcTcpStreamHandle&);
    CalcResult status(CalcTcpStreamHandle handle, CalcTcpStreamStatus& status);
    CalcResult write(CalcTcpStreamHandle handle, const void* data, std::size_t size,
                     std::size_t& written);
    CalcResult read(CalcTcpStreamHandle handle, void* destination, std::size_t capacity,
                    std::size_t& received);
    CalcResult close(CalcTcpStreamHandle handle);
    void reset();

private:
    using Clock = std::chrono::steady_clock;

    [[nodiscard]] bool valid_handle(CalcTcpStreamHandle handle) const;
    void fail(CalcResult result);
    void close_socket();
    void poll_connection();
    struct Resolver;
    std::unique_ptr<Resolver> resolver_;
    bool retire_resolver();

    bool winsock_ready_{};
    SOCKET socket_{INVALID_SOCKET};
    CalcTcpStreamHandle handle_{};
    CalcTcpStreamHandle next_handle_{};
    std::uint32_t state_{};
    CalcResult result_{CALC_OK};
    std::uint32_t timeout_milliseconds_{};
    std::uint64_t bytes_sent_{};
    std::uint64_t bytes_received_{};
    Clock::time_point opened_at_{};
};

}  // namespace picoos::sim

#endif
