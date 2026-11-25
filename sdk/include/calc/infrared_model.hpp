#ifndef CALC_INFRARED_MODEL_HPP
#define CALC_INFRARED_MODEL_HPP

#include <calc/accessory_io.hpp>
#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace calc::infrared_model {

constexpr std::size_t maximum_durations = 512U;

struct CaptureFixture {
    std::uint32_t carrier_hz{};
    std::uint32_t quality_per_mille{};
    std::uint32_t flags{};
    std::array<std::uint32_t, maximum_durations> durations{};
    std::size_t duration_count{};
};

struct Trace {
    std::uint32_t kind{};
    std::uint32_t terminal_state{};
    CalcResult result{CALC_OK};
    std::uint32_t carrier_hz{};
    std::uint32_t duty_per_mille{};
    std::uint32_t repeat_count{};
    std::uint32_t inter_frame_gap_microseconds{};
    bool emitter_off{true};
    std::array<std::uint32_t, maximum_durations> initial{};
    std::size_t initial_count{};
    std::array<std::uint32_t, maximum_durations> repeat{};
    std::size_t repeat_duration_count{};
};

class Service final {
public:
    CalcResult configure(accessory::Broker& broker,
                         CalcAccessoryEndpointId transmit_endpoint,
                         CalcAccessoryEndpointId capture_endpoint,
                         const CalcInfraredLimits& limits);
    CalcResult set_capture_fixture(std::uint32_t carrier_hz,
                                   std::uint32_t quality_per_mille,
                                   std::uint32_t flags,
                                   std::span<const std::uint32_t> durations);
    void clear_capture_fixture();

    [[nodiscard]] const CalcInfraredLimits& limits() const { return limits_; }
    [[nodiscard]] bool available() const { return broker_ != nullptr; }
    [[nodiscard]] bool emitter_on() const { return emitter_on_; }
    [[nodiscard]] const Trace& last_trace() const { return trace_; }

    CalcResult request_transmit(const CalcInfraredTransmitRequest& request,
                                CalcInfraredHandle& handle);
    CalcResult request_capture(const CalcInfraredCaptureRequest& request,
                               CalcInfraredHandle& handle);
    CalcResult status(CalcInfraredHandle handle, CalcInfraredStatus& status);
    CalcResult read_capture(CalcInfraredHandle handle,
                            std::uint32_t* durations_microseconds,
                            std::size_t capacity,
                            std::size_t& duration_count) const;
    CalcResult cancel(CalcInfraredHandle handle);
    CalcResult release(CalcInfraredHandle handle);
    void reset();

private:
    [[nodiscard]] static bool terminal(std::uint32_t state);
    [[nodiscard]] static std::uint32_t next_nonzero(std::uint32_t value);
    CalcResult validate_durations(const std::uint32_t* durations,
                                  std::size_t count,
                                  std::uint64_t& total,
                                  std::uint64_t& marks) const;
    CalcResult poll();
    void finish(std::uint32_t state, CalcResult result);
    void release_active_lease();

    accessory::Broker* broker_{};
    CalcAccessoryEndpointId transmit_endpoint_{};
    CalcAccessoryEndpointId capture_endpoint_{};
    CalcInfraredLimits limits_{};
    CaptureFixture fixture_{};
    Trace trace_{};

    CalcInfraredHandle handle_{};
    std::uint32_t next_handle_{};
    std::uint32_t kind_{};
    std::uint32_t state_{};
    CalcResult result_{CALC_OK};
    std::uint32_t status_flags_{};
    CalcAccessoryLease lease_{};
    bool emitter_on_{};

    std::uint32_t carrier_hz_{};
    std::uint32_t duty_per_mille_{};
    std::uint32_t quality_per_mille_{};
    std::uint32_t repeat_count_{};
    std::uint32_t repeats_completed_{};
    std::uint32_t inter_frame_gap_microseconds_{};
    std::uint32_t capture_maximum_{};
    std::uint64_t elapsed_microseconds_{};
    std::array<std::uint32_t, maximum_durations> initial_{};
    std::size_t initial_count_{};
    std::size_t initial_index_{};
    std::array<std::uint32_t, maximum_durations> repeat_{};
    std::size_t repeat_duration_count_{};
    std::size_t repeat_index_{};
    bool repeat_gap_pending_{};
    std::array<std::uint32_t, maximum_durations> capture_{};
    std::size_t capture_count_{};
    std::size_t observed_capture_count_{};
};

CalcInfraredLimits simulator_limits();

}  // namespace calc::infrared_model

#endif
