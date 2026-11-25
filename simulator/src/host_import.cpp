#include "host_import.hpp"

#include <calc/scoped_path.hpp>
#include <calc/network_transfer.hpp>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <io.h>
#include <string>
#include <system_error>
#include <vector>

namespace picoos::sim {
namespace {

CalcResult error_result(const std::error_code& error) {
    if (!error) return CALC_OK;
    if (error == std::errc::no_such_file_or_directory) return CALC_ERROR_NOT_FOUND;
    if (error == std::errc::file_exists) return CALC_ERROR_ALREADY_EXISTS;
    if (error == std::errc::permission_denied) return CALC_ERROR_PERMISSION_DENIED;
    if (error == std::errc::no_space_on_device) return CALC_ERROR_NO_SPACE;
    return CALC_ERROR_IO;
}

std::filesystem::path from_view(const std::string_view path) {
    std::u8string utf8;
    utf8.reserve(path.size());
    for (const unsigned char byte : path) utf8.push_back(static_cast<char8_t>(byte));
    return std::filesystem::path(utf8);
}

bool valid_relative(const std::string_view path, const bool allow_empty) {
    if (path.empty()) return allow_empty;
    std::array<char, calc::files::maximum_scoped_path + 1U> scratch{};
    std::size_t length{};
    return calc::files::make_scoped_path({}, path, scratch.data(), scratch.size(), length) ==
           calc::files::ScopedPathError::none;
}

struct ListedEntry {
    std::string name;
    std::uint64_t size{};
    calc::network_import::EntryKind kind{calc::network_import::EntryKind::file};
};

}  // namespace

HostImport::~HostImport() { end(); }

CalcResult HostImport::begin(const std::filesystem::path& destination_root,
                             const std::filesystem::path& remote_root) {
    end();
    std::error_code error;
    if (!std::filesystem::is_directory(destination_root, error))
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;
    destination_root_ = std::filesystem::canonical(destination_root, error);
    if (error) return error_result(error);
    if (!std::filesystem::is_directory(remote_root, error))
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;
    remote_root_ = std::filesystem::canonical(remote_root, error);
    if (error) return error_result(error);
    destination_root_utf8_ = destination_root_.generic_string();
    remote_root_utf8_ = remote_root_.generic_string();
    if (destination_root_utf8_.size() > calc::files::maximum_scoped_path ||
        remote_root_utf8_.size() > calc::files::maximum_scoped_path) {
        end();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    active_ = true;
    return CALC_OK;
}

void HostImport::end() {
    close_files();
    remove_temporary();
    job_.reclaim();
    destination_root_.clear();
    remote_root_.clear();
    final_path_.clear();
    destination_root_utf8_.clear();
    remote_root_utf8_.clear();
    local_relative_.clear();
    failure_after_ = no_injected_failure;
    active_ = false;
}

CalcResult HostImport::validate_existing_path(const std::filesystem::path& root,
                                              const std::filesystem::path& path) const {
    std::filesystem::path current = root;
    for (const auto& component : path.lexically_relative(root)) {
        current /= component;
        std::error_code error;
        const auto status = std::filesystem::symlink_status(current, error);
        if (error) return error_result(error);
        if (std::filesystem::is_symlink(status)) return CALC_ERROR_PERMISSION_DENIED;
    }
    return CALC_OK;
}

CalcResult HostImport::scoped_remote(const std::string_view relative,
                                     std::filesystem::path& output) const {
    if (!active_ || !valid_relative(relative, false)) return CALC_ERROR_INVALID_ARGUMENT;
    std::array<char, calc::files::maximum_scoped_path + 1U> full{};
    std::size_t length{};
    if (calc::files::make_scoped_path(remote_root_utf8_, relative, full.data(), full.size(),
                                      length) != calc::files::ScopedPathError::none)
        return CALC_ERROR_INVALID_ARGUMENT;
    output = from_view({full.data(), length});
    return validate_existing_path(remote_root_, output);
}

CalcResult HostImport::scoped_local_directory(const std::string_view relative,
                                              std::filesystem::path& output) const {
    if (!active_ || !valid_relative(relative, true)) return CALC_ERROR_INVALID_ARGUMENT;
    if (relative.empty()) {
        output = destination_root_;
        return CALC_OK;
    }
    std::array<char, calc::files::maximum_scoped_path + 1U> full{};
    std::size_t length{};
    if (calc::files::make_scoped_path(destination_root_utf8_, relative, full.data(),
                                      full.size(), length) !=
        calc::files::ScopedPathError::none)
        return CALC_ERROR_INVALID_ARGUMENT;
    output = from_view({full.data(), length});
    return validate_existing_path(destination_root_, output);
}

CalcResult HostImport::list(const std::string_view relative, const std::size_t offset,
                            const std::span<calc::network_import::Entry> entries,
                            std::size_t& count, bool& more) const {
    count = 0U;
    more = false;
    std::filesystem::path directory;
    CalcResult result = CALC_OK;
    if (relative.empty()) {
        directory = remote_root_;
    } else {
        result = scoped_remote(relative, directory);
        if (result != CALC_OK) return result;
    }
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error))
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;

