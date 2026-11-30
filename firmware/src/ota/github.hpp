#pragma once
#include "trust.hpp"
#include <algorithm>
#include <array>
#include <calc/cpp.hpp>
#include <cstdio>
#include <cstring>
#include <lab/mbedtls_entropy_bridge.hpp>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <ota/format.hpp>
#include <psa/crypto.h>

namespace picoos::releases {
using namespace picoos::ota;
constexpr char host[] = "raw.githubusercontent.com";
constexpr char base[] = "/TheProfessorNQ/PicoOS-Releases/main/";
struct Session {
    const CalcApi &api;
    CalcTcpStreamHandle socket{};
    bool cancelled{}, exit_requested{};
    mbedtls_entropy_context entropy{};
    mbedtls_ctr_drbg_context rng{};
    mbedtls_ssl_config config{};
    mbedtls_ssl_context ssl{};
    mbedtls_x509_crt ca{};
    Session(const CalcApi &a) : api(a) {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&rng);
        mbedtls_ssl_config_init(&config);
        mbedtls_ssl_init(&ssl);
        mbedtls_x509_crt_init(&ca);
    }
    ~Session() {
        if (socket)
            api.tcp_stream->close(api.tcp_stream->context, socket);
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&config);
        mbedtls_x509_crt_free(&ca);
        mbedtls_ctr_drbg_free(&rng);
        mbedtls_entropy_free(&entropy);
    }
    uint64_t now() const { return api.core->monotonic_microseconds(api.core->context); }
    bool poll() {
        CalcInputEvent e{};
        e.struct_size = sizeof(e);
        auto r = api.input->poll_event(api.input->context, &e);
        exit_requested |= r == CALC_ERROR_EXIT_REQUESTED;
        cancelled |= r == CALC_ERROR_EXIT_REQUESTED ||
                     (r == CALC_OK && e.type == CALC_INPUT_EVENT_KEY_DOWN && e.key == CALC_KEY_BACK);
        return !cancelled;
    }
    void pause() { api.core->sleep_milliseconds(api.core->context, 2); }
    static int send(void *ctx, const unsigned char *bytes, size_t n) {
        auto &s = *static_cast<Session *>(ctx);
        size_t done{};
        auto rc = s.api.tcp_stream->write(s.api.tcp_stream->context, s.socket, bytes,
                                          std::min<size_t>(n, 1024), &done);
        if (rc == CALC_ERROR_WOULD_BLOCK || (rc == CALC_OK && !done))
            return MBEDTLS_ERR_SSL_WANT_WRITE;
        return rc == CALC_OK ? int(done) : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    static int recv(void *ctx, unsigned char *bytes, size_t n) {
        auto &s = *static_cast<Session *>(ctx);
        size_t done{};
        auto rc = s.api.tcp_stream->read(s.api.tcp_stream->context, s.socket, bytes,
                                         std::min<size_t>(n, 1024), &done);
        if (rc == CALC_ERROR_WOULD_BLOCK)
            return MBEDTLS_ERR_SSL_WANT_READ;
        return rc == CALC_OK ? int(done) : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
    }
    template <class Op> int wait(Op op) {
        const auto start = now();
        for (;;) {
            if (!poll() || now() - start > 30'000'000)
                return -1;
            const int n = op();
            if (n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE)
                return n;
            pause();
        }
    }
    int64_t clock_seconds{};
    static int64_t timestamp(const mbedtls_x509_time &date) {
        // Gregorian civil date converted to days since 1970-01-01.
        int y = date.year - (date.mon <= 2);
        int era = y / 400, yr = y - era * 400, month = date.mon + (date.mon > 2 ? -3 : 9);
        int days =
            era * 146097 + yr * 365 + yr / 4 - yr / 100 + (153 * month + 2) / 5 + date.day - 1 - 719468;
        return int64_t(days) * 86400 + date.hour * 3600 + date.min * 60 + date.sec;
    }
    static int check_dates(void *ctx, mbedtls_x509_crt *cert, int, uint32_t *flags) {
        const auto utc = static_cast<Session *>(ctx)->clock_seconds;
        if (utc < timestamp(cert->valid_from))
            *flags |= MBEDTLS_X509_BADCERT_FUTURE;
        if (utc > timestamp(cert->valid_to))
            *flags |= MBEDTLS_X509_BADCERT_EXPIRED;
        return 0;
    }
    const char *connect() {
        CalcWallClock clock{};
        clock.struct_size = sizeof(clock);
        if (!api.time || api.time->wall_clock(api.time->context, &clock) != CALC_OK ||
            !(clock.flags & CALC_WALL_CLOCK_KNOWN))
            return "SET CLOCK BEFORE CHECKING";
        clock_seconds = clock.unix_seconds;
        const auto *tcp = api.tcp_stream;
        if (tcp->open_hostname(tcp->context, host, 443, 30000, &socket) != CALC_OK)
            return "CONNECT FAILED";
        const auto start = now();
        CalcTcpStreamStatus state{};
        state.struct_size = sizeof(state);
        while (poll() && now() - start < 30'000'000) {
            if (tcp->status(tcp->context, socket, &state) != CALC_OK ||
                state.state == CALC_TCP_STREAM_FAILED)
                return "CONNECT FAILED";
            if (state.state == CALC_TCP_STREAM_CONNECTED)
                break;
            pause();
        }
        if (state.state != CALC_TCP_STREAM_CONNECTED)
            return "CONNECTION TIMED OUT";
        calc::lab::configure_mbedtls_entropy(api.secure_random);
        if (
#if defined(MBEDTLS_PSA_CRYPTO_C)
            psa_crypto_init() != PSA_SUCCESS ||
#endif
            mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &entropy, nullptr, 0) ||
            mbedtls_x509_crt_parse(&ca, reinterpret_cast<const unsigned char *>(github_ca),
                                   sizeof(github_ca)) ||
            mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                        MBEDTLS_SSL_PRESET_DEFAULT))
            return "TLS INITIALIZATION FAILED";
        mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &rng);
        mbedtls_ssl_conf_ca_chain(&config, &ca, nullptr);
        mbedtls_ssl_conf_verify(&config, check_dates, this);
        if (mbedtls_ssl_setup(&ssl, &config) || mbedtls_ssl_set_hostname(&ssl, host))
            return "TLS SETUP FAILED";
        mbedtls_ssl_set_bio(&ssl, this, send, recv, nullptr);
        if (wait([&] { return mbedtls_ssl_handshake(&ssl); }) || mbedtls_ssl_get_verify_result(&ssl))
            return "GITHUB TLS CHECK FAILED";
        return nullptr;
    }
    template <class Consume> const char *get(const char *path, size_t maximum, Consume consume) {
        if (const auto error = connect())
            return error;
        char request[256]{};
        const int length = std::snprintf(
            request, sizeof(request),
            "GET %s%s HTTP/1.0\r\nHost: %s\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",
            base, path, host);
        if (length <= 0 || size_t(length) >= sizeof(request))
            return "INVALID UPDATE URL";
        for (int pos = 0; pos < length;) {
            const int n = wait([&] {
                return mbedtls_ssl_write(&ssl, reinterpret_cast<unsigned char *>(request) + pos,
                                         length - pos);
            });
            if (n <= 0)
                return "REQUEST FAILED";
            pos += n;
        }
        char line[192]{};
        size_t used{}, header_bytes{}, received{};
        bool first = true, body = false, counted = false;
        std::array<unsigned char, 1024> data{};
        const auto started = now();
        for (;;) {
            if (now() - started > 600'000'000)
                return "TRANSFER TIMED OUT";
            auto n = wait([&] { return mbedtls_ssl_read(&ssl, data.data(), data.size()); });
            if (n == 0 || n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
                break;
            if (n < 0)
                return "DOWNLOAD INTERRUPTED";
            size_t i = 0;
            while (!body && i < size_t(n)) {
                char c = char(data[i++]);
                if (++header_bytes > 16384)
                    return "HTTP HEADERS TOO LARGE";
                if (c != '\n') {
                    if (used < sizeof(line))
                        line[used++] = c;
                    continue;
                }
                auto value = std::string_view(line, used);
                if (first) {
                    if (value.starts_with("HTTP/1.1 404 ") || value.starts_with("HTTP/1.0 404 "))
                        return "NO PUBLISHED UPDATE";
                    if (!value.starts_with("HTTP/1.1 200 ") && !value.starts_with("HTTP/1.0 200 "))
                        return "GITHUB HTTP ERROR";
                    first = false;
                } else if (value == "\r")
                    body = true;
                else {
                    const auto colon = value.find(':');
                    auto name = value.substr(0, colon);
                    bool length_header = name.size() == 14;
                    constexpr char key[] = "content-length";
                    for (size_t j = 0; length_header && j < 14; ++j) {
                        char ch = name[j];
                        if (ch >= 'A' && ch <= 'Z')
                            ch += 32;
                        length_header = ch == key[j];
                    }
                    if (length_header && colon != value.npos) {
                        size_t at = colon + 1, declared = 0;
                        while (at < value.size() && value[at] == ' ')
                            ++at;
                        const auto digits = at;
                        while (at < value.size() && value[at] >= '0' && value[at] <= '9') {
                            if (declared > maximum)
                                return "UNEXPECTED CONTENT LENGTH";
                            declared = 10 * declared + size_t(value[at++] - '0');
                        }
                        if (at == digits || value.substr(at) != "\r" || declared != maximum || counted)
                            return "UNEXPECTED CONTENT LENGTH";
                        counted = true;
                    }
                }
                used = 0;
            }
            if (i < size_t(n)) {
                const size_t count = size_t(n) - i;
                if (count > maximum - received || !consume(std::span(data).subspan(i, count)))
                    return "INVALID OR INCOMPLETE DOWNLOAD";
                received += count;
                if (counted && received == maximum)
                    return nullptr;
            }
        }
        return body && received == maximum ? nullptr : "INCOMPLETE DOWNLOAD";
    }
};
} // namespace picoos::releases
