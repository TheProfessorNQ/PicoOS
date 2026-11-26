#include "app/tcp_router.hpp"
#include "app/launch_connectivity.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <algorithm>
#include <string>

namespace {
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
class Provider final : public calc::app::TcpStreamProvider {
public:
    std::uint64_t& now;
    bool ready{true}, safe{true};
    unsigned opens{}, closes{}, restores{}, abandoned{}, writes{}, reads{};
    unsigned lookups{},cancels{};
    CalcResult lookup_result{CALC_ERROR_WOULD_BLOCK},cancel_result{CALC_OK};
    std::array<std::uint8_t,4> answer{10,0,0,1};
    std::string hostname;
    CalcResult resolve_begin(const char* name,std::uint32_t,std::uint32_t seed) override {
        require(seed!=0,"secure random seed supplied");hostname=name;++lookups;return CALC_OK;
    }
    CalcResult resolve_poll(std::uint8_t out[4]) override {
        if(lookup_result==CALC_OK)std::copy(answer.begin(),answer.end(),out);
        return lookup_result;
    }
    CalcResult resolve_cancel() override {++cancels;return cancel_result;}
    CalcResult open_result{CALC_OK}, close_result{CALC_OK}, status_result{CALC_OK}, cleanup_result{CALC_OK};
    CalcTcpStreamOpenRequest last{};
    CalcTcpStreamStatus state{sizeof(CalcTcpStreamStatus), CALC_TCP_STREAM_CONNECTING, CALC_OK, 0, 0, 0};
    std::uint64_t started{};
    CalcTcpStreamHandle handle{};
    explicit Provider(std::uint64_t& clock) : now(clock) {}
    bool available() const override { return ready; }
    const CalcTcpStreamApi* api() const override { return ready ? &table : nullptr; }
    bool connect_retry_safe() const override { return safe; }
    CalcResult abandon_open() override { ++abandoned; return cleanup_result; }
    CalcResult restore_after_application() override {
        ++restores;
        if (cleanup_result == CALC_OK) handle = 0;
        return cleanup_result;
    }
    CalcTcpStreamApi table{sizeof(CalcTcpStreamApi), this,
        [](void* c, const CalcTcpStreamOpenRequest* r, CalcTcpStreamHandle* h) -> CalcResult {
            auto& p = *static_cast<Provider*>(c); ++p.opens; p.last = *r; p.started = p.now;
            if (p.open_result != CALC_OK) return p.open_result;
            p.handle = 77; *h = p.handle; return CALC_OK;
        },
        [](void* c, CalcTcpStreamHandle h, CalcTcpStreamStatus* s) -> CalcResult {
            auto& p = *static_cast<Provider*>(c);
            require(h == p.handle && h != 0, "router uses backend handle");
            if (p.status_result != CALC_OK) return p.status_result;
            if (p.state.state == CALC_TCP_STREAM_CONNECTING && p.now - p.started >= p.last.timeout_milliseconds) {
                p.state.state = CALC_TCP_STREAM_FAILED; p.state.result = CALC_ERROR_TIMEOUT;
            }
            *s = p.state; return CALC_OK;
        },
        [](void* c, CalcTcpStreamHandle, const void*, std::size_t n, std::size_t* written) -> CalcResult {
            auto& p = *static_cast<Provider*>(c); ++p.writes; *written = n; p.state.bytes_sent += n; return CALC_OK;
        },
        [](void* c, CalcTcpStreamHandle, void* out, std::size_t, std::size_t* read) -> CalcResult {
            auto& p = *static_cast<Provider*>(c); ++p.reads; *static_cast<char*>(out) = 'x'; *read = 1;
            ++p.state.bytes_received; return CALC_OK;
        },
        [](void* c, CalcTcpStreamHandle h) -> CalcResult {
            auto& p = *static_cast<Provider*>(c); require(h == p.handle && h != 0, "close correct backend");
            ++p.closes; if (p.close_result == CALC_OK) p.handle = 0; return p.close_result;
        }};
};
struct Fixture {
    std::uint64_t now{};
    bool link{true};
    calc::settings::TcpRoute preference{calc::settings::TcpRoute::automatic};
    Provider eth{now}, wifi{now};
    CalcSecureRandomApi random{sizeof(CalcSecureRandomApi),nullptr,
        [](void*,void* bytes,std::size_t size)->CalcResult{std::fill_n(static_cast<std::uint8_t*>(bytes),size,std::uint8_t{42});return CALC_OK;}};
    calc::app::TcpRouter router{eth, wifi, preference,
        [](void* c) { return static_cast<Fixture*>(c)->now; }, this,
        [](void* c) { return static_cast<Fixture*>(c)->link; }, this,&random};
    const CalcTcpStreamApi* api{router.api()};
    CalcTcpStreamHandle handle{};
    CalcTcpStreamOpenRequest request{sizeof(CalcTcpStreamOpenRequest), 0, {192,168,2,58}, 22, 0, 5000};
    CalcResult open() { return api->open(api->context, &request, &handle); }
    CalcTcpStreamStatus poll() {
        CalcTcpStreamStatus s{sizeof(CalcTcpStreamStatus)};
        require(api->status(api->context, handle, &s) == CALC_OK, "status succeeds"); return s;
    }
    void close() { require(api->close(api->context, handle) == CALC_OK, "close succeeds"); }
};
}

