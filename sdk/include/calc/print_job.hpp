#ifndef CALC_PRINT_JOB_HPP
#define CALC_PRINT_JOB_HPP

#include <calc/api.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace calc::print {

enum class JobState : std::uint8_t {
    idle,
    sending,
    completed,
    failed,
    cancelled,
};

struct JobStatus {
    JobState state{JobState::idle};
    CalcResult result{CALC_ERROR_INVALID_STATE};
    std::uint64_t bytes_sent{};
    std::uint64_t bytes_total{};
};

struct Source {
    void* context{};
    CalcResult (*read)(void* context, std::uint64_t offset, void* destination,
                       std::size_t capacity, std::size_t* bytes_read){};
};

struct Transport {
    void* context{};
    CalcResult (*write)(void* context, const void* data, std::size_t size,
                        std::size_t* bytes_written){};
};

inline constexpr std::size_t spool_chunk_bytes = 2048U;

/*
 * Fixed-memory print spool pump. The OS opens and owns the Wi-Fi/9100
 * connection, then calls pump repeatedly. One call performs at most one source
 * read and one transport write, keeping foreground latency and RAM bounded.
 */
class Job final {
public:
    [[nodiscard]] CalcResult begin(std::uint64_t bytes_total, Source source,
                                   Transport transport);
    [[nodiscard]] CalcResult pump();
    [[nodiscard]] CalcResult cancel();
    [[nodiscard]] CalcResult release();
    void reclaim();

    [[nodiscard]] JobStatus status() const { return status_; }
    [[nodiscard]] bool active() const { return status_.state == JobState::sending; }
    [[nodiscard]] bool terminal() const;

private:
    [[nodiscard]] CalcResult fail(CalcResult result);

    Source source_{};
    Transport transport_{};
    std::array<std::uint8_t, spool_chunk_bytes> buffer_{};
    std::size_t buffered_{};
    std::size_t buffer_offset_{};
    JobStatus status_{};
};

}  // namespace calc::print

#endif
