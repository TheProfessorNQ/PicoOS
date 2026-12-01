#include <calc/w5500.hpp>
#include <calc/mdns.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <string_view>

namespace calc::network::w5500 {
namespace {

constexpr std::uint8_t common_register_block = 0U;
constexpr std::uint16_t mode_register = 0x0000U;
constexpr std::uint16_t gateway_register = 0x0001U;
constexpr std::uint16_t subnet_register = 0x0005U;
constexpr std::uint16_t mac_register = 0x0009U;
constexpr std::uint16_t ip_register = 0x000fU;
constexpr std::uint16_t phy_configuration_register = 0x002eU;
constexpr std::uint16_t version_register = 0x0039U;

constexpr std::uint16_t socket_mode_register = 0x0000U;
constexpr std::uint16_t socket_command_register = 0x0001U;
constexpr std::uint16_t socket_interrupt_register = 0x0002U;
constexpr std::uint16_t socket_status_register = 0x0003U;
constexpr std::uint16_t socket_source_port_register = 0x0004U;
constexpr std::uint16_t socket_destination_ip_register = 0x000cU;
constexpr std::uint16_t socket_destination_port_register = 0x0010U;
constexpr std::uint16_t socket_receive_buffer_size_register = 0x001eU;
constexpr std::uint16_t socket_transmit_buffer_size_register = 0x001fU;
constexpr std::uint16_t socket_transmit_free_register = 0x0020U;
constexpr std::uint16_t socket_transmit_write_pointer_register = 0x0024U;
constexpr std::uint16_t socket_receive_size_register = 0x0026U;
constexpr std::uint16_t socket_receive_read_pointer_register = 0x0028U;

constexpr std::uint8_t mode_reset = 0x80U;
constexpr std::uint8_t phy_link = 0x01U;
constexpr std::uint8_t socket_mode_tcp = 0x01U;
constexpr std::uint8_t command_open = 0x01U;
constexpr std::uint8_t command_connect = 0x04U;
constexpr std::uint8_t command_disconnect = 0x08U;
constexpr std::uint8_t command_close = 0x10U;
constexpr std::uint8_t command_send = 0x20U;
constexpr std::uint8_t command_receive = 0x40U;
constexpr std::uint8_t interrupt_connection = 0x01U;
constexpr std::uint8_t interrupt_disconnection = 0x02U;
constexpr std::uint8_t interrupt_receive = 0x04U;
constexpr std::uint8_t interrupt_timeout = 0x08U;
constexpr std::uint8_t interrupt_send_ok = 0x10U;
constexpr std::uint8_t all_socket_interrupts = 0x1fU;
constexpr std::uint8_t socket_buffer_kib = 8U;
constexpr std::size_t command_poll_limit = 32U;
constexpr std::size_t stable_read_limit = 8U;
constexpr std::uint8_t stream_socket = 0U;

constexpr std::uint8_t socket_register_block(const std::uint8_t socket) {
    return static_cast<std::uint8_t>(1U + socket * 4U);
}

constexpr std::uint8_t socket_transmit_block(const std::uint8_t socket) {
    return static_cast<std::uint8_t>(2U + socket * 4U);
}

constexpr std::uint8_t socket_receive_block(const std::uint8_t socket) {
    return static_cast<std::uint8_t>(3U + socket * 4U);
}

bool all_value(const std::span<const std::uint8_t> bytes,
               const std::uint8_t value) {
    return std::all_of(bytes.begin(), bytes.end(), [value](const std::uint8_t byte) {
        return byte == value;
    });
}

bool valid_ipv4(const std::array<std::uint8_t, 4U>& address) {
    return !all_value(address, 0U) && !all_value(address, 0xffU);
}

bool valid_subnet(const std::array<std::uint8_t, 4U>& subnet) {
    const std::uint32_t value =
        (static_cast<std::uint32_t>(subnet[0]) << 24U) |
        (static_cast<std::uint32_t>(subnet[1]) << 16U) |
        (static_cast<std::uint32_t>(subnet[2]) << 8U) |
        static_cast<std::uint32_t>(subnet[3]);
    const std::uint32_t inverse = ~value;
    return (inverse & (inverse + 1U)) == 0U;
}

bool parse_ipv4(const std::string_view text,
                std::array<std::uint8_t, 4U>& address) {
    if (text.empty()) return false;
    std::size_t offset{};
    for (std::size_t part = 0U; part < address.size(); ++part) {
        const std::size_t dot = text.find('.', offset);
        const std::size_t end = dot == text.npos ? text.size() : dot;
        if (end == offset || end - offset > 3U) return false;
        unsigned value{};
        for (std::size_t index = offset; index < end; ++index) {
            const char character = text[index];
            if (character < '0' || character > '9') return false;
            value = value * 10U + static_cast<unsigned>(character - '0');
            if (value > 255U) return false;
        }
        if (end - offset > 1U && text[offset] == '0') return false;
        address[part] = static_cast<std::uint8_t>(value);
        if (part + 1U == address.size()) {
            if (dot != text.npos) return false;
        } else if (dot == text.npos) {
            return false;
        }
        offset = end + 1U;
    }
    return true;
}

}  // namespace

WiredSettingsError parse_wired_settings(const std::span<const char> bytes,
                                        WiredSettings& settings) {
    settings = {};
    constexpr std::size_t maximum_size = 512U;
    if (bytes.size() > maximum_size) return WiredSettingsError::too_large;
    bool have_mode{};
    bool have_address{};
    bool have_subnet{};
    bool have_gateway{};
    bool have_dns{};
    std::size_t offset{};
    while (offset < bytes.size()) {
        std::size_t end = offset;
        while (end < bytes.size() && bytes[end] != '\n') ++end;
        std::string_view line(bytes.data() + offset, end - offset);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1U);
        offset = end < bytes.size() ? end + 1U : end;
        if (line.empty() || line.front() == '#') continue;
        const std::size_t equals = line.find('=');
        if (equals == line.npos || equals == 0U) return WiredSettingsError::malformed;
        const std::string_view key = line.substr(0U, equals);
        const std::string_view value = line.substr(equals + 1U);
        if (key == "mode") {
            if (have_mode) return WiredSettingsError::duplicate_key;
            if (value != "static" && value != "dhcp") return WiredSettingsError::invalid_value;
            settings.dhcp=value=="dhcp";
            have_mode = true;
        } else if (key == "ipv4") {
            if (have_address) return WiredSettingsError::duplicate_key;
            if (!parse_ipv4(value, settings.ipv4_address))
                return WiredSettingsError::invalid_value;
            have_address = true;
        } else if (key == "subnet") {
            if (have_subnet) return WiredSettingsError::duplicate_key;
            if (!parse_ipv4(value, settings.subnet_mask))
                return WiredSettingsError::invalid_value;
            have_subnet = true;
        } else if (key == "gateway") {
            if (have_gateway) return WiredSettingsError::duplicate_key;
            if (!parse_ipv4(value, settings.gateway))
                return WiredSettingsError::invalid_value;
            have_gateway = true;
        } else if(key=="dns") {
            if(have_dns)return WiredSettingsError::duplicate_key;
            if(!parse_ipv4(value,settings.dns))return WiredSettingsError::invalid_value;
            have_dns=true;
        } else {
            return WiredSettingsError::unknown_key;
        }
    }
    if(have_mode && settings.dhcp)return WiredSettingsError::none;
    if (!have_mode || !have_address || !have_subnet)
        return WiredSettingsError::incomplete;
    if (!valid_ipv4(settings.ipv4_address) ||
        !valid_subnet(settings.subnet_mask) ||
        (!all_value(settings.gateway, 0U) && !valid_ipv4(settings.gateway))) {
        return WiredSettingsError::invalid_value;
    }
    return WiredSettingsError::none;
}

