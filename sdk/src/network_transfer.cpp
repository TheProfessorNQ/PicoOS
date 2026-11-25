#include <calc/network_transfer.hpp>

#include <algorithm>
#include <cstring>
#include <utility>

namespace calc::network_transfer {

bool CopyJob::valid(const Endpoint& endpoint) {
    return endpoint.stat != nullptr && endpoint.open_read != nullptr &&
           endpoint.open_write_new != nullptr && endpoint.read != nullptr &&
           endpoint.write != nullptr && endpoint.flush != nullptr &&
           endpoint.close != nullptr && endpoint.rename != nullptr &&
           endpoint.remove != nullptr;
}

bool CopyJob::copy_path(const std::string_view source,
                        std::array<char, maximum_path + 1U>& destination,
                        std::size_t& length) {
    if (source.empty() || source.size() > maximum_path ||
        source.find('\0') != std::string_view::npos) return false;
    std::memcpy(destination.data(), source.data(), source.size());
    destination[source.size()] = '\0';
    length = source.size();
    return true;
}

std::string_view CopyJob::source_path() const {
    return {source_path_.data(), source_path_length_};
}

std::string_view CopyJob::final_path() const {
    return {final_path_.data(), final_path_length_};
}

std::string_view CopyJob::temporary_path() const {
    return {temporary_path_.data(), temporary_path_length_};
}

CalcResult CopyJob::start(const Endpoint& source, const std::string_view source_path_value,
                          const Endpoint& destination,
                          const std::string_view final_path_value,
                          const std::string_view temporary_path_value) {
    if (job_.status().state != network_export::State::idle)
        return CALC_ERROR_INVALID_STATE;
    if (!valid(source) || !valid(destination) || final_path_value == temporary_path_value ||
        !copy_path(source_path_value, source_path_, source_path_length_) ||
        !copy_path(final_path_value, final_path_, final_path_length_) ||
        !copy_path(temporary_path_value, temporary_path_, temporary_path_length_)) {
        clear();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    source_ = source;
    destination_ = destination;

    FileInfo source_info{};
    CalcResult result = source_.stat(source_.context, source_path(), source_info);
    if (result != CALC_OK) {
        clear();
        return result;
    }
    if (!source_info.exists) {
        clear();
        return CALC_ERROR_NOT_FOUND;
    }
    if (source_info.directory) {
        clear();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    FileInfo final_info{};
    result = destination_.stat(destination_.context, final_path(), final_info);
    if (result != CALC_OK) {
        clear();
        return result;
    }
    if (final_info.exists) {
        clear();
        return CALC_ERROR_ALREADY_EXISTS;
    }
    FileInfo temporary_info{};
    result = destination_.stat(destination_.context, temporary_path(), temporary_info);
    if (result != CALC_OK) {
        clear();
        return result;
    }
    if (temporary_info.exists) {
        if (temporary_info.directory) {
            clear();
            return CALC_ERROR_PERMISSION_DENIED;
        }
        result = destination_.remove(destination_.context, temporary_path());
        if (result != CALC_OK) {
            clear();
            return result;
        }
    }
    result = job_.begin(source_info.size);
    if (result != CALC_OK) clear();
    return result;
}

CalcResult CopyJob::open_files() {
    CalcResult result = source_.open_read(source_.context, source_path(), source_file_);
    if (result != CALC_OK) return fail(result);
    result = destination_.open_write_new(destination_.context, temporary_path(),
                                         destination_file_);
    if (result != CALC_OK) return fail(result);
    owns_temporary_ = true;
    result = job_.connected();
    if (result != CALC_OK) return fail(result);
    return CALC_OK;
}

CalcResult CopyJob::finish_transfer() {
    CalcResult result = destination_.flush(destination_.context, destination_file_);
    if (result != CALC_OK) return fail(result);
    result = source_.close(source_.context, source_file_);
    if (result != CALC_OK) return fail(result);
    result = destination_.close(destination_.context, destination_file_);
    if (result != CALC_OK) return fail(result);
    result = job_.begin_publish();
    if (result != CALC_OK) return fail(result);
    return CALC_OK;
}

CalcResult CopyJob::poll() {
    using network_export::State;
    const State state = job_.status().state;
    if (state == State::connecting) return open_files();
    if (state == State::transferring) {
        const auto progress = job_.status();
        if (buffer_offset_ == buffer_size_) {
            buffer_offset_ = 0U;
            buffer_size_ = 0U;
            const std::uint64_t remaining = progress.bytes_total - progress.bytes_transferred;
            if (remaining == 0U) return finish_transfer();
            const std::size_t capacity = static_cast<std::size_t>(
                std::min<std::uint64_t>(remaining, buffer_.size()));
            CalcResult result = source_.read(source_.context, source_file_,
                                             std::span(buffer_.data(), capacity), buffer_size_);
            if (result != CALC_OK) return fail(result);
            if (buffer_size_ == 0U || buffer_size_ > capacity) return fail(CALC_ERROR_IO);
        }
        std::size_t written{};
        const CalcResult result = destination_.write(
            destination_.context, destination_file_,
            std::span<const std::byte>(buffer_.data() + buffer_offset_,
                                      buffer_size_ - buffer_offset_), written);
        if (result != CALC_OK) return fail(result);
        if (written == 0U || written > buffer_size_ - buffer_offset_)
            return fail(CALC_ERROR_IO);
        buffer_offset_ += written;
        const CalcResult advanced = job_.advance(written);
        if (advanced != CALC_OK) return fail(advanced);
        return CALC_OK;
    }
    if (state == State::publishing) {
        FileInfo final_info{};
        CalcResult result = destination_.stat(destination_.context, final_path(), final_info);
        if (result != CALC_OK) return fail(result);
        if (final_info.exists) return fail(CALC_ERROR_ALREADY_EXISTS);
        result = destination_.rename(destination_.context, temporary_path(), final_path());
        if (result != CALC_OK) return fail(result);
        owns_temporary_ = false;
        return job_.complete();
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult CopyJob::close_files() {
    CalcResult result = CALC_OK;
    for (auto pair : {std::pair{&source_, &source_file_},
                      std::pair{&destination_, &destination_file_}}) {
        if (*pair.second == nullptr) continue;
        auto closed = pair.first->close(pair.first->context, *pair.second);
        if (closed == CALC_OK && *pair.second != nullptr) closed = CALC_ERROR_INVALID_STATE;
        if (result == CALC_OK) result = closed;
    }
    return result;
}

CalcResult CopyJob::remove_temporary() {
    if (!owns_temporary_) return CALC_OK;
    if (destination_file_ != nullptr) return CALC_ERROR_RESOURCE_BUSY;
    FileInfo info{};
    CalcResult result = destination_.stat(destination_.context, temporary_path(), info);
    if (result != CALC_OK) return result;
    if (info.exists) {
        if (info.directory) return CALC_ERROR_PERMISSION_DENIED;
        result = destination_.remove(destination_.context, temporary_path());
        if (result != CALC_OK && result != CALC_ERROR_NOT_FOUND) return result;
    }
    owns_temporary_ = false;
    return CALC_OK;
}

CalcResult CopyJob::cleanup() {
    const auto closed = close_files();
    // Retain both endpoints until all handles close; a provider may own both.
    if (closed == CALC_OK) static_cast<void>(remove_temporary());
    // A disconnected remote can leave an unpublished .part file. That does
    // not keep a local file open or justify blocking all future applications.
    // Next transfer preflight removes that stale staging file before reuse.
    return closed;
}

CalcResult CopyJob::fail(const CalcResult reason) {
    static_cast<void>(cleanup()); // Original failure remains the visible result.
    const CalcResult marked = job_.fail(reason);
    return marked == CALC_OK ? reason : marked;
}

CalcResult CopyJob::cancel() {
    if (!job_.active()) return CALC_ERROR_INVALID_STATE;
    const auto result = cleanup();
    if (result != CALC_OK) {
        static_cast<void>(job_.fail(result));
        return result;
    }
    return job_.cancel();
}

CalcResult CopyJob::release() {
    if (job_.active()) return CALC_ERROR_INVALID_STATE;
    const auto cleaned = cleanup();
    if (cleaned != CALC_OK) return cleaned;
    const CalcResult result = job_.release();
    if (result == CALC_OK) clear();
    return result;
}

CalcResult CopyJob::reclaim() {
    const auto result = cleanup();
    if (result != CALC_OK) {
        if (job_.active()) static_cast<void>(job_.fail(result));
        return result;
    }
    job_.reclaim();
    clear();
    return CALC_OK;
}

void CopyJob::clear() {
    source_ = {};
    destination_ = {};
    source_file_ = nullptr;
    destination_file_ = nullptr;
    owns_temporary_ = false;
    source_path_ = {};
    final_path_ = {};
    temporary_path_ = {};
    source_path_length_ = 0U;
    final_path_length_ = 0U;
    temporary_path_length_ = 0U;
    buffer_size_ = 0U;
    buffer_offset_ = 0U;
}

}  // namespace calc::network_transfer
