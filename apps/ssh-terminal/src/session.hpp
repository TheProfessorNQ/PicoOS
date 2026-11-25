#pragma once

#include "terminal.hpp"
#include "lab/mbedtls_entropy_bridge.hpp"

#include <calc/cpp.hpp>
#include <calc/network_host.hpp>
#include <libssh2.h>

#include <cerrno>
#include <cstring>

#ifdef PICOOS_SSH_FIXTURE
extern "C" void picoos_ssh_fixture_received(const char*, std::size_t);
#endif

#ifndef _WIN32
extern "C" void ssh_device_clock(std::uint64_t (*now)(void*), void*);
extern "C" int ssh_device_out_of_memory();
#endif

namespace ssh_terminal {

template<class T> void wipe(T& object) {
    auto* data = reinterpret_cast<volatile unsigned char*>(&object);
    for (std::size_t i = 0; i < sizeof(object); ++i) data[i] = 0;
}

class Session {
public:
    enum class Phase { idle, tcp, handshake, host_key, password, auth, channel, pty, shell, live };
    using Fingerprint = std::array<std::uint8_t, 32>;
    explicit Session(const CalcApi& api)
        : api_(api), tcp_(&api), random_(&api) {}
    ~Session() { close(); }
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool available() const { return tcp_.valid() && random_.valid(); }
    Phase phase() const { return phase_; }
    std::string_view status() const { return status_; }
    const Fingerprint& fingerprint() const { return fingerprint_; }

    void connect(const char* host, std::uint16_t port,
                 std::string_view user) {
        close();
        username_size_ = std::min(user.size(), username_.size());
        std::copy_n(user.begin(), username_size_, username_.begin());
        if (!available()) { status_ = "Network or secure random unavailable"; return; }
        std::array<std::uint8_t, 32> entropy{};
        const auto random_result = random_.fill(entropy);
        wipe(entropy);
        if (random_result != CALC_OK) { status_ = "Secure random failed"; return; }
        CalcTcpStreamOpenRequest request{};
        request.struct_size = sizeof(request);
        std::array<std::uint8_t,4> address{};
        const bool numeric=calc::network::host_ipv4(host,address);
        std::copy(address.begin(), address.end(), request.ipv4_address);
        request.port = port;
        request.timeout_milliseconds = 15000U;
        if ((numeric ? tcp_.open(request, handle_) : tcp_.open_hostname(host,port,15000U,handle_)) != CALC_OK) { fail("Could not open TCP stream"); return; }
        advance(Phase::tcp, "Connecting to host");
    }

    void trust() {
        if (phase_ == Phase::host_key) {
            pinned_ = true;
            advance(Phase::password, "Verified host key");
        }
    }
    void submit(std::string_view password) {
        if (phase_ != Phase::password || password.size() > password_.size()) return;
        password_size_ = password.size();
        std::copy(password.begin(), password.end(), password_.begin());
        advance(Phase::auth, "Authenticating");
    }

    bool queue(std::string_view bytes) {
        if (bytes.size() > pending_.size() - pending_size_) return false;
        std::copy(bytes.begin(), bytes.end(), pending_.begin() + pending_size_);
        pending_size_ += bytes.size();
        return true;
    }

