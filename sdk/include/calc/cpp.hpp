#ifndef CALC_CPP_HPP
#define CALC_CPP_HPP

#include <calc/api.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace calc::sdk {

[[nodiscard]] inline bool compatible(const CalcApi* api,
                                     const CalcCapability capabilities = CALC_CAPABILITY_CORE,
                                     const std::uint32_t required_minor = CALC_ABI_VERSION_MINOR) {
    std::size_t required_size =
        offsetof(CalcApi, capabilities) + sizeof(((CalcApi*)nullptr)->capabilities);
    if ((capabilities & CALC_CAPABILITY_SHARED_FILES) != 0U) {
        required_size = offsetof(CalcApi, shared_files) + sizeof(((CalcApi*)nullptr)->shared_files);
    }
    if ((capabilities & CALC_CAPABILITY_EXTERNAL_MEMORY) != 0U) {
        required_size = offsetof(CalcApi, memory) + sizeof(((CalcApi*)nullptr)->memory);
    }
    // network precedes capabilities in the base table; it must not lower the
    // size required for a later optional pointer requested in the same mask.
    if ((capabilities & CALC_CAPABILITY_ACCESSORY_IO) != 0U) {
        required_size =
            offsetof(CalcApi, accessory_io) + sizeof(((CalcApi*)nullptr)->accessory_io);
    }
    if ((capabilities & CALC_CAPABILITY_INFRARED) != 0U) {
        required_size = offsetof(CalcApi, infrared) + sizeof(((CalcApi*)nullptr)->infrared);
    }
    if ((capabilities & CALC_CAPABILITY_TCP_STREAM) != 0U) {
        required_size = offsetof(CalcApi, tcp_stream) + sizeof(((CalcApi*)nullptr)->tcp_stream);
    }
    if ((capabilities & CALC_CAPABILITY_DOCUMENT) != 0U) {
        required_size = offsetof(CalcApi, document) + sizeof(((CalcApi*)nullptr)->document);
    }
    if ((capabilities & CALC_CAPABILITY_PRINT) != 0U) {
        required_size = offsetof(CalcApi, print) + sizeof(((CalcApi*)nullptr)->print);
    }
    if ((capabilities & CALC_CAPABILITY_RESOURCES) != 0U) {
        required_size = offsetof(CalcApi, resources) + sizeof(((CalcApi*)nullptr)->resources);
    }
    if ((capabilities & CALC_CAPABILITY_NETWORK_IMPORT) != 0U) {
        required_size = offsetof(CalcApi, network_import) +
                        sizeof(((CalcApi*)nullptr)->network_import);
    }
    if ((capabilities & CALC_CAPABILITY_SECURE_RANDOM) != 0U) {
        required_size = offsetof(CalcApi, secure_random) +
                        sizeof(((CalcApi*)nullptr)->secure_random);
    }
    if ((capabilities & CALC_CAPABILITY_BUFFERED_MEMORY) != 0U) {
        required_size = offsetof(CalcApi, buffered_memory) + sizeof(((CalcApi*)nullptr)->buffered_memory);
    }
    if ((capabilities & CALC_CAPABILITY_UDP) != 0U)
        required_size = offsetof(CalcApi, udp) + sizeof(((CalcApi*)nullptr)->udp);
    if ((capabilities & CALC_CAPABILITY_KEYBOARD_OUTPUT) != 0U)
        required_size = offsetof(CalcApi, keyboard_output) + sizeof(((CalcApi*)nullptr)->keyboard_output);
    const std::uint32_t required_version =
        (CALC_ABI_VERSION_MAJOR << 16U) | (required_minor & 0xffffU);
    return api != nullptr && api->struct_size >= required_size &&
           calc_abi_is_compatible(required_version, api->abi_version) != 0 &&
           calc_api_has_capability(api, capabilities) != 0;
}