const char* wired_settings_error_text(const WiredSettingsError error) {
    switch (error) {
        case WiredSettingsError::none: return "none";
        case WiredSettingsError::too_large: return "configuration exceeds 512 bytes";
        case WiredSettingsError::malformed: return "expected key=value";
        case WiredSettingsError::unknown_key: return "unknown key";
        case WiredSettingsError::duplicate_key: return "duplicate key";
        case WiredSettingsError::incomplete: return "mode, ipv4, and subnet are required";
        case WiredSettingsError::invalid_value: return "invalid value";
    }
    return "unknown";
}

CalcResult make_network_configuration(
    const WiredSettings& settings,
    const std::span<const std::uint8_t> device_identity,
    NetworkConfiguration& configuration) {
    configuration = {};
    if (device_identity.empty()) return CALC_ERROR_INVALID_ARGUMENT;
    std::uint64_t hash = 14'695'981'039'346'656'037ULL;
    for (const std::uint8_t byte : device_identity) {
        hash ^= byte;
        hash *= 1'099'511'628'211ULL;
    }
    for (std::size_t index = 0U; index < configuration.mac_address.size(); ++index) {
        configuration.mac_address[index] = static_cast<std::uint8_t>(hash >> (index * 8U));
    }
    configuration.mac_address[0] = static_cast<std::uint8_t>(
        (configuration.mac_address[0] & 0xfcU) | 0x02U);
    configuration.ipv4_address = settings.ipv4_address;
    configuration.subnet_mask = settings.subnet_mask;
    configuration.gateway = settings.gateway;
    return settings.dhcp || valid_network_configuration(configuration) ? CALC_OK
                                                       : CALC_ERROR_INVALID_ARGUMENT;
}

bool valid_network_configuration(const NetworkConfiguration& configuration) {
    const bool valid_mac = !all_value(configuration.mac_address, 0U) &&
        !all_value(configuration.mac_address, 0xffU) &&
        (configuration.mac_address[0] & 0x01U) == 0U;
    const bool valid_gateway = all_value(configuration.gateway, 0U) ||
        valid_ipv4(configuration.gateway);
    return valid_mac && valid_ipv4(configuration.ipv4_address) &&
           valid_subnet(configuration.subnet_mask) && valid_gateway;
}

bool Device::transport_valid() const {
    return transport_.begin != nullptr && transport_.transfer != nullptr &&
           transport_.end != nullptr && transport_.abort != nullptr;
}

CalcResult Device::read(const std::uint8_t block, const std::uint16_t address,
                        const std::span<std::uint8_t> bytes) {
    if (!transport_valid() || block > 31U || bytes.empty() ||
        bytes.size() > maximum_frame_data ||
        bytes.size() - 1U > static_cast<std::size_t>(
                                std::numeric_limits<std::uint16_t>::max() - address)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    std::array<std::uint8_t, 3U> header{
        static_cast<std::uint8_t>(address >> 8U),
        static_cast<std::uint8_t>(address),
        static_cast<std::uint8_t>(block << 3U)};
    CalcResult result = transport_.begin(transport_.context);
    if (result == CALC_OK) {
        result = transport_.transfer(transport_.context, header.data(), nullptr,
                                     header.size());
    }
    if (result == CALC_OK) {
        result = transport_.transfer(transport_.context, nullptr, bytes.data(),
                                     bytes.size());
    }
    if (result == CALC_OK) result = transport_.end(transport_.context);
    if (result != CALC_OK) transport_.abort(transport_.context);
    return result;
}

CalcResult Device::write(const std::uint8_t block, const std::uint16_t address,
                         const std::span<const std::uint8_t> bytes) {
    if (!transport_valid() || block > 31U || bytes.empty() ||
        bytes.size() > maximum_frame_data ||
        bytes.size() - 1U > static_cast<std::size_t>(
                                std::numeric_limits<std::uint16_t>::max() - address)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    std::array<std::uint8_t, 3U> header{
        static_cast<std::uint8_t>(address >> 8U),
        static_cast<std::uint8_t>(address),
        static_cast<std::uint8_t>((block << 3U) | 0x04U)};
    CalcResult result = transport_.begin(transport_.context);
    if (result == CALC_OK) {
        result = transport_.transfer(transport_.context, header.data(), nullptr,
                                     header.size());
    }
    if (result == CALC_OK) {
        result = transport_.transfer(transport_.context, bytes.data(), nullptr,
                                     bytes.size());
    }
    if (result == CALC_OK) result = transport_.end(transport_.context);
    if (result != CALC_OK) transport_.abort(transport_.context);
    return result;
}

CalcResult Device::read_u8(const std::uint8_t block, const std::uint16_t address,
                           std::uint8_t& value) {
    return read(block, address, std::span<std::uint8_t>(&value, 1U));
}

CalcResult Device::write_u8(const std::uint8_t block, const std::uint16_t address,
                            const std::uint8_t value) {
    return write(block, address, std::span<const std::uint8_t>(&value, 1U));
}

CalcResult Device::read_u16(const std::uint8_t block, const std::uint16_t address,
                            std::uint16_t& value) {
    std::array<std::uint8_t, 2U> bytes{};
    const CalcResult result = read(block, address, bytes);
    if (result == CALC_OK) {
        value = static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(bytes[0]) << 8U) | bytes[1]);
    }
    return result;
}

