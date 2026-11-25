#include <calc/print_job.hpp>

#include <algorithm>
#include <limits>

namespace calc::print {

CalcResult Job::begin(const std::uint64_t bytes_total, const Source source,
                      const Transport transport) {
    if (status_.state != JobState::idle) return CALC_ERROR_INVALID_STATE;
    if (bytes_total == 0U || source.read == nullptr || transport.write == nullptr)
        return CALC_ERROR_INVALID_ARGUMENT;
    source_ = source;
    transport_ = transport;
    buffered_ = 0U;
    buffer_offset_ = 0U;
    status_ = {JobState::sending, CALC_ERROR_WOULD_BLOCK, 0U, bytes_total};
    return CALC_OK;
}

CalcResult Job::pump() {
    if (!active()) return CALC_ERROR_INVALID_STATE;
    if (buffer_offset_ == buffered_) {
        buffered_ = 0U;
        buffer_offset_ = 0U;
        const std::uint64_t remaining = status_.bytes_total - status_.bytes_sent;
        if (remaining == 0U) {
            status_.state = JobState::completed;
            status_.result = CALC_OK;
            return CALC_OK;
        }
        const std::size_t capacity = static_cast<std::size_t>(
            std::min<std::uint64_t>(remaining, buffer_.size()));
        std::size_t read{};
        const CalcResult read_result = source_.read(source_.context, status_.bytes_sent,
                                                    buffer_.data(), capacity, &read);
        if (read_result == CALC_ERROR_WOULD_BLOCK) return read_result;
        if (read_result != CALC_OK) return fail(read_result);
        if (read == 0U || read > capacity || read > remaining) return fail(CALC_ERROR_IO);
        buffered_ = read;
    }

    std::size_t written{};
    const CalcResult write_result = transport_.write(
        transport_.context, buffer_.data() + buffer_offset_, buffered_ - buffer_offset_,
        &written);
    if (write_result == CALC_ERROR_WOULD_BLOCK) return write_result;
    if (write_result != CALC_OK) return fail(write_result);
    if (written == 0U || written > buffered_ - buffer_offset_) return fail(CALC_ERROR_IO);
    buffer_offset_ += written;
    status_.bytes_sent += written;
    if (status_.bytes_sent > status_.bytes_total) return fail(CALC_ERROR_IO);
    if (status_.bytes_sent == status_.bytes_total && buffer_offset_ == buffered_) {
        status_.state = JobState::completed;
        status_.result = CALC_OK;
    }
    return CALC_OK;
}

CalcResult Job::cancel() {
    if (!active()) return CALC_ERROR_INVALID_STATE;
    status_.state = JobState::cancelled;
    status_.result = CALC_ERROR_CANCELLED;
    return CALC_OK;
}

CalcResult Job::release() {
    if (!terminal()) return CALC_ERROR_INVALID_STATE;
    reclaim();
    return CALC_OK;
}

void Job::reclaim() {
    source_ = {};
    transport_ = {};
    buffer_ = {};
    buffered_ = 0U;
    buffer_offset_ = 0U;
    status_ = {};
}

bool Job::terminal() const {
    return status_.state == JobState::completed || status_.state == JobState::failed ||
           status_.state == JobState::cancelled;
}

CalcResult Job::fail(const CalcResult result) {
    status_.state = JobState::failed;
    status_.result = result < CALC_OK ? result : static_cast<CalcResult>(CALC_ERROR_IO);
    return status_.result;
}

}  // namespace calc::print