    bool poll(Terminal& terminal) {
        if (phase_ == Phase::idle) return false;
        if (now() >= deadline_ && phase_ != Phase::live) {
            fail(phase_ == Phase::host_key || phase_ == Phase::password ?
                "Connection expired; reconnect" : "SSH operation timed out");
            return true;
        }
        int result{};
        switch (phase_) {
            case Phase::idle: return false;
            case Phase::tcp: {
                CalcTcpStreamStatus state{};
                if (tcp_.status(handle_, state) != CALC_OK ||
                    state.state == CALC_TCP_STREAM_FAILED ||
                    state.state == CALC_TCP_STREAM_PEER_CLOSED) {
                    fail(state.result == CALC_ERROR_TIMEOUT ? "TCP connection timed out" : "TCP connection failed");
                } else if (state.state == CALC_TCP_STREAM_CONNECTED) {
                    if (start()) advance(Phase::handshake, "Negotiating SSH");
                    else fail("Could not initialize SSH");
                } else return false;
                return true;
            }
            case Phase::handshake: {
                result = libssh2_session_handshake(session_, dummy_);
                if (result != 0) return checked(result, "SSH handshake failed");
                const auto* hash = libssh2_hostkey_hash(session_, LIBSSH2_HOSTKEY_HASH_SHA256);
                if (hash == nullptr) fail("No SHA-256 host fingerprint");
                else {
                    std::memcpy(fingerprint_.data(), hash, fingerprint_.size());
                    advance(Phase::host_key, "Check server fingerprint");
                }
                return true;
            }
            case Phase::host_key: case Phase::password: {
                CalcTcpStreamStatus state{};
                if (tcp_.status(handle_, state) != CALC_OK || state.state != CALC_TCP_STREAM_CONNECTED) {
                    fail("Peer closed before login"); return true;
                }
                return false;
            }
            case Phase::auth:
                result = libssh2_userauth_password_ex(session_, username_.data(),
                    static_cast<unsigned>(username_size_), password_.data(),
                    static_cast<unsigned>(password_size_), nullptr);
                if (!key_unchanged()) return true;
                if (result == LIBSSH2_ERROR_EAGAIN) return checked(result, "SSH authentication failed");
                wipe(password_);
                password_size_ = 0;
                if (result == LIBSSH2_ERROR_AUTHENTICATION_FAILED) {
                    advance(Phase::password, "Password rejected or not supported");
                    return true;
                }
                if (result != 0) return checked(result,
                    "SSH authentication failed");
                advance(Phase::channel, "Opening shell channel");
                return true;
            case Phase::channel:
                channel_ = libssh2_channel_open_ex(session_, "session", 7U,
                    16U * 1024U, 1024U, nullptr, 0U);
                if (channel_ == nullptr) return checked(libssh2_session_last_errno(session_),
                                                        "Could not open SSH channel");
                libssh2_channel_handle_extended_data2(channel_, LIBSSH2_CHANNEL_EXTENDED_DATA_MERGE);
                advance(Phase::pty, "Requesting xterm PTY");
                return true;
            case Phase::pty:
                result = libssh2_channel_request_pty_ex(channel_, "xterm", 5U, nullptr, 0U,
                    Terminal::columns, Terminal::rows, 0, 0);
                if (result != 0) return checked(result, "Host refused the terminal");
                advance(Phase::shell, "Starting remote shell");
                return true;
            case Phase::shell:
                result = libssh2_channel_shell(channel_);
                if (result != 0) return checked(result, "Host refused an interactive shell");
                terminal.reset();
                libssh2_keepalive_config(session_, 0, 30);
                advance(Phase::live, "Connected / host key verified");
                return true;
            case Phase::live: return exchange(terminal);
        }
        return false;
    }

