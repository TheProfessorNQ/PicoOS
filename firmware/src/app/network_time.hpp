#ifndef CALC_FIRMWARE_APP_NETWORK_TIME_HPP
#define CALC_FIRMWARE_APP_NETWORK_TIME_HPP

#include "app/wall_clock.hpp"

#include <calc/network_config.hpp>
#include <calc/wifi_profiles.hpp>

#include <atomic>
#include <cstdint>

namespace calc::app {

enum class NetworkTimeStatus : std::uint8_t {
    disabled,
    connecting,
    awaiting_time,
    synchronized,
    failed,
    idle,
};

class NetworkTime final {
public:
    // A resident service keeps its lease until every socket/job is closed.
    // Acquisition only posts demand; maintenance alone changes station state.
    class Lease final {
    public:
        Lease()=default;
        ~Lease(){reset();}
        Lease(const Lease&)=delete;
        Lease& operator=(const Lease&)=delete;
        bool acquire(NetworkTime& network){
            if(owner_)return owner_==&network;
            if(!network.acquire())return false;
            owner_=&network;return true;
        }
        void reset(){if(owner_){owner_->release();owner_=nullptr;}}
        explicit operator bool() const{return owner_!=nullptr;}
    private: NetworkTime* owner_{};
    };
    explicit NetworkTime(WallClock& wall_clock);
    ~NetworkTime();

    [[nodiscard]] bool start_from_sd(bool radio_ready, bool storage_ready);
    void poll();
    // Request/acknowledgement belongs to the existing maintenance owner.
    void request_standby(bool asleep) { standby_requested_.store(asleep); }
    bool standby_ready() const { return standby_ready_.load(); }
    [[nodiscard]] bool wifi_ready() const;
    [[nodiscard]] bool available() const {return permitted_.load();}
    // Worker-only, cancellable join wait. Caller already holds a Lease.
    CalcResult wait_ready(const std::atomic_bool* cancelled=nullptr);
    [[nodiscard]] NetworkTimeStatus status() const { return status_.load(); }
    [[nodiscard]] network::ConfigError config_error() const { return config_error_; }
    [[nodiscard]] const network::Config& config() const { return config_; }
    [[nodiscard]] wifi::Backend wifi_settings();
    [[nodiscard]] const wifi::Catalog& profiles() const { return profiles_; }
    static void receive_time(std::uint32_t seconds, std::uint32_t microseconds);
    // Consumed only by the maintenance owner; callers never race its state.
    void request_reconnect() { reconnect_requested_.store(true); }
    [[nodiscard]] std::uint32_t disconnect_count() const { return disconnects_.load(); }
    [[nodiscard]] std::uint32_t synchronization_count() const { return synchronizations_.load(); }

private:
    bool acquire();
    void release();
    void ensure_station();
    bool poll_demand(std::uint64_t now);
    [[nodiscard]] bool load_config();
    void start_sntp();
    void connect(std::uint64_t now);
    void backoff(std::uint64_t now);
    void stop_link();
    CalcResult save_profiles(const wifi::Catalog& catalog, unsigned command=1);
    CalcResult select_profile(std::size_t index);
    void describe(char* output, std::size_t size) const;
    bool apply_request(std::uint64_t now);
    struct ScanData;
    CalcResult request_scan();
    void scan_results(wifi::ScanResults& results) const;
    bool poll_scan(std::uint64_t now);
    bool scan_busy() const;

    static NetworkTime* active_;
    static network::Config config_;
    WallClock& wall_clock_;
    network::ConfigError config_error_{network::ConfigError::none};
    std::atomic<NetworkTimeStatus> status_{NetworkTimeStatus::disabled};
    std::uint32_t pending_seconds_{};
    std::uint32_t pending_microseconds_{};
    bool pending_{};
    bool sntp_started_{};
    enum class LinkPhase { disabled, connecting, backoff, online };
    LinkPhase link_phase_{LinkPhase::disabled};
    std::uint64_t deadline_ms_{};
    std::uint32_t retry_ms_{2'000U};
    std::atomic<bool> reconnect_requested_{};
    std::atomic<std::uint32_t> disconnects_{};
    std::atomic<std::uint32_t> synchronizations_{};
    // Shell writes profiles_ only while request_ is zero. The maintenance owner
    // copies it before acknowledging; it never writes profiles_ or accesses FAT.
    wifi::Catalog profiles_{};
    wifi::Catalog active_profiles_{};
    network::IpSettings connected_ip_{}; // maintenance owner only
    std::atomic<unsigned> request_{}; // 1=configuration; 2+index=explicit connect
    std::atomic<unsigned> current_profile_{};
    bool initialized_{};
    bool writable_{};
    std::uint8_t attempt_index_{};
    std::atomic<ScanData*> scan_{}; // Lazily allocated, OS lifetime; never UI-owned.
    std::atomic<bool> permitted_{};
    std::atomic<bool> standby_requested_{}, standby_ready_{};
    std::atomic<unsigned> leases_{};
    bool station_enabled_{};
    std::uint64_t time_window_until_{},next_time_sync_{},last_demand_{};
};

}  // namespace calc::app

#endif