namespace {
void test_launch_connectivity() {
    struct Wired {
        bool linked{};
        int polls{};
        bool module_ready() const {return true;}
        bool available() const {return true;}
        void poll(){++polls;}
        CalcResult link_up(bool& out){out=linked;return CALC_OK;}
    } wired;
    struct Wifi {
        int leases{};
        struct Lease {
            Wifi* owner{};
            bool acquire(Wifi& wifi){if(!owner){owner=&wifi;++wifi.leases;}return true;}
            void reset(){if(owner){--owner->leases;owner=nullptr;}}
            ~Lease(){reset();}
        };
    } wifi;
    struct Bluetooth { bool warm{}; void set_launch_demand(bool active){warm=active;} } bt;
    using Route=calc::settings::TcpRoute;
    auto check=[&](unsigned flags,Route route,bool link,int polls,int leases,bool bluetooth){
        wired.linked=link;wired.polls=0;
        {
            calc::app::LaunchConnectivity demand(wired,wifi,bt,route);
            demand.apply(flags);
            demand.apply(flags); // Cached catalog and verified package match.
            require(wired.polls==polls && wifi.leases==leases && bt.warm==bluetooth,"launch starts only requested interfaces");
        }
        require(wifi.leases==0 && !bt.warm,"early return or app exit releases demand");
    };
    check(0,Route::automatic,false,0,0,false);
    check(CALC_CAPP_STARTUP_ROUTED,Route::automatic,true,1,0,false);
    check(CALC_CAPP_STARTUP_ROUTED,Route::automatic,false,1,1,false);
    check(CALC_CAPP_STARTUP_ROUTED,Route::ethernet_only,false,1,0,false);
    check(CALC_CAPP_STARTUP_ROUTED,Route::wifi_only,true,0,1,false);
    check(CALC_CAPP_STARTUP_ETHERNET,Route::wifi_only,false,1,0,false);
    check(CALC_CAPP_STARTUP_WIFI|CALC_CAPP_STARTUP_BLUETOOTH,Route::ethernet_only,true,0,1,true);
    calc::app::LaunchConnectivity replaced(wired,wifi,bt,Route::automatic);
    replaced.apply(CALC_CAPP_STARTUP_WIFI|CALC_CAPP_STARTUP_BLUETOOTH);
    replaced.apply(0);
    require(!bt.warm && wifi.leases==0,"package replacement releases stale catalog requests");
}
}
int main() {
    test_launch_connectivity();
    {
        Fixture f; f.request.timeout_milliseconds = 30'000;
        require(f.open() == CALC_OK, "cold-radio connection opens");
        f.now = 2000;
        require(f.poll().state == CALC_TCP_STREAM_CONNECTING && f.wifi.opens == 1 &&
                f.wifi.last.timeout_milliseconds == 28'000, "wired failure leaves Wi-Fi wake budget");
        f.now = 8000;
        require(f.poll().state == CALC_TCP_STREAM_CONNECTING, "six-second association does not exhaust connection");
        f.wifi.state.state = CALC_TCP_STREAM_CONNECTED;
        require(f.poll().state == CALC_TCP_STREAM_CONNECTED && f.eth.opens == 1 && f.wifi.opens == 1,
                "cold-radio success needs no second open");
        f.close();
    }
    {
        Fixture f; f.request.timeout_milliseconds = 30'000;
        require(f.open() == CALC_OK, "unavailable radio connection opens");
        f.now = 2000; static_cast<void>(f.poll());
        f.now = 30'000;
        require(f.poll().state == CALC_TCP_STREAM_FAILED && f.wifi.opens == 1,
                "long wake remains bounded by original deadline without automatic retries");
        f.close();
    }
    {
        Fixture f;
        require(f.api->open_hostname(f.api->context,"host.example",22,5000,&f.handle)==CALC_OK,"hostname open");
        require(f.eth.lookups==1&&!f.eth.opens,"lookup precedes connect");
        f.now=2000;require(f.poll().state==CALC_TCP_STREAM_CONNECTING&&f.wifi.lookups==1,"DNS timeout falls back to selected Wi-Fi DNS");
        require(f.eth.cancels&&f.wifi.hostname=="host.example"&&!f.wifi.opens,"cancel before fallback, preserve name");
        f.wifi.answer={192,168,2,58};f.wifi.lookup_result=CALC_OK;f.now=2100;
        static_cast<void>(f.poll());
        require(f.wifi.opens==1&&f.wifi.last.ipv4_address[3]==58&&f.wifi.last.timeout_milliseconds==2900,"connect uses resolved address and remaining original budget");
        f.wifi.state.state=CALC_TCP_STREAM_CONNECTED;
        require(f.poll().state==CALC_TCP_STREAM_CONNECTED,"same handle connects after DNS fallback");f.close();
    }
    {
        Fixture f;require(f.api->open_hostname(f.api->context,"host.example",22,5000,&f.handle)==CALC_OK,"lookup open before cancellation fault");
        f.eth.cancel_result=CALC_ERROR_IO;f.now=2000;
        require(f.poll().state==CALC_TCP_STREAM_FAILED&&!f.wifi.lookups,"DNS cleanup failure prevents parallel owner");
        f.eth.cancel_result=CALC_OK;f.close();
        require(f.open()==CALC_OK&&f.eth.opens==1,"numeric open after named cleanup");f.close();
    }
    {
        Fixture f;require(f.api->open_hostname(f.api->context,"bad/name",22,5000,&f.handle)==CALC_ERROR_INVALID_ARGUMENT&&!f.eth.lookups,"invalid hostname never touches network");
        require(f.api->open_hostname(f.api->context,"host.example",0,5000,&f.handle)==CALC_ERROR_INVALID_ARGUMENT,"invalid port releases name allocation");
        require(f.open()==CALC_OK,"numeric open after invalid hostname request");f.close();
    }
    {
        Fixture f; require(f.open() == CALC_OK && f.eth.opens == 1 && f.wifi.opens == 0, "Ethernet first");
        require(f.eth.last.timeout_milliseconds == 2000, "Ethernet gets bounded slice");
        std::size_t n = 99; const char command = 'x';
        require(f.api->write(f.api->context, f.handle, &command, 1, &n) == CALC_ERROR_WOULD_BLOCK &&
                n == 0 && f.eth.writes == 0, "no payload buffered or sent while connecting");
        f.now = 2000;
        require(f.poll().state == CALC_TCP_STREAM_CONNECTING && f.wifi.opens == 1 && f.eth.closes == 1,
                "timeout closes Ethernet before Wi-Fi starts");
        require(f.wifi.last.timeout_milliseconds == 3000 && f.wifi.last.port == 22 &&
                f.wifi.last.ipv4_address[3] == 58, "same target and remaining deadline");
        f.wifi.state.state = CALC_TCP_STREAM_CONNECTED;
        require(f.poll().state == CALC_TCP_STREAM_CONNECTED, "Wi-Fi connects under original handle");
        require(f.api->write(f.api->context, f.handle, &command, 1, &n) == CALC_OK && f.wifi.writes == 1,
                "payload sent once over selected route");
        f.close();
    }
    for (const bool configured : {true, false}) {
        Fixture f; f.link = false; f.eth.ready = configured;
        require(f.open() == CALC_OK && f.wifi.opens == 1 && f.eth.opens == 0 &&
                f.wifi.last.timeout_milliseconds == 5000, "no Ethernet link skips directly to Wi-Fi"); f.close();
    }
    {
        Fixture f; f.eth.open_result = CALC_ERROR_NOT_FOUND;
        require(f.open() == CALC_OK && f.eth.abandoned == 1 && f.wifi.opens == 1,
                "immediate Ethernet connection failure falls back after cleanup"); f.close();
    }
    {
        Fixture f; f.eth.open_result = CALC_ERROR_IO; f.eth.cleanup_result = CALC_ERROR_IO;
        require(f.open() == CALC_ERROR_IO && f.handle == 0 && f.wifi.opens == 0,
                "failed partial-open cleanup prevents fallback");
        require(f.open() == CALC_ERROR_RESOURCE_BUSY, "unreleased owner blocks new socket");
        f.eth.cleanup_result = CALC_OK;
        require(f.router.restore_after_application() == CALC_OK, "cleanup can be retried");
    }
    {
        Fixture f; f.preference = calc::settings::TcpRoute::ethernet_only;
        require(f.open() == CALC_OK && f.eth.last.timeout_milliseconds == 5000, "forced Ethernet full budget");
        f.now = 5000; require(f.poll().state == CALC_TCP_STREAM_FAILED && f.wifi.opens == 0, "forced Ethernet never falls back"); f.close();
        f.link = false; require(f.open() == CALC_ERROR_NOT_FOUND && f.wifi.opens == 0, "forced disconnected route fails");
    }
    {
        Fixture f; f.preference = calc::settings::TcpRoute::wifi_only;
        require(f.open() == CALC_OK && f.eth.opens == 0 && f.wifi.opens == 1, "forced Wi-Fi ignores live Ethernet"); f.close();
    }
    {
        Fixture f; f.wifi.ready = false;
        require(f.open() == CALC_OK && f.eth.last.timeout_milliseconds == 5000, "only available route gets full budget"); f.close();
    }
    for (const bool hidden_handshake : {false, true}) {
        Fixture f; require(f.open() == CALC_OK, "open before established failure");
        if (!hidden_handshake) { f.eth.state.state = CALC_TCP_STREAM_CONNECTED; static_cast<void>(f.poll()); }
        f.eth.safe = false; f.eth.state.state = CALC_TCP_STREAM_FAILED; f.eth.state.result = CALC_ERROR_IO;
        require(f.poll().state == CALC_TCP_STREAM_FAILED && f.wifi.opens == 0,
                "no fallback after handshake, even if failure arrived before first status poll"); f.close();
    }
    {
        Fixture f; require(f.open() == CALC_OK, "open before close failure"); f.eth.close_result = CALC_ERROR_IO;
        f.now = 2000; require(f.poll().state == CALC_TCP_STREAM_FAILED && f.wifi.opens == 0,
                "failed close prevents second transport");
        f.eth.close_result = CALC_OK; f.close();
    }
    {
        Fixture f; require(f.open() == CALC_OK, "open before total timeout");
        f.now = 5001; require(f.poll().state == CALC_TCP_STREAM_FAILED && f.wifi.opens == 0,
                "late polling never extends overall deadline"); f.close();
    }
    {
        Fixture f; f.request.timeout_milliseconds = 200;
        require(f.open() == CALC_OK && f.eth.last.timeout_milliseconds == 100, "short budget split is valid");
        f.now = 100; static_cast<void>(f.poll());
        require(f.wifi.last.timeout_milliseconds == 100, "short fallback respects minimum");
        f.now = 200; require(f.poll().state == CALC_TCP_STREAM_FAILED, "both attempts timeout within budget"); f.close();
    }
    {
        Fixture f; require(f.open() == CALC_OK, "open before app exit"); const auto old = f.handle;
        require(f.router.restore_after_application() == CALC_OK && f.wifi.opens == 0, "app exit cancels without fallback");
        CalcTcpStreamStatus s{sizeof(CalcTcpStreamStatus)};
        require(f.api->status(f.api->context, old, &s) == CALC_ERROR_INVALID_ARGUMENT, "old handle invalid after exit");
        f.preference = calc::settings::TcpRoute::wifi_only;
        require(f.open() == CALC_OK && f.handle != old && f.wifi.opens == 1, "next open re-evaluates preference and generates handle"); f.close();
    }
    {
        Fixture f; require(f.open() == CALC_OK, "open before receive and peer close");
        f.eth.state.state = CALC_TCP_STREAM_PEER_CLOSED; f.eth.safe = false;
        char byte{}; std::size_t n{};
        require(f.api->read(f.api->context, f.handle, &byte, 1, &n) == CALC_OK && n == 1 && byte == 'x' &&
                f.wifi.opens == 0, "peer EOF still delegates draining buffered data without fallback"); f.close();
    }
    {
        Fixture f; f.request.flags = 3;
        require(f.open() == CALC_ERROR_INVALID_ARGUMENT && f.eth.opens == 0 && f.wifi.opens == 0, "invalid requests touch no transport");
        f.request.flags = 0; f.eth.status_result = CALC_ERROR_IO; require(f.open() == CALC_OK, "open before uncertain read");
        require(f.poll().state == CALC_TCP_STREAM_FAILED && f.wifi.opens == 0, "unreadable connection state fails closed"); f.close();
    }
    {
        Fixture f; require(f.open() == CALC_OK, "open before preference change");
        f.preference = calc::settings::TcpRoute::ethernet_only;
        f.now = 2000;
        char byte{}; std::size_t n = 99;
        require(f.api->read(f.api->context, f.handle, &byte, 1, &n) == CALC_ERROR_WOULD_BLOCK &&
                n == 0 && f.wifi.opens == 1, "read progresses fallback; route preference sampled only at open");
        require(f.router.restore_after_application() == CALC_OK && f.wifi.handle == 0,
                "exit during Wi-Fi fallback reclaims second attempt");
    }
    {
        Fixture f; require(f.open()==CALC_OK,"open before standby");
        f.eth.state.state=CALC_TCP_STREAM_CONNECTED;static_cast<void>(f.poll());
        const auto handle=f.handle;
        f.eth.close_result=CALC_ERROR_IO;
        require(f.router.suspend()==CALC_ERROR_IO && f.eth.handle!=0,"failed standby close retains ownership");
        require(f.poll().state==CALC_TCP_STREAM_FAILED && f.wifi.opens==0,"standby never falls back or replays");
        f.eth.close_result=CALC_OK;
        require(f.router.suspend()==CALC_OK && f.eth.handle==0,"retry retires the socket");
        require(f.handle==handle && f.poll().result==CALC_ERROR_CANCELLED,"app receives failure on retained outer handle");
        f.close();require(f.open()==CALC_OK,"explicit reconnect after wake allowed");f.close();
    }
    for (const auto route : {calc::settings::TcpRoute::ethernet_only,
                             calc::settings::TcpRoute::wifi_only}) {
        Fixture f; f.preference=route;
        auto& provider=route==calc::settings::TcpRoute::ethernet_only ? f.eth : f.wifi;
        require(f.open()==CALC_OK,"open selected route before sleep/read regression");
        provider.state.state=CALC_TCP_STREAM_CONNECTED;
        require(f.poll().state==CALC_TCP_STREAM_CONNECTED,"establish before sleep");
        const auto old=f.handle;
        const auto cancelled_io=[&] {
            char byte{};std::size_t n=99;
            // Apps may read before polling status on the first frame after wake.
            require(f.api->read(f.api->context,old,&byte,1,&n)==CALC_ERROR_CANCELLED &&
                    n==0 && provider.reads==0,"sleep read never touches retired or closing transport");
            n=99;
            require(f.api->write(f.api->context,old,&byte,1,&n)==CALC_ERROR_CANCELLED &&
                    n==0 && provider.writes==0,"sleep write never sends or replays");
        };
        provider.close_result=CALC_ERROR_IO;
        require(f.router.suspend()==CALC_ERROR_IO,"retain failed close for retry");
        cancelled_io();
        provider.close_result=CALC_OK;
        require(f.router.suspend()==CALC_OK && provider.handle==0,"retire transport on retry");
        cancelled_io();
        require(f.poll().result==CALC_ERROR_CANCELLED,"retained outer handle reports cancellation");
        f.close();require(f.open()==CALC_OK && f.handle!=old,"explicit reconnect has new handle");
        require(f.poll().state==CALC_TCP_STREAM_CONNECTED,"new connection usable after sleep");
        char byte{};std::size_t n{};
        require(f.api->read(f.api->context,f.handle,&byte,1,&n)==CALC_OK && n==1,
                "new connection reads normally");
        require(provider.opens==2 && f.eth.opens+f.wifi.opens==2,"no hidden fallback or reopen");
        f.close();
    }
    {
        Fixture f; f.request.flags=CALC_TCP_OPEN_ETHERNET_ONLY;
        f.preference=calc::settings::TcpRoute::wifi_only;
        require(f.open()==CALC_OK && f.eth.opens==1 && f.eth.last.flags==0,"explicit wired scope");
        f.now=5001; require(f.poll().state==CALC_TCP_STREAM_FAILED && f.wifi.opens==0,"wired scan cannot fall back");
        f.close();
    }
    {
        Fixture f; f.request.flags=CALC_TCP_OPEN_WIFI_ONLY; f.preference=calc::settings::TcpRoute::ethernet_only;
        require(f.open()==CALC_OK && f.wifi.opens==1 && f.wifi.last.flags==0 && !f.eth.opens,"scoped Wi-Fi bypasses default Ethernet");
        f.close();
    }
    std::cout << "TCP routing, deadlines, cleanup, no replay and handle ownership passed\n";
}