CalcResult Device::read_u16_stable(const std::uint8_t block,
                                   const std::uint16_t address,
                                   std::uint16_t& value) {
    std::uint16_t previous{};
    CalcResult result = read_u16(block, address, previous);
    if (result != CALC_OK) return result;
    for (std::size_t attempt = 0U; attempt < stable_read_limit; ++attempt) {
        std::uint16_t current{};
        result = read_u16(block, address, current);
        if (result != CALC_OK) return result;
        if (current == previous) {
            value = current;
            return CALC_OK;
        }
        previous = current;
    }
    return CALC_ERROR_WOULD_BLOCK;
}

CalcResult Device::write_u16(const std::uint8_t block, const std::uint16_t address,
                             const std::uint16_t value) {
    const std::array<std::uint8_t, 2U> bytes{
        static_cast<std::uint8_t>(value >> 8U), static_cast<std::uint8_t>(value)};
    return write(block, address, bytes);
}

CalcResult Device::probe() {
    std::uint8_t version{};
    const CalcResult result = read_u8(common_register_block, version_register, version);
    if (result != CALC_OK) return result;
    return version == chip_version ? CALC_OK : CALC_ERROR_NOT_FOUND;
}

CalcResult Device::soft_reset() {
    if (reset_requests_ != UINT32_MAX) ++reset_requests_;
    CalcResult result = write_u8(common_register_block, mode_register, mode_reset);
    if (result != CALC_OK) return result;
    for (std::size_t attempt = 0U; attempt < command_poll_limit; ++attempt) {
        std::uint8_t mode{};
        result = read_u8(common_register_block, mode_register, mode);
        if (result != CALC_OK) return result;
        if ((mode & mode_reset) == 0U) return probe();
    }
    return CALC_ERROR_TIMEOUT;
}

CalcResult Device::inspect(RegisterSnapshot& snapshot) {
    snapshot={};
    std::array<std::uint8_t,19> registers{};
    auto result=read(common_register_block,mode_register,registers);
    if(result==CALC_OK)result=read_u8(common_register_block,phy_configuration_register,snapshot.phy);
    if(result==CALC_OK)result=read_u8(common_register_block,version_register,snapshot.version);
    if(result!=CALC_OK){snapshot={};return result;}
    snapshot.mode=registers[0];
    std::copy_n(registers.begin()+1,4,snapshot.network.gateway.begin());
    std::copy_n(registers.begin()+5,4,snapshot.network.subnet_mask.begin());
    std::copy_n(registers.begin()+9,6,snapshot.network.mac_address.begin());
    std::copy_n(registers.begin()+15,4,snapshot.network.ipv4_address.begin());
    return CALC_OK;
}

CalcResult Device::configure_phy_mode(EthernetLinkMode mode) {
    std::uint8_t control{};
    switch(mode){
        case EthernetLinkMode::automatic:control=0xf8;break;
        case EthernetLinkMode::fixed100_half:control=0xd0;break;
        case EthernetLinkMode::fixed10_half:control=0xc0;break;
        default:return CALC_ERROR_INVALID_ARGUMENT;
    }
    // W5500 PHYCFGR: OPMD=software, OPMDC selects the mode. Program first,
    // assert active-low PHY reset, then release it. Status bits0..2 are read-only.
    auto result=probe();
    if(result==CALC_OK)result=write_u8(common_register_block,phy_configuration_register,control);
    if(result==CALC_OK){
        if(phy_reset_requests_!=UINT32_MAX)++phy_reset_requests_;
        result=write_u8(common_register_block,phy_configuration_register,static_cast<std::uint8_t>(control&0x7f));
    }
    if(result==CALC_OK)result=write_u8(common_register_block,phy_configuration_register,control);
    std::uint8_t readback{};
    if(result==CALC_OK)result=read_u8(common_register_block,phy_configuration_register,readback);
    if(result==CALC_OK && (readback&0xf8)!=control)result=CALC_ERROR_IO;
    return result;
}

CalcResult Device::power_down_phy() {
    // Datasheet PHYCFGR OPMD=1, OPMDC=110. Keep MAC/register power and CS.
    auto result=probe();
    if(result==CALC_OK)result=write_u8(common_register_block,phy_configuration_register,0xf0);
    if(result==CALC_OK)result=write_u8(common_register_block,phy_configuration_register,0x70);
    if(result==CALC_OK)result=write_u8(common_register_block,phy_configuration_register,0xf0);
    std::uint8_t value{};
    if(result==CALC_OK)result=read_u8(common_register_block,phy_configuration_register,value);
    return result==CALC_OK && (value&0xf8)!=0xf0 ? static_cast<CalcResult>(CALC_ERROR_IO) : result;
}

CalcResult Device::configure(const NetworkConfiguration& configuration) {
    if (!valid_network_configuration(configuration)) return CALC_ERROR_INVALID_ARGUMENT;
    dhcp_buffers_=false;
    CalcResult result = set_network(configuration);
    for (std::uint8_t socket = 0U; socket < socket_count && result == CALC_OK; ++socket) {
        const std::uint8_t size = socket == stream_socket ? socket_buffer_kib : socket >= 6 ? 2U : 0U;
        result = write_u8(socket_register_block(socket), socket_receive_buffer_size_register, size);
        if (result == CALC_OK) result = write_u8(socket_register_block(socket), socket_transmit_buffer_size_register, size);
    }
    return result;
}

CalcResult Device::set_network(const NetworkConfiguration& configuration) {
    if (!valid_network_configuration(configuration)) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult result = probe();
    if (result == CALC_OK) result = write(common_register_block, gateway_register,
                                          configuration.gateway);
    if (result == CALC_OK) result = write(common_register_block, subnet_register,
                                          configuration.subnet_mask);
    if (result == CALC_OK) result = write(common_register_block, mac_register,
                                          configuration.mac_address);
    if (result == CALC_OK) result = write(common_register_block, ip_register,
                                          configuration.ipv4_address);
    return result;
}

