#include "app/tcp_router.hpp"
#include <algorithm>
#include <calc/dns.hpp>
#include <new>
#include <cstdio>

namespace calc::app {
namespace {
bool retryable(CalcResult result) {
    return result == CALC_ERROR_TIMEOUT || result == CALC_ERROR_IO ||
           result == CALC_ERROR_NOT_FOUND || result == CALC_ERROR_INVALID_STATE ||
           result == CALC_ERROR_UNSUPPORTED;
}
}

TcpRouter::TcpRouter(TcpStreamProvider& ethernet, TcpStreamProvider& wifi,
                     const settings::TcpRoute& preference, Clock clock, void* clock_context,
                     Ready ethernet_ready, void* ethernet_context,const CalcSecureRandomApi* random)
    : ethernet_(ethernet), wifi_(wifi), preference_(preference), clock_(clock),
      clock_context_(clock_context), ethernet_ready_(ethernet_ready), ethernet_context_(ethernet_context),random_(random) {}

bool TcpRouter::available() const { return ethernet_.available() || wifi_.available(); }

CalcResult TcpRouter::suspend() {
    // The old connection is no longer readable, even if checked close needs
    // a retry. A retained app handle reports cancellation after wake; it must
    // not take the established-stream buffered-read path after release().
    established_ = false;
    if(handle_) fail(CALC_ERROR_CANCELLED);
    if(active_)active_->abort_for_standby();
    return release();
}

std::uint32_t TcpRouter::remaining() const {
    const auto elapsed = clock_(clock_context_) - opened_;
    return elapsed >= request_.timeout_milliseconds ? 0U
        : request_.timeout_milliseconds - static_cast<std::uint32_t>(elapsed);
}

void TcpRouter::fail(CalcResult result) {
    may_fallback_ = false;
    snapshot_.state = CALC_TCP_STREAM_FAILED;
    snapshot_.result = result;
}

CalcResult TcpRouter::release() {
    if (!active_) return CALC_OK;
    if(named_){const auto dns=active_->resolve_cancel();if(dns!=CALC_OK)return dns;named_->resolving=false;}
    const auto result = inner_ ? backend_->close(backend_->context, inner_) : active_->abandon_open();
    if (result != CALC_OK) return result; // Retain ownership; no second socket.
    active_ = nullptr;
    backend_ = nullptr;
    inner_ = 0;
    return CALC_OK;
}

CalcResult TcpRouter::start(TcpStreamProvider& provider, std::uint32_t timeout) {
    backend_ = provider.api();
    if (!backend_) return CALC_ERROR_UNSUPPORTED;
    active_ = &provider;
    std::printf("tcp_route attempt=%s named=%u budget_ms=%lu elapsed_ms=%llu\n",
        &provider == &ethernet_ ? "ethernet" : "wifi", named_ ? 1U : 0U,
        static_cast<unsigned long>(timeout),
        static_cast<unsigned long long>(clock_(clock_context_) - opened_));
    auto attempt = request_;
    attempt.timeout_milliseconds = timeout;
    inner_ = 0;
    snapshot_ = {sizeof(CalcTcpStreamStatus), CALC_TCP_STREAM_CONNECTING, CALC_OK, 0, 0, 0};
    if(named_){
        named_->started=clock_(clock_context_);named_->budget=timeout;named_->resolving=true;
        if(!random_||!random_->fill)return CALC_ERROR_UNSUPPORTED;
        std::uint32_t seed{};const auto r=random_->fill(random_->context,&seed,sizeof(seed));
        if(r!=CALC_OK)return r;
        return provider.resolve_begin(named_->name.data(),timeout,seed);
    }
    return backend_->open(backend_->context, &attempt, &inner_);
}

CalcResult TcpRouter::open_named(const char* name,std::uint16_t port,std::uint32_t timeout,CalcTcpStreamHandle& out){
    out=0;if(!name)return CALC_ERROR_INVALID_ARGUMENT;
    std::size_t n=0;while(n<254 && name[n])++n;
    if(n==254||!network::dns::valid_name({name,n}))return CALC_ERROR_INVALID_ARGUMENT;
    if(handle_||active_||named_)return CALC_ERROR_RESOURCE_BUSY;
    named_.reset(new(std::nothrow) NamedTarget);if(!named_)return CALC_ERROR_OUT_OF_MEMORY;
    std::copy_n(name,n,named_->name.begin());
    // Address is not consumed until the selected provider resolves the name.
    CalcTcpStreamOpenRequest request{sizeof(request),0,{1,0,0,0},port,0,timeout};
    const auto result=open(request,out);
    if(result!=CALC_OK && !active_)named_.reset();
    return result;
}

CalcResult TcpRouter::fallback() {
    may_fallback_ = false;
    const auto cleaned = release();
    if (cleaned != CALC_OK) return cleaned;
    const auto timeout = remaining();
    if (timeout < 100U) return CALC_ERROR_TIMEOUT;
    return start(wifi_, timeout);
}

CalcResult TcpRouter::open(const CalcTcpStreamOpenRequest& request, CalcTcpStreamHandle& out) {
    out = 0;
    if (request.struct_size < sizeof(request) || request.flags > CALC_TCP_OPEN_WIFI_ONLY || request.reserved || !request.port ||
        request.timeout_milliseconds < 100U || request.timeout_milliseconds > 30'000U ||
        !(request.ipv4_address[0] | request.ipv4_address[1] | request.ipv4_address[2] | request.ipv4_address[3]) ||
        !clock_ || static_cast<unsigned>(preference_) > static_cast<unsigned>(settings::TcpRoute::wifi_only))
        return CALC_ERROR_INVALID_ARGUMENT;
    if (handle_ || active_) return CALC_ERROR_RESOURCE_BUSY;
    request_ = request;
    const bool ethernet_only = request.flags == CALC_TCP_OPEN_ETHERNET_ONLY;
    const bool wifi_only = request.flags == CALC_TCP_OPEN_WIFI_ONLY;
    if (wifi_only && !wifi_.available()) return CALC_ERROR_NOT_FOUND;
    request_.flags = 0;
    opened_ = clock_(clock_context_);
    established_ = false;
    const bool wired = !wifi_only && (ethernet_only || preference_ != settings::TcpRoute::wifi_only) && ethernet_.available() &&
        (!ethernet_ready_ || ethernet_ready_(ethernet_context_));
    if (!wired && !wifi_only && (ethernet_only || preference_ == settings::TcpRoute::ethernet_only)) return CALC_ERROR_NOT_FOUND;
    may_fallback_ = !ethernet_only && wired && preference_ == settings::TcpRoute::automatic && wifi_.available();
    // Reserve at least half the caller's original deadline for Wi-Fi; never
    // wait more than two seconds on Ethernet when both routes are available.
    const auto budget = may_fallback_ && request.timeout_milliseconds >= 200U
        ? std::min<std::uint32_t>(2'000U, request.timeout_milliseconds / 2U) : request.timeout_milliseconds;
    auto result = start(wired ? ethernet_ : wifi_, budget);
    if (result != CALC_OK && may_fallback_ && retryable(result)) result = fallback();
    if (result != CALC_OK) {
        const auto cleaned = release();
        return cleaned == CALC_OK ? result : cleaned;
    }
    if (++generation_ == 0) ++generation_;
    handle_ = generation_;
    out = handle_;
    return CALC_OK;
}

CalcResult TcpRouter::progress() {
    if (snapshot_.state == CALC_TCP_STREAM_FAILED) return CALC_OK;
    if(named_ && named_->resolving){
        std::uint8_t address[4]{};
        const auto elapsed=clock_(clock_context_)-named_->started;
        auto r=elapsed>=named_->budget?static_cast<CalcResult>(CALC_ERROR_TIMEOUT):active_->resolve_poll(address);
        if(r==CALC_ERROR_WOULD_BLOCK)return CALC_OK;
        if(r==CALC_OK){
            r=active_->resolve_cancel();
            if(r!=CALC_OK){fail(r);return CALC_OK;}
            named_->resolving=false;
            auto attempt=request_;std::copy_n(address,4,attempt.ipv4_address);
            attempt.timeout_milliseconds=static_cast<std::uint32_t>(named_->budget-elapsed);
            if(attempt.timeout_milliseconds<100)r=CALC_ERROR_TIMEOUT;
            else r=backend_->open(backend_->context,&attempt,&inner_);
        }
        if(r!=CALC_OK){
            if(may_fallback_ && retryable(r))r=fallback();
            if(r!=CALC_OK)fail(r);
        }
        return CALC_OK;
    }
    auto next = snapshot_;
    const auto result = backend_->status(backend_->context, inner_, &next);
    if (result == CALC_ERROR_WOULD_BLOCK) {
        if (!established_ && remaining() == 0) fail(CALC_ERROR_TIMEOUT);
        return CALC_OK;
    }
    if (result != CALC_OK) {
        fail(result); // Uncertain transport state is never grounds for replay.
        return CALC_OK;
    }
    snapshot_ = next;
    if (!established_ && (next.state == CALC_TCP_STREAM_CONNECTED || next.state == CALC_TCP_STREAM_FAILED))
        std::printf("tcp_route outcome=%s route=%s result=%d elapsed_ms=%llu\n",
            next.state == CALC_TCP_STREAM_CONNECTED ? "connected" : "failed",
            active_ == &ethernet_ ? "ethernet" : "wifi", static_cast<int>(next.result),
            static_cast<unsigned long long>(clock_(clock_context_) - opened_));
    if (next.state == CALC_TCP_STREAM_CONNECTED || next.state == CALC_TCP_STREAM_PEER_CLOSED ||
        next.bytes_sent || next.bytes_received) established_ = true;
    const bool connect_failed = next.state == CALC_TCP_STREAM_FAILED && retryable(next.result);
    if (connect_failed && !established_ && may_fallback_ && active_->connect_retry_safe()) {
        const auto retried = fallback();
        if (retried != CALC_OK) fail(retried);
    } else if (!established_ && next.state == CALC_TCP_STREAM_CONNECTING && remaining() == 0) {
        fail(CALC_ERROR_TIMEOUT);
    }
    return CALC_OK;
}

CalcResult TcpRouter::close(CalcTcpStreamHandle h) {
    if (!valid(h)) return CALC_ERROR_INVALID_ARGUMENT;
    may_fallback_ = false;
    const auto result = release();
    if (result == CALC_OK) {handle_ = 0;named_.reset();}
    else fail(result);
    return result;
}

CalcResult TcpRouter::restore_after_application() {
    may_fallback_ = false;
    const auto eth_dns=ethernet_.resolve_cancel(),wifi_dns=wifi_.resolve_cancel();
    if(eth_dns!=CALC_OK||wifi_dns!=CALC_OK){const auto r=eth_dns!=CALC_OK?eth_dns:wifi_dns;fail(r);return r;}
    // Attempt both even if one fails, retaining ownership until all are clean.
    const auto wired = ethernet_.restore_after_application();
    const auto wireless = wifi_.restore_after_application();
    const auto result = wired != CALC_OK ? wired : wireless;
    if (result != CALC_OK) { fail(result); return result; }
    handle_ = inner_ = 0;
    active_ = nullptr;
    backend_ = nullptr;
    established_ = false;
    named_.reset();
    return CALC_OK;
}

CalcResult TcpRouter::open_cb(void* c, const CalcTcpStreamOpenRequest* r, CalcTcpStreamHandle* h) {
    if (h) *h = 0;
    if (!c || !r || !h) return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<TcpRouter*>(c)->open(*r, *h);
}
CalcResult TcpRouter::status_cb(void* c, CalcTcpStreamHandle h, CalcTcpStreamStatus* s) {
    if (!c || !s || s->struct_size < sizeof(*s)) return CALC_ERROR_INVALID_ARGUMENT;
    auto& self = *static_cast<TcpRouter*>(c);
    if (!self.valid(h)) return CALC_ERROR_INVALID_ARGUMENT;
    static_cast<void>(self.progress());
    *s = self.snapshot_;
    return CALC_OK;
}
CalcResult TcpRouter::write_cb(void* c, CalcTcpStreamHandle h, const void* data, std::size_t size, std::size_t* written) {
    if (written) *written = 0;
    if (!c || !data || !written || !size || size > CALC_TCP_STREAM_MAXIMUM_IO_BYTES) return CALC_ERROR_INVALID_ARGUMENT;
    auto& self = *static_cast<TcpRouter*>(c);
    if (!self.valid(h)) return CALC_ERROR_INVALID_ARGUMENT;
    // Connected backends already poll in write/read; avoid doubling SPI work.
    if (!self.established_) static_cast<void>(self.progress());
    if (self.snapshot_.state == CALC_TCP_STREAM_FAILED) return self.snapshot_.result;
    if (self.snapshot_.state == CALC_TCP_STREAM_CONNECTING) return CALC_ERROR_WOULD_BLOCK;
    self.established_ = true;
    return self.backend_->write(self.backend_->context, self.inner_, data, size, written);
}
CalcResult TcpRouter::read_cb(void* c, CalcTcpStreamHandle h, void* data, std::size_t size, std::size_t* received) {
    if (received) *received = 0;
    if (!c || !data || !received || !size || size > CALC_TCP_STREAM_MAXIMUM_IO_BYTES) return CALC_ERROR_INVALID_ARGUMENT;
    auto& self = *static_cast<TcpRouter*>(c);
    if (!self.valid(h)) return CALC_ERROR_INVALID_ARGUMENT;
    if (!self.established_) static_cast<void>(self.progress());
    // Preserve the backend's buffered-data/EOF semantics after establishment.
    if (self.snapshot_.state == CALC_TCP_STREAM_FAILED && !self.established_) return self.snapshot_.result;
    if (self.snapshot_.state == CALC_TCP_STREAM_CONNECTING) return CALC_ERROR_WOULD_BLOCK;
    return self.backend_->read(self.backend_->context, self.inner_, data, size, received);
}
CalcResult TcpRouter::close_cb(void* c, CalcTcpStreamHandle h) {
    if (!c) return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<TcpRouter*>(c)->close(h);
}
CalcResult TcpRouter::hostname_cb(void* c,const char* name,std::uint16_t port,std::uint32_t timeout,CalcTcpStreamHandle* out){
    if(out)*out=0;
    if(!c||!out)return CALC_ERROR_INVALID_ARGUMENT;
    return static_cast<TcpRouter*>(c)->open_named(name,port,timeout,*out);
}
}
