#ifndef CALC_APP_TCP_ROUTER_HPP
#define CALC_APP_TCP_ROUTER_HPP

#include "app/tcp_stream_provider.hpp"
#include <calc/settings.hpp>
#include <memory>
#include <array>

namespace calc::app {

// One foreground owner; no worker, allocation, buffered payload or replay.
// Preferences are sampled at open, and the selected route is pinned at connect.
class TcpRouter final : public TcpStreamProvider {
public:
    using Clock = std::uint64_t (*)(void*);
    using Ready = bool (*)(void*);
    TcpRouter(TcpStreamProvider& ethernet, TcpStreamProvider& wifi,
              const settings::TcpRoute& preference, Clock clock, void* clock_context,
              Ready ethernet_ready, void* ethernet_context,const CalcSecureRandomApi* random=nullptr);
    bool available() const override;
    const CalcTcpStreamApi* api() const override { return available() ? &api_ : nullptr; }
    CalcResult restore_after_application() override;
    // Retain the app's handle as FAILED; never reconnect/replay after sleep.
    CalcResult suspend();

private:
    CalcResult open(const CalcTcpStreamOpenRequest&, CalcTcpStreamHandle&);
    CalcResult open_named(const char*,std::uint16_t,std::uint32_t,CalcTcpStreamHandle&);
    CalcResult start(TcpStreamProvider&, std::uint32_t timeout);
    CalcResult progress();
    CalcResult fallback();
    CalcResult release();
    CalcResult close(CalcTcpStreamHandle);
    bool valid(CalcTcpStreamHandle h) const { return h != 0 && h == handle_; }
    std::uint32_t remaining() const;
    void fail(CalcResult result);
    static CalcResult open_cb(void*, const CalcTcpStreamOpenRequest*, CalcTcpStreamHandle*);
    static CalcResult status_cb(void*, CalcTcpStreamHandle, CalcTcpStreamStatus*);
    static CalcResult write_cb(void*, CalcTcpStreamHandle, const void*, std::size_t, std::size_t*);
    static CalcResult read_cb(void*, CalcTcpStreamHandle, void*, std::size_t, std::size_t*);
    static CalcResult close_cb(void*, CalcTcpStreamHandle);
    static CalcResult hostname_cb(void*,const char*,std::uint16_t,std::uint32_t,CalcTcpStreamHandle*);

    TcpStreamProvider& ethernet_;
    TcpStreamProvider& wifi_;
    const settings::TcpRoute& preference_;
    Clock clock_;
    void* clock_context_;
    Ready ethernet_ready_;
    void* ethernet_context_;
    TcpStreamProvider* active_{};
    const CalcTcpStreamApi* backend_{};
    CalcTcpStreamHandle inner_{};
    CalcTcpStreamHandle handle_{}, generation_{};
    CalcTcpStreamOpenRequest request_{};
    CalcTcpStreamStatus snapshot_{sizeof(CalcTcpStreamStatus), 0, CALC_OK, 0, 0, 0};
    std::uint64_t opened_{};
    bool may_fallback_{}, established_{};
    struct NamedTarget {std::array<char,254> name{};std::uint64_t started{};std::uint32_t budget{};bool resolving{};};
    std::unique_ptr<NamedTarget> named_;
    const CalcSecureRandomApi* random_{};
    CalcTcpStreamApi api_{sizeof(CalcTcpStreamApi), this, open_cb, status_cb, write_cb, read_cb, close_cb,hostname_cb};
};
}
#endif
