#include <calc/accessory_io.hpp>

#include <algorithm>
#include <cstring>
#include <limits>

namespace calc::accessory {
namespace {

constexpr std::uint32_t known_endpoint_flags =
    CALC_ACCESSORY_ENDPOINT_BUILT_IN | CALC_ACCESSORY_ENDPOINT_DETECTED |
    CALC_ACCESSORY_ENDPOINT_CONFIGURED | CALC_ACCESSORY_ENDPOINT_SIMULATED |
    CALC_ACCESSORY_ENDPOINT_SERVICE_MANAGED;

bool single_operation(const CalcAccessoryOperation value) {
    return value != 0U && (value & (value - 1U)) == 0U;
}

}  // namespace

CalcResult Broker::add_endpoint(const CalcAccessoryEndpointDescriptor& descriptor,
                                const bool application_visible,
                                const EndpointBackend& backend) {
    if (endpoint_size_ >= endpoints_.size() ||
        descriptor.struct_size < sizeof(CalcAccessoryEndpointDescriptor) ||
        descriptor.endpoint_id == CALC_INVALID_ACCESSORY_ENDPOINT_ID ||
        descriptor.operations == 0U || descriptor.queue_depth == 0U ||
        descriptor.maximum_request_bytes > maximum_job_bytes ||
        descriptor.maximum_result_bytes > maximum_job_bytes ||
        descriptor.maximum_logic_millivolts < descriptor.minimum_logic_millivolts ||
        (descriptor.flags & ~known_endpoint_flags) != 0U ||
        endpoint(descriptor.endpoint_id) != nullptr || descriptor.name[0] == '\0') {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    endpoints_[endpoint_size_].descriptor = descriptor;
    endpoints_[endpoint_size_].application_visible = application_visible;
    endpoints_[endpoint_size_].occupied = true;
    endpoints_[endpoint_size_].backend = backend;
    ++endpoint_size_;
    return CALC_OK;
}

CalcResult Broker::query_i2c_limits(const CalcAccessoryEndpointId endpoint_id,
                                    CalcAccessoryI2cLimits& limits) const {
    const EndpointRecord* selected = endpoint(endpoint_id);
    if (selected == nullptr) return CALC_ERROR_NOT_FOUND;
    if ((selected->descriptor.operations & CALC_ACCESSORY_OPERATION_I2C_TRANSACTION) == 0U ||
        selected->backend.i2c_transfer == nullptr) return CALC_ERROR_UNSUPPORTED;
    limits = selected->backend.i2c_limits;
    limits.struct_size = sizeof(limits);
    return CALC_OK;
}

CalcResult Broker::i2c_transfer(const CalcAccessoryLease handle,
                                const CalcAccessoryI2cTransfer& transfer) {
    const LeaseRecord* selected_lease = lease(handle);
    if (selected_lease == nullptr) return CALC_ERROR_NOT_FOUND;
    if (selected_lease->operation != CALC_ACCESSORY_OPERATION_I2C_TRANSACTION)
        return CALC_ERROR_INVALID_STATE;
    const EndpointRecord* selected = endpoint(selected_lease->endpoint_id);
    if (selected == nullptr || selected->backend.i2c_transfer == nullptr)
        return CALC_ERROR_UNSUPPORTED;
    const auto& limits = selected->backend.i2c_limits;
    if (transfer.struct_size < sizeof(CalcAccessoryI2cTransfer) ||
        transfer.address < 0x08U || transfer.address > 0x77U || transfer.flags != 0U ||
        transfer.timeout_milliseconds == 0U ||
        transfer.clock_hz < limits.minimum_clock_hz ||
        transfer.clock_hz > limits.maximum_clock_hz ||
        transfer.write_size > limits.maximum_write_bytes ||
        transfer.read_size > limits.maximum_read_bytes ||
        (transfer.write_size == 0U && transfer.read_size == 0U) ||
        (transfer.write_size != 0U && transfer.write_data == nullptr) ||
        (transfer.read_size != 0U && transfer.read_data == nullptr))
        return CALC_ERROR_INVALID_ARGUMENT;
    return selected->backend.i2c_transfer(selected->backend.context, &transfer);
}

CalcResult Broker::query_spi_limits(const CalcAccessoryEndpointId endpoint_id,
                                    CalcAccessorySpiLimits& limits) const {
    const EndpointRecord* selected = endpoint(endpoint_id);
    if (selected == nullptr) return CALC_ERROR_NOT_FOUND;
    if ((selected->descriptor.operations & CALC_ACCESSORY_OPERATION_SPI_TRANSACTION) == 0U ||
        selected->backend.spi_transfer == nullptr) return CALC_ERROR_UNSUPPORTED;
    limits = selected->backend.spi_limits;
    limits.struct_size = sizeof(limits);
    return CALC_OK;
}

CalcResult Broker::spi_transfer(const CalcAccessoryLease handle,
                                const CalcAccessorySpiTransfer& transfer) {
    const LeaseRecord* selected_lease = lease(handle);
    if (selected_lease == nullptr) return CALC_ERROR_NOT_FOUND;
    if (selected_lease->operation != CALC_ACCESSORY_OPERATION_SPI_TRANSACTION)
        return CALC_ERROR_INVALID_STATE;
    const EndpointRecord* selected = endpoint(selected_lease->endpoint_id);
    if (selected == nullptr || selected->backend.spi_transfer == nullptr)
        return CALC_ERROR_UNSUPPORTED;
    const auto& limits = selected->backend.spi_limits;
    const std::uint32_t mode_bit = transfer.mode < 4U ? (1U << transfer.mode) : 0U;
    const std::uint32_t order_bit = transfer.bit_order < 2U ? (1U << transfer.bit_order) : 0U;
    if (transfer.struct_size < sizeof(CalcAccessorySpiTransfer) || transfer.flags != 0U ||
        transfer.timeout_milliseconds == 0U || transfer.size == 0U ||
        transfer.size > limits.maximum_transfer_bytes ||
        transfer.clock_hz < limits.minimum_clock_hz ||
        transfer.clock_hz > limits.maximum_clock_hz ||
        (limits.mode_mask & mode_bit) == 0U ||
        (limits.bit_order_mask & order_bit) == 0U ||
        (transfer.transmit_data == nullptr && transfer.receive_data == nullptr))
        return CALC_ERROR_INVALID_ARGUMENT;
    return selected->backend.spi_transfer(selected->backend.context, &transfer);
}

std::uint32_t Broker::endpoint_count() const {
    std::uint32_t count{};
    for (std::size_t index = 0U; index < endpoint_size_; ++index) {
        if (endpoints_[index].occupied && endpoints_[index].application_visible) ++count;
    }
    return count;
}

CalcResult Broker::describe(const std::uint32_t index,
                            CalcAccessoryEndpointDescriptor& descriptor) const {
    std::uint32_t visible_index{};
    for (std::size_t position = 0U; position < endpoint_size_; ++position) {
        const auto& candidate = endpoints_[position];
        if (!candidate.occupied || !candidate.application_visible) continue;
        if (visible_index++ == index) {
            descriptor = candidate.descriptor;
            descriptor.struct_size = sizeof(CalcAccessoryEndpointDescriptor);
            return CALC_OK;
        }
    }
    return CALC_ERROR_NOT_FOUND;
}

CalcResult Broker::acquire(const CalcAccessoryEndpointId endpoint_id,
                           const CalcAccessoryOperation operation,
                           CalcAccessoryLease& result,
                           const bool service_managed) {
    result = CALC_INVALID_ACCESSORY_LEASE;
    EndpointRecord* selected = endpoint(endpoint_id);
    if (selected == nullptr) return CALC_ERROR_NOT_FOUND;
    if (!single_operation(operation) || (selected->descriptor.operations & operation) == 0U) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const bool managed_endpoint =
        (selected->descriptor.flags & CALC_ACCESSORY_ENDPOINT_SERVICE_MANAGED) != 0U;
    if (managed_endpoint && !service_managed) return CALC_ERROR_PERMISSION_DENIED;
    for (const auto& active : leases_) {
        if (active.handle == CALC_INVALID_ACCESSORY_LEASE) continue;
        if (active.endpoint_id == endpoint_id ||
            (active.conflict_groups & selected->descriptor.conflict_groups) != 0U) {
            return CALC_ERROR_RESOURCE_BUSY;
        }
    }
    const auto free = std::find_if(leases_.begin(), leases_.end(), [](const LeaseRecord& item) {
        return item.handle == CALC_INVALID_ACCESSORY_LEASE;
    });
    if (free == leases_.end()) return CALC_ERROR_OUT_OF_MEMORY;
    if (next_lease_ == std::numeric_limits<std::uint32_t>::max()) return CALC_ERROR_NO_SPACE;
    if (selected->backend.acquire != nullptr) {
        const auto opened = selected->backend.acquire(selected->backend.context, operation);
        if (opened != CALC_OK) return opened;
    }
    next_lease_ = next_nonzero(next_lease_);
    *free = {next_lease_, endpoint_id, operation,
             selected->descriptor.conflict_groups, service_managed};
    result = next_lease_;
    return CALC_OK;
}

CalcResult Broker::release_lease(const CalcAccessoryLease handle) {
    LeaseRecord* selected = lease(handle);
    if (selected == nullptr) return CALC_ERROR_NOT_FOUND;
    if (job_.handle != CALC_INVALID_ACCESSORY_JOB_HANDLE && job_.lease == handle) {
        return CALC_ERROR_INVALID_STATE;
    }
    const auto* record = endpoint(selected->endpoint_id);
    if (record != nullptr && record->backend.release != nullptr) {
        const auto closed = record->backend.release(record->backend.context);
        if (closed != CALC_OK) return closed;
    }
    *selected = {};
    return CALC_OK;
}

CalcResult Broker::request(const CalcAccessoryLease lease_handle,
                           const CalcAccessoryJobRequest& request_value,
                           CalcAccessoryJobHandle& handle) {
    handle = CALC_INVALID_ACCESSORY_JOB_HANDLE;
    const LeaseRecord* selected_lease = lease(lease_handle);
    if (selected_lease == nullptr) return CALC_ERROR_NOT_FOUND;
    const EndpointRecord* selected_endpoint = endpoint(selected_lease->endpoint_id);
    if (selected_endpoint == nullptr) return CALC_ERROR_NOT_FOUND;
    if (selected_lease->service_managed) return CALC_ERROR_PERMISSION_DENIED;
    if (job_.handle != CALC_INVALID_ACCESSORY_JOB_HANDLE) return CALC_ERROR_RESOURCE_BUSY;
    if (request_value.struct_size < sizeof(CalcAccessoryJobRequest) ||
        request_value.flags != 0U || request_value.timeout_milliseconds == 0U ||
        request_value.timeout_milliseconds > selected_endpoint->descriptor.maximum_job_milliseconds ||
        request_value.data == nullptr || request_value.data_size == 0U ||
        request_value.data_size > selected_endpoint->descriptor.maximum_request_bytes ||
        request_value.data_size > maximum_job_bytes ||
        request_value.result_capacity < request_value.data_size ||
        request_value.result_capacity > selected_endpoint->descriptor.maximum_result_bytes ||
        selected_lease->operation != CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO) {
        return selected_lease->operation == CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO
                   ? CALC_ERROR_INVALID_ARGUMENT
                   : CALC_ERROR_UNSUPPORTED;
    }
    next_job_ = next_nonzero(next_job_);
    job_ = {};
    job_.handle = next_job_;
    job_.lease = lease_handle;
    job_.state = CALC_ACCESSORY_JOB_QUEUED;
    job_.timeout_milliseconds = request_value.timeout_milliseconds;
    job_.input_size = request_value.data_size;
    std::memcpy(job_.input.data(), request_value.data, request_value.data_size);
    handle = job_.handle;
    return CALC_OK;
}

CalcResult Broker::status(const CalcAccessoryJobHandle handle,
                          CalcAccessoryJobStatus& status_value) {
    if (handle == CALC_INVALID_ACCESSORY_JOB_HANDLE || handle != job_.handle) {
        return CALC_ERROR_NOT_FOUND;
    }
    if (!terminal(job_.state)) static_cast<void>(poll_job());
    status_value = {sizeof(CalcAccessoryJobStatus), job_.state, job_.result, 0U,
                    job_.completed, job_.input_size,
                    job_.state == CALC_ACCESSORY_JOB_COMPLETED ? job_.input_size : 0U};
    return CALC_OK;
}

CalcResult Broker::read_result(const CalcAccessoryJobHandle handle, void* destination,
                               const std::size_t capacity,
                               std::size_t& result_size) const {
    result_size = 0U;
    if (handle == CALC_INVALID_ACCESSORY_JOB_HANDLE || handle != job_.handle) {
        return CALC_ERROR_NOT_FOUND;
    }
    if (job_.state != CALC_ACCESSORY_JOB_COMPLETED) return CALC_ERROR_INVALID_STATE;
    result_size = job_.input_size;
    if (capacity < job_.input_size) return CALC_ERROR_NO_SPACE;
    if (destination == nullptr && job_.input_size != 0U) return CALC_ERROR_INVALID_ARGUMENT;
    std::memcpy(destination, job_.output.data(), job_.input_size);
    return CALC_OK;
}

CalcResult Broker::cancel(const CalcAccessoryJobHandle handle) {
    if (handle == CALC_INVALID_ACCESSORY_JOB_HANDLE || handle != job_.handle) {
        return CALC_ERROR_NOT_FOUND;
    }
    if (terminal(job_.state)) return CALC_ERROR_INVALID_STATE;
    job_.state = CALC_ACCESSORY_JOB_CANCELLED;
    job_.result = CALC_ERROR_CANCELLED;
    return CALC_OK;
}

CalcResult Broker::release_job(const CalcAccessoryJobHandle handle) {
    if (handle == CALC_INVALID_ACCESSORY_JOB_HANDLE || handle != job_.handle) {
        return CALC_ERROR_NOT_FOUND;
    }
    if (!terminal(job_.state)) return CALC_ERROR_INVALID_STATE;
    job_ = {};
    return CALC_OK;
}

CalcResult Broker::reset() {
    job_ = {};
    CalcResult result = CALC_OK;
    for (auto& item : leases_) {
        if (item.handle == CALC_INVALID_ACCESSORY_LEASE) continue;
        const auto closed = release_lease(item.handle);
        if (closed != CALC_OK) result = closed;
    }
    return result;
}

CalcResult Broker::gpio_configure(CalcAccessoryLease handle, const CalcGpioConfiguration& config) {
    auto* active = lease(handle);
    if (!active) return CALC_ERROR_NOT_FOUND;
    constexpr auto modes = CALC_ACCESSORY_OPERATION_DIGITAL_INPUT |
        CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT | CALC_ACCESSORY_OPERATION_ANALOG_INPUT;
    if ((active->operation & modes) == 0U) return CALC_ERROR_INVALID_STATE;
    if (config.struct_size < sizeof(config) || config.reserved != 0 ||
        config.pull > CALC_GPIO_PULL_DOWN || config.initial_value > 1 ||
        (active->operation != CALC_ACCESSORY_OPERATION_DIGITAL_INPUT && config.pull != CALC_GPIO_PULL_NONE) ||
        (active->operation != CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT && config.initial_value != 0))
        return CALC_ERROR_INVALID_ARGUMENT;
    auto& backend = endpoint(active->endpoint_id)->backend;
    if (!backend.gpio_configure) return CALC_ERROR_UNSUPPORTED;
    active->configured = false;
    const auto result = backend.gpio_configure(backend.context, config);
    if (result == CALC_OK) active->configured = true;
    return result;
}

CalcResult Broker::gpio_read(CalcAccessoryLease handle, std::uint32_t& value) {
    value = 0;
    const auto* active = lease(handle);
    if (!active) return CALC_ERROR_NOT_FOUND;
    if (!active->configured || (active->operation != CALC_ACCESSORY_OPERATION_DIGITAL_INPUT &&
        active->operation != CALC_ACCESSORY_OPERATION_ANALOG_INPUT)) return CALC_ERROR_INVALID_STATE;
    const auto& backend = endpoint(active->endpoint_id)->backend;
    if (!backend.gpio_read) return CALC_ERROR_UNSUPPORTED;
    return backend.gpio_read(backend.context, value);
}

CalcResult Broker::gpio_write(CalcAccessoryLease handle, std::uint32_t value) {
    const auto* active = lease(handle);
    if (!active) return CALC_ERROR_NOT_FOUND;
    if (!active->configured || active->operation != CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT)
        return CALC_ERROR_INVALID_STATE;
    if (value > 1) return CALC_ERROR_INVALID_ARGUMENT;
    const auto& backend = endpoint(active->endpoint_id)->backend;
    if (!backend.gpio_write) return CALC_ERROR_UNSUPPORTED;
    return backend.gpio_write(backend.context, value);
}

bool Broker::has_active_lease(const CalcAccessoryEndpointId endpoint_id) const {
    return std::any_of(leases_.begin(), leases_.end(), [endpoint_id](const LeaseRecord& item) {
        return item.handle != CALC_INVALID_ACCESSORY_LEASE && item.endpoint_id == endpoint_id;
    });
}

Broker::EndpointRecord* Broker::endpoint(const CalcAccessoryEndpointId endpoint_id) {
    const auto found = std::find_if(endpoints_.begin(), endpoints_.begin() + endpoint_size_,
                                    [endpoint_id](const EndpointRecord& item) {
        return item.occupied && item.descriptor.endpoint_id == endpoint_id;
    });
    return found == endpoints_.begin() + endpoint_size_ ? nullptr : &*found;
}

const Broker::EndpointRecord* Broker::endpoint(const CalcAccessoryEndpointId endpoint_id) const {
    const auto found = std::find_if(endpoints_.begin(), endpoints_.begin() + endpoint_size_,
                                    [endpoint_id](const EndpointRecord& item) {
        return item.occupied && item.descriptor.endpoint_id == endpoint_id;
    });
    return found == endpoints_.begin() + endpoint_size_ ? nullptr : &*found;
}

Broker::LeaseRecord* Broker::lease(const CalcAccessoryLease handle) {
    const auto found = std::find_if(leases_.begin(), leases_.end(), [handle](const LeaseRecord& item) {
        return handle != CALC_INVALID_ACCESSORY_LEASE && item.handle == handle;
    });
    return found == leases_.end() ? nullptr : &*found;
}

const Broker::LeaseRecord* Broker::lease(const CalcAccessoryLease handle) const {
    const auto found = std::find_if(leases_.begin(), leases_.end(), [handle](const LeaseRecord& item) {
        return handle != CALC_INVALID_ACCESSORY_LEASE && item.handle == handle;
    });
    return found == leases_.end() ? nullptr : &*found;
}

CalcResult Broker::poll_job() {
    if (job_.state == CALC_ACCESSORY_JOB_QUEUED) {
        job_.state = CALC_ACCESSORY_JOB_ACTIVE;
        ++job_.elapsed_milliseconds;
        return CALC_OK;
    }
    if (job_.state != CALC_ACCESSORY_JOB_ACTIVE) return CALC_ERROR_INVALID_STATE;
    if (job_.elapsed_milliseconds >= job_.timeout_milliseconds) {
        job_.state = CALC_ACCESSORY_JOB_TIMED_OUT;
        job_.result = CALC_ERROR_TIMEOUT;
        return CALC_ERROR_TIMEOUT;
    }
    const std::size_t amount =
        std::min(diagnostic_chunk_bytes, job_.input_size - job_.completed);
    std::copy_n(job_.input.begin() + static_cast<std::ptrdiff_t>(job_.completed), amount,
                job_.output.begin() + static_cast<std::ptrdiff_t>(job_.completed));
    job_.completed += amount;
    ++job_.elapsed_milliseconds;
    if (job_.completed == job_.input_size) {
        job_.state = CALC_ACCESSORY_JOB_COMPLETED;
        job_.result = CALC_OK;
    }
    return CALC_OK;
}

bool Broker::terminal(const std::uint32_t state) {
    return state == CALC_ACCESSORY_JOB_COMPLETED || state == CALC_ACCESSORY_JOB_FAILED ||
           state == CALC_ACCESSORY_JOB_CANCELLED || state == CALC_ACCESSORY_JOB_TIMED_OUT;
}

std::uint32_t Broker::next_nonzero(std::uint32_t value) {
    ++value;
    if (value == 0U) ++value;
    return value;
}

}  // namespace calc::accessory
