#ifndef PICOOS_SIM_HOST_PRINT_BACKEND_HPP
#define PICOOS_SIM_HOST_PRINT_BACKEND_HPP

#include "host_tcp_stream.hpp"

#include <calc/print_service.hpp>

#include <cstdio>
#include <filesystem>

namespace picoos::sim {

class HostPrintBackend final {
public:
    ~HostPrintBackend();

    // port_override is reserved for isolated loopback tests. Normal simulator
    // use leaves it zero and always uses the profile's fixed port 9100.
    [[nodiscard]] CalcResult begin(const std::filesystem::path& system_data_root,
                                   std::uint16_t port_override = 0U);
    [[nodiscard]] calc::print::ServiceBackend callbacks();
    void reset();

private:
    static CalcResult stage_begin(void*);
    static CalcResult stage_write(void*, const std::uint8_t*, std::size_t);
    static CalcResult stage_finish(void*, std::uint64_t&);
    static CalcResult stage_read(void*, std::uint64_t, void*, std::size_t, std::size_t&);
    static CalcResult stage_discard(void*);
    static CalcResult transport_open(void*, const calc::print::Profile&);
    static CalcResult transport_status(void*);
    static CalcResult transport_write(void*, const void*, std::size_t, std::size_t&);
    static CalcResult transport_finish(void*);
    static CalcResult transport_close(void*);

    std::filesystem::path stage_path_;
    std::FILE* stage_file_{};
    HostTcpStream stream_;
    CalcTcpStreamHandle stream_handle_{CALC_INVALID_TCP_STREAM_HANDLE};
    std::uint16_t port_override_{};
    calc::ipp::JobReply reply_{};
    uint64_t reply_deadline_{};
    bool ipp_job_{};
    bool active_{};
};

}  // namespace picoos::sim

#endif