    std::vector<ListedEntry> listed;
    for (std::filesystem::directory_iterator iterator(directory, error), end;
         !error && iterator != end; iterator.increment(error)) {
        const auto status = iterator->symlink_status(error);
        if (error) break;
        if (std::filesystem::is_symlink(status)) continue;
        ListedEntry entry{};
        entry.name = iterator->path().filename().generic_string();
        if (entry.name.empty() || entry.name.size() > calc::network_import::maximum_entry_name)
            continue;
        if (std::filesystem::is_directory(status)) {
            entry.kind = calc::network_import::EntryKind::directory;
        } else if (std::filesystem::is_regular_file(status)) {
            if (calc::network_transfer::reserved_staging_name(entry.name)) continue;
            entry.kind = calc::network_import::EntryKind::file;
            entry.size = iterator->file_size(error);
            if (error) break;
        } else {
            continue;
        }
        listed.push_back(std::move(entry));
    }
    if (error) return error_result(error);
    std::sort(listed.begin(), listed.end(), [](const ListedEntry& left,
                                               const ListedEntry& right) {
        if (left.kind != right.kind)
            return left.kind == calc::network_import::EntryKind::directory;
        return left.name < right.name;
    });
    if (offset > listed.size()) return CALC_ERROR_INVALID_ARGUMENT;
    count = std::min(entries.size(), listed.size() - offset);
    for (std::size_t index = 0U; index < count; ++index) {
        const ListedEntry& source = listed[offset + index];
        auto& destination = entries[index];
        destination = {};
        std::memcpy(destination.name.data(), source.name.data(), source.name.size());
        destination.name[source.name.size()] = '\0';
        destination.length = source.name.size();
        destination.size = source.size;
        destination.kind = source.kind;
    }
    more = offset + count < listed.size();
    return CALC_OK;
}

CalcResult HostImport::find_first_file(std::string& relative) const {
    relative.clear();
    if (!active_) return CALC_ERROR_INVALID_STATE;
    std::error_code error;
    const auto options = std::filesystem::directory_options::skip_permission_denied;
    for (std::filesystem::recursive_directory_iterator iterator(remote_root_, options, error), end;
         !error && iterator != end; iterator.increment(error)) {
        if (iterator.depth() >= 8 && iterator->is_directory(error))
            iterator.disable_recursion_pending();
        if (error) break;
        const auto status = iterator->symlink_status(error);
        if (error) break;
        if (std::filesystem::is_symlink(status)) {
            if (std::filesystem::is_directory(status)) iterator.disable_recursion_pending();
            continue;
        }
        if (!std::filesystem::is_regular_file(status)) continue;
        if (calc::network_transfer::reserved_staging_name(
                iterator->path().filename().generic_string()))
            continue;
        const std::string candidate = iterator->path().lexically_relative(remote_root_)
                                          .generic_string();
        if (candidate.size() <= calc::files::maximum_relative_path &&
            (relative.empty() || candidate < relative))
            relative = candidate;
    }
    if (error) return error_result(error);
    return relative.empty() ? CALC_ERROR_NOT_FOUND : CALC_OK;
}