CalcResult Device::clear_address(){
    const std::array<std::uint8_t,4> zero{};
    auto result=write(common_register_block,ip_register,zero);
    if(result==CALC_OK)result=write(common_register_block,subnet_register,zero);
    if(result==CALC_OK)result=write(common_register_block,gateway_register,zero);
    return result;
}
CalcResult Device::prepare_dhcp(const std::array<std::uint8_t,6>& mac){
    if((mac[0]&1) || all_value(mac,0))return CALC_ERROR_INVALID_ARGUMENT;
    auto result=soft_reset();dhcp_buffers_=true;udp_send_pending_=false;
    if(result==CALC_OK)result=write(common_register_block,mac_register,mac);
    if(result==CALC_OK)result=clear_address();
    for(std::uint8_t socket=0;socket<socket_count && result==CALC_OK;++socket){
        const std::uint8_t size=socket==0?8:socket>=6?2:0;
        result=write_u8(socket_register_block(socket),socket_receive_buffer_size_register,size);
        if(result==CALC_OK)result=write_u8(socket_register_block(socket),socket_transmit_buffer_size_register,size);
    }
    if(result==CALC_OK)result=open_dhcp();
    return result;
}
CalcResult Device::open_dhcp(){
    auto result=close_socket(7,false);udp_send_pending_=false;
    if(result==CALC_OK)result=write_u8(socket_register_block(7),socket_mode_register,2);
    if(result==CALC_OK)result=write_u16(socket_register_block(7),socket_source_port_register,68);
    if(result==CALC_OK)result=command(7,command_open);
    SocketStatus status{};
    if(result==CALC_OK)result=socket_status(7,status);
    if(result==CALC_OK && static_cast<unsigned>(status)!=0x22)result=CALC_ERROR_IO;
    return result;
}
CalcResult Device::send_dhcp(const std::array<std::uint8_t,4>& address,std::span<const std::uint8_t> bytes){
    if(!dhcp_buffers_ || bytes.empty() || bytes.size()>576)return CALC_ERROR_INVALID_ARGUMENT;
    std::uint8_t flags{};auto result=socket_interrupts(7,flags);
    if(result!=CALC_OK)return result;
    if(udp_send_pending_){
        if(!(flags&(interrupt_send_ok|interrupt_timeout)))return CALC_ERROR_WOULD_BLOCK;
        result=clear_socket_interrupts(7,interrupt_send_ok|interrupt_timeout);udp_send_pending_=false;
        if(result!=CALC_OK)return result;
    }
    result=write(socket_register_block(7),socket_destination_ip_register,address);
    if(result==CALC_OK)result=write_u16(socket_register_block(7),socket_destination_port_register,67);
    if(result==CALC_OK)result=write_socket(7,bytes);
    if(result==CALC_OK)udp_send_pending_=true;
    return result;
}
CalcResult Device::receive_dhcp(std::span<std::uint8_t> bytes,std::size_t& received){
    received=0;if(!dhcp_buffers_)return CALC_ERROR_INVALID_STATE;
    std::uint16_t count{},pointer{};auto result=socket_rx_available(7,count);
    if(result!=CALC_OK)return result;
    if(count<8)return CALC_ERROR_WOULD_BLOCK;
    result=read_u16(socket_register_block(7),socket_receive_read_pointer_register,pointer);
    std::array<std::uint8_t,8> header{};
    if(result==CALC_OK)result=transfer_memory(socket_receive_block(7),pointer,header,{});
    if(result!=CALC_OK)return result;
    const std::size_t length=(std::size_t(header[6])<<8)|header[7];
    if(length+8>2048){result=open_dhcp();return result==CALC_OK?static_cast<CalcResult>(CALC_ERROR_WOULD_BLOCK):result;}
    if(length+8>count)return CALC_ERROR_WOULD_BLOCK;
    const bool accept=header[4]==0 && header[5]==67 && length<=bytes.size() && length>0;
    if(accept)result=transfer_memory(socket_receive_block(7),static_cast<std::uint16_t>(pointer+8),bytes.first(length),{});
    if(result==CALC_OK)result=write_u16(socket_register_block(7),socket_receive_read_pointer_register,static_cast<std::uint16_t>(pointer+8+length));
    if(result==CALC_OK)result=command(7,command_receive);
    if(result==CALC_OK && accept)received=length;
    return result==CALC_OK && !accept?static_cast<CalcResult>(CALC_ERROR_WOULD_BLOCK):result;
}

CalcResult Device::open_neighbors() {
    constexpr auto block = socket_register_block(0);
    SocketStatus state{};
    auto r = socket_status(0,state);
    if (r != CALC_OK) return r;
    if (state != SocketStatus::closed) return CALC_ERROR_RESOURCE_BUSY;
    r = write_u8(block,socket_mode_register,0x84); // MACRAW with local/broadcast filtering.
    if (r == CALC_OK) r = clear_socket_interrupts(0,all_socket_interrupts);
    if (r == CALC_OK) r = command(0,command_open);
    if (r == CALC_OK) r = socket_status(0,state);
    if (r == CALC_OK && static_cast<unsigned>(state) != 0x42) return CALC_ERROR_IO;
    return r;
}

CalcResult Device::request_neighbor(const NetworkConfiguration& local, const std::uint8_t address[4]) {
    bool host_bits = false, broadcast = true;
    for (unsigned i = 0; i < 4; ++i) {
        const auto mask = local.subnet_mask[i];
        if (((address[i]^local.ipv4_address[i]) & mask) != 0) return CALC_ERROR_INVALID_ARGUMENT;
        host_bits |= (address[i] & ~mask) != 0;
        broadcast &= (address[i] | mask) == 255;
    }
    if (!host_bits || broadcast || address[0] == 0 || address[0] == 127 || address[0] >= 224 ||
        std::equal(address,address+4,local.ipv4_address.begin())) return CALC_ERROR_INVALID_ARGUMENT;
    // Ethernet II, ARP for IPv4, request. Pad to the minimum Ethernet frame size before FCS.
    std::array<std::uint8_t,60> frame{};
    std::fill_n(frame.begin(),6,std::uint8_t{0xff});
    std::copy_n(local.mac_address.begin(),6,frame.begin()+6);
    frame[12]=8; frame[13]=6; frame[15]=1; frame[16]=8; frame[18]=6; frame[19]=4; frame[21]=1;
    std::copy_n(local.mac_address.begin(),6,frame.begin()+22);
    std::copy_n(local.ipv4_address.begin(),4,frame.begin()+28);
    std::copy_n(address,4,frame.begin()+38);
    return write_socket(0,frame);
}

