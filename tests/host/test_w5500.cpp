#include "w5500_test_chip.hpp"
#include <calc/w5500.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

namespace {

using namespace calc::test;

void require(const bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

struct FakeClock {
    std::uint64_t now{};

    [[nodiscard]] calc::network::w5500::Clock clock() {
        return {this, milliseconds_callback};
    }

    static std::uint64_t milliseconds_callback(void* context) {
        return static_cast<FakeClock*>(context)->now;
    }
};

calc::network::w5500::NetworkConfiguration configuration() {
    return {{0x02U, 0x50U, 0xc2U, 0x00U, 0x00U, 0x01U},
            {192U, 168U, 1U, 80U},
            {255U, 255U, 255U, 0U},
            {192U, 168U, 1U, 1U}};
}

CalcTcpStreamOpenRequest request() {
    CalcTcpStreamOpenRequest value{};
    value.struct_size = sizeof(value);
    value.ipv4_address[0] = 192U;
    value.ipv4_address[1] = 168U;
    value.ipv4_address[2] = 1U;
    value.ipv4_address[3] = 10U;
    value.port = 23U;
    value.timeout_milliseconds = 1'000U;
    return value;
}

}  // namespace

int main() {
    using calc::network::w5500::Device;
    using calc::network::w5500::TcpStream;

    calc::network::w5500::WiredSettings wired_settings{};
    constexpr std::string_view wired_text =
        "# PicoOS wired interface\r\n"
        "mode=static\r\n"
        "ipv4=192.168.1.80\r\n"
        "subnet=255.255.255.0\r\n"
        "gateway=192.168.1.1\r\n";
    require(calc::network::w5500::parse_wired_settings(
                std::span<const char>(wired_text.data(), wired_text.size()),
                wired_settings) == calc::network::w5500::WiredSettingsError::none,
            "bounded static wired settings parse with comments and CRLF");
    constexpr std::array<std::uint8_t, 8U> identity{
        0x10U, 0x20U, 0x30U, 0x40U, 0x50U, 0x60U, 0x70U, 0x80U};
    calc::network::w5500::NetworkConfiguration derived{};
    require(calc::network::w5500::make_network_configuration(
                wired_settings, identity, derived) == CALC_OK &&
                (derived.mac_address[0] & 0x03U) == 0x02U,
            "device identity creates a deterministic local unicast MAC");
    constexpr std::string_view incomplete_wired =
        "mode=static\nipv4=192.168.1.80\n";
    require(calc::network::w5500::parse_wired_settings(
                std::span<const char>(incomplete_wired.data(), incomplete_wired.size()),
                wired_settings) == calc::network::w5500::WiredSettingsError::incomplete,
            "wired settings require address and subnet");
    constexpr std::string_view invalid_wired =
        "mode=static\nipv4=192.168.001.80\nsubnet=255.0.255.0\n";
    require(calc::network::w5500::parse_wired_settings(
                std::span<const char>(invalid_wired.data(), invalid_wired.size()),
                wired_settings) == calc::network::w5500::WiredSettingsError::invalid_value,
            "wired settings reject ambiguous or noncontiguous IPv4 values");

    auto config = configuration();
    require(calc::network::w5500::valid_network_configuration(config),
            "valid static IPv4 configuration is accepted");
    config.mac_address.fill(0xffU);
    require(!calc::network::w5500::valid_network_configuration(config),
            "broadcast MAC address is rejected");
    config = configuration();
    config.subnet_mask = {255U, 0U, 255U, 0U};
    require(!calc::network::w5500::valid_network_configuration(config),
            "noncontiguous subnet mask is rejected");

    {
        FakeW5500 raw;
        Device link(raw.transport());
        require(link.open_neighbors()==CALC_OK,"open Ethernet neighbor filter on socket zero");
        const auto local=configuration();
        auto peer=local.ipv4_address; peer[3]=19;
        require(link.request_neighbor(local,local.ipv4_address.data())==CALC_ERROR_INVALID_ARGUMENT,"exclude self");
        auto remote=peer; remote[2]=59;
        require(link.request_neighbor(local,remote.data())==CALC_ERROR_INVALID_ARGUMENT,"exclude routed addresses");
        require(link.request_neighbor(local,peer.data())==CALC_OK,"issue on-link ARP");
        auto frame=raw.transmitted(0,60);
        require(frame[12]==8 && frame[13]==6 && frame[21]==1 && std::equal(peer.begin(),peer.end(),frame.begin()+38),
                "correct broadcast ARP target");
        frame[21]=2;
        std::copy(peer.begin(),peer.end(),frame.begin()+28);
        frame.insert(frame.begin(),{0,62});
        raw.supply_rx(frame,8191);
        std::array<std::uint8_t,4> ip{}; std::array<std::uint8_t,6> mac{};
        require(link.read_neighbor(ip.data(),mac.data())==CALC_OK && ip==peer && mac==local.mac_address,
                "ARP packet crossing wrap boundary returns sender pair");
        frame[15]=0; raw.supply_rx(frame);
        require(link.read_neighbor(ip.data(),mac.data())==CALC_ERROR_NOT_FOUND &&
                link.read_neighbor(ip.data(),mac.data())==CALC_ERROR_WOULD_BLOCK,"unrelated frame consumed once");
        require(link.close_socket(0,false)==CALC_OK,"return socket to TCP");
    }
    FakeW5500 chip;
    Device device(chip.transport());
    FakeClock time;
    TcpStream stream(device, time.clock());
    const auto static_configuration = configuration();
    const CalcResult initialize_result = stream.initialize(static_configuration);
    require(initialize_result == CALC_OK && stream.available(),
            "W5500 resets, probes, and accepts static network configuration");
    require(chip.last_header() == std::array<std::uint8_t, 3U>{0x00U, 0x1fU, 0xecU},
            "configuration uses the documented W5500 SPI frame header");
    require(std::equal(static_configuration.ipv4_address.begin(),
                       static_configuration.ipv4_address.end(),
                       chip.block(0U).begin() + 0x0fU),
            "configured IPv4 address reaches common registers");
    require(chip.block(socket_register_block)[0x1eU] == 8U &&
                chip.block(socket_register_block)[0x1fU] == 8U,
            "the foreground stream owns 8 KiB RX and TX, leaving UDP and DHCP independent");
    require(chip.block(5U)[0x1eU] == 0U && chip.block(5U)[0x1fU] == 0U,
            "unused hardware sockets are assigned no buffer memory");

    CalcTcpStreamHandle handle{};
    require(device.power_down_phy()==CALC_OK && (chip.block(0U)[0x2e]&0xf8)==0xf0,
            "standby uses documented PHY power-down mode");
    require(std::equal(static_configuration.ipv4_address.begin(),static_configuration.ipv4_address.end(),
                      chip.block(0U).begin()+0x0f),"PHY sleep preserves MAC addressing registers");
    require(device.configure_phy_mode(calc::network::EthernetLinkMode::fixed10_half)==CALC_OK &&
            (chip.block(0U)[0x2e]&0xf8)==0xc0,"wake restores selected 10-half mode");
    chip.set_link(false);
    require(stream.open(request(), handle) == CALC_ERROR_NOT_FOUND &&
                handle == CALC_INVALID_TCP_STREAM_HANDLE,
            "open reports a disconnected Ethernet cable without allocating a handle");
    chip.set_link(true);
    require(stream.open(request(), handle) == CALC_OK &&
                handle != CALC_INVALID_TCP_STREAM_HANDLE,
            "linked W5500 starts a nonblocking TCP connection");

    CalcTcpStreamStatus status{};
    status.struct_size = sizeof(status);
    require(stream.status(handle, status) == CALC_OK &&
                status.state == CALC_TCP_STREAM_CONNECTING,
            "new stream reports connecting");
    chip.establish();
    status.struct_size = sizeof(status);
    require(stream.status(handle, status) == CALC_OK &&
                status.state == CALC_TCP_STREAM_CONNECTED,
            "hardware ESTABLISHED state becomes an ABI connected state");
    require(!stream.connect_retry_safe(), "completed handshake prohibits route retry");

    chip.set_tx_pointer(0x3ffeU);
    chip.delay_send_completion(true);
    constexpr std::array<std::uint8_t, 4U> command{'P', 'I', 'N', 'G'};
    std::size_t written{};
    require(stream.write(handle, command.data(), command.size(), written) == CALC_OK &&
                written == command.size() &&
                chip.transmitted(0x3ffeU, command.size()) ==
                    std::vector<std::uint8_t>(command.begin(), command.end()),
            "TCP write crosses the circular W5500 TX buffer boundary exactly");
    require(stream.write(handle, command.data(), command.size(), written) ==
                CALC_ERROR_WOULD_BLOCK,
            "a second write waits for the hardware send-complete interrupt");
    chip.complete_send();
    chip.delay_send_completion(false);

    constexpr std::array<std::uint8_t, 4U> reply{'P', 'O', 'N', 'G'};
    chip.supply_rx(reply, 0x3fffU);
    std::array<std::uint8_t, 8U> received_bytes{};
    std::size_t received{};
    require(stream.read(handle, received_bytes.data(), received_bytes.size(), received) ==
                CALC_OK && received == reply.size() &&
                std::equal(reply.begin(), reply.end(), received_bytes.begin()),
            "TCP read crosses the circular W5500 RX buffer boundary exactly");
    status.struct_size = sizeof(status);
    require(stream.status(handle, status) == CALC_OK &&
                status.bytes_sent == command.size() &&
                status.bytes_received == reply.size(),
            "stream status accounts only bytes accepted by the hardware backend");

    chip.peer_close();
    status.struct_size = sizeof(status);
    require(stream.status(handle, status) == CALC_OK &&
                status.state == CALC_TCP_STREAM_PEER_CLOSED && status.result == CALC_OK,
            "drained CLOSE_WAIT becomes a clean peer-closed state");
    require(stream.close(handle) == CALC_OK,
            "closed stream releases its one foreground handle");

    require(stream.open(request(), handle) == CALC_OK,
            "stream can reconnect after a clean close");
    time.now = 1'001U;
    status.struct_size = sizeof(status);
    require(stream.status(handle, status) == CALC_OK &&
                status.state == CALC_TCP_STREAM_FAILED &&
                status.result == CALC_ERROR_TIMEOUT,
            "connecting stream enforces its requested timeout");
    require(stream.connect_retry_safe(), "initial connection timeout permits route fallback");
    require(stream.close(handle) == CALC_OK,
            "failed stream handle remains explicitly closeable");

    require(stream.open(request(), handle) == CALC_OK, "open before unobserved handshake");
    chip.establish();
    chip.peer_close();
    require(stream.status(handle, status) == CALC_OK && !stream.connect_retry_safe(),
            "handshake followed by close before poll still prohibits fallback");
    require(stream.close(handle) == CALC_OK, "close unobserved handshake fixture");
    require(stream.open(request(), handle) == CALC_OK, "open before uncertain SPI status");
    chip.fail_next_transfer();
    require(stream.status(handle, status) == CALC_OK && !stream.connect_retry_safe(),
            "unreadable handshake state prohibits fallback");
    require(stream.close(handle) == CALC_OK, "close failed SPI fixture");

    time.now = 2'000U;
    require(stream.open(request(), handle) == CALC_OK,
            "stream opens before lifecycle cleanup");
    require(stream.reset()==CALC_OK,"lifecycle cleanup result is checked");
    require(stream.available() && stream.open(request(), handle) == CALC_OK,
            "app cleanup reclaims the handle without deinitializing Ethernet");
    require(stream.close(handle) == CALC_OK,
            "post-cleanup stream remains closeable");

    require(stream.open(request(),handle)==CALC_OK,"open before cleanup failure");
    chip.establish();
    require(stream.status(handle,status)==CALC_OK,"connected before cleanup failure");
    const auto retained=handle;
    chip.fail_next_transfer();
    require(stream.close(handle)==CALC_ERROR_IO && stream.cleanup_pending() && !stream.available(),
        "failed close retains cleanup and hides endpoint");
    require(stream.status(retained,status)==CALC_OK && status.state==CALC_TCP_STREAM_FAILED && status.result==CALC_ERROR_IO,
        "retained failed handle reports failure without retrying normal I/O");
    CalcTcpStreamHandle replacement{};
    require(stream.open(request(),replacement)==CALC_ERROR_RESOURCE_BUSY && replacement==0,
        "pending cleanup prevents replacement socket");
    chip.fail_next_transfer();
    require(stream.reset()==CALC_ERROR_IO && stream.cleanup_pending(),"failed lifecycle cleanup preserves retry");
    chip.fail_next_transfer();
    require(stream.initialize(configuration())==CALC_ERROR_IO && stream.cleanup_pending() && !stream.available(),
        "reinitialize cannot discard failed cleanup");
    require(stream.reset()==CALC_OK && !stream.cleanup_pending() && !stream.available(),
        "retry cleans resources without undoing shutdown state");
    require(stream.initialize(configuration())==CALC_OK && stream.open(request(),handle)==CALC_OK && handle!=retained,
        "fresh initialization and unique handle after cleanup");
    const auto calls=chip.transfer_count();
    auto invalid_configuration=configuration();invalid_configuration.mac_address={};
    require(stream.initialize(invalid_configuration)==CALC_ERROR_INVALID_ARGUMENT && stream.available() &&
        chip.transfer_count()==calls,"bad settings cannot reset a live module");
    chip.fail_next_transfer();
    require(stream.shutdown()==CALC_ERROR_IO && stream.cleanup_pending() && !stream.available(),
        "shutdown retains failed hardware cleanup");
    require(stream.shutdown()==CALC_OK && !stream.cleanup_pending() && !stream.available() &&
        stream.close(handle)==CALC_ERROR_INVALID_ARGUMENT,"shutdown retry invalidates old handle only after cleanup");
    require(stream.initialize(configuration())==CALC_OK,"restart for partial-open check");
    // Link read is two transfers; fail the next frame, after open has started.
    chip.fail_after_transfers(3);
    require(stream.open(request(),handle)==CALC_ERROR_IO && handle==0 && stream.cleanup_pending(),
        "partial open retains cleanup obligation even without an app handle");
    require(stream.reset()==CALC_OK && stream.available(),"handleless cleanup retries successfully");

    chip.fail_next_transfer();
    require(device.probe() == CALC_ERROR_IO && chip.abort_count() != 0U,
            "SPI failure aborts and deselects the W5500 transaction");

    require(device.configure(configuration())==CALC_OK && device.open_udp(6,67)==CALC_OK,"independent app UDP opens");
    require(chip.block(25)[0x1e]==2 && chip.block(29)[0x1e]==2 && chip.block(1)[0x1e]==8,"fixed TCP/UDP/DHCP buffer partition");
    require(device.open_udp(6,68)==CALC_ERROR_INVALID_ARGUMENT,"OS DHCP port reserved");
    const CalcUdpEndpoint destination{{255,255,255,255},68,0};
    require(device.send_udp(6,destination,command)==CALC_OK && chip.block(25)[0x0f]==255 && chip.block(25)[0x11]==68,"broadcast UDP destination");
    const CalcUdpEndpoint mdns{{224,0,0,251},5353,0};
    constexpr std::array<std::uint8_t,6> multicast_mac{1,0,0x5e,0,0,251};
    require(device.send_udp(6,mdns,command)==CALC_OK &&
            std::equal(multicast_mac.begin(), multicast_mac.end(),chip.block(25).begin()+6) &&
            chip.block(25)[0x16]==255,"mDNS uses link-local multicast MAC and TTL");
    chip.supply_udp(command);CalcUdpEndpoint source{};
    require(device.receive_udp(6,source,received_bytes,received)==CALC_OK && received==4 && source.port==68 && source.address[3]==9 && std::equal(command.begin(),command.end(),received_bytes.begin()),"UDP header and payload ring wrap");
    require(device.receive_udp(6,source,received_bytes,received)==CALC_ERROR_WOULD_BLOCK,"UDP consumed exactly once");
    std::array<std::uint8_t,1100> oversized{};chip.supply_udp(oversized);
    require(device.receive_udp(6,source,received_bytes,received)==CALC_ERROR_NO_SPACE && received==0,"oversized datagram discarded, never truncated");
    chip.supply_udp(command);
    require(device.receive_udp(6,source,received_bytes,received)==CALC_OK && received==4,"next packet survives oversized discard");
    std::cout << "W5500 device, TCP and UDP tests passed\n";
    return 0;
}