CalcResult HostImport::start(const std::string_view remote_relative,
                             const std::string_view local_directory) {
    if (!active_) return CALC_ERROR_INVALID_STATE;
    if (job_.status().state != calc::network_import::State::idle)
        return CALC_ERROR_INVALID_STATE;

    std::filesystem::path source_path;
    CalcResult result = scoped_remote(remote_relative, source_path);
    if (result != CALC_OK) return result;
    std::filesystem::path directory;
    result = scoped_local_directory(local_directory, directory);
    if (result != CALC_OK) return result;
    std::error_code error;
    if (!std::filesystem::is_regular_file(source_path, error))
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;
    if (!std::filesystem::is_directory(directory, error))
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;
    const std::uintmax_t size = std::filesystem::file_size(source_path, error);
    if (error) return error_result(error);

    const std::string filename = source_path.filename().generic_string();
    if (filename.empty() || filename.size() > calc::network_import::maximum_entry_name)
        return CALC_ERROR_INVALID_ARGUMENT;
    local_relative_.assign(local_directory);
    if (!local_relative_.empty()) local_relative_.push_back('/');
    local_relative_.append(filename);
    if (local_relative_.size() > calc::files::maximum_relative_path) {
        local_relative_.clear();
        return CALC_ERROR_NO_SPACE;
    }
    final_path_ = directory / source_path.filename();
    temporary_path_ = directory / L".picoos-import.part";
    if (std::filesystem::exists(final_path_, error)) {
        final_path_.clear();
        temporary_path_.clear();
        local_relative_.clear();
        return error ? error_result(error) : CALC_ERROR_ALREADY_EXISTS;
    }
    if (error) return error_result(error);
    const auto temp_status = std::filesystem::symlink_status(temporary_path_, error);
    if (!error && std::filesystem::is_symlink(temp_status)) return CALC_ERROR_PERMISSION_DENIED;
    if (!error && std::filesystem::exists(temp_status)) {
        if (!std::filesystem::remove(temporary_path_, error) || error)
            return error ? error_result(error) : CALC_ERROR_IO;
    } else if (error != std::errc::no_such_file_or_directory) {
        return error_result(error);
    }

    if (_wfopen_s(&source_, source_path.c_str(), L"rb") != 0 || source_ == nullptr)
        return errno == EACCES ? CALC_ERROR_PERMISSION_DENIED : CALC_ERROR_IO;
    if (_wfopen_s(&destination_, temporary_path_.c_str(), L"w+b") != 0 ||
        destination_ == nullptr) {
        close_files();
        return errno == EACCES ? CALC_ERROR_PERMISSION_DENIED : CALC_ERROR_IO;
    }
    result = job_.begin(static_cast<std::uint64_t>(size));
    if (result != CALC_OK) {
        close_files();
        remove_temporary();
    }
    return result;
}

CalcResult HostImport::poll() {
    using calc::network_import::State;
    const State state = job_.status().state;
    if (state == State::connecting) return job_.connected();
    if (state == State::transferring) {
        const auto status = job_.status();
        if (status.bytes_transferred >= failure_after_) return fail(CALC_ERROR_IO);
        const std::uint64_t remaining = status.bytes_total - status.bytes_transferred;
        if (remaining == 0U) {
            const bool synced = std::fflush(destination_) == 0 &&
                                _commit(_fileno(destination_)) == 0;
            const bool source_closed = std::fclose(source_) == 0;
            source_ = nullptr;
            const bool destination_closed = std::fclose(destination_) == 0;
            destination_ = nullptr;
            if (!synced || !source_closed || !destination_closed) return fail(CALC_ERROR_IO);
            return job_.begin_publish();
        }
        std::size_t amount = static_cast<std::size_t>(
            std::min<std::uint64_t>(remaining, transfer_chunk));
        if (failure_after_ != no_injected_failure) {
            amount = static_cast<std::size_t>(std::min<std::uint64_t>(
                amount, failure_after_ - status.bytes_transferred));
            if (amount == 0U) return fail(CALC_ERROR_IO);
        }
        std::array<std::byte, transfer_chunk> buffer{};
        const std::size_t read = std::fread(buffer.data(), 1U, amount, source_);
        if (read != amount || std::ferror(source_) != 0) return fail(CALC_ERROR_IO);
        const std::size_t written = std::fwrite(buffer.data(), 1U, read, destination_);
        if (written != read) return fail(errno == ENOSPC ? CALC_ERROR_NO_SPACE : CALC_ERROR_IO);
        return job_.advance(written);
    }
    if (state == State::publishing) {
        std::error_code error;
        if (std::filesystem::exists(final_path_, error))
            return fail(error ? error_result(error) : CALC_ERROR_ALREADY_EXISTS);
        if (error) return fail(error_result(error));
        std::filesystem::rename(temporary_path_, final_path_, error);
        if (error) return fail(error_result(error));
        temporary_path_.clear();
        return job_.complete();
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult HostImport::cancel() {
    if (!job_.active()) return CALC_ERROR_INVALID_STATE;
    close_files();
    remove_temporary();
    return job_.cancel();
}

CalcResult HostImport::release() {
    const CalcResult result = job_.release();
    if (result == CALC_OK) {
        final_path_.clear();
        temporary_path_.clear();
        local_relative_.clear();
    }
    return result;
}

void HostImport::close_files() {
    if (source_ != nullptr) {
        static_cast<void>(std::fclose(source_));
        source_ = nullptr;
    }
    if (destination_ != nullptr) {
        static_cast<void>(std::fclose(destination_));
        destination_ = nullptr;
    }
}

void HostImport::remove_temporary() {
    if (temporary_path_.empty()) return;
    std::error_code error;
    static_cast<void>(std::filesystem::remove(temporary_path_, error));
    temporary_path_.clear();
}

CalcResult HostImport::fail(const CalcResult result) {
    close_files();
    remove_temporary();
    const CalcResult transition = job_.fail(result);
    return transition == CALC_OK ? result : transition;
}

}  // namespace picoos::sim