CalcResult Device::read_neighbor(std::uint8_t address[4], std::uint8_t mac[6]) {
    constexpr auto block = socket_register_block(0);
    std::uint16_t available{}, pointer{};
    auto r = socket_rx_available(0,available);
    if (r != CALC_OK || available < 2) return r == CALC_OK ? static_cast<CalcResult>(CALC_ERROR_WOULD_BLOCK) : r;
    std::array<std::uint8_t,44> frame{}; // W5500 length prefix + Ethernet header + ARP
    r = read_u16(block,socket_receive_read_pointer_register,pointer);
    if (r == CALC_OK) r = transfer_memory(socket_receive_block(0),pointer,std::span(frame).first(2),{});
    if (r != CALC_OK) return r;
    const auto length = static_cast<unsigned>((frame[0]<<8)|frame[1]);
    if (length < 16 || length > 1524) return CALC_ERROR_IO;
    if (available < length) return CALC_ERROR_WOULD_BLOCK;
    if (length >= frame.size())
        r = transfer_memory(socket_receive_block(0),static_cast<std::uint16_t>(pointer+2),
                            std::span(frame).subspan(2),{});
    if (r == CALC_OK) r = write_u16(block,socket_receive_read_pointer_register,static_cast<std::uint16_t>(pointer+length));
    if (r == CALC_OK) r = command(0,command_receive);
    if (r != CALC_OK) return r;
    constexpr std::array<std::uint8_t,9> arp{8,6,0,1,8,0,6,4,0};
    if (length < frame.size() || !std::equal(arp.begin(),arp.end(),frame.begin()+14) ||
        (frame[23]!=1 && frame[23]!=2) || (frame[24]&1) ||
        !std::equal(frame.begin()+8,frame.begin()+14,frame.begin()+24) ||
        std::all_of(frame.begin()+24,frame.begin()+30,[](auto b){ return b==0; }))
        return CALC_ERROR_NOT_FOUND; // Consumed an unrelated frame.
    std::copy_n(frame.begin()+24,6,mac);
    std::copy_n(frame.begin()+30,4,address);
    return CALC_OK;
}

CalcResult Device::open_udp(std::uint8_t socket, std::uint16_t port) {
    if(socket!=6 || port==0 || port==68) return CALC_ERROR_INVALID_ARGUMENT;
    auto r=close_socket(socket,false);app_udp_send_pending_=false;
    if(r==CALC_OK)r=write_u8(socket_register_block(socket),socket_mode_register,2);
    if(r==CALC_OK)r=write_u16(socket_register_block(socket),socket_source_port_register,port);
    if(r==CALC_OK)r=clear_socket_interrupts(socket,0xff);
    if(r==CALC_OK)r=command(socket,command_open);
    SocketStatus status{};
    if(r==CALC_OK)r=socket_status(socket,status);
    return r==CALC_OK && static_cast<unsigned>(status)!=0x22 ? static_cast<CalcResult>(CALC_ERROR_IO):r;
}

CalcResult Device::send_udp(std::uint8_t socket, const CalcUdpEndpoint& peer,
                           std::span<const std::uint8_t> bytes) {
    if(socket!=6 || peer.port==0 || peer.reserved || bytes.empty() || bytes.size()>CALC_UDP_MAX_DATAGRAM)
        return CALC_ERROR_INVALID_ARGUMENT;
    SocketStatus state{};auto r=socket_status(socket,state);
    if(r!=CALC_OK)return r;
    if(static_cast<unsigned>(state)!=0x22)return CALC_ERROR_INVALID_STATE;
    std::uint8_t flags{};r=socket_interrupts(socket,flags);if(r!=CALC_OK)return r;
    if(app_udp_send_pending_){
        if(!(flags&(interrupt_send_ok|interrupt_timeout)))return CALC_ERROR_WOULD_BLOCK;
        r=clear_socket_interrupts(socket,interrupt_send_ok|interrupt_timeout);app_udp_send_pending_=false;
        if(r!=CALC_OK)return r;
        if(flags&interrupt_timeout)return CALC_ERROR_TIMEOUT;
    }
    r=write(socket_register_block(socket),socket_destination_ip_register,peer.address);
    if(r==CALC_OK)r=write_u16(socket_register_block(socket),socket_destination_port_register,peer.port);
    const bool mdns=peer.port==5353 && peer.address[0]==224 && peer.address[1]==0 &&
                    peer.address[2]==0 && peer.address[3]==251;
    if(r==CALC_OK && mdns) {
        constexpr std::array<std::uint8_t,6> group_mac{1,0,0x5e,0,0,251};
        r=write(socket_register_block(socket),0x0006,group_mac);
        if(r==CALC_OK) r=write_u8(socket_register_block(socket),0x0016,255);
    }
    if(r==CALC_OK)r=write_socket(socket,bytes,mdns);
    if(r==CALC_OK)app_udp_send_pending_=true;
    return r;
}

CalcResult Device::receive_udp(std::uint8_t socket,CalcUdpEndpoint& peer,
                              std::span<std::uint8_t> bytes,std::size_t& received){
    received=0;peer={};if(socket!=6 || bytes.empty())return CALC_ERROR_INVALID_ARGUMENT;
    SocketStatus state{};auto r=socket_status(socket,state);if(r!=CALC_OK)return r;
    if(static_cast<unsigned>(state)!=0x22)return CALC_ERROR_INVALID_STATE;
    std::uint16_t count{},pointer{};r=socket_rx_available(socket,count);
    if(r!=CALC_OK)return r;
    if(count<8)return CALC_ERROR_WOULD_BLOCK;
    r=read_u16(socket_register_block(socket),socket_receive_read_pointer_register,pointer);
    std::array<std::uint8_t,8> header{};
    if(r==CALC_OK)r=transfer_memory(socket_receive_block(socket),pointer,header,{});
    if(r!=CALC_OK)return r;
    const std::size_t length=(std::size_t(header[6])<<8)|header[7];
    if(length+8>2048){static_cast<void>(close_socket(socket,false));return CALC_ERROR_IO;}
    if(length+8>count)return CALC_ERROR_WOULD_BLOCK;
    const auto source_port=static_cast<std::uint16_t>((header[4]<<8)|header[5]);
    const bool fits=length<=bytes.size() && length<=(source_port==5353?mdns::maximum_ipv4_udp_payload:CALC_UDP_MAX_DATAGRAM);
    if(fits && length)r=transfer_memory(socket_receive_block(socket),static_cast<std::uint16_t>(pointer+8),bytes.first(length),{});
    if(r==CALC_OK)r=write_u16(socket_register_block(socket),socket_receive_read_pointer_register,static_cast<std::uint16_t>(pointer+8+length));
    if(r==CALC_OK)r=command(socket,command_receive);
    if(r!=CALC_OK)return r;
    if(!fits)return CALC_ERROR_NO_SPACE; // Packet consumed, next packet remains intact.
    std::copy_n(header.begin(),4,peer.address);peer.port=static_cast<std::uint16_t>((header[4]<<8)|header[5]);
    received=length;return CALC_OK;
}

