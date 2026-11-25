#include "lab/ssh_probe.hpp"

#include <libssh2.h>
#include <pico/stdlib.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace calc::lab {
namespace {

constexpr std::uint64_t operation_timeout_us = 30'000'000ULL;
constexpr std::string_view expected_output = "PICOOS-SSH-LAB-OK";

struct Transport {
    const CalcTcpStreamApi* api{};
    CalcTcpStreamHandle handle{CALC_INVALID_TCP_STREAM_HANDLE};
};

void copy_method(std::array<char, 40U>& output, const char* method) {
    if (method == nullptr) return;
    const std::size_t count = std::min(output.size() - 1U, std::strlen(method));
    std::copy_n(method, count, output.begin());
}

LIBSSH2_SEND_FUNC(stream_send) {
    (void)socket;
    (void)flags;
    if (abstract == nullptr || *abstract == nullptr) return -1;
    auto& transport = *static_cast<Transport*>(*abstract);
    std::size_t written{};
    const CalcResult result = transport.api->write(
        transport.api->context, transport.handle, buffer,
        std::min<std::size_t>(length, CALC_TCP_STREAM_MAXIMUM_IO_BYTES), &written);
    if (result == CALC_OK) return static_cast<ssize_t>(written);
    if (result == CALC_ERROR_WOULD_BLOCK) return -EAGAIN;
    return -1;
}

LIBSSH2_RECV_FUNC(stream_receive) {
    (void)socket;
    (void)flags;
    if (abstract == nullptr || *abstract == nullptr) return -1;
    auto& transport = *static_cast<Transport*>(*abstract);
    std::size_t read{};
    const CalcResult result = transport.api->read(
        transport.api->context, transport.handle, buffer,
        std::min<std::size_t>(length, CALC_TCP_STREAM_MAXIMUM_IO_BYTES), &read);
    if (result == CALC_OK) return static_cast<ssize_t>(read);
    if (result == CALC_ERROR_WOULD_BLOCK) return -EAGAIN;
    if (result == CALC_ERROR_NOT_FOUND) return 0;
    return -1;
}

template <typename Operation>
int retry(Operation operation, const std::uint64_t timeout_us = operation_timeout_us) {
    const std::uint64_t deadline = time_us_64() + timeout_us;
    int result{};
    do {
        result = operation();
        if (result != LIBSSH2_ERROR_EAGAIN) return result;
        sleep_ms(1U);
    } while (time_us_64() < deadline);
    return LIBSSH2_ERROR_TIMEOUT;
}

CalcResult open_stream(const CalcTcpStreamApi& api,
                       const std::span<const std::uint8_t, 4U> address,
                       Transport& transport) {
    CalcTcpStreamOpenRequest request{};
    request.struct_size = sizeof(request);
    std::copy(address.begin(), address.end(), request.ipv4_address);
    request.port = 22U;
    request.timeout_milliseconds = 15'000U;
    CalcResult result = api.open(api.context, &request, &transport.handle);
    if (result != CALC_OK) return result;
    transport.api = &api;

    const std::uint64_t deadline = time_us_64() + 15'000'000ULL;
    CalcTcpStreamStatus status{};
    status.struct_size = sizeof(status);
    do {
        result = api.status(api.context, transport.handle, &status);
        if (result != CALC_OK) return result;
        if (status.state == CALC_TCP_STREAM_CONNECTED) return CALC_OK;
        if (status.state == CALC_TCP_STREAM_FAILED ||
            status.state == CALC_TCP_STREAM_PEER_CLOSED)
            return status.result == CALC_OK ? CALC_ERROR_IO : status.result;
        sleep_ms(1U);
    } while (time_us_64() < deadline);
    return CALC_ERROR_TIMEOUT;
}

}  // namespace

