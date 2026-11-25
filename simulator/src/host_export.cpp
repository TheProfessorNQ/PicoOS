#include "host_export.hpp"

#include <calc/scoped_path.hpp>

#include <algorithm>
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

bool valid_filename(const std::string_view filename) {
    if (filename.empty() || filename.size() > maximum_export_filename ||
        filename.find('/') != std::string_view::npos) {
        return false;
    }
    std::array<char, calc::files::maximum_scoped_path + 1U> scratch{};
    std::size_t length{};
    return calc::files::make_scoped_path({}, filename, scratch.data(), scratch.size(), length) ==
           calc::files::ScopedPathError::none;
}

}  // namespace

HostExport::~HostExport() { end(); }

CalcResult HostExport::begin(const std::filesystem::path& source_root,
                             const std::filesystem::path& export_root) {
    end();
    std::error_code error;
    if (!std::filesystem::is_directory(source_root, error)) {
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;
    }
    source_root_ = std::filesystem::canonical(source_root, error);
    if (error) return error_result(error);
    std::filesystem::create_directories(export_root, error);
    if (error) return error_result(error);
    export_root_ = std::filesystem::canonical(export_root, error);
    if (error) return error_result(error);
    source_root_utf8_ = source_root_.generic_string();
    export_root_utf8_ = export_root_.generic_string();
    if (source_root_utf8_.size() > calc::files::maximum_scoped_path ||
        export_root_utf8_.size() > calc::files::maximum_scoped_path) {
        end();
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    active_ = true;
    return CALC_OK;
}

void HostExport::end() {
    close_files();
    remove_temporary();
    job_.reclaim();
    source_root_.clear();
    export_root_.clear();
    final_path_.clear();
    source_root_utf8_.clear();
    export_root_utf8_.clear();
    failure_after_ = no_injected_failure;
    active_ = false;
}

CalcResult HostExport::validate_existing_path(const std::filesystem::path& root,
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

CalcResult HostExport::scoped_source(const std::string_view relative,
                                     std::filesystem::path& output) const {
    if (!active_) return CALC_ERROR_INVALID_STATE;
    std::array<char, calc::files::maximum_scoped_path + 1U> full{};
    std::size_t full_length{};
    if (calc::files::make_scoped_path(source_root_utf8_, relative, full.data(), full.size(),
                                      full_length) != calc::files::ScopedPathError::none) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    output = from_view({full.data(), full_length});
    return validate_existing_path(source_root_, output);
}

CalcResult HostExport::scoped_directory(const std::string_view relative,
                                        std::filesystem::path& output) const {
    if (!active_) return CALC_ERROR_INVALID_STATE;
    if (relative.empty()) {
        output = export_root_;
        return CALC_OK;
    }
    std::array<char, calc::files::maximum_scoped_path + 1U> full{};
    std::size_t full_length{};
    if (calc::files::make_scoped_path(export_root_utf8_, relative, full.data(), full.size(),
                                      full_length) != calc::files::ScopedPathError::none) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    output = from_view({full.data(), full_length});
    return validate_existing_path(export_root_, output);
}

CalcResult HostExport::list_directories(const std::string_view relative, const std::size_t offset,
                                        const std::span<ExportDirectoryEntry> entries,
                                        std::size_t& count, bool& more) const {
    count = 0U;
    more = false;
    std::filesystem::path directory;
    const CalcResult scoped = scoped_directory(relative, directory);
    if (scoped != CALC_OK) return scoped;
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) {
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;
    }
    std::vector<std::string> names;
    for (std::filesystem::directory_iterator iterator(directory, error), end;
         !error && iterator != end; iterator.increment(error)) {
        const auto status = iterator->symlink_status(error);
        if (error) break;
        if (!std::filesystem::is_directory(status) || std::filesystem::is_symlink(status)) continue;
        const std::string name = iterator->path().filename().generic_string();
        if (name.size() > calc::network_export::maximum_directory_name) {
            return CALC_ERROR_NO_SPACE;
        }
        names.push_back(name);
    }
    if (error) return error_result(error);
    std::sort(names.begin(), names.end());
    if (offset > names.size()) return CALC_ERROR_INVALID_ARGUMENT;
    count = std::min(entries.size(), names.size() - offset);
    for (std::size_t index = 0U; index < count; ++index) {
        const std::string& name = names[offset + index];
        std::memcpy(entries[index].name.data(), name.data(), name.size());
        entries[index].name[name.size()] = '\0';
        entries[index].length = name.size();
    }
    more = offset + count < names.size();
    return CALC_OK;
}

CalcResult HostExport::start(const std::string_view source_relative,
                             const std::string_view destination_directory,
                             const std::string_view proposed_filename) {
    if (!active_) return CALC_ERROR_INVALID_STATE;
    if (job_.status().state != calc::network_export::State::idle)
        return CALC_ERROR_INVALID_STATE;
    if (!valid_filename(proposed_filename)) return CALC_ERROR_INVALID_ARGUMENT;

    std::filesystem::path source_path;
    CalcResult result = scoped_source(source_relative, source_path);
    if (result != CALC_OK) return result;
    std::filesystem::path directory;
    result = scoped_directory(destination_directory, directory);
    if (result != CALC_OK) return result;

    std::error_code error;
    if (!std::filesystem::is_regular_file(source_path, error)) {
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;
    }
    if (!std::filesystem::is_directory(directory, error)) {
        return error ? error_result(error) : CALC_ERROR_NOT_FOUND;
    }
    const std::uintmax_t size = std::filesystem::file_size(source_path, error);
    if (error) return error_result(error);

    final_path_ = directory / from_view(proposed_filename);
    temporary_path_ = directory / from_view(std::string(".picoos-") +
                                             std::string(proposed_filename) + ".part");
    if (std::filesystem::exists(final_path_, error)) {
        final_path_.clear();
        temporary_path_.clear();
        return error ? error_result(error) : CALC_ERROR_ALREADY_EXISTS;
    }
    if (error) return error_result(error);
    const auto temporary_status = std::filesystem::symlink_status(temporary_path_, error);
    if (!error && std::filesystem::is_symlink(temporary_status)) {
        final_path_.clear();
        temporary_path_.clear();
        return CALC_ERROR_PERMISSION_DENIED;
    }
    if (!error && std::filesystem::exists(temporary_status)) {
        if (!std::filesystem::remove(temporary_path_, error) || error) {
            final_path_.clear();
            temporary_path_.clear();
            return error ? error_result(error) : CALC_ERROR_IO;
        }
    } else if (error != std::errc::no_such_file_or_directory) {
        return error_result(error);
    }

    if (_wfopen_s(&source_, source_path.c_str(), L"rb") != 0 || source_ == nullptr) {
        final_path_.clear();
        temporary_path_.clear();
        return errno == EACCES ? CALC_ERROR_PERMISSION_DENIED : CALC_ERROR_IO;
    }
    if (_wfopen_s(&destination_, temporary_path_.c_str(), L"w+b") != 0 ||
        destination_ == nullptr) {
        close_files();
        final_path_.clear();
        temporary_path_.clear();
        return errno == EACCES ? CALC_ERROR_PERMISSION_DENIED : CALC_ERROR_IO;
    }
    result = job_.begin(static_cast<std::uint64_t>(size));
    if (result != CALC_OK) {
        close_files();
        remove_temporary();
    }
    return result;
}

CalcResult HostExport::poll() {
    using calc::network_export::State;
    const State state = job_.status().state;
    if (state == State::connecting) return job_.connected();
    if (state == State::transferring) {
        auto status = job_.status();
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
        if (std::filesystem::exists(final_path_, error)) {
            return fail(error ? error_result(error) : CALC_ERROR_ALREADY_EXISTS);
        }
        if (error) return fail(error_result(error));
        std::filesystem::rename(temporary_path_, final_path_, error);
        if (error) return fail(error_result(error));
        temporary_path_.clear();
        return job_.complete();
    }
    return CALC_ERROR_INVALID_STATE;
}

CalcResult HostExport::cancel() {
    if (!job_.active()) return CALC_ERROR_INVALID_STATE;
    close_files();
    remove_temporary();
    return job_.cancel();
}

CalcResult HostExport::release() {
    const CalcResult result = job_.release();
    if (result == CALC_OK) {
        final_path_.clear();
        temporary_path_.clear();
    }
    return result;
}

void HostExport::close_files() {
    if (source_ != nullptr) {
        static_cast<void>(std::fclose(source_));
        source_ = nullptr;
    }
    if (destination_ != nullptr) {
        static_cast<void>(std::fclose(destination_));
        destination_ = nullptr;
    }
}

void HostExport::remove_temporary() {
    if (temporary_path_.empty()) return;
    std::error_code error;
    static_cast<void>(std::filesystem::remove(temporary_path_, error));
    temporary_path_.clear();
}

CalcResult HostExport::fail(const CalcResult result) {
    close_files();
    remove_temporary();
    const CalcResult transition = job_.fail(result);
    return transition == CALC_OK ? result : transition;
}

}  // namespace picoos::sim
