#include "host_print_backend.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <io.h>
#include <limits>
#include <string>
#include <system_error>

#include <ws2tcpip.h>

namespace picoos::sim {

HostPrintBackend::~HostPrintBackend() { reset(); }

CalcResult HostPrintBackend::begin(const std::filesystem::path& system_data_root,
                                   const std::uint16_t port_override) {
    reset();
    std::error_code error;
    std::filesystem::create_directories(system_data_root, error);
    if (error) return error == std::errc::permission_denied ? CALC_ERROR_PERMISSION_DENIED
                                                            : CALC_ERROR_IO;
    const std::filesystem::path canonical =
        std::filesystem::weakly_canonical(system_data_root, error);
    if (error) return CALC_ERROR_IO;
    stage_path_ = canonical / "active-print-job.tmp";
    port_override_ = port_override;
    active_ = stream_.available();
    return active_ ? CALC_OK : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
}

calc::print::ServiceBackend HostPrintBackend::callbacks() {
    return {this, stage_begin, stage_write, stage_finish, stage_read, stage_discard,
            transport_open, transport_status, transport_write, transport_finish,
            transport_close};
}

void HostPrintBackend::reset() {
    static_cast<void>(transport_close(this));
    static_cast<void>(stage_discard(this));
    stage_path_.clear();
    port_override_ = 0U;
    active_ = false;
}

CalcResult HostPrintBackend::stage_begin(void* context) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    if (!self.active_ || self.stage_path_.empty()) return CALC_ERROR_INVALID_STATE;
    static_cast<void>(stage_discard(context));
    if (_wfopen_s(&self.stage_file_, self.stage_path_.c_str(), L"w+b") != 0 ||
        self.stage_file_ == nullptr)
        return errno == EACCES ? CALC_ERROR_PERMISSION_DENIED : CALC_ERROR_IO;
    return CALC_OK;
}

CalcResult HostPrintBackend::stage_write(void* context, const std::uint8_t* data,
                                         const std::size_t size) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    if (self.stage_file_ == nullptr || (data == nullptr && size != 0U))
        return CALC_ERROR_INVALID_STATE;
    return size == 0U || std::fwrite(data, 1U, size, self.stage_file_) == size
        ? CALC_OK : errno == ENOSPC ? CALC_ERROR_NO_SPACE : CALC_ERROR_IO;
}

CalcResult HostPrintBackend::stage_finish(void* context, std::uint64_t& size) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    size = 0U;
    if (self.stage_file_ == nullptr) return CALC_ERROR_INVALID_STATE;
    if (std::fflush(self.stage_file_) != 0 || _commit(_fileno(self.stage_file_)) != 0)
        return CALC_ERROR_IO;
    const auto position = _ftelli64(self.stage_file_);
    if (position < 0) return CALC_ERROR_IO;
    size = static_cast<std::uint64_t>(position);
    return CALC_OK;
}

CalcResult HostPrintBackend::stage_read(void* context, const std::uint64_t offset,
                                        void* destination, const std::size_t capacity,
                                        std::size_t& bytes_read) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    bytes_read = 0U;
    if (self.stage_file_ == nullptr || destination == nullptr ||
        offset > static_cast<std::uint64_t>(std::numeric_limits<__int64>::max()))
        return CALC_ERROR_INVALID_ARGUMENT;
    if (_fseeki64(self.stage_file_, static_cast<__int64>(offset), SEEK_SET) != 0)
        return CALC_ERROR_IO;
    bytes_read = std::fread(destination, 1U, capacity, self.stage_file_);
    return std::ferror(self.stage_file_) == 0 ? CALC_OK : CALC_ERROR_IO;
}

CalcResult HostPrintBackend::stage_discard(void* context) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    CalcResult result = CALC_OK;
    if (self.stage_file_ != nullptr) {
        if (std::fclose(self.stage_file_) != 0) result = CALC_ERROR_IO;
        self.stage_file_ = nullptr;
    }
    if (!self.stage_path_.empty()) {
        std::error_code error;
        static_cast<void>(std::filesystem::remove(self.stage_path_, error));
        if (error && error != std::errc::no_such_file_or_directory) result = CALC_ERROR_IO;
    }
    return result;
}

