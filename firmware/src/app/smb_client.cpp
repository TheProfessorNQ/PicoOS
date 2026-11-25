#include "app/smb_client.hpp"

#include <calc/network_export.hpp>
#include <calc/directory_page.hpp>

#include <algorithm>
#include <climits>
#include <cstring>
#include <cstdio>

#if defined(PICOOS_FREERTOS_RUNTIME)
#include <fcntl.h>
#include <smb2.h>
#include <libsmb2.h>
#include "app/smb_directory_raw.hpp"
#include <lwip/sockets.h>
#include <pico/time.h>

#include <cerrno>

#undef connect
#undef read
#undef write
#undef close
#endif

namespace calc::app {

#if defined(PICOOS_FREERTOS_RUNTIME)
namespace {

CalcResult map_error(const int error) {
    const int code = error < 0 ? -error : error;
    // libsmb2 uses bare -1 for transport/service failures, not just -EPERM.
    // Server access denials map to EACCES; do not label a dead socket as bad login.
    if (code == EACCES) return CALC_ERROR_PERMISSION_DENIED;
    if (code == ENOENT) return CALC_ERROR_NOT_FOUND;
    if (code == EEXIST) return CALC_ERROR_ALREADY_EXISTS;
    if (code == ENOSPC) return CALC_ERROR_NO_SPACE;
    if (code == ENOMEM) return CALC_ERROR_OUT_OF_MEMORY;
    if (code == EINVAL) return CALC_ERROR_INVALID_ARGUMENT;
    if (code == ETIMEDOUT) return CALC_ERROR_TIMEOUT;
    if (code == ETXTBSY || code == EBUSY || code == EDEADLK) return CALC_ERROR_RESOURCE_BUSY;
    return CALC_ERROR_IO;
}

struct Reply {
    bool complete{};
    int status{};
    void* value{};
    static void receive(smb2_context*, int status, void* value, void* data) {
        auto& reply = *static_cast<Reply*>(data);
        reply.status = status;
        reply.value = value;
        reply.complete = true;
    }
};

void trace_failure(smb2_context* context, const char* operation, const int error) {
#if defined(PICOOS_STAGE2_VALIDATION)
    std::printf("smb phase=%s error=%d ntstatus=%08lx\n", operation, error,
        static_cast<unsigned long>(static_cast<std::uint32_t>(smb2_get_nterror(context))));
#else
    static_cast<void>(context);
    static_cast<void>(operation);
    static_cast<void>(error);
#endif
}

void destroy_session(smb2_context* context) {
    // All successful writes are fsynced and file handles closed before ending
    // a session. On failure, no queued traffic may outlive the abandoned job:
    // a graceful TCP close can otherwise retain the server's staging handle
    // behind unacknowledged data and prevent an immediate, explicit retry.
    const int fd = smb2_get_fd(context);
    if (fd >= 0) {
        const linger option{1, 0};
        if (lwip_setsockopt(fd, SOL_SOCKET, SO_LINGER, &option, sizeof(option)) != 0)
            trace_failure(context, "teardown-linger", -errno);
    }
    smb2_destroy_context(context);
}

template<class Response>
CalcResult wait_for_reply(smb2_context* context, const Response& reply,
                          const std::atomic_bool* cancelled,
                          const absolute_time_t deadline) {
    while (!reply.complete) {
        if (cancelled != nullptr && cancelled->load(std::memory_order_acquire))
            return CALC_ERROR_CANCELLED;
        if (time_reached(deadline)) return CALC_ERROR_TIMEOUT;
        const auto fd = smb2_get_fd(context);
        if (fd < 0) return CALC_ERROR_IO;
        pollfd socket{fd, static_cast<short>(smb2_which_events(context)), 0};
        const int ready = lwip_poll(&socket, 1, 50);
        if (ready < 0) return CALC_ERROR_IO;
        if (smb2_service(context, socket.revents) < 0 && !reply.complete) return CALC_ERROR_IO;
    }
    if (reply.status == 0) return CALC_OK;
    // libsmb2 maps an actual SMB login rejection to ECONNREFUSED as well as
    // using that errno for TCP refusal. Distinguish the server's NTSTATUS.
    if (smb2_get_nterror(context) == static_cast<int>(SMB2_STATUS_LOGON_FAILURE))
        return CALC_ERROR_PERMISSION_DENIED;
    return map_error(reply.status);
}

}  // namespace
#endif

bool SmbClient::available() const {
#if defined(PICOOS_FREERTOS_RUNTIME)
    return network_time_.available();
#else
    return false;
#endif
}

SmbClient::~SmbClient() { disconnect(); }

CalcResult SmbClient::failed_operation(const int error) {
#if defined(PICOOS_FREERTOS_RUNTIME)
    const auto result = map_error(error);
    // Further CLOSE/STAT requests on an unusable session only add more timeout
    // waits. Destruction invalidates all its handles and ends pending callbacks
    // while the current operation's buffers still exist. CopyJob will then
    // close its independent local handle and leave any remote staging for retry.
    if (result == CALC_ERROR_IO || result == CALC_ERROR_TIMEOUT) disconnect();
    return result;
#else
    static_cast<void>(error);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

network_transfer::Endpoint SmbClient::exchange_endpoint() {
    return {this, endpoint_stat, endpoint_open_read, endpoint_open_write_new,
            endpoint_read, endpoint_write, endpoint_flush, endpoint_close,
            endpoint_rename, endpoint_remove};
}

CalcResult SmbClient::connect(const shares::Profile& profile, const std::atomic_bool* cancelled) {
#if defined(PICOOS_FREERTOS_RUNTIME)
    if (!shares::valid(profile)) return CALC_ERROR_INVALID_ARGUMENT;
    if (connected()) return CALC_ERROR_RESOURCE_BUSY;
    if(!radio_.acquire(network_time_))return CALC_ERROR_INVALID_STATE;
    const auto ready=network_time_.wait_ready(cancelled);
    if(ready!=CALC_OK){radio_.reset();return ready;}
    smb2_context* context = smb2_init_context();
    if (context == nullptr){radio_.reset();return CALC_ERROR_OUT_OF_MEMORY;}
    smb2_set_timeout(context, 10);
    smb2_set_security_mode(context, SMB2_NEGOTIATE_SIGNING_ENABLED);
    smb2_set_user(context, profile.user.data());
    // libsmb2 6.3 selects anonymous NTLM only for a NULL password. An empty
    // string instead generates a password-based response for a named account.
    smb2_set_password(context, profile.anonymous() ? nullptr : profile.password.data());
    smb2_set_domain(context, profile.domain.data());
    Reply reply{};
#if defined(PICOOS_STAGE2_VALIDATION)
    const auto trace_started = time_us_64();
    std::printf("smb phase=connect begin\n");
#endif
    const auto deadline = make_timeout_time_ms(10'000U);
    const int connection = smb2_connect_share_async(context, profile.server.data(),
        profile.share.data(), nullptr, Reply::receive, &reply);
    const auto result = connection == 0 ? wait_for_reply(context, reply, cancelled, deadline)
                                        : map_error(connection);
#if defined(PICOOS_STAGE2_VALIDATION)
    std::printf("smb phase=connect result=%ld callback=%d elapsed_ms=%llu\n",
        static_cast<long>(result), reply.status,
        static_cast<unsigned long long>((time_us_64()-trace_started)/1000U));
#endif
    if (result != CALC_OK) {
        // No credential or path logging; retain protocol evidence for a failed
        // connection rather than reducing every service error to an opaque -3.
        std::printf("smb connect failed result=%ld callback=%d ntstatus=%08lx anonymous=%u\n",
            static_cast<long>(result), reply.status,
            static_cast<unsigned long>(static_cast<std::uint32_t>(smb2_get_nterror(context))),
            profile.anonymous() ? 1U : 0U);
        destroy_session(context);radio_.reset();
        return result;
    }
    context_ = context;
    std::copy(profile.root.begin(), profile.root.end(), root_.begin());
    return CALC_OK;
#else
    static_cast<void>(profile);
    static_cast<void>(cancelled);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

void SmbClient::disconnect() {
    directory_cursor_.invalidate();
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context != nullptr) {
        destroy_session(context);
    }
#endif
    context_ = nullptr;radio_.reset();
    root_ = {};
}

CalcResult SmbClient::remote_path(const std::string_view relative,
                                  const std::span<char> output) const {
    if (!connected() || output.empty() || relative.find('\0') != std::string_view::npos)
        return CALC_ERROR_INVALID_ARGUMENT;
    network_export::DestinationPath checked;
    if (checked.set(relative) != CALC_OK) return CALC_ERROR_INVALID_ARGUMENT;
    const std::size_t root_length = std::strlen(root_.data());
    const std::size_t separator = root_length != 0U && !relative.empty() ? 1U : 0U;
    if (root_length + separator + relative.size() >= output.size())
        return CALC_ERROR_NO_SPACE;
    std::copy_n(root_.begin(), root_length, output.begin());
    std::size_t length = root_length;
    if (separator != 0U) output[length++] = '/';
    std::copy(relative.begin(), relative.end(), output.begin() +
              static_cast<std::ptrdiff_t>(length));
    length += relative.size();
    output[length] = '\0';
    return CALC_OK;
}

CalcResult SmbClient::list(const std::string_view relative, const std::size_t offset,
                           const std::span<Entry> entries, std::size_t& count,
                           bool& more, const bool directories_only,
                           const std::atomic_bool* cancelled) {
    count = 0U;
    more = false;
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr || entries.empty()) {
        directory_cursor_.invalidate();
        return CALC_ERROR_INVALID_STATE;
    }
    std::array<char, 371U> path{};
    const CalcResult path_result = remote_path(relative, path);
    if (path_result != CALC_OK) { directory_cursor_.invalidate(); return path_result; }
    const auto deadline = make_timeout_time_ms(10'000U);
    const auto stop = [&]() -> CalcResult {
        if (cancelled && cancelled->load(std::memory_order_acquire)) return CALC_ERROR_CANCELLED;
        return time_reached(deadline) ? CALC_ERROR_TIMEOUT : CALC_OK;
    };
#if defined(PICOOS_STAGE2_VALIDATION)
    const auto trace_started = time_us_64();
    std::printf("smb phase=enumerate begin offset=%lu batch=4096\n",static_cast<unsigned long>(offset));
#endif
    const auto listed = directory_cursor_.read(relative, directories_only, entries, offset, count, more,
        [&](auto visit) -> CalcResult {
        return smb_directory::scan(context, path.data(), [&](const smb_directory::Entry& source) {
            if ((!source.directory && directories_only) ||
                (!source.directory && network_transfer::reserved_staging_name(source.view()))) return;
            Entry destination{};
            destination.name=source.name;destination.length=source.length;destination.size=source.size;
            destination.kind=source.directory?EntryKind::directory:EntryKind::file;
            visit(destination);
        }, [&](const smb_directory::Pending& reply) {
            return wait_for_reply(context,reply,cancelled,deadline);
        }, [&]{disconnect();}, stop);
    });
#if defined(PICOOS_STAGE2_VALIDATION)
    std::printf("smb phase=enumerate result=%ld elapsed_ms=%llu\n",static_cast<long>(listed),
        static_cast<unsigned long long>((time_us_64()-trace_started)/1000U));
#endif
    return listed;
#else
    static_cast<void>(relative);
    static_cast<void>(offset);
    static_cast<void>(entries);
    static_cast<void>(directories_only);
    static_cast<void>(cancelled);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::stat(const std::string_view relative, bool& exists,
                           EntryKind& kind, std::uint64_t& size) {
    exists = false;
    kind = EntryKind::file;
    size = 0U;
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) return CALC_ERROR_INVALID_STATE;
    std::array<char, 371U> path{};
    const CalcResult path_result = remote_path(relative, path);
    if (path_result != CALC_OK) return path_result;
    smb2_stat_64 details{};
    const int status = smb2_stat(context, path.data(), &details);
    if (status == -ENOENT) return CALC_OK;
    if (status != 0) { trace_failure(context, "stat", status); return failed_operation(status); }
    if (details.smb2_type != SMB2_TYPE_DIRECTORY && details.smb2_type != SMB2_TYPE_FILE)
        return CALC_ERROR_UNSUPPORTED;
    exists = true;
    kind = details.smb2_type == SMB2_TYPE_DIRECTORY ? EntryKind::directory : EntryKind::file;
    size = details.smb2_size;
    return CALC_OK;
#else
    static_cast<void>(relative);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::open_read(const std::string_view relative, FileHandle& file) {
    file = nullptr;
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) return CALC_ERROR_INVALID_STATE;
    std::array<char, 371U> path{};
    const CalcResult path_result = remote_path(relative, path);
    if (path_result != CALC_OK) return path_result;
    file = smb2_open(context, path.data(), O_RDONLY);
    if (file == nullptr) trace_failure(context, "open-read", -1);
    return file == nullptr ? CALC_ERROR_IO : CALC_OK;
#else
    static_cast<void>(relative);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::open_write_new(const std::string_view relative, FileHandle& file) {
    directory_cursor_.invalidate();
    file = nullptr;
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) return CALC_ERROR_INVALID_STATE;
    std::array<char, 371U> path{};
    const CalcResult path_result = remote_path(relative, path);
    if (path_result != CALC_OK) return path_result;
    file = smb2_open(context, path.data(), O_WRONLY | O_CREAT | O_EXCL);
    if (file == nullptr) trace_failure(context, "open-create", -1);
    return file == nullptr ? CALC_ERROR_IO : CALC_OK;
#else
    static_cast<void>(relative);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::read(const FileHandle file, void* destination,
                           const std::size_t capacity, std::size_t& count) {
    count = 0U;
    if (file == nullptr || (destination == nullptr && capacity != 0U) || capacity > INT_MAX)
        return CALC_ERROR_INVALID_ARGUMENT;
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) return CALC_ERROR_INVALID_STATE;
#if defined(PICOOS_STAGE2_VALIDATION)
    const auto started = time_us_64();
#endif
    const int result = smb2_read(context, static_cast<smb2fh*>(file),
                                 static_cast<std::uint8_t*>(destination), capacity);
#if defined(PICOOS_STAGE2_VALIDATION)
    if (result < 0)
        std::printf("smb read error=%d requested=%u elapsed_ms=%llu\n", result,
            static_cast<unsigned>(capacity),
            static_cast<unsigned long long>((time_us_64() - started) / 1000U));
#endif
    if (result < 0) return failed_operation(result);
    count = static_cast<std::size_t>(result);
    return CALC_OK;
#else
    static_cast<void>(destination);
    static_cast<void>(capacity);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::write(const FileHandle file, const void* source,
                            const std::size_t size, std::size_t& count) {
    directory_cursor_.invalidate();
    count = 0U;
    if (file == nullptr || (source == nullptr && size != 0U) || size > INT_MAX)
        return CALC_ERROR_INVALID_ARGUMENT;
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) return CALC_ERROR_INVALID_STATE;
    const int result = smb2_write(context, static_cast<smb2fh*>(file),
                                  static_cast<const std::uint8_t*>(source), size);
    if (result < 0) trace_failure(context, "write", result);
    if (result < 0) return failed_operation(result);
    count = static_cast<std::size_t>(result);
    return CALC_OK;
#else
    static_cast<void>(source);
    static_cast<void>(size);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::flush(const FileHandle file) {
    if (file == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) return CALC_ERROR_INVALID_STATE;
    const int result = smb2_fsync(context, static_cast<smb2fh*>(file));
    if (result != 0) trace_failure(context, "flush", result);
    if (result != 0) return failed_operation(result);
    return CALC_OK;
#else
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::close(FileHandle& file) {
    if (file == nullptr) return CALC_ERROR_INVALID_ARGUMENT;
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) { file = nullptr; return CALC_ERROR_INVALID_STATE; }
    // Keep callback storage alive through teardown. The pinned synchronous
    // close wrapper frees its callback on a local poll/service error even if
    // the CLOSE request is still queued; do not destroy that pending request
    // with a dangling callback context.
    Reply reply{};
    const int queued = smb2_close_async(context, static_cast<smb2fh*>(file), Reply::receive, &reply);
    const auto result = queued == 0
        ? wait_for_reply(context, reply, nullptr, make_timeout_time_ms(10'000U)) : map_error(queued);
    file = nullptr;
    if (result != CALC_OK) {
        trace_failure(context, "close", queued != 0 ? queued : reply.status);
        disconnect();
    }
    return result;
#else
    file = nullptr;
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::rename(const std::string_view old_relative,
                             const std::string_view new_relative) {
    directory_cursor_.invalidate();
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) return CALC_ERROR_INVALID_STATE;
    std::array<char, 371U> old_path{};
    std::array<char, 371U> new_path{};
    CalcResult result = remote_path(old_relative, old_path);
    if (result != CALC_OK) return result;
    result = remote_path(new_relative, new_path);
    if (result != CALC_OK) return result;
    const int renamed = smb2_rename(context, old_path.data(), new_path.data());
    if (renamed != 0) trace_failure(context, "rename", renamed);
    if (renamed != 0) return failed_operation(renamed);
    return CALC_OK;
#else
    static_cast<void>(old_relative);
    static_cast<void>(new_relative);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::remove(const std::string_view relative) {
    directory_cursor_.invalidate();
#if defined(PICOOS_FREERTOS_RUNTIME)
    auto* context = static_cast<smb2_context*>(context_);
    if (context == nullptr) return CALC_ERROR_INVALID_STATE;
    std::array<char, 371U> path{};
    const CalcResult path_result = remote_path(relative, path);
    if (path_result != CALC_OK) return path_result;
    const int removed = smb2_unlink(context, path.data());
    if (removed != 0) trace_failure(context, "unlink", removed);
    if (removed != 0) return failed_operation(removed);
    return CALC_OK;
#else
    static_cast<void>(relative);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::test(const shares::Profile& profile, const std::atomic_bool& cancelled) {
#if defined(PICOOS_FREERTOS_RUNTIME)
    if (cancelled.load(std::memory_order_acquire)) return CALC_ERROR_CANCELLED;
    // Use the file-browser connection path: it owns a radio lease, waits for
    // Wi-Fi readiness and applies the selected anonymous/named authentication.
    // Do not tear down an existing session when connect reports RESOURCE_BUSY.
    CalcResult result = connect(profile, &cancelled);
    if (result != CALC_OK) return result;
    auto* context = static_cast<smb2_context*>(context_);
    const auto deadline = make_timeout_time_ms(10'000U);
    Reply stat_reply{};
    smb2_stat_64 details{};
    if (cancelled.load(std::memory_order_acquire)) {
        result = CALC_ERROR_CANCELLED;
    } else {
        const int stat_result = smb2_stat_async(context, profile.root.data(), &details,
                                               Reply::receive, &stat_reply);
        result = stat_result == 0 ? wait_for_reply(context, stat_reply, &cancelled, deadline)
                                  : map_error(stat_result);
        if (result == CALC_OK && details.smb2_type != SMB2_TYPE_DIRECTORY)
            result = CALC_ERROR_NOT_FOUND;
    }
    disconnect();
    return result;
#else
    static_cast<void>(profile);
    static_cast<void>(cancelled);
    return CALC_ERROR_UNSUPPORTED;
#endif
}

CalcResult SmbClient::endpoint_stat(void* context, const std::string_view path,
                                    network_transfer::FileInfo& info) {
    auto& client = *static_cast<SmbClient*>(context);
    EntryKind kind{};
    bool exists{};
    std::uint64_t size{};
    const CalcResult result = client.stat(path, exists, kind, size);
    info = {exists, exists && kind == EntryKind::directory, size};
    return result;
}

CalcResult SmbClient::endpoint_open_read(void* context, const std::string_view path,
                                         network_transfer::FileHandle& file) {
    return static_cast<SmbClient*>(context)->open_read(path, file);
}

CalcResult SmbClient::endpoint_open_write_new(void* context, const std::string_view path,
                                              network_transfer::FileHandle& file) {
    return static_cast<SmbClient*>(context)->open_write_new(path, file);
}

CalcResult SmbClient::endpoint_read(void* context,
                                    const network_transfer::FileHandle file,
                                    const std::span<std::byte> destination,
                                    std::size_t& count) {
    return static_cast<SmbClient*>(context)->read(file, destination.data(),
                                                  destination.size(), count);
}

CalcResult SmbClient::endpoint_write(void* context,
                                     const network_transfer::FileHandle file,
                                     const std::span<const std::byte> source,
                                     std::size_t& count) {
    return static_cast<SmbClient*>(context)->write(file, source.data(), source.size(), count);
}

CalcResult SmbClient::endpoint_flush(void* context,
                                     const network_transfer::FileHandle file) {
    return static_cast<SmbClient*>(context)->flush(file);
}

CalcResult SmbClient::endpoint_close(void* context,
                                     network_transfer::FileHandle& file) {
    return static_cast<SmbClient*>(context)->close(file);
}

CalcResult SmbClient::endpoint_rename(void* context, const std::string_view old_path,
                                      const std::string_view new_path) {
    return static_cast<SmbClient*>(context)->rename(old_path, new_path);
}

CalcResult SmbClient::endpoint_remove(void* context, const std::string_view path) {
    return static_cast<SmbClient*>(context)->remove(path);
}

}  // namespace calc::app