class Resources final {
public:
    explicit Resources(const CalcApi* api)
        : service_(calc_resources_is_available(api) != 0 ? api->resources : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult open(const std::string_view name, CalcResourceHandle& handle) const {
        handle = CALC_INVALID_RESOURCE_HANDLE;
        return valid() ? service_->open(service_->context, name.data(), name.size(), &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult size(const CalcResourceHandle handle, std::uint64_t& bytes) const {
        bytes = 0U;
        return valid() ? service_->size(service_->context, handle, &bytes)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult read_at(const CalcResourceHandle handle, const std::uint64_t offset,
                       const std::span<std::uint8_t> destination,
                       std::size_t& bytes_read) const {
        bytes_read = 0U;
        return valid() ? service_->read_at(service_->context, handle, offset,
                                            destination.data(), destination.size(), &bytes_read)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult close(const CalcResourceHandle handle) const {
        return valid() ? service_->close(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

private:
    const CalcResourcesApi* service_{};
};

class Canvas final {
public:
    explicit Canvas(const CalcDisplayApi* display) : display_(display) {}

    [[nodiscard]] bool valid() const {
        return display_ != nullptr && display_->struct_size >= CALC_DISPLAY_API_V0_1_SIZE &&
               display_->clear != nullptr && display_->fill_rectangle != nullptr &&
               display_->draw_text != nullptr && display_->present != nullptr;
    }

    [[nodiscard]] std::uint32_t width() const { return valid() ? display_->width : 0U; }
    [[nodiscard]] std::uint32_t height() const { return valid() ? display_->height : 0U; }

    CalcResult clear(const CalcColor color) const {
        return valid() ? display_->clear(display_->context, color)
                       : static_cast<CalcResult>(CALC_ERROR_INCOMPATIBLE_ABI);
    }

    CalcResult rectangle(const std::int32_t x, const std::int32_t y,
                         const std::uint32_t width, const std::uint32_t height,
                         const CalcColor color) const {
        return valid() ? display_->fill_rectangle(display_->context, x, y, width, height, color)
                       : static_cast<CalcResult>(CALC_ERROR_INCOMPATIBLE_ABI);
    }

    CalcResult text(const std::int32_t x, const std::int32_t y,
                    const std::string_view value, const CalcColor color,
                    const std::uint32_t scale = 1U) const {
        return valid() ? display_->draw_text(display_->context, x, y, value.data(), value.size(),
                                             color, scale)
                       : static_cast<CalcResult>(CALC_ERROR_INCOMPATIBLE_ABI);
    }

    CalcResult present() const {
        return valid() ? display_->present(display_->context)
                       : static_cast<CalcResult>(CALC_ERROR_INCOMPATIBLE_ABI);
    }

    CalcResult indexed4(const std::int32_t x, const std::int32_t y,
                        const std::uint32_t width, const std::uint32_t height,
                        const std::span<const CalcColor> palette,
                        const std::span<const std::uint8_t> packed_pixels,
                        const std::int32_t transparent_index = -1) const {
        if (display_ == nullptr || display_->struct_size < CALC_DISPLAY_API_V0_6_SIZE ||
            display_->draw_indexed4 == nullptr)
            return static_cast<CalcResult>(CALC_ERROR_INCOMPATIBLE_ABI);
        return display_->draw_indexed4(display_->context, x, y, width, height,
                                       palette.data(), palette.size(), packed_pixels.data(),
                                       packed_pixels.size(), transparent_index);
    }

private:
    const CalcDisplayApi* display_{};
};

class NetworkExport final {
public:
    explicit NetworkExport(const CalcApi* api)
        : service_(calc_network_export_is_available(api) != 0 ? api->network : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult request(const std::string_view local_path,
                       const std::string_view proposed_filename,
                       CalcNetworkExportHandle& handle) const {
        handle = CALC_INVALID_NETWORK_EXPORT_HANDLE;
        return valid() ? service_->request(service_->context, local_path.data(), local_path.size(),
                                           proposed_filename.data(), proposed_filename.size(),
                                           &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult status(const CalcNetworkExportHandle handle,
                      CalcNetworkExportStatus& status) const {
        status = {};
        status.struct_size = static_cast<std::uint32_t>(sizeof(status));
        return valid() ? service_->status(service_->context, handle, &status)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult cancel(const CalcNetworkExportHandle handle) const {
        return valid() ? service_->cancel(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult release(const CalcNetworkExportHandle handle) const {
        return valid() ? service_->release(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

private:
    const CalcNetworkExportApi* service_{};
};

class NetworkImport final {
public:
    explicit NetworkImport(const CalcApi* api)
        : service_(calc_network_import_is_available(api) != 0
                       ? api->network_import : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult request(const std::string_view local_directory,
                       CalcNetworkImportHandle& handle) const {
        handle = CALC_INVALID_NETWORK_IMPORT_HANDLE;
        return valid() ? service_->request(service_->context, local_directory.data(),
                                           local_directory.size(), &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult status(const CalcNetworkImportHandle handle,
                      CalcNetworkImportStatus& status) const {
        status = {};
        status.struct_size = static_cast<std::uint32_t>(sizeof(status));
        return valid() ? service_->status(service_->context, handle, &status)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult cancel(const CalcNetworkImportHandle handle) const {
        return valid() ? service_->cancel(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult release(const CalcNetworkImportHandle handle) const {
        return valid() ? service_->release(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

private:
    const CalcNetworkImportApi* service_{};
};

class AccessoryIo final {
public:
    explicit AccessoryIo(const CalcApi* api)
        : service_(calc_accessory_io_is_available(api) != 0 ? api->accessory_io : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult endpoint_count(std::uint32_t& count) const {
        count = 0U;
        return valid() ? service_->endpoint_count(service_->context, &count)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult describe(const std::uint32_t index,
                        CalcAccessoryEndpointDescriptor& descriptor) const {
        descriptor = {};
        descriptor.struct_size = sizeof(descriptor);
        return valid() ? service_->describe_endpoint(service_->context, index, &descriptor)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult acquire(const CalcAccessoryEndpointId endpoint,
                       const CalcAccessoryOperation operation,
                       CalcAccessoryLease& lease) const {
        lease = CALC_INVALID_ACCESSORY_LEASE;
        return valid() ? service_->acquire(service_->context, endpoint, operation, &lease)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult release_lease(const CalcAccessoryLease lease) const {
        return valid() ? service_->release_lease(service_->context, lease)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult request(const CalcAccessoryLease lease,
                       const CalcAccessoryJobRequest& request,
                       CalcAccessoryJobHandle& handle) const {
        handle = CALC_INVALID_ACCESSORY_JOB_HANDLE;
        return valid() ? service_->request(service_->context, lease, &request, &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult status(const CalcAccessoryJobHandle handle,
                      CalcAccessoryJobStatus& status) const {
        status = {};
        status.struct_size = sizeof(status);
        return valid() ? service_->status(service_->context, handle, &status)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult read_result(const CalcAccessoryJobHandle handle, void* destination,
                           const std::size_t capacity, std::size_t& size) const {
        size = 0U;
        return valid() ? service_->read_result(service_->context, handle, destination,
                                               capacity, &size)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult cancel(const CalcAccessoryJobHandle handle) const {
        return valid() ? service_->cancel(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult release_job(const CalcAccessoryJobHandle handle) const {
        return valid() ? service_->release_job(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    [[nodiscard]] bool buses_available() const {
        return service_ != nullptr && service_->struct_size >= CALC_ACCESSORY_IO_API_V0_18_SIZE &&
               service_->query_i2c_limits != nullptr && service_->i2c_transfer != nullptr &&
               service_->query_spi_limits != nullptr && service_->spi_transfer != nullptr;
    }

    CalcResult i2c_limits(const CalcAccessoryEndpointId endpoint,
                          CalcAccessoryI2cLimits& limits) const {
        limits = {};
        limits.struct_size = sizeof(limits);
        return buses_available() ? service_->query_i2c_limits(service_->context, endpoint, &limits)
                                 : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult i2c_transfer(const CalcAccessoryLease lease,
                            const CalcAccessoryI2cTransfer& transfer) const {
        return buses_available() ? service_->i2c_transfer(service_->context, lease, &transfer)
                                 : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult spi_limits(const CalcAccessoryEndpointId endpoint,
                          CalcAccessorySpiLimits& limits) const {
        limits = {};
        limits.struct_size = sizeof(limits);
        return buses_available() ? service_->query_spi_limits(service_->context, endpoint, &limits)
                                 : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult spi_transfer(const CalcAccessoryLease lease,
                            const CalcAccessorySpiTransfer& transfer) const {
        return buses_available() ? service_->spi_transfer(service_->context, lease, &transfer)
                                 : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    bool gpio_available() const {
        return valid() && service_->struct_size >= sizeof(CalcAccessoryIoApi) &&
            service_->gpio_configure && service_->gpio_read && service_->gpio_write;
    }
    CalcResult gpio_configure(CalcAccessoryLease lease, const CalcGpioConfiguration& config) const {
        return gpio_available()?service_->gpio_configure(service_->context,lease,&config):static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }
    CalcResult gpio_read(CalcAccessoryLease lease, std::uint32_t& value) const {
        value=0;
        return gpio_available()?service_->gpio_read(service_->context,lease,&value):static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }
    CalcResult gpio_write(CalcAccessoryLease lease, std::uint32_t value) const {
        return gpio_available()?service_->gpio_write(service_->context,lease,value):static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

private:
    const CalcAccessoryIoApi* service_{};
};

class Infrared final {
public:
    explicit Infrared(const CalcApi* api)
        : service_(calc_infrared_is_available(api) != 0 ? api->infrared : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult limits(CalcInfraredLimits& limits) const {
        limits = {};
        limits.struct_size = sizeof(limits);
        return valid() ? service_->query_limits(service_->context, &limits)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult transmit(const CalcInfraredTransmitRequest& request,
                        CalcInfraredHandle& handle) const {
        handle = CALC_INVALID_INFRARED_HANDLE;
        return valid() ? service_->request_transmit(service_->context, &request, &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult capture(const CalcInfraredCaptureRequest& request,
                       CalcInfraredHandle& handle) const {
        handle = CALC_INVALID_INFRARED_HANDLE;
        return valid() ? service_->request_capture(service_->context, &request, &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult status(const CalcInfraredHandle handle, CalcInfraredStatus& status) const {
        status = {};
        status.struct_size = sizeof(status);
        return valid() ? service_->status(service_->context, handle, &status)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult read_capture(const CalcInfraredHandle handle,
                            std::span<std::uint32_t> durations,
                            std::size_t& count) const {
        count = 0U;
        return valid() ? service_->read_capture(service_->context, handle, durations.data(),
                                                durations.size(), &count)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult cancel(const CalcInfraredHandle handle) const {
        return valid() ? service_->cancel(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult release(const CalcInfraredHandle handle) const {
        return valid() ? service_->release(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

private:
    const CalcInfraredApi* service_{};
};

class TcpStream final {
public:
    explicit TcpStream(const CalcApi* api)
        : service_(calc_tcp_stream_is_available(api) != 0 ? api->tcp_stream : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult open_hostname(const char* name, std::uint16_t port,
                             std::uint32_t timeout, CalcTcpStreamHandle& handle) const {
        handle = CALC_INVALID_TCP_STREAM_HANDLE;
        return valid() && service_->struct_size >= sizeof(CalcTcpStreamApi) && service_->open_hostname
            ? service_->open_hostname(service_->context, name, port, timeout, &handle)
            : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult open(const CalcTcpStreamOpenRequest& request,
                    CalcTcpStreamHandle& handle) const {
        handle = CALC_INVALID_TCP_STREAM_HANDLE;
        return valid() ? service_->open(service_->context, &request, &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult status(const CalcTcpStreamHandle handle,
                      CalcTcpStreamStatus& status) const {
        status = {};
        status.struct_size = sizeof(status);
        return valid() ? service_->status(service_->context, handle, &status)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult write(const CalcTcpStreamHandle handle,
                     const std::span<const std::uint8_t> data,
                     std::size_t& written) const {
        written = 0U;
        return valid() ? service_->write(service_->context, handle, data.data(),
                                         data.size(), &written)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult read(const CalcTcpStreamHandle handle,
                    const std::span<std::uint8_t> destination,
                    std::size_t& received) const {
        received = 0U;
        return valid() ? service_->read(service_->context, handle, destination.data(),
                                        destination.size(), &received)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult close(const CalcTcpStreamHandle handle) const {
        return valid() ? service_->close(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

private:
    const CalcTcpStreamApi* service_{};
};

class BufferedMemory final {
public:
    explicit BufferedMemory(const CalcApi* api)
        : service_(calc_buffered_memory_is_available(api) ? api->buffered_memory : nullptr) {}
    bool valid() const { return service_ != nullptr; }
    CalcResult query(CalcBufferedMemoryInfo& info) const {
        info = {sizeof(info), CALC_BUFFERED_MEMORY_UNAVAILABLE, 0, 0, 0, 0};
        if (!valid()) return CALC_ERROR_UNSUPPORTED;
        return service_->query(service_->context, &info);
    }
    CalcResult acquire(std::uint32_t minimum, std::uint32_t preferred,
                       CalcBufferedMemoryAllocation& allocation) const {
        allocation = {sizeof(allocation), 0, 0, 0, 0};
        if (!valid()) return CALC_ERROR_UNSUPPORTED;
        return service_->acquire(service_->context, minimum, preferred, &allocation);
    }
    CalcResult read(CalcBufferedMemoryHandle handle, std::uint32_t offset,
                    std::span<std::uint8_t> destination) const {
        if (!valid()) return CALC_ERROR_UNSUPPORTED;
        if (destination.empty() || destination.size() > CALC_BUFFERED_MEMORY_MAXIMUM_TRANSFER)
            return CALC_ERROR_INVALID_ARGUMENT;
        return service_->read(service_->context, handle, offset, destination.data(),
                              static_cast<std::uint32_t>(destination.size()));
    }
    CalcResult write(CalcBufferedMemoryHandle handle, std::uint32_t offset,
                     std::span<const std::uint8_t> source) const {
        if (!valid()) return CALC_ERROR_UNSUPPORTED;
        if (source.empty() || source.size() > CALC_BUFFERED_MEMORY_MAXIMUM_TRANSFER)
            return CALC_ERROR_INVALID_ARGUMENT;
        return service_->write(service_->context, handle, offset, source.data(),
                               static_cast<std::uint32_t>(source.size()));
    }
    CalcResult release(CalcBufferedMemoryHandle handle) const {
        if (!valid()) return CALC_ERROR_UNSUPPORTED;
        return service_->release(service_->context, handle);
    }
private:
    const CalcBufferedMemoryApi* service_{};
};

class SecureRandom final {
public:
    explicit SecureRandom(const CalcApi* api)
        : service_(calc_secure_random_is_available(api) != 0
                       ? api->secure_random : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult fill(const std::span<std::uint8_t> destination) const {
        if (!valid()) return static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
        if (destination.empty() || destination.size() > CALC_SECURE_RANDOM_MAXIMUM_BYTES)
            return static_cast<CalcResult>(CALC_ERROR_INVALID_ARGUMENT);
        return service_->fill(service_->context, destination.data(), destination.size());
    }

private:
    const CalcSecureRandomApi* service_{};
};

class Document final {
public:
    explicit Document(const CalcApi* api)
        : service_(calc_document_is_available(api) != 0 ? api->document : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult begin_pdf(const std::string_view path, CalcDocumentHandle& handle) const {
        handle = CALC_INVALID_DOCUMENT_HANDLE;
        return valid() ? service_->begin_file(service_->context, path.data(), path.size(),
                                               CALC_DOCUMENT_FORMAT_PDF, &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult begin_page(const CalcDocumentHandle handle, const std::uint32_t width_points,
                          const std::uint32_t height_points) const {
        const CalcDocumentPage page{sizeof(CalcDocumentPage), width_points,
                                    height_points, 0U};
        return valid() ? service_->begin_page(service_->context, handle, &page)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult fill_rectangle(const CalcDocumentHandle handle, const std::int32_t x,
                              const std::int32_t y, const std::uint32_t width,
                              const std::uint32_t height, const CalcColor color) const {
        return valid() ? service_->fill_rectangle(service_->context, handle, x, y,
                                                   width, height, color)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult stroke_rectangle(const CalcDocumentHandle handle, const std::int32_t x,
                                const std::int32_t y, const std::uint32_t width,
                                const std::uint32_t height, const std::uint32_t line_width,
                                const CalcColor color) const {
        return valid() ? service_->stroke_rectangle(service_->context, handle, x, y,
                                                     width, height, line_width, color)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult line(const CalcDocumentHandle handle, const std::int32_t x1,
                    const std::int32_t y1, const std::int32_t x2, const std::int32_t y2,
                    const std::uint32_t line_width, const CalcColor color) const {
        return valid() ? service_->draw_line(service_->context, handle, x1, y1, x2, y2,
                                              line_width, color)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult text(const CalcDocumentHandle handle, const std::int32_t x,
                    const std::int32_t y, const std::string_view utf8,
                    const std::uint32_t scale, const CalcColor color) const {
        return valid() ? service_->draw_text(service_->context, handle, x, y,
                                              utf8.data(), utf8.size(), scale, color)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult end_page(const CalcDocumentHandle handle) const {
        return valid() ? service_->end_page(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult finish(const CalcDocumentHandle handle) const {
        return valid() ? service_->finish(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult cancel(const CalcDocumentHandle handle) const {
        return valid() ? service_->cancel(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

private:
    const CalcDocumentApi* service_{};
};

class Printer final {
public:
    explicit Printer(const CalcApi* api)
        : service_(calc_print_is_available(api) != 0 ? api->print : nullptr) {}

    [[nodiscard]] bool valid() const { return service_ != nullptr; }

    CalcResult begin(CalcPrintHandle& handle) const {
        handle = CALC_INVALID_PRINT_HANDLE;
        const CalcPrintRequest request{sizeof(CalcPrintRequest), 0U, {0U, 0U}};
        return valid() ? service_->begin_default(service_->context, &request, &handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult begin_page(const CalcPrintHandle handle, const std::uint32_t width_points,
                          const std::uint32_t height_points) const {
        const CalcDocumentPage page{sizeof(CalcDocumentPage), width_points,
                                    height_points, 0U};
        return valid() ? service_->begin_page(service_->context, handle, &page)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult fill_rectangle(const CalcPrintHandle handle, const std::int32_t x,
                              const std::int32_t y, const std::uint32_t width,
                              const std::uint32_t height, const CalcColor color) const {
        return valid() ? service_->fill_rectangle(service_->context, handle, x, y,
                                                   width, height, color)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult stroke_rectangle(const CalcPrintHandle handle, const std::int32_t x,
                                const std::int32_t y, const std::uint32_t width,
                                const std::uint32_t height, const std::uint32_t line_width,
                                const CalcColor color) const {
        return valid() ? service_->stroke_rectangle(service_->context, handle, x, y,
                                                     width, height, line_width, color)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult line(const CalcPrintHandle handle, const std::int32_t x1,
                    const std::int32_t y1, const std::int32_t x2, const std::int32_t y2,
                    const std::uint32_t line_width, const CalcColor color) const {
        return valid() ? service_->draw_line(service_->context, handle, x1, y1, x2, y2,
                                              line_width, color)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult text(const CalcPrintHandle handle, const std::int32_t x,
                    const std::int32_t y, const std::string_view utf8,
                    const std::uint32_t scale, const CalcColor color) const {
        return valid() ? service_->draw_text(service_->context, handle, x, y, utf8.data(),
                                              utf8.size(), scale, color)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult end_page(const CalcPrintHandle handle) const {
        return valid() ? service_->end_page(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult submit(const CalcPrintHandle handle, CalcPrintJobHandle& job) const {
        job = CALC_INVALID_PRINT_JOB_HANDLE;
        return valid() ? service_->submit(service_->context, handle, &job)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult cancel_document(const CalcPrintHandle handle) const {
        return valid() ? service_->cancel_document(service_->context, handle)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult status(const CalcPrintJobHandle job, CalcPrintJobStatus& value) const {
        value = {};
        value.struct_size = sizeof(CalcPrintJobStatus);
        return valid() ? service_->status(service_->context, job, &value)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult cancel(const CalcPrintJobHandle job) const {
        return valid() ? service_->cancel_job(service_->context, job)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

    CalcResult release(const CalcPrintJobHandle job) const {
        return valid() ? service_->release_job(service_->context, job)
                       : static_cast<CalcResult>(CALC_ERROR_UNSUPPORTED);
    }

private:
    const CalcPrintApi* service_{};
};

enum class EditAction { ignored, changed, accepted, cancelled };

template <std::size_t Capacity>
class TextBuffer final {
    static_assert(Capacity > 0U);

public:
    [[nodiscard]] std::string_view text() const { return {bytes_, size_}; }
    [[nodiscard]] const char* c_str() const { return bytes_; }
    [[nodiscard]] std::size_t size() const { return size_; }
    [[nodiscard]] bool empty() const { return size_ == 0U; }
    [[nodiscard]] bool full() const { return size_ == Capacity; }

    void clear() {
        for (std::size_t index = 0U; index <= Capacity; ++index) bytes_[index] = '\0';
        size_ = 0U;
    }

    bool assign(const std::string_view value) {
        if (value.size() > Capacity) return false;
        clear();
        std::copy(value.begin(), value.end(), bytes_);
        size_ = value.size();
        return true;
    }

    bool append_ascii(const std::uint32_t codepoint) {
        if (codepoint < 0x20U || codepoint > 0x7eU || full()) return false;
        bytes_[size_++] = static_cast<char>(codepoint);
        bytes_[size_] = '\0';
        return true;
    }

    bool backspace() {
        if (empty()) return false;
        bytes_[--size_] = '\0';
        return true;
    }

    EditAction handle(const CalcInputEvent& event) {
        if (event.type == CALC_INPUT_EVENT_TEXT)
            return append_ascii(event.codepoint) ? EditAction::changed : EditAction::ignored;
        if (event.type != CALC_INPUT_EVENT_KEY_DOWN) return EditAction::ignored;
        if (event.key == CALC_KEY_CONFIRM) return EditAction::accepted;
        if (event.key == CALC_KEY_BACKSPACE)
            return backspace() ? EditAction::changed : EditAction::ignored;
        if (event.key == CALC_KEY_BACK) return EditAction::cancelled;
        return EditAction::ignored;
    }

private:
    char bytes_[Capacity + 1U]{};
    std::size_t size_{};
};

}  // namespace calc::sdk

#endif