CalcResult HostPrintBackend::transport_open(void* context,
                                            const calc::print::Profile& profile) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    if (!self.active_ || self.stream_handle_ != CALC_INVALID_TCP_STREAM_HANDLE)
        return CALC_ERROR_RESOURCE_BUSY;
    const std::string host(profile.host_text());
    if (host.empty()) return CALC_ERROR_INVALID_ARGUMENT;

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* addresses{};
    if (getaddrinfo(host.c_str(), nullptr, &hints, &addresses) != 0 || addresses == nullptr)
        return CALC_ERROR_NOT_FOUND;
    const auto* address = reinterpret_cast<const sockaddr_in*>(addresses->ai_addr);
    const std::uint32_t ipv4 = ntohl(address->sin_addr.s_addr);
    CalcTcpStreamOpenRequest request{};
    request.struct_size = sizeof(request);
    request.ipv4_address[0] = static_cast<std::uint8_t>(ipv4 >> 24U);
    request.ipv4_address[1] = static_cast<std::uint8_t>(ipv4 >> 16U);
    request.ipv4_address[2] = static_cast<std::uint8_t>(ipv4 >> 8U);
    request.ipv4_address[3] = static_cast<std::uint8_t>(ipv4);
    self.ipp_job_ = calc::print::effective_language(profile) == calc::print::Language::pwg_raster;
    self.reply_ = {};
    self.reply_deadline_ = 0;
    request.port = self.port_override_ ? self.port_override_ : (self.ipp_job_ ? profile.ipp_port : profile.port);
    request.timeout_milliseconds = 5'000U;
    freeaddrinfo(addresses);
    return self.stream_.open(request, self.stream_handle_);
}

CalcResult HostPrintBackend::transport_status(void* context) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    if (self.stream_handle_ == CALC_INVALID_TCP_STREAM_HANDLE)
        return CALC_ERROR_INVALID_STATE;
    CalcTcpStreamStatus status{};
    status.struct_size = sizeof(status);
    const CalcResult result = self.stream_.status(self.stream_handle_, status);
    if (result != CALC_OK) return result;
    if (status.state == CALC_TCP_STREAM_CONNECTING) return CALC_ERROR_WOULD_BLOCK;
    if (status.state == CALC_TCP_STREAM_CONNECTED) return CALC_OK;
    return status.result != CALC_OK ? status.result : static_cast<CalcResult>(CALC_ERROR_IO);
}

CalcResult HostPrintBackend::transport_write(void* context, const void* data,
                                             const std::size_t size,
                                             std::size_t& bytes_written) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    const std::size_t bounded =
        std::min<std::size_t>(size, CALC_TCP_STREAM_MAXIMUM_IO_BYTES);
    return self.stream_.write(self.stream_handle_, data, bounded, bytes_written);
}

CalcResult HostPrintBackend::transport_finish(void* context) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    if (self.ipp_job_) {
        if (!self.reply_deadline_) self.reply_deadline_ = GetTickCount64() + 15000;
        if (GetTickCount64() >= self.reply_deadline_) return CALC_ERROR_TIMEOUT;
        std::array<uint8_t, 512> data{};
        size_t received{};
        const auto result = self.stream_.read(self.stream_handle_,data.data(),data.size(),received);
        if (result != CALC_OK) return result;
        if (!received) return CALC_ERROR_IO;
        self.reply_.feed({data.data(),received});
        return self.reply_.result();
    }
    return self.stream_handle_ == CALC_INVALID_TCP_STREAM_HANDLE
        ? static_cast<CalcResult>(CALC_ERROR_INVALID_STATE) : CALC_OK;
}

CalcResult HostPrintBackend::transport_close(void* context) {
    auto& self = *static_cast<HostPrintBackend*>(context);
    if (self.stream_handle_ == CALC_INVALID_TCP_STREAM_HANDLE) return CALC_OK;
    const CalcResult result = self.stream_.close(self.stream_handle_);
    self.stream_handle_ = CALC_INVALID_TCP_STREAM_HANDLE;
    return result;
}

}  // namespace picoos::sim
