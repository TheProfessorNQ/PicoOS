#ifndef CALC_FIRMWARE_APP_TCP_STREAM_PROVIDER_HPP
#define CALC_FIRMWARE_APP_TCP_STREAM_PROVIDER_HPP

#include <calc/api.h>
#include <cstdint>

namespace calc::app {

// Adapter-neutral owner for the one foreground TCP stream exposed to apps.
// Implementations may use CYW43/lwIP or a wired controller; applications see
// only CalcTcpStreamApi and PicoOS always reclaims the stream on app exit.
class TcpStreamProvider {
public:
    virtual ~TcpStreamProvider() = default;
    [[nodiscard]] virtual bool available() const = 0;
    [[nodiscard]] virtual const CalcTcpStreamApi* api() const = 0;
    [[nodiscard]] virtual CalcResult restore_after_application() = 0;
    // Conservative default: only a backend that can prove no handshake ever
    // completed may authorize retrying an opened connection on another route.
    [[nodiscard]] virtual bool connect_retry_safe() const { return false; }
    // Release a partially opened TCP socket without disturbing other services.
    [[nodiscard]] virtual CalcResult abandon_open() { return restore_after_application(); }
    // Drop queued transmissions before station power-off (no later replay).
    virtual void abort_for_standby() {}
    // Same foreground owner and selected interface. Lookup ownership survives
    // failure until cancel succeeds; no application pointers retained.
    virtual CalcResult resolve_begin(const char*,std::uint32_t,std::uint32_t) {return CALC_ERROR_UNSUPPORTED;}
    virtual CalcResult resolve_poll(std::uint8_t[4]) {return CALC_ERROR_UNSUPPORTED;}
    virtual CalcResult resolve_cancel() {return CALC_OK;}
};

// Used at exit and before exposing a new foreground table. Failed cleanup
// retains ownership inside the provider and revokes the old table; a later
// attempt retries cleanup instead of handing stale handles to another app.
inline CalcResult restore_tcp_stream(TcpStreamProvider* provider,CalcApi& api) {
    api.capabilities &= ~CALC_CAPABILITY_TCP_STREAM;
    api.tcp_stream = nullptr;
    if(provider==nullptr) return CALC_OK;
    const auto result=provider->restore_after_application();
    if(result!=CALC_OK) return result;
    if(provider->available()) {
        api.tcp_stream=provider->api();
        if(api.tcp_stream!=nullptr) api.capabilities|=CALC_CAPABILITY_TCP_STREAM;
    }
    return CALC_OK;
}

// Shell-only between foreground apps. Never replace ownership if cleanup
// fails, and never change the provider underneath an active socket.
inline CalcResult select_tcp_stream(TcpStreamProvider*& current,
                                    TcpStreamProvider* next, CalcApi& api) {
    const auto result = restore_tcp_stream(current, api);
    if (result != CALC_OK) return result;
    current = next;
    return restore_tcp_stream(current, api);
}

}  // namespace calc::app

#endif