CalcResult Device::link_up(bool& linked) {
    std::uint8_t configuration{};
    const CalcResult result = read_u8(common_register_block,
                                      phy_configuration_register, configuration);
    if (result == CALC_OK) linked = (configuration & phy_link) != 0U;
    return result;
}

CalcResult Device::command(const std::uint8_t socket, const std::uint8_t value) {
    if (socket >= socket_count || value == 0U) return CALC_ERROR_INVALID_ARGUMENT;
    const std::uint8_t block = socket_register_block(socket);
    CalcResult result = write_u8(block, socket_command_register, value);
    if (result != CALC_OK) return result;
    for (std::size_t attempt = 0U; attempt < command_poll_limit; ++attempt) {
        std::uint8_t command_value{};
        result = read_u8(block, socket_command_register, command_value);
        if (result != CALC_OK) return result;
        if (command_value == 0U) return CALC_OK;
    }
    return CALC_ERROR_TIMEOUT;
}

CalcResult Device::open_tcp(const std::uint8_t socket,
                            const std::uint16_t source_port,
                            const std::array<std::uint8_t, 4U>& address,
                            const std::uint16_t destination_port) {
    if (socket >= socket_count || source_port == 0U || destination_port == 0U ||
        !valid_ipv4(address)) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    CalcResult result = close_socket(socket, false);
    const std::uint8_t block = socket_register_block(socket);
    if (result == CALC_OK) result = clear_socket_interrupts(socket, 0xffU);
    if (result == CALC_OK) result = write_u8(block, socket_mode_register,
                                             socket_mode_tcp);
    if (result == CALC_OK) result = write_u16(block, socket_source_port_register,
                                              source_port);
    if (result == CALC_OK) result = command(socket, command_open);
    SocketStatus status{};
    if (result == CALC_OK) result = socket_status(socket, status);
    if (result == CALC_OK && status != SocketStatus::init) {
        result = CALC_ERROR_IO;
    }
    if (result == CALC_OK) result = write(block, socket_destination_ip_register,
                                          address);
    if (result == CALC_OK) result = write_u16(block, socket_destination_port_register,
                                              destination_port);
    if (result == CALC_OK) result = command(socket, command_connect);
    if (result != CALC_OK) static_cast<void>(close_socket(socket, false));
    return result;
}

CalcResult Device::close_socket(const std::uint8_t socket,
                                const bool disconnect_first) {
    if (socket >= socket_count) return CALC_ERROR_INVALID_ARGUMENT;
    CalcResult result = CALC_OK;
    if (disconnect_first) result = command(socket, command_disconnect);
    const CalcResult close_result = command(socket, command_close);
    if (result == CALC_OK) result = close_result;
    const CalcResult clear_result = clear_socket_interrupts(socket, 0xffU);
    return result == CALC_OK ? clear_result : result;
}

CalcResult Device::socket_status(const std::uint8_t socket, SocketStatus& status) {
    if (socket >= socket_count) return CALC_ERROR_INVALID_ARGUMENT;
    std::uint8_t value{};
    const CalcResult result = read_u8(socket_register_block(socket),
                                      socket_status_register, value);
    if (result == CALC_OK) status = static_cast<SocketStatus>(value);
    return result;
}

CalcResult Device::socket_interrupts(const std::uint8_t socket,
                                     std::uint8_t& interrupts) {
    if (socket >= socket_count) return CALC_ERROR_INVALID_ARGUMENT;
    return read_u8(socket_register_block(socket), socket_interrupt_register,
                   interrupts);
}

CalcResult Device::clear_socket_interrupts(const std::uint8_t socket,
                                           const std::uint8_t interrupts) {
    if (socket >= socket_count) return CALC_ERROR_INVALID_ARGUMENT;
    return write_u8(socket_register_block(socket), socket_interrupt_register,
                    interrupts);
}

CalcResult Device::socket_rx_available(const std::uint8_t socket,
                                       std::uint16_t& bytes) {
    if (socket >= socket_count) return CALC_ERROR_INVALID_ARGUMENT;
    return read_u16_stable(socket_register_block(socket),
                           socket_receive_size_register, bytes);
}

CalcResult Device::socket_tx_free(const std::uint8_t socket,
                                  std::uint16_t& bytes) {
    if (socket >= socket_count) return CALC_ERROR_INVALID_ARGUMENT;
    return read_u16_stable(socket_register_block(socket),
                           socket_transmit_free_register, bytes);
}

CalcResult Device::transfer_memory(const std::uint8_t block,
                                   const std::uint16_t pointer,
                                   const std::span<std::uint8_t> read_bytes,
                                   const std::span<const std::uint8_t> write_bytes) {
    const bool reading = !read_bytes.empty();
    const std::size_t total = reading ? read_bytes.size() : write_bytes.size();
    const std::size_t capacity=(block-1U)/4U>=6U?2048U:socket_buffer_bytes;
    if (reading == !write_bytes.empty() || total == 0U ||
        total > capacity) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    std::size_t completed{};
    while (completed < total) {
        const std::uint16_t offset = static_cast<std::uint16_t>(
            (static_cast<std::size_t>(pointer) + completed) & (capacity-1U));
        const std::size_t until_wrap = capacity - offset;
        const std::size_t chunk = std::min({total - completed, until_wrap,
                                            maximum_frame_data});
        const CalcResult result = reading
            ? read(block, offset, read_bytes.subspan(completed, chunk))
            : write(block, offset, write_bytes.subspan(completed, chunk));
        if (result != CALC_OK) return result;
        completed += chunk;
    }
    return CALC_OK;
}

CalcResult Device::write_socket(const std::uint8_t socket,
                                const std::span<const std::uint8_t> bytes, bool use_destination_mac) {
    if (socket >= socket_count || bytes.empty() || bytes.size() > socket_buffer_bytes)
        return CALC_ERROR_INVALID_ARGUMENT;
    std::uint16_t free_bytes{};
    CalcResult result = socket_tx_free(socket, free_bytes);
    if (result != CALC_OK) return result;
    if (bytes.size() > free_bytes) return CALC_ERROR_WOULD_BLOCK;
    const std::uint8_t block = socket_register_block(socket);
    std::uint16_t pointer{};
    result = read_u16(block, socket_transmit_write_pointer_register, pointer);
    if (result == CALC_OK) {
        result = transfer_memory(socket_transmit_block(socket), pointer, {}, bytes);
    }
    if (result == CALC_OK) {
        pointer = static_cast<std::uint16_t>(pointer + bytes.size());
        result = write_u16(block, socket_transmit_write_pointer_register, pointer);
    }
    if (result == CALC_OK) result = command(socket, use_destination_mac ? 0x21U : command_send);
    return result;
}

