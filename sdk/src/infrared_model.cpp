#include <calc/infrared_model.hpp>

#include <algorithm>
#include <cstring>
#include <limits>

namespace calc::infrared_model {
namespace {

constexpr std::uint32_t known_capture_flags =
    CALC_INFRARED_STATUS_CARRIER_UNKNOWN | CALC_INFRARED_STATUS_TRUNCATED |
    CALC_INFRARED_STATUS_OVERFLOW | CALC_INFRARED_STATUS_UNSTABLE;

bool add_overflows(const std::uint64_t left, const std::uint64_t right) {
    return right > std::numeric_limits<std::uint64_t>::max() - left;
}

bool multiply_overflows(const std::uint64_t left, const std::uint64_t right) {
    return left != 0U && right > std::numeric_limits<std::uint64_t>::max() / left;
}

}  // namespace

CalcInfraredLimits simulator_limits() {
    CalcInfraredLimits limits{};
    limits.struct_size = sizeof(CalcInfraredLimits);
    limits.capabilities = CALC_INFRARED_CAPABILITY_TRANSMIT |
                          CALC_INFRARED_CAPABILITY_RAW_CARRIER_CAPTURE;
    limits.minimum_carrier_hz = 20'000U;
    limits.maximum_carrier_hz = 80'000U;
    limits.carrier_resolution_hz = 10U;
    limits.minimum_duty_per_mille = 100U;
    limits.maximum_duty_per_mille = 500U;
    limits.minimum_duration_microseconds = 10U;
    limits.maximum_duration_microseconds = 1'000'000U;
    limits.maximum_duration_count = maximum_durations;
    limits.maximum_repeat_count = 64U;
    limits.maximum_transmit_microseconds = 10'000'000U;
    limits.maximum_capture_milliseconds = 5'000U;
    limits.maximum_continuous_mark_microseconds = 100'000U;
    return limits;
}

CalcResult Service::configure(accessory::Broker& broker,
                              const CalcAccessoryEndpointId transmit_endpoint,
                              const CalcAccessoryEndpointId capture_endpoint,
                              const CalcInfraredLimits& limits) {
    reset();
    if (limits.struct_size < sizeof(CalcInfraredLimits) ||
        transmit_endpoint == CALC_INVALID_ACCESSORY_ENDPOINT_ID ||
        capture_endpoint == CALC_INVALID_ACCESSORY_ENDPOINT_ID ||
        transmit_endpoint == capture_endpoint || limits.maximum_duration_count == 0U ||
        limits.maximum_duration_count > maximum_durations ||
        limits.minimum_carrier_hz > limits.maximum_carrier_hz ||
        limits.minimum_duty_per_mille > limits.maximum_duty_per_mille ||
        limits.minimum_duration_microseconds > limits.maximum_duration_microseconds ||
        limits.maximum_repeat_count == 0U || limits.maximum_transmit_microseconds == 0U ||
        limits.maximum_capture_milliseconds == 0U ||
        limits.maximum_continuous_mark_microseconds == 0U) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    broker_ = &broker;
    transmit_endpoint_ = transmit_endpoint;
    capture_endpoint_ = capture_endpoint;
    limits_ = limits;
    limits_.struct_size = sizeof(CalcInfraredLimits);
    return CALC_OK;
}

CalcResult Service::set_capture_fixture(const std::uint32_t carrier_hz,
                                        const std::uint32_t quality_per_mille,
                                        const std::uint32_t flags,
                                        const std::span<const std::uint32_t> durations) {
    if (!available() || quality_per_mille > 1'000U ||
        (flags & ~known_capture_flags) != 0U ||
        durations.size() > limits_.maximum_duration_count ||
        (!durations.empty() && (durations.size() < 2U || (durations.size() & 1U) != 0U)) ||
        (carrier_hz != 0U &&
         (carrier_hz < limits_.minimum_carrier_hz || carrier_hz > limits_.maximum_carrier_hz))) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    std::uint64_t ignored_total{};
    std::uint64_t ignored_marks{};
    if (!durations.empty() && validate_durations(durations.data(), durations.size(),
                                                  ignored_total, ignored_marks) != CALC_OK) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    static_cast<void>(ignored_total);
    static_cast<void>(ignored_marks);
    fixture_ = {};
    fixture_.carrier_hz = carrier_hz;
    fixture_.quality_per_mille = quality_per_mille;
    fixture_.flags = flags | (carrier_hz == 0U
        ? static_cast<std::uint32_t>(CALC_INFRARED_STATUS_CARRIER_UNKNOWN) : 0U);
    fixture_.duration_count = durations.size();
    std::copy(durations.begin(), durations.end(), fixture_.durations.begin());
    return CALC_OK;
}

void Service::clear_capture_fixture() {
    fixture_ = {};
}

CalcResult Service::request_transmit(const CalcInfraredTransmitRequest& request,
                                     CalcInfraredHandle& output_handle) {
    output_handle = CALC_INVALID_INFRARED_HANDLE;
    if (!available()) return CALC_ERROR_UNSUPPORTED;
    if (handle_ != CALC_INVALID_INFRARED_HANDLE) return CALC_ERROR_RESOURCE_BUSY;
    if ((limits_.capabilities & CALC_INFRARED_CAPABILITY_TRANSMIT) == 0U) {
        return CALC_ERROR_UNSUPPORTED;
    }
    if (request.struct_size < sizeof(CalcInfraredTransmitRequest) || request.flags != 0U ||
        request.carrier_hz < limits_.minimum_carrier_hz ||
        request.carrier_hz > limits_.maximum_carrier_hz ||
        request.duty_per_mille < limits_.minimum_duty_per_mille ||
        request.duty_per_mille > limits_.maximum_duty_per_mille ||
        request.initial_duration_count < 2U ||
        request.initial_duration_count > limits_.maximum_duration_count ||
        (request.initial_duration_count & 1U) != 0U ||
        request.initial_durations_microseconds == nullptr ||
        request.repeat_count > limits_.maximum_repeat_count ||
        (request.repeat_count != 0U &&
         (request.repeat_duration_count < 2U ||
          request.repeat_duration_count > limits_.maximum_duration_count ||
          (request.repeat_duration_count & 1U) != 0U ||
          request.repeat_durations_microseconds == nullptr ||
          request.inter_frame_gap_microseconds < limits_.minimum_duration_microseconds ||
          request.inter_frame_gap_microseconds > limits_.maximum_duration_microseconds)) ||
        (request.repeat_count == 0U && request.repeat_duration_count != 0U)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    std::uint64_t initial_total{};
    std::uint64_t initial_marks{};
    CalcResult validation = validate_durations(request.initial_durations_microseconds,
                                               request.initial_duration_count,
                                               initial_total, initial_marks);
    if (validation != CALC_OK) return validation;
    std::uint64_t repeat_total{};
    std::uint64_t repeat_marks{};
    if (request.repeat_count != 0U) {
        validation = validate_durations(request.repeat_durations_microseconds,
                                        request.repeat_duration_count,
                                        repeat_total, repeat_marks);
        if (validation != CALC_OK) return validation;
    }
    const std::uint64_t one_repeat = repeat_total + request.inter_frame_gap_microseconds;
    if (multiply_overflows(one_repeat, request.repeat_count) ||
        add_overflows(initial_total, one_repeat * request.repeat_count) ||
        initial_total + one_repeat * request.repeat_count > limits_.maximum_transmit_microseconds ||
        multiply_overflows(repeat_marks, request.repeat_count) ||
        add_overflows(initial_marks, repeat_marks * request.repeat_count) ||
        initial_marks + repeat_marks * request.repeat_count >
            limits_.maximum_transmit_microseconds / 2U) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    CalcAccessoryLease acquired{};
    validation = broker_->acquire(transmit_endpoint_, CALC_ACCESSORY_OPERATION_WAVEFORM_TRANSMIT,
                                  acquired, true);
    if (validation != CALC_OK) return validation;

    next_handle_ = next_nonzero(next_handle_);
    handle_ = next_handle_;
    kind_ = CALC_INFRARED_JOB_TRANSMIT;
    state_ = CALC_INFRARED_JOB_QUEUED;
    result_ = CALC_OK;
    lease_ = acquired;
    carrier_hz_ = request.carrier_hz;
    duty_per_mille_ = request.duty_per_mille;
    repeat_count_ = request.repeat_count;
    inter_frame_gap_microseconds_ = request.inter_frame_gap_microseconds;
    initial_count_ = request.initial_duration_count;
    repeat_duration_count_ = request.repeat_duration_count;
    std::copy_n(request.initial_durations_microseconds, initial_count_, initial_.begin());
    if (repeat_duration_count_ != 0U) {
        std::copy_n(request.repeat_durations_microseconds, repeat_duration_count_, repeat_.begin());
    }
    repeat_gap_pending_ = repeat_count_ != 0U;
    trace_ = {};
    trace_.kind = kind_;
    trace_.carrier_hz = carrier_hz_;
    trace_.duty_per_mille = duty_per_mille_;
    trace_.repeat_count = repeat_count_;
    trace_.inter_frame_gap_microseconds = inter_frame_gap_microseconds_;
    trace_.initial_count = initial_count_;
    trace_.repeat_duration_count = repeat_duration_count_;
    std::copy_n(initial_.begin(), initial_count_, trace_.initial.begin());
    std::copy_n(repeat_.begin(), repeat_duration_count_, trace_.repeat.begin());
    output_handle = handle_;
    return CALC_OK;
}

CalcResult Service::request_capture(const CalcInfraredCaptureRequest& request,
                                    CalcInfraredHandle& output_handle) {
    output_handle = CALC_INVALID_INFRARED_HANDLE;
    if (!available()) return CALC_ERROR_UNSUPPORTED;
    if (handle_ != CALC_INVALID_INFRARED_HANDLE) return CALC_ERROR_RESOURCE_BUSY;
    if ((limits_.capabilities & (CALC_INFRARED_CAPABILITY_RAW_CARRIER_CAPTURE |
                                CALC_INFRARED_CAPABILITY_ENVELOPE_CAPTURE)) == 0U) {
        return CALC_ERROR_UNSUPPORTED;
    }
    if (request.struct_size < sizeof(CalcInfraredCaptureRequest) || request.flags != 0U ||
        request.timeout_milliseconds == 0U ||
        request.timeout_milliseconds > limits_.maximum_capture_milliseconds ||
        request.idle_gap_microseconds < limits_.minimum_duration_microseconds ||
        request.idle_gap_microseconds > limits_.maximum_duration_microseconds ||
        request.maximum_duration_count < 2U ||
        request.maximum_duration_count > limits_.maximum_duration_count) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    CalcAccessoryLease acquired{};
    const CalcResult acquired_result = broker_->acquire(
        capture_endpoint_, CALC_ACCESSORY_OPERATION_WAVEFORM_CAPTURE, acquired, true);
    if (acquired_result != CALC_OK) return acquired_result;
    next_handle_ = next_nonzero(next_handle_);
    handle_ = next_handle_;
    kind_ = CALC_INFRARED_JOB_CAPTURE;
    state_ = CALC_INFRARED_JOB_QUEUED;
    result_ = CALC_OK;
    lease_ = acquired;
    capture_maximum_ = request.maximum_duration_count;
    trace_ = {};
    trace_.kind = kind_;
    output_handle = handle_;
    return CALC_OK;
}

CalcResult Service::status(const CalcInfraredHandle handle,
                           CalcInfraredStatus& status_value) {
    if (handle == CALC_INVALID_INFRARED_HANDLE || handle != handle_) {
        return CALC_ERROR_NOT_FOUND;
    }
    if (!terminal(state_)) static_cast<void>(poll());
    status_value = {sizeof(CalcInfraredStatus), kind_, state_, status_flags_, result_,
                    carrier_hz_, duty_per_mille_, quality_per_mille_,
                    repeats_completed_, repeat_count_,
                    static_cast<std::uint32_t>(capture_count_),
                    static_cast<std::uint32_t>(observed_capture_count_),
                    elapsed_microseconds_};
    return CALC_OK;
}

CalcResult Service::read_capture(const CalcInfraredHandle handle,
                                 std::uint32_t* durations_microseconds,
                                 const std::size_t capacity,
                                 std::size_t& duration_count) const {
    duration_count = 0U;
    if (handle == CALC_INVALID_INFRARED_HANDLE || handle != handle_) {
        return CALC_ERROR_NOT_FOUND;
    }
    if (kind_ != CALC_INFRARED_JOB_CAPTURE || state_ != CALC_INFRARED_JOB_COMPLETED) {
        return CALC_ERROR_INVALID_STATE;
    }
    duration_count = capture_count_;
    if (capacity < capture_count_) return CALC_ERROR_NO_SPACE;
    if (durations_microseconds == nullptr && capture_count_ != 0U) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    std::copy_n(capture_.begin(), capture_count_, durations_microseconds);
    return CALC_OK;
}

CalcResult Service::cancel(const CalcInfraredHandle handle) {
    if (handle == CALC_INVALID_INFRARED_HANDLE || handle != handle_) {
        return CALC_ERROR_NOT_FOUND;
    }
    if (terminal(state_)) return CALC_ERROR_INVALID_STATE;
    finish(CALC_INFRARED_JOB_CANCELLED, CALC_ERROR_CANCELLED);
    return CALC_OK;
}

CalcResult Service::release(const CalcInfraredHandle handle) {
    if (handle == CALC_INVALID_INFRARED_HANDLE || handle != handle_) {
        return CALC_ERROR_NOT_FOUND;
    }
    if (!terminal(state_)) return CALC_ERROR_INVALID_STATE;
    handle_ = CALC_INVALID_INFRARED_HANDLE;
    kind_ = 0U;
    state_ = 0U;
    result_ = CALC_OK;
    status_flags_ = 0U;
    capture_count_ = 0U;
    observed_capture_count_ = 0U;
    return CALC_OK;
}

void Service::reset() {
    if (handle_ != CALC_INVALID_INFRARED_HANDLE && !terminal(state_)) {
        finish(CALC_INFRARED_JOB_CANCELLED, CALC_ERROR_CANCELLED);
    }
    release_active_lease();
    emitter_on_ = false;
    handle_ = CALC_INVALID_INFRARED_HANDLE;
    kind_ = 0U;
    state_ = 0U;
    result_ = CALC_OK;
    status_flags_ = 0U;
    carrier_hz_ = 0U;
    duty_per_mille_ = 0U;
    quality_per_mille_ = 0U;
    repeat_count_ = 0U;
    repeats_completed_ = 0U;
    inter_frame_gap_microseconds_ = 0U;
    elapsed_microseconds_ = 0U;
    initial_count_ = 0U;
    initial_index_ = 0U;
    repeat_duration_count_ = 0U;
    repeat_index_ = 0U;
    repeat_gap_pending_ = false;
    capture_count_ = 0U;
    observed_capture_count_ = 0U;
}

bool Service::terminal(const std::uint32_t state) {
    return state == CALC_INFRARED_JOB_COMPLETED || state == CALC_INFRARED_JOB_FAILED ||
           state == CALC_INFRARED_JOB_CANCELLED || state == CALC_INFRARED_JOB_TIMED_OUT;
}

std::uint32_t Service::next_nonzero(std::uint32_t value) {
    ++value;
    if (value == 0U) ++value;
    return value;
}

CalcResult Service::validate_durations(const std::uint32_t* durations,
                                       const std::size_t count,
                                       std::uint64_t& total,
                                       std::uint64_t& marks) const {
    total = 0U;
    marks = 0U;
    if (durations == nullptr || count == 0U || (count & 1U) != 0U ||
        count > limits_.maximum_duration_count) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    for (std::size_t index = 0U; index < count; ++index) {
        const std::uint32_t value = durations[index];
        if (value < limits_.minimum_duration_microseconds ||
            value > limits_.maximum_duration_microseconds ||
            ((index & 1U) == 0U &&
             value > limits_.maximum_continuous_mark_microseconds) ||
            add_overflows(total, value)) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        total += value;
        if ((index & 1U) == 0U) marks += value;
    }
    return CALC_OK;
}

CalcResult Service::poll() {
    if (state_ == CALC_INFRARED_JOB_QUEUED) {
        state_ = CALC_INFRARED_JOB_ACTIVE;
        emitter_on_ = false;
        return CALC_OK;
    }
    if (state_ != CALC_INFRARED_JOB_ACTIVE) return CALC_ERROR_INVALID_STATE;
    if (kind_ == CALC_INFRARED_JOB_CAPTURE) {
        if (fixture_.duration_count == 0U) {
            carrier_hz_ = 0U;
            quality_per_mille_ = 0U;
            status_flags_ = CALC_INFRARED_STATUS_CARRIER_UNKNOWN;
            finish(CALC_INFRARED_JOB_TIMED_OUT, CALC_ERROR_TIMEOUT);
            return CALC_ERROR_TIMEOUT;
        }
        carrier_hz_ = fixture_.carrier_hz;
        quality_per_mille_ = fixture_.quality_per_mille;
        status_flags_ = fixture_.flags;
        observed_capture_count_ = fixture_.duration_count;
        capture_count_ = std::min<std::size_t>(capture_maximum_, fixture_.duration_count);
        if (capture_count_ < fixture_.duration_count) status_flags_ |= CALC_INFRARED_STATUS_TRUNCATED;
        std::copy_n(fixture_.durations.begin(), capture_count_, capture_.begin());
        trace_.carrier_hz = carrier_hz_;
        trace_.initial_count = capture_count_;
        std::copy_n(capture_.begin(), capture_count_, trace_.initial.begin());
        for (std::size_t index = 0U; index < capture_count_; ++index) {
            elapsed_microseconds_ += capture_[index];
        }
        finish(CALC_INFRARED_JOB_COMPLETED, CALC_OK);
        return CALC_OK;
    }

    if (initial_index_ < initial_count_) {
        emitter_on_ = (initial_index_ & 1U) == 0U;
        elapsed_microseconds_ += initial_[initial_index_++];
        if (initial_index_ == initial_count_ && repeat_count_ == 0U) {
            finish(CALC_INFRARED_JOB_COMPLETED, CALC_OK);
        }
        return CALC_OK;
    }
    if (repeats_completed_ >= repeat_count_) {
        finish(CALC_INFRARED_JOB_COMPLETED, CALC_OK);
        return CALC_OK;
    }
    if (repeat_gap_pending_) {
        emitter_on_ = false;
        elapsed_microseconds_ += inter_frame_gap_microseconds_;
        repeat_gap_pending_ = false;
        return CALC_OK;
    }
    emitter_on_ = (repeat_index_ & 1U) == 0U;
    elapsed_microseconds_ += repeat_[repeat_index_++];
    if (repeat_index_ == repeat_duration_count_) {
        repeat_index_ = 0U;
        ++repeats_completed_;
        repeat_gap_pending_ = repeats_completed_ < repeat_count_;
        if (repeats_completed_ == repeat_count_) {
            finish(CALC_INFRARED_JOB_COMPLETED, CALC_OK);
        }
    }
    return CALC_OK;
}

void Service::finish(const std::uint32_t state, const CalcResult result) {
    state_ = state;
    result_ = result;
    emitter_on_ = false;
    trace_.terminal_state = state;
    trace_.result = result;
    trace_.emitter_off = true;
    release_active_lease();
}

void Service::release_active_lease() {
    if (broker_ != nullptr && lease_ != CALC_INVALID_ACCESSORY_LEASE) {
        static_cast<void>(broker_->release_lease(lease_));
    }
    lease_ = CALC_INVALID_ACCESSORY_LEASE;
}

}  // namespace calc::infrared_model