    void close() {
        if (session_ != nullptr) {
            if (channel_ != nullptr) (void)libssh2_channel_close(channel_);
            (void)libssh2_session_disconnect_ex(session_, SSH_DISCONNECT_BY_APPLICATION, "PicoOS", "");
        }
        if (handle_ != CALC_INVALID_TCP_STREAM_HANDLE) {
            (void)tcp_.close(handle_);
            handle_ = CALC_INVALID_TCP_STREAM_HANDLE;
        }
        // With the stream closed the callback returns a hard error, never EAGAIN.
        if (session_ != nullptr) (void)libssh2_session_free(session_);
#ifdef _WIN32
        if (dummy_ != LIBSSH2_INVALID_SOCKET) {
            closesocket(dummy_);
            dummy_ = LIBSSH2_INVALID_SOCKET;
            WSACleanup();
        }
#endif
        if (initialized_) libssh2_exit();
        if (initialized_) calc::lab::configure_mbedtls_entropy(nullptr);
        initialized_ = false;
        session_ = nullptr;
        channel_ = nullptr;
        wipe(password_);
        wipe(pending_);
        wipe(sending_);
        pending_size_ = sending_size_ = password_size_ = 0;
        phase_ = Phase::idle;
        pinned_ = key_mismatch_ = keepalive_pending_ = false;
        status_ = "Disconnected";
    }

private:
    static LIBSSH2_SEND_FUNC(send_bytes) {
        (void)socket; (void)flags;
        auto& self = *static_cast<Session*>(*abstract);
        if (self.handle_ == CALC_INVALID_TCP_STREAM_HANDLE) return -ENOTCONN;
        if (!self.check_fingerprint()) return -EIO;
        std::size_t count{};
        const auto result = self.tcp_.write(self.handle_, {static_cast<const std::uint8_t*>(buffer),
            std::min(length, static_cast<std::size_t>(CALC_TCP_STREAM_MAXIMUM_IO_BYTES))}, count);
        if (result == CALC_OK && count != 0) return static_cast<ssize_t>(count);
        return result == CALC_ERROR_WOULD_BLOCK || result == CALC_OK ? -EAGAIN : -EIO;
    }
    static LIBSSH2_RECV_FUNC(receive_bytes) {
        (void)socket; (void)flags;
        auto& self = *static_cast<Session*>(*abstract);
        if (self.handle_ == CALC_INVALID_TCP_STREAM_HANDLE) return -ENOTCONN;
        if (!self.check_fingerprint()) return -EIO;
        std::size_t count{};
        const auto result = self.tcp_.read(self.handle_, {static_cast<std::uint8_t*>(buffer),
            std::min(length, static_cast<std::size_t>(CALC_TCP_STREAM_MAXIMUM_IO_BYTES))}, count);
        if (result == CALC_OK) return count == 0 ? -EAGAIN : static_cast<ssize_t>(count);
        if (result != CALC_ERROR_WOULD_BLOCK) {
            CalcTcpStreamStatus status{};
            if (result == CALC_ERROR_NOT_FOUND ||
                (self.tcp_.status(self.handle_, status) == CALC_OK &&
                 status.state == CALC_TCP_STREAM_PEER_CLOSED)) {
                self.peer_eof_ = true;
                return 0;
            }
        }
        return result == CALC_ERROR_WOULD_BLOCK ? -EAGAIN : -EIO;
    }
    bool start() {
#ifdef _WIN32
        // libssh2 probes descriptor flags on Winsock. Give it an unconnected
        // descriptor for that probe; all traffic goes through the ABI callbacks.
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return false;
        dummy_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (dummy_ == LIBSSH2_INVALID_SOCKET) { WSACleanup(); return false; }
#else
        ssh_device_clock(api_.core->monotonic_microseconds, api_.core->context);
#endif
        peer_eof_ = false;
        calc::lab::configure_mbedtls_entropy(api_.secure_random);
        initialized_ = libssh2_init(0) == 0;
        if (!initialized_) { calc::lab::configure_mbedtls_entropy(nullptr); return false; }
        session_ = libssh2_session_init_ex(nullptr, nullptr, nullptr, this);
        if (session_ == nullptr) return false;
#ifdef PICOOS_SSH_TEST_TRACE
        // Only the disposable loopback fixture defines this; never real sessions.
        libssh2_trace(session_, LIBSSH2_TRACE_TRANS | LIBSSH2_TRACE_KEX | LIBSSH2_TRACE_ERROR);
#endif
        libssh2_session_set_blocking(session_, 0);
        libssh2_session_callback_set2(session_, LIBSSH2_CALLBACK_SEND,
            reinterpret_cast<libssh2_cb_generic*>(send_bytes));
        libssh2_session_callback_set2(session_, LIBSSH2_CALLBACK_RECV,
            reinterpret_cast<libssh2_cb_generic*>(receive_bytes));
        constexpr auto cipher = "aes256-gcm@openssh.com,aes128-gcm@openssh.com,aes256-ctr,aes128-ctr";
        constexpr auto mac = "hmac-sha2-256-etm@openssh.com,hmac-sha2-256";
        return libssh2_session_method_pref(session_, LIBSSH2_METHOD_KEX, "ecdh-sha2-nistp256") == 0 &&
               libssh2_session_method_pref(session_, LIBSSH2_METHOD_HOSTKEY, "ecdsa-sha2-nistp256") == 0 &&
               libssh2_session_method_pref(session_, LIBSSH2_METHOD_CRYPT_CS, cipher) == 0 &&
               libssh2_session_method_pref(session_, LIBSSH2_METHOD_CRYPT_SC, cipher) == 0 &&
               libssh2_session_method_pref(session_, LIBSSH2_METHOD_MAC_CS, mac) == 0 &&
               libssh2_session_method_pref(session_, LIBSSH2_METHOD_MAC_SC, mac) == 0 &&
               libssh2_session_method_pref(session_, LIBSSH2_METHOD_COMP_CS, "none") == 0 &&
               libssh2_session_method_pref(session_, LIBSSH2_METHOD_COMP_SC, "none") == 0;
    }
    std::uint64_t now() const { return api_.core->monotonic_microseconds(api_.core->context); }
    void advance(Phase phase, std::string_view status) {
        phase_ = phase;
        status_ = status;
        deadline_ = now() + (phase == Phase::host_key || phase == Phase::password ? 120000000U : 30000000U);
    }
    void fail(std::string_view reason) { close(); status_ = reason; }
    bool checked(const int result, std::string_view reason) {
        if (result == LIBSSH2_ERROR_EAGAIN && !peer_eof_) return false;
        bool memory = result == LIBSSH2_ERROR_ALLOC;
#ifndef _WIN32
        memory = memory || ssh_device_out_of_memory() != 0;
#endif
        fail(key_mismatch_ ? "HOST KEY CHANGED - connection blocked" :
             memory ? "SSH ran out of memory" : peer_eof_ ? "Remote peer closed" : reason);
        return true;
    }
    bool exchange(Terminal& terminal) {
        // A partly sent keepalive must finish before another operation can
        // claim libssh2's transport packet. The patched library preserves its
        // payload and returns EAGAIN instead of pretending it was sent.
        if (keepalive_pending_) {
            int next{};
            const int result = libssh2_keepalive_send(session_, &next);
            if (!key_unchanged()) return true;
            if (result == LIBSSH2_ERROR_EAGAIN) return false;
            keepalive_pending_ = false;
            if (result != 0) return checked(result, "SSH keepalive failed");
        }
        if (sending_size_ == 0 && pending_size_ != 0) {
            std::copy_n(pending_.begin(), pending_size_, sending_.begin());
            sending_size_ = pending_size_;
            pending_size_ = 0;
        }
        if (sending_size_ != 0) {
            const auto count = libssh2_channel_write(channel_, sending_.data(), sending_size_);
            if (!key_unchanged()) return true;
            if (count > 0) {
                const auto written = static_cast<std::size_t>(count);
                std::move(sending_.begin() + written, sending_.begin() + sending_size_, sending_.begin());
                sending_size_ -= written;
            } else if (count < 0 && count != LIBSSH2_ERROR_EAGAIN) {
                return checked(static_cast<int>(count), "SSH write failed");
            }
        }
        bool redraw{};
        std::array<char, 1024> bytes{};
        for (unsigned i = 0; i < 4; ++i) {
            const auto count = libssh2_channel_read(channel_, bytes.data(), bytes.size());
            if (!key_unchanged()) return true;
            if (count > 0) {
#ifdef PICOOS_SSH_FIXTURE
                picoos_ssh_fixture_received(bytes.data(), static_cast<std::size_t>(count));
#endif
                terminal.feed({bytes.data(), static_cast<std::size_t>(count)});
                redraw = true;
            } else {
                if (libssh2_channel_eof(channel_) || peer_eof_ || count == LIBSSH2_ERROR_CHANNEL_CLOSED) {
                    fail("Remote shell closed"); return true;
                }
                if (count < 0 && count != LIBSSH2_ERROR_EAGAIN)
                    return checked(static_cast<int>(count), "SSH read failed");
                break;
            }
        }
        if (queue(terminal.reply())) terminal.clear_reply();
        if (sending_size_ == 0 && pending_size_ == 0 && !redraw) {
            int next{};
            const int result = libssh2_keepalive_send(session_, &next);
            if (!key_unchanged()) return true;
            keepalive_pending_ = result == LIBSSH2_ERROR_EAGAIN;
            if (result != 0 && result != LIBSSH2_ERROR_EAGAIN)
                return checked(result, "SSH keepalive failed");
        }
        return redraw;
    }
    bool check_fingerprint() {
        if (!pinned_) return true;
        if (key_mismatch_) return false;
        const auto* hash = libssh2_hostkey_hash(session_, LIBSSH2_HOSTKEY_HASH_SHA256);
        if (hash != nullptr && std::memcmp(hash, fingerprint_.data(), fingerprint_.size()) == 0)
            return true;
        key_mismatch_ = true;
        return false;
    }
    bool key_unchanged() {
        if (check_fingerprint()) return true;
        fail("HOST KEY CHANGED - connection blocked");
        return false;
    }

    const CalcApi& api_;
    calc::sdk::TcpStream tcp_;
    calc::sdk::SecureRandom random_;
    CalcTcpStreamHandle handle_{CALC_INVALID_TCP_STREAM_HANDLE};
    LIBSSH2_SESSION* session_{};
    LIBSSH2_CHANNEL* channel_{};
    libssh2_socket_t dummy_{
#ifdef _WIN32
        LIBSSH2_INVALID_SOCKET
#else
        0
#endif
    };
    Fingerprint fingerprint_{};
    std::array<char, 32> username_{};
    std::array<char, 96> password_{};
    std::array<char, 512> pending_{}, sending_{};
    std::size_t username_size_{}, password_size_{}, pending_size_{}, sending_size_{};
    std::uint64_t deadline_{};
    Phase phase_{Phase::idle};
    std::string_view status_{"Disconnected"};
    bool initialized_{}, peer_eof_{}, pinned_{}, key_mismatch_{}, keepalive_pending_{};
};

} // namespace ssh_terminal