CalcResult Device::read_socket(const std::uint8_t socket,
                               const std::span<std::uint8_t> bytes) {
    if (socket >= socket_count || bytes.empty() || bytes.size() > socket_buffer_bytes)
        return CALC_ERROR_INVALID_ARGUMENT;
    std::uint16_t available{};
    CalcResult result = socket_rx_available(socket, available);
    if (result != CALC_OK) return result;
    if (bytes.size() > available) return CALC_ERROR_WOULD_BLOCK;
    const std::uint8_t block = socket_register_block(socket);
    std::uint16_t pointer{};
    result = read_u16(block, socket_receive_read_pointer_register, pointer);
    if (result == CALC_OK) {
        result = transfer_memory(socket_receive_block(socket), pointer, bytes, {});
    }
    if (result == CALC_OK) {
        pointer = static_cast<std::uint16_t>(pointer + bytes.size());
        result = write_u16(block, socket_receive_read_pointer_register, pointer);
    }
    if (result == CALC_OK) result = command(socket, command_receive);
    return result;
}

CalcResult TcpStream::initialize(const NetworkConfiguration& configuration) {
    if (clock_.milliseconds == nullptr || !valid_network_configuration(configuration))
        return CALC_ERROR_INVALID_ARGUMENT;
    const CalcResult cleaned = shutdown();
    if (cleaned != CALC_OK) return cleaned;
    CalcResult result = device_.soft_reset();
    if (result == CALC_OK) result = device_.configure(configuration);
    initialized_ = result == CALC_OK;
    cleanup_pending_ = result != CALC_OK;
    return result;
}

CalcResult TcpStream::adopt(const NetworkConfiguration& configuration){
    if(clock_.milliseconds==nullptr || !valid_network_configuration(configuration))return CALC_ERROR_INVALID_ARGUMENT;
    const auto cleaned=shutdown();if(cleaned!=CALC_OK)return cleaned;
    const auto result=device_.set_network(configuration);
    initialized_=result==CALC_OK;cleanup_pending_=result!=CALC_OK;return result;
}

bool TcpStream::valid_handle(const CalcTcpStreamHandle handle) const {
    return handle != CALC_INVALID_TCP_STREAM_HANDLE && handle == handle_;
}

std::uint64_t TcpStream::now() const {
    return clock_.milliseconds(clock_.context);
}

void TcpStream::clear_state() {
    retry_safe_ = false;
    cleanup_pending_ = false;
    send_pending_ = false;
    handle_ = CALC_INVALID_TCP_STREAM_HANDLE;
    state_ = 0U;
    result_ = CALC_OK;
    timeout_milliseconds_ = 0U;
    opened_at_ = 0U;
    bytes_sent_ = 0U;
    bytes_received_ = 0U;
}

void TcpStream::fail(const CalcResult result, const std::uint32_t state) {
    cleanup_pending_ = device_.close_socket(stream_socket, false) != CALC_OK;
    send_pending_ = false;
    state_ = state;
    result_ = result;
}