SshProbeReport run_ssh_probe(
    const CalcTcpStreamApi& stream, const std::span<const std::uint8_t, 4U> address,
    const std::string_view username, const std::string_view password,
    const std::span<const std::uint8_t, 32U> expected_host_fingerprint) {
    SshProbeReport report{};
    Transport transport{};
    report.result = open_stream(stream, address, transport);
    if (report.result != CALC_OK) return report;

    LIBSSH2_SESSION* session{};
    LIBSSH2_CHANNEL* channel{};
    bool library_initialized{};
    auto finish = [&] {
        if (channel != nullptr) {
            static_cast<void>(retry([&] { return libssh2_channel_close(channel); },
                                    2'000'000ULL));
            static_cast<void>(retry([&] { return libssh2_channel_free(channel); },
                                    2'000'000ULL));
        }
        if (session != nullptr) {
            static_cast<void>(retry([&] {
                return libssh2_session_disconnect_ex(
                    session, SSH_DISCONNECT_BY_APPLICATION, "PicoOS lab complete", "");
            }, 2'000'000ULL));
            static_cast<void>(retry([&] { return libssh2_session_free(session); },
                                    2'000'000ULL));
        }
        if (library_initialized) libssh2_exit();
        if (transport.handle != CALC_INVALID_TCP_STREAM_HANDLE)
            static_cast<void>(stream.close(stream.context, transport.handle));
    };

    if (libssh2_init(0) != 0) {
        report.result = CALC_ERROR_IO;
        finish();
        return report;
    }
    library_initialized = true;
    session = libssh2_session_init_ex(nullptr, nullptr, nullptr, &transport);
    if (session == nullptr) {
        report.result = CALC_ERROR_OUT_OF_MEMORY;
        finish();
        return report;
    }
    libssh2_session_set_blocking(session, 0);
    static_cast<void>(libssh2_session_callback_set2(
        session, LIBSSH2_CALLBACK_SEND,
        reinterpret_cast<libssh2_cb_generic*>(stream_send)));
    static_cast<void>(libssh2_session_callback_set2(
        session, LIBSSH2_CALLBACK_RECV,
        reinterpret_cast<libssh2_cb_generic*>(stream_receive)));

    const char* const kex = "ecdh-sha2-nistp256";
    const char* const host = "ecdsa-sha2-nistp256";
    const char* const cipher =
        "aes256-gcm@openssh.com,aes128-gcm@openssh.com,aes256-ctr,aes128-ctr";
    const char* const mac = "hmac-sha2-256-etm@openssh.com,hmac-sha2-256";
    if (libssh2_session_method_pref(session, LIBSSH2_METHOD_KEX, kex) != 0 ||
        libssh2_session_method_pref(session, LIBSSH2_METHOD_HOSTKEY, host) != 0 ||
        libssh2_session_method_pref(session, LIBSSH2_METHOD_CRYPT_CS, cipher) != 0 ||
        libssh2_session_method_pref(session, LIBSSH2_METHOD_CRYPT_SC, cipher) != 0 ||
        libssh2_session_method_pref(session, LIBSSH2_METHOD_MAC_CS, mac) != 0 ||
        libssh2_session_method_pref(session, LIBSSH2_METHOD_MAC_SC, mac) != 0) {
        report.result = CALC_ERROR_UNSUPPORTED;
        finish();
        return report;
    }

    report.library_result = retry([&] { return libssh2_session_handshake(session, 0); });
    if (report.library_result != 0) {
        report.result = CALC_ERROR_IO;
        finish();
        return report;
    }
    copy_method(report.key_exchange,
                libssh2_session_methods(session, LIBSSH2_METHOD_KEX));
    copy_method(report.host_key,
                libssh2_session_methods(session, LIBSSH2_METHOD_HOSTKEY));
    copy_method(report.cipher,
                libssh2_session_methods(session, LIBSSH2_METHOD_CRYPT_CS));

    const char* fingerprint = libssh2_hostkey_hash(
        session, LIBSSH2_HOSTKEY_HASH_SHA256);
    report.host_key_verified = fingerprint != nullptr &&
        std::equal(expected_host_fingerprint.begin(),
                   expected_host_fingerprint.end(),
                   reinterpret_cast<const std::uint8_t*>(fingerprint));
    if (!report.host_key_verified) {
        report.result = CALC_ERROR_IO;
        finish();
        return report;
    }

    report.library_result = retry([&] {
        return libssh2_userauth_password_ex(
            session, username.data(), static_cast<unsigned int>(username.size()),
            password.data(), static_cast<unsigned int>(password.size()), nullptr);
    });
    report.authenticated = report.library_result == 0;
    if (!report.authenticated) {
        report.result = CALC_ERROR_PERMISSION_DENIED;
        finish();
        return report;
    }

    const std::uint64_t channel_deadline = time_us_64() + operation_timeout_us;
    do {
        channel = libssh2_channel_open_ex(session, "session", 7U,
                                          16U * 1024U, 1024U, nullptr, 0U);
        if (channel != nullptr) break;
        report.library_result = libssh2_session_last_errno(session);
        if (report.library_result != LIBSSH2_ERROR_EAGAIN) break;
        sleep_ms(1U);
    } while (time_us_64() < channel_deadline);
    if (channel == nullptr) {
        report.result = CALC_ERROR_IO;
        finish();
        return report;
    }

    report.library_result = retry([&] {
        return libssh2_channel_request_pty_ex(channel, "xterm", 5U, nullptr, 0U,
                                              40, 30, 0, 0);
    });
    report.pty_allocated = report.library_result == 0;
    if (!report.pty_allocated) {
        report.result = CALC_ERROR_IO;
        finish();
        return report;
    }

    constexpr char command[] = "printf PICOOS-SSH-LAB-OK";
    report.library_result = retry([&] {
        return libssh2_channel_process_startup(channel, "exec", 4U, command,
                                               sizeof(command) - 1U);
    });
    if (report.library_result != 0) {
        report.result = CALC_ERROR_IO;
        finish();
        return report;
    }

    std::array<char, 64U> output{};
    std::size_t used{};
    const std::uint64_t read_deadline = time_us_64() + operation_timeout_us;
    while (used < output.size() && time_us_64() < read_deadline) {
        const ssize_t count = libssh2_channel_read_ex(
            channel, 0, output.data() + used, output.size() - used);
        if (count > 0) {
            used += static_cast<std::size_t>(count);
            if (std::string_view(output.data(), used).find(expected_output) !=
                std::string_view::npos)
                break;
        } else if (count == LIBSSH2_ERROR_EAGAIN) {
            sleep_ms(1U);
        } else if (count == 0 && libssh2_channel_eof(channel)) {
            break;
        } else if (count < 0) {
            report.library_result = static_cast<int>(count);
            break;
        }
    }
    report.command_verified =
        std::string_view(output.data(), used).find(expected_output) !=
        std::string_view::npos;
    report.result = report.command_verified ? CALC_OK : CALC_ERROR_IO;
    finish();
    return report;
}

}  // namespace calc::lab

