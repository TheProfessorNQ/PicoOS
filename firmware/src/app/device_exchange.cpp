#include "app/device_exchange.hpp"

#include <pico/stdlib.h>

#include <algorithm>
#include <cstring>
#include <cstdio>

namespace calc::app {

CalcResult DeviceExchange::join(const std::string_view directory,
                                const std::string_view name,
                                const std::span<char> output,
                                std::size_t& length) {
    length = 0U;
    if (output.empty() || name.empty() || name == "." || name == ".." ||
        name.find('/') != std::string_view::npos ||
        name.find('\\') != std::string_view::npos ||
        name.find('\0') != std::string_view::npos)
        return CALC_ERROR_INVALID_ARGUMENT;
    const std::size_t separator = directory.empty() ? 0U : 1U;
    if (directory.size() + separator + name.size() >= output.size())
        return CALC_ERROR_NO_SPACE;
    if (!directory.empty()) {
        network_export::DestinationPath checked;
        if (checked.set(directory) != CALC_OK) return CALC_ERROR_INVALID_ARGUMENT;
        std::memcpy(output.data(), directory.data(), directory.size());
        length = directory.size();
        output[length++] = '/';
    }
    std::memcpy(output.data() + static_cast<std::ptrdiff_t>(length), name.data(), name.size());
    length += name.size();
    output[length] = '\0';
    network_export::DestinationPath checked;
    return checked.set({output.data(), length});
}

std::string_view DeviceExchange::basename(const std::string_view path) {
    const std::size_t separator = path.find_last_of('/');
    return separator == std::string_view::npos ? path : path.substr(separator + 1U);
}

std::string_view DeviceExchange::location_name(const std::size_t row) const {
    if (row == 0U) return "Shared";
    const std::size_t index = row - 1U;
    return index < shares_.catalog().count
        ? shares_.catalog().profiles[index].name_text() : std::string_view{};
}

CalcResult DeviceExchange::activate(const ExchangeLocation location,
                                    const std::atomic_bool& cancelled) {
    if (cancelled.load(std::memory_order_acquire)) return CALC_ERROR_CANCELLED;
    if (copy_.status().state != network_export::State::idle)
        return CALC_ERROR_RESOURCE_BUSY;
    const auto ended = end_provider();
    if (ended != CALC_OK) return ended;
    if (location.kind == ExchangeProviderKind::shared) {
        provider_ = shared_.endpoint();
        provider_active_ = true;
        return CALC_OK;
    }
    if (smb_ == nullptr || location.profile_index >= shares_.catalog().count)
        return CALC_ERROR_NOT_FOUND;
    const CalcResult connected = smb_->connect(shares_.catalog().profiles[location.profile_index],
                                              &cancelled);
    if (connected != CALC_OK) return connected;
    provider_ = smb_->exchange_endpoint();
    provider_active_ = true;
    return CALC_OK;
}

CalcResult DeviceExchange::validate_export_source(const std::string_view path) {
    if (path.empty() || path.find('\0') != std::string_view::npos)
        return CALC_ERROR_INVALID_ARGUMENT;
    network_transfer::FileInfo info{};
    network_transfer::Endpoint endpoint = files_.exchange_endpoint();
    const CalcResult result = endpoint.stat(endpoint.context, path, info);
    if (result != CALC_OK) return result;
    if (!info.exists) return CALC_ERROR_NOT_FOUND;
    return info.directory ? CALC_ERROR_INVALID_ARGUMENT : CALC_OK;
}

CalcResult DeviceExchange::validate_import_directory(const std::string_view path) {
    if (path.find('\0') != std::string_view::npos)
        return CALC_ERROR_INVALID_ARGUMENT;
    network_transfer::FileInfo info{};
    network_transfer::Endpoint endpoint = files_.exchange_endpoint();
    const CalcResult result = endpoint.stat(endpoint.context, path, info);
    if (result != CALC_OK) return result;
    if (!info.exists) return CALC_ERROR_NOT_FOUND;
    return info.directory ? CALC_OK : CALC_ERROR_INVALID_ARGUMENT;
}

CalcResult DeviceExchange::list(const std::string_view relative, const std::size_t offset,
                                const std::span<network_import::Entry> entries,
                                std::size_t& count, bool& more,
                                const bool directories_only, const std::atomic_bool& cancelled) {
    if (cancelled.load(std::memory_order_acquire)) return CALC_ERROR_CANCELLED;
    if (!provider_active_) return CALC_ERROR_INVALID_STATE;
    if (smb_ == nullptr || provider_.context != smb_) {
        return shared_.list(relative, offset, entries, count, more, directories_only);
    }
    std::array<SmbClient::Entry, network_import::picker_page_capacity> source{};
    const std::size_t capacity = std::min(entries.size(), source.size());
    CalcResult result = smb_->list(relative, offset,
                                   std::span(source.data(), capacity), count, more,
                                   directories_only, &cancelled);
    if (result != CALC_OK) return result;
    for (std::size_t index = 0U; index < count; ++index) {
        entries[index] = {};
        std::memcpy(entries[index].name.data(), source[index].name.data(),
                    source[index].length);
        entries[index].name[source[index].length] = '\0';
        entries[index].length = source[index].length;
        entries[index].size = source[index].size;
        entries[index].kind = source[index].kind == SmbClient::EntryKind::directory
            ? network_import::EntryKind::directory : network_import::EntryKind::file;
    }
    return CALC_OK;
}

CalcResult DeviceExchange::start_export(const std::string_view local_source,
                                        const std::string_view destination_directory,
                                        const std::string_view filename) {
    if (!provider_active_) return CALC_ERROR_INVALID_STATE;
    std::size_t final_length{};
    CalcResult result = join(destination_directory, filename, final_path_, final_length);
    if (result != CALC_OK) return result;
    std::array<char, network_import::maximum_entry_name + 32U> temporary_name{};
    constexpr std::string_view prefix = ".picoos-";
    constexpr std::string_view suffix = ".part";
    if (prefix.size() + filename.size() + suffix.size() >= temporary_name.size())
        return CALC_ERROR_NO_SPACE;
    std::size_t temporary_name_length{};
    std::memcpy(temporary_name.data(), prefix.data(), prefix.size());
    temporary_name_length += prefix.size();
    std::memcpy(temporary_name.data() + static_cast<std::ptrdiff_t>(temporary_name_length),
                filename.data(), filename.size());
    temporary_name_length += filename.size();
    std::memcpy(temporary_name.data() + static_cast<std::ptrdiff_t>(temporary_name_length),
                suffix.data(), suffix.size());
    temporary_name_length += suffix.size();
    std::size_t temporary_length{};
    result = join(destination_directory,
                  {temporary_name.data(), temporary_name_length},
                  temporary_path_, temporary_length);
    if (result != CALC_OK) return result;
    imported_path_ = {};
    imported_path_length_ = 0U;
    result = copy_.start(files_.exchange_endpoint(), local_source, provider_,
                         {final_path_.data(), final_length},
                         {temporary_path_.data(), temporary_length});
    publish_progress();
    return result;
}

CalcResult DeviceExchange::start_import(const std::string_view remote_source,
                                        const std::string_view local_directory) {
    if (!provider_active_) return CALC_ERROR_INVALID_STATE;
    const std::string_view filename = basename(remote_source);
    std::size_t final_length{};
    CalcResult result = join(local_directory, filename, final_path_, final_length);
    if (result != CALC_OK) return result;
    if (final_length >= imported_path_.size()) return CALC_ERROR_NO_SPACE;
    std::array<char, network_import::maximum_entry_name + 32U> temporary_name{};
    constexpr std::string_view prefix = ".picoos-import-";
    constexpr std::string_view suffix = ".part";
    if (prefix.size() + filename.size() + suffix.size() >= temporary_name.size())
        return CALC_ERROR_NO_SPACE;
    std::size_t temporary_name_length{};
    std::memcpy(temporary_name.data(), prefix.data(), prefix.size());
    temporary_name_length += prefix.size();
    std::memcpy(temporary_name.data() + static_cast<std::ptrdiff_t>(temporary_name_length),
                filename.data(), filename.size());
    temporary_name_length += filename.size();
    std::memcpy(temporary_name.data() + static_cast<std::ptrdiff_t>(temporary_name_length),
                suffix.data(), suffix.size());
    temporary_name_length += suffix.size();
    std::size_t temporary_length{};
    result = join(local_directory, {temporary_name.data(), temporary_name_length},
                  temporary_path_, temporary_length);
    if (result != CALC_OK) return result;
    result = copy_.start(provider_, remote_source, files_.exchange_endpoint(),
                         {final_path_.data(), final_length},
                         {temporary_path_.data(), temporary_length});
    if (result == CALC_OK) {
        std::memcpy(imported_path_.data(), final_path_.data(), final_length);
        imported_path_[final_length] = '\0';
        imported_path_length_ = final_length;
    }
    publish_progress();
    return result;
}

CalcResult DeviceExchange::poll() {
    const CalcResult result = copy_.poll();
    if (copy_.status().state == network_export::State::completed ||
        copy_.status().state == network_export::State::failed) {
        const auto ended = end_provider();
        if (result == CALC_OK && ended != CALC_OK) return ended;
    }
    return result;
}

void DeviceExchange::publish_progress() {
    mutex_enter_blocking(&progress_mutex_);
    progress_ = copy_.status();
    mutex_exit(&progress_mutex_);
}

network_export::Status DeviceExchange::progress() {
    mutex_enter_blocking(&progress_mutex_);
    const auto result = progress_;
    mutex_exit(&progress_mutex_);
    return result;
}

CalcResult DeviceExchange::run_copy(const std::atomic_bool& cancelled) {
    using network_export::State;
#if defined(PICOOS_STAGE2_VALIDATION)
    const auto started = time_us_64();
    std::uint64_t reported{};
    std::printf("exchange start total=%llu\n",
        static_cast<unsigned long long>(copy_.status().bytes_total));
#endif
    // Start/preflight publishes the initial state before handing ownership here.
    for (;;) {
        const auto current = copy_.status();
        if (current.state != State::connecting && current.state != State::transferring &&
            current.state != State::publishing) {
#if defined(PICOOS_STAGE2_VALIDATION)
            std::printf("exchange done result=%ld state=%u bytes=%llu total=%llu elapsed_ms=%llu\n",
                static_cast<long>(current.result), static_cast<unsigned>(current.state),
                static_cast<unsigned long long>(current.bytes_transferred),
                static_cast<unsigned long long>(current.bytes_total),
                static_cast<unsigned long long>((time_us_64() - started) / 1000U));
#endif
            return current.result;
        }
#if defined(PICOOS_STAGE2_VALIDATION)
        if (current.bytes_transferred - reported >= 262144U) {
            reported = current.bytes_transferred;
            std::printf("exchange progress bytes=%llu total=%llu elapsed_ms=%llu\n",
                static_cast<unsigned long long>(reported),
                static_cast<unsigned long long>(current.bytes_total),
                static_cast<unsigned long long>((time_us_64() - started) / 1000U));
        }
#endif
        if (cancelled.load(std::memory_order_acquire)) {
            static_cast<void>(cancel());
        } else {
            static_cast<void>(poll());
        }
        publish_progress();
        sleep_ms(1U);
    }
}

CalcResult DeviceExchange::cancel() {
    const CalcResult result = copy_.cancel();
    const auto ended = result == CALC_OK ? end_provider() : result;
    publish_progress();
    return ended;
}

CalcResult DeviceExchange::release() {
    const CalcResult result = copy_.release();
    if (result == CALC_OK) {
        const auto ended = end_provider();
        if (ended != CALC_OK) return ended;
        imported_path_ = {};
        imported_path_length_ = 0U;
        publish_progress();
    }
    return result;
}

CalcResult DeviceExchange::reclaim() {
    const auto cleaned = copy_.reclaim();
    if (cleaned != CALC_OK) return cleaned;
    const auto ended = end_provider();
    if (ended != CALC_OK) return ended;
    imported_path_ = {};
    imported_path_length_ = 0U;
    publish_progress();
    return CALC_OK;
}

CalcResult DeviceExchange::end_provider() {
    const auto cleaned = copy_.cleanup();
    if (cleaned != CALC_OK) return cleaned;
    const auto closed = shared_.reset();
    if (closed != CALC_OK) return closed;
    if (smb_ != nullptr && provider_.context == smb_) smb_->disconnect();
    provider_ = {};
    provider_active_ = false;
    return CALC_OK;
}

}  // namespace calc::app