CalcResult TcpStream::open(const CalcTcpStreamOpenRequest& request,
                           CalcTcpStreamHandle& handle) {
    handle = CALC_INVALID_TCP_STREAM_HANDLE;
    if (cleanup_pending_) return CALC_ERROR_RESOURCE_BUSY;
    if (!initialized_) return CALC_ERROR_UNSUPPORTED;
    if (request.struct_size < sizeof(CalcTcpStreamOpenRequest) ||
        request.flags != 0U || request.port == 0U || request.reserved != 0U ||
        request.timeout_milliseconds < 100U ||
        request.timeout_milliseconds > 30'000U ||
        !valid_ipv4({request.ipv4_address[0], request.ipv4_address[1],
                     request.ipv4_address[2], request.ipv4_address[3]})) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    if (handle_ != CALC_INVALID_TCP_STREAM_HANDLE) return CALC_ERROR_RESOURCE_BUSY;
    bool linked{};
    CalcResult result = device_.link_up(linked);
    if (result != CALC_OK) return result;
    if (!linked) return CALC_ERROR_NOT_FOUND;

    const std::array<std::uint8_t, 4U> address{
        request.ipv4_address[0], request.ipv4_address[1],
        request.ipv4_address[2], request.ipv4_address[3]};
    const std::uint16_t source_port = next_source_port_;
    ++next_source_port_;
    if (next_source_port_ < 49'152U) next_source_port_ = 49'152U;
    result = device_.open_tcp(stream_socket, source_port, address, request.port);
    if (result != CALC_OK) {
        // A partly configured socket may survive the driver's best-effort
        // rollback. Retain a cleanup obligation even without an app handle.
        cleanup_pending_ = true;
        return result;
    }

    ++next_handle_;
    if (next_handle_ == CALC_INVALID_TCP_STREAM_HANDLE) ++next_handle_;
    handle_ = next_handle_;
    state_ = CALC_TCP_STREAM_CONNECTING;
    retry_safe_ = true;
    result_ = CALC_OK;
    timeout_milliseconds_ = request.timeout_milliseconds;
    opened_at_ = now();
    bytes_sent_ = 0U;
    bytes_received_ = 0U;
    send_pending_ = false;
    handle = handle_;
    return CALC_OK;
}

CalcResult TcpStream::poll() {
    if (handle_ == CALC_INVALID_TCP_STREAM_HANDLE ||
        state_ == CALC_TCP_STREAM_FAILED ||
        state_ == CALC_TCP_STREAM_PEER_CLOSED) {
        return result_;
    }
    std::uint8_t interrupts{};
    CalcResult transport_result = device_.socket_interrupts(stream_socket, interrupts);
    if (transport_result != CALC_OK) {
        retry_safe_ = false; // Cannot establish whether a handshake happened.
        fail(transport_result);
        return transport_result;
    }
    if ((interrupts & (interrupt_connection | interrupt_disconnection | interrupt_receive)) != 0U)
        retry_safe_ = false;
    const std::uint8_t recognized = interrupts & all_socket_interrupts;
    if (recognized != 0U) {
        transport_result = device_.clear_socket_interrupts(stream_socket, recognized);
        if (transport_result != CALC_OK) {
            retry_safe_ = false;
            fail(transport_result);
            return transport_result;
        }
    }
    if ((interrupts & interrupt_timeout) != 0U) {
        fail(CALC_ERROR_TIMEOUT);
        return CALC_ERROR_TIMEOUT;
    }
    if ((interrupts & interrupt_send_ok) != 0U) send_pending_ = false;

    SocketStatus socket_status{};
    transport_result = device_.socket_status(stream_socket, socket_status);
    if (transport_result != CALC_OK) {
        retry_safe_ = false;
        fail(transport_result);
        return transport_result;
    }
    if (socket_status == SocketStatus::established) {
        retry_safe_ = false;
        state_ = CALC_TCP_STREAM_CONNECTED;
    } else if (socket_status == SocketStatus::close_wait) {
        retry_safe_ = false;
        std::uint16_t available{};
        transport_result = device_.socket_rx_available(stream_socket, available);
        if (transport_result != CALC_OK) {
            fail(transport_result);
            return transport_result;
        }
        if (available == 0U) fail(CALC_OK, CALC_TCP_STREAM_PEER_CLOSED);
        else state_ = CALC_TCP_STREAM_CONNECTED;
    } else if (socket_status == SocketStatus::closed) {
        fail(state_ == CALC_TCP_STREAM_CONNECTING ? CALC_ERROR_IO : CALC_OK,
             state_ == CALC_TCP_STREAM_CONNECTING ? CALC_TCP_STREAM_FAILED
                                                  : CALC_TCP_STREAM_PEER_CLOSED);
    }
    if (state_ == CALC_TCP_STREAM_CONNECTING && now() - opened_at_ >=
                                                   timeout_milliseconds_) {
        fail(CALC_ERROR_TIMEOUT);
        return CALC_ERROR_TIMEOUT;
    }
    static_cast<void>(interrupt_connection);
    static_cast<void>(interrupt_disconnection);
    static_cast<void>(interrupt_receive);
    return result_;
}

CalcResult TcpStream::status(const CalcTcpStreamHandle handle,
                             CalcTcpStreamStatus& status) {
    if (!valid_handle(handle) || status.struct_size < sizeof(CalcTcpStreamStatus))
        return CALC_ERROR_INVALID_ARGUMENT;
    static_cast<void>(poll());
    return snapshot(handle,status);
}

CalcResult TcpStream::snapshot(const CalcTcpStreamHandle handle,
                               CalcTcpStreamStatus& status) const {
    if (!valid_handle(handle) || status.struct_size < sizeof(CalcTcpStreamStatus))
        return CALC_ERROR_INVALID_ARGUMENT;
    status = {sizeof(CalcTcpStreamStatus), state_, result_, 0U,
              bytes_sent_, bytes_received_};
    return CALC_OK;
}

void TcpStream::transport_failed(const CalcResult result) {
    retry_safe_=false;
    cleanup_pending_=true;
    send_pending_=false;
    if(state_!=CALC_TCP_STREAM_FAILED || result_==CALC_OK)
        result_=result==CALC_OK ? static_cast<CalcResult>(CALC_ERROR_IO) : result;
    state_=CALC_TCP_STREAM_FAILED;
}

CalcResult TcpStream::write(const CalcTcpStreamHandle handle, const void* data,
                            const std::size_t size, std::size_t& written) {
    written = 0U;
    if (!valid_handle(handle) || data == nullptr || size == 0U ||
        size > CALC_TCP_STREAM_MAXIMUM_IO_BYTES) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const CalcResult poll_result = poll();
    if (state_ == CALC_TCP_STREAM_CONNECTING || send_pending_)
        return CALC_ERROR_WOULD_BLOCK;
    if (state_ != CALC_TCP_STREAM_CONNECTED) {
        if (result_ != CALC_OK) return result_;
        return CALC_ERROR_INVALID_STATE;
    }
    if (poll_result != CALC_OK) return poll_result;
    const auto bytes = std::span<const std::uint8_t>(
        static_cast<const std::uint8_t*>(data), size);
    const CalcResult result = device_.write_socket(stream_socket, bytes);
    if (result == CALC_OK) {
        written = size;
        bytes_sent_ += size;
        send_pending_ = true;
    } else if (result != CALC_ERROR_WOULD_BLOCK) {
        fail(result);
    }
    return result;
}

CalcResult TcpStream::read(const CalcTcpStreamHandle handle, void* destination,
                           const std::size_t capacity, std::size_t& received) {
    received = 0U;
    if (!valid_handle(handle) || destination == nullptr || capacity == 0U ||
        capacity > CALC_TCP_STREAM_MAXIMUM_IO_BYTES) {
        return CALC_ERROR_INVALID_ARGUMENT;
    }
    const CalcResult poll_result = poll();
    if (state_ == CALC_TCP_STREAM_CONNECTING) return CALC_ERROR_WOULD_BLOCK;
    if (state_ != CALC_TCP_STREAM_CONNECTED) {
        if (result_ != CALC_OK) return result_;
        return CALC_ERROR_INVALID_STATE;
    }
    if (poll_result != CALC_OK) return poll_result;
    std::uint16_t available{};
    CalcResult result = device_.socket_rx_available(stream_socket, available);
    if (result != CALC_OK) {
        fail(result);
        return result;
    }
    if (available == 0U) return CALC_ERROR_WOULD_BLOCK;
    received = std::min<std::size_t>(capacity, available);
    auto bytes = std::span<std::uint8_t>(static_cast<std::uint8_t*>(destination),
                                         received);
    result = device_.read_socket(stream_socket, bytes);
    if (result == CALC_OK) bytes_received_ += received;
    else {
        received = 0U;
        if (result != CALC_ERROR_WOULD_BLOCK) fail(result);
    }
    return result;
}

CalcResult TcpStream::close(const CalcTcpStreamHandle handle) {
    if (!valid_handle(handle)) return CALC_ERROR_INVALID_ARGUMENT;
    const bool connected = state_ == CALC_TCP_STREAM_CONNECTED;
    const CalcResult result = device_.close_socket(stream_socket, connected);
    if (result == CALC_OK) clear_state();
    else transport_failed(result);
    return result;
}

CalcResult TcpStream::shutdown() {
    initialized_ = false;
    return reset();
}

CalcResult TcpStream::reset() {
    if (handle_ != CALC_INVALID_TCP_STREAM_HANDLE || cleanup_pending_) {
        const auto result = device_.close_socket(stream_socket, false);
        if (result != CALC_OK) {
            transport_failed(result);
            return result;
        }
    }
    clear_state();
    return CALC_OK;
}

}  // namespace calc::network::w5500
